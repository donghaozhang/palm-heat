#include "PalmYardPaint.h"

namespace
{
float Dice(int32 X, int32 Y, int32 Cells, uint32 Seed)
{
    uint32 H = uint32((X % Cells + Cells) % Cells) * 374761393u + uint32((Y % Cells + Cells) % Cells) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffff) / 65535.f;
}

// Smooth noise, 0 to 1. U and V run from 0 to 1 over the picture.
float Cloud(float U, float V, int32 Cells, uint32 Seed)
{
    const float X = U * Cells, Y = V * Cells;
    const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y);
    const float Fx = X - I, Fy = Y - J, A = Fx * Fx * (3.f - 2.f * Fx), B = Fy * Fy * (3.f - 2.f * Fy);
    return FMath::Lerp(FMath::Lerp(Dice(I, J, Cells, Seed), Dice(I + 1, J, Cells, Seed), A), FMath::Lerp(Dice(I, J + 1, Cells, Seed), Dice(I + 1, J + 1, Cells, Seed), A), B);
}

float Clouds(float U, float V, int32 Cells, int32 Coats, uint32 Seed)
{
    float Sum = 0.f, Share = .5f, All = 0.f;
    for (int32 K = 0; K < Coats; ++K, Cells *= 2, Share *= .55f)
    {
        Sum += Cloud(U, V, Cells, Seed + K * 17) * Share;
        All += Share;
    }
    return Sum / All;
}

// Stones that lie close: how far to the nearest middle and to the next one, in cells, and which stone it is.
struct FStone { float Near = 9.f, Next = 9.f, Its = 0.f; };
FStone Stones(float U, float V, int32 Cells, uint32 Seed)
{
    FStone S;
    const float X = U * Cells, Y = V * Cells;
    const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y);
    for (int32 Q = -1; Q <= 1; ++Q)
        for (int32 P = -1; P <= 1; ++P)
        {
            const float Dx = I + P + .1f + .8f * Dice(I + P, J + Q, Cells, Seed) - X, Dy = J + Q + .1f + .8f * Dice(I + P, J + Q, Cells, Seed + 1) - Y, D = FMath::Sqrt(Dx * Dx + Dy * Dy);
            if (D < S.Near) { S.Next = S.Near; S.Near = D; S.Its = Dice(I + P, J + Q, Cells, Seed + 2); }
            else if (D < S.Next) S.Next = D;
        }
    return S;
}

uint8 Byte(float F) { return uint8(FMath::Clamp(FMath::RoundToInt32(F * 255.f), 0, 255)); }

void Shrink(FPalmYardPaint::FCopies& Copies, int32 Side)
{
    for (Side /= 2; Side > 0; Side /= 2)
    {
        TArray<FColor> To;
        To.SetNumUninitialized(Side * Side);
        const TArray<FColor>& From = Copies.Last();
        for (int32 Y = 0; Y < Side; ++Y)
            for (int32 X = 0; X < Side; ++X)
            {
                const FColor &A = From[Y * 4 * Side + X * 2], &B = From[Y * 4 * Side + X * 2 + 1], &C = From[(Y * 2 + 1) * Side * 2 + X * 2], &D = From[(Y * 2 + 1) * Side * 2 + X * 2 + 1];
                To[Y * Side + X] = FColor(uint8((A.R + B.R + C.R + D.R + 2) / 4), uint8((A.G + B.G + C.G + D.G + 2) / 4), uint8((A.B + B.B + C.B + D.B + 2) / 4), uint8((A.A + B.A + C.A + D.A + 2) / 4));
            }
        Copies.Add(MoveTemp(To));
    }
}

// Short strokes, the later ones over the earlier: Px is a square picture that meets itself.
void Stroke(TArray<float>& Px, int32 Side, float X, float Y, float Dx, float Dy, int32 Long, float Wide, float From, float To)
{
    for (int32 I = 0; I < Long; ++I)
    {
        const float T = float(I) / Long, W = Wide * (1.f - .75f * T), Cx = X + Dx * I, Cy = Y + Dy * I, Ink = FMath::Lerp(From, To, T);
        const int32 R = FMath::CeilToInt32(W);
        for (int32 Q = -R; Q <= R; ++Q)
            for (int32 P = -R; P <= R; ++P)
            {
                const int32 Ix = FMath::FloorToInt32(Cx) + P, Iy = FMath::FloorToInt32(Cy) + Q;
                const float D = FMath::Sqrt(FMath::Square(Ix + .5f - Cx) + FMath::Square(Iy + .5f - Cy)), Cover = FMath::Clamp(W + .5f - D, 0.f, 1.f);
                float& Is = Px[(Iy & (Side - 1)) * Side + (Ix & (Side - 1))];
                Is = FMath::Lerp(Is, Ink, Cover);
            }
    }
}
}

void FPalmYardPaint::Paint()
{
    constexpr int32 Wrap = Side - 1;
    FRandomStream Luck(16);
    TArray<float> Grit, Pebble, Blade, Cement, Hard, Loose;
    for (TArray<float>* const Each : {&Grit, &Pebble, &Blade, &Cement, &Hard, &Loose}) Each->SetNumZeroed(Side * Side);
    for (int32 Y = 0; Y < Side; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            const int32 I = Y * Side + X;
            const float U = (X + .5f) / Side, V = (Y + .5f) / Side;
            // Asphalt: small stones of every grey in tar, some of them worn bright.
            const FStone A = Stones(U, V, 220, 3);
            const float Round = FMath::Clamp(1.f - A.Near * 1.5f, 0.f, 1.f);
            Grit[I] = .30f + .34f * Round * (.4f + A.Its) + .16f * (Cloud(U, V, 40, 5) - .5f) + (A.Its > .9f ? .30f * Round : 0.f) + .10f * Cloud(U, V, 420, 7);
            // Gravel, two sizes in each other.
            const FStone B = Stones(U, V, 74, 11), C = Stones(U, V, 170, 13);
            const float Gap = FMath::Clamp((B.Next - B.Near) * 4.f, 0.f, 1.f), Gap2 = FMath::Clamp((C.Next - C.Near) * 4.f, 0.f, 1.f), Big = B.Its > .42f ? 1.f : 0.f;
            const float High = Big > 0.f ? Gap * (.55f + .45f * (1.f - B.Near)) : Gap2 * .45f;
            Pebble[I] = Big > 0.f ? Gap * (.28f + .62f * B.Its) + .06f * Cloud(U, V, 300, 17) : Gap2 * (.20f + .52f * C.Its);
            Cement[I] = .5f + (Clouds(U, V, 5, 4, 19) - .5f) * .9f + (Cloud(U, V, 330, 23) - .5f) * .22f - FMath::Max(0.f, Cloud(U, V, 120, 29) - .87f) * 2.4f;
            Hard[I] = Round * .9f + Cloud(U, V, 330, 23) * .5f + Clouds(U, V, 24, 2, 31) * .8f;
            Loose[I] = High * 2.6f;
            Blade[I] = .16f + .14f * Cloud(U, V, 30, 37);
        }
    // Grass: blades that lie over each other, the light ones on top.
    constexpr int32 Blades = 30000;
    for (int32 I = 0; I < Blades; ++I)
    {
        const float A = Luck.FRandRange(0.f, UE_TWO_PI), Lit = float(I) / Blades;
        Stroke(Blade, Side, Luck.FRandRange(0.f, float(Side)), Luck.FRandRange(0.f, float(Side)), FMath::Cos(A), FMath::Sin(A), Luck.RandRange(12, 34), Luck.FRandRange(.9f, 1.9f),
            .12f + .30f * Lit, .20f + .50f * Lit + Luck.FRandRange(-.12f, .30f));
    }

    TArray<FColor>& T0 = Tone.AddDefaulted_GetRef();
    TArray<FColor>& B0 = Bend.AddDefaulted_GetRef();
    T0.SetNumUninitialized(Side * Side);
    B0.SetNumUninitialized(Side * Side);
    for (int32 Y = 0; Y < Side; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            const int32 I = Y * Side + X, R = Y * Side + ((X + 1) & Wrap), L = Y * Side + ((X - 1) & Wrap), D = ((Y + 1) & Wrap) * Side + X, Up = ((Y - 1) & Wrap) * Side + X;
            T0[I] = FColor(Byte(Grit[I]), Byte(Pebble[I]), Byte(Blade[I]), Byte(Cement[I]));
            const auto Soft = [&](int32 P) { return Loose[P] + Blade[P] * 1.6f; };
            B0[I] = FColor(Byte(.5f - (Hard[R] - Hard[L]) * .34f), Byte(.5f - (Hard[D] - Hard[Up]) * .34f), Byte(.5f - (Soft(R) - Soft(L)) * .42f), Byte(.5f - (Soft(D) - Soft(Up)) * .42f));
        }
    Shrink(Tone, Side);
    Shrink(Bend, Side);

    // Cracks wander, and split now and then.
    TArray<float> Crack;
    Crack.SetNumZeroed(Side * Side);
    struct FWay { float X, Y, A; int32 Left; float Wide; };
    TArray<FWay> Ways;
    for (int32 I = 0; I < 15; ++I) Ways.Add({Luck.FRandRange(0.f, float(Side)), Luck.FRandRange(0.f, float(Side)), Luck.FRandRange(0.f, UE_TWO_PI), Luck.RandRange(130, 520), Luck.FRandRange(.5f, 1.1f)});
    for (int32 I = 0; I < Ways.Num() && I < 90; ++I)
    {
        FWay Is = Ways[I];
        for (; Is.Left > 0; Is.Left -= 4)
        {
            Is.A += Luck.FRandRange(-.42f, .42f);
            Stroke(Crack, Side, Is.X, Is.Y, FMath::Cos(Is.A), FMath::Sin(Is.A), 5, Is.Wide * Luck.FRandRange(.6f, 1.2f), 1.f, .9f);
            Is.X += FMath::Cos(Is.A) * 4.f;
            Is.Y += FMath::Sin(Is.A) * 4.f;
            if (Luck.FRand() < .022f) Ways.Add({Is.X, Is.Y, Is.A + (Luck.FRand() < .5f ? -1.f : 1.f) * Luck.FRandRange(.5f, 1.3f), Is.Left / 2, Is.Wide * .8f});
        }
    }
    // Stains: drops, puddles that dried, a few round ones.
    TArray<float> Spot;
    Spot.SetNumZeroed(Side * Side);
    for (int32 I = 0; I < 150; ++I)
    {
        const float X = Luck.FRandRange(0.f, float(Side)), Y = Luck.FRandRange(0.f, float(Side)), R = I < 16 ? Luck.FRandRange(18.f, 46.f) : Luck.FRandRange(2.f, 10.f), Ink = Luck.FRandRange(.35f, 1.f);
        const int32 Reach = FMath::CeilToInt32(R * 1.35f);
        for (int32 Q = -Reach; Q <= Reach; ++Q)
            for (int32 P = -Reach; P <= Reach; ++P)
            {
                const int32 Ix = FMath::FloorToInt32(X) + P, Iy = FMath::FloorToInt32(Y) + Q;
                const float U = float(Ix & Wrap) / Side, V = float(Iy & Wrap) / Side, D = FMath::Sqrt(float(P * P + Q * Q)) / (R * (.72f + .56f * Cloud(U, V, 60, 41)));
                float& Is = Spot[(Iy & Wrap) * Side + (Ix & Wrap)];
                Is = FMath::Max(Is, Ink * FMath::Clamp((1.f - D) * 3.f, 0.f, 1.f));
            }
    }
    TArray<FColor>& L0 = Large.AddDefaulted_GetRef();
    L0.SetNumUninitialized(Side * Side);
    for (int32 Y = 0; Y < Side; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            const int32 I = Y * Side + X;
            const float U = (X + .5f) / Side, V = (Y + .5f) / Side, C0 = .5f + (Clouds(U, V, 4, 6, 43) - .5f) * 1.7f, C1 = .5f + (Clouds(U, V, 3, 6, 53) - .5f) * 1.7f;
            L0[I] = FColor(Byte(C0), Byte(Crack[I]), Byte(FMath::Max(.42f * Clouds(U, V, 6, 5, 61) + .12f, Spot[I])), Byte(C1));
        }
    Shrink(Large, Side);

    // Water: waves that run every way and fit into the picture, and the web that their light makes on the bottom.
    constexpr int32 Waves = 26;
    float Kx[Waves], Ky[Waves], At[Waves], High[Waves];
    for (int32 I = 0; I < Waves; ++I)
    {
        const float A = Luck.FRandRange(0.f, UE_TWO_PI), K = I < 10 ? Luck.FRandRange(3.f, 9.f) : Luck.FRandRange(9.f, 28.f);
        Kx[I] = float(FMath::RoundToInt32(FMath::Cos(A) * K)) * UE_TWO_PI;
        Ky[I] = float(FMath::RoundToInt32(FMath::Sin(A) * K)) * UE_TWO_PI;
        At[I] = Luck.FRandRange(0.f, UE_TWO_PI);
        High[I] = 1.f / FMath::Pow(FMath::Max(2.f, FMath::Sqrt(Kx[I] * Kx[I] + Ky[I] * Ky[I]) / UE_TWO_PI), 1.25f);
    }
    TArray<FColor>& R0 = Ripple.AddDefaulted_GetRef();
    R0.SetNumUninitialized(RippleSide * RippleSide);
    for (int32 Y = 0; Y < RippleSide; ++Y)
        for (int32 X = 0; X < RippleSide; ++X)
        {
            const float U = (X + .5f) / RippleSide, V = (Y + .5f) / RippleSide;
            float Dx = 0.f, Dy = 0.f;
            for (int32 I = 0; I < Waves; ++I)
            {
                const float C = FMath::Cos(Kx[I] * U + Ky[I] * V + At[I]) * High[I] / UE_TWO_PI;
                Dx += Kx[I] * C;
                Dy += Ky[I] * C;
            }
            // The light gathers in lines between cells that are never quite round.
            const float Bu = U + .012f * (Cloud(U, V, 9, 67) - .5f), Bv = V + .012f * (Cloud(U, V, 9, 71) - .5f);
            const FStone A = Stones(Bu, Bv, 9, 73), B = Stones(Bu, Bv, 15, 79);
            const float Web = FMath::Exp(-(A.Next - A.Near) * 7.5f) + .55f * FMath::Exp(-(B.Next - B.Near) * 8.5f);
            R0[Y * RippleSide + X] = FColor(Byte(.5f + Dx * .16f), Byte(.5f + Dy * .16f), Byte(.12f + .74f * Web), 255);
        }
    Shrink(Ripple, RippleSide);

    // Wire woven into squares that stand on their corner. Four of them side by side make the picture.
    TArray<FColor>& N0 = Net.AddDefaulted_GetRef();
    N0.SetNumUninitialized(NetSide * NetSide);
    float Kept = 0.f;
    for (int32 Y = 0; Y < NetSide; ++Y)
        for (int32 X = 0; X < NetSide; ++X)
        {
            const float U = (X + .5f) / NetSide * 4.f, V = (Y + .5f) / NetSide * 4.f, P = FMath::Abs(FMath::Frac(U + V) - .5f), Q = FMath::Abs(FMath::Frac(U - V + 8.f) - .5f), D = FMath::Min(P, Q) * NetSide / 4.f * .7071f;
            const float Is = FMath::Clamp(1.75f - D, 0.f, 1.f), Lit = .62f + .34f * FMath::Clamp(1.f - D / 1.8f, 0.f, 1.f);
            N0[Y * NetSide + X] = FColor(Byte(Lit), Byte(Lit * 1.02f), Byte(Lit * 1.03f), Byte(Is));
            Kept += Is > .34f ? 1.f : 0.f;
        }
    Kept /= NetSide * NetSide;
    Shrink(Net, NetSide);
    // The first small picture keeps as much wire as the great one has. In the next ones there is none: a wire is thinner than a dot there, and would be black specks that crawl over the houses behind.
    TArray<uint8> Sorted;
    for (const FColor& C : Net[1]) Sorted.Add(C.A);
    Sorted.Sort([](uint8 A, uint8 B) { return A > B; });
    const float Edge = FMath::Max(1.f, float(Sorted[FMath::Min(Sorted.Num() - 1, FMath::FloorToInt32(Kept * Sorted.Num()))]));
    for (int32 K = 1; K < Net.Num(); ++K)
        for (FColor& C : Net[K]) C.A = K > 1 ? 0 : uint8(FMath::Min(255.f, C.A * .34f * 255.f / Edge));
}
