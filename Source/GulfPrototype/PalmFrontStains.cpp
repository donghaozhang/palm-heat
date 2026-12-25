#include "PalmFrontStains.h"

namespace PalmFrontStains
{
namespace
{
constexpr float Dots = Side / float(Wide);                      // to the cm
constexpr int32 RunsTop = 6, RunsLow = 416, SplashTop = 432, SplashLow = 628, DripTop = 644, DripLow = 840, PatchTop = 856, PatchLow = 1016;
constexpr int32 Drips = 4, DripWide = Side / (2 * Drips), Patches = 2, PatchWide = Side / (2 * Patches), Free = 6;      // Free: what stays white round each

// How much of red, green and blue each of them takes away: soot, what grows where it is wet, rust, water that has dried, and the dust of the street.
const FVector3f Soot(1.f, 1.04f, 1.16f), Moss(1.12f, .88f, 1.30f), Rust(.42f, 1.10f, 1.85f), Water(.62f, .80f, 1.10f), Dust(.80f, .95f, 1.22f);

float Chance(int32 X, int32 Y, uint32 Seed)
{
    uint32 N = uint32(X) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    N = (N ^ (N >> 13)) * 1274126177u;
    return float((N ^ (N >> 16)) & 0xffffu) / 65535.f;
}
float Soft(float X) { X = FMath::Clamp(X, 0.f, 1.f); return X * X * (3.f - 2.f * X); }
// Soft spots, one of them every so many points, that go on from the right edge of the picture to the left one.
float Spots(float X, float Y, int32 Across, float Down, uint32 Seed)
{
    X /= Across; Y /= Down;
    const int32 Many = Side / Across, Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const float Sx = Soft(X - Ix), Sy = Soft(Y - Iy);
    const auto At = [&](int32 Px, int32 Py) { return Chance((Px % Many + Many) % Many, Py, Seed); };
    return FMath::Lerp(FMath::Lerp(At(Ix, Iy), At(Ix + 1, Iy), Sx), FMath::Lerp(At(Ix, Iy + 1), At(Ix + 1, Iy + 1), Sx), Sy);
}

struct FSheet
{
    TArray<FVector3f> Lost;         // of the light, by point: they add up, as dirt over dirt does

    void Add(int32 X, int32 Y, const FVector3f& Ink, float Much) { if (Y >= 0 && Y < Side && Much > 0.f) Lost[Y * Side + ((X % Side) + Side) % Side] += Ink * Much; }
    // Water that ran down from there: broad where it begins, then thinner, never quite straight, and darker along its rims.
    void Run(float X, float Y, float Half, float Long, float Much, const FVector3f& Ink, uint32 Seed, int32 Low)
    {
        for (int32 Py = FMath::FloorToInt32(Y); Py < FMath::Min(FMath::CeilToInt32(Y + Long), Low); ++Py)
        {
            const float T = FMath::Clamp((Py - Y) / Long, 0.f, 1.f), Way = (Spots(64.f, float(Py), 64, 64.f, Seed) - .5f) * 1.1f + (Spots(64.f, float(Py), 64, 11.f, Seed + 1u) - .5f) * .25f;
            const float Mid = X + Way * FMath::Min(Half, 4.f), Has = FMath::Max(Half * (1.f - .55f * T) * (.75f + .5f * Spots(128.f, float(Py), 64, 21.f, Seed + 2u)), .55f);
            const float Now = Much * FMath::Pow(1.f - T, 1.15f) * (.55f + .75f * Spots(192.f, float(Py), 64, 14.f, Seed + 3u));
            for (int32 Px = FMath::FloorToInt32(Mid - Has - 1.f); Px <= FMath::CeilToInt32(Mid + Has + 1.f); ++Px)
            {
                const float Q = FMath::Abs(Px + .5f - Mid) / Has;
                Add(Px, Py, Ink, Now * (1.f - Soft((Q - .45f) / .65f)) * (.78f + .40f * Soft((Q - .3f) / .4f)));
            }
        }
    }
    void Spot(float X, float Y, float R, float Much, const FVector3f& Ink)
    {
        for (int32 Py = FMath::FloorToInt32(Y - R - 1.f); Py <= FMath::CeilToInt32(Y + R + 1.f); ++Py)
            for (int32 Px = FMath::FloorToInt32(X - R - 1.f); Px <= FMath::CeilToInt32(X + R + 1.f); ++Px)
                Add(Px, Py, Ink, Much * FMath::Clamp(R + .5f - FMath::Sqrt(FMath::Square(Px + .5f - X) + FMath::Square(Py + .5f - Y)), 0.f, 1.f));
    }
};

// Below a ledge along its whole length: a dark hem, and out of it longer and shorter runs, most of them no wider than a finger.
void Runs(FSheet& On)
{
    for (int32 Y = RunsTop; Y < RunsLow; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            const float Fx = X + .5f, D = float(Y - RunsTop), Comb = Spots(Fx, D, 8, 90.f, 11u) * .6f + Spots(Fx, D, 4, 60.f, 12u) * .4f, Broad = Spots(Fx, D, 128, 200.f, 13u);
            On.Add(X, Y, Soot, (.46f * FMath::Exp(-D / 15.f) * (.55f + .9f * Comb) + .36f * FMath::Exp(-D / 105.f) * Broad * (.35f + 1.1f * Comb)) * Soft((RunsLow - Y) / 90.f));
        }
    for (int32 K = 0; K < 96; ++K)
    {
        const float Luck = Chance(K, 1, 21u), Size = Chance(K, 2, 21u), Half = .8f + 8.5f * FMath::Pow(Luck, 4.f), Long = (46.f + 330.f * FMath::Pow(Size, 1.7f)) * (.7f + .3f * Luck);
        On.Run(Chance(K, 3, 21u) * Side, float(RunsTop) - 1.f, Half, FMath::Min(Long, float(RunsLow - RunsTop - 8)), .26f + .52f * Chance(K, 4, 21u), Chance(K, 5, 21u) < .22f ? Moss : Soot, 100u + K * 7u, RunsLow);
    }
}

// Above the pavement: what the rain threw up and the street left there, with the line to which the wall drinks.
void Splash(FSheet& On)
{
    for (int32 Y = SplashTop; Y < SplashLow; ++Y)
        for (int32 X = 0; X < Side; ++X)
        {
            const float Fx = X + .5f, Up = (SplashLow - Y - .5f) / Dots, Fine = Spots(Fx, float(Y), 8, 8.f, 31u), Broad = Spots(Fx, float(Y), 64, 40.f, 32u);
            const float Line = 37.f + 13.f * (Spots(Fx, 0.f, 128, 1.f, 33u) - .5f) + 9.f * (Spots(Fx, 0.f, 32, 1.f, 34u) - .5f) + 3.f * (Spots(Fx, 0.f, 8, 1.f, 35u) - .5f);
            const float Dry = .62f * FMath::Exp(-Up / 9.f) * (.6f + .6f * Fine) + .44f * FMath::Exp(-Up / 32.f) * (.35f + .9f * Broad), Wet = .16f * Soft((Line - Up) / 2.5f) + .24f * FMath::Exp(-FMath::Square((Up - Line) / 1.5f)) * (.4f + .8f * Broad);
            const float Fade = Soft((Y - SplashTop) / 46.f);
            On.Add(X, Y, Dust, Dry * Fade);
            On.Add(X, Y, Water, Wet * Fade);
            On.Add(X, Y, Moss, .16f * FMath::Exp(-Up / 6.f) * Soft((Broad - .52f) * 5.f));
        }
    for (int32 K = 0; K < 1300; ++K)
    {
        const float Up = 58.f * FMath::Pow(Chance(K, 1, 41u), 1.7f), R = (.10f + .52f * FMath::Pow(Chance(K, 2, 41u), 4.f)) * Dots;
        On.Spot(Chance(K, 3, 41u) * Side, SplashLow - Up * Dots, R, .12f + .22f * Chance(K, 4, 41u), Dust);
    }
}

// From one place: a broad run with thinner ones beside it.
void Drip(FSheet& On, int32 Which, const FVector3f& Ink, int32 Left, uint32 Seed)
{
    const float Mid = Left + DripWide * .5f, Tall = float(DripLow - DripTop - Free);
    for (int32 Y = DripTop; Y < DripTop + 40; ++Y)
        for (int32 X = Left + Free; X < Left + DripWide - Free; ++X)
            On.Add(X, Y, Ink, .34f * FMath::Exp(-(Y - DripTop) / 9.f) * Soft(1.f - FMath::Abs(X + .5f - Mid) / (DripWide * .5f - Free)) * (.5f + .8f * Spots(X + .5f, float(Y), 8, 30.f, Seed)));
    On.Run(Mid + (Chance(Which, 1, Seed) - .5f) * 12.f, float(DripTop) - 1.f, 7.f + 6.f * Chance(Which, 2, Seed), Tall * (.72f + .26f * Chance(Which, 3, Seed)), .62f + .22f * Chance(Which, 4, Seed), Ink, Seed + 5u, DripLow - Free);
    for (int32 K = 0; K < 7; ++K)
        On.Run(Mid + (Chance(K, 6, Seed) - .5f) * (DripWide - 5.f * Free), float(DripTop) - 1.f, .9f + 2.6f * FMath::Square(Chance(K, 7, Seed)), Tall * (.18f + .62f * Chance(K, 8, Seed)), .30f + .34f * Chance(K, 9, Seed), Ink, Seed + 11u + K * 5u, DripLow - Free);
}

// A line that wanders across the plaster, with lesser ones that leave it, and the dust that has settled along it.
void Crack(FSheet& On, int32 Left, uint32 Seed)
{
    const float X0 = Left + 2.f * Free, X1 = Left + PatchWide - 2.f * Free, Y0 = PatchTop + 2.f * Free, Y1 = PatchLow - 2.f * Free;
    const auto Walk = [&](auto&& Self, FVector2f At, float Way, int32 Steps, float Fat, uint32 Own, int32 Deep) -> void
    {
        for (int32 K = 0; K < Steps; ++K)
        {
            Way += (Chance(K, 1, Own) - .5f) * .80f;
            At += FVector2f(FMath::Cos(Way), FMath::Sin(Way)) * 1.4f;
            if (At.X < X0 || At.X > X1 || At.Y < Y0 || At.Y > Y1) return;
            const float Now = Fat * (1.f - .7f * float(K) / Steps);
            On.Spot(At.X, At.Y, .28f + .75f * Now, .55f + .5f * Now, Soot);
            if (K % 3 == 0) On.Spot(At.X, At.Y + 1.5f, 5.5f, .022f, Dust);
            if (Deep < 2 && K > 20 && Chance(K, 2, Own) > (Deep ? .994f : .980f)) Self(Self, At, Way + (Chance(K, 3, Own) < .5f ? -1.f : 1.f) * (.6f + .6f * Chance(K, 4, Own)), Steps * 2 / 5, Now * .6f, Own + 71u + K, Deep + 1);
            // It never turns back.
            Way = FMath::Lerp(Way, Deep ? Way : .42f, .09f);
        }
    };
    Walk(Walk, FVector2f(X0 + 8.f, Y0 + 16.f + 30.f * Chance(1, 1, Seed)), .4f, 240, 1.f, Seed, 0);
}

// Where water stood in the wall: one ring in the other, each with a rim where it stopped.
void Damp(FSheet& On, int32 Left, uint32 Seed)
{
    const float Mx = Left + PatchWide * .5f, My = (PatchTop + PatchLow) * .5f, Rx = PatchWide * .5f - 2.f * Free, Ry = (PatchLow - PatchTop) * .5f - 2.f * Free;
    for (int32 Y = PatchTop + Free; Y < PatchLow - Free; ++Y)
        for (int32 X = Left + Free; X < Left + PatchWide - Free; ++X)
        {
            const float Dx = (X + .5f - Mx) / Rx, Dy = (Y + .5f - My) / Ry, R = FMath::Sqrt(Dx * Dx + Dy * Dy), Wild = (Spots(X + .5f, float(Y), 64, 60.f, Seed) - .5f) * .42f + (Spots(X + .5f, float(Y), 16, 18.f, Seed + 1u) - .5f) * .13f + (Spots(X + .5f, float(Y), 8, 7.f, Seed + 2u) - .5f) * .05f;
            float Much = 0.f;
            for (int32 K = 0; K < 3; ++K)
            {
                const float Has = .80f - .23f * K, In = (Has - R - Wild) * 60.f;
                Much += .05f * Soft(In / 4.f) + .26f * (In > 0.f ? FMath::Exp(-In / 2.6f) : FMath::Exp(In * 1.6f)) * (.35f + .9f * Spots(X + .5f, float(Y), 32, 30.f, Seed + 4u + K));
            }
            On.Add(X, Y, Water, Much * Soft((1.02f - R) * 8.f));
        }
}
}

double High(EPalmStain Kind)
{
    switch (Kind)
    {
    case EPalmStain::Runs: return (RunsLow - RunsTop) / Dots;
    case EPalmStain::Splash: return (SplashLow - SplashTop) / Dots;
    case EPalmStain::Drip: case EPalmStain::Rust: return 84.;
    default: return 80.;
    }
}

void Where(EPalmStain Kind, int32 Which, FVector2f& A, FVector2f& B)
{
    FIntRect Is(0, RunsTop, Side, RunsLow);
    if (Kind == EPalmStain::Splash) Is = FIntRect(0, SplashTop, Side, SplashLow);
    else if (Kind == EPalmStain::Drip || Kind == EPalmStain::Rust) { const int32 K = (Which % Drips + Drips) % Drips + (Kind == EPalmStain::Rust ? Drips : 0); Is = FIntRect(K * DripWide, DripTop, (K + 1) * DripWide, DripLow); }
    else if (Kind != EPalmStain::Runs) { const int32 K = (Which % Patches + Patches) % Patches + (Kind == EPalmStain::Damp ? Patches : 0); Is = FIntRect(K * PatchWide, PatchTop, (K + 1) * PatchWide, PatchLow); }
    A = FVector2f(Is.Min.X + .5f, Is.Min.Y + .5f) / float(Side);
    B = FVector2f(Is.Max.X - .5f, Is.Max.Y - .5f) / float(Side);
}

void Paint(FPalmPicture& Into)
{
    Into.Start(Side, Side, FColor(255, 255, 255, 255));
    FSheet On;
    On.Lost.SetNumZeroed(Side * Side);
    Runs(On);
    Splash(On);
    for (int32 K = 0; K < 2 * Drips; ++K) Drip(On, K, K < Drips ? Soot : Rust, K * DripWide, 200u + K * 53u);
    for (int32 K = 0; K < Patches; ++K) { Crack(On, K * PatchWide, 700u + K * 31u); Damp(On, (Patches + K) * PatchWide, 900u + K * 17u); }
    // Beyond the border the first and the last line go on, so that the smaller copies stay as dark there.
    for (const FIntPoint& Edge : {FIntPoint(RunsTop, -1), FIntPoint(SplashLow - 1, 1), FIntPoint(DripTop, -1)})
        for (int32 K = 1; K <= 6; ++K) FMemory::Memcpy(&On.Lost[(Edge.X + K * Edge.Y) * Side], &On.Lost[Edge.X * Side], Side * sizeof(FVector3f));
    for (int32 I = 0; I < Side * Side; ++I)
    {
        const FVector3f& Lost = On.Lost[I];
        if (Lost.X > 0.f) Into.Px[I] = FLinearColor(FMath::Exp(-Lost.X / 2.2f), FMath::Exp(-Lost.Y / 2.2f), FMath::Exp(-Lost.Z / 2.2f)).QuantizeRound();
    }
}
}
