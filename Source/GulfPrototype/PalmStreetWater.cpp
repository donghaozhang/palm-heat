#include "PalmStreetWater.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeach_Lanes.inl"

#include "Components/DecalComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/ScopeExit.h"
#include "Tasks/Task.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"

namespace PalmWaterPaint
{
constexpr float Gutter = 43.f;          // the kerb stones begin with a flat strip, a little above the road, and the water lies on that, too
constexpr float WalkWide = 440.f;       // the walk behind them
constexpr float WalkHigh = 19.f, HalfHigh = 5.f;   // so flat a box wets what lies on the ground and nothing that stands on it
constexpr float Pool = .24f;            // from here on it stands
constexpr int32 MaxStrips = 30, MaxPatches = 16, FineSide = 128;
constexpr float PatchCell = 200.f, PatchHalf = 135.f, RoadReach = 42000.f, WalkReach = 9000.f;

struct FPiece { int32 Index = 0; FVector2f Middle = FVector2f::ZeroVector, Along = FVector2f(1.f, 0.f); float HalfLong = 0.f, HalfWide = 0.f; };
struct FRun { FVector2f From = FVector2f::ZeroVector, Along = FVector2f(1.f, 0.f); float Length = 0.f; };
struct FSite { TArray<FPiece, TInlineAllocator<8>> Rects; TArray<FRun, TInlineAllocator<12>> Lanes; bool bLines = false, bLayers = false; };

struct FPicture
{
    FSite Site;
    FVector2f Middle = FVector2f::ZeroVector, Along = FVector2f(1.f, 0.f);
    float HalfLong = 0.f, HalfWide = 0.f;
    int32 Owner = INDEX_NONE;           // rectangle * 3, one more for the walk on its right and two for the left; none for a patch
    bool bWalk = false, bFine = false;
    FIntPoint Size = FIntPoint(4, 4), SheenSize = FIntPoint(4, 4);
    TArray<TArray<uint8>> Mips, Sheen;  // the second, half as fine, says how rough the carriageway is there
    float Pools = 0.f, Took = 0.f;
    TAtomic<bool> bDone{false};
};

FPiece PieceAt(int32 Index)
{
    const PalmMapBeach::FRoadRect& R = PalmMapBeach::RoadRects[Index];
    const float Turn = FMath::DegreesToRadians(R.yawDeg);
    return {Index, FVector2f(R.X, R.Y), FVector2f(FMath::Cos(Turn), FMath::Sin(Turn)), R.halfLength, R.halfWidth + Gutter};
}

// What of the city touches a strip this long and this wide.
FSite Round(const FVector2f& Middle, const FVector2f& Along, float HalfLong, float HalfWide)
{
    FSite Site;
    const int32 Steps = FMath::CeilToInt32(HalfLong / 250.f);
    const auto Touches = [&](const FVector2f& Centre, const FVector2f& Way, float Long, float Wide)
    {
        for (int32 I = -Steps; I <= Steps; ++I)
        {
            const FVector2f D = Middle + Along * (HalfLong * I / FMath::Max(Steps, 1)) - Centre;
            if (FMath::Abs(D.X * Way.X + D.Y * Way.Y) < Long && FMath::Abs(D.Y * Way.X - D.X * Way.Y) < Wide) return true;
        }
        return false;
    };
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
    {
        const FPiece R = PieceAt(I);
        const float Room = HalfWide + WalkWide + 200.f;
        if (Touches(R.Middle, R.Along, R.HalfLong + Room, R.HalfWide + Room)) Site.Rects.Add(R);
    }
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
    {
        const FVector2f From(L.az * 100.f, L.ax * 100.f), To(L.bz * 100.f, L.bx * 100.f);
        const float Length = FVector2f::Distance(From, To);
        if (Length < 100.f) continue;
        const FVector2f Way = (To - From) / Length;
        if (Touches((From + To) * .5f, Way, Length * .5f + HalfWide + 300.f, HalfWide + 300.f)) Site.Lanes.Add({From, Way, Length});
    }
    return Site;
}

// Smooth hills between about -1 and 1.
float Noise(float X, float Y, uint32 Seed)
{
    static constexpr float Ways[16][2] = {{1.f, 0.f}, {.9239f, .3827f}, {.7071f, .7071f}, {.3827f, .9239f}, {0.f, 1.f}, {-.3827f, .9239f}, {-.7071f, .7071f}, {-.9239f, .3827f},
        {-1.f, 0.f}, {-.9239f, -.3827f}, {-.7071f, -.7071f}, {-.3827f, -.9239f}, {0.f, -1.f}, {.3827f, -.9239f}, {.7071f, -.7071f}, {.9239f, -.3827f}};
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const float Fx = X - Ix, Fy = Y - Iy;
    const auto Corner = [Seed](int32 Cx, int32 Cy, float Dx, float Dy)
    {
        uint32 H = uint32(Cx) * 374761393u + uint32(Cy) * 668265263u + Seed * 1274126177u;
        H = (H ^ (H >> 13)) * 1274126177u;
        const float* const Way = Ways[(H >> 16) & 15];
        return Way[0] * Dx + Way[1] * Dy;
    };
    const float U = Fx * Fx * Fx * (Fx * (Fx * 6.f - 15.f) + 10.f), V = Fy * Fy * Fy * (Fy * (Fy * 6.f - 15.f) + 10.f);
    return 1.5f * FMath::Lerp(FMath::Lerp(Corner(Ix, Iy, Fx, Fy), Corner(Ix + 1, Iy, Fx - 1.f, Fy), U), FMath::Lerp(Corner(Ix, Iy + 1, Fx, Fy - 1.f), Corner(Ix + 1, Iy + 1, Fx - 1.f, Fy - 1.f), U), V);
}

float Layers(float X, float Y, uint32 Seed, int32 Count)
{
    float Sum = 0.f, All = 0.f, Part = 1.f;
    for (int32 I = 0; I < Count; ++I)
    {
        Sum += Part * Noise(X, Y, Seed + I);
        All += Part;
        Part *= .5f;
        const float Turned = X * 1.62f + Y * 1.21f + 5.3f;      // the next one turned and twice as fine, so that no grid shows
        Y = Y * 1.62f - X * 1.21f + 9.1f;
        X = Turned;
    }
    return Sum / All;
}

float Between(float From, float To, float X) { return FMath::SmoothStep(From, To, X); }

// How far it is from here to the next street across this one; nothing or less: on one. The next piece of the same street only counts if one stands on it.
float Clear(const FSite& Site, float X, float Y, const FPiece* Mine)
{
    float Room = 1.e6f;
    for (const FPiece& R : Site.Rects)
    {
        if (&R == Mine) continue;
        const float Dx = X - R.Middle.X, Dy = Y - R.Middle.Y;
        const float Away = FMath::Max(FMath::Abs(Dx * R.Along.X + Dy * R.Along.Y) - R.HalfLong, FMath::Abs(Dy * R.Along.X - Dx * R.Along.Y) - R.HalfWide);
        if (Away <= 0.f || !Mine || FMath::Abs(R.Along.X * Mine->Along.X + R.Along.Y * Mine->Along.Y) < .7f) Room = FMath::Min(Room, Away);
    }
    return Room;
}

// How deep the water can stand here on a carriageway, 0 to a half. Where two streets cross, both ask the same, and only the first of them paints the place.
float Road(const FSite& Site, float X, float Y, int32 Owner)
{
    float Kerb = 1.e6f, Crown = 0.f, Ends = 1.f;
    int32 First = MAX_int32;
    for (const FPiece& R : Site.Rects)
    {
        const float Dx = X - R.Middle.X, Dy = Y - R.Middle.Y, Long = Dx * R.Along.X + Dy * R.Along.Y, Wide = Dy * R.Along.X - Dx * R.Along.Y;
        const float End = R.HalfLong - FMath::Abs(Long), Side = R.HalfWide - FMath::Abs(Wide);
        if (End <= 0.f || Side <= 0.f) continue;
        First = FMath::Min(First, R.Index);
        Crown = FMath::Max(Crown, (1.f - FMath::Abs(Wide) / R.HalfWide) * FMath::Min(End / 400.f, 1.f));
        if (End < 300.f && Clear(Site, X, Y, &R) > 0.f)
        {
            const float On = Long < 0.f ? -End - 60.f : End + 60.f;     // the last street of the map fades out; one that goes on in the next piece does not
            if (Clear(Site, X + R.Along.X * On, Y + R.Along.Y * On, &R) > 0.f) Ends = Between(0.f, 300.f, End);
        }
        if (Side >= FMath::Min(Kerb, 260.f)) continue;
        const float Out = Wide < 0.f ? -Side - 30.f : Side + 30.f;
        const float Open = Between(20.f, 260.f, Clear(Site, X - R.Along.Y * Out, Y + R.Along.X * Out, &R));     // there is no kerb across the mouth of a side street, and none to speak of at its corners
        if (Open > .01f) Kerb = FMath::Min(Kerb, Side / Open);
    }
    if (First == MAX_int32 || (Owner != INDEX_NONE && First * 3 != Owner)) return 0.f;

    const float Wx = X + 85.f * Noise(X / 230.f, Y / 230.f, 5) + 26.f * Noise(X / 70.f, Y / 70.f, 6), Wy = Y + 85.f * Noise(X / 230.f, Y / 230.f, 7) + 26.f * Noise(X / 70.f, Y / 70.f, 8);
    const float Big = Layers(X / 1100.f, Y / 1100.f, 11, 2), Mid = Layers(Wx / 330.f, Wy / 330.f, 23, 3), Fine = Layers(X / 60.f, Y / 60.f, 37, 2);
    const float Shore = Layers(X / 30.f, Y / 30.f, 107, 3);     // as ragged as a picture of this size can show: with a smooth shore a pool in a track was a ribbon
    float Track = 0.f, Rut = 0.f, Sides[2] = {1.e6f, 1.e6f};
    for (const FRun& L : Site.Lanes)
    {
        const float Dx = X - L.From.X, Dy = Y - L.From.Y, Wide = Dy * L.Along.X - Dx * L.Along.Y, Long = Dx * L.Along.X + Dy * L.Along.Y;
        if (float& Side = Sides[3.f * L.Along.X + L.Along.Y > 0.f ? 1 : 0]; Long > 0.f && Long < L.Length) Side = FMath::Min(Side, FMath::Abs(Wide));
        if (FMath::Abs(Wide) > 220.f || Long < -250.f || Long > L.Length + 250.f) continue;
        const float Off = FMath::Abs(Wide + 14.f * Noise(Long / 900.f, L.From.X * .01f, 91)) - 76.f;
        const float Here = FMath::Exp(-FMath::Square(Off / 34.f)) * Between(-250.f, 350.f, Long) * Between(-250.f, 350.f, L.Length - Long);
        Track = FMath::Max(Track, Here);
        // Here and there the wheels have pressed the track in, and a long narrow pool stands there. Each side has its own.
        if (Here < .02f) continue;
        const float Pressed = Layers(Long / 700.f, L.From.X * .013f + L.From.Y * .007f + (Wide > 0.f ? 3.7f : 0.f), 71, 2) - .26f * FMath::Square(Off / 34.f) + .34f * Mid + .16f * Fine + .28f * Shore;
        Rut = FMath::Max(Rut, .46f * Between(.30f, .55f, Pressed) * FMath::Min(Here * 8.f, 1.f));
    }
    if (Track > .01f) Track *= Between(-.45f, .35f, Layers(X / 640.f, Y / 640.f, 83, 2));

    // The yellow lines are as far from the one lane as from the other. Such paint stands up from the grain and sheds the water: under a film as thick as that of the asphalt
    // round them they were gone from every street in the rain.
    const float Thin = Site.bLines && FMath::Max(Sides[0], Sides[1]) < 500.f ? .68f + .32f * Between(22.f, 34.f, .5f * FMath::Abs(Sides[0] - Sides[1])) : 1.f;
    // Tyres press the water out of their tracks, and those shine less. But black they are, too: with half of the film gone the grey of the dry road came through a third, and by
    // night every lane had two long ribbons of mud in it.
    const float Pressed = (Site.bLines ? .25f : .55f) * Track;
    const float Film = Thin * (.112f + .055f * Big + .060f * Mid + .022f * Fine) * (1.f - .30f * Crown * FMath::Sqrt(Crown)) * (1.f - Pressed);
    const float Low = .46f * Between(.23f, .56f, Layers(Wx / 470.f, Wy / 470.f, 53, 3) + .07f * Fine + .12f * Shore - .13f * Crown - .10f * Track);
    float Drain = 0.f;
    if (Kerb < 260.f)
    {
        const float Swell = Layers(X / 980.f, Y / 980.f, 67, 2), Reach = FMath::Max(16.f + 150.f * Between(-.35f, .55f, Swell) + 40.f * Mid + 13.f * Fine + 34.f * Shore, 10.f);
        Drain = (.04f + .44f * Between(-.28f, .25f, Swell)) * Between(0.f, 1.f, FMath::Max(1.f - Kerb / Reach, 0.f) * 1.35f);
    }
    return FMath::Clamp(FMath::Max(Film, .02f) + FMath::Max3(Low, Drain, Rut), 0.f, .5f) * Ends;
}

// The same for the walk beside it: a thinner film and fewer pools.
float Walk(const FSite& Site, float X, float Y, int32 Owner)
{
    int32 First = MAX_int32;
    float Room = 0.f;
    for (const FPiece& R : Site.Rects)
    {
        const float Dx = X - R.Middle.X, Dy = Y - R.Middle.Y, Wide = Dy * R.Along.X - Dx * R.Along.Y;
        const float Past = FMath::Abs(Wide) - R.HalfWide, End = R.HalfLong - FMath::Abs(Dx * R.Along.X + Dy * R.Along.Y);
        if (Past < 0.f && End > 0.f) return 0.f;        // the mouth of a side street
        if (Past < 0.f || Past > WalkWide || End < 0.f) continue;
        First = FMath::Min(First, R.Index * 3 + (Wide < 0.f ? 1 : 2));
        Room = FMath::Max(Room, WalkWide - Past);       // thin at the far side, but not where the walk goes on round a corner
    }
    if (First == MAX_int32 || (Owner != INDEX_NONE && First != Owner)) return 0.f;
    const float Wx = X + 60.f * Noise(X / 190.f, Y / 190.f, 15) + 20.f * Noise(X / 60.f, Y / 60.f, 16), Wy = Y + 60.f * Noise(X / 190.f, Y / 190.f, 17) + 20.f * Noise(X / 60.f, Y / 60.f, 18);
    const float Fine = Layers(X / 50.f, Y / 50.f, 39, 2), Shore = Layers(X / 30.f, Y / 30.f, 109, 3);
    const float Film = .075f + .035f * Noise(X / 900.f, Y / 900.f, 13) + .050f * Layers(Wx / 270.f, Wy / 270.f, 27, 3) + .020f * Fine;
    const float Low = .42f * Between(.31f, .64f, Layers(Wx / 390.f, Wy / 390.f, 59, 3) + .07f * Fine + .12f * Shore);
    return FMath::Clamp(FMath::Max(Film, .015f) + Low, 0.f, .5f) * Between(0.f, 70.f, Room);
}

// Four by four places in sixteen bytes, the way the graphics chip reads them: eight steps between the deepest and the shallowest, and one dark grey for all.
void Pack(const TArray<uint8>& From, FIntPoint Size, TArray<uint8>& To)
{
    static constexpr uint8 Grey[8] = {0x08, 0x42, 0x08, 0x42, 0, 0, 0, 0};
    To.SetNumUninitialized(Size.X * Size.Y);
    uint8* Block = To.GetData();
    for (int32 Y = 0; Y < Size.Y; Y += 4)
        for (int32 X = 0; X < Size.X; X += 4, Block += 16)
        {
            int32 V[16], Most = 0, Least = 255;
            for (int32 K = 0; K < 16; ++K)
            {
                V[K] = From[(Y + (K >> 2)) * Size.X + X + (K & 3)];
                Most = FMath::Max(Most, V[K]);
                Least = FMath::Min(Least, V[K]);
            }
            uint64 Bits = 0;
            if (Most > Least)
                for (int32 K = 0; K < 16; ++K)
                {
                    const int32 Down = ((Most - V[K]) * 14 + Most - Least) / (2 * (Most - Least));
                    Bits |= uint64(Down == 0 ? 0 : Down == 7 ? 1 : Down + 1) << (3 * K);
                }
            Block[0] = uint8(Most);
            Block[1] = uint8(Least);
            for (int32 K = 0; K < 6; ++K) Block[2 + K] = uint8(Bits >> (8 * K));
            FMemory::Memcpy(Block + 8, Grey, 8);
        }
}

// Where water stands it is a mirror. The film over the grain of the asphalt is not quite one, and where it is thin, least.
uint8 SheenOf(uint8 Deep)
{
    const float D = Deep / 255.f;
    return uint8(255.f * FMath::Lerp(FMath::Lerp(1.f, .72f, FMath::Min(D / .17f, 1.f)), .28f, Between(.17f, .27f, D)) + .5f);
}

// The same in three layers, as shares of LayerRough: only where water stands is it a mirror. A film over the grain draws what it mirrors out and blurs it, and the crown of the
// road and the tracks, where it is thinnest, are nearly dull.
constexpr float LayerRough = .22f;
uint8 LayerOf(uint8 Deep)
{
    const float D = Deep / 255.f;
    return uint8(255.f * FMath::Lerp(FMath::Lerp(.64f, .38f, Between(.045f, .155f, D)), .06f, Between(.17f, .27f, D)) + .5f);
}

// Four by four places in eight bytes: how rough as red, no metal in the green, nothing shaded in the blue. The greater red comes first, so there are two more between them.
void PackSheen(const TArray<uint8>& Deep, FIntPoint Size, TArray<uint8>& To, bool bLayers)
{
    To.SetNumUninitialized(Size.X * Size.Y / 2);
    uint8* Block = To.GetData();
    for (int32 Y = 0; Y < Size.Y; Y += 4)
        for (int32 X = 0; X < Size.X; X += 4, Block += 8)
        {
            int32 V[16], Most = 0, Least = 255;
            for (int32 K = 0; K < 16; ++K)
            {
                const uint8 At = Deep[(Y + (K >> 2)) * Size.X + X + (K & 3)];
                V[K] = bLayers ? LayerOf(At) : SheenOf(At);
                Most = FMath::Max(Most, V[K]);
                Least = FMath::Min(Least, V[K]);
            }
            const uint32 One = uint32((Most * 31 + 127) / 255) << 11 | 31u, Two = uint32((Least * 31 + 127) / 255) << 11 | 31u;
            uint32 Picks = 0;
            if (One > Two)
                for (int32 K = 0; K < 16; ++K)
                {
                    const int32 Third = ((Most - V[K]) * 6 + Most - Least) / (2 * (Most - Least));
                    Picks |= uint32(Third == 0 ? 0 : Third == 3 ? 1 : Third + 1) << (2 * K);
                }
            Block[0] = uint8(One); Block[1] = uint8(One >> 8); Block[2] = uint8(Two); Block[3] = uint8(Two >> 8);
            for (int32 K = 0; K < 4; ++K) Block[4 + K] = uint8(Picks >> (8 * K));
        }
}

void Paint(FPicture& Out)
{
    const double Began = FPlatformTime::Seconds();
    FIntPoint Size = Out.Size;
    TArray<uint8> Now;
    Now.SetNumUninitialized(Size.X * Size.Y);
    int32 Full = 0;
    for (int32 V = 0; V < Size.Y; ++V)
    {
        const float Wide = ((V + .5f) / Size.Y * 2.f - 1.f) * Out.HalfWide;
        for (int32 U = 0; U < Size.X; ++U)
        {
            const float Long = ((U + .5f) / Size.X * 2.f - 1.f) * Out.HalfLong;
            const float X = Out.Middle.X + Out.Along.X * Long - Out.Along.Y * Wide, Y = Out.Middle.Y + Out.Along.Y * Long + Out.Along.X * Wide;
            float Deep = Out.bWalk ? Walk(Out.Site, X, Y, Out.Owner) : Road(Out.Site, X, Y, Out.Owner);
            Full += Deep > Pool;
            if (Out.bFine)
            {
                // Only what stands, with a shore among the grains of the ground, and gone towards the border of the patch.
                Deep += .030f * Noise(X / 11.f, Y / 11.f, 101) + .022f * Noise(X / 5.f, Y / 5.f, 102);
                Deep = FMath::Clamp((Deep - .17f) * 1.7f, 0.f, .5f) * Between(0.f, 38.f, FMath::Min(Out.HalfWide - FMath::Abs(Wide), Out.HalfLong - FMath::Abs(Long)));
            }
            Now[V * Size.X + U] = uint8(Deep * 255.f + .5f);
        }
    }
    Out.Pools = float(Full) / Now.Num();
    for (;;)
    {
        TArray<uint8>& To = Out.Mips.AddDefaulted_GetRef();
        if (Out.bFine)
        {
            To.SetNumUninitialized(Now.Num() * 4);
            for (int32 I = 0; I < Now.Num(); ++I) reinterpret_cast<FColor*>(To.GetData())[I] = FColor(66, 66, 66, Now[I]);
        }
        else if (Out.Site.bLayers && !Out.bWalk)
        {
            // How much of the road the film hides: with a full shower four fifths and more, so that the stones and the patches under it show through. Less than that, and the
            // tracks are ribbons of dry grey again. What stands hides all.
            TArray<uint8> Cover;
            Cover.SetNumUninitialized(Now.Num());
            for (int32 I = 0; I < Now.Num(); ++I)
            {
                const float D = Now[I] / 255.f;
                Cover[I] = uint8(255.f * FMath::Lerp(FMath::Max(D * .55f, FMath::Min(D, .056f)), D, Between(.15f, .26f, D)) + .5f);
            }
            Pack(Cover, Size, To);
        }
        else Pack(Now, Size, To);
        if (FMath::Min(Size.X, Size.Y) <= (Out.bFine ? 16 : 4)) break;
        const FIntPoint Half = Size / 2;
        TArray<uint8> Small;
        Small.SetNumUninitialized(Half.X * Half.Y);
        for (int32 V = 0; V < Half.Y; ++V)
            for (int32 U = 0; U < Half.X; ++U)
            {
                const uint8* const At = &Now[V * 2 * Size.X + U * 2];
                Small[V * Half.X + U] = uint8((int32(At[0]) + At[1] + At[Size.X] + At[Size.X + 1] + 2) / 4);
            }
        Now = MoveTemp(Small);
        Size = Half;
        if (Out.bFine || Out.bWalk) continue;
        if (Out.Sheen.Num() == 0) Out.SheenSize = Size;
        PackSheen(Now, Size, Out.Sheen.AddDefaulted_GetRef(), Out.Site.bLayers);
    }
    Out.Took = float(FPlatformTime::Seconds() - Began);
}

UTexture2D* Hang(const TArray<TArray<uint8>>& Mips, FIntPoint Size, EPixelFormat Format, bool bColour)
{
    UTexture2D* const Map = Mips.Num() ? UTexture2D::CreateTransient(Size.X, Size.Y, Format) : nullptr;
    if (!Map || !Map->GetPlatformData() || Map->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Map->SRGB = bColour;
    Map->NeverStream = true;
    Map->LODGroup = TEXTUREGROUP_World;     // for its filter: one looks along the street at a flat angle
    Map->AddressX = Map->AddressY = TA_Clamp;
    for (int32 M = 0; M < Mips.Num(); ++M)
    {
        if (M > 0) Map->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Size.X >> M, Size.Y >> M, 1));
        FTexture2DMipMap& Mip = Map->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(Mips[M].Num());
        FMemory::Memcpy(Data, Mips[M].GetData(), Mips[M].Num());
        Mip.BulkData.Unlock();
    }
    Map->UpdateResource();
    return Map;
}

UTexture2D* Plain(FColor Colour)
{
    TArray<TArray<uint8>> One;
    One.AddDefaulted_GetRef().SetNumUninitialized(4 * 4 * 4);
    for (int32 I = 0; I < 16; ++I) reinterpret_cast<FColor*>(One[0].GetData())[I] = Colour;
    return Hang(One, FIntPoint(4, 4), PF_B8G8R8A8, false);
}
}

namespace
{
TAutoConsoleVariable<int32> CVarStreetWater(TEXT("palm.Weather.StreetWater"), 1,
    TEXT("1 = in the rain the streets carry water of their own: a film, pools in the hollows and along the kerbs; they grow while it rains and dry from the wheel tracks on. On a dry day most of the map's own puddles are faint. 0 = as before."), ECVF_Default);
TAutoConsoleVariable<float> CVarStreetWaterMuch(TEXT("palm.Weather.StreetWater.Much"), 1.f, TEXT("How much of it there is; 1 = as built, 0.6 = small pools, 1.5 = large ones."), ECVF_Default);
TAutoConsoleVariable<int32> CVarStreetWaterPools(TEXT("palm.Weather.StreetWater.Pools"), 1,
    TEXT("1 = on a dry day the few real pools of the map dry up under a high sun, too, and its wet tracks of tyres go. 0 = they stay full, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarStreetWaterEvening(TEXT("palm.Weather.StreetWater.Evening"), 1,
    TEXT("1 = the map's real pools are water in one piece along the kerbs, not clouds of specks. While the sun is low and the ground dry they are full and mirror the sky, and its hundred faint patches and wet tracks, white clouds all over the road, are not there. 0 = as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarStreetWaterDark(TEXT("palm.Weather.StreetWater.Dark"), 1,
    TEXT("1 = asphalt gets black as soon as it is wet, and what one sees in it are the lights and the signs. 0 = it stays bright, as before: under a warm lamp it looked like dry earth."), ECVF_Default);
TAutoConsoleVariable<int32> CVarStreetWaterFine(TEXT("palm.Weather.StreetWater.Fine"), 16, TEXT("How many of the pools next to the camera are painted finer and have rings, 0 to 16."), ECVF_Default);
TAutoConsoleVariable<int32> CVarStreetWaterRecall(TEXT("palm.Weather.StreetWater.Recall"), 1,
    TEXT("1 = where no fine patch of water is worth its while is remembered. 0 = the same places are worked out again in every frame, as before; the picture is the same."));
TAutoConsoleVariable<int32> CVarWetLayers(TEXT("palm.Wet.Layers"), 1,
    TEXT("1 = a wet road is a mirror only where water stands; the film on the asphalt blurs and draws out what it mirrors and lets the stones through, and the crown and the tracks are duller. 0 = as before: all of it is one mirror. Only while it is wet."), ECVF_Default);
TAutoConsoleVariable<float> CVarWetLayersRough(TEXT("palm.Wet.Layers.Rough"), 1.f, TEXT("How much the film on the asphalt blurs, times this; 0.6 = clearer, 1.4 = duller."), ECVF_Default);
constexpr float PoolDry = .2f, Gone = -1.f;     // the opacity of a pool that has dried to a patch, most of the map's patches are painted with .3; and that of which nothing is left
const FLinearColor Stone(.85f, .92f, 1.f);      // on the picture's dark grey: wet stone, a little cold
const FLinearColor Asphalt(.163f, .198f, .246f);        // the same, wet through: it drinks the light
constexpr float Brick = .45f;                   // the walks keep more of their own
// The road itself has no number for its colour, so the film has to be the wet of the asphalt, too: it covers the road this much sooner, for a shower turns it dark in
// ten seconds, but never more of it than this. With ten a quarter of the road was a fifth dry, and under a warm lamp that was mud; how thin the water is shows in the shine.
constexpr float FilmSoon = 3.6f, FilmMost = 14.f;
// The picture of a pool in one piece: half its side, for eight metres of water two and a half wide; how that lies in it, in degrees; and where its middle is.
constexpr double WholeHalf = 420., WholeTurn = -23.8, WholeU = -.017, WholeV = -.066;

// It reads the picture at u + offset + u * tile.
void Dress(UMaterialInstanceDynamic& Look, const UMaterialInterface& As, float Tile, float Offset)
{
    for (const TCHAR* const Part : {TEXT("Base Color"), TEXT("RMA"), TEXT("Normal")})
    {
        UTexture* Picture = nullptr;
        if (As.GetTextureParameterValue(FHashedMaterialParameterInfo(FName(Part)), Picture) && Picture) Look.SetTextureParameterValue(Part, Picture);
    }
    Look.SetScalarParameterValue(TEXT("TileU"), Tile);
    Look.SetScalarParameterValue(TEXT("U Offset"), Offset);
}
}

bool UPalmStreetWater::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UPalmStreetWater::Begin(UWorld& World)
{
    if (IsValid(Holder)) return true;
    Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = Base && GPixelFormats[PF_DXT5].Supported ? World.SpawnActor<AActor>(Params) : nullptr;
    Sleek = PalmWaterPaint::Plain(FColor(255, 0, 255));         // how rough, how much of a metal, how shaded
    Level = PalmWaterPaint::Plain(FColor(128, 128, 255));
    if (!Holder || !Sleek || !Level)
    {
        bMissing = true;
        Holder = nullptr;
        UE_LOG(LogTemp, Warning, TEXT("PALM_STREETWATER nothing to paint with: the streets get wet as before"));
        return false;
    }
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    Decals.Reset();
    Looks.Reset();
    Maps.Reset();
    Sheens.Reset();
    Decals.SetNum(PalmWaterPaint::MaxStrips + PalmWaterPaint::MaxPatches);
    Looks.SetNum(Decals.Num());
    Maps.SetNum(Decals.Num());
    Sheens.SetNum(PalmWaterPaint::MaxStrips);
    OnWalk.Init(false, Decals.Num());
    Strips.Reset();
    Strips.SetNum(PalmWaterPaint::MaxStrips);
    Patches.Reset();
    Patches.SetNum(PalmWaterPaint::MaxPatches);
    Painting.Reset();
    PaintSlot = INDEX_NONE;
    Hung = Fined = 0;
    NextChoice = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER begins pieces=%d lanes=%d"), PalmMapBeach::RoadRectCount, PalmMapBeach::LaneCount);
    return true;
}

// Everything goes, the pictures too: the next rain paints them anew, before one can see it is wet.
void UPalmStreetWater::Dry(const TCHAR* Why)
{
    if (!bOn) return;
    bOn = bFull = false;
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Decals.Reset();
    Looks.Reset();
    Maps.Reset();
    Sheens.Reset();
    Strips.Reset();
    Patches.Reset();
    Painting.Reset();
    Slope = nullptr;
    Rings = 0.f;
    Amount = -1.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER %s hung=%d fine=%d"), Why, Hung, Fined);
    Hung = Fined = 0;
}

bool UPalmStreetWater::Lay(int32 Slot, int32 Order)
{
    if (Decals[Slot]) return true;
    UDecalComponent* const Decal = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
    Decal->SetMobility(EComponentMobility::Movable);
    Decal->SetupAttachment(Holder->GetRootComponent());
    Decal->SetUsingAbsoluteLocation(true);
    Decal->SetUsingAbsoluteRotation(true);
    Decal->DecalSize = FVector(10., 100., 100.);
    Decal->SetFadeScreenSize(0.f);
    Decal->SetSortOrder(Order);
    Decal->SetDecalMaterial(Base);
    Decal->SetVisibility(false);
    Decal->RegisterComponent();
    UMaterialInstanceDynamic* const Look = Decal->CreateDynamicMaterialInstance();
    if (!Look) { Decal->DestroyComponent(); return false; }
    Look->SetScalarParameterValue(TEXT("Opacity"), -1.f);
    Look->SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
    Look->SetTextureParameterValue(TEXT("RMA"), Sleek);
    Look->SetTextureParameterValue(TEXT("Normal"), Level);
    Decals[Slot] = Decal;
    Looks[Slot] = Look;
    Tint(Slot);
    return true;
}

// The colour of the ground under the water, and whether the picture of how smooth it is counts.
void UPalmStreetWater::Tint(int32 Slot)
{
    UMaterialInstanceDynamic* const Look = Looks[Slot];
    if (!Look) return;
    // A film that lets some of the road through has to be darker itself, or the street would get grey.
    const bool bLayered = Strips.IsValidIndex(Slot) && Strips[Slot].bLayers;
    Look->SetVectorParameterValue(TEXT("Albedo Color"), !bDark ? Stone : OnWalk[Slot] ? Stone * Brick : bLayered ? Asphalt * .4f : Asphalt);
    if (!Strips.IsValidIndex(Slot)) return;
    UTexture2D* const Sheen = bDark && !OnWalk[Slot] ? Sheens[Slot].Get() : nullptr;
    Look->SetTextureParameterValue(TEXT("RMA"), Sheen ? Sheen : Sleek.Get());
    Strips[Slot].Set = -2.f;
    Strips[Slot].Rough = -1.f;
}

// A decal looks along its X; its picture runs from left to right along its Z and from top to bottom along its Y.
void UPalmStreetWater::Place(int32 Slot, const PalmWaterPaint::FPicture& Picture)
{
    UDecalComponent* const Decal = Decals[Slot];
    const double Z = double(PalmMapBeach::RoadSurfaceZCm) + (Picture.bWalk ? PalmWaterPaint::WalkHigh - .5 : .5);
    Decal->SetWorldLocationAndRotation(FVector(Picture.Middle.X, Picture.Middle.Y, Z), FRotator(-90., FMath::RadiansToDegrees(FMath::Atan2(Picture.Along.Y, Picture.Along.X)), 0.));
    Decal->SetRelativeScale3D(FVector(PalmWaterPaint::HalfHigh / 10., Picture.HalfWide / 100., Picture.HalfLong / 100.));
    Decal->SetVisibility(true);
}

void UPalmStreetWater::Start(int32 Slot, const TSharedRef<PalmWaterPaint::FPicture, ESPMode::ThreadSafe>& Picture)
{
    Painting = Picture;
    PaintSlot = Slot;
    UE::Tasks::Launch(UE_SOURCE_LOCATION, [Picture] { PalmWaterPaint::Paint(*Picture); Picture->bDone = true; }, UE::Tasks::ETaskPriority::BackgroundLow);
}

// The nearest pieces of street first. One keeps its picture while there is room, so that a cut back finds it.
void UPalmStreetWater::Choose(const FVector& Camera)
{
    using namespace PalmWaterPaint;
    struct FWish { float Away; int32 Owner; };
    TArray<FWish, TInlineAllocator<128>> Wishes;
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
    {
        const FPiece R = PieceAt(I);
        const float Dx = float(Camera.X) - R.Middle.X, Dy = float(Camera.Y) - R.Middle.Y;
        const float Away = FMath::Sqrt(FMath::Square(FMath::Max(FMath::Abs(Dx * R.Along.X + Dy * R.Along.Y) - R.HalfLong, 0.f)) + FMath::Square(FMath::Max(FMath::Abs(Dy * R.Along.X - Dx * R.Along.Y) - R.HalfWide, 0.f)));
        if (Away < RoadReach) Wishes.Add({Away, I * 3});
        if (Away < WalkReach) for (int32 Side = 1; Side <= 2; ++Side) Wishes.Add({Away + 1500.f, I * 3 + Side});
    }
    Wishes.Sort([](const FWish& A, const FWish& B) { return A.Away < B.Away; });
    if (Wishes.Num() > Strips.Num()) Wishes.SetNum(Strips.Num());
    for (FStrip& Strip : Strips)
    {
        const FWish* const Mine = Wishes.FindByPredicate([&Strip](const FWish& Wish) { return Wish.Owner == Strip.Owner; });
        Strip.bWanted = Mine != nullptr;
        if (Mine) Strip.Away = Mine->Away;
    }
    if (Painting) return;
    for (const FWish& Wish : Wishes)
    {
        const int32 Side = Wish.Owner % 3;
        int32 Slot = Strips.IndexOfByPredicate([&Wish](const FStrip& Strip) { return Strip.Owner == Wish.Owner; });
        if (Slot == INDEX_NONE)
        {
            Slot = Strips.IndexOfByPredicate([](const FStrip& Strip) { return Strip.Owner == INDEX_NONE; });
            if (Slot == INDEX_NONE) Slot = Strips.IndexOfByPredicate([](const FStrip& Strip) { return !Strip.bWanted; });
            if (Slot == INDEX_NONE || !Lay(Slot, 4)) return;
            Decals[Slot]->SetVisibility(false);
            Strips[Slot] = FStrip();
            Strips[Slot].Owner = Wish.Owner;
            Strips[Slot].Away = Wish.Away;
            Strips[Slot].bWanted = true;
        }
        else if (Side > 0 || !Strips[Slot].bPainted || (Strips[Slot].bLines == bDark && Strips[Slot].bLayers == (bDark && bLayers))) continue;      // or else that switch was turned: the old picture hangs till the other one is painted
        const FPiece R = PieceAt(Wish.Owner / 3);
        const TSharedRef<FPicture, ESPMode::ThreadSafe> Picture = MakeShared<FPicture, ESPMode::ThreadSafe>();
        Picture->Owner = Wish.Owner;
        Picture->bWalk = Side > 0;
        Picture->Along = R.Along;
        Picture->Middle = R.Middle + FVector2f(-R.Along.Y, R.Along.X) * (Side == 0 ? 0.f : (R.HalfWide + WalkWide * .5f) * (Side == 1 ? -1.f : 1.f));
        Picture->HalfLong = R.HalfLong;
        Picture->HalfWide = Side == 0 ? R.HalfWide : WalkWide * .5f;
        Picture->Size = FIntPoint(FMath::Clamp(int32(FMath::RoundUpToPowerOfTwo(uint32(R.HalfLong * 2.f / 6.5f))), 256, 4096), Side == 0 ? 256 : 64);
        Picture->Site = Round(Picture->Middle, Picture->Along, Picture->HalfLong, Picture->HalfWide);
        Picture->Site.bLines = bDark && Side == 0;
        Picture->Site.bLayers = bLayers && bDark && Side == 0;
        Start(Slot, Picture);
        return;
    }
}

bool UPalmStreetWater::Collect()
{
    if (!Painting || !Painting->bDone) return false;
    const TSharedPtr<PalmWaterPaint::FPicture, ESPMode::ThreadSafe> Picture = Painting;
    const int32 Slot = PaintSlot;
    Painting.Reset();
    PaintSlot = INDEX_NONE;
    if (!Decals.IsValidIndex(Slot) || !Decals[Slot] || !Looks[Slot]) return true;
    if (!Picture->bFine)
    {
        Maps[Slot] = PalmWaterPaint::Hang(Picture->Mips, Picture->Size, PF_DXT5, true);
        if (!Maps[Slot]) return true;
        Looks[Slot]->SetTextureParameterValue(TEXT("Base Color"), Maps[Slot]);
        Sheens[Slot] = Picture->Sheen.Num() ? PalmWaterPaint::Hang(Picture->Sheen, Picture->SheenSize, PF_DXT1, false) : nullptr;
        OnWalk[Slot] = Picture->bWalk;
        Strips[Slot].bLayers = Picture->Site.bLayers;
        Tint(Slot);
        Place(Slot, *Picture);
        Strips[Slot].bPainted = true;
        Strips[Slot].bLines = Picture->Site.bLines;
        ++Hung;
        PalmCity::Did(TEXT("street water"));
        UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER hung=%d piece=%d%s size=%dx%d pools=%.1f%% took=%.2f away=%.0fm"), Hung, Picture->Owner / 3, Picture->bWalk ? TEXT(" walk") : TEXT(""),
            Picture->Size.X, Picture->Size.Y, 100.f * Picture->Pools, Picture->Took, Strips[Slot].Away / 100.f);
        return true;
    }
    const int32 Index = Slot - Strips.Num();
    if (!Patches.IsValidIndex(Index)) return true;
    if (!Maps[Slot])
    {
        Maps[Slot] = PalmWaterPaint::Hang(Picture->Mips, Picture->Size, PF_B8G8R8A8, true);
        if (!Maps[Slot]) return true;
        Looks[Slot]->SetTextureParameterValue(TEXT("Base Color"), Maps[Slot]);
    }
    else for (int32 M = 0; M < Picture->Mips.Num(); ++M)
    {
        // The same texture again with another picture; both copies go when the renderer has read them.
        const int32 Side = Picture->Size.X >> M, Bytes = Picture->Mips[M].Num();
        uint8* const Copy = static_cast<uint8*>(FMemory::Malloc(Bytes));
        FMemory::Memcpy(Copy, Picture->Mips[M].GetData(), Bytes);
        Maps[Slot]->UpdateTextureRegions(M, 1, new FUpdateTextureRegion2D(0, 0, 0, 0, Side, Side), Side * 4, 4, Copy,
            [](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
    }
    Place(Slot, *Picture);
    if (OnWalk[Slot] != Picture->bWalk) { OnWalk[Slot] = Picture->bWalk; Tint(Slot); }
    Looks[Slot]->SetTextureParameterValue(TEXT("Normal"), Slope ? Slope.Get() : Level.Get());
    Looks[Slot]->SetScalarParameterValue(TEXT("Normal Intensity"), Rings);
    Patches[Index].bPainted = true;
    ++Fined;
    return true;
}

// The material's opacity is a * (1 + Opacity - a), a being the depth in the picture: minus one is nothing at all, and the deepest places fill first.
void UPalmStreetWater::Pour(int32 Slot, float Show, float& Set, float& Rough)
{
    const bool bFilm = bDark && Sheens.IsValidIndex(Slot) && Sheens[Slot];
    const float Much = bFilm ? FMath::Min((Amount + 1.f) * FilmSoon, FMath::Max(FilmMost, Amount + 1.f)) - 1.f : Amount;
    const float Goal = FMath::Lerp(-1.f, Much, FMath::SmoothStep(0.f, 1.f, Show)), Gloss = bFilm && Strips[Slot].bLayers ? Layered * FMath::Lerp(1.f, .85f, Calm) : bFilm ? FMath::Lerp(.2f, .15f, Calm) : FMath::Lerp(.075f, .03f, Calm);
    UMaterialInstanceDynamic* const Look = Looks[Slot];
    if (FMath::Abs(Goal - Set) > .03f) { Set = Goal; Look->SetScalarParameterValue(TEXT("Opacity"), Goal); }
    if (FMath::Abs(Gloss - Rough) > .004f) { Rough = Gloss; Look->SetScalarParameterValue(TEXT("Roughness"), Gloss); }
}

// The pools near the camera, two metres by two at a time: a few places a frame are asked how deep they are.
void UPalmStreetWater::MovePatches(const FVector& Camera, const FVector& Ahead, bool bSpare, float DeltaTime)
{
    using namespace PalmWaterPaint;
    const int32 Most = Camera.Z > 1500. ? 0 : FMath::Clamp(CVarStreetWaterFine.GetValueOnGameThread(), 0, Patches.Num()) / (bSpare ? 2 : 1);
    const FVector2f Eye{FVector2D(Camera)};
    const auto Middle = [](const FIntPoint& Cell) { return FVector2f((Cell.X + .5f) * PatchCell, (Cell.Y + .5f) * PatchCell); };
    int32 Free = INDEX_NONE, Last = INDEX_NONE;
    float Farthest = 0.f;
    for (int32 I = 0; I < Patches.Num(); ++I)
    {
        FPatch& Patch = Patches[I];
        if (Patch.Cell.X == MAX_int32) { if (I < Most && Free == INDEX_NONE) Free = I; continue; }
        if (!Patch.bPainted) continue;
        const float Away = FVector2f::Distance(Middle(Patch.Cell), Eye);
        if (I >= Most || Away > 2300.f || Amount < .3f) Patch.bLeaves = true;
        if (!Patch.bLeaves && Away > Farthest) { Farthest = Away; Last = I; }
        Patch.Show = Away > 4000.f ? 0.f : FMath::FInterpConstantTo(Patch.Show, Patch.bLeaves ? 0.f : 1.f, DeltaTime, 2.5f);
        if (Patch.bLeaves && Patch.Show <= 0.f)
        {
            Decals[Strips.Num() + I]->SetVisibility(false);
            Patch = FPatch();
            continue;
        }
        Pour(Strips.Num() + I, Patch.Show, Patch.Set, Patch.Rough);
    }
    if (const bool bWant = CVarStreetWaterRecall.GetValueOnGameThread() != 0; bWant != bRecalls)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER_RECALL was=%d frames=%lld asked=%lld spared=%lld us_a_frame=%.2f"), bRecalls ? 1 : 0, Looked, Asked, Spared, Looked ? AskedFor * 1.e6 / Looked : 0.);
        bRecalls = bWant;
        Shallow.Reset();
        Asked = Spared = Looked = 0;
        AskedFor = 0.;
    }
    if (Painting || Most == 0 || Amount < .8f) return;
    ++Looked;
    const double From = FPlatformTime::Seconds();
    ON_SCOPE_EXIT { AskedFor += FPlatformTime::Seconds() - From; };
    constexpr int32 Wide = 17;
    const FVector2f Way = FVector2f(FVector2D(Ahead)).GetSafeNormal() * 600.f;
    const FIntPoint Centre(FMath::FloorToInt32((Eye.X + Way.X) / PatchCell), FMath::FloorToInt32((Eye.Y + Way.Y) / PatchCell));
    for (int32 Try = 0; Try < 4; ++Try)
    {
        NextCell = (NextCell + 1) % (Wide * Wide);
        const FIntPoint Cell = Centre + FIntPoint(NextCell % Wide - Wide / 2, NextCell / Wide - Wide / 2);
        const FVector2f At = Middle(Cell);
        const float Away = FVector2f::Distance(At, Eye);
        if (Away > 1800.f || (Free == INDEX_NONE && Away > Farthest - 400.f)) continue;
        if (Patches.ContainsByPredicate([&Cell](const FPatch& Patch) { return Patch.Cell == Cell; })) continue;
        if (bRecalls && Shallow.Contains(Cell)) { ++Spared; continue; }
        ++Asked;
        const auto Pass = [this, &Cell]() { if (!bRecalls) return; if (Shallow.Num() >= 4096) Shallow.Reset(); Shallow.Add(Cell); };
        const FSite Site = Round(At, FVector2f(1.f, 0.f), PatchHalf, PatchHalf);
        if (Site.Rects.Num() == 0) { Pass(); continue; }
        const bool bWalk = Clear(Site, At.X, At.Y, nullptr) > 0.f;
        int32 Deep = 0;
        for (const FVector2f& Off : {FVector2f(0.f, 0.f), FVector2f(55.f, 55.f), FVector2f(-55.f, 55.f), FVector2f(55.f, -55.f), FVector2f(-55.f, -55.f)})
            Deep += (bWalk ? Walk(Site, At.X + Off.X, At.Y + Off.Y, INDEX_NONE) : Road(Site, At.X + Off.X, At.Y + Off.Y, INDEX_NONE)) > Pool;
        if (Deep < 2) { Pass(); continue; }
        if (Free == INDEX_NONE) { if (Last != INDEX_NONE) Patches[Last].bLeaves = true; return; }
        if (!Lay(Strips.Num() + Free, 5)) return;
        Patches[Free] = FPatch();
        Patches[Free].Cell = Cell;
        const TSharedRef<FPicture, ESPMode::ThreadSafe> Picture = MakeShared<FPicture, ESPMode::ThreadSafe>();
        Picture->bFine = true;
        Picture->bWalk = bWalk;
        Picture->Middle = At;
        const uint32 Turn = (GetTypeHash(Cell.X) * 31u + GetTypeHash(Cell.Y)) & 3u;      // all have the same rings: turned, one does not see it
        Picture->Along = Turn == 0u ? FVector2f(1.f, 0.f) : Turn == 1u ? FVector2f(0.f, 1.f) : Turn == 2u ? FVector2f(-1.f, 0.f) : FVector2f(0.f, -1.f);
        Picture->HalfLong = Picture->HalfWide = PatchHalf;
        Picture->Size = FIntPoint(FineSide, FineSide);
        Picture->Site = Site;
        Start(Strips.Num() + Free, Picture);
        return;
    }
}

void UPalmStreetWater::Ripple(UTexture2D* Slopes, float Strength)
{
    if (!bOn) return;
    const bool bStronger = FMath::Abs(Strength - Rings) > .02f;
    if (Slopes == Slope && !bStronger) return;
    Slope = Slopes;
    if (bStronger) Rings = Strength;
    for (int32 I = 0; I < Patches.Num(); ++I)
    {
        UMaterialInstanceDynamic* const Look = Patches[I].bPainted ? Looks[Strips.Num() + I].Get() : nullptr;
        if (!Look) continue;
        Look->SetTextureParameterValue(TEXT("Normal"), Slope ? Slope.Get() : Level.Get());
        if (bStronger) Look->SetScalarParameterValue(TEXT("Normal Intensity"), Rings);
    }
}

void UPalmStreetWater::Step(UWorld& World, const FVector& Camera, const FVector& Ahead, float Rain, float Wet, bool bSpare, float DeltaTime)
{
    Damp = Wet;
    // The film comes with the wet. What stands comes with the time it rains, and leaves more slowly; it goes on while the switch is off, so that both ways show the same rain.
    Standing = FMath::Clamp(Standing + (Rain > 0.f ? Rain / 45.f : -1.f / 70.f) * DeltaTime, 0.f, FMath::Clamp(Wet / .3f, 0.f, 1.f));
    const bool bWanted = CVarStreetWater.GetValueOnGameThread() != 0 && !bMissing && PalmBeachTraffic::Active();
    if (!bWanted) { Dry(TEXT("off")); return; }
    float Goal = Wet < .12f ? FMath::Lerp(-1.f, .1f, FMath::Max(Wet, 0.f) / .12f) : .1f + 2.3f * (Wet - .12f) / .88f + 2.1f * Standing * FMath::Min(Wet * 1.5f, 1.f);
    Goal = (Goal + 1.f) * FMath::Clamp(CVarStreetWaterMuch.GetValueOnGameThread(), 0.f, 2.f) - 1.f;
    // Rain comes and goes slower than this. A wetness set by hand jumps, and the water runs after it; with no time to do so, or nothing painted yet, it is there at once.
    Amount = DeltaTime <= 0.f || Hung == 0 ? Goal : FMath::FInterpConstantTo(Amount, Goal, DeltaTime, .15f + 1.4f * FMath::Abs(Goal - Amount));
    if (Rain <= 0.f && Wet <= 0.f && Amount <= -1.f) { Dry(TEXT("dry")); return; }
    if (!Begin(World)) return;
    bOn = true;
    if (const bool bNow = CVarStreetWaterDark.GetValueOnGameThread() != 0; bNow != bDark)
    {
        bDark = bNow;
        for (int32 I = 0; I < Looks.Num(); ++I) Tint(I);
    }
    if (const bool bNow = CVarWetLayers.GetValueOnGameThread() != 0; bNow != bLayers || !bSaidLayers)
    {
        bLayers = bNow;
        bSaidLayers = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_WETLAYERS on=%d"), bLayers ? 1 : 0);
    }
    // While it is wet the weather makes everything smoother with the renderer's own multiplier, where the build has one. The film asks for what is to be seen in the end.
    static const IConsoleVariable* const Smoother = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Roughness.Max"));
    Layered = PalmWaterPaint::LayerRough * FMath::Clamp(CVarWetLayersRough.GetValueOnGameThread(), .2f, 2.f) / (Smoother ? FMath::Clamp(Smoother->GetFloat(), .3f, 1.f) : 1.f);
    Calm = FMath::FInterpConstantTo(Calm, 1.f - FMath::Clamp(Rain, 0.f, 1.f), DeltaTime, .4f);
    if (Standing >= 1.f && !bFull) { bFull = true; UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER full %s"), *Status()); }
    else if (Standing < .5f) bFull = false;

    NextChoice -= DeltaTime;
    if (Collect() || NextChoice <= 0.f)
    {
        NextChoice = .4f;
        Choose(Camera);
    }
    for (int32 I = 0; I < Strips.Num(); ++I)
    {
        FStrip& Strip = Strips[I];
        if (!Strip.bPainted) continue;
        Strip.Show = FMath::Min(Strip.Show + DeltaTime / 1.2f, 1.f);
        Pour(I, Strip.Show, Strip.Set, Strip.Rough);
    }
    MovePatches(Camera, Ahead, bSpare, DeltaTime);
}

// The map came with some hundred and sixty puddles: a few painted as water, most as faint patches. The look fills them all; the night and the rain are the better for it,
// for then they have lamps and signs to mirror. On a dry day:
// - The sun is high: each patch is as strong as it was painted, and the pools are dry, or the streets shone as if after a shower.
// - The sun is low: the pools are full, for clean water with the evening sky in it is the best the street has. The patches are gone. Their edge is noise, and weak they
//   are nothing but edge: under a bright sky the road looked as if somebody had spilt salt on it.
// - The wet tracks of tyres in the lanes, twenty metres long, are gone at any hour.
void UPalmStreetWater::Parch(UWorld& World, float DeltaTime)
{
    const FPalmCityState& City = PalmCity::Now(&World);
    const APlayerController* const PC = World.GetFirstPlayerController();
    if (CVarStreetWater.GetValueOnGameThread() == 0 || !City.bWeather) { Quench(); return; }
    if (!PC || !PC->PlayerCameraManager) return;
    const float Wet = FMath::Max(Damp, Standing);
    const bool bNow = CVarStreetWaterEvening.GetValueOnGameThread() != 0, bJump = FMath::Abs(City.Hour - HourWas) > .3f || bNow != bSunk;      // the hands of the clock were moved
    HourWas = City.Hour;
    bSunk = bNow;
    NextGather -= DeltaTime;
    if (!bNow) Scatter();
    else if (NextGather <= 0.f) { NextGather = UPalmMapStage::Cover(&World) > 0.f ? .3f : 5.f; Gather(World); }     // parts of the city come in later
    int32 Now = City.Hour > 8.6f && City.Hour < 16.2f ? 2 : City.Hour > 5.4f && City.Hour < 19.4f ? 1 : 0;
    if (Wet > (Sun > 0 ? .12f : .04f)) Now = 0;
    const float High = FMath::SmoothStep(7.5f, 9.5f, City.Hour) * (1.f - FMath::SmoothStep(16.3f, 17.3f, City.Hour)) * (1.f - FMath::Clamp(Wet * 4.f, 0.f, 1.f));
    if (Faints.Num() == 0 && (bSunk ? Now == 0 : High <= 0.f)) { Sun = 0; Parched = 0.f; return; }
    bool bAtOnce = bJump;
    if (Faints.Num() == 0)
    {
        NextParch -= DeltaTime;
        if (NextParch > 0.f) return;
        NextParch = 5.f;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> All;
        FPalmBeachLook::Puddles(&World, FVector::ZeroVector, 1.e7f, All);
        TArray<FFaint> Real;
        for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : All)
        {
            UMaterialInstanceDynamic* const Look = Weak.Get();
            UDecalComponent* const Decal = Look ? Look->GetTypedOuter<UDecalComponent>() : nullptr;
            float Painted = 1.f;
            if (!Decal || !Look->Parent || !Look->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Opacity"))), Painted)) continue;
            const float Full = Look->K2_GetScalarParameterValue(TEXT("Opacity"));
            if (Painted < Full - .1f) Faints.Add({Decal, Painted, Full});
            else Real.Add({Decal, FMath::Min(PoolDry, Full), Full, 0.f, 1});
        }
        const int32 Clear = Real.Num(), Weak = Faints.Num();
        for (TObjectIterator<UDecalComponent> It; It; ++It)
        {
            UMaterialInstanceDynamic* const Look = It->GetWorld() == &World ? Cast<UMaterialInstanceDynamic>(It->GetDecalMaterial()) : nullptr;
            if (Look && Look->Parent && Look->Parent->GetName().Contains(TEXT("WetTires"))) Real.Add({*It, Gone, Look->K2_GetScalarParameterValue(TEXT("Opacity")), 0.f, 2});
        }
        Faints.Append(Real);            // last, for Fade asks the first one, and with the switch off a pool never changes
        if (Faints.Num() == 0) return;
        Brim = Faints[0].Shown;
        if (UPalmMapStage::Cover(&World) > 0.f) { bAtOnce = true; Parched = High; }     // nobody has seen them full yet
        UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER dry day: the map has patches=%d pools=%d tracks=%d, sun=%d switches=%d%d"), Weak, Clear, Faints.Num() - Weak - Clear, Now,
            bSunk ? 1 : 0, CVarStreetWaterPools.GetValueOnGameThread() != 0 ? 1 : 0);
    }
    if (Now != Sun)
    {
        Sun = Now;
        for (int32 I = 0; I < Faints.Num(); ++I) Faints[I].Wait = 5.f * FMath::Frac(I * .618034f);
    }
    Parched = FMath::FInterpConstantTo(Parched, High, DeltaTime, .03f + .5f * FMath::Abs(High - Parched));
    Fade(PC->PlayerCameraManager->GetCameraLocation(), PC->PlayerCameraManager->GetCameraRotation().Vector(), DeltaTime, bAtOnce);
}

void UPalmStreetWater::Quench()
{
    for (const FFaint& Each : Faints)
        if (UDecalComponent* const Decal = Each.Decal.Get())
        {
            if (UMaterialInstanceDynamic* const Look = Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial())) Look->SetScalarParameterValue(TEXT("Opacity"), Brim);
            Decal->SetVisibility(true);
        }
    Faints.Reset();
    Parched = NextParch = 0.f;
    Sun = 0;
    Scatter();
}

// A pool of the map is a picture twenty metres wide with its middle on the kerb: two small hearts in a cloud of specks. From a car, with the sun low, the specks are what one
// sees, and that is salt again. Its set has another picture, of water all in one piece. So the pools get that, no longer than two cars, and lie in the gutter, where water stays.
void UPalmStreetWater::Gather(UWorld& World)
{
    using namespace PalmWaterPaint;
    Pools.RemoveAll([](const FPool& Each) { return !Each.Decal.IsValid(); });
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> All;
    FPalmBeachLook::Puddles(&World, FVector::ZeroVector, 1.e7f, All);
    const UMaterialInterface* As = nullptr;
    int32 Kerbs = 0;
    const int32 Before = Pools.Num();
    for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : All)
    {
        UMaterialInstanceDynamic* const Look = Weak.Get();
        UDecalComponent* const Decal = Look ? Look->GetTypedOuter<UDecalComponent>() : nullptr;
        float Painted = 0.f;
        if (!Decal || !Look->Parent || !Look->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Opacity"))), Painted) || Painted < .95f) continue;
        if (Pools.ContainsByPredicate([Decal](const FPool& Each) { return Each.Decal == Decal; })) continue;
        if (!As) As = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_AsphaltPuddle01.MI_AsphaltPuddle01"));
        if (!As) return;
        const FTransform Was = Decal->GetComponentTransform();
        FVector At = Was.GetLocation();
        FVector2f Way = FVector2f(FVector2D(Was.GetUnitAxis(EAxis::Y)));       // off the streets: the way its two hearts lay
        bool bKerb = false;
        for (int32 I = 0; I < PalmMapBeach::RoadRectCount && !bKerb; ++I)
        {
            const FPiece R = PieceAt(I);
            const float Dx = float(At.X) - R.Middle.X, Dy = float(At.Y) - R.Middle.Y, Long = Dx * R.Along.X + Dy * R.Along.Y, Wide = Dy * R.Along.X - Dx * R.Along.Y;
            if (FMath::Abs(Long) > R.HalfLong || FMath::Abs(Wide) > R.HalfWide + 300.f) continue;
            const FSite Site = Round(R.Middle + R.Along * Long, R.Along, 3000.f, R.HalfWide);
            const FPiece* const Mine = Site.Rects.FindByPredicate([I](const FPiece& Each) { return Each.Index == I; });
            // Where a street comes in there is no kerb: to one side of it, then.
            for (int32 Step = 0; Step < 26 && !bKerb; ++Step)
            {
                const float To = Long + 160.f * ((Step + 1) / 2) * (Step & 1 ? 1.f : -1.f);
                const FVector2f Try = R.Middle + R.Along * To + FVector2f(-R.Along.Y, R.Along.X) * (R.HalfWide - 60.f) * (Wide < 0.f ? -1.f : 1.f);
                if (FMath::Abs(To) > R.HalfLong - 500.f || Clear(Site, Try.X, Try.Y, Mine) < 500.f) continue;
                At = FVector(Try.X, Try.Y, double(PalmMapBeach::RoadSurfaceZCm) + .5);
                Way = R.Along;
                bKerb = true;
            }
        }
        FRandomStream Rng(int32(Was.GetLocation().X) * 73 + int32(Was.GetLocation().Y));
        const bool bMirrored = Rng.FRand() < .5f;
        const double Half = WholeHalf * Rng.FRandRange(.85f, 1.12f), Yaw = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)) + (bMirrored ? WholeTurn : -WholeTurn) + (Rng.FRand() < .5f ? 180. : 0.) + Rng.FRandRange(-2.f, 2.f);
        const FQuat Face = FRotator(-90., Yaw, 0.).Quaternion();
        Pools.Add({Decal, Was, Decal->SortOrder});
        Decal->SetMobility(EComponentMobility::Movable);
        Decal->SetWorldTransform(FTransform(Face, At - Face.RotateVector(FVector(0., WholeV * Half, (bMirrored ? -WholeU : WholeU) * Half)), FVector(HalfHigh, Half, Half) / Decal->DecalSize));
        Decal->SetSortOrder(3);         // over the dirt of the gutter, under the water of the rain
        Dress(*Look, *As, bMirrored ? -2.f : 0.f, bMirrored ? 1.f : 0.f);
        Kerbs += bKerb ? 1 : 0;
    }
    if (Pools.Num() > Before) UE_LOG(LogTemp, Display, TEXT("PALM_STREETWATER pools in one piece=%d of %d, along a kerb=%d"), Pools.Num() - Before, Pools.Num(), Kerbs);
}

void UPalmStreetWater::Scatter()
{
    for (const FPool& Pool : Pools)
        if (UDecalComponent* const Decal = Pool.Decal.Get())
        {
            Decal->SetWorldTransform(Pool.Was);
            Decal->SetSortOrder(Pool.Order);
            UMaterialInstanceDynamic* const Look = Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial());
            if (!Look || !Look->Parent) continue;
            float Tile = 0.f, Offset = 0.f;         // as the map laid them, not as if it had none
            Look->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("TileU"))), Tile);
            Look->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("U Offset"))), Offset);
            Dress(*Look, *Look->Parent, Tile, Offset);
        }
    Pools.Reset();
    NextGather = 0.f;
}

float UPalmStreetWater::Wanted(const FFaint& Each) const
{
    if (Each.Kind > 0 && CVarStreetWaterPools.GetValueOnGameThread() == 0) return Brim;
    if (!bSunk) return FMath::Lerp(Brim, Each.Painted, FMath::RoundToFloat(Parched * 50.f) / 50.f);
    return Sun == 0 ? Brim : Each.Kind == 0 ? (Sun == 2 ? Each.Painted : Gone) : Each.Kind == 1 && Sun == 1 ? Brim : Gone;
}

// Half way to being gone is the salt again. So each takes two seconds, one after the other, and those he does not see no time at all. What is gone is not drawn.
// The look tells all of them at once how full the rain has them. The first shows whether it has, and how full that is.
void UPalmStreetWater::Fade(const FVector& Camera, const FVector& Ahead, float DeltaTime, bool bAtOnce)
{
    static const FName Opacity(TEXT("Opacity"));
    const auto LookOf = [](const FFaint& Each) { const UDecalComponent* const Decal = Each.Decal.Get(); return Decal ? Cast<UMaterialInstanceDynamic>(Decal->GetDecalMaterial()) : nullptr; };
    if (Faints.Num() == 0) return;
    UMaterialInstanceDynamic* const First = LookOf(Faints[0]);
    const float Now = First ? First->K2_GetScalarParameterValue(Opacity) : Faints[0].Shown;
    const bool bTold = Now != Faints[0].Shown;
    if (bTold) Brim = Now;
    bool bAll = bSunk ? Sun == 0 : Parched <= 0.f;
    for (FFaint& Each : Faints)
    {
        const float To = Wanted(Each);
        if (Each.Shown == To && !bTold) continue;
        UDecalComponent* const Decal = Each.Decal.Get();
        const FVector Off = Decal ? Decal->GetComponentLocation() - Camera : FVector::ZeroVector;
        if (bAtOnce || !bSunk || !Decal || (Off | Ahead) < .6 * Off.Size() - 900. || Off.SizeSquared() > FMath::Square(15000.)) Each.Shown = To;
        else if (Each.Wait > 0.f) Each.Wait -= DeltaTime;
        else Each.Shown = FMath::FInterpConstantTo(Each.Shown, To, DeltaTime, 1.f);
        bAll &= Each.Shown == To;
        if (UMaterialInstanceDynamic* const Look = LookOf(Each)) Look->SetScalarParameterValue(Opacity, Each.Shown);
        if (Decal) Decal->SetVisibility(Each.Shown > Gone);
    }
    if (bAll) { Faints.Reset(); NextParch = 0.f; }
}

float UPalmStreetWater::CoverAt(const FVector& At) const
{
    if (!bOn || Amount <= -1.f) return 0.f;
    const float X = float(At.X), Y = float(At.Y);
    const PalmWaterPaint::FSite Site = PalmWaterPaint::Round(FVector2f(X, Y), FVector2f(1.f, 0.f), 10.f, 10.f);
    float Deep = PalmWaterPaint::Road(Site, X, Y, INDEX_NONE);
    if (Deep <= 0.f) Deep = PalmWaterPaint::Walk(Site, X, Y, INDEX_NONE);
    return FMath::Clamp(Deep * (1.f + Amount - Deep), 0.f, 1.f);
}

bool UPalmStreetWater::OnStreet(const FVector& At)
{
    for (int32 I = 0; I < PalmMapBeach::RoadRectCount; ++I)
    {
        const PalmWaterPaint::FPiece R = PalmWaterPaint::PieceAt(I);
        const float Dx = float(At.X) - R.Middle.X, Dy = float(At.Y) - R.Middle.Y;
        if (FMath::Abs(Dx * R.Along.X + Dy * R.Along.Y) < R.HalfLong && FMath::Abs(Dy * R.Along.X - Dx * R.Along.Y) < R.HalfWide + PalmWaterPaint::WalkWide) return true;
    }
    return false;
}

FString UPalmStreetWater::Status() const
{
    int32 Painted = 0, Near = 0;
    for (const FStrip& Strip : Strips) Painted += Strip.bPainted ? 1 : 0;
    for (const FPatch& Patch : Patches) Near += Patch.bPainted ? 1 : 0;
    return FString::Printf(TEXT("streets=%d standing=%.2f amount=%.2f pieces=%d fine=%d"), bOn ? 1 : 0, Standing, Amount, Painted, Near);
}
