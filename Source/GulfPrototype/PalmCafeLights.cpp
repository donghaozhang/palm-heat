#include "PalmCafeLights.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmTiny.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarCafe(TEXT("palm.CafeLights"), 1, TEXT("1 = bulbs under the open umbrellas and candles on the tables of the terraces. 0 = none."));

struct FPartRow { int32 Role; const TCHAR* Path; };
// Role 30: an open umbrella with eight corners, 163 cm from its pole to a corner and 245 high there. Role 31: a table.
const FPartRow Parts[] = {
#define PALM_DRESS_PART(Role, Path) {Role, TEXT(Path)},
#include "PalmMapBeach_Dress.inl"
    {-1, nullptr}};

constexpr double Block = 9000.;         // the lights of so much of the road are one part

int32 RoleOf(const UStaticMesh* Mesh)
{
    const FString Name = Mesh->GetPathName();
    for (const FPartRow& Row : Parts) if (Row.Role >= 30 && Row.Role <= 31 && Name == Row.Path) return Row.Role;
    return 0;
}

void Drop(FPalmTiny& Shape, const FVector& At, double R, int32 Slot)
{
    const FVector Round[4] = {FVector(R, 0., 0.), FVector(0., R, 0.), FVector(-R, 0., 0.), FVector(0., -R, 0.)};
    for (int32 I = 0; I < 4; ++I)
    {
        Shape.Tri(At + Round[I], At + Round[(I + 1) & 3], At + FVector(0., 0., R), Slot);
        Shape.Tri(At + Round[(I + 1) & 3], At + Round[I], At - FVector(0., 0., R * 1.4), Slot);
    }
}

FPalmTiny RingShape()
{
    FPalmTiny Shape;
    const auto Corner = [](int32 I) { const double A = UE_DOUBLE_PI * .25 * I; return FVector(FMath::Cos(A) * 158., FMath::Sin(A) * 158., 238.); };
    int32 Bulb = 0;
    for (int32 I = 0; I < 8; ++I)
    {
        const FVector A = Corner(I), B = Corner(I + 1);
        const auto At = [&](double T) { return FMath::Lerp(A, B, T) - FVector(0., 0., 4. * 9. * T * (1. - T)); };
        for (int32 K = 0; K < 4; ++K)
        {
            const FVector P = At(K / 4.), Q = At((K + 1) / 4.);
            Shape.Quad(P + FVector(0., 0., .6), Q + FVector(0., 0., .6), Q - FVector(0., 0., .6), P - FVector(0., 0., .6), 0);
            Drop(Shape, At((K + .5) / 4.) - FVector(0., 0., 3.), 2.9, 1 + (Bulb++ & 1));
        }
    }
    return Shape;
}

// A glass with a light in it, standing on the origin.
FPalmTiny CandleShape()
{
    FPalmTiny Shape;
    Shape.Box(FVector(0., 0., 1.), FVector(4.6, 4.6, 1.), 0);
    for (int32 I = 0; I < 6; ++I)
    {
        const auto P = [](int32 S, double R, double Z) { const double A = UE_DOUBLE_PI / 3. * S; return FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Z); };
        Shape.Quad(P(I, 4.4, 9.), P(I + 1, 4.4, 9.), P(I + 1, 3.6, 2.), P(I, 3.6, 2.), 1);
        Shape.Tri(P(I, 4.4, 9.), P(I + 1, 4.4, 9.), FVector(0., 0., 7.5), 1);
    }
    Drop(Shape, FVector(0., 0., 11.), 1.7, 1);
    return Shape;
}
}

void UPalmCafeLights::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bOn = PalmMap::Of(&World).bLanes && Parts[0].Path;
    if (!bOn) return;
    Added = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmCafeLights::LevelAdded);
    for (ULevel* Level : World.GetLevels()) if (Level) Searches.Add({Level, 0});
}

void UPalmCafeLights::Deinitialize()
{
    if (Added.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(Added);
    Added.Reset();
    Holder = nullptr;       // it goes with the world
    Clear();
    Spots.Reset();
    Searches.Reset();
    Super::Deinitialize();
}

void UPalmCafeLights::LevelAdded(ULevel* Level, UWorld* World)
{
    if (Level && World == GetWorld()) Searches.Add({Level, 0});
}

void UPalmCafeLights::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Ring = Candle = nullptr;
    Paints.Reset();
    Bulbs.Reset();
    Flame = nullptr;
    for (FSpot& Spot : Spots) { Spot.Part = nullptr; Spot.Index = INDEX_NONE; Spot.bGone = false; }
    Shown = FlameShown = -1.f;
    Next = 0;
    bUp = false;
}

void UPalmCafeLights::Look(int32 Actors)
{
    TInlineComponentArray<UStaticMeshComponent*> Found;
    while (Actors > 0 && Searches.Num())
    {
        ULevel* const Level = Searches[0].Level.Get();
        if (!Level || Searches[0].Next >= Level->Actors.Num()) { Searches.RemoveAt(0); continue; }
        AActor* const Actor = Level->Actors[Searches[0].Next++];
        --Actors;
        if (!IsValid(Actor) || Actor->IsHidden() || !Actor->HasAnyFlags(RF_WasLoaded)) continue;
        Found.Reset();
        Actor->GetComponents(Found);
        for (UStaticMeshComponent* Part : Found)
        {
            if (!Part || !Part->GetStaticMesh() || !Part->IsVisible() || Part->IsA<UInstancedStaticMeshComponent>()) continue;
            const int32 Role = RoleOf(Part->GetStaticMesh());
            if (Role == 0) continue;
            FSpot& Spot = Spots.AddDefaulted_GetRef();
            Spot.On = Part;
            Spot.At = Part->GetComponentTransform();
            Spot.bTable = Role == 31;
        }
    }
}

// Where the map has it, and to be seen.
bool UPalmCafeLights::Stands(const FSpot& Spot)
{
    const UStaticMeshComponent* const On = Spot.On.Get();
    return On && On->IsVisible() && On->GetComponentTransform().Equals(Spot.At, 4.);
}

bool UPalmCafeLights::PutUp()
{
    if (!Holder)
    {
        Holder = PalmTinyHolder(*GetWorld());
        const FLinearColor Paint[2] = {{.03f, .03f, .03f}, {.30f, .20f, .08f}};
        for (const FLinearColor& Tint : Paint) Paints.Add(PalmTinyPaint(this, Tint, .5f));
        for (int32 I = 0; I < Tints * 2; ++I) Bulbs.Add(PalmTinyLight(this, FLinearColor::Black));
        Flame = PalmTinyLight(this, FLinearColor::Black);
        return false;
    }
    if (!Ring) { Ring = RingShape().Make(this, {Paints[0], Bulbs[0], Bulbs[1]}); return !Ring; }
    if (!Candle) { Candle = CandleShape().Make(this, {Paints[1], Flame}); return !Candle; }

    // All that stand in the block of the first that has no light yet.
    while (Next < Spots.Num() && (Spots[Next].Index != INDEX_NONE || !Spots[Next].On.IsValid() || !Spots[Next].On->GetStaticMesh())) ++Next;
    if (Next >= Spots.Num()) return true;
    const auto BlockOf = [](const FSpot& Spot) { return FIntPoint(FMath::FloorToInt32(Spot.At.GetLocation().X / Block), FMath::FloorToInt32(Spot.At.GetLocation().Y / Block)); };
    const FIntPoint Here = BlockOf(Spots[Next]);
    const bool bTable = Spots[Next].bTable;
    UInstancedStaticMeshComponent* const Part = PalmTinyMany(Holder, bTable ? Candle : Ring, false, false);
    if (!Part) return true;
    if (!bTable)
    {
        const int32 Tint = ((Here.X * 2 + Here.Y) % Tints + Tints) % Tints;
        Part->SetMaterial(1, Bulbs[Tint * 2]);
        Part->SetMaterial(2, Bulbs[Tint * 2 + 1]);
    }
    if (bTable) Part->SetCullDistances(6000, 7000); else Part->SetCullDistances(15000, 17000);
    TArray<FTransform> At;
    for (int32 I = Next; I < Spots.Num(); ++I)
    {
        FSpot& Spot = Spots[I];
        if (Spot.Index != INDEX_NONE || Spot.bTable != bTable || BlockOf(Spot) != Here) continue;
        FTransform Place = Spot.At;
        const UStaticMeshComponent* const On = Spot.On.Get();
        if (!On || !On->GetStaticMesh()) continue;
        if (bTable)
        {
            const FBoxSphereBounds Size = On->GetStaticMesh()->GetBounds();
            // Not in the very middle, where a vase may stand.
            Place.SetLocation(Spot.At.TransformPosition(FVector(Size.Origin.X + 11., Size.Origin.Y - 6., Size.Origin.Z + Size.BoxExtent.Z)));
            Place.SetScale3D(FVector::OneVector);
        }
        Spot.Part = Part;
        Spot.Hung = Place;
        // One that lies somewhere now gets its light, too, but too small to be seen: it may be put back.
        Spot.bGone = !Stands(Spot);
        if (Spot.bGone) Place.SetScale3D(FVector(.001));
        Spot.Index = At.Add(Place);
    }
    Part->AddInstances(At, false, true);
    Part->RegisterComponent();
    PalmCity::Did(TEXT("cafe lights"), At.Num());
    return false;
}

void UPalmCafeLights::Watch()
{
    for (int32 Left = FMath::Min(10, Spots.Num()); Left > 0; --Left)
    {
        WatchNext = (WatchNext + 1) % Spots.Num();
        FSpot& Spot = Spots[WatchNext];
        if (Spot.Index == INDEX_NONE || Stands(Spot) != Spot.bGone) continue;
        // Knocked over, blown up or taken away; or the keeper of the small things has put it back.
        Spot.bGone = !Spot.bGone;
        FTransform Place = Spot.Hung;
        if (Spot.bGone) Place.SetScale3D(FVector(.001));
        if (UInstancedStaticMeshComponent* const Part = Spot.Part.Get()) Part->UpdateInstanceTransform(Spot.Index, Place, true, true, true);
    }
}

void UPalmCafeLights::Shine()
{
    const UWorld* const World = GetWorld();
    const float Part = UPalmMapStage::DayRaised(World) ? 0.f : FMath::Lerp(.5f, 1.f, PalmCity::Dark(World));
    if (FMath::Abs(Part - Shown) > .01f)
    {
        Shown = Part;
        const FLinearColor Colours[Tints * 2] = {{11.f, 6.2f, 2.4f}, {11.f, 6.2f, 2.4f}, {10.f, 1.4f, 4.6f}, {1.2f, 6.8f, 8.5f}, {11.f, 4.2f, .9f}, {9.f, 7.4f, 4.6f}};
        for (int32 I = 0; I < Bulbs.Num(); ++I) if (Bulbs[I]) Bulbs[I]->SetVectorParameterValue(TEXT("Glow"), Colours[I] * FMath::Max(Part, .04f));
    }
    const double Now = World->GetTimeSeconds();
    const float Flicker = Part * (.86f + .10f * float(FMath::Sin(Now * 7.)) + .07f * float(FMath::Sin(Now * 17.3)));
    if (Flame && FMath::Abs(Flicker - FlameShown) > .02f)
    {
        FlameShown = Flicker;
        Flame->SetVectorParameterValue(TEXT("Glow"), FLinearColor(8.5f, 3.5f, .8f) * FMath::Max(Flicker, .03f));
    }
}

void UPalmCafeLights::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!bOn || !World) return;
    if (!CVarCafe.GetValueOnGameThread())
    {
        if (Holder) Clear();
        return;
    }
    const bool bMay = Black.Look(World);
    if (Searches.Num()) { Look(Black.bNow ? MAX_int32 : 300); bUp = false; Next = 0; return; }
    if (!bMay || !Black.bGround || Spots.Num() == 0) return;
    const double Now = World->GetTimeSeconds();
    if (Holder && !IsValid(Holder)) { Clear(); return; }
    if (!bUp)
    {
        if (!Black.bNow && Began < 0.) Began = Now;
        if (!Black.bNow && Now < Began + 1.5) return;
        bUp = Black.Build([this]() { return PutUp(); });
        if (!bUp) return;
        int32 Rings = 0, Candles = 0;
        for (const FSpot& Spot : Spots) if (Spot.Index != INDEX_NONE) ++(Spot.bTable ? Candles : Rings);
        UE_LOG(LogTemp, Display, TEXT("PALM_CAFELIGHTS umbrellas=%d candles=%d of=%d"), Rings, Candles, Spots.Num());
    }
    if (Black.bNow || World->IsPaused()) return;
    Watch();
    if (Now < ShineAt) return;
    ShineAt = Now + .08;
    Shine();
}
