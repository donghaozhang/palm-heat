#include "PalmCafeLights.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmTiny.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarCafe(TEXT("palm.CafeLights"), 1, TEXT("1 = bulbs under the open umbrellas and candles on the tables of the terraces. 0 = none."));
TAutoConsoleVariable<int32> CVarCafePools(TEXT("palm.CafeLights.Pools"), 8, TEXT("Below how many of the nearest umbrellas a soft patch of light lies on the ground at night, 0 to 12. They are cards, not lamps."));
TAutoConsoleVariable<float> CVarCafePool(TEXT("palm.CafeLights.Pool"), .14f, TEXT("How bright those patches are."));

TAutoConsoleVariable<int32> CVarCafeCandles(TEXT("palm.CafeLights.Candles"), 1, TEXT("1 = a candle is a small flame in amber glass, and what a blast throws over goes dark at once. 0 = the whole glass shines white, and lights hang in the air for half a second."));
TAutoConsoleVariable<int32> CVarCafeFaces(TEXT("palm.CafeLights.Faces"), 2, TEXT("How many of the nearest candles light the faces round their table, 0 to 4. Small lamps without shadows."));

TAutoConsoleVariable<int32> CVarCafeDusk(TEXT("palm.CafeLights.Dusk"), 1, TEXT("1 = the bulbs and the candles go on when the sun sets and are out by day. 0 = they shine half as bright at noon."));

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
    // Six sides and a belt in the middle: with four and none it was a diamond when seen from near by.
    constexpr int32 Sides = 6;
    FVector Round[Sides];
    for (int32 I = 0; I < Sides; ++I) Round[I] = FVector(FMath::Cos(UE_DOUBLE_TWO_PI * I / Sides), FMath::Sin(UE_DOUBLE_TWO_PI * I / Sides), 0.) * R * .92;
    const FVector Up = At + FVector(0., 0., R * .42), Low = At - FVector(0., 0., R * .48);
    for (int32 I = 0; I < Sides; ++I)
    {
        const FVector &A = Round[I], &B = Round[(I + 1) % Sides];
        Shape.Tri(Up + A, Up + B, At + FVector(0., 0., R), Slot);
        Shape.Quad(Up + A, Up + B, Low + B, Low + A, Slot);
        Shape.Tri(Low + B, Low + A, At - FVector(0., 0., R * 1.15), Slot);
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
FPalmTiny CandleShape(bool bFlame)
{
    FPalmTiny Shape;
    Shape.Box(FVector(0., 0., 1.), FVector(4.6, 4.6, 1.), 0);
    for (int32 I = 0; I < 6; ++I)
    {
        const auto P = [](int32 S, double R, double Z) { const double A = UE_DOUBLE_PI / 3. * S; return FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Z); };
        Shape.Quad(P(I, 4.4, 9.), P(I + 1, 4.4, 9.), P(I + 1, 3.6, 2.), P(I, 3.6, 2.), 1);
        Shape.Tri(P(I, 4.4, 9.), P(I + 1, 4.4, 9.), FVector(0., 0., 7.5), 1);
    }
    if (!bFlame) { Drop(Shape, FVector(0., 0., 11.), 1.7, 1); return Shape; }
    // A flame is longer than it is thick.
    for (int32 I = 0; I < 5; ++I)
    {
        const auto P = [](int32 S) { return FVector(FMath::Cos(UE_DOUBLE_TWO_PI * S / 5.) * .85, FMath::Sin(UE_DOUBLE_TWO_PI * S / 5.) * .85, 9.6); };
        Shape.Tri(P(I), P(I + 1), FVector(0., 0., 12.9), 2);
        Shape.Tri(P(I + 1), P(I), FVector(0., 0., 8.3), 2);
    }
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
    Flame = Glass = nullptr;
    Gleams.Reset();
    Tables.Reset();
    HotUntil = TablesAt = 0.;
    for (FSpot& Spot : Spots) { Spot.Part = nullptr; Spot.Index = INDEX_NONE; Spot.bGone = false; }
    Shown = FlameShown = -1.f;
    Pools.Reset();
    PoolGlows.Reset();
    Best.Reset();
    ChooseAt = 0.;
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

// All umbrellas of a block have bulbs of the same colours.
int32 UPalmCafeLights::TintOf(const FSpot& Spot)
{
    const FVector At = Spot.At.GetLocation();
    return ((FMath::FloorToInt32(At.X / Block) * 2 + FMath::FloorToInt32(At.Y / Block)) % Tints + Tints) % Tints;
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
        Glass = PalmTinyLight(this, FLinearColor::Black);
        bCandles = CVarCafeCandles.GetValueOnGameThread() != 0;
        return false;
    }
    if (!Ring) { Ring = RingShape().Make(this, {Paints[0], Bulbs[0], Bulbs[1]}); return !Ring; }
    if (!Candle)
    {
        Candle = bCandles ? CandleShape(true).Make(this, {Paints[1], Glass, Flame}) : CandleShape(false).Make(this, {Paints[1], Flame});
        return !Candle;
    }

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
        const int32 Tint = TintOf(Spots[Next]);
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
    // All of them take most of a second. Where something has just blown up nobody waits for that.
    const double Now = GetWorld()->GetTimeSeconds();
    PalmCity::Since(GetWorld(), Heard, [&](const FPalmEvent& Event) { if (Event.Kind == EPalmEvent::Blast || Event.Kind == EPalmEvent::Collapse) { HotAt = Event.Where; HotUntil = Now + 2.5; } });
    const bool bHot = bCandles && Now < HotUntil;
    for (int32 Left = bHot ? Spots.Num() : FMath::Min(10, Spots.Num()); Left > 0; --Left)
    {
        WatchNext = (WatchNext + 1) % Spots.Num();
        FSpot& Spot = Spots[WatchNext];
        if (bHot && Left > 10 && FVector::DistSquared2D(Spot.At.GetLocation(), HotAt) > FMath::Square(1800.)) continue;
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
    const float Dark = PalmCity::Dark(World), Lit = CVarCafeDusk.GetValueOnGameThread() ? FMath::GetMappedRangeValueClamped(FVector2f(.08f, .30f), FVector2f(0.f, 1.f), Dark) : 1.f;
    const float Part = UPalmMapStage::DayRaised(World) ? 0.f : FMath::Lerp(.5f, 1.f, Dark) * Lit;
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
        Flame->SetVectorParameterValue(TEXT("Glow"), FLinearColor(8.5f, bCandles ? 4.3f : 3.5f, bCandles ? 1.2f : .8f) * FMath::Max(Flicker, .03f));
        if (Glass) Glass->SetVectorParameterValue(TEXT("Glow"), FLinearColor(1.25f, .40f, .07f) * FMath::Max(Flicker, .03f));
    }
}

// The nearest umbrellas before the camera: what their bulbs throw on the ground, as a card that lies there.
void UPalmCafeLights::Light(float DeltaSeconds, double Now)
{
    const UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const float Dark = UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World));
    if (Now >= ChooseAt)
    {
        ChooseAt = Now + .3;
        Best.Reset();
        // Where the frames come late a few have to do, until it is well again.
        bFew = PalmCity::Now(World).Late > (bFew ? .08f : .2f);
        const int32 Asked = FMath::Clamp(CVarCafePools.GetValueOnGameThread(), 0, 12), Many = Dark <= 0.f ? 0 : bFew ? (Asked + 1) / 2 : Asked;
        const FVector Near = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 900.;
        for (int32 Turn = 0; Turn < Many; ++Turn)
        {
            int32 First = INDEX_NONE;
            double Off = FMath::Square(4000.);
            for (int32 I = 0; I < Spots.Num(); ++I)
            {
                const FSpot& Spot = Spots[I];
                if (Spot.bTable || Spot.bGone || Spot.Index == INDEX_NONE) continue;
                const FVector At = Spot.At.GetLocation();
                double D = FVector::DistSquared(At, Near);
                if (D >= Off || Best.Contains(I)) continue;
                // One that is lit stays so until another is a good deal nearer.
                if (!Pools.ContainsByPredicate([I](const FPool& L) { return L.Spot == I; })) D *= 1.35;
                if (D < Off) { Off = D; First = I; }
            }
            if (First == INDEX_NONE) break;
            Best.Add(First);
        }
    }
    if (Pools.Num() < Best.Num())
    {
        UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
        UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
        UStaticMeshComponent* const Part = Plane && Base ? NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient) : nullptr;
        if (Part)
        {
            Holder->AddInstanceComponent(Part);
            Part->SetMobility(EComponentMobility::Movable);
            Part->SetStaticMesh(Plane);
            Part->SetMaterial(0, PoolGlows.Add_GetRef(UMaterialInstanceDynamic::Create(Base, this)));
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);
            Part->SetCanEverAffectNavigation(false);
            Part->SetCastShadow(false);
            Part->SetVisibleInRayTracing(false);
            Part->bAffectDistanceFieldLighting = false;
            Part->bAffectDynamicIndirectLighting = false;
            Part->SetupAttachment(Holder->GetRootComponent());
            Part->SetVisibility(false);
            Part->RegisterComponent();
            Pools.Add({Part});
        }
    }
    // Much tint and little glow: the heart of that paint is white by itself.
    const FLinearColor Colours[Tints] = {{1.f, .56f, .22f}, {1.f, .40f, .42f}, {1.f, .50f, .16f}};
    for (int32 I = 0; I < Pools.Num(); ++I)
    {
        FPool& Each = Pools[I];
        UStaticMeshComponent* const Part = Each.Part.Get();
        UMaterialInstanceDynamic* const Glow = PoolGlows.IsValidIndex(I) ? PoolGlows[I].Get() : nullptr;
        if (!Part || !Glow) continue;
        const bool bStays = Each.Spot != INDEX_NONE && Best.Contains(Each.Spot);
        if (!bStays && Each.Level <= 0.f)
        {
            Each.Spot = INDEX_NONE;
            for (const int32 Want : Best)
                if (!Pools.ContainsByPredicate([Want](const FPool& L) { return L.Spot == Want; })) { Each.Spot = Want; break; }
            if (Each.Spot == INDEX_NONE) continue;
            Part->SetWorldTransform(FTransform(FQuat::Identity, Spots[Each.Spot].At.GetLocation() + FVector(0., 0., 4.), FVector(5., 5., 1.)));
            Glow->SetVectorParameterValue(TEXT("Tint"), Colours[TintOf(Spots[Each.Spot])] * 8.f);
            Part->SetVisibility(true);
            Each.Level = .01f;
            Each.Glow = -1.f;
        }
        // Below a knocked-over one it is dark at once, the others fade.
        const bool bGone = Spots.IsValidIndex(Each.Spot) && Spots[Each.Spot].bGone;
        Each.Level = bGone ? 0.f : FMath::Clamp(Each.Level + (bStays ? 1.f : -1.f) * DeltaSeconds / .8f, 0.f, 1.f);
        const float Want = FMath::Max(CVarCafePool.GetValueOnGameThread(), 0.f) * Each.Level * Dark / 8.f;
        if (FMath::Abs(Want - Each.Glow) > .0002f) { Each.Glow = Want; Glow->SetScalarParameterValue(TEXT("Glow"), Want); }
        if (Each.Level > 0.f) continue;
        Part->SetVisibility(false);
        Each.Spot = INDEX_NONE;
    }
}

// Who sits at a table by candle light has it on his face. Without a square law, or the cloth next to the glass would be a white patch.
void UPalmCafeLights::Faces(float DeltaSeconds, double Now)
{
    const UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const float Dark = UPalmMapStage::DayRaised(World) ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(.15f, .6f), FVector2f(0.f, 1.f), PalmCity::Dark(World));
    if (Now >= TablesAt)
    {
        TablesAt = Now + .25;
        Tables.Reset();
        const int32 Many = Dark > 0.f ? FMath::Clamp(CVarCafeFaces.GetValueOnGameThread(), 0, 4) / (bFew ? 2 : 1) : 0;
        const FVector Near = PC->PlayerCameraManager->GetCameraLocation() + PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() * 250.;
        for (int32 Turn = 0; Turn < Many; ++Turn)
        {
            int32 First = INDEX_NONE;
            double Off = FMath::Square(1300.);
            for (int32 I = 0; I < Spots.Num(); ++I)
            {
                const FSpot& Spot = Spots[I];
                if (!Spot.bTable || Spot.bGone || Spot.Index == INDEX_NONE || Tables.Contains(I)) continue;
                double D = FVector::DistSquared(Spot.Hung.GetLocation(), Near);
                if (!Gleams.ContainsByPredicate([I](const FGleam& G) { return G.Spot == I; })) D *= 1.4;
                if (D < Off) { Off = D; First = I; }
            }
            if (First == INDEX_NONE) break;
            Tables.Add(First);
        }
    }
    if (Gleams.Num() < Tables.Num())
    {
        UPointLightComponent* const Lamp = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
        Holder->AddInstanceComponent(Lamp);
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetupAttachment(Holder->GetRootComponent());
        Lamp->bUseInverseSquaredFalloff = false;
        Lamp->LightFalloffExponent = 2.4f;
        Lamp->SetIntensity(0.f);
        Lamp->SetLightColor(FLinearColor(1.f, .50f, .19f));
        Lamp->SetAttenuationRadius(200.f);
        Lamp->SetSpecularScale(.4f);
        Lamp->SetCastShadows(false);
        Lamp->SetVisibility(false);
        Lamp->RegisterComponent();
        Gleams.Add({Lamp});
    }
    for (FGleam& Each : Gleams)
    {
        UPointLightComponent* const Lamp = Each.Lamp.Get();
        if (!Lamp) continue;
        const bool bStays = Each.Spot != INDEX_NONE && Tables.Contains(Each.Spot) && !Spots[Each.Spot].bGone;
        if (!bStays && Each.Level <= 0.f)
        {
            Each.Spot = INDEX_NONE;
            for (const int32 Want : Tables)
                if (!Spots[Want].bGone && !Gleams.ContainsByPredicate([Want](const FGleam& G) { return G.Spot == Want; })) { Each.Spot = Want; break; }
            if (Each.Spot == INDEX_NONE) continue;
            Lamp->SetWorldLocation(Spots[Each.Spot].Hung.GetLocation() + FVector(0., 0., 17.));
            Lamp->SetVisibility(true);
            Each.Level = .01f;
            Each.Shown = -1.f;
            continue;
        }
        Each.Level = Spots.IsValidIndex(Each.Spot) && Spots[Each.Spot].bGone ? 0.f : FMath::Clamp(Each.Level + (bStays ? 1.f : -1.f) * DeltaSeconds / .7f, 0.f, 1.f);
        // It wavers with the flame.
        const float Want = 2.3f * Each.Level * Dark * (FlameShown > 0.f ? FMath::Clamp(FlameShown, .7f, 1.1f) : 1.f);
        if (FMath::Abs(Want - Each.Shown) > .02f) { Each.Shown = Want; Lamp->SetIntensity(Want); }
        if (Each.Level > 0.f) continue;
        Lamp->SetVisibility(false);
        Each.Spot = INDEX_NONE;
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
    if (Holder && (!IsValid(Holder) || bCandles != (CVarCafeCandles.GetValueOnGameThread() != 0))) { Clear(); return; }
    if (!bUp)
    {
        if (!Black.bNow && Began < 0.) Began = Now;
        if (!Black.bNow && Now < Began + 1.5) return;
        bUp = Black.Build([this]() { return PutUp(); });
        if (!bUp) return;
        int32 Rings = 0, Candles = 0;
        for (const FSpot& Spot : Spots) if (Spot.Index != INDEX_NONE) ++(Spot.bTable ? Candles : Rings);
        UE_LOG(LogTemp, Display, TEXT("PALM_CAFELIGHTS umbrellas=%d candles=%d of=%d flames=%d faces=%d"), Rings, Candles, Spots.Num(), bCandles ? 1 : 0, CVarCafeFaces.GetValueOnGameThread());
    }
    if (Black.bNow || World->IsPaused()) return;
    Watch();
    if (IsValid(Holder)) { Light(DeltaSeconds, Now); Faces(DeltaSeconds, Now); }
    if (Now < ShineAt) return;
    ShineAt = Now + .08;
    Shine();
}
