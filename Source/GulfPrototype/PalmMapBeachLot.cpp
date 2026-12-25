#include "PalmMapBeachLot.h"
#include "PalmMap.h"
#include "PalmPackPaintTest.h"

#include "Animation/SkeletalMeshActor.h"
#include "CollisionQueryParams.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/Light.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "LandscapeProxy.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/UObjectIterator.h"

namespace
{
const FName PodiumTag(TEXT("PalmMapBeachLot"));
const FName BlockActorTag(TEXT("PalmHotelBlock"));

// The blocks that stand on the lot. To ask every actor of the city for its tags was a frame of five milliseconds more, once in sixty. So they are looked for once,
// and after that only who is made anew is asked. He gets his tag right after he was made: whoever came last is asked when the next one comes, or at the next look.
struct FBlocks
{
    TWeakObjectPtr<UWorld> World;
    TArray<TWeakObjectPtr<AActor>> Known;
    TWeakObjectPtr<AActor> Last;
    FDelegateHandle Hears;

    void Ask()
    {
        if (AActor* const Who = Last.Get(); Who && Who->ActorHasTag(BlockActorTag)) Known.AddUnique(Who);
        Last.Reset();
    }
    void Find(UWorld& In, TArray<AActor*>& Out)
    {
        if (World.Get() != &In)
        {
            if (UWorld* const Old = World.Get()) Old->RemoveOnActorSpawnedHandler(Hears);
            World = &In;
            Known.Reset();
            Last.Reset();
            Hears = In.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateLambda([this](AActor* Made) { Ask(); Last = Made; }));
            TArray<AActor*> All;
            UGameplayStatics::GetAllActorsWithTag(&In, BlockActorTag, All);
            for (AActor* const Each : All) Known.Add(Each);
        }
        Ask();
        for (int32 I = Known.Num() - 1; I >= 0; --I)
            if (AActor* const Block = Known[I].Get()) Out.Add(Block); else Known.RemoveAtSwap(I);
    }
} Blocks;

TAutoConsoleVariable<float> CVarBeachLotCardGlow(TEXT("palm.BeachLot.CardGlow"), -1.f,
    TEXT("On a map with a lot of its own that is not lit by our rig: the share of their glow the block's lit room cards keep (1 = as on the old island, 0 = none). Below 0 = the lot's ini value CardGlow. Followed while playing."),
    ECVF_Default);

struct FBlockPlaceWas
{
    bool bSaved = false;
    FVector Origin = FVector::ZeroVector, WarmAt = FVector::ZeroVector;
    float Yaw = 0.f;
    bool bFloorOnGround = false, bClearLot = true;
    FVector2D LotMin = FVector2D::ZeroVector, LotMax = FVector2D::ZeroVector;
    TArray<FPalmBlockRoad> Roadways;
};
FBlockPlaceWas GWas;

void RestoreBlockSettings()
{
    if (!GWas.bSaved) return;
    UPalmHotelBlockSettings* Block = GetMutableDefault<UPalmHotelBlockSettings>();
    Block->Origin = GWas.Origin;
    Block->WarmAt = GWas.WarmAt;
    Block->Yaw = GWas.Yaw;
    Block->bFloorOnGround = GWas.bFloorOnGround;
    Block->bClearLot = GWas.bClearLot;
    Block->LotMin = GWas.LotMin;
    Block->LotMax = GWas.LotMax;
    Block->Roadways = GWas.Roadways;
    GWas.bSaved = false;
}

bool NamesThisMap(const UWorld* World)
{
    if (!World) return false;
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    const FPalmMapRecord& Map = PalmMap::Of(World);

    return Map.bOurs && (Map.bBlock || UPalmMapBeachLot::Clip()) && !Settings->MapKey.IsEmpty() && Settings->MapKey.Equals(FString(Map.Key), ESearchCase::IgnoreCase);

}

UWorld* LotWorld(const UObject* WorldContext)
{
    return GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
}

bool Inside(const FBox2D& Box, const FVector& At)
{
    return At.X >= Box.Min.X && At.X <= Box.Max.X && At.Y >= Box.Min.Y && At.Y <= Box.Max.Y;
}

bool BlockWanted()
{
    static IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.HotelBlock"));
    return Switch && Switch->GetInt() != 0;
}

FIntPoint StreetSide(float Yaw)
{
    const double Turn = FMath::DegreesToRadians(double(Yaw));
    const double X = FMath::Cos(Turn), Y = FMath::Sin(Turn);
    return FMath::Abs(X) >= FMath::Abs(Y) ? FIntPoint(X >= 0. ? 1 : -1, 0) : FIntPoint(0, Y >= 0. ? 1 : -1);
}
}

UPalmMapBeachLotSettings::UPalmMapBeachLotSettings()
{

    MapKey = TEXT("CityBeachStrip");
    bOn = true;
    LotMin = FVector2D(1400., -2500.);
    LotMax = FVector2D(5150., 200.);
    Origin = FVector(2000., -1150., 0.);
    Yaw = 180.f;
    bFloorOnGround = true;
    WarmAt = FVector(3200., -1150., 3000.);
    {
        FPalmBlockRoad Strip;
        Strip.Name = TEXT("OceanDrive");
        Strip.Min = FVector2D(-640., -24800.);
        Strip.Max = FVector2D(840., 41600.);
        Roadways.Add(Strip);
    }
    HideMin = FVector2D(1400., -2800.);
    HideMax = FVector2D(5450., 500.);
    HideMaxExtent = 2500.f;
    HideAgainSeconds = 0.f;
    bGrassOut = true;
    GrassMargin = 30.f;
    bPodium = true;
    PodiumZ = -10000.f;
    PodiumOver = 3.f;
    FloorOver = 1.f;
    PodiumTile = 600.f;
    PodiumDown = 60.f;
    StepRise = 18.f;
    StepGoing = 45.f;
    StreetInset = 4.f;
    bPathSteps = true;
    PathMinWidth = 150.f;
    PathWiden = 30.f;
    PodiumRole = TEXT("Skin");
    StepRole = TEXT("Band");
    bPodiumShadows = true;
    CardGlow = .01f;

    CardGlowNight = .6f;
    Keep.Add(FVector2D(1651., -2459.));
    Keep.Add(FVector2D(1651., -459.));
    KeepRadius = 300.f;

    CalmTicks = 24;
    MaxWaitSeconds = 240.f;
}

bool UPalmMapBeachLot::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachLot::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachLot, STATGROUP_Tickables);
}

void UPalmMapBeachLot::PostInitialize()
{
    Super::PostInitialize();

    if (!NamesThisMap(GetWorld())) RestoreBlockSettings();
}

void UPalmMapBeachLot::Deinitialize()
{
    if (bGrassBox) ALandscapeProxy::RemoveExclusionBox(FWeakObjectPtr(this));
    bGrassBox = false;
    Super::Deinitialize();
}

bool UPalmMapBeachLot::Clip()
{
    static int32 Value = -1;
    if (Value < 0)
    {
        int32 Asked = 0;
        Value = FParse::Value(FCommandLine::Get(), TEXT("-PalmClipBlock="), Asked) && Asked != 0 ? 1 : 0;
    }
    return Value == 1;
}

bool UPalmMapBeachLot::Is(const UObject* WorldContext)
{
    const UWorld* World = LotWorld(WorldContext);
    return NamesThisMap(World) && GetDefault<UPalmMapBeachLotSettings>()->bOn;
}

bool UPalmMapBeachLot::Ready(const UObject* WorldContext)
{
    const UWorld* World = LotWorld(WorldContext);
    if (!NamesThisMap(World)) return true;
    if (!GetDefault<UPalmMapBeachLotSettings>()->bOn) return false;
    const UPalmMapBeachLot* Stage = World->GetSubsystem<UPalmMapBeachLot>();
    return Stage && Stage->bLaid;
}

void UPalmMapBeachLot::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    bOwnLot = Is(&InWorld);
    if (!bOwnLot)
    {
        RestoreBlockSettings();
        if (NamesThisMap(&InWorld))
            UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT state=off reason=switched_off map=%s (Config/DefaultPalmMapBeachLot.ini bOn=False: the block is not placed on this map)"), *InWorld.GetMapName());
        return;
    }
    bBegun = true;
    Began = FPlatformTime::Seconds();

    {
        int32 Lamps = 1;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmClipBlockLamps="), Lamps) && Lamps == 0) GetMutableDefault<UPalmMapBeachLotSettings>()->Keep.Reset();
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT start map=%s lot_x=(%.0f,%.0f) lot_y=(%.0f,%.0f) origin=(%.0f,%.0f) yaw=%.0f hide_x=(%.0f,%.0f) hide_y=(%.0f,%.0f) podium=%d roadways=%d calm_ticks=%d clip_switch=%d record_block=%d keep_points=%d keep_radius=%.0f card_glow_day=%.3f card_glow_night=%.3f (the block waits until the map has arrived and the lot is laid)"),
        *InWorld.GetMapName(), Settings->LotMin.X, Settings->LotMax.X, Settings->LotMin.Y, Settings->LotMax.Y, Settings->Origin.X, Settings->Origin.Y, Settings->Yaw,
        Settings->HideMin.X, Settings->HideMax.X, Settings->HideMin.Y, Settings->HideMax.Y, Settings->bPodium ? 1 : 0, Settings->Roadways.Num(), Settings->CalmTicks,
        Clip() ? 1 : 0, PalmMap::Of(&InWorld).bBlock ? 1 : 0, Settings->Keep.Num(), Settings->KeepRadius, Settings->CardGlow, Settings->CardGlowNight);

}

void UPalmMapBeachLot::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World || !bOwnLot) return;
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    ++Ticks;
    const double Now = FPlatformTime::Seconds();
    if (!bLaid)
    {
        if (TickedAt >= 0.) Waited += FMath::Min(Now - TickedAt, .25);      // a slow disk makes one frame last ten seconds: the map is on its way then
        TickedAt = Now;

        int32 Levels = 0, Pending = 0;
        for (const ULevelStreaming* Streaming : World->GetStreamingLevels())
        {
            if (!Streaming) continue;
            ++Levels;
            if (Streaming->ShouldBeVisible() && !Streaming->IsLevelVisible()) ++Pending;
        }
        Calm = Pending == 0 && Levels == LastLevels ? Calm + 1 : 0;
        LastLevels = Levels;
        if (!BlockWanted())
        {

            if (!bSaidOff) UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT state=waiting reason=block_switched_off (palm.HotelBlock=0: the park stays as the map has it)"));
            bSaidOff = true;
            return;
        }
        if (Calm >= FMath::Max(1, Settings->CalmTicks)) Lay(*World, TEXT("arrived"));
        else if (Waited > double(Settings->MaxWaitSeconds))
        {
            UE_LOG(LogTemp, Warning, TEXT("PALM_BEACH_LOT the map had not arrived after %.0f s (%.0f s of frames): the lot is laid on what is there"), Now - Began, Waited);
            Lay(*World, TEXT("timeout"));
        }
        return;
    }

    TendCards(*World);

    const int32 LevelsNow = World->GetNumLevels();
    const bool bLevels = LevelsNow != LevelsAtLay;
    const bool bTime = Settings->HideAgainSeconds > 0.f && Now - LastLook >= double(Settings->HideAgainSeconds);
    if (!bLevels && !bTime) return;
    LevelsAtLay = LevelsNow;
    LastLook = Now;
    const int32 Actors = bLevels ? HideActors(*World) : 0;
    const int32 Instances = HideInstances(*World);
    if (Actors + Instances > 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT later actors=%d instances=%d levels=%d seconds=%.1f (came into the lot's hide box after it was laid: gone in the running game)"),
            Actors, Instances, LevelsNow, Now - Began);
}

int32 UPalmMapBeachLot::HideActors(UWorld& World)
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    const FBox2D Box(Settings->HideMin, Settings->HideMax);
    const double Reach = 3000.;
    int32 Now = 0;
    for (ULevel* Level : World.GetLevels())
    {
        if (!Level) continue;
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor || !Actor->HasAnyFlags(RF_WasLoaded) || Gone.Contains(Actor)) continue;
            const USceneComponent* Root = Actor->GetRootComponent();
            if (!Root) continue;
            const FVector Pivot = Root->GetComponentLocation();
            if (Pivot.X < Box.Min.X - Reach || Pivot.X > Box.Max.X + Reach || Pivot.Y < Box.Min.Y - Reach || Pivot.Y > Box.Max.Y + Reach) continue;
            int32 Kind = 0;
            if (Actor->IsA<ADirectionalLight>()) continue;
            if (Actor->IsA<AStaticMeshActor>()) Kind = 1;
            else if (Actor->IsA<ALight>()) Kind = 2;
            else if (Actor->IsA<ADecalActor>()) Kind = 3;
            else if (Actor->IsA<ASkeletalMeshActor>()) Kind = 4;
            else if (Actor->GetClass()->GetPathName().StartsWith(TEXT("/Game/")) && !Actor->GetClass()->GetPathName().StartsWith(TEXT("/Game/PalmHeat/"))) Kind = 5;
            else continue;
            FVector Middle = Pivot;
            FString Name;
            if (Kind == 2) Name = TEXT("light");
            else if (Kind == 3) Name = TEXT("decal");
            else
            {
                FVector Origin, Extent;
                Actor->GetActorBounds(false, Origin, Extent, false);
                if (Extent.X > double(Settings->HideMaxExtent) || Extent.Y > double(Settings->HideMaxExtent)) continue;
                if (!Extent.IsNearlyZero()) Middle = Origin;
                const AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor);
                const UStaticMesh* Mesh = MeshActor && MeshActor->GetStaticMeshComponent() ? MeshActor->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
                Name = Mesh ? Mesh->GetName() : Actor->GetClass()->GetName();
            }
            if (!Inside(Box, Middle)) continue;

            {
                bool bKeep = false;
                const double Radius2 = FMath::Square(double(Settings->KeepRadius));
                for (const FVector2D& Point : Settings->Keep)
                    if (FVector2D::DistSquared(Point, FVector2D(Pivot.X, Pivot.Y)) <= Radius2 || FVector2D::DistSquared(Point, FVector2D(Middle.X, Middle.Y)) <= Radius2) { bKeep = true; break; }
                if (bKeep)
                {
                    Gone.Add(Actor);
                    if (Kind == 2) ++KeptLights; else ++KeptActors;
                    if (KeptNames.Len() < 300) KeptNames += FString::Printf(TEXT(" %s@(%.0f,%.0f)"), *Name, Pivot.X, Pivot.Y);
                    continue;
                }
            }

            Actor->SetActorHiddenInGame(true);
            Actor->SetActorEnableCollision(false);
            TInlineComponentArray<USceneComponent*> Parts(Actor);
            for (USceneComponent* Part : Parts)
                if (Part) Part->SetVisibility(false, false);
            Gone.Add(Actor);
            GoneKinds.FindOrAdd(Name)++;
            if (Kind == 2) ++HiddenLights;
            else if (Kind == 3) ++HiddenDecals;
            else ++HiddenActors;
            ++Now;
        }
    }
    return Now;
}

int32 UPalmMapBeachLot::HideInstances(UWorld& World)
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    const FBox2D Box(Settings->HideMin, Settings->HideMax);
    int32 Now = 0;
    for (TObjectIterator<UInstancedStaticMeshComponent> It; It; ++It)
    {
        UInstancedStaticMeshComponent* Group = *It;
        if (!IsValid(Group) || Group->GetWorld() != &World || !Group->IsRegistered()) continue;
        const AActor* Owner = Group->GetOwner();
        if (!Owner || Owner == Podium.Get() || !Owner->HasAnyFlags(RF_WasLoaded)) continue;
        if (Owner->GetClass()->GetName().Contains(TEXT("Landscape"))) continue;
        const FBox Bounds = Group->Bounds.GetBox();
        if (Bounds.Max.X < Box.Min.X || Bounds.Min.X > Box.Max.X || Bounds.Max.Y < Box.Min.Y || Bounds.Min.Y > Box.Max.Y) continue;
        TArray<int32> In;
        FTransform Transform;
        const int32 Count = Group->GetInstanceCount();
        for (int32 Index = 0; Index < Count; ++Index)
            if (Group->GetInstanceTransform(Index, Transform, true) && Inside(Box, Transform.GetLocation())) In.Add(Index);
        if (In.IsEmpty()) continue;
        UHierarchicalInstancedStaticMeshComponent* Tree = Cast<UHierarchicalInstancedStaticMeshComponent>(Group);
        const bool bRebuild = Tree ? Tree->bAutoRebuildTreeOnInstanceChanges : false;
        if (Tree) Tree->bAutoRebuildTreeOnInstanceChanges = false;
        int32 Here = 0;
        for (int32 K = In.Num() - 1; K >= 0; --K)
            if (Group->RemoveInstance(In[K])) ++Here;
        if (Tree)
        {
            Tree->bAutoRebuildTreeOnInstanceChanges = bRebuild;
            Tree->BuildTreeIfOutdated(false, false);
        }
        if (Here == 0) continue;
        ++InstanceGroups;
        RemovedInstances += Here;
        Now += Here;
        const UStaticMesh* Mesh = Group->GetStaticMesh();
        GoneKinds.FindOrAdd(FString(TEXT("instance ")) + (Mesh ? Mesh->GetName() : FString(TEXT("?")))) += Here;
    }
    return Now;
}

void UPalmMapBeachLot::ReadGround(UWorld& World)
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBeachLotGround), true);
    if (Podium) Params.AddIgnoredActor(Podium.Get());
    const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
    TArray<double> Heights;
    GroundOther = 0;
    GroundOtherNames.Reset();
    int32 Named = 0;
    for (double X = Settings->LotMin.X + 50.; X < Settings->LotMax.X; X += 100.)
        for (double Y = Settings->LotMin.Y + 50.; Y < Settings->LotMax.Y; Y += 100.)
        {
            FHitResult Hit;
            if (!World.LineTraceSingleByObjectType(Hit, FVector(X, Y, 1500.), FVector(X, Y, -1000.), StaticOnly, Params)) continue;
            const AActor* Met = Hit.GetActor();
            if (Met && Met->GetClass()->GetName().Contains(TEXT("Landscape")))
            {
                Heights.Add(Hit.ImpactPoint.Z);
                continue;
            }
            ++GroundOther;
            if (Named < 6)
            {
                const UPrimitiveComponent* Part = Hit.GetComponent();
                const UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Part);
                GroundOtherNames += FString::Printf(TEXT("%s%s/%s@(%.0f,%.0f,%.0f)"), Named ? TEXT(";") : TEXT(""), Met ? *Met->GetClass()->GetName() : TEXT("?"),
                    MeshPart && MeshPart->GetStaticMesh() ? *MeshPart->GetStaticMesh()->GetName() : (Part ? *Part->GetClass()->GetName() : TEXT("?")), X, Y, Hit.ImpactPoint.Z);
                ++Named;
            }
        }
    Heights.Sort();
    GroundPoints = Heights.Num();
    GroundLow = GroundPoints ? Heights[0] : 0.;
    GroundHigh = GroundPoints ? Heights.Last() : 0.;
    GroundMid = GroundPoints ? Heights[GroundPoints / 2] : 0.;

    const FIntPoint Side = StreetSide(Settings->Yaw);
    TArray<double> Front;
    const bool bAlongY = Side.X != 0;
    const double Fixed = bAlongY ? (Side.X < 0 ? Settings->LotMin.X - 30. : Settings->LotMax.X + 30.) : (Side.Y < 0 ? Settings->LotMin.Y - 30. : Settings->LotMax.Y + 30.);
    const double From = bAlongY ? Settings->LotMin.Y : Settings->LotMin.X, To = bAlongY ? Settings->LotMax.Y : Settings->LotMax.X;
    for (double Along = From + 50.; Along < To; Along += 100.)
    {
        FHitResult Hit;
        const FVector2D At = bAlongY ? FVector2D(Fixed, Along) : FVector2D(Along, Fixed);
        if (World.LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, 300.), FVector(At.X, At.Y, -1000.), StaticOnly, Params)) Front.Add(Hit.ImpactPoint.Z);
    }
    Front.Sort();
    FrontGround = Front.Num() ? Front[Front.Num() / 2] : GroundLow;

    PathMeets.Reset();
    for (int32 SideIndex = 0; SideIndex < 4; ++SideIndex)
    {
        const bool bXSide = SideIndex < 2;
        const bool bLow = SideIndex % 2 == 0;
        if (bXSide == (Side.X != 0) && bLow == ((bXSide ? Side.X : Side.Y) < 0)) continue;
        const double Line = bXSide ? (bLow ? Settings->LotMin.X - 25. : Settings->LotMax.X + 25.) : (bLow ? Settings->LotMin.Y - 25. : Settings->LotMax.Y + 25.);
        const double A0 = bXSide ? Settings->LotMin.Y : Settings->LotMin.X, A1 = bXSide ? Settings->LotMax.Y : Settings->LotMax.X;
        double SpanFrom = 0., SpanTo = -1.e9;
        TArray<double> SpanZ;
        auto Close = [&]()
        {
            if (SpanZ.Num() > 0 && SpanTo - SpanFrom >= double(Settings->PathMinWidth))
            {
                SpanZ.Sort();
                FPathMeet& Meet = PathMeets.AddDefaulted_GetRef();
                Meet.Side = SideIndex;
                Meet.From = SpanFrom;
                Meet.To = SpanTo;
                Meet.Z = SpanZ[SpanZ.Num() / 2];
            }
            SpanZ.Reset();
        };
        for (double Along = A0 + 12.5; Along < A1; Along += 25.)
        {
            FHitResult Hit;
            const FVector2D At = bXSide ? FVector2D(Line, Along) : FVector2D(Along, Line);
            if (!World.LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, 300.), FVector(At.X, At.Y, -1000.), StaticOnly, Params)) continue;
            const AActor* Met = Hit.GetActor();
            const UPrimitiveComponent* Part = Hit.GetComponent();
            const bool bPath = Met && Part && Met->GetClass()->GetName().Contains(TEXT("Landscape")) && !Part->GetClass()->GetName().Contains(TEXT("Heightfield"));
            if (!bPath) continue;
            if (SpanZ.Num() > 0 && Along - SpanTo > 50.) Close();
            if (SpanZ.Num() == 0) SpanFrom = Along;
            SpanTo = Along;
            SpanZ.Add(Hit.ImpactPoint.Z);
        }
        Close();
    }
}

void UPalmMapBeachLot::LayPodium(UWorld& World)
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    PodiumTop = Settings->PodiumZ > -9000.f ? double(Settings->PodiumZ) : GroundHigh + double(Settings->PodiumOver);
    if (!Cube) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Podium = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    if (!Podium) return;
    Podium->Tags.Add(PodiumTag);
    Podium->Tags.Add(TEXT("PalmOurs"));
    USceneComponent* Root = NewObject<USceneComponent>(Podium, TEXT("PodiumRoot"));
    Root->SetMobility(EComponentMobility::Static);
    Podium->SetRootComponent(Root);
    Root->RegisterComponent();

    FName Dressing = GetDefault<UPalmHotelBlockSettings>()->Dressing;
    FString Text;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmHotelBlockDressing="), Text, false)) Dressing = FName(*Text);
    int32 Plain = 0;
    auto AddBox = [&](const FVector& Min, const FVector& Max, FName Role)
    {
        const FVector Size = Max - Min;
        if (Size.X < 1. || Size.Y < 1. || Size.Z < 1.) return;
        UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(Podium);
        Box->SetMobility(EComponentMobility::Static);
        Box->SetStaticMesh(Cube);
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->SetGenerateOverlapEvents(false);
        Box->SetCanEverAffectNavigation(false);
        Box->SetCastShadow(Settings->bPodiumShadows);
        Box->SetupAttachment(Root);
        Box->SetRelativeTransform(FTransform(FQuat::Identity, (Min + Max) * .5, Size / 100.));
        UPalmPackPaint::Dress(Box, Dressing.ToString(), Role.ToString());
        UMaterialInterface* Worn = Box->GetMaterial(0);
        UMaterialInterface* Shipped = Cube->GetMaterial(0);
        if (!Worn || (Shipped && Worn->GetBaseMaterial() == Shipped->GetBaseMaterial())) ++Plain;
        Box->RegisterComponent();
        ++PodiumTiles;
    };

    const FIntPoint Side = StreetSide(Settings->Yaw);
    const double Bottom = FMath::Min(GroundLow, FrontGround) - double(FMath::Max(0.f, Settings->PodiumDown));
    const double Rise = PodiumTop - FrontGround;
    Steps = Settings->StepRise > 1.f && Rise > double(Settings->StepRise) ? FMath::Clamp(FMath::CeilToInt32(Rise / double(Settings->StepRise)) - 1, 0, 12) : 0;
    const double Going = FMath::Max(10., double(Settings->StepGoing));
    const double Tile = FMath::Max(100., double(Settings->PodiumTile));

    const bool bAlongY = Side.X != 0;

    const double U0 = FMath::Max(0., double(Settings->StreetInset)), U1 = bAlongY ? Settings->LotMax.X - Settings->LotMin.X : Settings->LotMax.Y - Settings->LotMin.Y;
    const double V0 = bAlongY ? Settings->LotMin.Y : Settings->LotMin.X, V1 = bAlongY ? Settings->LotMax.Y : Settings->LotMax.X;
    auto LayStrip = [&](double Ua, double Ub, double Va, double Vb, double Top, FName Role)
    {

        double A, B;
        if (bAlongY)
        {
            if (Side.X < 0) { A = Settings->LotMin.X + Ua; B = Settings->LotMin.X + Ub; }
            else { A = Settings->LotMax.X - Ub; B = Settings->LotMax.X - Ua; }
            AddBox(FVector(A, Va, Bottom), FVector(B, Vb, Top), Role);
        }
        else
        {
            if (Side.Y < 0) { A = Settings->LotMin.Y + Ua; B = Settings->LotMin.Y + Ub; }
            else { A = Settings->LotMax.Y - Ub; B = Settings->LotMax.Y - Ua; }
            AddBox(FVector(Va, A, Bottom), FVector(Vb, B, Top), Role);
        }
    };
    const int32 CountV = FMath::Max(1, FMath::RoundToInt32((V1 - V0) / Tile));
    const double StepV = (V1 - V0) / CountV;
    for (int32 Step = 0; Step < Steps; ++Step)
        for (int32 Iv = 0; Iv < CountV; ++Iv)
            LayStrip(U0 + Step * Going, U0 + (Step + 1) * Going, V0 + Iv * StepV, V0 + (Iv + 1) * StepV, FrontGround + Rise * double(Step + 1) / double(Steps + 1), Settings->StepRole);
    const double TopU0 = U0 + Steps * Going;
    const int32 CountU = FMath::Max(1, FMath::RoundToInt32((U1 - TopU0) / Tile));
    const double StepU = (U1 - TopU0) / CountU;
    for (int32 Iu = 0; Iu < CountU; ++Iu)
        for (int32 Iv = 0; Iv < CountV; ++Iv)
            LayStrip(TopU0 + Iu * StepU, TopU0 + (Iu + 1) * StepU, V0 + Iv * StepV, V0 + (Iv + 1) * StepV, PodiumTop, Settings->PodiumRole);

    PathSteps = 0;
    FString Paths;
    for (const FPathMeet& Meet : PathMeets)
    {
        const double Over = PodiumTop - Meet.Z;
        const int32 Count = Settings->bPathSteps && Settings->StepRise > 1.f && Over > double(Settings->StepRise) ? FMath::Clamp(FMath::CeilToInt32(Over / double(Settings->StepRise)) - 1, 1, 6) : 0;
        Paths += FString::Printf(TEXT(" side=%d along=(%.0f,%.0f) path_z=%.1f podium_over_it=%.1f steps=%d;"), Meet.Side, Meet.From, Meet.To, Meet.Z, Over, Count);
        const bool bXSide = Meet.Side < 2;
        const bool bLow = Meet.Side % 2 == 0;
        const double Wide = double(FMath::Max(0.f, Settings->PathWiden));
        for (int32 Step = 1; Step <= Count; ++Step)
        {
            const double OutNear = double(Count - Step) * Going, OutFar = double(Count - Step + 1) * Going;
            const double Top = Meet.Z + Over * double(Step) / double(Count + 1);
            const double Edge = bXSide ? (bLow ? Settings->LotMin.X : Settings->LotMax.X) : (bLow ? Settings->LotMin.Y : Settings->LotMax.Y);
            const double C0 = bLow ? Edge - OutFar : Edge + OutNear, C1 = bLow ? Edge - OutNear : Edge + OutFar;
            if (bXSide) AddBox(FVector(C0, Meet.From - Wide, Bottom), FVector(C1, Meet.To + Wide, Top), Settings->StepRole);
            else AddBox(FVector(Meet.From - Wide, C0, Bottom), FVector(Meet.To + Wide, C1, Top), Settings->StepRole);
            ++PathSteps;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT paths that meet the podium's sides: %d, steps laid on them: %d (ini bPathSteps=%d):%s"), PathMeets.Num(), PathSteps, Settings->bPathSteps ? 1 : 0, Paths.IsEmpty() ? TEXT(" none") : *Paths);
    if (Plain > 0)
        UE_LOG(LogTemp, Warning, TEXT("PALM_BEACH_LOT podium: %d of %d tiles got no material from dressing=%s (roles %s, %s): they wear the cube's own grey"),
            Plain, PodiumTiles, *Dressing.ToString(), *Settings->PodiumRole.ToString(), *Settings->StepRole.ToString());
}

void UPalmMapBeachLot::WriteBlockSettings()
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    UPalmHotelBlockSettings* Block = GetMutableDefault<UPalmHotelBlockSettings>();
    if (!GWas.bSaved)
    {
        GWas.Origin = Block->Origin;
        GWas.WarmAt = Block->WarmAt;
        GWas.Yaw = Block->Yaw;
        GWas.bFloorOnGround = Block->bFloorOnGround;
        GWas.bClearLot = Block->bClearLot;
        GWas.LotMin = Block->LotMin;
        GWas.LotMax = Block->LotMax;
        GWas.Roadways = Block->Roadways;
        GWas.bSaved = true;
    }
    const bool bOnPodium = Podium != nullptr;
    Block->Origin = FVector(Settings->Origin.X, Settings->Origin.Y, bOnPodium ? PodiumTop + double(Settings->FloorOver) : Settings->Origin.Z);
    Block->Yaw = Settings->Yaw;
    Block->bFloorOnGround = bOnPodium ? false : Settings->bFloorOnGround;
    Block->bClearLot = false;
    Block->LotMin = Settings->LotMin;
    Block->LotMax = Settings->LotMax;
    Block->Roadways = Settings->Roadways;
    Block->WarmAt = Settings->WarmAt;
}

void UPalmMapBeachLot::Lay(UWorld& World, const TCHAR* Why)
{
    if (bLaid) return;
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    const double Start = FPlatformTime::Seconds();
    ++Passes;
    HideActors(World);
    HideInstances(World);

    if (Settings->bGrassOut)
    {
        const double Margin = double(Settings->GrassMargin);
        ALandscapeProxy::AddExclusionBox(FWeakObjectPtr(this), FBox(FVector(Settings->LotMin.X - Margin, Settings->LotMin.Y - Margin, -5000.), FVector(Settings->LotMax.X + Margin, Settings->LotMax.Y + Margin, 5000.)));
        bGrassBox = true;
    }
    ReadGround(World);
    if (Settings->bPodium) LayPodium(World);
    WriteBlockSettings();
    bLaid = true;
    LaidAt = FPlatformTime::Seconds();
    LastLook = LaidAt;
    LevelsAtLay = World.GetNumLevels();
    LayMs = (LaidAt - Start) * 1000.;
    FString Kinds;
    GoneKinds.ValueSort([](const int32 A, const int32 B) { return A > B; });
    int32 Listed = 0;
    for (const TPair<FString, int32>& Kind : GoneKinds)
    {
        if (Listed++ >= 24) break;
        Kinds += FString::Printf(TEXT(" %s=%d"), *Kind.Key, Kind.Value);
    }
    const UPalmHotelBlockSettings* Block = GetDefault<UPalmHotelBlockSettings>();
    UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT laid why=%s waited_s=%.2f ticks=%d levels=%d lay_ms=%.1f hidden_actors=%d hidden_lights=%d hidden_decals=%d removed_instances=%d of_groups=%d ground_points=%d ground_low=%.1f ground_mid=%.1f ground_high=%.1f front_ground=%.1f not_landscape=%d grass_box=%d podium=%d podium_top=%.1f tiles=%d steps=%d block_origin=(%.0f,%.0f,%.1f) yaw=%.0f lot_x=(%.0f,%.0f) lot_y=(%.0f,%.0f) roadways=%d"),
        Why, LaidAt - Began, Ticks, LevelsAtLay, LayMs, HiddenActors, HiddenLights, HiddenDecals, RemovedInstances, InstanceGroups, GroundPoints, GroundLow, GroundMid, GroundHigh, FrontGround,
        GroundOther, bGrassBox ? 1 : 0, Podium ? 1 : 0, PodiumTop, PodiumTiles, Steps, Block->Origin.X, Block->Origin.Y, Block->Origin.Z, Block->Yaw, Block->LotMin.X, Block->LotMax.X, Block->LotMin.Y, Block->LotMax.Y, Block->Roadways.Num());
    UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT gone:%s"), Kinds.IsEmpty() ? TEXT(" nothing") : *Kinds);

    UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT kept: actors=%d lights=%d by %d keep points within %.0f cm:%s"), KeptActors, KeptLights, Settings->Keep.Num(), Settings->KeepRadius, KeptNames.IsEmpty() ? TEXT(" nothing") : *KeptNames);

    if (GroundOther > 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT ground: %d of the looks straight down met something that is not the landscape: %s"), GroundOther, *GroundOtherNames);

    if (UPalmPackBlock* BlockStage = World.GetSubsystem<UPalmPackBlock>()) BlockStage->Apply();
    TendCards(World);
}

void UPalmMapBeachLot::TendCards(UWorld& World)
{
    const UPalmMapBeachLotSettings* Settings = GetDefault<UPalmMapBeachLotSettings>();
    const float Asked = CVarBeachLotCardGlow.GetValueOnGameThread();
    float Want = FMath::Max(0.f, Asked >= 0.f ? Asked : Settings->CardGlow);
    if (PalmMap::Of(&World).bLightRig) Want = 1.f;

    static IConsoleVariable* LightWay = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Map.LightWay"));
    if (LightWay && LightWay->GetInt() == 2) Want = 1.f;

    if (UPalmMapStage::NightShown(&World)) Want = FMath::Max(0.f, Settings->CardGlowNight);
    if (Asked >= 0.f) Want = Asked;
    if (bLaid && FMath::IsNearlyEqual(Want, LastWant, 1.e-6f) && Ticks % 60 != 0) return;
    LastWant = Want;

    if (Want == 1.f && Cards.Num() == 0) return;
    static const FName GlowName(TEXT("Glow"));
    const UStaticMesh* Plane = FindObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    if (!Plane) return;
    TArray<AActor*> Holders;
    Blocks.Find(World, Holders);
    int32 Changed = 0;
    for (AActor* Holder : Holders)
    {
        if (!Holder) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(Holder);
        for (UStaticMeshComponent* Part : Parts)
        {
            if (!Part || Part->GetStaticMesh() != Plane) continue;
            UMaterialInstanceDynamic* Worn = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
            if (!Worn) continue;
            FCardGlow& Row = Cards.FindOrAdd(Worn);
            if (!Row.bRead)
            {
                FLinearColor Value;
                if (!Worn->GetVectorParameterValue(FHashedMaterialParameterInfo(GlowName), Value)) continue;
                Row.Was = Value;
                Row.Applied = 1.f;
                Row.bRead = true;
            }
            if (FMath::IsNearlyEqual(Row.Applied, Want, 1.e-6f)) continue;
            Worn->SetVectorParameterValue(GlowName, FLinearColor(Row.Was.R * Want, Row.Was.G * Want, Row.Was.B * Want, Row.Was.A));
            Row.Applied = Want;
            ++Changed;
        }
    }
    if (Changed > 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_BEACH_LOT cards glow_share=%.4f materials_changed=%d materials_known=%d (the block's lit room cards are made for our night; this map is lit by its own light: ini CardGlow, palm.BeachLot.CardGlow)"),
            Want, Changed, Cards.Num());
}

FString UPalmMapBeachLot::Status(const UObject* WorldContext)
{
    const UWorld* World = LotWorld(WorldContext);
    const UPalmMapBeachLot* Stage = World ? World->GetSubsystem<UPalmMapBeachLot>() : nullptr;
    if (!Stage) return TEXT("no stage");
    return FString::Printf(TEXT("own_lot=%d ready=%d laid=%d waited_s=%.2f hidden_actors=%d hidden_lights=%d hidden_decals=%d removed_instances=%d of_groups=%d ground_points=%d ground_low=%.1f ground_mid=%.1f ground_high=%.1f front_ground=%.1f not_landscape=%d podium=%d podium_top=%.1f tiles=%d steps=%d lay_ms=%.1f"),
        Stage->bOwnLot ? 1 : 0, Ready(World) ? 1 : 0, Stage->bLaid ? 1 : 0, Stage->LaidAt < 0. ? 0. : Stage->LaidAt - Stage->Began, Stage->HiddenActors, Stage->HiddenLights, Stage->HiddenDecals,
        Stage->RemovedInstances, Stage->InstanceGroups, Stage->GroundPoints, Stage->GroundLow, Stage->GroundMid, Stage->GroundHigh, Stage->FrontGround, Stage->GroundOther,
        Stage->Podium ? 1 : 0, Stage->PodiumTop, Stage->PodiumTiles, Stage->Steps, Stage->LayMs);
}
