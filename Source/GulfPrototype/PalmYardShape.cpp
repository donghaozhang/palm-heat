#include "PalmYardShape.h"

namespace
{
const FVector Upright(0., 0., 1.);

bool IsGround(EPalmStuff Stuff) { return Stuff < EPalmStuff::Plaster; }

// Some way that is square to this one.
FVector Beside(const FVector& Way) { return FVector::CrossProduct(FMath::Abs(Way.Z) > .9 ? FVector(1., 0., 0.) : Upright, Way).GetSafeNormal(); }
}

FVector FPalmYardShape::Turned(const FVector& V) const
{
    const double A = Yaw * UE_DOUBLE_PI / 180., C = FMath::Cos(A), S = FMath::Sin(A);
    return FVector(V.X * C - V.Y * S, V.X * S + V.Y * C, V.Z);
}

FVector FPalmYardShape::Place(const FVector& P) const { return Origin + Turned(P); }

int32 FPalmYardShape::Corner(const FVector& At, const FVector& Normal, const FVector& Along, const FPalmYardInk& Ink)
{
    const FVector P = Place(At), N = Turned(Normal), T = Turned(Along), Down = FVector::CrossProduct(N, T);
    FCorner C;
    C.At = FVector3f(float(Hand * P.X), float(P.Y), float(P.Z));
    C.Normal = FVector3f(float(Hand * N.X), float(N.Y), float(N.Z));
    C.Along = FVector3f(float(Hand * T.X), float(T.Y), float(T.Z));
    C.Hex = Ink.Hex;
    C.Stuff = float(Ink.Stuff);
    if (IsGround(Ink.Stuff))
    {
        // All ground is one picture that runs on under every border.
        C.Lay = FVector2f(float(P.X), float(P.Y));
        C.Thick = Ink.Thick;
        C.Dirt = Ink.Dirt;
    }
    else
    {
        C.Lay = FVector2f(float(FVector::DotProduct(P, T) + Shift.X), float(FVector::DotProduct(P, Down) + Shift.Y));
        const double High = P.Z - Floor;
        C.Thick = float(FMath::Lerp(.62, 1., FMath::Clamp(High / 60., 0., 1.)) * (N.Z < -.5 ? .6 : 1.));
        C.Dirt = float(Ink.Dirt * FMath::Clamp(1. - High / 40., 0., 1.));
    }
    return Corners.Add(C);
}

void FPalmYardShape::Tri(int32 A, int32 B, int32 C)
{
    const FVector3f Is = FVector3f::CrossProduct(Corners[C].At - Corners[A].At, Corners[B].At - Corners[A].At), Is2 = Corners[A].Normal + Corners[B].Normal + Corners[C].Normal;
    if (Is.SizeSquared() < 1.e-8f) return;
    const bool bTurn = FVector3f::DotProduct(Is, Is2) < 0.f;
    Index.Add(A);
    Index.Add(bTurn ? C : B);
    Index.Add(bTurn ? B : C);
}

void FPalmYardShape::Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FPalmYardInk& Ink)
{
    const FVector N = FVector::CrossProduct(C - A, B - A).GetSafeNormal();
    FVector T = (B - A).GetSafeNormal();
    if (T.IsNearlyZero()) T = (C - D).GetSafeNormal();
    if (IsGround(Ink.Stuff)) T = FVector(1., 0., 0.);
    T = (T - N * FVector::DotProduct(T, N)).GetSafeNormal();
    const int32 I = Corner(A, N, T, Ink), J = Corner(B, N, T, Ink), K = Corner(C, N, T, Ink), L = Corner(D, N, T, Ink);
    Tri(I, J, K);
    Tri(I, K, L);
    Next();
}

void FPalmYardShape::Sheet(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FPalmYardInk& Ink)
{
    const FVector Is = FVector::CrossProduct(C - A, B - A).GetSafeNormal(), T = ((B - A).IsNearlyZero() ? C - D : B - A).GetSafeNormal();
    for (const double Side : {1., -1.})
    {
        // The far side of thin cloth is lit from above as well: light comes through it.
        const FVector N = (Is * Side + Upright * (Is.Z * Side < -.2 ? 1.35 : .25)).GetSafeNormal(), Way = (T - N * FVector::DotProduct(T, N)).GetSafeNormal();
        const int32 First = Corners.Num();
        const FVector All[4] = {A, B, C, D};
        for (const FVector& P : All) Corner(P + Is * (Side * .06), N, Way, Ink);
        // By its side, not by its normals, which lean over.
        const auto Put = [this, &Is, Side](int32 I, int32 J, int32 K)
        {
            const FVector3f G = FVector3f::CrossProduct(Corners[K].At - Corners[I].At, Corners[J].At - Corners[I].At);
            const FVector W = Turned(Is) * Side;
            if (G.SizeSquared() < 1.e-8f) return;
            const bool bTurn = FVector3f::DotProduct(G, FVector3f(float(Hand * W.X), float(W.Y), float(W.Z))) < 0.f;
            Index.Add(I);
            Index.Add(bTurn ? K : J);
            Index.Add(bTurn ? J : K);
        };
        Put(First, First + 1, First + 2);
        Put(First, First + 2, First + 3);
    }
    Next();
}

void FPalmYardShape::Leaf(const FVector& A, const FVector& B, const FVector& C, const FPalmYardInk& Ink) { Sheet(A, B, C, C, Ink); }

void FPalmYardShape::Block(const FVector& Middle, const FVector& X, const FVector& Y, const FVector& Z, const FVector& Half, const FPalmYardInk& Ink, double Bevel)
{
    const FVector Axis[3] = {X, Y, Z};
    const double H[3] = {Half.X, Half.Y, Half.Z}, Cut = FMath::Max(0., FMath::Min(Bevel, .45 * FMath::Min(H[0], FMath::Min(H[1], H[2]))));
    const int32 Long = H[0] >= H[1] && H[0] >= H[2] ? 0 : H[1] >= H[2] ? 1 : 2;
    int32 V[3][2][2][2];                // of the face that looks along the first axis, on that side: its corner to either side of the two others
    for (int32 F = 0; F < 3; ++F)
    {
        const int32 U = (F + 1) % 3, W = (F + 2) % 3, Along = F == Long ? U : Long;
        for (int32 S = 0; S < 2; ++S)
            for (int32 I = 0; I < 2; ++I)
                for (int32 J = 0; J < 2; ++J)
                    V[F][S][I][J] = Corner(Middle + Axis[F] * (S ? H[F] : -H[F]) + Axis[U] * ((H[U] - Cut) * (I ? 1. : -1.)) + Axis[W] * ((H[W] - Cut) * (J ? 1. : -1.)), Axis[F] * (S ? 1. : -1.), Axis[Along], Ink);
    }
    const auto Of = [&V](int32 F, const int32 (&Side)[3]) { return V[F][Side[F]][Side[(F + 1) % 3]][Side[(F + 2) % 3]]; };
    for (int32 F = 0; F < 3; ++F)
        for (int32 S = 0; S < 2; ++S)
        {
            Tri(V[F][S][0][0], V[F][S][1][0], V[F][S][1][1]);
            Tri(V[F][S][0][0], V[F][S][1][1], V[F][S][0][1]);
        }
    if (Cut > 0.)
    {
        // The strips and the corners between the faces share the corners of these, so the light rolls round the edge.
        for (int32 A = 0; A < 3; ++A)
        {
            const int32 B = (A + 1) % 3, C = (A + 2) % 3;
            for (int32 K = 0; K < 4; ++K)
            {
                int32 S0[3], S1[3];
                S0[A] = S1[A] = K & 1;
                S0[B] = S1[B] = K >> 1;
                S0[C] = 0;
                S1[C] = 1;
                Tri(Of(A, S0), Of(A, S1), Of(B, S1));
                Tri(Of(A, S0), Of(B, S1), Of(B, S0));
            }
        }
        for (int32 K = 0; K < 8; ++K)
        {
            const int32 S[3] = {K & 1, (K >> 1) & 1, K >> 2};
            Tri(Of(0, S), Of(1, S), Of(2, S));
        }
    }
    Next();
}

void FPalmYardShape::Beam(const FVector& From, const FVector& To, double HalfWide, double HalfHigh, const FPalmYardInk& Ink, double Bevel, const FVector& Up)
{
    const FVector X = (To - From).GetSafeNormal();
    FVector Y = FVector::CrossProduct(Up, X).GetSafeNormal();
    if (Y.IsNearlyZero()) Y = Beside(X);
    Block((From + To) * .5, X, Y, FVector::CrossProduct(X, Y), FVector((To - From).Size() * .5, HalfWide, HalfHigh), Ink, Bevel);
}

void FPalmYardShape::Pipe(const FVector& From, const FVector& To, double R0, double R1, int32 Sides, const FPalmYardInk& Ink, bool bCaps)
{
    const FVector X = (To - From).GetSafeNormal(), Y = Beside(X), Z = FVector::CrossProduct(X, Y);
    const int32 First = Corners.Num();
    for (int32 I = 0; I <= Sides; ++I)
    {
        const double A = UE_DOUBLE_TWO_PI * I / Sides;
        const FVector N = Y * FMath::Cos(A) + Z * FMath::Sin(A);
        Corner(From + N * R0, N, X, Ink);
        Corner(To + N * R1, N, X, Ink);
    }
    for (int32 I = 0; I < Sides; ++I)
    {
        const int32 A = First + I * 2;
        Tri(A, A + 1, A + 3);
        Tri(A, A + 3, A + 2);
    }
    for (int32 End = 0; bCaps && End < 2; ++End)
    {
        const double R = End ? R1 : R0;
        if (R < .4) continue;
        const FVector Mid = End ? To : From, N = X * (End ? 1. : -1.);
        const int32 Hub = Corners.Num();
        for (int32 I = 0; I < Sides; ++I)
        {
            const double A = UE_DOUBLE_TWO_PI * I / Sides;
            Corner(Mid + (Y * FMath::Cos(A) + Z * FMath::Sin(A)) * R, N, Y, Ink);
        }
        for (int32 I = 1; I + 1 < Sides; ++I) Tri(Hub, Hub + I, Hub + I + 1);
    }
    Next();
}

void FPalmYardShape::Tube(TConstArrayView<FVector> Way, double R, int32 Sides, const FPalmYardInk& Ink)
{
    const int32 Many = Way.Num();
    if (Many < 2) return;
    const int32 First = Corners.Num();
    FVector Y = Beside((Way[1] - Way[0]).GetSafeNormal());
    for (int32 K = 0; K < Many; ++K)
    {
        const FVector X = (Way[FMath::Min(K + 1, Many - 1)] - Way[FMath::Max(K - 1, 0)]).GetSafeNormal();
        Y = (Y - X * FVector::DotProduct(X, Y)).GetSafeNormal();
        const FVector Z = FVector::CrossProduct(X, Y);
        for (int32 I = 0; I <= Sides; ++I)
        {
            const double A = UE_DOUBLE_TWO_PI * I / Sides;
            const FVector N = Y * FMath::Cos(A) + Z * FMath::Sin(A);
            Corner(Way[K] + N * R, N, X, Ink);
        }
    }
    for (int32 K = 0; K + 1 < Many; ++K)
        for (int32 I = 0; I < Sides; ++I)
        {
            const int32 A = First + K * (Sides + 1) + I, B = A + Sides + 1;
            Tri(A, A + 1, B + 1);
            Tri(A, B + 1, B);
        }
    Next();
}

void FPalmYardShape::Lathe(const FVector& Foot, TConstArrayView<FVector2D> Outline, int32 Sides, const FPalmYardInk& Ink)
{
    const auto Out = [&Outline](int32 I) { const FVector2D D = Outline[I + 1] - Outline[I]; return FVector2D(D.Y, -D.X).GetSafeNormal(); };
    for (int32 K = 0; K + 1 < Outline.Num(); ++K)
    {
        // Soft where the outline hardly bends, an edge where it does.
        const FVector2D Is = Out(K), Low = K > 0 ? Out(K - 1) : Is, High = K + 2 < Outline.Num() ? Out(K + 1) : Is;
        const auto Soft = [&Is](const FVector2D& Near) { return Is.X * Near.X + Is.Y * Near.Y > .72 ? (Is + Near).GetSafeNormal() : Is; };
        const FVector2D N0 = Soft(Low), N1 = Soft(High);
        const int32 First = Corners.Num();
        for (int32 I = 0; I <= Sides; ++I)
        {
            const double A = UE_DOUBLE_TWO_PI * I / Sides, C = FMath::Cos(A), S = FMath::Sin(A);
            const FVector T(-S, C, 0.);
            Corner(Foot + FVector(C * Outline[K].X, S * Outline[K].X, Outline[K].Y), FVector(C * N0.X, S * N0.X, N0.Y), T, Ink);
            Corner(Foot + FVector(C * Outline[K + 1].X, S * Outline[K + 1].X, Outline[K + 1].Y), FVector(C * N1.X, S * N1.X, N1.Y), T, Ink);
        }
        for (int32 I = 0; I < Sides; ++I)
        {
            const int32 A = First + I * 2;
            Tri(A, A + 1, A + 3);
            Tri(A, A + 3, A + 2);
        }
    }
    Next();
}

void FPalmYardShape::Hoop(const FVector& Middle, const FVector& Axis, double Wide, double R, int32 Around, int32 Sides, const FPalmYardInk& Ink)
{
    const FVector Y = Beside(Axis), Z = FVector::CrossProduct(Axis, Y);
    TArray<FVector> Way;
    for (int32 I = 0; I <= Around; ++I) { const double A = UE_DOUBLE_TWO_PI * I / Around; Way.Add(Middle + (Y * FMath::Cos(A) + Z * FMath::Sin(A)) * Wide); }
    Tube(Way, R, Sides, Ink);
}

void FPalmYardShape::Ball(const FVector& Middle, const FVector& Half, int32 Sides, int32 Rings, const FPalmYardInk& Ink)
{
    const int32 First = Corners.Num();
    for (int32 K = 0; K <= Rings; ++K)
        for (int32 I = 0; I <= Sides; ++I)
        {
            const double B = UE_DOUBLE_PI * K / Rings - UE_DOUBLE_PI * .5, A = UE_DOUBLE_TWO_PI * I / Sides;
            const FVector N(FMath::Cos(B) * FMath::Cos(A), FMath::Cos(B) * FMath::Sin(A), FMath::Sin(B));
            Corner(Middle + N * Half, FVector(N.X / Half.X, N.Y / Half.Y, N.Z / Half.Z).GetSafeNormal(), FVector(-FMath::Sin(A), FMath::Cos(A), 0.), Ink);
        }
    for (int32 K = 0; K < Rings; ++K)
        for (int32 I = 0; I < Sides; ++I)
        {
            const int32 A = First + K * (Sides + 1) + I, B = A + Sides + 1;
            Tri(A, A + 1, B + 1);
            Tri(A, B + 1, B);
        }
    Next();
}

void FPalmYardShape::Patch(TConstArrayView<FVector2D> Round, double Z, const FPalmYardInk& Ink)
{
    const int32 First = Corners.Num();
    for (const FVector2D& P : Round) Corner(FVector(P.X, P.Y, Z), Upright, FVector(1., 0., 0.), Ink);
    for (int32 I = 1; I + 1 < Round.Num(); ++I) Tri(First, First + I, First + I + 1);
}

void FPalmYardShape::Band(TConstArrayView<FVector2D> One, TConstArrayView<FVector2D> Other, double Z, const FPalmYardInk& Ink)
{
    const int32 First = Corners.Num(), Many = FMath::Min(One.Num(), Other.Num());
    for (int32 I = 0; I < Many; ++I)
    {
        Corner(FVector(One[I].X, One[I].Y, Z), Upright, FVector(1., 0., 0.), Ink);
        Corner(FVector(Other[I].X, Other[I].Y, Z), Upright, FVector(1., 0., 0.), Ink);
    }
    for (int32 I = 0; I + 1 < Many; ++I)
    {
        const int32 A = First + I * 2;
        Tri(A, A + 1, A + 3);
        Tri(A, A + 3, A + 2);
    }
}

void FPalmYardShape::Arc(const FVector2D& Middle, double R0, double R1, double From, double To, double Z, const FPalmYardInk& Ink, int32 Steps)
{
    const int32 Many = Steps > 0 ? Steps : FMath::Clamp(FMath::CeilToInt32(FMath::Abs(To - From) / 360. * FMath::Sqrt(R1) * 4.), 6, 96);
    TArray<FVector2D> In, Out;
    for (int32 I = 0; I <= Many; ++I)
    {
        const double A = (From + (To - From) * I / Many) * UE_DOUBLE_PI / 180.;
        const FVector2D Way(FMath::Cos(A), FMath::Sin(A));
        In.Add(Middle + Way * R0);
        Out.Add(Middle + Way * R1);
    }
    Band(In, Out, Z, Ink);
}

void FPalmYardShape::Line(const FVector2D& From, const FVector2D& To, double Wide, double Z, const FPalmYardInk& Ink)
{
    const FVector2D X = (To - From).GetSafeNormal(), Y = FVector2D(-X.Y, X.X) * (Wide * .5);
    const FVector2D All[4] = {From - Y, To - Y, To + Y, From + Y};
    Patch(All, Z, Ink);
}

void FPalmYardShape::Field(double S0, double S1, TFunctionRef<double(double)> Near, TFunctionRef<double(double)> Far, double Z, const FPalmYardInk& Ink, double Edge, double Step)
{
    // Across: the edge, the clean middle, the edge.
    TArray<double> Ss;
    Ss.Add(S0);
    if (S1 - S0 > 3. * Edge)
    {
        Ss.Add(S0 + Edge);
        const int32 Many = FMath::Max(1, FMath::CeilToInt32((S1 - S0 - 2. * Edge) / Step));
        for (int32 I = 1; I <= Many; ++I) Ss.Add(S0 + Edge + (S1 - S0 - 2. * Edge) * I / Many);
    }
    Ss.Add(S1);
    const int32 First = Corners.Num();
    for (int32 I = 0; I < Ss.Num(); ++I)
    {
        const double A = Near(Ss[I]), B = Far(Ss[I]), In = FMath::Min(Edge, (B - A) * .4);
        const double Ds[4] = {A, A + In, B - In, B};
        for (int32 K = 0; K < 4; ++K)
        {
            FPalmYardInk Its = Ink;
            if (I > 0 && I + 1 < Ss.Num() && K > 0 && K < 3) Its.Dirt = 0.f;
            Corner(FVector(Ss[I], Ds[K], Z), Upright, FVector(1., 0., 0.), Its);
        }
    }
    for (int32 I = 0; I + 1 < Ss.Num(); ++I)
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 A = First + I * 4 + K;
            Tri(A, A + 1, A + 5);
            Tri(A, A + 5, A + 4);
        }
}

void FPalmYardShape::Skirt(TConstArrayView<FVector2D> Way, double Low, double High, const FPalmYardInk& Ink, bool bClosed)
{
    const int32 Many = Way.Num(), First = Corners.Num();
    for (int32 I = 0; I < Many; ++I)
    {
        const FVector2D Before = Way[I > 0 ? I - 1 : bClosed ? Many - 2 : 0], After = Way[I + 1 < Many ? I + 1 : bClosed ? 1 : Many - 1], T = (After - Before).GetSafeNormal();
        const FVector N(T.Y, -T.X, 0.), Along(T.X, T.Y, 0.);
        Corner(FVector(Way[I].X, Way[I].Y, Low), N, Along, Ink);
        Corner(FVector(Way[I].X, Way[I].Y, High), N, Along, Ink);
    }
    for (int32 I = 0; I + 1 < Many; ++I)
    {
        const int32 A = First + I * 2;
        Tri(A, A + 1, A + 3);
        Tri(A, A + 3, A + 2);
    }
    Next();
}
