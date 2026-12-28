#include "PalmSkid.h"

#include "PalmCityState.h"
#include "PalmImpactFeedback.h"
#include "PalmStreetWater.h"
#include "PalmTiny.h"
#include "PalmTyre.h"
#include "PalmVehicle.h"
#include "PalmWheels.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TextureResource.h"
#include "TimerManager.h"

namespace PalmSkid
{
int32 GOn = 1;
FAutoConsoleVariableRef CVarOn(TEXT("palm.Ride.Skids"), GOn,
    TEXT("1 = a tyre that slides near the camera leaves rubber on the road and smokes; 0 = neither. Counts only while palm.Ride is 1."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GOn == 0) FPalmSkid::Sweep(); }), ECVF_Default);

int32 GSmoke = 1;
FAutoConsoleVariableRef CVarSmoke(TEXT("palm.Ride.Smoke"), GSmoke,
    TEXT("1 = a tyre that slides smokes thick and white, from pictures of real smoke; 0 = a thin haze, as before. Counts only while palm.Ride.Skids is 1."), ECVF_Default);

int32 GDust = 1;
FAutoConsoleVariableRef CVarDust(TEXT("palm.Ride.Dust"), GDust,
    TEXT("1 = on a dry beach the wheels of a near car throw up the sand; 0 = they do not, as before. Needs the thick smoke of palm.Ride.Smoke."), ECVF_Default);

int32 GTracks = 1;
FAutoConsoleVariableRef CVarTracks(TEXT("palm.Ride.Tracks"), GTracks,
    TEXT("1 = a near car leaves ruts in the sand of the beach, and on a wet road strips without water that close again; 0 = neither, as before. Counts only while palm.Ride.Skids is 1."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GTracks == 0) FPalmSkid::Sweep(); }), ECVF_Default);

constexpr int32 Puffs = 72, Thin = 24;                  // Thin: so many of them for the haze
constexpr int32 Across = 64, Along = 256, Deeper = 512; // the picture of a strip, in dots; Deeper: that of a rut is so long, for the marks of the tread

/** What lies on the ground in strips: rubber, a lane without water on a wet road, a rut in the sand. */
enum EStrip : uint8 { Rubbed, Lane, Rut, Damp, Kinds };        // Damp: the water a tyre carries out of a pool onto dry road
struct FSort
{
    int32 Many;                     // so many of them, the oldest is taken for the next one
    double Longest, Wide, Shows;    // cm: the longest strip, half as wide as its frame is, and how much ground the picture shows before it comes again
    float Reach;                    // cm: flat, for it is not to climb up what stands on it; sand has hollows
    int32 Order;                    // over what else lies there: the water of the rain, the colours of the beach
};
constexpr float Opens = .95f;       // a fresh lane: how much of the shine of the water is gone in it
constexpr int32 Pales = 8;          // so many of the oldest strips are on their way out
constexpr FSort Sorts[Kinds] = { { 72, 420., 14., 560., 7.f, 0 }, { 56, 450., 14., 560., 7.f, 6 }, { 48, 300., 26., 320., 22.f, 3 }, { 36, 420., 13., 560., 7.f, 1 } };

struct FPuff
{
    FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
    float Age = 2.f, Life = 1.f, Size = 0.f, Thick = 0.f, Seed = 0.f, Turn = 0.f;       // Age: 1 is the end
};

/** One wheel, from where it began to slide or last changed its way. */
struct FLine
{
    FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
    TWeakObjectPtr<UDecalComponent> Strip;
    double Seen = -10., Run = 0.;               // Run: how far it had slid where this strip begins
    FVector Up = FVector::UpVector;             // of the road
    float Owes = 0.f, Slip = 0.f, Fast = 0.f;   // Fast: how fast it went when it slid last, cm/s
    int32 Index = 0;                            // of the strip among its kind
    EStrip Kind = Rubbed;
    bool bRoad = false;
};

struct FPool
{
    TArray<TWeakObjectPtr<UDecalComponent>> Marks;
    TArray<double> Laid;                        // when the wheel was there last
    TArray<float> Shown;                        // of a lane: how open it still is, 0 when the water has closed over it. Of rubber: its Opacity
    int32 Next = 0, Count = 0;
};

struct FSkids
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Cloud;
    FPool Pools[Kinds];
    TMap<uint64, FLine> Lines;
    TMap<uint64, float> Soaked;                 // of each wheel: how much water it still carries, 0 to 1
    TArray<float> Wrote;                        // of the damp strips: how much was laid
    TMap<uint64, float> Sand;                   // of each wheel on the beach: how much of the next puff it has thrown up already
    FPuff Puff[Puffs];
    TArray<FTransform> At;
    FRandomStream Dice{29};
    int32 NextPuff = 0, Blown = 0;
    double Metres = 0., Held = -100., Slid = -100.;     // Slid: when a wheel did last
    uint64 Took = 0;
    int32 Frames = 0, Asked = 0;                // Asked: palm.Ride.Smoke as it was when the smoke got its skin
    bool bMade = false, bRuns = false, bThick = false;
};
FSkids Skids;

float Grain(int32 X, int32 Y)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 1023u) / 1023.f;
}

/** Cloudy, 0 to 1. After so many cells of Y it comes again. */
float Blot(float X, float Y, int32 Again)
{
    const int32 IX = FMath::FloorToInt32(X), IY = FMath::FloorToInt32(Y), A = IY % Again, B = (IY + 1) % Again;
    const float FX = FMath::SmoothStep(0.f, 1.f, X - IX), FY = FMath::SmoothStep(0.f, 1.f, Y - IY);
    return FMath::Lerp(FMath::Lerp(Grain(IX, A), Grain(IX + 1, A), FX), FMath::Lerp(Grain(IX, B), Grain(IX + 1, B), FX), FY);
}

/**
 * How much rubber lies there, 0 to 1: most along the shoulders of the tyre, little in the grooves of its tread, and on the stones that stand out of the road before
 * what lies between them. bComes: the wheel begins to slide here, and the mark comes in slowly.
 */
float Rubber(int32 X, int32 Y, bool bComes)
{
    const float U = (X + .5f) / Across, V = (Y + .5f) / Along, Off = FMath::Abs(2.f * U - 1.f), Side = U < .5f ? 0.f : 8.f;
    const float Rim = .76f + .18f * (Blot(3.f + Side, V * 14.f, 14) - .5f) + .08f * (Blot(83.f + Side, V * 48.f, 48) - .5f);
    const float Tyre = 1.f - FMath::SmoothStep(Rim - .2f, Rim + .08f, Off);
    const float Groove = 1.f - FMath::SmoothStep(.05f, .18f, FMath::Abs(FMath::Frac(Off * 3.33f) - .5f));
    // It never lies evenly, or it would look like a tape: the middle of the tread, each of its shoulders and every streak come and go on their own.
    const float Middle = .75f * FMath::Lerp(.6f, 1.12f, Blot(120.f, V * 8.f, 8)), Shoulder = FMath::Lerp(.6f, 1.25f, Blot(140.f + Side, V * 11.f, 11));
    const float Streak = FMath::Lerp(.58f, 1.32f, Blot(U * 24.f + 40.f, V * 12.f, 12));
    const float Press = Tyre * FMath::Lerp(Middle, Shoulder, FMath::SmoothStep(.2f, .62f, Off)) * Streak * (1.f - .5f * Groove) * (bComes ? FMath::SmoothStep(.02f, .13f, V) : 1.f);
    const float Stones = .55f * Grain(X + 200, Y) + .45f * Blot(X * .5f + 300.f, Y * .5f, Along / 2);
    return FMath::Clamp(Press * 1.8f - Stones * .6f, 0.f, 1.f);           // seen from a low camera the stones close up, and a paler mark would be lost between the shadows
}

/** Where a tyre has pressed the water aside, 0 to 1: some stays in the grooves of its tread, and at the sides it runs back in uneven tongues. */
float Dry(int32 X, int32 Y, bool bComes)
{
    const float U = (X + .5f) / Across, V = (Y + .5f) / Along, Off = FMath::Abs(2.f * U - 1.f);
    const float Rim = .76f + .20f * (Blot(U < .5f ? 5.f : 13.f, V * 32.f, 32) - .5f) + .10f * (Blot(U < .5f ? 23.f : 31.f, V * 85.f, 85) - .5f);
    const float Groove = 1.f - FMath::SmoothStep(.05f, .17f, FMath::Abs(FMath::Frac(Off * 2.7f + .1f) - .5f));
    return (1.f - FMath::SmoothStep(Rim - .26f, Rim + .10f, Off)) * (1.f - .38f * Groove) * (.78f + .22f * Blot(U * 8.f + 60.f, V * 40.f, 40)) * (bComes ? FMath::SmoothStep(.02f, .13f, V) : 1.f);
}

/** The sand under and beside a wheel, cm: pressed flat with the marks of the tread in it, pushed up along both sides, and crumbled. Flat: how much of a dot the tyre has pressed, Heap: how much it has pushed up. */
float Sand(int32 X, int32 Y, float& Flat, float& Heap)
{
    const FSort& Sort = Sorts[Rut];
    const int32 Row = (Y + Deeper) % Deeper;
    const float U = (X % Across + .5f) / Across * 2.f - 1.f, Cm = FMath::Abs(U) * float(Sort.Wide), Up = (Row + .5f) / Deeper * float(Sort.Shows), Side = U < 0.f ? 5.f : 17.f;
    const float Edge = 10.6f + 1.8f * (Blot(Side, Row / 16.f, Deeper / 16) - .5f) + .8f * (Blot(Side + 6.f, Row / 4.f, Deeper / 4) - .5f), Lumps = Blot(Side + Cm * .16f, Row / 16.f, Deeper / 16) * .7f + Blot(Side + Cm * .3f, Row / 8.f, Deeper / 8) * .3f;
    Flat = 1.f - FMath::SmoothStep(Edge - 1.2f, Edge + 2.6f, Cm);
    Heap = FMath::SmoothStep(Edge + .4f, Edge + 3.4f, Cm) * (1.f - FMath::SmoothStep(Edge + 4.f, 25.f, Cm)) * (.45f + 1.1f * Lumps);
    // Two grooves run round the tyre, and slanted bars between them.
    const float Bar = FMath::SmoothStep(.36f, .62f, 2.f * FMath::Abs(FMath::Frac((Up + .6f * Cm) / 5.f) - .5f)), Groove = 1.f - FMath::SmoothStep(.5f, 1.1f, FMath::Abs(Cm - 4.4f));
    return Flat * (-1.9f + .42f * FMath::Max(Bar * FMath::SmoothStep(.4f, 1.4f, Cm), Groove)) + .85f * Heap + .10f * (Grain(X + 90, Row) - .5f);
}

/** A picture with all its smaller ones, so that it does not glitter from afar. Lengthwise it goes on where it began. */
UTexture2D* Picture(FIntPoint Size, bool bColour, TFunctionRef<FColor(int32, int32)> Dot)
{
    UTexture2D* const Made = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8);
    if (!Made || !Made->GetPlatformData() || Made->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Made->SRGB = bColour;
    Made->NeverStream = true;
    Made->AddressX = TextureAddress::TA_Clamp;
    Made->AddressY = TextureAddress::TA_Wrap;
    TArray<FColor> Dots;
    Dots.Reserve(Size.X * Size.Y);
    for (int32 Y = 0; Y < Size.Y; ++Y) for (int32 X = 0; X < Size.X; ++X) Dots.Add(Dot(X, Y));
    for (int32 Level = 0;; ++Level)
    {
        if (Level > 0) Made->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Size.X, Size.Y, 1));
        FTexture2DMipMap& Mip = Made->GetPlatformData()->Mips[Level];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (Level > 0) Data = Mip.BulkData.Realloc(Dots.Num() * sizeof(FColor));
        FMemory::Memcpy(Data, Dots.GetData(), Dots.Num() * sizeof(FColor));
        Mip.BulkData.Unlock();
        if (Size.X == 1 && Size.Y == 1) break;
        const FIntPoint Half(FMath::Max(1, Size.X / 2), FMath::Max(1, Size.Y / 2));
        TArray<FColor> Less;
        Less.Reserve(Half.X * Half.Y);
        for (int32 Y = 0; Y < Half.Y; ++Y)
            for (int32 X = 0; X < Half.X; ++X)
            {
                const int32 X0 = X * Size.X / Half.X, Y0 = Y * Size.Y / Half.Y, X1 = FMath::Min(X0 + 1, Size.X - 1), Y1 = FMath::Min(Y0 + 1, Size.Y - 1);
                FIntVector4 Sum(2, 2, 2, 2);
                for (const int32 At : { Y0 * Size.X + X0, Y0 * Size.X + X1, Y1 * Size.X + X0, Y1 * Size.X + X1 }) Sum += FIntVector4(Dots[At].R, Dots[At].G, Dots[At].B, Dots[At].A);
                Less.Add(FColor(uint8(Sum.X / 4), uint8(Sum.Y / 4), uint8(Sum.Z / 4), uint8(Sum.W / 4)));
            }
        Dots = MoveTemp(Less); Size = Half;
    }
    Made->UpdateResource();
    return Made;
}

/** The thick smoke, or the haze when it is not wanted or not there. */
UMaterialInterface* Skin()
{
    Skids.Asked = GSmoke;
    UMaterialInterface* const Real = GSmoke != 0 ? LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmTyreSmoke.M_PalmTyreSmoke")) : nullptr;
    Skids.bThick = Real != nullptr;
    if (GSmoke != 0 && !Real) UE_LOG(LogTemp, Display, TEXT("PALM_SKID no smoke material, the tyres leave the thin haze"));
    return Real ? Real : LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/HotelNew/M_HN_Dust.M_HN_Dust"));
}

/** All strips of one kind, not to be seen yet. */
void Hang(AActor* Holder, EStrip Kind, UMaterialInterface* Of, TFunctionRef<void(UMaterialInstanceDynamic&)> Dress)
{
    const FSort& Sort = Sorts[Kind];
    FPool& Pool = Skids.Pools[Kind];
    for (int32 I = 0; I < Sort.Many; ++I)
    {
        UMaterialInstanceDynamic* const Look = UMaterialInstanceDynamic::Create(Of, Holder);
        Dress(*Look);
        UDecalComponent* const Strip = NewObject<UDecalComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Strip);
        Strip->DecalSize = FVector(Sort.Reach, 100., 100.);
        Strip->SortOrder = Sort.Order;
        Strip->SetFadeScreenSize(.002f);
        Strip->SetDecalMaterial(Look);
        Strip->SetVisibility(false);
        Strip->RegisterComponent();
        Pool.Marks.Add(Strip);
    }
    Pool.Laid.Init(-100., Sort.Many); Pool.Shown.Init(0.f, Sort.Many);
}

bool Make(UWorld* World)
{
    if (Skids.World.Get() != World) { Skids = FSkids(); Skids.World = World; }
    if (Skids.bMade) return Skids.Holder.IsValid();
    Skids.bMade = true;
    AActor* const Holder = PalmTinyHolder(*World);
    if (!Holder) return false;
    Skids.Holder = Holder;
    UMaterialInterface* const Smoke = Skin();
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (UInstancedStaticMeshComponent* const Cloud = Smoke && Plane ? PalmTinyMany(Holder, Plane, false, false) : nullptr)
    {
        Cloud->SetMaterial(0, Smoke);
        Cloud->SetNumCustomDataFloats(4);
        Skids.At.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(.001)), Puffs);
        Cloud->AddInstances(Skids.At, false, true);
        Cloud->SetVisibility(false);
        Cloud->RegisterComponent();
        Skids.Cloud = Cloud;
    }
    // Only how a puddle is laid on the road is taken from it. What is seen are pictures of our own, and dull ones: water shines, rubber does not.
    // Left the mark as it goes on, right how it comes. Its alpha goes to a half, because the material bends what is more (Ink).
    const uint64 Began = FPlatformTime::Cycles64();
    UMaterialInterface* const Of = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CityBeachStrip/Materials/Decals/Puddles/MI_RoadPuddle02.MI_RoadPuddle02"));
    UTexture2D* const Mark = Of ? Picture(FIntPoint(Across * 2, Along), true, [](int32 X, int32 Y) { return FColor(255, 255, 255, uint8(127.f * Rubber(X % Across, Y, X >= Across) + .5f)); }) : nullptr;
    UTexture2D* const Dull = Of ? Picture(FIntPoint(4, 4), false, [](int32, int32) { return FColor(220, 0, 255, 255); }) : nullptr;           // rough, no metal, open to the sky
    if (Mark && Dull) Hang(Holder, Rubbed, Of, [&](UMaterialInstanceDynamic& Look)
    {
        Look.SetTextureParameterValue(TEXT("Base Color"), Mark);
        Look.SetTextureParameterValue(TEXT("RMA"), Dull);
        Look.SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor(.016f, .016f, .017f));
        Look.SetScalarParameterValue(TEXT("Roughness"), 1.f);
        Look.SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
        Look.SetScalarParameterValue(TEXT("TileU"), -.5f);
    });
    // The same for water that a tyre has carried along, dark and a little shiny.
    UTexture2D* const Print = Of ? Picture(FIntPoint(Across * 2, Along), true, [](int32 X, int32 Y) { return FColor(255, 255, 255, uint8(127.f * Dry(X % Across, Y, X >= Across) + .5f)); }) : nullptr;
    UTexture2D* const Sheen = Of ? Picture(FIntPoint(4, 4), false, [](int32, int32) { return FColor(96, 0, 255, 255); }) : nullptr;
    if (Print && Sheen) Hang(Holder, Damp, Of, [&](UMaterialInstanceDynamic& Look)
    {
        Look.SetTextureParameterValue(TEXT("Base Color"), Print);
        Look.SetTextureParameterValue(TEXT("RMA"), Sheen);
        Look.SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor(.024f, .024f, .026f));
        Look.SetScalarParameterValue(TEXT("Roughness"), 1.f);
        Look.SetScalarParameterValue(TEXT("Normal Intensity"), 0.f);
        Look.SetScalarParameterValue(TEXT("TileU"), -.5f);
    });
    // Only how rough the road is changes in a lane: the lines painted on it go on under it.
    UMaterialInterface* const Rolled = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmLane.M_PalmLane"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    UTexture2D* const Open = Rolled ? Picture(FIntPoint(Across * 2, Along), false, [](int32 X, int32 Y) { const uint8 Is = uint8(255.f * Dry(X % Across, Y, X >= Across) + .5f); return FColor(Is, Is, Is, Is); }) : nullptr;
    if (Open) Hang(Holder, Lane, Rolled, [&](UMaterialInstanceDynamic& Look)
    {
        Look.SetTextureParameterValue(TEXT("Mark"), Open);
        Look.SetScalarParameterValue(TEXT("Roughness"), .72f);            // as rough as a damp road; less, and one does not see the lane from behind the wheel
    });
    else UE_LOG(LogTemp, Display, TEXT("PALM_SKID no lane material, a wet road keeps no tracks"));
    UMaterialInterface* const Pressed = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Ground/Materials/M_PG_DecalCNR.M_PG_DecalCNR"));
    struct FDot { float High = 0.f, Flat = 0.f, Heap = 0.f; };
    TArray<FDot> Bed;
    if (Pressed) Bed.SetNum(Across * Deeper);
    for (int32 I = 0; I < Bed.Num(); ++I) Bed[I].High = Sand(I % Across, I / Across, Bed[I].Flat, Bed[I].Heap);
    const auto High = [&Bed](int32 X, int32 Y) { return Bed[((Y + Deeper) % Deeper) * Across + FMath::Clamp(X, 0, Across - 1)].High; };
    UTexture2D* const Colours = Pressed ? Picture(FIntPoint(Across * 2, Deeper), true, [&Bed](int32 X, int32 Y)
    {
        const FDot& Is = Bed[Y * Across + X % Across];
        const float Comes = X < Across ? 1.f : FMath::SmoothStep(.02f, .13f, (Y + .5f) / Deeper), Much = FMath::Clamp(Is.Heap * .9f, 0.f, 1.f);
        const float Light = 1.f + .10f * Is.High * (1.f - Is.Flat) + (.24f * (Is.High + 1.9f) - .06f) * Is.Flat + .07f * (Grain(X, Y) - .5f);
        // What is heaped up is as light as the dry beach and no lighter, and lies in lumps: on the damp sand by the water two pale lines would look like rails.
        const FLinearColor C = FMath::Lerp(FLinearColor(.72f, .655f, .53f), FLinearColor(.535f, .455f, .35f), Is.Flat) * FMath::Clamp(Light, .7f, 1.12f);
        return FColor(uint8(255.f * FMath::Min(C.R, 1.f)), uint8(255.f * FMath::Min(C.G, 1.f)), uint8(255.f * FMath::Min(C.B, 1.f)), uint8(255.f * Comes * FMath::Max(.88f * Is.Flat, .42f * Much)));
    }) : nullptr;
    UTexture2D* const Slopes = Pressed ? Picture(FIntPoint(Across * 2, Deeper), false, [&High, &Bed](int32 X, int32 Y)
    {
        const int32 In = X % Across;
        const float Steep = FMath::Lerp(1.8f, 1.f, Bed[Y * Across + In].Flat);          // the heaps cover less than half, and so their slopes would count for less than half
        const float Dx = Steep * (High(In + 1, Y) - High(In - 1, Y)) / float(4. * Sorts[Rut].Wide / Across), Dy = Steep * (High(In, Y + 1) - High(In, Y - 1)) / float(2. * Sorts[Rut].Shows / Deeper);
        const FVector3f N = FVector3f(-Dx, -Dy, 1.f).GetSafeNormal();
        return FColor(uint8(127.5f + 127.f * N.X), uint8(127.5f + 127.f * N.Y), uint8(127.5f + 127.f * N.Z), 255);
    }) : nullptr;
    if (Colours && Slopes) Hang(Holder, Rut, Pressed, [&](UMaterialInstanceDynamic& Look)
    {
        Look.SetTextureParameterValue(TEXT("Albedo"), Colours);
        Look.SetTextureParameterValue(TEXT("Normals"), Slopes);
        Look.SetScalarParameterValue(TEXT("Roughness"), .94f);
        Look.SetScalarParameterValue(TEXT("Strength"), 1.f);
    });
    UE_LOG(LogTemp, Display, TEXT("PALM_SKID start smoke=%d strips=%d lanes=%d ruts=%d ms=%.1f"), !Skids.Cloud.IsValid() ? 0 : Skids.bThick ? 2 : 1, Skids.Pools[Rubbed].Marks.Num(),
        Skids.Pools[Lane].Marks.Num(), Skids.Pools[Rut].Marks.Num(), FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began));
    return true;
}

UMaterialInstanceDynamic* LookOf(const FLine& Line)
{
    const UDecalComponent* const Strip = Line.Strip.Get();
    return Strip ? Cast<UMaterialInstanceDynamic>(Strip->GetDecalMaterial()) : nullptr;
}

/** Of a print of water, for the same material. */
float Water(float Left) { return 2.f * (.62f * Left - .25f); }

/** The harder it slides the more it leaves. The material covers a + a * (Opacity - a), and a is a half where the rubber lies thickest. */
void Ink(FLine& Line, float Slip)
{
    Line.Slip = Slip;
    UMaterialInstanceDynamic* const Look = LookOf(Line);
    if (!Look) return;
    const float Is = 2.f * (FMath::Lerp(.1f, .9f, FMath::Min(1.f, Slip)) - .25f);
    Skids.Pools[Rubbed].Shown[Line.Index] = Is;
    Look->SetScalarParameterValue(TEXT("Opacity"), Is);
}

/** The strips whose turn comes next grow pale one after the other, so that nobody sees one go. Over a lane the water closes (Close). */
void Pale(EStrip Kind)
{
    const FPool& Pool = Skids.Pools[Kind];
    for (int32 K = 0; Kind != Lane && K < FMath::Min(Pales, Pool.Marks.Num() / 2); ++K)
    {
        const int32 Index = (Pool.Next + K) % Pool.Marks.Num();
        const UDecalComponent* const Strip = Pool.Marks[Index].Get();
        UMaterialInstanceDynamic* const Look = Strip && Strip->IsVisible() ? Cast<UMaterialInstanceDynamic>(Strip->GetDecalMaterial()) : nullptr;
        if (!Look) continue;
        const float Left = (K + 1.f) / (Pales + 1.f);
        if (Kind == Damp) continue;             // they dry by themselves (Dries)
        if (Kind == Rut) Look->SetScalarParameterValue(TEXT("Strength"), Left);
        else Look->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(-.6f, Pool.Shown[Index], Left));         // at -.6 the material covers nothing any more
    }
}

void Lay(FLine& Line, const FVector& Normal)
{
    UDecalComponent* const Strip = Line.Strip.Get();
    if (!Strip) return;
    const FVector Way = Line.To - Line.From;
    const double Long = Way.Size();
    if (Long < 12.) return;
    const FSort& Sort = Sorts[Line.Kind];
    Strip->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(-Normal, Way).ToQuat(), (Line.From + Line.To) * .5, FVector(1., (Long * .5 + .4) / 100., Sort.Wide / 100.)));
    // The strip grows with the car, but the picture lies still under it.
    if (UMaterialInstanceDynamic* const Look = LookOf(Line))
    {
        if (Line.Kind == Rubbed || Line.Kind == Damp) Look->SetScalarParameterValue(TEXT("TileV"), float((Long + .8) / Sort.Shows) - 1.f);
        else Look->SetVectorParameterValue(TEXT("UVScale"), FLinearColor(.5f, float((Long + .8) / Sort.Shows), 0.f, 0.f));
    }
    if (!Strip->IsVisible()) Strip->SetVisibility(true);
}

/** The next strip begins where this one ends, and the picture goes on in it. Run 0: the wheel has only just begun to slide. */
void Begin(FLine& Line, const FVector& From, float Slip, double Run)
{
    const bool bComes = Run <= 0.;
    const double Shows = Sorts[Line.Kind].Shows;
    FPool& Pool = Skids.Pools[Line.Kind];
    Line.From = From; Line.Run = bComes ? .02 * Shows : Run; Line.Strip = nullptr;
    if (!Pool.Marks.Num()) return;
    Line.Index = Pool.Next; Line.Strip = Pool.Marks[Pool.Next];
    Pool.Next = (Pool.Next + 1) % Pool.Marks.Num();
    for (auto& [Key, Other] : Skids.Lines) if (&Other != &Line && Other.Strip == Line.Strip) Other.Strip = nullptr;
    if (UDecalComponent* const Strip = Line.Strip.Get()) Strip->SetVisibility(false);           // the oldest one goes
    const float Across0 = bComes ? .5f : 0.f, Along0 = float(FMath::Frac((Line.Run - .4) / Shows));
    if (UMaterialInstanceDynamic* const Look = LookOf(Line))
    {
        if (Line.Kind == Rubbed || Line.Kind == Damp)
        {
            Look->SetScalarParameterValue(TEXT("U Offset"), Across0);
            Look->SetScalarParameterValue(TEXT("V Offset"), Along0);
        }
        else
        {
            Look->SetVectorParameterValue(TEXT("UVOffset"), FLinearColor(Across0, Along0, 0.f, 0.f));
            Look->SetScalarParameterValue(TEXT("Strength"), Slip);
        }
    }
    Pool.Shown[Line.Index] = 1.f;
    if (Line.Kind == Rubbed) Ink(Line, Slip);
    if (Line.Kind == Damp)
    {
        if (Skids.Wrote.Num() < Pool.Marks.Num()) Skids.Wrote.SetNumZeroed(Pool.Marks.Num());
        Skids.Wrote[Line.Index] = Slip; Pool.Shown[Line.Index] = Slip;
        if (UMaterialInstanceDynamic* const Look = LookOf(Line)) Look->SetScalarParameterValue(TEXT("Opacity"), Water(Slip));
    }
    Line.Slip = Slip;
    ++Pool.Count;
    Pale(Line.Kind);
}

/** Where the wheel grips again its mark runs out, over a longer way the faster it goes: that is how one begins, laid the other way round. */
void End(FLine& Line)
{
    const FVector Last = Line.To, Way = Last - Line.From;
    if (Way.SizeSquared() > 900.)
    {
        Begin(Line, Last + Way.GetSafeNormal() * FMath::Clamp(Line.Fast * .07, 16., 70.), Line.Slip, 0.);
        Line.To = Last;
        Lay(Line, Line.Up);
        if (UMaterialInstanceDynamic* const Look = LookOf(Line)) Look->SetScalarParameterValue(TEXT("TileV"), .11f - 1.f);          // as much of the picture as the beginning takes in it (Rubber)
    }
    Line.Strip = nullptr;
}

EPalmGround Under(const APawn& Car, const FVector& Ground)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSkid), true, &Car);
    Query.bReturnFaceIndex = true;
    FHitResult Hit;
    if (!Car.GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0, 0, 14.), Ground - FVector(0, 0, 14.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return EPalmGround::Asphalt;        // it does stand on something
    return UPalmImpactFeedback::GroundOf(Hit);
}

bool IsRoad(const APawn& Car, const FVector& Ground)
{
    const EPalmGround Kind = Under(Car, Ground);
    return Kind == EPalmGround::Asphalt || Kind == EPalmGround::Concrete;
}

/** In a long slide there are not enough of them: the one that is nearly gone anyway starts again. */
FPuff& Oldest()
{
    int32 Next = 0;
    for (int32 I = 1; I < Puffs; ++I) if (Skids.Puff[I].Age > Skids.Puff[Next].Age) Next = I;
    return Skids.Puff[Next];
}

void Blow(const FVector& Ground, const FVector& Speed, float Slip, float Wet)
{
    FPuff& P = Skids.bThick ? Oldest() : Skids.Puff[Skids.NextPuff];
    Skids.NextPuff = (Skids.NextPuff + 1) % Thin;
    FRandomStream& Dice = Skids.Dice;
    if (Skids.bThick)
    {
        // It stays about where the tyre was, rolls out over the road and hangs there: only a little of it goes along with the car.
        const float Much = .55f + .45f * Slip;
        P.At = Ground + FVector(Dice.FRandRange(-14.f, 14.f), Dice.FRandRange(-14.f, 14.f), 16.);
        P.V = Speed * Dice.FRandRange(.08f, .26f) + FVector(Dice.FRandRange(-110.f, 110.f), Dice.FRandRange(-110.f, 110.f), Dice.FRandRange(25.f, 90.f)) * Much;
        P.Age = 0.f; P.Life = Dice.FRandRange(2.f, 3.6f) * Much; P.Size = 430.f * Dice.FRandRange(.75f, 1.2f) * Much;
        P.Thick = FMath::Lerp(.3f, .8f, Slip) * Dice.FRandRange(.8f, 1.1f) * (1.f - .85f * Wet); P.Seed = Dice.FRandRange(.002f, .998f);
        if (UPalmTyres::IsOn() && Slip < .4f)
        {
            // A wisp: few big puffs lay there like plates. Many small ones close to the road run together into one low streak.
            P.At.Z -= 7.; P.V.Z *= .45f; P.Size *= .5f; P.Life *= .8f; P.Thick *= .7f;
        }
        ++Skids.Blown;
        return;
    }
    P.At = Ground + FVector(Dice.FRandRange(-12.f, 12.f), Dice.FRandRange(-12.f, 12.f), 14.);
    P.V = Speed * Dice.FRandRange(.16f, .34f) + FVector(Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(-55.f, 55.f), Dice.FRandRange(35.f, 85.f));
    P.Age = 0.f; P.Life = Dice.FRandRange(.8f, 1.5f); P.Size = Dice.FRandRange(150.f, 230.f) * (.6f + .4f * Slip);
    P.Thick = FMath::Lerp(.14f, .36f, Slip) * (1.f - .8f * Wet); P.Seed = Dice.FRand(); P.Turn = Dice.FRandRange(-40.f, 40.f);
    ++Skids.Blown;
}

/** The wind behind the car takes the sand along and up. For the material a seed above 1 means sand. */
void Raise(const FVector& Ground, const FVector& Speed, float Much, float Wet)
{
    FPuff& P = Oldest();
    FRandomStream& Dice = Skids.Dice;
    const float Share = .5f + .5f * Much;
    P.At = Ground + FVector(Dice.FRandRange(-16.f, 16.f), Dice.FRandRange(-16.f, 16.f), 10.);
    P.V = Speed * Dice.FRandRange(.12f, .34f) + FVector(Dice.FRandRange(-120.f, 120.f), Dice.FRandRange(-120.f, 120.f), Dice.FRandRange(60.f, 190.f)) * Share;
    P.Age = 0.f; P.Life = Dice.FRandRange(2.2f, 4.2f) * Share; P.Size = 480.f * Dice.FRandRange(.75f, 1.2f) * Share;
    P.Thick = FMath::Lerp(.2f, .78f, Much) * Dice.FRandRange(.8f, 1.1f) * (1.f - Wet); P.Seed = 1.f + Dice.FRandRange(.002f, .998f);
    ++Skids.Blown;
}

/** The thick smoke, from the far puffs to the near ones. False when none is left. */
bool Draw(UInstancedStaticMeshComponent& Cloud, const FVector& Eye, float Light)
{
    TArray<TPair<double, int32>, TInlineAllocator<Puffs>> Order;
    for (int32 I = 0; I < Puffs; ++I) if (Skids.Puff[I].Age < 1.f) Order.Emplace(FVector::DistSquared(Eye, Skids.Puff[I].At), I);
    if (!Order.Num()) return false;
    Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key > B.Key; });
    for (int32 K = 0; K < Puffs; ++K)
    {
        FTransform& At = Skids.At[K];
        // Those that are not needed wait among the others: by the middle of them all the renderer tells what is in front of the cloud and what behind it.
        if (K >= Order.Num()) { At = FTransform(FQuat::Identity, Skids.At[0].GetLocation(), FVector(.001)); continue; }
        const FPuff& P = Skids.Puff[Order[K].Value];
        const float Clear = float(FMath::Clamp((FMath::Sqrt(Order[K].Key) - 220.) / 330., 0., 1.)), Seconds = P.Age * P.Life;
        // Sand trails off along the way of the car. As high as it is wide, each puff would stand there as a column of its own.
        const double Size = P.Size * FMath::Lerp(.2f, 1.f, FMath::Pow(P.Age, .55f)), Wide = P.Seed > 1.f ? 1.6 : 1.;
        const FVector Middle = P.At + FVector(0., 0., .16 * Size);
        At = FTransform(FRotationMatrix::MakeFromZX((Eye - Middle).GetSafeNormal(), FVector::UpVector).ToQuat(), Middle, FVector(Size * .01, Size * .01 * Wide, 1.));
        const float Data[4] = { P.Thick * Light * Clear * FMath::Min(1.f, Seconds * 9.f) * (1.f - P.Age), P.Age, P.Seed, Seconds * 14.f };
        Cloud.SetCustomData(K, MakeArrayView(Data, 4), false);
    }
    return true;
}

/** The water runs together over the lanes, sooner while it rains, and sooner over those whose strips are needed again: many cars leave more of them than there are.
    False when there are none left. */
bool Close(double Now, float Rain)
{
    FPool& Pool = Skids.Pools[Lane];
    const float Stays = FMath::Lerp(6.f, 3.2f, FMath::Clamp(Rain * 1.5f, 0.f, 1.f));
    bool bAny = false;
    for (int32 I = 0; I < Pool.Marks.Num(); ++I)
    {
        if (Pool.Shown[I] <= 0.f) continue;
        UDecalComponent* const Strip = Pool.Marks[I].Get();
        const float Turn = float((I - Pool.Next + Pool.Marks.Num()) % Pool.Marks.Num() + 1) / (Pales + 1.f);
        const float Left = Strip && GOn != 0 && GTracks != 0 ? FMath::Min(Turn, 1.f - FMath::SmoothStep(.08f, 1.f, float(Now - Pool.Laid[I]) / Stays)) : 0.f;
        if (Left <= 0.f)
        {
            Pool.Shown[I] = 0.f;
            if (Strip) Strip->SetVisibility(false);
            continue;
        }
        bAny = true;
        // In steps nobody sees: each of them makes the renderer look at the material again.
        if (FMath::Abs(Left - Pool.Shown[I]) < .04f) continue;
        Pool.Shown[I] = Left;
        if (UMaterialInstanceDynamic* const Look = Cast<UMaterialInstanceDynamic>(Strip->GetDecalMaterial())) Look->SetScalarParameterValue(TEXT("Strength"), Left * Opens);
    }
    return bAny;
}

/** The prints of wet tyres dry on the road, the thin ones first. False when there are none left. */
bool Dries(double Now)
{
    FPool& Pool = Skids.Pools[Damp];
    bool bAny = false;
    for (int32 I = 0; I < Pool.Marks.Num() && I < Skids.Wrote.Num(); ++I)
    {
        if (Skids.Wrote[I] <= 0.f) continue;
        UDecalComponent* const Strip = Pool.Marks[I].Get();
        const float Turn = FMath::Min(1.f, float((I - Pool.Next + Pool.Marks.Num()) % Pool.Marks.Num() + 1) / 5.f);
        const float Left = Strip && GOn != 0 && GTracks != 0 ? Skids.Wrote[I] * Turn * (1.f - FMath::SmoothStep(.2f, 1.f, float(Now - Pool.Laid[I]) / FMath::Lerp(6.f, 16.f, Skids.Wrote[I]))) : 0.f;
        if (Left <= .01f)
        {
            Skids.Wrote[I] = Pool.Shown[I] = 0.f;
            if (Strip) Strip->SetVisibility(false);
            continue;
        }
        bAny = true;
        if (FMath::Abs(Left - Pool.Shown[I]) < .03f) continue;
        Pool.Shown[I] = Left;
        if (UMaterialInstanceDynamic* const Look = Cast<UMaterialInstanceDynamic>(Strip->GetDecalMaterial())) Look->SetScalarParameterValue(TEXT("Opacity"), Water(Left));
    }
    return bAny;
}

void Tick(TWeakObjectPtr<UWorld> In)
{
    UWorld* const World = In.Get();
    if (!World || Skids.World.Get() != World) return;
    const uint64 Began = FPlatformTime::Cycles64();
    Skids.bRuns = false;
    UInstancedStaticMeshComponent* const Cloud = Skids.Cloud.Get();
    if (!Cloud) return;
    const float Dt = FMath::Min(World->GetDeltaSeconds(), .1f);
    const APlayerController* const PC = World->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const float Light = FMath::Lerp(1.f, .75f, PalmCity::Dark(World));
    const bool bThick = Skids.bThick;
    bool bAny = false;
    for (int32 I = 0; I < Puffs; ++I)
    {
        FPuff& P = Skids.Puff[I];
        FTransform& At = Skids.At[I];
        P.Age += Dt / P.Life;
        if (P.Age >= 1.f || GOn == 0) { P.Age = 2.f; At.SetScale3D(FVector(.001)); continue; }
        P.V -= P.V * FMath::Min(1.f, (bThick ? 2.4f : 1.9f) * Dt);
        P.V.Z += (bThick ? 14. : 26.) * Dt;
        P.At += P.V * Dt;
        if (bThick) continue;
        bAny = true;
        // Not a wall of white when the camera goes through it.
        const float Clear = float(FMath::Clamp((FVector::Dist(Eye, P.At) - 220.) / 330., 0., 1.));
        const float Thick = P.Thick * Light * Clear * FMath::Min(1.f, P.Age * 9.f) * FMath::Square(1.f - P.Age);
        if (Thick < .004f) { At.SetScale3D(FVector(.001)); continue; }
        const double Size = P.Size * FMath::Lerp(.28f, 1.f, FMath::Pow(P.Age, .6f)) / 100.;
        const FVector ToEye = (Eye - P.At).GetSafeNormal();
        At = FTransform(FRotationMatrix::MakeFromZX(ToEye, FVector::UpVector.RotateAngleAxis(P.Seed * 360.f + P.Age * P.Turn, ToEye)).ToQuat(), P.At, FVector(Size, Size, 1.));
        const float Data[4] = { Thick * 2.2f, P.Age * .55f, P.Seed, 0.f };
        Cloud->SetCustomData(I, MakeArrayView(Data, 4), false);
    }
    if (bThick) bAny = Draw(*Cloud, Eye, Light);
    if (Cloud->IsVisible() != bAny) Cloud->SetVisibility(bAny);
    if (bAny) Cloud->BatchUpdateInstancesTransforms(0, Skids.At, true, false, false);
    const double Now = World->GetTimeSeconds();
    for (auto& [Key, Line] : Skids.Lines) if (Line.Kind == Rubbed && Line.Strip.IsValid() && Now - Line.Seen > .12) End(Line);
    bAny |= Dries(Now);
    bAny |= Close(Now, PalmCity::Now(World).Rain) || Now - Skids.Slid < .2;        // a tyre that has only begun to slide does not smoke yet
    if (bAny)
    {
        Skids.bRuns = true;
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateStatic(&Tick, In));
    }
    Skids.Took += FPlatformTime::Cycles64() - Began; ++Skids.Frames;
    if (bAny) return;
    if (Skids.Blown + Skids.Pools[Rubbed].Count + Skids.Pools[Lane].Count + Skids.Pools[Rut].Count > 0) UE_LOG(LogTemp, Display, TEXT("PALM_SKID slid strips=%d metres=%.1f puffs=%d frames=%d ms_per_frame=%.3f lanes=%d ruts=%d"), Skids.Pools[Rubbed].Count, Skids.Metres, Skids.Blown, Skids.Frames,
        FPlatformTime::ToMilliseconds64(Skids.Took) / FMath::Max(1, Skids.Frames), Skids.Pools[Lane].Count, Skids.Pools[Rut].Count);
    for (FPool& Pool : Skids.Pools) Pool.Count = 0;
    Skids.Blown = Skids.Frames = 0; Skids.Metres = 0.; Skids.Took = 0;
}

/** The smoke and the dust move by themselves from now on, until the last of it is gone. */
void Run(UWorld* World)
{
    if (Skids.bRuns || !Skids.Cloud.IsValid()) return;
    Skids.bRuns = true;
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateStatic(&Tick, TWeakObjectPtr<UWorld>(World)));
}

/** The switch may have been turned since the last time, and the pictures are to be there while they are seen. */
void Dress(double Now)
{
    if (UInstancedStaticMeshComponent* const Cloud = Skids.Cloud.Get(); Cloud && Skids.Asked != GSmoke)
    {
        for (FPuff& P : Skids.Puff) P.Age = 2.f;
        for (FTransform& At : Skids.At) At.SetScale3D(FVector(.001));
        Cloud->SetMaterial(0, Skin());
    }
    if (!Skids.bThick || Now - Skids.Held <= 6.) return;
    // They are asked for as if one of them filled the whole puff, and that would leave them coarse.
    if (UMaterialInterface* const Real = Skids.Cloud.IsValid() ? Skids.Cloud->GetMaterial(0) : nullptr) Real->SetForceMipLevelsToBeResident(false, false, 12.f);
    Skids.Held = Now;
}

void Dust(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Speed, float Much, float Dt)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || GDust == 0 || Dt <= 0.f || !World || !Make(World)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const FPalmCityState& City = PalmCity::Now(World);
    Dress(World->GetTimeSeconds());
    if (!Skids.bThick || City.Wet > .35f) return;
    float& Owes = Skids.Sand.FindOrAdd((uint64(Car.GetUniqueID()) << 2) | uint64(Corner & 3), .7f);
    Owes += Dt * FMath::Lerp(4.f, 12.f, Much) * (City.Late > .2f ? .5f : 1.f);
    for (; Owes >= 1.f; Owes -= 1.f) Raise(Ground, Speed, Much, City.Wet);
    if (Skids.Sand.Num() > 32) Skids.Sand.Reset();
    Skids.Took += FPlatformTime::Cycles64() - Began;
    Run(World);
}

FLine& LineOf(const APawn& Car, int32 Corner, EStrip Kind)
{
    if (Skids.Lines.Num() > 96)
    {
        // Only the wheels of cars that are gone. If all of them were forgotten, in a street full of wet cars none would ever get to lay a strip.
        const double Now = Car.GetWorld()->GetTimeSeconds();
        for (auto It = Skids.Lines.CreateIterator(); It; ++It) if (Now - It.Value().Seen > 1.) It.RemoveCurrent();
    }
    FLine& Line = Skids.Lines.FindOrAdd((uint64(Car.GetUniqueID()) << 4) | uint64(Kind << 2) | uint64(Corner & 3));
    Line.Kind = Kind;
    return Line;
}

/** A strip is straight. This one is long enough, or the wheel has gone six and a half degrees off its way. */
bool IsOver(const FLine& Line, const FVector& Went)
{
    const FVector Way = Line.To - Went - Line.From;
    return Way.SizeSquared() > FMath::Square(Sorts[Line.Kind].Longest) || (Went.SizeSquared() > 4. && FVector::DotProduct(Way.GetSafeNormal(), Went.GetSafeNormal()) < .9935);
}

void Roll(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, bool bSand, float Dt)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || GTracks == 0 || Dt <= 0.f || !World) return;
    // On a road that is dry but for its pools a tyre takes some of the water along, less and less, and prints it there.
    float Carries = 0.f;
    if (!bSand && PalmCity::Now(World).Wet < .4f)
    {
        const UPalmStreetWater* const Water = UPalmTyres::IsOn() ? World->GetSubsystem<UPalmStreetWater>() : nullptr;
        if (!Water) return;
        const float Cover = Water->CoverAt(Ground);
        const uint64 Of = (uint64(Car.GetUniqueID()) << 2) | uint64(Corner & 3);
        float* const Has = Cover > .55f ? &Skids.Soaked.FindOrAdd(Of) : Skids.Soaked.Find(Of);
        if (!Has) return;
        *Has = Cover > .55f ? FMath::Min(1.f, *Has + 12.f * Dt) : *Has - float(Speed.Size2D()) * Dt / 2600.f;
        if (*Has <= .02f) { Skids.Soaked.Remove(Of); return; }
        if (Cover > .5f) return;
        Carries = FMath::Min(1.f, *Has * 1.15f);
    }
    const EStrip Kind = bSand ? Rut : Carries > 0.f ? Damp : Lane;
    if (Kind == Lane && UPalmTyres::Track(Car, Corner, Ground, Normal, Speed, Dt)) return;         // the water of a street keeps tracks of its own (PalmTyreWake.h)
    if (!Make(World) || !Skids.Pools[Kind].Marks.Num()) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const double Now = World->GetTimeSeconds();
    FLine& Line = LineOf(Car, Corner, Kind);
    const bool bNew = Now - Line.Seen > .12 || FVector::DistSquared(Line.To, Ground) > FMath::Square(Speed.Size() * Dt + 60.);
    if (bNew) Line.From = Line.To = Ground;
    const FVector Was = Line.To, Went = Ground - Was;
    Line.Seen = Now; Line.To = Ground;
    if (bNew || (FVector::DistSquared(Was, Line.From) > 3600. && (IsOver(Line, Went) || (Kind == Damp && Line.Slip - Carries > .07f))))
    {
        const double Run = bNew ? 0. : Line.Run + FVector::Dist(Was, Line.From);
        // In a pool it closes behind the wheel at once, and on a lawn there is nothing to press aside. Beside the beach one wheel may run on stone while the other is on the sand.
        const UPalmStreetWater* const Water = World->GetSubsystem<UPalmStreetWater>();
        Line.bRoad = bSand ? Under(Car, Ground) == EPalmGround::Sand : (!Water || Water->CoverAt(Ground) < .9f) && IsRoad(Car, Ground);
        if (Line.bRoad) Begin(Line, Was, bSand ? 1.f : Kind == Damp ? Carries : Opens, Run);
        else { Line.From = Was; Line.Run = Run; Line.Strip = nullptr; }
    }
    if (Line.Strip.IsValid()) { Skids.Pools[Kind].Laid[Line.Index] = Now; Lay(Line, Normal); }
    Skids.Took += FPlatformTime::Cycles64() - Began;
    if (Kind != Rut) Run(World);
}

void Slide(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes)
{
    UWorld* const World = Car.GetWorld();
    if (GOn == 0 || Slip < .08f || Dt <= 0.f || !World || !Make(World)) return;
    const uint64 Began = FPlatformTime::Cycles64();
    const double Now = World->GetTimeSeconds();
    const FPalmCityState& City = PalmCity::Now(World);
    FLine& Line = LineOf(Car, Corner, Rubbed);
    const bool bNew = Now - Line.Seen > .12 || FVector::DistSquared(Line.To, Ground) > FMath::Square(Speed.Size() * Dt + 60.);         // on sand To stays where it is, so before long it looks again
    if (bNew && Line.Strip.IsValid()) End(Line);           // the wheel has been in the air for a moment (FPalmRideStand::bDown), and the mark runs out where it left the road
    if (bNew) { Line.bRoad = IsRoad(Car, Ground); Line.From = Line.To = Ground; Line.Owes = .7f; }
    Line.Seen = Now;
    if (Line.bRoad)
    {
        const FVector Was = Line.To, Went = Ground - Was;
        Line.To = Ground;
        if (City.Wet < .35f)
        {
            const FVector Way = Was - Line.From;
            if (bNew) Begin(Line, Ground, Slip, 0.);
            else if (Way.SizeSquared() < 3600.) { if (Slip > Line.Slip) Ink(Line, Slip); }
            else if (IsOver(Line, Went) || FMath::Abs(Slip - Line.Slip) > (Way.SizeSquared() > 14400. ? .16f : .3f))
            {
                Line.bRoad = IsRoad(Car, Ground);
                if (Line.bRoad) Begin(Line, Was, Slip, Line.Run + Way.Size());
                else Line.Strip = nullptr;              // here the asphalt ends, and the mark with it
            }
            Lay(Line, Normal);
            Line.Up = Normal; Line.Fast = float(Speed.Size());
        }
        Skids.Metres += Went.Size() * .01;
        Dress(Now);
        const float Heat = Skids.bThick ? Slip * Smokes : Slip;
        Line.Owes += Dt * (Skids.bThick ? FMath::Lerp(5.f, 20.f, Heat) + (UPalmTyres::IsOn() && Heat < .4f ? 11.f : 0.f) : FMath::Lerp(6.f, 15.f, Heat)) * (City.Late > .2f ? .5f : 1.f);
        for (; Line.Owes >= 1.f; Line.Owes -= 1.f) Blow(Ground, Speed, Heat, City.Wet);
    }
    Skids.Took += FPlatformTime::Cycles64() - Began;
    Skids.Slid = Now;
    Run(World);
}
}

void FPalmSkid::Ready(UWorld* World)
{
    if (PalmSkid::GOn != 0 && World) PalmSkid::Make(World);
}

void FPalmSkid::Sweep()
{
    for (PalmSkid::FPool& Pool : PalmSkid::Skids.Pools)
    {
        for (const TWeakObjectPtr<UDecalComponent>& Each : Pool.Marks)
            if (UDecalComponent* const Strip = Each.Get()) Strip->SetVisibility(false);
        for (float& Each : Pool.Shown) Each = 0.f;
    }
    PalmSkid::Skids.Lines.Reset();
}

bool FPalmSkid::IsSand(const APawn& Car, const FVector& Ground)
{
    return PalmSkid::GOn != 0 && (PalmSkid::GDust != 0 || PalmSkid::GTracks != 0) && PalmSkid::Under(Car, Ground) == EPalmGround::Sand;
}

void FPalmSkid::Roll(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, bool bSand, float Dt)
{
    PalmSkid::Roll(Car, Corner, Ground, Normal, Speed, bSand, Dt);
}

void FPalmSkid::Dust(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Speed, float Much, float Dt)
{
    PalmSkid::Dust(Car, Corner, Ground, Speed, Much, Dt);
}

void FPalmSkid::Wheel(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes)
{
    // The body leans out of a bend and presses the outer tyres into the road: they leave the black mark, those inside hardly one.
    if (const APalmVehicle* const V = UPalmTyres::IsOn() ? Cast<APalmVehicle>(&Car) : nullptr; V && V->GetVehicleKind() == EPalmVehicleKind::Car)
    {
        const float Leans = FMath::Clamp(UPalmWheels::RoadOf(*V).LateralAcceleration / 700.f, -1.f, 1.f) * (Corner & 1 ? -1.f : 1.f);
        Slip = FMath::Clamp(Slip * (1.f + (Leans > 0.f ? .7f : .66f) * Leans), 0.f, 1.f);
    }
    PalmSkid::Slide(Car, Corner, Ground, Normal, Speed, Slip, Dt, Smokes);
}
