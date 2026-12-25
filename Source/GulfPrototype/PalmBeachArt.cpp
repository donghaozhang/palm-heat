#include "PalmBeachArt.h"
#include "PalmShopArt.h"

namespace PalmBeachArt
{
namespace
{
const TCHAR* const AllWords[] = {TEXT("LIFEGUARD"), TEXT("SURF RENTAL"), TEXT("1"), TEXT("2"), TEXT("3"), TEXT("4"), TEXT("5"), TEXT("6")};

uint32 Stir(uint32 X)
{
    X = (X ^ (X >> 16)) * 0x7feb352du;
    X = (X ^ (X >> 15)) * 0x846ca68bu;
    return X ^ (X >> 16);
}
float Dice(int32 X, int32 Y, uint32 Seed) { return float(Stir(uint32(X) * 73856093u ^ uint32(Y) * 19349663u ^ Seed * 83492791u) & 0xffffff) / 16777215.f; }

// Smooth, from 0 to 1, and along Y the same again after Round steps.
float Rolls(float X, float Y, int32 Round, uint32 Seed)
{
    const int32 X0 = FMath::FloorToInt32(X), Y0 = FMath::FloorToInt32(Y);
    const float Fx = X - X0, Fy = Y - Y0, Sx = Fx * Fx * (3.f - 2.f * Fx), Sy = Fy * Fy * (3.f - 2.f * Fy);
    const int32 Ya = ((Y0 % Round) + Round) % Round, Yb = (Ya + 1) % Round;
    return FMath::Lerp(FMath::Lerp(Dice(X0, Ya, Seed), Dice(X0 + 1, Ya, Seed), Sx), FMath::Lerp(Dice(X0, Yb, Seed), Dice(X0 + 1, Yb, Seed), Sx), Sy);
}
float Step(float From, float To, float X)
{
    const float T = FMath::Clamp((X - From) / (To - From), 0.f, 1.f);
    return T * T * (3.f - 2.f * T);
}

// Layers one over the other that are later laid on the sand as one. It has no end along Y.
struct FSheet
{
    int32 Wide, High;
    TArray<FLinearColor> Px;        // colour times cover, and cover

    FSheet(int32 InWide, int32 InHigh) : Wide(InWide), High(InHigh) { Px.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), Wide * High); }
    void Lay(int32 X, int32 Y, const FLinearColor& Ink, float Cover)
    {
        if (X < 0 || X >= Wide || Cover <= .002f) return;
        FLinearColor& P = Px[(((Y % High) + High) % High) * Wide + X];
        const float A = FMath::Min(Cover, 1.f), Left = 1.f - A;
        P = FLinearColor(P.R * Left + Ink.R * A, P.G * Left + Ink.G * A, P.B * Left + Ink.B * A, P.A * Left + A);
    }
    void Into(FPalmPicture& Out, const FLinearColor& Bare) const
    {
        // Where nothing lies there is the colour of sand, or the edges of the rest would turn dark.
        const auto Byte = [](float Is) { return uint8(FMath::Clamp(Is * 255.f + .5f, 0.f, 255.f)); };
        Out.Start(Wide, High, FColor(Byte(Bare.R), Byte(Bare.G), Byte(Bare.B), 0));
        for (int32 I = 0; I < Px.Num(); ++I)
            if (const FLinearColor& P = Px[I]; P.A > .004f) Out.Px[I] = FColor(Byte(P.R / P.A), Byte(P.G / P.A), Byte(P.B / P.A), Byte(P.A));
    }
    /** One foot, in points: a dent, and the sand it has pushed up beside. */
    void Print(float X, float Y, const FVector2f& Way, float Long, float Much, const FLinearColor& Dent, const FLinearColor& Rim)
    {
        const int32 R = FMath::CeilToInt32(Long * 1.9f);
        for (int32 Iy = -R; Iy <= R; ++Iy)
            for (int32 Ix = -R; Ix <= R; ++Ix)
            {
                const int32 Px0 = FMath::FloorToInt32(X) + Ix, Py0 = FMath::FloorToInt32(Y) + Iy;
                const float Dx = Px0 + .5f - X, Dy = Py0 + .5f - Y, Along = (Dx * Way.X + Dy * Way.Y) / Long, Side = (Dy * Way.X - Dx * Way.Y) / (Long * .44f);
                const float Out = FMath::Sqrt(Along * Along + Side * Side);
                Lay(Px0, Py0, Rim, Much * .45f * Step(1.f, 1.2f, Out) * (1.f - Step(1.3f, 1.8f, Out)));
                Lay(Px0, Py0, Dent, Much * (1.f - Step(.7f, 1.15f, Out)));
            }
    }
};

const FLinearColor Cream(.88f, .81f, .67f), Damp(.52f, .455f, .37f), Wet(.345f, .305f, .26f), Dent(.42f, .34f, .245f), Rim(.90f, .83f, .70f), Weed(.235f, .19f, .105f), Foam(.95f, .95f, .92f);

void Name(FPalmBrush& B, const FPalmLetters& Letters, const TCHAR* Text, const FLinearColor& Board, const FLinearColor& Ink)
{
    B.Fill(Board, Board * .94f);
    B.Frame(.012f, .05f, .988f, .95f, .035f, Ink, .06f);
    B.Word(Letters, Text, .06f, .20f, .94f, .80f, Ink, true);
    B.Grain(.10f, .09f, 5u);
}

void Towel(FPalmBrush& B, int32 I)
{
    const FLinearColor White = PalmRgb(0xF4EFE2);
    if (I == 0)
    {
        // Stripes across.
        B.Fill(PalmRgb(0x1F9E9A), PalmRgb(0x1F9E9A));
        for (int32 K = 0; K < 5; ++K) B.Box(0.f, .06f + K * .19f, 1.f, .13f + K * .19f, White);
        for (int32 K = 0; K < 5; ++K) B.Box(0.f, .155f + K * .19f, 1.f, .17f + K * .19f, PalmRgb(0xF7C948));
    }
    else if (I == 1)
    {
        // The sun goes down behind three waves.
        B.Fill(PalmRgb(0xF2644C), PalmRgb(0xF9A63A));
        B.Disc(.5f, .42f, .17f, .17f, PalmRgb(0xFBE07A));
        for (int32 K = 0; K < 3; ++K)
        {
            TArray<FVector2f> Wave;
            for (int32 N = 0; N <= 8; ++N) Wave.Add(FVector2f(-.28f + N * .07f, N % 2 ? -.02f : .02f));
            B.Path(Wave, .5f, .60f + K * .10f, 1.f, .045f, K == 1 ? White : PalmRgb(0x17286B));
        }
        B.Frame(0.f, 0.f, 1.f, 1.f, .02f, PalmRgb(0x17286B));
    }
    else if (I == 2)
    {
        // Big flowers.
        B.Fill(PalmRgb(0x24439A), PalmRgb(0x24439A));
        for (int32 K = 0; K < 7; ++K)
        {
            const float X = .22f + (K % 2) * .52f + (K % 3) * .05f, Y = .08f + K * .143f;
            for (int32 N = 0; N < 5; ++N) { const float A = N * 1.2566f + K; B.Disc(X + FMath::Cos(A) * .14f, Y + FMath::Sin(A) * .07f, .055f, .055f, K % 2 ? PalmRgb(0xF27BA8) : White); }
            B.Disc(X, Y, .03f, .03f, PalmRgb(0xF7D038));
        }
    }
    else
    {
        // Checks, with a fringe.
        B.Fill(White, White);
        for (int32 Y = 0; Y < 10; ++Y) for (int32 X = 0; X < 5; ++X) if ((X + Y) % 2) B.Box(X * .2f, Y * .1f, X * .2f + .2f, Y * .1f + .1f, PalmRgb(0xD8344A));
    }
    B.Grain(.12f, .03f, 11u + I);
}
}

void Shore(FPalmPicture& Into, FPalmPicture& Gloss)
{
    FSheet S(ShoreWide, ShoreHigh);
    constexpr float Across = float(ShoreDeep / ShoreWide), Along = float(ShoreLong / ShoreHigh), Edge = float(ShoreDeep - ShoreOver);    // cm a point, and where the water begins
    // How far the last high water has come: bays between horns, as waves leave them, and no two alike.
    TArray<float> Line;
    Line.SetNum(ShoreHigh);
    for (int32 Y = 0; Y < ShoreHigh; ++Y)
    {
        const float T = UE_TWO_PI * Y / ShoreHigh;
        Line[Y] = 3380.f + 190.f * FMath::Sin(5.f * T + 1.1f * FMath::Sin(2.f * T)) + 150.f * FMath::Sin(2.f * T + 1.1f) + 230.f * (Rolls(0.f, Y * 26.f / ShoreHigh, 26, 3u) - .5f);
    }
    for (int32 Y = 0; Y < ShoreHigh; ++Y)
        for (int32 X = 0; X < ShoreWide; ++X)
        {
            const float Cm = (X + .5f) * Across, Off = Cm - Line[Y];        // of the water's line, > 0 towards the water
            const float Broad = Rolls(X / 64.f, Y / 64.f, ShoreHigh / 64, 7u) * .6f + Rolls(X / 23.f, Y / 32.f, ShoreHigh / 32, 8u) * .4f, Fine = Rolls(X / 5.f, Y / 8.f, ShoreHigh / 8, 9u);
            if (Off < 120.f) S.Lay(X, Y, Cream, Step(0.f, 900.f, Cm) * (1.f - Step(-160.f, 110.f, Off)) * (.08f + .62f * Broad * (.8f + .4f * Fine)));
            // Past the edge it lies under the water; it ends before the picture does.
            const float Ends = 1.f - Step(Edge + 260.f, Edge + 520.f, Cm);
            S.Lay(X, Y, Damp, .66f * Step(-30.f - 50.f * Fine, 110.f + 60.f * Fine, Off) * Ends);
            S.Lay(X, Y, Wet, .74f * Step(560.f + 420.f * Broad, 1250.f + 420.f * Broad, Off) * Ends);
        }
    // Where one wave after the other has turned: thin rims of dried foam.
    for (int32 K = 0; K < 6; ++K)
        for (int32 Y = 0; Y < ShoreHigh; ++Y)
        {
            const float T = UE_TWO_PI * Y / ShoreHigh, At = Line[Y] + 130.f + K * 215.f + 95.f * FMath::Sin((3 + K % 3) * T + K * 1.7f) + 70.f * FMath::Abs(FMath::Sin((4 + K) * T + K)) + 26.f * Rolls(K * 5.f, Y / 16.f, ShoreHigh / 16, 21u);
            const float Px = At / Across, Has = .34f * Step(.30f, .62f, Rolls(K * 9.f, Y / 32.f, ShoreHigh / 32, 22u));
            const int32 X0 = FMath::FloorToInt32(Px);
            for (int32 X = X0 - 1; X <= X0 + 2; ++X) S.Lay(X, Y, Foam, Has * FMath::Max(0.f, 1.f - FMath::Abs(X + .5f - Px) * .8f));
            for (int32 X = X0 + 1; X <= X0 + 7; ++X) S.Lay(X, Y, Wet, Has * .5f * (1.f - (X - X0) / 8.f));
        }
    // The weed and the small driftwood the tide has left, and higher up what a storm has.
    for (int32 K = 0; K < 2; ++K)
        for (int32 Y = 0; Y < ShoreHigh; ++Y)
        {
            const float Middle = Line[Y] - (K ? 1180.f + 90.f * FMath::Sin(UE_TWO_PI * 3.f * Y / ShoreHigh) : 95.f) + 70.f * (Rolls(3.f + K, Y / 16.f, ShoreHigh / 16, 31u) - .5f);
            const float Much = Step(.32f, .68f, Rolls(7.f + K, Y / 32.f, ShoreHigh / 32, 32u)) * (K ? .55f : 1.f), Half = 26.f + 34.f * Rolls(11.f + K, Y / 16.f, ShoreHigh / 16, 33u);
            for (int32 X = FMath::FloorToInt32((Middle - Half) / Across); X <= FMath::CeilToInt32((Middle + Half) / Across); ++X)
            {
                const float In = 1.f - FMath::Abs((X + .5f) * Across - Middle) / Half;
                const float Leaf = Rolls(X * .55f, Y * .5f, ShoreHigh / 2, 34u + K);
                if (In > 0.f) S.Lay(X, Y, FMath::Lerp(Weed, FLinearColor(.42f, .335f, .18f), Dice(X, Y, 35u) * .8f), .80f * Step(.50f, .70f, Leaf * .75f + .45f * In * Much) * FMath::Min(1.f, Much * 1.6f));
            }
        }
    for (int32 K = 0; K < 1500; ++K)
    {
        const int32 Y = FMath::FloorToInt32(Dice(K, 1, 41u) * ShoreHigh) % ShoreHigh;
        const float Off = -420.f + FMath::Pow(Dice(K, 2, 41u), 1.6f) * 1700.f;
        S.Lay(FMath::FloorToInt32((Line[Y] + Off) / Across), Y, Dice(K, 3, 41u) > .35f ? FLinearColor(.93f, .90f, .84f) : Weed, .35f + .5f * Dice(K, 4, 41u));
    }
    // The car that drives along the beach every morning, and its older tracks.
    for (int32 K = 0; K < 2; ++K)
        for (int32 Y = 0; Y < ShoreHigh; ++Y)
        {
            const float T = UE_TWO_PI * Y / ShoreHigh, Middle = K ? 1010.f + 330.f * FMath::Sin(T + 2.4f) + 60.f * FMath::Sin(4.f * T) : 1880.f + 170.f * FMath::Sin(T + .6f) + 70.f * FMath::Sin(3.f * T);
            const float Much = K ? .42f : .85f;
            for (const float Side : {-84.f, 84.f})
                for (int32 X = FMath::FloorToInt32((Middle + Side - 30.f) / Across); X <= FMath::CeilToInt32((Middle + Side + 30.f) / Across); ++X)
                {
                    const float Off = FMath::Abs((X + .5f) * Across - Middle - Side);
                    S.Lay(X, Y, Rim, Much * .55f * Step(12.f, 17.f, Off) * (1.f - Step(20.f, 29.f, Off)));
                    S.Lay(X, Y, Dent, Much * (Y % 4 < 2 ? .74f : .5f) * (1.f - Step(11.f, 16.f, Off)));
                }
        }
    // People walk along the water, and from the towels to it and back.
    const auto Walk = [&](float X, float Y, float Dx, float Dy, float Much, int32 I)
    {
        // Some of it the wind or a wave has taken again.
        Much *= Step(.22f, .52f, Rolls(X / 420.f, Y / 750.f, FMath::RoundToInt32(float(ShoreLong) / 750.f), 53u));
        const float Long = FMath::Max(FMath::Sqrt(Dx * Dx + Dy * Dy), .001f), Side = I % 2 ? 10.f : -10.f;
        const FVector2f Way(Dx / Long, Dy / Long);
        S.Print((X - Way.Y * Side) / Across, (Y + Way.X * Side) / Along, Way, 13.5f / Along, Much, Dent, Rim);
    };
    for (int32 K = 0; K < 6; ++K)
    {
        const float Home[6] = {4160.f, 3950.f, 4420.f, 2960.f, 2560.f, 1420.f}, Swing = 60.f + 130.f * Dice(K, 1, 51u), Turn = Dice(K, 2, 51u) * 6.28f;
        const int32 Waves = 1 + K % 3, Many = 168;
        for (int32 I = 0; I < Many; ++I)
        {
            const float T = UE_TWO_PI * I / Many, Down = K % 2 ? -1.f : 1.f;
            Walk(Home[K] + Swing * FMath::Sin(Waves * T + Turn) + 9.f * Dice(I, K, 52u), float(ShoreLong) * I / Many, Down * Swing * Waves * FMath::Cos(Waves * T + Turn) * UE_TWO_PI / float(ShoreLong), Down, K < 3 ? .74f : .56f, I);
        }
    }
    for (int32 K = 0; K < 17; ++K)
    {
        const float From = 100.f + 1900.f * Dice(K, 1, 61u), To = 4100.f + 900.f * Dice(K, 2, 61u), Y0 = float(ShoreLong) * Dice(K, 3, 61u), Aside = 4200.f * (Dice(K, 4, 61u) - .5f), Bend = 420.f * (Dice(K, 5, 61u) - .5f);
        const int32 Many = FMath::Max(2, FMath::RoundToInt32((To - From) / 71.f));
        for (int32 I = 0; I < Many; ++I)
        {
            const float T = float(I) / Many;
            Walk(FMath::Lerp(From, To, T), Y0 + Aside * T + Bend * FMath::Sin(T * 7.f), To - From, Aside + Bend * 7.f * FMath::Cos(T * 7.f), .34f + .38f * Dice(K, 6, 61u), I);
        }
    }
    // Where the water ends now: what is left of the foam.
    for (int32 Y = 0; Y < ShoreHigh; ++Y)
    {
        const float T = UE_TWO_PI * Y / ShoreHigh, Middle = Edge - 40.f + 75.f * FMath::Sin(4.f * T + 1.4f * FMath::Sin(3.f * T)) + 45.f * (Rolls(0.f, Y / 16.f, ShoreHigh / 16, 71u) - .5f);
        for (int32 X = FMath::FloorToInt32((Middle - 150.f) / Across); X <= FMath::CeilToInt32((Middle + 90.f) / Across); ++X)
        {
            const float Off = (X + .5f) * Across - Middle, In = Off < 0.f ? 1.f + Off / 150.f : 1.f - Off / 90.f;
            if (In > 0.f) S.Lay(X, Y, Foam, .55f * Step(.62f, .86f, Rolls(X * .42f, Y * .25f, ShoreHigh / 4, 72u) * .55f + In * .5f));
        }
    }
    S.Into(Into, Cream);
    for (int32 Y = 0; Y < ShoreHigh; ++Y) Into.Px[Y * ShoreWide].A = Into.Px[Y * ShoreWide + ShoreWide - 1].A = 0;
    Gloss.Start(GlossWide, GlossHigh);
    for (int32 Y = 0; Y < GlossHigh; ++Y)
        for (int32 X = 0; X < GlossWide; ++X)
        {
            const float Off = (X + .5f) * float(ShoreDeep / GlossWide) - Line[Y * (ShoreHigh / GlossHigh)];
            Gloss.Px[Y * GlossWide + X] = FColor(255, 255, 255, uint8(255.f * (.52f * Step(20.f, 260.f, Off) + .46f * Step(620.f, 1450.f, Off + 220.f * (Rolls(X / 16.f, Y / 16.f, GlossHigh / 16, 7u) - .5f)))));
        }
}

void Patch(FPalmPicture& Into, bool bPale)
{
    FSheet S(PatchSide, PatchSide);
    const uint32 Seed = bPale ? 101u : 131u;
    constexpr int32 Never = 1 << 20;
    for (int32 Y = 1; Y + 1 < PatchSide; ++Y)
        for (int32 X = 1; X + 1 < PatchSide; ++X)
        {
            const float U = (X + .5f) / PatchSide * 2.f - 1.f, V = (Y + .5f) / PatchSide * 2.f - 1.f;
            const float Broad = Rolls(X / 88.f, Y / 88.f, Never, Seed) * .55f + Rolls(X / 37.f, Y / 37.f, Never, Seed + 1u) * .3f + Rolls(X / 15.f, Y / 15.f, Never, Seed + 2u) * .15f;
            // The wind has combed it.
            const float Combed = Rolls(X / 9.f + Broad * 5.f, Y / 60.f, Never, Seed + 3u), Out = FMath::Sqrt(U * U + V * V) + (Broad - .5f) * .75f;
            const float Falls = 1.f - Step(.30f, .92f, Out), Rests = FMath::Clamp((1.f - FMath::Max(FMath::Abs(U), FMath::Abs(V))) * 9.f, 0.f, 1.f);
            S.Lay(X, Y, bPale ? Cream : FLinearColor(.50f, .41f, .295f), Falls * Rests * (bPale ? .22f + .40f * Combed : .16f + .30f * Combed));
        }
    S.Into(Into, bPale ? Cream : FLinearColor(.50f, .41f, .295f));
}

void Scuffs(FPalmPicture& Into)
{
    FSheet S(PatchSide, PatchSide);
    // Nine metres wide, as it is laid.
    constexpr float Cm = 900.f / PatchSide;
    for (int32 K = 0; K < 26; ++K)
    {
        float X = PatchSide * (.18f + .64f * Dice(K, 1, 201u)), Y = PatchSide * (.18f + .64f * Dice(K, 2, 201u)), Turn = UE_TWO_PI * Dice(K, 3, 201u);
        const int32 Many = 5 + FMath::FloorToInt32(9.f * Dice(K, 4, 201u));
        for (int32 I = 0; I < Many; ++I)
        {
            const FVector2f Way(FMath::Cos(Turn), FMath::Sin(Turn));
            const float Side = (I % 2 ? 11.f : -11.f) / Cm, Out = FMath::Max(FMath::Abs(X / PatchSide - .5f), FMath::Abs(Y / PatchSide - .5f)) * 2.f;
            if (X > 24.f && Y > 24.f && X < PatchSide - 24.f && Y < PatchSide - 24.f) S.Print(X - Way.Y * Side, Y + Way.X * Side, Way, (12.f + 3.f * Dice(K, I, 202u)) / Cm, (.30f + .34f * Dice(K, I, 203u)) * (1.f - Step(.62f, .95f, Out)), Dent, Rim);
            X += Way.X * 64.f / Cm;
            Y += Way.Y * 64.f / Cm;
            Turn += (Dice(K, I, 204u) - .5f) * .7f;
        }
    }
    S.Into(Into, Cream);
}

FIntRect Cell(ECell Which, int32 Index)
{
    const auto At = [](int32 X, int32 Y, int32 Wide, int32 High) { return FIntRect(X, Y, X + Wide, Y + High); };
    switch (Which)
    {
    case ECell::Guard: return At(256, 0, 256, 64);
    case ECell::Rental: return At(256, 64, 256, 64);
    case ECell::Number: return At(256 + (Index % Numbers) * 42, 128, 42, 64);
    case ECell::Towel: return At(256 + (Index % Towels) * 64, 192, 64, 128);
    case ECell::Net: return At(256, 320, 128, 128);
    default: return At(384, 320, 128, 128);
    }
}

TConstArrayView<const TCHAR*> Words() { return AllWords; }

void Things(FPalmPicture& Into, const FPalmLetters& Letters)
{
    Into.Start(ThingSide, ThingSide);
    PalmShopArt::Inks(Into);
    const FLinearColor White = PalmRgb(0xF6F2E6), Red = PalmRgb(0xC9261F), Navy = PalmRgb(0x17285C);
    { FPalmBrush B(Into, Cell(ECell::Guard)); Name(B, Letters, AllWords[0], White, Red); }
    { FPalmBrush B(Into, Cell(ECell::Rental)); Name(B, Letters, AllWords[1], PalmRgb(0xF7C948), Navy); }
    for (int32 I = 0; I < Numbers; ++I)
    {
        FPalmBrush B(Into, Cell(ECell::Number, I));
        B.Fill(White, White);
        B.Word(Letters, AllWords[2 + I], .16f, .12f, .84f, .88f, Red, true);
    }
    for (int32 I = 0; I < Towels; ++I) { FPalmBrush B(Into, Cell(ECell::Towel, I)); Towel(B, I); }
    {
        FPalmBrush B(Into, Cell(ECell::Net));
        for (int32 K = 0; K <= 8; ++K) { B.Line(K / 8.f, 0.f, K / 8.f, 1.f, .022f, PalmRgb(0x2A2B2D)); B.Line(0.f, K / 8.f, 1.f, K / 8.f, .022f, PalmRgb(0x2A2B2D)); }
    }
    {
        // Boards that have been in the sun.
        FPalmBrush B(Into, Cell(ECell::Deck));
        for (int32 K = 0; K < 8; ++K)
        {
            const float Light = .82f + .30f * Dice(K, 1, 301u);
            B.Box(0.f, K / 8.f, 1.f, (K + 1) / 8.f, PalmRgb(0xB79A73) * FLinearColor(Light, Light, Light, 1.f));
            B.Line(0.f, K / 8.f, 1.f, K / 8.f, .016f, PalmRgb(0x4A3A28));
        }
        B.Grain(.22f, .05f, 77u);
    }
}
}
