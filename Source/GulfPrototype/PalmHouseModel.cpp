#include "PalmHouseModel.h"

namespace
{
struct FRow { uint32 Hex; uint8 Kind; };
constexpr uint8 Is(int32 Rough, int32 Low) { return uint8(Rough * 16 + Low); }

// Wall, its deeper shade, trim, two accents, two cloths, doors. Pale colours of a town by the sea; no two that follow each other are near one another.
constexpr uint32 SchemeRows[PalmHouseInk::Schemes][PalmHouseInk::PerScheme] = {
    {0xEFE4CE, 0xD9CBB0, 0xFAF6EC, 0x2F9C97, 0xE77F68, 0x2F9C97, 0xF6EFE0, 0x2B6F73},     // cream, turquoise
    {0xEFC3A4, 0xD8A88A, 0xFBF3E4, 0xC9554D, 0xF4DFA8, 0xC9554D, 0xFBF1DF, 0x7D3B34},     // peach, brick
    {0xB4D6C3, 0x97BEAA, 0xF8F6EC, 0x23877C, 0xF0A48E, 0xF3EEDF, 0x23877C, 0x1F5E58},     // mint
    {0xE5ACA8, 0xCE9390, 0xFBF4EA, 0x5FAFA8, 0xF3D98C, 0xF7EBDD, 0xD9626B, 0x3C6F72},     // flamingo
    {0xA9C6D8, 0x8DABBF, 0xF9F7F0, 0xDDBC72, 0x3B7398, 0x3B7398, 0xF7F3E6, 0x2C5674},     // powder blue
    {0xEBD59C, 0xD1BA82, 0xFBF6E8, 0x3F8AA6, 0xD96E52, 0xE9E2CC, 0x3F8AA6, 0x35606F},     // butter
    {0xC4B4D1, 0xAA9AB9, 0xF8F4F0, 0x6B5796, 0xF1B7A6, 0x6B5796, 0xF4EDE4, 0x4C3F70},     // lavender
    {0xD6A87A, 0xBB8F66, 0xF3E6CB, 0x8A3B2C, 0x2F6B62, 0x8A3B2C, 0xEBD9B4, 0x55382A},     // ochre
    {0xF2ECDF, 0xDCD3C2, 0xFFFDF6, 0x2A6656, 0xB9543F, 0x2A6656, 0xF4EEDD, 0x2A4F45},     // white, bottle green
    {0x84BAB2, 0x6AA099, 0xF8F5EA, 0xEE9A55, 0xF7E2B0, 0xEE9A55, 0xFBF3E2, 0x2D5F62},     // sea green
    {0xDF9A87, 0xC58270, 0xFAF0DF, 0x2F7A86, 0xF5D79A, 0xF8ECD6, 0x2F7A86, 0x37545C},     // salmon
    {0xC9BFAE, 0xB1A694, 0xEFE8DA, 0xBF4F38, 0x4B6A72, 0xBF4F38, 0xE8DDC6, 0x4A3E37},     // sand grey
    {0xC79182, 0xAD786A, 0xF0E3D0, 0x3E594C, 0xE8C98C, 0x3E594C, 0xEFE2C8, 0x33463D},     // rose brick
    {0xDDCBA9, 0xC4B290, 0xFBF5E6, 0xC2564A, 0x2E8C8C, 0xF5EDDA, 0xC2564A, 0x5B3F33}};    // sand, coral
constexpr uint8 SchemeKinds[PalmHouseInk::PerScheme] = {Is(12, 4), Is(13, 5), Is(11, 5), Is(10, 3), Is(10, 3), Is(13, 1), Is(13, 1), Is(8, 2)};

// By day a pane is a dim mirror: what one sees of a window from the street is the sky in it, not the room.
constexpr FRow CommonRows[] = {
    {0xB4AEA2, Is(13, 6)}, {0x7C776E, Is(13, 5)}, {0x3E3C3B, Is(13, 2)}, {0x9A938A, Is(14, 2)}, {0xBE6A45, Is(11, 3)}, {0x8E4630, Is(12, 3)}, {0x22272A, Is(7, 0)}, {0xB9BDBE, Is(6, 9)}, {0x5C6266, Is(8, 9)},
    {0xA9AFAF, Is(9, 9)}, {0x87553A, Is(12, 2)}, {0x9A6B43, Is(11, 2)}, {0x5C3F2B, Is(11, 2)}, {0xA88B68, Is(12, 3)}, {0x82939B, Is(1, 11)}, {0x6A96AC, Is(1, 11)}, {0xFFC878, Is(2, 12)}, {0xDCEBFF, Is(2, 12)}, {0xFFF1CF, Is(4, 15)},
    {0xFF3A28, Is(4, 15)}, {0x4F7A35, Is(9, 0)}, {0x2F5528, Is(9, 0)}, {0x9B8A4D, Is(11, 0)}, {0xD6407F, Is(9, 0)}, {0xC8322C, Is(9, 0)}, {0xEDB72F, Is(9, 0)}, {0xB9633F, Is(11, 3)}, {0xF7F5EE, Is(9, 3)}, {0xEFE3C8, Is(11, 3)},
    {0xD9CFB8, Is(11, 2)}, {0x2A2A2C, Is(12, 0)}, {0x24416B, Is(11, 1)}, {0x2FA5A0, Is(11, 1)}, {0xEC7A63, Is(11, 1)}, {0xF3C640, Is(11, 1)}, {0xFF5FA0, Is(4, 15)}, {0x4FF0D8, Is(4, 15)}, {0x5AA4FF, Is(4, 15)},
    // A room behind a lit pane: its lamp, the ceiling, the far wall, that wall lower down, a curtain. Each fades into the next one here.
    {0xFFE9BC, Is(2, 13)}, {0xFFC878, Is(2, 12)}, {0xE29A56, Is(2, 12)}, {0x9C5E34, Is(2, 12)}, {0xCF8746, Is(2, 12)}};
static_assert(UE_ARRAY_COUNT(CommonRows) >= PalmHouseInk::Inks - PalmHouseInk::Common);

FVector2D Unit(const FVector2D& V) { const double S = FMath::Sqrt(V.X * V.X + V.Y * V.Y); return S > 1.e-6 ? FVector2D(V.X / S, V.Y / S) : FVector2D(0., 0.); }
// To the outside of a way that runs from his left to his right.
FVector2D Side(const FVector2D& A, const FVector2D& B) { const FVector2D D = Unit(B - A); return FVector2D(-D.Y, D.X); }
// The same way moved in by that much, round its corners.
TArray<FVector2D> Inner(TConstArrayView<FVector2D> Path, double By)
{
    TArray<FVector2D> Made;
    for (int32 I = 0; I < Path.Num(); ++I)
    {
        const FVector2D A = I > 0 ? Side(Path[I - 1], Path[I]) : Side(Path[I], Path[I + 1]), B = I + 1 < Path.Num() ? Side(Path[I], Path[I + 1]) : A;
        const FVector2D M = Unit(A + B);
        const double Cos = FMath::Max(.35, M.X * A.X + M.Y * A.Y);
        Made.Add(Path[I] - M * (By / Cos));
    }
    return Made;
}
// The way out of a point, where it is round.
FVector2D Bend(TConstArrayView<FVector2D> Path, int32 At, int32 Of)
{
    const FVector2D Own = Side(Path[Of], Path[Of + 1]);
    const int32 Next = At == Of ? Of - 1 : Of + 1;
    if (Next < 0 || Next + 1 >= Path.Num()) return Own;
    const FVector2D Other = Side(Path[Next], Path[Next + 1]);
    return Own.X * Other.X + Own.Y * Other.Y > .8 ? Unit(Own + Other) : Own;
}
}

FLinearColor PalmHouseInk::Seen(int32 Ink)
{
    const uint32 Hex = Ink < 0 || Ink >= Inks ? 0xFF00FF : Ink < Common ? SchemeRows[Ink / PerScheme][Ink % PerScheme] : CommonRows[Ink - Common].Hex;
    return FLinearColor(float(Hex >> 16 & 255) / 255.f, float(Hex >> 8 & 255) / 255.f, float(Hex & 255) / 255.f);
}

uint8 PalmHouseInk::Kind(int32 Ink)
{
    return Ink < 0 || Ink >= Inks ? 0 : Ink < Common ? SchemeKinds[Ink % PerScheme] : CommonRows[Ink - Common].Kind;
}

FPalmHouseModel::FSpot FPalmHouseModel::FSpot::Turned(double Degrees) const
{
    // To the right for whoever looks at the front: with the clock as seen from above.
    const double A = Degrees * UE_DOUBLE_PI / 180., C = FMath::Cos(A), S = FMath::Sin(A);
    FSpot Is = *this;
    Is.Right = Right * C + Out * S;
    Is.Out = Out * C - Right * S;
    return Is;
}

void FPalmHouseModel::Face(TConstArrayView<FVector> Loop, int32 Ink, TConstArrayView<FVector> Normals)
{
    const int32 Many = Loop.Num(), First = Corners.Num();
    if (Many < 3) return;
    FVector Sum(0., 0., 0.);
    const FVector Base = On.At(Loop[0].X, Loop[0].Y, Loop[0].Z);
    for (int32 I = 1; I + 1 < Many; ++I) Sum += (On.At(Loop[I].X, Loop[I].Y, Loop[I].Z) - Base) ^ (On.At(Loop[I + 1].X, Loop[I + 1].Y, Loop[I + 1].Z) - Base);
    const FVector N = Sum.GetSafeNormal();
    if (N.IsNearlyZero()) return;
    const int32 Own = Ink < PalmHouseInk::PerScheme ? Scheme * PalmHouseInk::PerScheme + Ink : Ink;
    for (int32 I = 0; I < Many; ++I)
        Corners.Add({Put(Loop[I]), FVector3f(Normals.Num() == Many ? On.Way(Normals[I].X, Normals[I].Y, Normals[I].Z).GetSafeNormal() : N), Own});
    for (int32 I = 1; I + 1 < Many; ++I) { Index.Add(First); Index.Add(First + I + 1); Index.Add(First + I); }
}

void FPalmHouseModel::Sheet(TConstArrayView<FVector> Loop, int32 Ink, int32 InkBehind)
{
    Face(Loop, Ink);
    TArray<FVector> Turned;
    for (int32 I = Loop.Num() - 1; I >= 0; --I) Turned.Add(Loop[I]);
    Face(Turned, InkBehind == INDEX_NONE ? Ink : InkBehind);
}

void FPalmHouseModel::Box(double R0, double R1, double U0, double U1, double O0, double O1, int32 Ink, int32 Faces, double Soft)
{
    const double S = Soft > 0. ? FMath::Min(Soft, FMath::Min(FMath::Min(R1 - R0, U1 - U0) * .45, (O1 - O0) * .9)) : 0., Oe = O1 - S;
    const auto V = [](double R, double U, double O) { return FVector(R, U, O); };
    if (Faces & Front) Quad(V(R0 + S, U1 - S, O1), V(R1 - S, U1 - S, O1), V(R1 - S, U0 + S, O1), V(R0 + S, U0 + S, O1), Ink);
    if (S > 0. && (Faces & Front))
    {
        Quad(V(R0, U1, Oe), V(R1, U1, Oe), V(R1 - S, U1 - S, O1), V(R0 + S, U1 - S, O1), Ink);
        Quad(V(R1 - S, U1 - S, O1), V(R1, U1, Oe), V(R1, U0, Oe), V(R1 - S, U0 + S, O1), Ink);
        Quad(V(R0 + S, U0 + S, O1), V(R1 - S, U0 + S, O1), V(R1, U0, Oe), V(R0, U0, Oe), Ink);
        Quad(V(R0, U1, Oe), V(R0 + S, U1 - S, O1), V(R0 + S, U0 + S, O1), V(R0, U0, Oe), Ink);
    }
    if (Faces & Left) Quad(V(R0, U1, O0), V(R0, U1, Oe), V(R0, U0, Oe), V(R0, U0, O0), Ink);
    if (Faces & Right) Quad(V(R1, U1, Oe), V(R1, U1, O0), V(R1, U0, O0), V(R1, U0, Oe), Ink);
    if (Faces & Top) Quad(V(R0, U1, O0), V(R1, U1, O0), V(R1, U1, Oe), V(R0, U1, Oe), Ink);
    if (Faces & Low) Quad(V(R0, U0, Oe), V(R1, U0, Oe), V(R1, U0, O0), V(R0, U0, O0), Ink);
    if (Faces & Back) Quad(V(R1, U1, O0), V(R0, U1, O0), V(R0, U0, O0), V(R1, U0, O0), Ink);
}

void FPalmHouseModel::Slab(TConstArrayView<FVector2D> Plan, double U0, double U1, int32 Ink, int32 InkTop, int32 InkLow, double Soft)
{
    const int32 Many = Plan.Num();
    if (Many < 2) return;
    const double S = FMath::Min(Soft, (U1 - U0) * .45);
    const TArray<FVector2D> In = S > 0. ? Inner(Plan, S) : TArray<FVector2D>();
    const auto V = [](const FVector2D& P, double U) { return FVector(P.X, U, P.Y); };
    for (int32 I = 0; I + 1 < Many; ++I)
    {
        const FVector2D A = Bend(Plan, I, I), B = Bend(Plan, I + 1, I);
        Face({V(Plan[I], U1 - S), V(Plan[I + 1], U1 - S), V(Plan[I + 1], U0 + S), V(Plan[I], U0 + S)}, Ink, {FVector(A.X, 0., A.Y), FVector(B.X, 0., B.Y), FVector(B.X, 0., B.Y), FVector(A.X, 0., A.Y)});
        if (S <= 0.) continue;
        Face({V(In[I], U1), V(In[I + 1], U1), V(Plan[I + 1], U1 - S), V(Plan[I], U1 - S)}, Ink, {FVector(A.X, 1., A.Y), FVector(B.X, 1., B.Y), FVector(B.X, 1., B.Y), FVector(A.X, 1., A.Y)});
        Face({V(Plan[I], U0 + S), V(Plan[I + 1], U0 + S), V(In[I + 1], U0), V(In[I], U0)}, Ink, {FVector(A.X, -1., A.Y), FVector(B.X, -1., B.Y), FVector(B.X, -1., B.Y), FVector(A.X, -1., A.Y)});
    }
    TArray<FVector> Up, Down;
    for (int32 I = 0; I < Many; ++I)
    {
        if (InkTop != INDEX_NONE) Up.Add(V(S > 0. ? In[Many - 1 - I] : Plan[Many - 1 - I], U1));
        if (InkLow != INDEX_NONE) Down.Add(V(S > 0. ? In[I] : Plan[I], U0));
    }
    Face(Up, InkTop);
    Face(Down, InkLow);
}

void FPalmHouseModel::Ribbon(TConstArrayView<FVector2D> Path, double Thick, double U0, double U1, int32 Ink, int32 InkInside, bool bTop, bool bLow)
{
    if (Path.Num() < 2) return;
    const TArray<FVector2D> In = Inner(Path, Thick);
    const auto V = [](const FVector2D& P, double U) { return FVector(P.X, U, P.Y); };
    for (int32 I = 0; I + 1 < Path.Num(); ++I)
    {
        const FVector2D A = Bend(Path, I, I), B = Bend(Path, I + 1, I);
        Face({V(Path[I], U1), V(Path[I + 1], U1), V(Path[I + 1], U0), V(Path[I], U0)}, Ink, {FVector(A.X, 0., A.Y), FVector(B.X, 0., B.Y), FVector(B.X, 0., B.Y), FVector(A.X, 0., A.Y)});
        if (InkInside != INDEX_NONE) Face({V(In[I + 1], U1), V(In[I], U1), V(In[I], U0), V(In[I + 1], U0)}, InkInside, {FVector(-B.X, 0., -B.Y), FVector(-A.X, 0., -A.Y), FVector(-A.X, 0., -A.Y), FVector(-B.X, 0., -B.Y)});
        if (bTop) Quad(V(In[I], U1), V(In[I + 1], U1), V(Path[I + 1], U1), V(Path[I], U1), Ink);
        if (bLow) Quad(V(Path[I], U0), V(Path[I + 1], U0), V(In[I + 1], U0), V(In[I], U0), Ink);
    }
}

void FPalmHouseModel::Pipe(TConstArrayView<FVector> Way, double R, int32 Sides, int32 Ink)
{
    TArray<FVector> Last, LastN;
    for (int32 I = 0; I < Way.Num(); ++I)
    {
        const FVector A = I > 0 ? (Way[I] - Way[I - 1]).GetSafeNormal() : (Way[I + 1] - Way[I]).GetSafeNormal(), B = I + 1 < Way.Num() ? (Way[I + 1] - Way[I]).GetSafeNormal() : A;
        const FVector D = (A + B).GetSafeNormal();
        const FVector X = (FMath::Abs(D.Y) > .9 ? FVector(1., 0., 0.) ^ D : FVector(0., 1., 0.) ^ D).GetSafeNormal(), Y = D ^ X;
        TArray<FVector> Ring, N;
        for (int32 S = 0; S < Sides; ++S)
        {
            const double Q = UE_DOUBLE_TWO_PI * S / Sides;
            N.Add(X * FMath::Cos(Q) + Y * FMath::Sin(Q));
            Ring.Add(Way[I] + N[S] * R);
        }
        for (int32 S = 0; S < Sides && I > 0; ++S)
        {
            const int32 T = (S + 1) % Sides;
            Face({Last[S], Ring[S], Ring[T], Last[T]}, Ink, {LastN[S], N[S], N[T], LastN[T]});
        }
        Last = Ring;
        LastN = N;
    }
}

void FPalmHouseModel::Bars(TConstArrayView<FVector2D> Path, double Step, double U0, double U1, double Half, int32 Ink, double Inset)
{
    const double Whole = Length(Path) - Inset * 2.;
    const int32 Many = FMath::Max(1, FMath::RoundToInt32(Whole / Step));
    double Done = 0.;
    int32 Next = 0;
    for (int32 I = 0; I + 1 < Path.Num(); ++I)
    {
        const FVector2D D = Path[I + 1] - Path[I];
        const double Long = D.Size();
        for (; Next <= Many && Inset + Whole * Next / Many <= Done + Long + .01; ++Next)
        {
            const FVector2D P = Path[I] + D * ((Inset + Whole * Next / Many - Done) / FMath::Max(Long, .01));
            Box(P.X - Half, P.X + Half, U0, U1, P.Y - Half, P.Y + Half, Ink, Front | Back | Sides);
        }
        Done += Long;
    }
}

void FPalmHouseModel::Lathe(const FVector& Foot, TConstArrayView<FVector2D> Outline, int32 Sides, int32 Ink)
{
    for (int32 I = 0; I + 1 < Outline.Num(); ++I)
    {
        const FVector2D A = Outline[I], B = Outline[I + 1], D = Unit(B - A);        // it goes up: its outside is where the wide is
        for (int32 S = 0; S < Sides; ++S)
        {
            // With the clock as he sees it: from his left over the front to his right.
            const double Q0 = UE_DOUBLE_TWO_PI * S / Sides, Q1 = UE_DOUBLE_TWO_PI * (S + 1) / Sides, X0 = -FMath::Cos(Q0), Y0 = FMath::Sin(Q0), X1 = -FMath::Cos(Q1), Y1 = FMath::Sin(Q1);
            const auto V = [&](const FVector2D& P, double X, double Y) { return Foot + FVector(X * P.X, P.Y, Y * P.X); };
            const FVector N0(X0 * D.Y, -D.X, Y0 * D.Y), N1(X1 * D.Y, -D.X, Y1 * D.Y);
            if (B.X < .01) Face({V(B, X0, Y0), V(A, X1, Y1), V(A, X0, Y0)}, Ink, {N0, N1, N0});
            else if (A.X < .01) Face({V(B, X0, Y0), V(B, X1, Y1), V(A, X0, Y0)}, Ink, {N0, N1, N0});
            else Face({V(B, X0, Y0), V(B, X1, Y1), V(A, X1, Y1), V(A, X0, Y0)}, Ink, {N0, N1, N1, N0});
        }
    }
}

void FPalmHouseModel::Frame(double R, double U, double HalfWide, double HalfHigh, double Bar, double Deep, int32 Ink, double Soft, double Foot)
{
    // Across the bar: up its inner side, round its two edges, down its outer side.
    const FVector2D Cut[] = {{0., 0.}, {0., Deep - Soft}, {Soft, Deep}, {Bar - Soft, Deep}, {Bar, Deep - Soft}, {Bar, 0.}};
    for (int32 I = 0; I < 5; ++I)
    {
        if (Soft <= 0. && I % 2) continue;
        const double E0 = Cut[I].X, E1 = Cut[I + 1].X, O0 = Cut[I].Y, O1 = Cut[I + 1].Y;
        const auto V = [&](int32 X, int32 Y, double E, double O) { return FVector(R + X * (HalfWide + E), U + Y * (HalfHigh + E), Foot + O); };
        Quad(V(-1, 1, E1, O1), V(1, 1, E1, O1), V(1, 1, E0, O0), V(-1, 1, E0, O0), Ink);
        Quad(V(1, 1, E0, O0), V(1, 1, E1, O1), V(1, -1, E1, O1), V(1, -1, E0, O0), Ink);
        Quad(V(-1, -1, E0, O0), V(1, -1, E0, O0), V(1, -1, E1, O1), V(-1, -1, E1, O1), Ink);
        Quad(V(-1, 1, E1, O1), V(-1, 1, E0, O0), V(-1, -1, E0, O0), V(-1, -1, E1, O1), Ink);
    }
}

void FPalmHouseModel::Board(TConstArrayView<FVector2D> Outline, double O0, double O1, int32 Ink, int32 InkSide, bool bBack)
{
    TArray<FVector> Face1, Face0;
    const int32 Many = Outline.Num();
    for (int32 I = 0; I < Many; ++I)
    {
        const FVector2D &A = Outline[I], &B = Outline[(I + 1) % Many];
        Face1.Add(FVector(A.X, A.Y, O1));
        Face0.Add(FVector(Outline[Many - 1 - I].X, Outline[Many - 1 - I].Y, O0));
        Quad(FVector(A.X, A.Y, O0), FVector(B.X, B.Y, O0), FVector(B.X, B.Y, O1), FVector(A.X, A.Y, O1), InkSide);
    }
    Face(Face1, Ink);
    if (bBack) Face(Face0, Ink);
}

void FPalmHouseModel::Solid(double R0, double R1, double U0, double U1, double O0, double O1)
{
    const FVector A = On.At(R0, U0, O0), B = On.At(R1, U1, O1);
    Solids.Emplace(FVector(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Min(A.Z, B.Z)), FVector(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y), FMath::Max(A.Z, B.Z)));
}

TArray<FVector2D> FPalmHouseModel::Round(double R0, double R1, double O0, double O1, double Radius, int32 Steps)
{
    TArray<FVector2D> Made;
    const double R = FMath::Min(Radius, FMath::Min((R1 - R0) * .5, O1 - O0));
    if (O1 - R > O0 + .5) Made.Add(FVector2D(R0, O0));
    for (int32 I = 0; I <= Steps; ++I) { const double Q = UE_DOUBLE_PI * .5 * I / Steps; Made.Add(FVector2D(R0 + R - R * FMath::Cos(Q), O1 - R + R * FMath::Sin(Q))); }
    for (int32 I = 0; I <= Steps; ++I)
    {
        if (I == 0 && R1 - R0 - R * 2. < .5) continue;
        const double Q = UE_DOUBLE_PI * .5 * I / Steps;
        Made.Add(FVector2D(R1 - R + R * FMath::Sin(Q), O1 - R + R * FMath::Cos(Q)));
    }
    if (O1 - R > O0 + .5) Made.Add(FVector2D(R1, O0));
    return Made;
}

double FPalmHouseModel::Length(TConstArrayView<FVector2D> Path)
{
    double Sum = 0.;
    for (int32 I = 0; I + 1 < Path.Num(); ++I) Sum += (Path[I + 1] - Path[I]).Size();
    return Sum;
}
