#include "PalmModel.h"

FVector3f FPalmModel::Put(const FVector& At) const
{
    const double A = FMath::DegreesToRadians(Yaw), C = FMath::Cos(A), S = FMath::Sin(A);
    const double R = Origin.X + At.X * C + At.Z * S, O = Origin.Z + At.Z * C - At.X * S;
    return FVector3f(float(O), float(-R), float(Origin.Y + At.Y));
}

float FPalmModel::Lit(const FVector& Normal, float Light, float Shine, double Up) const
{
    if (!bInside)
    {
        // Rain splashes up to the knee, and what lies deep under the beam is darker.
        const double Foot = FMath::Clamp((Origin.Y + Up) / 70., 0., 1.);
        return float(Light * (.66 + .34 * Foot) * (1. - .10 * FMath::Max(0., -Normal.Y)));
    }
    // Lamps under the ceiling, near the pane; the lower, the darker.
    const FVector To(.22, .80, .56);
    const double Falls = FMath::Clamp(.74 + (Origin.Y + Up) / 900., .74, 1.05), Face = FMath::Max(0., Normal | To);
    return float(Light * Falls * (.46 + .60 * Face) + Shine * FMath::Pow(Face, 14.));
}

void FPalmModel::Corners(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2f& Ua, const FVector2f& Ub, const FVector2f& Uc, const FVector2f& Ud, int32 Slot)
{
    const FVector3f Pa = Put(A), Pb = Put(B), Pc = Put(C), Pd = Put(D);
    FPalmFace& One = Faces.AddDefaulted_GetRef();
    One.P[0] = Pa; One.P[1] = Pc; One.P[2] = Pb;
    One.Uv[0] = Ua; One.Uv[1] = Uc; One.Uv[2] = Ub;
    One.Slot = Slot;
    FPalmFace& Two = Faces.AddDefaulted_GetRef();
    Two.P[0] = Pa; Two.P[1] = Pd; Two.P[2] = Pc;
    Two.Uv[0] = Ua; Two.Uv[1] = Ud; Two.Uv[2] = Uc;
    Two.Slot = Slot;
}

void FPalmModel::Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, EPalmInk Ink, float Light, int32 Slot)
{
    // Out of it, for whoever sees its corners in that order: to the right, times down.
    const FVector Down = D - A, Right = B - A;
    const FVector N = FVector(Down.Y * Right.Z - Down.Z * Right.Y, Down.Z * Right.X - Down.X * Right.Z, Down.X * Right.Y - Down.Y * Right.X).GetSafeNormal();
    const auto Uv = [&](const FVector& P) { return PalmShopArt::Ink(Ink, Lit(N, Light, 0.f, P.Y)); };
    Corners(A, B, C, D, Uv(A), Uv(B), Uv(C), Uv(D), Slot);
}

void FPalmModel::Quad(const FVector& A, const FVector& B, const FVector& C, const FVector& D, const FVector2f& TopLeft, const FVector2f& LowRight, int32 Slot)
{
    Corners(A, B, C, D, TopLeft, FVector2f(LowRight.X, TopLeft.Y), LowRight, FVector2f(TopLeft.X, LowRight.Y), Slot);
}

void FPalmModel::Tri(const FVector& A, const FVector& B, const FVector& C, EPalmInk Ink, float Light, int32 Slot)
{
    const FVector2f Uv = PalmShopArt::Ink(Ink, bInside ? Light * .8f : Light * .92f);
    FPalmFace& One = Faces.AddDefaulted_GetRef();
    One.P[0] = Put(A); One.P[1] = Put(C); One.P[2] = Put(B);
    One.Uv[0] = One.Uv[1] = One.Uv[2] = Uv;
    One.Slot = Slot;
}

void FPalmModel::Box(const FVector& Middle, const FVector& Half, EPalmInk Ink, float Light, int32 Slot)
{
    const auto At = [&](int32 R, int32 U, int32 O) { return Middle + FVector(R * Half.X, U * Half.Y, O * Half.Z); };
    Quad(At(-1, 1, 1), At(1, 1, 1), At(1, -1, 1), At(-1, -1, 1), Ink, Light, Slot);
    Quad(At(1, 1, 1), At(1, 1, -1), At(1, -1, -1), At(1, -1, 1), Ink, Light, Slot);
    Quad(At(-1, 1, -1), At(-1, 1, 1), At(-1, -1, 1), At(-1, -1, -1), Ink, Light, Slot);
    Quad(At(-1, 1, -1), At(1, 1, -1), At(1, 1, 1), At(-1, 1, 1), Ink, Light, Slot);
    Quad(At(-1, -1, 1), At(1, -1, 1), At(1, -1, -1), At(-1, -1, -1), Ink, Light, Slot);
}

TArray<FBox> FPalmModel::Solids(int32 From) const
{
    constexpr double Step = 25.;
    struct FStrip { float Deep = 0.f, High = 0.f; };
    TMap<int32, FStrip> Strips;
    for (int32 I = FMath::Max(From, 0); I < Faces.Num(); ++I)
    {
        FBox3f Is(ForceInit);
        for (const FVector3f& P : Faces[I].P) Is += P;
        if (Is.Min.Z > 150.f || Is.Max.Z < 12.f || Is.Max.X < 14.f) continue;
        for (int32 K = FMath::FloorToInt32((Is.Min.Y + 1.) / Step); K <= FMath::FloorToInt32((Is.Max.Y - 1.) / Step); ++K)
        {
            FStrip& Strip = Strips.FindOrAdd(K);
            Strip.Deep = FMath::Max(Strip.Deep, Is.Max.X);
            Strip.High = FMath::Max(Strip.High, Is.Max.Z);
        }
    }
    TArray<int32> At;
    Strips.GetKeys(At);
    At.Sort();
    TArray<FBox> Boxes;
    int32 Last = MIN_int32;
    for (const int32 K : At)
    {
        const FStrip& Strip = Strips[K];
        if (K == Last + 1 && FMath::Abs(Boxes.Last().Max.X - Strip.Deep) < 14. && FMath::Abs(Boxes.Last().Max.Z - Strip.High) < 40.) Boxes.Last() += FVector(Strip.Deep, (K + 1) * Step, Strip.High);
        else Boxes.Emplace(FVector(0., K * Step, 0.), FVector(Strip.Deep, (K + 1) * Step, Strip.High));
        Last = K;
    }
    return Boxes;
}

namespace
{
void PictureCorners(EPalmPic Kind, int32 Index, float Left, float Right, float Top, float Low, FVector2f& A, FVector2f& B)
{
    // Half a point in from the edge, or the neighbour shows.
    const FIntRect Is = PalmShopArt::Cell(Kind, Index);
    const float W = Is.Width() - 1.f, H = Is.Height() - 1.f;
    A = FVector2f((Is.Min.X + .5f + W * Left) / PalmShopArt::Side, (Is.Min.Y + .5f + H * Top) / PalmShopArt::Side);
    B = FVector2f((Is.Min.X + .5f + W * Right) / PalmShopArt::Side, (Is.Min.Y + .5f + H * Low) / PalmShopArt::Side);
}
}

void FPalmModel::Picture(const FVector& Middle, double HalfWide, double HalfHigh, EPalmPic Kind, int32 Index, int32 Slot, double Lean, double Turn, float Left, float Right, float Top, float Low)
{
    FVector2f A, B;
    PictureCorners(Kind, Index, Left, Right, Top, Low, A, B);
    const double T = FMath::DegreesToRadians(Turn);
    const FVector Aside(FMath::Cos(T) * HalfWide, 0., -FMath::Sin(T) * HalfWide), Up(0., HalfHigh, -Lean * .5);
    Quad(Middle - Aside + Up, Middle + Aside + Up, Middle + Aside - Up, Middle - Aside - Up, A, B, Slot);
}

void FPalmModel::Pack(const FVector& Middle, const FVector& Half, EPalmPic Kind, int32 Index, EPalmInk Sides, float Left, float Right, float Top, float Low, int32 Slot)
{
    const auto At = [&](int32 R, int32 U, int32 O) { return Middle + FVector(R * Half.X, U * Half.Y, O * Half.Z); };
    FVector2f A, B;
    PictureCorners(Kind, Index, Left, Right, Top, Low, A, B);
    Quad(At(-1, 1, 1), At(1, 1, 1), At(1, -1, 1), At(-1, -1, 1), A, B, Slot);
    Quad(At(1, 1, 1), At(1, 1, -1), At(1, -1, -1), At(1, -1, 1), Sides);
    Quad(At(-1, 1, -1), At(-1, 1, 1), At(-1, -1, 1), At(-1, -1, -1), Sides);
    Quad(At(-1, 1, -1), At(1, 1, -1), At(1, 1, 1), At(-1, 1, 1), Sides);
}

void FPalmModel::Tiles(double R0, double U0, double R1, double U1, double Out, int32 Pattern, double Size, int32 Slot)
{
    for (double U = U1; U > U0 + .5; U -= Size)
        for (double R = R0; R < R1 - .5; R += Size)
        {
            const double Wide = FMath::Min(Size, R1 - R), High = FMath::Min(Size, U - U0);
            FVector2f A, B;
            PictureCorners(EPalmPic::Pattern, Pattern, 0.f, float(Wide / Size), 0.f, float(High / Size), A, B);
            Quad(FVector(R, U, Out), FVector(R + Wide, U, Out), FVector(R + Wide, U - High, Out), FVector(R, U - High, Out), A, B, Slot);
        }
}

void FPalmModel::Floor(double R0, double O0, double R1, double O1, double Up, int32 Pattern, double Size)
{
    for (double O = O0; O < O1 - .5; O += Size)
        for (double R = R0; R < R1 - .5; R += Size)
        {
            const double Wide = FMath::Min(Size, R1 - R), Deep = FMath::Min(Size, O1 - O);
            FVector2f A, B;
            PictureCorners(EPalmPic::Pattern, Pattern, 0.f, float(Wide / Size), 0.f, float(Deep / Size), A, B);
            Quad(FVector(R, Up, O), FVector(R + Wide, Up, O), FVector(R + Wide, Up, O + Deep), FVector(R, Up, O + Deep), A, B, Solid);
        }
}

void FPalmModel::Clad(const FVector& Middle, const FVector& Half, EPalmPic Kind, int32 Index, double Size)
{
    // Each side by itself: where it begins, which way it runs as one stands before it, and how far.
    const FVector Begin[3] = {Middle + FVector(-Half.X, Half.Y, Half.Z), Middle + FVector(Half.X, Half.Y, Half.Z), Middle + FVector(-Half.X, Half.Y, -Half.Z)}, Way[3] = {FVector(1., 0., 0.), FVector(0., 0., -1.), FVector(0., 0., 1.)};
    const double Long[3] = {Half.X * 2., Half.Z * 2., Half.Z * 2.};
    for (int32 S = 0; S < 3; ++S)
        for (double U = 0.; U < Half.Y * 2. - .5; U += Size)
            for (double R = 0.; R < Long[S] - .5; R += Size)
            {
                const double Wide = FMath::Min(Size, Long[S] - R), High = FMath::Min(Size, Half.Y * 2. - U);
                FVector2f Ua, Ub;
                PictureCorners(Kind, Index, 0.f, float(Wide / Size), 0.f, float(High / Size), Ua, Ub);
                const FVector A = Begin[S] + Way[S] * R - FVector(0., U, 0.), B = A + Way[S] * Wide, Down(0., -High, 0.);
                Quad(A, B, B + Down, A + Down, Ua, Ub, Solid);
            }
}

void FPalmModel::Lathe(const FVector& Foot, TConstArrayView<FVector2f> Outline, int32 Sides, EPalmInk Ink, float Light, float Shine, int32 Slot)
{
    const auto At = [&](int32 K, int32 S)
    {
        const double A = UE_DOUBLE_TWO_PI * (S % Sides) / Sides;
        return Foot + FVector(FMath::Sin(A) * Outline[K].X, Outline[K].Y, FMath::Cos(A) * Outline[K].X);
    };
    for (int32 K = 0; K + 1 < Outline.Num(); ++K)
    {
        const double Rise = Outline[K + 1].Y - Outline[K].Y, Grows = Outline[K + 1].X - Outline[K].X, Long = FMath::Max(FMath::Sqrt(Rise * Rise + Grows * Grows), .001);
        for (int32 S = 0; S < Sides; ++S)
        {
            const auto Uv = [&](int32 Turn, double Up)
            {
                const double A = UE_DOUBLE_TWO_PI * Turn / Sides;
                return PalmShopArt::Ink(Ink, Lit(FVector(FMath::Sin(A) * Rise / Long, -Grows / Long, FMath::Cos(A) * Rise / Long), Light, Shine, Foot.Y + Up));
            };
            // From the front it runs to the right.
            const FVector2f Ua = Uv(S, Outline[K + 1].Y), Ub = Uv(S + 1, Outline[K + 1].Y), Uc = Uv(S + 1, Outline[K].Y), Ud = Uv(S, Outline[K].Y);
            Corners(At(K + 1, S), At(K + 1, S + 1), At(K, S + 1), At(K, S), Ua, Ub, Uc, Ud, Slot);
        }
    }
}

void FPalmModel::Wrap(const FVector& Foot, double R, double Low, double High, int32 Sides, EPalmPic Kind, int32 Index)
{
    for (int32 S = 0; S < Sides; ++S)
    {
        const double A = UE_DOUBLE_PI * (double(S) / Sides - .5), B = UE_DOUBLE_PI * (double(S + 1) / Sides - .5);
        const FVector Left = Foot + FVector(FMath::Sin(A) * R, 0., FMath::Cos(A) * R), Right = Foot + FVector(FMath::Sin(B) * R, 0., FMath::Cos(B) * R), Up(0., High, 0.), Down(0., Low, 0.);
        FVector2f Ua, Ub;
        PictureCorners(Kind, Index, float(S) / Sides, float(S + 1) / Sides, 0.f, 1.f, Ua, Ub);
        Quad(Left + Up, Right + Up, Right + Down, Left + Down, Ua, Ub, Solid);
    }
}

void FPalmModel::Blob(const FVector& Middle, const FVector& Half, int32 Sides, int32 Rings, EPalmInk Ink, float Light, float Shine, int32 Slot)
{
    const auto Dir = [&](int32 K, int32 S)
    {
        const double A = UE_DOUBLE_TWO_PI * S / Sides, B = UE_DOUBLE_PI * (double(K) / Rings - .5);
        return FVector(FMath::Sin(A) * FMath::Cos(B), FMath::Sin(B), FMath::Cos(A) * FMath::Cos(B));
    };
    for (int32 K = 0; K < Rings; ++K)
        for (int32 S = 0; S < Sides; ++S)
        {
            const FVector A = Dir(K + 1, S), B = Dir(K + 1, S + 1), C = Dir(K, S + 1), D = Dir(K, S);
            const auto Uv = [&](const FVector& N) { return PalmShopArt::Ink(Ink, Lit(FVector(N.X / Half.X, N.Y / Half.Y, N.Z / Half.Z).GetSafeNormal(), Light, Shine, Middle.Y + N.Y * Half.Y)); };
            Corners(Middle + A * Half, Middle + B * Half, Middle + C * Half, Middle + D * Half, Uv(A), Uv(B), Uv(C), Uv(D), Slot);
        }
}

void FPalmModel::Pipe(const FVector& From, const FVector& To, double R, EPalmInk Ink, float Light, int32 Sides, int32 Slot)
{
    const FVector Along = (To - From).GetSafeNormal();
    if (Along.IsNearlyZero()) return;
    const FVector Aside = (FMath::Abs(Along.Y) < .9 ? Along ^ FVector(0., 1., 0.) : Along ^ FVector(1., 0., 0.)).GetSafeNormal(), Over = Aside ^ Along;
    for (int32 S = 0; S < Sides; ++S)
    {
        const auto Dir = [&](int32 Turn) { const double A = UE_DOUBLE_TWO_PI * Turn / Sides; return Aside * FMath::Cos(A) + Over * FMath::Sin(A); };
        const FVector N = Dir(S), M = Dir(S + 1);
        const auto Uv = [&](const FVector& Normal, double Up) { return PalmShopArt::Ink(Ink, Lit(Normal, Light, .25f, Up)); };
        Corners(To + N * R, To + M * R, From + M * R, From + N * R, Uv(N, To.Y), Uv(M, To.Y), Uv(M, From.Y), Uv(N, From.Y), Slot);
    }
}
