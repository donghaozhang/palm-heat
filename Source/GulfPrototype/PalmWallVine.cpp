#include "PalmWallVine.h"

#include "Algo/AnyOf.h"
#include "Math/RandomStream.h"

namespace
{
constexpr int32 Cell = FPalmVine::Side / 4;
// Four of each colour, then leaves alone and what lies on the ground, then the long sprays.
constexpr int32 Leaves = 8, Fallen = 10, Sprays = 12;

struct FInk { float R, G, B; };
FInk operator*(const FInk& A, float K) { return {A.R * K, A.G * K, A.B * K}; }
FInk Between(const FInk& A, const FInk& B, float K) { return {FMath::Lerp(A.R, B.R, K), FMath::Lerp(A.G, B.G, K), FMath::Lerp(A.B, B.B, K)}; }

const FInk Petals[2][4] = {{{.80f, .10f, .42f}, {.90f, .20f, .54f}, {.70f, .06f, .36f}, {.95f, .36f, .64f}}, {{.97f, .40f, .18f}, {1.f, .54f, .27f}, {.92f, .29f, .15f}, {1.f, .68f, .40f}}};
const FInk Greens[4] = {{.23f, .40f, .15f}, {.31f, .50f, .20f}, {.16f, .31f, .13f}, {.43f, .57f, .24f}};

/** Lays leaves and petals over each other: each shades what is under it, and has veins, a fold along its middle and a point. */
struct FPen
{
    FPalmPicture& Whole;
    FPalmPicture& Lean;
    FIntPoint Corner;
    FRandomStream Rng;

    static float Half(float U, bool bPetal)
    {
        // How wide it is there: petals are broad in the middle, leaves lower down, and both end in a point.
        if (U <= 0.f || U >= 1.f) return 0.f;
        const float Is = FMath::Pow(U, bPetal ? .62f : .5f) * FMath::Pow(1.f - U, bPetal ? .55f : .8f);
        return Is * (bPetal ? 2.05f : 2.25f);
    }
    void Leaf(const FVector2f& Root, float Turn, float Long, float Wide, const FInk& Ink, bool bPetal)
    {
        const FVector2f Way(FMath::Cos(Turn), FMath::Sin(Turn)), Aside(-Way.Y, Way.X), Middle = Root + Way * (Long * .5f);
        const float Far = Long * .5f + Wide * .5f + 9.f, Fold = Rng.FRandRange(.25f, .6f), Tilt = Rng.FRandRange(-.35f, .35f), Beat = Rng.FRand() * 9.f;
        for (int32 Y = FMath::Max(1, FMath::FloorToInt32(Middle.Y - Far)); Y < FMath::Min(Cell - 1, FMath::CeilToInt32(Middle.Y + Far)); ++Y)
            for (int32 X = FMath::Max(1, FMath::FloorToInt32(Middle.X - Far)); X < FMath::Min(Cell - 1, FMath::CeilToInt32(Middle.X + Far)); ++X)
            {
                FColor& Px = Whole.Px[size_t(Corner.Y + Y) * Whole.Wide + Corner.X + X];
                const FVector2f At(X + .5f - Root.X, Y + .5f - Root.Y);
                const float U = (At.X * Way.X + At.Y * Way.Y) / Long, V = (At.X * Aside.X + At.Y * Aside.Y) / (Wide * .5f);
                const float Cover = U <= 0.f || U >= 1.f ? 0.f : FMath::Clamp((Half(U, bPetal) - FMath::Abs(V)) * Wide * .5f + .5f, 0.f, 1.f);
                if (Cover < 1.f && Px.A)
                {
                    // Its shade on those below: a little lower than itself and soft.
                    const FVector2f Low(At.X - 2.f, At.Y - 5.f);
                    const float Us = FMath::Clamp((Low.X * Way.X + Low.Y * Way.Y) / Long, .04f, .96f), Vs = (Low.X * Aside.X + Low.Y * Aside.Y) / (Wide * .5f), Off = FMath::Abs((Low.X * Way.X + Low.Y * Way.Y) / Long - Us) * Long;
                    const float Dark = 1.f - .5f * FMath::Clamp(((Half(Us, bPetal) - FMath::Abs(Vs)) * Wide * .5f - Off + 7.f) / 9.f, 0.f, 1.f);
                    Px.R = uint8(Px.R * Dark); Px.G = uint8(Px.G * Dark); Px.B = uint8(Px.B * Dark);
                }
                if (Cover <= 0.f) continue;
                // Paper with veins: light along the middle, darker lines that run off it, one half turned away from the light.
                const float Rib = FMath::Exp(-FMath::Square(V * Wide * .5f / (bPetal ? 1.1f : 1.4f))), Off = FMath::Frac(U * (bPetal ? 5.f : 6.f) - FMath::Abs(V) * .9f + Beat), Line = FMath::Exp(-FMath::Square((Off - .5f) * 9.f));
                const float Tone = (.80f + .28f * U) * (V > 0.f ? 1.06f : .92f) * (1.f - (bPetal ? .13f : .10f) * Line) * (1.f + .22f * Rib) * (.95f + .1f * FPalmBrush::Noise(X * .13f, Y * .13f, 11));
                const FInk Is = Between(Ink * Tone, bPetal ? FInk{1.f, .82f, .86f} : FInk{.62f, .72f, .36f}, FMath::Clamp((bPetal ? .10f : .06f) * Rib + (bPetal ? .10f : .05f) * U * U, 0.f, 1.f));
                const float Old = Px.A / 255.f, New = Cover + Old * (1.f - Cover), K = Cover / FMath::Max(.004f, New);
                const auto Mix = [K](uint8 A, float B) { return uint8(FMath::Clamp(FMath::Lerp(A / 255.f, B, K), 0.f, 1.f) * 255.f + .5f); };
                Px = FColor(Mix(Px.R, Is.R), Mix(Px.G, Is.G), Mix(Px.B, Is.B), uint8(New * 255.f + .5f));
                // Bent along the fold, and turned as a whole.
                const float Nv = (V > 0.f ? 1.f : -1.f) * Fold * .6f + V * .35f, Nu = Tilt + (U - .45f) * .7f;
                const FVector2f N = Way * Nu + Aside * Nv;
                FColor& To = Lean.Px[size_t((Corner.Y + Y) / 2) * Lean.Wide + (Corner.X + X) / 2];
                To.R = Mix(To.R, .5f + .5f * FMath::Clamp(N.X, -.85f, .85f)); To.G = Mix(To.G, .5f + .5f * FMath::Clamp(N.Y, -.85f, .85f));
            }
    }
    void Dot(const FVector2f& At, float Radius, const FInk& Ink)
    {
        for (int32 Y = FMath::Max(1, FMath::FloorToInt32(At.Y - Radius)); Y < FMath::Min(Cell - 1, FMath::CeilToInt32(At.Y + Radius)); ++Y)
            for (int32 X = FMath::Max(1, FMath::FloorToInt32(At.X - Radius)); X < FMath::Min(Cell - 1, FMath::CeilToInt32(At.X + Radius)); ++X)
            {
                const float Cover = FMath::Clamp(Radius - FMath::Sqrt(FMath::Square(X + .5f - At.X) + FMath::Square(Y + .5f - At.Y)), 0.f, 1.f);
                FColor& Px = Whole.Px[size_t(Corner.Y + Y) * Whole.Wide + Corner.X + X];
                if (Cover <= 0.f || !Px.A) continue;
                Px = FColor(uint8(FMath::Lerp(float(Px.R), Ink.R * 255.f, Cover)), uint8(FMath::Lerp(float(Px.G), Ink.G * 255.f, Cover)), uint8(FMath::Lerp(float(Px.B), Ink.B * 255.f, Cover)), Px.A);
            }
    }
    /** Three petals round a white floret or two. */
    void Bloom(const FVector2f& At, float Size, int32 Kind)
    {
        const float Turn = Rng.FRand() * UE_TWO_PI;
        const FInk Ink = Between(Petals[Kind][Rng.RandHelper(4)], Petals[Kind][Rng.RandHelper(4)], Rng.FRand()) * Rng.FRandRange(.82f, 1.05f);
        for (int32 K = 0; K < 3; ++K)
            Leaf(At, Turn + K * 2.094f + Rng.FRandRange(-.25f, .25f), Size * Rng.FRandRange(.85f, 1.15f), Size * Rng.FRandRange(.66f, .88f), Ink * Rng.FRandRange(.90f, 1.08f), true);
        for (int32 K = Rng.RandRange(1, 2); K > 0; --K) Dot(At + FVector2f(Rng.FRandRange(-6.f, 6.f), Rng.FRandRange(-6.f, 6.f)), Size * .085f, {.98f, .95f, .82f});
    }
    void Green(const FVector2f& At, float Turn, float Size)
    {
        Leaf(At, Turn, Size, Size * Rng.FRandRange(.5f, .62f), Between(Greens[Rng.RandHelper(4)], Greens[Rng.RandHelper(4)], Rng.FRand()) * Rng.FRandRange(.8f, 1.12f), false);
    }
};
}

void FPalmVine::Paint(FPalmPicture& Whole, FPalmPicture& Lean, int32 Which)
{
    FPen Pen{Whole, Lean, FIntPoint(Which % 4 * Cell, Which / 4 * Cell), FRandomStream(Which * 9176 + 5)};
    FRandomStream& Rng = Pen.Rng;
    constexpr float Mid = Cell * .5f;
    // A place in a round heap: denser in the middle, and its edge is no circle.
    const auto Place = [&](float Most)
    {
        const float Turn = Rng.FRand() * UE_TWO_PI, Edge = Most * (.80f + .2f * FMath::Sin(Turn * 3.f + Which * 1.7f)), Far = FMath::Pow(Rng.FRand(), .62f) * Edge;
        return FVector2f(Mid + FMath::Cos(Turn) * Far, Mid + FMath::Sin(Turn) * Far);
    };
    if (Which < Leaves + 2)
    {
        const bool bFlowers = Which < Leaves;
        for (int32 K = 0; K < (bFlowers ? 34 : 74); ++K) { const FVector2f At = Place(Mid * .80f); Pen.Green(At, FMath::Atan2(At.Y - Mid, At.X - Mid) + Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(50.f, 76.f)); }
        if (bFlowers) for (int32 K = 0; K < 44; ++K) Pen.Bloom(Place(Mid * .80f), Rng.FRandRange(34.f, 48.f), Which / 4);
    }
    else if (Which < Sprays)
        // Single ones, and none that stands up.
        for (int32 K = 0; K < 46; ++K)
        {
            const FVector2f At(Rng.FRandRange(30.f, Cell - 30.f), Rng.FRandRange(30.f, Cell - 30.f));
            if (FVector2f(At.X - Mid, At.Y - Mid).Size() > Mid * Rng.FRandRange(.55f, .98f)) continue;
            const FInk& Ink = Petals[Which - Fallen][Rng.RandHelper(4)];
            Pen.Leaf(At, Rng.FRand() * UE_TWO_PI, Rng.FRandRange(20.f, 32.f), Rng.FRandRange(15.f, 24.f), Between(Ink, {.62f, .44f, .34f}, Rng.FRand() < .3f ? .6f : .1f), true);
        }
    else
    {
        // From the foot of the cell to its top: a stem, leaves along it, and the flowers crowd towards its end.
        const int32 Kind = (Which - Sprays) / 2;
        const float Bow = Rng.FRandRange(-.16f, .16f);
        const auto Stem = [Bow](float T) { return FVector2f(Cell * (.5f + Bow * FMath::Sin(T * 2.6f)), Cell * (.985f - .93f * T)); };
        for (int32 K = 0; K < 60; ++K) { const FVector2f A = Stem(K / 60.f), B = Stem((K + 1.6f) / 60.f); Pen.Leaf(A, FMath::Atan2(B.Y - A.Y, B.X - A.X), (B - A).Size(), 8.f - K * .08f, {.33f, .27f, .16f}, false); }
        for (int32 K = 0; K < 26; ++K) { const float T = (K + .5f) / 26.f; Pen.Green(Stem(T), -UE_PI * .5f + (K & 1 ? 1.f : -1.f) * Rng.FRandRange(.6f, 1.3f), Rng.FRandRange(52.f, 80.f) * (1.1f - .45f * T)); }
        for (int32 K = 0; K < 30; ++K)
        {
            const float T = FMath::Pow((K + Rng.FRand()) / 30.f, .7f) * .96f;
            const FVector2f At = Stem(T);
            Pen.Bloom(At + FVector2f(Rng.FRandRange(-1.f, 1.f) * Cell * (.05f + .13f * FMath::Sin(T * 2.9f)), Rng.FRandRange(-16.f, 16.f)), Rng.FRandRange(30.f, 44.f) * (1.08f - .3f * T), Kind);
        }
    }
}

void FPalmVine::Keep(TArray<TArray<FColor>>& Copies)
{
    const int32 Least = FMath::CeilToInt32(Clip * 255.f);
    double Part = 0.;
    for (int32 M = 0; M < Copies.Num(); ++M)
    {
        int32 Of[256] = {};
        for (const FColor& Px : Copies[M]) ++Of[Px.A];
        if (M == 0) { int32 Seen = 0; for (int32 A = Least; A < 256; ++A) Seen += Of[A]; Part = double(Seen) / Copies[M].Num(); continue; }
        int32 At = 255;
        for (double Sum = Of[255]; At > 24 && Sum < Part * Copies[M].Num(); ) Sum += Of[--At];
        const float Much = float(Least) / At;
        if (Much > 1.f) for (FColor& Px : Copies[M]) Px.A = uint8(FMath::Min(255.f, Px.A * Much + .5f));
    }
}

TArray<FPalmVine> FPalmVine::Of(const FPalmWallStretch& On, float Top, int32 Line, float Much, TConstArrayView<FPalmWallBox> Clear)
{
    constexpr float Every = 1900.f;
    TArray<FPalmVine> All;
    if (Top < 150.f || Much <= 0.f) return All;
    for (int32 I = FMath::FloorToInt32(On.Along / Every); I * Every < On.Along + On.Long; ++I)
    {
        FRandomStream Rng(I * 7919 + Line * 104729);
        for (int32 K = 0; K < 4; ++K) Rng.FRand();
        FPalmVine Is;
        const float Luck = Rng.FRand(), At = (I + Rng.FRandRange(.12f, .88f)) * Every - On.Along;
        Is.Wide = FMath::Lerp(270.f, 800.f, FMath::Pow(Rng.FRand(), 1.4f));
        Is.Up = Rng.FRandRange(34.f, 62.f);
        Is.Down = FMath::Min(Rng.FRandRange(56.f, 128.f), Top - 70.f);
        Is.Out = Rng.FRandRange(28.f, 44.f);
        Is.Kind = Rng.FRand() < .7f ? 0 : 1;
        Is.Seed = I * 131 + Line * 17 + 7;
        if (Luck > .84f * Much || At < 0.f || At >= On.Long) continue;
        // If there is no room for it as it is, a smaller one will do.
        for (int32 Try = 0; Try < 26; ++Try)
        {
            const float Aside = (Try % 13 + 1) / 2 * (Try & 1 ? 75.f : -75.f);
            if (Try == 13) Is.Wide = FMath::Max(230.f, Is.Wide * .5f);
            if (On.Long < Is.Wide + 12.f) continue;
            Is.R = FMath::Clamp(At + Aside, Is.Wide * .5f + 6.f, On.Long - Is.Wide * .5f - 6.f);
            const FPalmWallBox Its = Is.Box(Top);
            const auto IsIn = [&Its](const FPalmWallBox& No) { return No.Meets(Its, 12.f); };
            if (On.Gaps.ContainsByPredicate(IsIn) || On.Not.ContainsByPredicate(IsIn) || Algo::AnyOf(Clear, IsIn) || All.ContainsByPredicate([&](const FPalmVine& B) { return FMath::Abs(B.R - Is.R) < (B.Wide + Is.Wide) * .5f; })) continue;
            All.Add(Is);
            break;
        }
    }
    return All;
}

void FPalmVine::Grow(TArray<FCorner>& To, const FPalmWallStretch& On, float Top) const
{
    FRandomStream Rng(Seed);
    float Beat[4];
    for (float& Each : Beat) Each = Rng.FRand() * UE_TWO_PI;
    const auto Wave = [&Beat](float X, int32 I) { return FMath::Clamp(.5f + .33f * FMath::Sin(X * 2.6f + Beat[I]) + .2f * FMath::Sin(X * 6.7f + Beat[I] * 1.9f), 0.f, 1.f); };
    const auto Edge = [&](float X) { return FMath::Pow(FMath::Max(0.f, 1.f - FMath::Pow(FMath::Abs(X), 2.2f)), .55f); };
    const auto Hem = [&](float X) { return Down * (.26f + .46f * Wave(X, 1)) * Edge(X) + 7.f; };
    // X: along the wall, from -1 to 1; S: from 0 behind it over its top to 1, where it ends before it.
    const auto Place = [&](float X, float S, FVector3f& P, FVector3f& N)
    {
        const float E = Edge(X), High = Up * (.5f + .7f * Wave(X, 0)) * E + 5.f, Fat = Out * (.6f + .55f * Wave(X, 2)) * (.3f + .7f * E);
        const FVector2f A(-24.f, -8.f), B(-20.f, High * 1.35f), C(Fat * 1.9f, High * 1.05f), D(Fat * .55f, -Hem(X));
        const float Q = 1.f - S;
        const FVector2f At = A * (Q * Q * Q) + B * (3.f * Q * Q * S) + C * (3.f * Q * S * S) + D * (S * S * S), Way = ((B - A) * (Q * Q) + (C - B) * (2.f * Q * S) + (D - C) * (S * S)).GetSafeNormal();
        P = FVector3f(R + X * Wide * .5f, Top + At.Y, At.X);
        N = FVector3f(X * FMath::Abs(X) * .8f, Way.X, -Way.Y).GetSafeNormal();
    };
    // Before the wall nothing sinks into it: it is pressed flat there.
    const auto Before = [Top](FVector3f P, float Middle) { if (P.Y < Top && Middle > -4.f) P.Z = FMath::Max(P.Z, 2.f); return P; };
    const auto Quad = [&To](const FCorner& A, const FCorner& B, const FCorner& C, const FCorner& D) { for (const FCorner* const Each : {&A, &B, &C, &D}) To.Add(*Each); };
    const auto Uv = [](int32 Which, float U, float V) { constexpr float Rim = 1.5f / Cell; return FVector2f((Which % 4 + FMath::Lerp(Rim, 1.f - Rim, U)) * .25f, (Which / 4 + FMath::Lerp(Rim, 1.f - Rim, V)) * .25f); };
    const auto Card = [&](int32 Which, const FVector3f& P, const FVector3f& N, float Half, float Loose, float Free, float Light)
    {
        // It looks about as the bush does there, and more towards the street than not: what lies flat on the top he would see from its edge.
        const FVector3f F = (N + FVector3f(0.f, 0.f, .8f * FMath::Max(0.f, N.Y)) + FVector3f(Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-1.f, 1.f), Rng.FRandRange(-.4f, 1.f)) * Loose).GetSafeNormal();
        const float Turn = Rng.FRand() * UE_TWO_PI, Own = Rng.FRand();
        const FVector3f Any = FMath::Abs(F.Y) < .9f ? FVector3f(0.f, 1.f, 0.f) : FVector3f(1.f, 0.f, 0.f), S0 = FVector3f::CrossProduct(Any, F).GetSafeNormal(), S1 = FVector3f::CrossProduct(F, S0);
        const FVector3f Right = S0 * FMath::Cos(Turn) + S1 * FMath::Sin(Turn), High = FVector3f::CrossProduct(F, Right);
        const bool bFlip = Rng.FRand() < .5f;
        FCorner Is[4];
        for (int32 K = 0; K < 4; ++K)
        {
            const float X = K == 1 || K == 2 ? 1.f : -1.f, Y = K < 2 ? 1.f : -1.f;
            const FVector3f Off = Right * X + High * Y;
            Is[K] = {Before(P + Off * Half, P.Z), (N * .8f + F * .25f + Off * .3f).GetSafeNormal(), Uv(Which, bFlip ? .5f - X * .5f : .5f + X * .5f, .5f - Y * .5f), Free, Light, Own};
        }
        Quad(Is[0], Is[1], Is[2], Is[3]);
    };
    const int32 Across = FMath::Max(5, FMath::RoundToInt32(Wide / 27.f)), Along = FMath::Max(5, FMath::RoundToInt32((Up * 1.3f + Out + Down * .55f + 22.f) / 22.f));
    // It lies on the wall and is thick: between its flowers one looks into dark leaves and not at the sky behind.
    for (int32 I = 0; I < Across * 3 / 2; ++I)
    {
        const float X = FMath::Clamp((I + Rng.FRand()) / (Across * 1.5f) * 2.f - 1.f, -.95f, .95f), E = Edge(X), High = Up * (.5f + .7f * Wave(X, 0)) * E;
        Card(Leaves + Rng.RandHelper(2), FVector3f(R + X * Wide * .5f, Top + High * Rng.FRandRange(.12f, .55f), Rng.FRandRange(-6.f, 6.f)), FVector3f(0.f, .3f, .954f), Rng.FRandRange(22.f, 31.f) * (.6f + .4f * E), .22f, .05f, Rng.FRandRange(.3f, .45f));
    }
    for (int32 I = 0; I < Across; ++I)
        for (int32 J = 0; J < Along; ++J)
        {
            const float X = FMath::Clamp(((I + Rng.FRand()) / Across * 2.f - 1.f) * 1.02f, -.985f, .985f), S = .1f + .9f * (J + Rng.FRand()) / Along;
            FVector3f P, N;
            Place(X, S, P, N);
            const float Hang = FMath::Clamp((S - .6f) * 2.f, 0.f, 1.f);
            // Leaves in its depth, where little light comes, and flowers before them. Underneath they are few.
            if (Rng.FRand() < .55f) Card(Leaves + Rng.RandHelper(2), P - N * Rng.FRandRange(8.f, 14.f), N, Rng.FRandRange(22.f, 30.f), .35f, .12f, Rng.FRandRange(.42f, .62f));
            const bool bGreen = Rng.FRand() < .2f + .12f * (1.f - S);
            Card(bGreen ? Leaves + Rng.RandHelper(2) : Kind * 4 + Rng.RandHelper(4), P + N * Rng.FRandRange(-4.f, 7.f), N, Rng.FRandRange(18.f, 27.f) * (1.f - .15f * Hang), .5f, .25f + .55f * Hang, Rng.FRandRange(.78f, 1.f) * (1.f - .12f * Hang));
        }
    // The sprays: some up and out, until their own weight bends them down, and the others hang from its hem, each as long as it likes.
    for (int32 K = FMath::RoundToInt32(Wide / 34.f); K > 0; --K)
    {
        const bool bHangs = K % 5 > 1;
        const float X = Rng.FRandRange(-.95f, .95f), S = bHangs ? Rng.FRandRange(.74f, .98f) : Rng.FRandRange(.16f, .52f), Own = Rng.FRand();
        const float Long = bHangs ? FMath::Max(34.f, (Down * 1.05f * FMath::Sqrt(Edge(X)) - Hem(X)) * Rng.FRandRange(.55f, 1.15f)) : Rng.FRandRange(42.f, 84.f), Bent = bHangs ? .08f : .5f;
        FVector3f P, N;
        Place(X, S, P, N);
        const FVector3f Way = (bHangs ? FVector3f(Rng.FRandRange(-.28f, .28f), -1.f, Rng.FRandRange(.02f, .16f)) : N + FVector3f(Rng.FRandRange(-.8f, .8f) + X * .5f, .45f, Rng.FRandRange(0.f, .35f))).GetSafeNormal();
        const FVector3f Aside = FVector3f::CrossProduct(Way, FVector3f(0.f, .35f, 1.f)).GetSafeNormal();
        const int32 Which = Sprays + Kind * 2 + Rng.RandHelper(2);
        FCorner Row[2];
        for (int32 Part = 0; Part <= 3; ++Part)
        {
            const float T = Part / 3.f;
            const FVector3f At = P - N * 8.f + Way * (Long * T) - FVector3f(0.f, Long * Bent * T * T, 0.f), Look = (N + FVector3f(0.f, .3f, .4f)).GetSafeNormal();
            FCorner Next[2];
            for (int32 E = 0; E < 2; ++E) Next[E] = {Before(At + Aside * (Long * .36f * (E ? 1.f : -1.f)), P.Z), (Look + Aside * (E ? .4f : -.4f)).GetSafeNormal(), Uv(Which, E ? 1.f : 0.f, 1.f - T), .3f + .7f * T, .9f, Own};
            if (Part) Quad(Next[0], Next[1], Row[1], Row[0]);
            Row[0] = Next[0];
            Row[1] = Next[1];
        }
    }
    // What has fallen lies where the wind leaves it: near the wall most of all.
    if (On.Ground.Num() < 2) return;
    for (int32 K = FMath::RoundToInt32(Wide / 85.f); K > 0; --K)
    {
        const float Half = Rng.FRandRange(26.f, 44.f), X = R + Rng.FRandRange(-.62f, .62f) * Wide, O = Half + 5.f + 90.f * FMath::Square(Rng.FRand()), Turn = Rng.FRand() * UE_TWO_PI;
        if (X < Half || X > On.Long - Half) continue;
        const float Is = X / On.Long * (On.Ground.Num() - 1);
        const int32 I = FMath::Clamp(FMath::FloorToInt32(Is), 0, On.Ground.Num() - 2);
        const FVector2f &A = On.Ground[I], &B = On.Ground[I + 1];
        if (A.X <= FPalmWallStretch::Nowhere || B.X <= FPalmWallStretch::Nowhere) continue;
        const auto Lies = [&](float Rx, float Ox) { const float T = Rx / On.Long * (On.Ground.Num() - 1) - I; return FMath::Lerp(FMath::Lerp(A.X, B.X, T), FMath::Lerp(A.Y, B.Y, T), Ox / FPalmWallStretch::Reach) + .7f; };
        FCorner Its[4];
        for (int32 C = 0; C < 4; ++C)
        {
            const float Dx = C == 1 || C == 2 ? 1.f : -1.f, Dy = C < 2 ? -1.f : 1.f, Rx = X + (Dx * FMath::Cos(Turn) - Dy * FMath::Sin(Turn)) * Half, Ox = O + (Dx * FMath::Sin(Turn) + Dy * FMath::Cos(Turn)) * Half;
            Its[C] = {FVector3f(Rx, Lies(Rx, Ox), Ox), FVector3f(0.f, 1.f, 0.f), Uv(Fallen + Kind, Dx * .5f + .5f, Dy * .5f + .5f), 0.f, .95f, 0.f};
        }
        Quad(Its[0], Its[1], Its[2], Its[3]);
    }
}
