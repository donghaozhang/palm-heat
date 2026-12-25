#include "PalmMapBeachEdges.h"

#include "PalmMap.h"

#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{

struct FEdgeRun
{
    int32 Way, Kind;

    double X0, Y0, X1, Y1, Z;
    int32 Side;
};
struct FEdgeSea
{
    double Z, Wade, Chest, Swim, Out, Float;

};

struct FEdgeLid
{
    double X0, Y0, X1, Y1, Z;
};

struct FEdgePool
{
    int32 Pool;
    double X0, Y0, X1, Y1, WaterZ;
};
#define PALM_EDGE_POOL(Pool, X0, Y0, X1, Y1, WaterZ)

#define PALM_EDGE_RUN(Way, Kind, X0, Y0, X1, Y1, Z, Side) {Way, Kind, X0, Y0, X1, Y1, Z, Side},
#define PALM_EDGE_SEA(Z, Wade, Chest, Swim, Out, Float)
#define PALM_EDGE_LID(X0, Y0, X1, Y1, Z)
const FEdgeRun GRuns[] = {
#include "PalmMapBeach_Edges.inl"
    {0, 0, 0., 0., 0., 0., 0., 0}};
#undef PALM_EDGE_RUN
#undef PALM_EDGE_SEA
#undef PALM_EDGE_LID
#define PALM_EDGE_RUN(Way, Kind, X0, Y0, X1, Y1, Z, Side)
#define PALM_EDGE_SEA(Z, Wade, Chest, Swim, Out, Float) {Z, Wade, Chest, Swim, Out, Float},
#define PALM_EDGE_LID(X0, Y0, X1, Y1, Z)
const FEdgeSea GSeas[] = {
#include "PalmMapBeach_Edges.inl"
    {-500., 35., 125., 76., 12000., 16.}};
#undef PALM_EDGE_RUN
#undef PALM_EDGE_SEA
#undef PALM_EDGE_LID
#define PALM_EDGE_RUN(Way, Kind, X0, Y0, X1, Y1, Z, Side)
#define PALM_EDGE_SEA(Z, Wade, Chest, Swim, Out, Float)
#define PALM_EDGE_LID(X0, Y0, X1, Y1, Z) {X0, Y0, X1, Y1, Z},
const FEdgeLid GLids[] = {
#include "PalmMapBeach_Edges.inl"
    {0., 0., 0., 0., 0.}};
#undef PALM_EDGE_RUN
#undef PALM_EDGE_SEA
#undef PALM_EDGE_LID

#undef PALM_EDGE_POOL
#define PALM_EDGE_RUN(Way, Kind, X0, Y0, X1, Y1, Z, Side)
#define PALM_EDGE_SEA(Z, Wade, Chest, Swim, Out, Float)
#define PALM_EDGE_LID(X0, Y0, X1, Y1, Z)
#define PALM_EDGE_POOL(Pool, X0, Y0, X1, Y1, WaterZ) {Pool, X0, Y0, X1, Y1, WaterZ},
const FEdgePool GPools[] = {
#include "PalmMapBeach_Edges.inl"
    {0, 0., 0., 0., 0., 0.}};
#undef PALM_EDGE_RUN
#undef PALM_EDGE_SEA
#undef PALM_EDGE_LID
#undef PALM_EDGE_POOL
const int32 PoolCountOfTable = UE_ARRAY_COUNT(GPools) - 1;

const int32 RunCount = UE_ARRAY_COUNT(GRuns) - 1;
const int32 LidCountOfTable = UE_ARRAY_COUNT(GLids) - 1;
const FEdgeSea& GSea = GSeas[0];

const TCHAR* WallPath = TEXT("/Game/CityBeachStrip/Meshes/Landscaping/SM_Wall01_6m.SM_Wall01_6m");
const double WallLength = 600., WallHeight = 200.;

const TCHAR* HedgePath = TEXT("/Game/CityBeachStrip/Meshes/Foliage/Bushes/Hedge/SM_Hedge02_4m.SM_Hedge02_4m");
const double HedgeLength = 480.;
const TCHAR* SeaPlanePath = TEXT("/Engine/BasicShapes/Plane.Plane");

const double Sink = 6.;
const double HedgeBefore = 105.;
const double BoxBehind = 55.;
const double BoxHalfThick = 25., BoxUp = 1200.;

const double RoadZ0 = -30., RoadZ1 = -8.;
const double SeaWallMax = 6000.;
const double ShoreStep = 2000., ShoreX0 = 12000., ShoreX1 = 80000.;
const double WaterLineOff = 50.;

const double StandBand = 4.;
const double SwimLineBand = 300.;
const double FootDeep = 240.;
const double LidThick = 40.;

TAutoConsoleVariable<int32> CVarEdges(TEXT("palm.Map.Edges"), -1,
    TEXT("The closed ends of a map that has a table of them: -1 the map record's own, 0 open as the map was made, 1 closed. Read when the map has arrived (start switch -PalmEdges=)."));
TAutoConsoleVariable<int32> CVarSea(TEXT("palm.Map.Sea"), -1,
    TEXT("A map's own sea rule (the sea plane is no floor): -1 the map record's own (= 2), 0 off (the plane is a floor, as build 47), 1 he wades and then swims by the old rule, 2 he wades and is turned back by a soft stop where he would swim. Followed while playing (start switch -PalmSea=)."));
TAutoConsoleVariable<int32> CVarWord(TEXT("palm.Map.CoverWord"), -1,
    TEXT("The line over the black picture and his dead keys under it: -1 the map record's own, 0 off, 1 on (start switch -PalmCoverWord=)."));

TAutoConsoleVariable<int32> CVarPitRings(TEXT("palm.Map.Edges.PitRings"), 0,
    TEXT("The garden wall round a pit of the pack that is a trap (the table's rows of kind 4: the hotel's pool on the cross street 165 m from the start): 0 not laid (THE DEFAULT: the pit is open as the pack made it), 1 laid as a PARAPET, its top 110 cm over the rim (the wall piece stands 90 cm deep in the pool's coping, so that the pool is still seen over it; his jump is 96 cm), 2 laid at its full 2 m (the pool is hidden behind it). The unseen box behind it is the same for 1 and 2. Read when the map has arrived (start switch -PalmPitRings=). Only on a map whose record closes its ends."));

const double PitWallTop = 110.;

TAutoConsoleVariable<float> CVarPoolFloor(TEXT("palm.Map.Edges.PoolFloor"), 60.f,

    TEXT("THE POOLS ARE WADED AS THE SEA IS: an unseen floor this many cm under the drawn water of every pool the table lists (rows PALM_EDGE_POOL: the two hotel pools and the resort pools 9 to 12; their water is no floor: he fell 119 to 250 cm to the basin's bottom and could not leave). He stands knee-deep, his pace held by the depth as at the sea, and leaves by one jump; a car that drives in stands on it. 0 = no floor: the pools as build 50 has them. Taken from 0 to 60. Followed while playing (start switch -PalmPoolFloor=). Only on a map whose record closes its ends."));
const double PoolFloorThick = 40.;
const double PoolFloorMax = 60.;

TAutoConsoleVariable<int32> CVarShow(TEXT("palm.Map.EdgesShow"), 0,
    TEXT("1: the blocking boxes behind the walls are drawn as red frames (for a still). Read when the map has arrived (start switch -PalmEdgesShow=)."));

bool On(const TAutoConsoleVariable<int32>& Var, bool bRecord)
{
    const int32 V = Var.GetValueOnGameThread();
    return V < 0 ? bRecord : V != 0;
}

int32 SeaMode(bool bRecord)
{
    const int32 V = CVarSea.GetValueOnGameThread();
    return V < 0 ? (bRecord ? 2 : 0) : FMath::Clamp(V, 0, 2);
}

double WadePace(double Depth)
{

    if (Depth <= 2.) return 0.;
    if (Depth <= 45.) return FMath::GetMappedRangeValueClamped(FVector2D(2., 45.), FVector2D(700., 330.), Depth);
    if (Depth <= 90.) return FMath::GetMappedRangeValueClamped(FVector2D(45., 90.), FVector2D(330., 190.), Depth);
    return FMath::GetMappedRangeValueClamped(FVector2D(90., 125.), FVector2D(190., 140.), Depth);
}
double GLastSplash = -100.;
}

bool UPalmMapBeachEdges::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachEdges::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachEdges, STATGROUP_Tickables);
}

void UPalmMapBeachEdges::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const FPalmMapRecord& Map = PalmMap::Of(&InWorld);
    if (!Map.bEdges && !Map.bBeachSea && !Map.bCoverWord) return;
    int32 V = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmEdges="), V)) CVarEdges->Set(V, ECVF_SetByCode);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmSea="), V)) CVarSea->Set(V, ECVF_SetByCode);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmCoverWord="), V)) CVarWord->Set(V, ECVF_SetByCode);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmEdgesShow="), V)) CVarShow->Set(V, ECVF_SetByCode);

    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmPitRings="), V)) CVarPitRings->Set(V, ECVF_SetByCode);

    if (float Floor = 0.f; FParse::Value(FCommandLine::Get(), TEXT("-PalmPoolFloor="), Floor)) CVarPoolFloor->Set(Floor, ECVF_SetByCode);

    bEdges = On(CVarEdges, Map.bEdges);
    bSea = SeaMode(Map.bBeachSea) != 0;
    bWord = On(CVarWord, Map.bCoverWord);
    Began = FPlatformTime::Seconds();
    bBegun = true;
    NorthY = -1.e9;
    SouthY = 1.e9;
    for (int32 I = 0; I < RunCount; ++I)
    {
        if (GRuns[I].Kind != 3) continue;

        if (GRuns[I].Y0 < 0.) NorthY = FMath::Max(NorthY, GRuns[I].Y0);
        else SouthY = FMath::Min(SouthY, GRuns[I].Y0);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_EDGES start map=%s edges=%d sea=%d word=%d (record %d %d %d) table_runs=%d sea_z=%.0f wade_cm=%.0f chest_cm=%.0f swim_cm=%.0f out_cm=%.0f float_cm=%.0f north_y=%.0f south_y=%.0f"),
        *InWorld.GetMapName(), bEdges ? 1 : 0, bSea ? 1 : 0, bWord ? 1 : 0, Map.bEdges ? 1 : 0, Map.bBeachSea ? 1 : 0, Map.bCoverWord ? 1 : 0, RunCount,
        GSea.Z, GSea.Wade, GSea.Chest, GSea.Swim, GSea.Out, GSea.Float, NorthY, SouthY);
}

void UPalmMapBeachEdges::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World) return;
    ++Ticks;
    const float Cover = UPalmMapStage::Cover(World);
    if (!bStartOver)
    {
        if (Cover >= 1.f) bCoverSeen = true;

        if ((bCoverSeen && Cover < 1.f) || (!bCoverSeen && Ticks > 30))
        {
            bStartOver = true;
        }
        else if (bWord && bCoverSeen) HoldKeys(*World, true);
    }
    // The last thousandth of the cover stays up until the frames flow. Whoever has a key down would walk off in there before he sees where he is.
    if (bStartOver && Cover < .998f) HoldKeys(*World, false);

    const bool bRisesAgain = bStartOver && WordNow == 1 && Cover > LastCover + .001f;
    LastCover = Cover;
    const int32 Word = Cover <= 0.f ? 0 : bRisesAgain ? 2 : WordNow != 0 ? WordNow : bStartOver ? 2 : 1;
    if (Word != WordNow)
    {
        WordNow = Word;
        if (bWord) UE_LOG(LogTemp, Display, TEXT("PALM_EDGES word=%s cover=%.2f seconds=%.2f"),
            Word == 1 ? TEXT("loading") : Word == 2 ? TEXT("light") : TEXT("none"), Cover, FPlatformTime::Seconds() - Began);
    }
    if (bStartOver && !bBuilt) Build(*World);
    if (bBuilt)
    {
        const int32 Mode = SeaMode(PalmMap::Of(World).bBeachSea);
        if ((Mode != 0) != bSeaOn) SetSea(Mode != 0);
        if (Mode != SeaModeNow)
        {
            SeaModeNow = Mode;
            UE_LOG(LogTemp, Display, TEXT("PALM_EDGES sea mode=%d (0 the plane is a floor, 1 he wades and swims, 2 he wades and is turned back where he would swim)"), Mode);
        }

        const bool bShow = CVarShow.GetValueOnGameThread() != 0;
        if (bShow != bShown)
        {
            bShown = bShow;
            FlushPersistentDebugLines(World);
            if (bShow)
                for (const FBlock& B : Blocks)
                    DrawDebugBox(World, B.At, B.Extent, FRotator(0., B.Yaw, 0.).Quaternion(), FColor(255, 60, 60), true, -1.f, 0, 8.f);
            UE_LOG(LogTemp, Display, TEXT("PALM_EDGES show=%d boxes=%d"), bShow ? 1 : 0, Blocks.Num());
        }

        if (bEdges && FMath::Clamp(double(CVarPoolFloor.GetValueOnGameThread()), 0., PoolFloorMax) != PoolDepthNow) LayPools(*World);

    }
}

void UPalmMapBeachEdges::LayPools(UWorld& World)
{
    const double Depth = FMath::Clamp(double(CVarPoolFloor.GetValueOnGameThread()), 0., PoolFloorMax);
    const double Was = PoolDepthNow;
    PoolDepthNow = Depth;
    int32 Removed = 0;
    for (const TWeakObjectPtr<UPrimitiveComponent>& Old : PoolFloors)
        if (UPrimitiveComponent* Component = Old.Get())
        {
            if (Holder) Holder->RemoveInstanceComponent(Component);
            Component->DestroyComponent();
            ++Removed;
        }
    PoolFloors.Reset();
    USceneComponent* Root = Holder ? Holder->GetRootComponent() : nullptr;
    if (bEdges && Root && Depth > 0.)
        for (int32 I = 0; I < PoolCountOfTable; ++I)
        {
            const FEdgePool& Pool = GPools[I];
            const FVector2D C(.5 * (Pool.X0 + Pool.X1), .5 * (Pool.Y0 + Pool.Y1)), E(.5 * (Pool.X1 - Pool.X0), .5 * (Pool.Y1 - Pool.Y0));
            if (E.X < 5. || E.Y < 5.) continue;
            const double Top = Pool.WaterZ - Depth;

            double Bottom = 0.;
            FHitResult Hit;
            const bool bBottom = World.LineTraceSingleByObjectType(Hit, FVector(C.X, C.Y, Pool.WaterZ + 5.), FVector(C.X, C.Y, Pool.WaterZ - 600.),
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmEdgesPool), false, Holder));
            if (bBottom) Bottom = Hit.ImpactPoint.Z;
            UBoxComponent* Box = NewObject<UBoxComponent>(Holder);
            Box->SetMobility(EComponentMobility::Static);
            Box->SetBoxExtent(FVector(E.X, E.Y, .5 * PoolFloorThick), false);
            Box->SetRelativeLocationAndRotation(FVector(C.X, C.Y, Top - .5 * PoolFloorThick), FRotator::ZeroRotator);
            Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Box->SetCollisionObjectType(ECC_WorldStatic);
            Box->SetCollisionResponseToAllChannels(ECR_Block);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            Box->SetupAttachment(Root);
            Box->RegisterComponent();
            Holder->AddInstanceComponent(Box);
            PoolFloors.Add(Box);
            UE_LOG(LogTemp, Display, TEXT("PALM_EDGES pool=%d box=(%.0f,%.0f)-(%.0f,%.0f) water_z=%.0f floor_top_z=%.1f under_the_water_cm=%.0f basin_bottom_z_at_the_middle=%.1f found=%d (an unseen floor under a pool's drawn water: he wades)"),
                Pool.Pool, Pool.X0, Pool.Y0, Pool.X1, Pool.Y1, Pool.WaterZ, Top, Depth, Bottom, bBottom ? 1 : 0);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_EDGES pools table_rows=%d floors=%d depth_cm=%.0f was_cm=%.0f removed=%d edges=%d (palm.Map.Edges.PoolFloor: 0 = no floor, the pools as build 50 has them; made in the running game, no file is changed)"),
        PoolCountOfTable, PoolFloors.Num(), Depth, Was, Removed, bEdges ? 1 : 0);
}

void UPalmMapBeachEdges::HoldKeys(UWorld& World, bool bHold)
{
    APlayerController* PC = World.GetFirstPlayerController();
    if (bHold)
    {
        if (bKeysHeld || !PC) return;
        ACharacter* Hero = Cast<ACharacter>(PC->GetPawn());
        if (!Hero) return;

        Hero->DisableInput(PC);
        KeysHeldPawn = Hero;
        bKeysHeld = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_EDGES keys held=1 pawn=%s seconds=%.2f (his own keys are dead until the picture is freed; pause stays)"), *Hero->GetName(), FPlatformTime::Seconds() - Began);
        return;
    }
    if (!bKeysHeld) return;
    bKeysHeld = false;
    if (APawn* Pawn = KeysHeldPawn.Get())
    {
        Pawn->EnableInput(PC);

        int32 Replayed = 0;
        if (PC && Pawn->InputComponent)
            for (const FKey& Key : {EKeys::LeftShift, EKeys::LeftAlt})
            {
                if (!PC->IsInputKeyDown(Key)) continue;
                for (const FInputKeyBinding& Binding : Pawn->InputComponent->KeyBindings)
                    if (Binding.KeyEvent == IE_Pressed && Binding.Chord.Key == Key && Binding.KeyDelegate.IsBound())
                    {
                        Binding.KeyDelegate.Execute(Key);
                        ++Replayed;
                        break;
                    }
            }
        UE_LOG(LogTemp, Display, TEXT("PALM_EDGES keys held=0 pawn=%s seconds=%.2f pace_keys_down_taken=%d"), *Pawn->GetName(), FPlatformTime::Seconds() - Began, Replayed);
    }
    KeysHeldPawn.Reset();
}

bool UPalmMapBeachEdges::BedAt(const UWorld& World, double X, double Y, double FromZ, double& OutZ, const AActor* Ignore) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmEdgesBed), false, Ignore);
    if (Holder) Query.AddIgnoredActor(Holder);
    for (const TWeakObjectPtr<UPrimitiveComponent>& Plane : SeaPlanes)
        if (const UPrimitiveComponent* Component = Plane.Get()) Query.AddIgnoredComponent(Component);
    FHitResult Hit;
    if (!World.LineTraceSingleByObjectType(Hit, FVector(X, Y, FromZ), FVector(X, Y, GSea.Z - 6000.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return false;
    OutZ = Hit.ImpactPoint.Z;
    return true;
}

double UPalmMapBeachEdges::LineX(const TArray<float>& Line, double Y) const
{
    if (Line.Num() == 0) return ShoreX1;
    if (Line.Num() == 1) return Line[0];
    const double F = FMath::Clamp((Y - ShoreY0) / ShoreStep, 0., double(Line.Num() - 1));
    const int32 I = FMath::Min(int32(F), Line.Num() - 2);
    return FMath::Lerp(double(Line[I]), double(Line[I + 1]), F - I);
}

double UPalmMapBeachEdges::ShoreX(double Y) const
{
    return LineX(Shore, Y);
}

void UPalmMapBeachEdges::ReadShore(UWorld& World)
{
    const double Y0 = NorthY > -1.e8 ? NorthY - ShoreStep : -52000., Y1 = SouthY < 1.e8 ? SouthY + ShoreStep : 52000.;
    ShoreY0 = Y0;
    Shore.Reset();
    SwimLine.Reset();
    int32 Rows = 0, Found = 0;
    for (double Y = Y0; Y <= Y1 + 1.; Y += ShoreStep)
    {
        double Dry = ShoreX0, Wet = -1.;
        for (double X = ShoreX0; X <= ShoreX1; X += 500.)
        {
            double Z = 0.;
            const bool bGround = BedAt(World, X, Y, 600., Z);
            if (bGround && Z < GSea.Z - 1.) { Wet = X; break; }
            if (bGround) Dry = X;
        }
        double At = ShoreX1;
        if (Wet > 0.)
        {
            for (int32 Step = 0; Step < 9; ++Step)
            {
                const double Mid = .5 * (Dry + Wet);
                double Z = 0.;
                if (BedAt(World, Mid, Y, 600., Z) && Z < GSea.Z - 1.) Wet = Mid; else Dry = Mid;
            }
            At = .5 * (Dry + Wet);
            ++Found;
        }
        Shore.Add(float(At));

        double SwimAt = At + 8000.;
        for (double X = At; X <= At + 8000.; X += 100.)
        {
            double Z = 0.;
            if (!BedAt(World, X, Y, 600., Z) || GSea.Z - Z >= GSea.Swim) { SwimAt = X; break; }
        }
        SwimLine.Add(float(SwimAt));
        ++Rows;

        double D[6];
        const double Offsets[6] = {500., 1000., 2000., 5000., 10000., 20000.};
        for (int32 K = 0; K < 6; ++K)
        {
            double Z = 0.;
            D[K] = BedAt(World, At + Offsets[K], Y, 600., Z) ? GSea.Z - Z : -1.;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_EDGES shore y=%.0f x=%.0f found=%d swim_x=%.0f depth_cm at +5m=%.0f +10m=%.0f +20m=%.0f +50m=%.0f +100m=%.0f +200m=%.0f"),
            Y, At, Wet > 0. ? 1 : 0, SwimAt, D[0], D[1], D[2], D[3], D[4], D[5]);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_EDGES shore rows=%d found=%d y0=%.0f step=%.0f"), Rows, Found, Y0, ShoreStep);
}

void UPalmMapBeachEdges::SetSea(bool bOn)
{
    int32 Set = 0;
    for (const TWeakObjectPtr<UPrimitiveComponent>& Plane : SeaPlanes)
        if (UPrimitiveComponent* Component = Plane.Get())
        {

            Component->SetCollisionResponseToChannel(ECC_Pawn, bOn ? ECR_Ignore : ECR_Block);
            ++Set;
        }
    bSeaOn = bOn;
    UE_LOG(LogTemp, Display, TEXT("PALM_EDGES sea rule=%d planes=%d (a pawn %s the sea's planes; nothing of the pack is saved)"), bOn ? 1 : 0, Set, bOn ? TEXT("passes") : TEXT("stands on"));
}

void UPalmMapBeachEdges::Build(UWorld& World)
{
    bBuilt = true;
    const double T0 = FPlatformTime::Seconds();

    for (TActorIterator<AStaticMeshActor> It(&World); It; ++It)
    {
        UStaticMeshComponent* Component = It->GetStaticMeshComponent();
        if (!Component || !Component->GetStaticMesh()) continue;
        if (Component->GetStaticMesh()->GetPathName() != SeaPlanePath || FMath::Abs(Component->GetComponentLocation().Z - GSea.Z) > 5.) continue;
        SeaPlanes.Add(Component);
    }
    ReadShore(World);

    TArray<FTransform> WallAt, HedgeAt;
    TArray<FBlock>& Boxes = Blocks;

    const int32 PitRings = FMath::Clamp(CVarPitRings.GetValueOnGameThread(), 0, 2);
    const bool bPitRings = PitRings != 0;
    int32 RingStretches = 0, RingPieces = 0, RingFound = 0, RingKept = 0;
    double RingMetres = 0., RingLow = 1.e9, RingHigh = -1.e9;

    if (bEdges)
    {
        for (int32 I = 0; I < RunCount; ++I)
        {
            const FEdgeRun& Run = GRuns[I];

            if (Run.Kind == 4 && !bPitRings) continue;
            const int32 Traced0 = Traced, Kept0 = Kept;

            const FVector2D A(Run.X0, Run.Y0);
            FVector2D B(Run.X1, Run.Y1);
            double Length = (B - A).Size();
            if (Length < 50.) continue;
            const FVector2D Dir = (B - A) / Length;
            const FVector2D In = FVector2D(-Dir.Y, Dir.X) * double(Run.Side);
            const double WallYaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.X, -Dir.Y));
            const double AlongYaw = FMath::RadiansToDegrees(FMath::Atan2(Dir.Y, Dir.X));

            double Guess = Run.Kind == 3 ? 0. : Run.Z;

            const auto Ground = [this, &World, &Run, &Guess](const FVector2D& P, double& OutFoot) -> double
            {
                FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmEdgesGround), false);
                for (const TWeakObjectPtr<UPrimitiveComponent>& Plane : SeaPlanes)
                    if (const UPrimitiveComponent* Component = Plane.Get()) Query.AddIgnoredComponent(Component);
                const double Up = Run.Kind == 3 ? 250. : 60., Down = Run.Kind == 3 ? 900. : 80.;
                FHitResult Hit;
                if (World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, Guess + Up), FVector(P.X, P.Y, Guess - Down), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
                {
                    ++Traced;
                    if (Run.Kind == 3) Guess = Hit.ImpactPoint.Z;
                    OutFoot = Hit.ImpactPoint.Z;
                    return Hit.ImpactPoint.Z;
                }
                ++Kept;
                OutFoot = Guess;
                if (Run.Kind != 3 && World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, Guess - Down), FVector(P.X, P.Y, Guess - FootDeep), FCollisionObjectQueryParams(ECC_WorldStatic), Query))
                {
                    ++FootsDeep;
                    OutFoot = Hit.ImpactPoint.Z;
                }
                return Guess;
            };

            double SeaPart = 0.;
            if (Run.Kind == 3)
            {
                double Z = 0.;
                while (SeaPart < SeaWallMax)
                {
                    const FVector2D End = B + Dir * (SeaPart + WallLength);
                    const bool bBed = BedAt(World, End.X, End.Y, 600., Z);
                    SeaPart += WallLength;
                    if (!bBed || GSea.Z - Z >= GSea.Chest) break;
                }
                B += Dir * SeaPart;
                Length += SeaPart;
                SeaMetres += SeaPart / 100.;
            }
            const int32 Pieces = FMath::Max(1, FMath::RoundToInt32(Length / WallLength));
            const double Piece = Length / Pieces;
            struct FLaid { FVector2D Mid; double GroundMid; };
            TArray<FLaid> Laid;
            double RunLow = 1.e9, RunHigh = -1.e9;
            for (int32 K = 0; K < Pieces; ++K)
            {
                const FVector2D P0 = A + Dir * (Piece * K), P1 = P0 + Dir * Piece, Mid = (P0 + P1) * .5;
                double F0 = 0., FM = 0., F1 = 0.;
                const double Z0 = Ground(P0 + Dir * 15., F0), ZM = Ground(Mid, FM), Z1 = Ground(P1 - Dir * 15., F1);
                const double Low = FMath::Min3(F0, FM, F1), High = FMath::Max3(Z0, ZM, Z1);

                const double ScaleZ = FMath::Clamp((High + WallHeight - (Low - Sink)) / WallHeight, 1., 2.2);

                if (Run.Kind == 4 && PitRings == 1)
                    WallAt.Add(FTransform(FRotator(0., WallYaw, 0.), FVector(P0.X, P0.Y, High + PitWallTop - WallHeight), FVector(1., Piece / WallLength, 1.)));
                else

                WallAt.Add(FTransform(FRotator(0., WallYaw, 0.), FVector(P0.X, P0.Y, Low - Sink), FVector(1., Piece / WallLength, ScaleZ)));
                Laid.Add({Mid, ZM});
                RunLow = FMath::Min(RunLow, Low);
                RunHigh = FMath::Max(RunHigh, High);
            }
            WallMetres += Length / 100.;

            if (Run.Kind == 2)
                for (const FLaid& L : Laid)
                {
                    if (L.GroundMid < RoadZ0 || L.GroundMid > RoadZ1) continue;
                    const FVector2D H = L.Mid + In * HedgeBefore;
                    HedgeAt.Add(FTransform(FRotator(0., AlongYaw, 0.), FVector(H.X, H.Y, L.GroundMid), FVector(Piece / HedgeLength, 1., 1.)));
                }
            const FVector2D Mid = (A + B) * .5 - In * BoxBehind;

            const double BoxOver = Run.Kind == 4 ? 0. : 80.;
            if (Run.Kind == 4)
            {
                ++RingStretches;
                RingPieces += Pieces;
                RingMetres += Length / 100.;
                RingFound += Traced - Traced0;
                RingKept += Kept - Kept0;
                RingLow = FMath::Min(RingLow, RunLow);
                RingHigh = FMath::Max(RingHigh, RunHigh);
            }
            Boxes.Add({FVector(Mid.X, Mid.Y, .5 * (RunLow + RunHigh + BoxUp)), FVector(.5 * Length + BoxOver, BoxHalfThick, .5 * (RunHigh - RunLow + BoxUp) + 60.), AlongYaw, Run.Way});

        }
    }

    UStaticMesh* WallMesh = WallAt.Num() > 0 ? LoadObject<UStaticMesh>(nullptr, WallPath) : nullptr;
    UStaticMesh* HedgeMesh = HedgeAt.Num() > 0 ? LoadObject<UStaticMesh>(nullptr, HedgePath) : nullptr;
    if (WallAt.Num() > 0 || Boxes.Num() > 0 || (bEdges && LidCountOfTable > 0))
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Holder = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    }
    if (Holder)
    {
        USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("PalmEdgesRoot"));
        Root->SetMobility(EComponentMobility::Static);
        Holder->SetRootComponent(Root);
        Root->RegisterComponent();
        const auto Row = [this, Root](UStaticMesh* Mesh, const TArray<FTransform>& At, const TCHAR* Name) -> int32
        {
            if (!Mesh || At.Num() == 0) return 0;
            UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Holder, Name);
            Instances->SetMobility(EComponentMobility::Static);
            Instances->SetStaticMesh(Mesh);
            Instances->SetCollisionProfileName(TEXT("BlockAll"));
            Instances->SetCanEverAffectNavigation(false);
            Instances->SetupAttachment(Root);
            Instances->AddInstances(At, false, false);
            Instances->RegisterComponent();
            Holder->AddInstanceComponent(Instances);
            return At.Num();
        };
        WallCount = Row(WallMesh, WallAt, TEXT("PalmEdgeWalls"));
        HedgeCount = Row(HedgeMesh, HedgeAt, TEXT("PalmEdgeHedges"));
        for (const FBlock& B : Boxes)
        {
            UBoxComponent* Box = NewObject<UBoxComponent>(Holder);
            Box->SetMobility(EComponentMobility::Static);
            Box->SetBoxExtent(B.Extent, false);
            Box->SetRelativeLocationAndRotation(B.At, FRotator(0., B.Yaw, 0.));

            Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            Box->SetCollisionObjectType(ECC_WorldDynamic);
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
            Box->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
            Box->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
            Box->SetGenerateOverlapEvents(false);
            Box->SetCanEverAffectNavigation(false);
            Box->SetupAttachment(Root);
            Box->RegisterComponent();
            Holder->AddInstanceComponent(Box);
            ++BoxCount;
        }

        if (bEdges)
            for (int32 I = 0; I < LidCountOfTable; ++I)
            {
                const FEdgeLid& Lid = GLids[I];
                const FVector2D C(.5 * (Lid.X0 + Lid.X1), .5 * (Lid.Y0 + Lid.Y1)), E(.5 * (Lid.X1 - Lid.X0), .5 * (Lid.Y1 - Lid.Y0));
                if (E.X < 5. || E.Y < 5.) continue;

                double Top = Lid.Z;
                int32 Beside = 0;
                const FVector2D Around[4] = {C + FVector2D(E.X + 30., 0.), C - FVector2D(E.X + 30., 0.), C + FVector2D(0., E.Y + 30.), C - FVector2D(0., E.Y + 30.)};
                for (const FVector2D& P : Around)
                {
                    FHitResult Hit;
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmEdgesLid), false, Holder);
                    if (!World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, Lid.Z + 60.), FVector(P.X, P.Y, Lid.Z - 60.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) continue;
                    if (Beside == 0 || FMath::Abs(Hit.ImpactPoint.Z - Lid.Z) < FMath::Abs(Top - Lid.Z)) Top = Hit.ImpactPoint.Z;
                    ++Beside;
                }

                double DrawnLow = 1.e9;
                int32 Drawn = 0;
                const bool bLongX = E.X >= E.Y;
                for (int32 A = 0; A < 7; ++A)
                    for (int32 B = 0; B < 3; ++B)
                    {
                        const double U = -1. + (A + .5) * 2. / 7., V = -1. + (B + .5) * 2. / 3.;
                        const FVector2D P = C + (bLongX ? FVector2D(U * E.X, V * E.Y) : FVector2D(V * E.X, U * E.Y));
                        FHitResult Hit;
                        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmEdgesLidDrawn), true, Holder);
                        if (!World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, Lid.Z + 60.), FVector(P.X, P.Y, Lid.Z - 60.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) continue;
                        DrawnLow = FMath::Min(DrawnLow, Hit.ImpactPoint.Z);
                        ++Drawn;
                    }
                if (Drawn > 0 && (Beside == 0 || DrawnLow < Top)) Top = DrawnLow;
                UBoxComponent* Box = NewObject<UBoxComponent>(Holder);
                Box->SetMobility(EComponentMobility::Static);
                Box->SetBoxExtent(FVector(E.X, E.Y, .5 * LidThick), false);
                Box->SetRelativeLocationAndRotation(FVector(C.X, C.Y, Top - .5 * LidThick), FRotator::ZeroRotator);
                Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
                Box->SetCollisionObjectType(ECC_WorldStatic);
                Box->SetCollisionResponseToAllChannels(ECR_Block);
                Box->SetGenerateOverlapEvents(false);
                Box->SetCanEverAffectNavigation(false);
                Box->SetupAttachment(Root);
                Box->RegisterComponent();
                Holder->AddInstanceComponent(Box);
                ++LidCount;
                UE_LOG(LogTemp, Display, TEXT("PALM_EDGES lid=%d box=(%.0f,%.0f)-(%.0f,%.0f) top_z=%.1f ground_beside=%d of 4 drawn_low_z=%.1f drawn_found=%d of 21 table_z=%.0f (an unseen floor under drawn ground that has no simple collision)"),
                    I, Lid.X0, Lid.Y0, Lid.X1, Lid.Y1, Top, Beside, Drawn > 0 ? DrawnLow : 0., Drawn, Lid.Z);
            }
    }

    LayPools(World);

    if (bSea) SetSea(true);

    double FleetSees = 0.;
    {
        FHitResult Hit;
        const double Y = .5 * (FMath::Max(NorthY, -52000.) + FMath::Min(SouthY, 52000.));
        const FVector At(ShoreX(Y) + 3000., Y, 0.);
        FleetSees = World.LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 600.), At - FVector(0., 0., 3000.), FCollisionObjectQueryParams(ECC_WorldStatic),
            FCollisionQueryParams(SCENE_QUERY_STAT(PalmEdgesFleetLook), false)) ? Hit.ImpactPoint.Z : 1.;
    }
    BuildSeconds = FPlatformTime::Seconds() - T0;
    UE_LOG(LogTemp, Display, TEXT("PALM_EDGES built edges=%d runs=%d walls=%d hedges=%d boxes=%d wall_m=%.0f into_the_sea_m=%.0f ground_found=%d ground_from_table=%d wall_mesh=%d hedge_mesh=%d sea_planes=%d shore_rows=%d fleet_trace_over_the_sea_z=%.0f seconds=%.3f since_start_s=%.2f lids=%d feet_set_deeper=%d (made in the running game; no file is changed)"),
        bEdges ? 1 : 0, RunCount, WallCount, HedgeCount, BoxCount, WallMetres, SeaMetres, Traced, Kept, WallMesh ? 1 : 0, HedgeMesh ? 1 : 0, SeaPlanes.Num(), Shore.Num(), FleetSees,
        BuildSeconds, FPlatformTime::Seconds() - Began, LidCount, FootsDeep);

    if (bEdges)
        UE_LOG(LogTemp, Display, TEXT("PALM_EDGES pit_rings=%d stretches=%d pieces=%d wall_m=%.1f ground_found=%d ground_from_table=%d rim_z=%.1f..%.1f top_z=%.1f top_over_rim_cm=%.0f (the pack's garden wall round a pit of the pack that is a trap: the hotel's pool; palm.Map.Edges.PitRings 0 none, 1 a parapet, 2 the full wall; made in the running game)"),
            PitRings, RingStretches, RingPieces, RingMetres, RingFound, RingKept, RingStretches > 0 ? RingLow : 0., RingStretches > 0 ? RingHigh : 0.,
            RingStretches > 0 ? RingHigh + (PitRings == 1 ? PitWallTop : WallHeight) : 0., PitRings == 1 ? PitWallTop : WallHeight);

}

bool UPalmMapBeachEdges::Sea(const ACharacter& Hero, bool bSwimmingNow, FPalmBeachSea& Out)
{
    const UWorld* World = Hero.GetWorld();
    if (!World || !PalmMap::Of(World).bBeachSea) return false;
    UPalmMapBeachEdges* Self = World->GetSubsystem<UPalmMapBeachEdges>();
    if (!Self || !Self->bSeaOn) return false;
    const FVector P = Hero.GetActorLocation();
    const double Half = Hero.GetCapsuleComponent() ? Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.;
    const bool bTurnBack = Self->SeaModeNow == 2;
    Out.SwimDepth = bTurnBack ? 1.e9f : float(GSea.Swim);
    Out.StandBand = float(StandBand);
    Out.FloatZ = float(GSea.Z + GSea.Float);

    if (!bSwimmingNow && Self->PoolDepthNow > 0.)
    {
        int32 InPool = 0;
        double InWater = 0.;
        for (int32 I = 0; I < PoolCountOfTable; ++I)
        {
            const FEdgePool& Pool = GPools[I];
            if (P.X < Pool.X0 || P.X > Pool.X1 || P.Y < Pool.Y0 || P.Y > Pool.Y1) continue;
            const double Deep = Pool.WaterZ - (P.Z - Half);
            if (Deep > 2. && Deep <= Self->PoolDepthNow + 25.) { InPool = Pool.Pool; InWater = Deep; }
            break;
        }
        if (InPool != Self->PoolNow)
            if (const double Now = FPlatformTime::Seconds(); Now - Self->LastPoolLine > .25)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_SEA pool state=%s pool=%d depth_cm=%.0f floor_under_the_water_cm=%.0f at=(%.0f,%.0f,%.0f) speed=%.0f"),
                    InPool != 0 ? TEXT("wade") : TEXT("dry"), InPool != 0 ? InPool : Self->PoolNow, InWater, Self->PoolDepthNow, P.X, P.Y, P.Z, Hero.GetVelocity().Size2D());
                Self->LastPoolLine = Now;
                Self->PoolNow = InPool;
            }
        if (InPool != 0)
        {
            Out.SwimDepth = 1.e9f;
            Out.Depth = float(InWater);
            Out.WadeMax = float(WadePace(InWater));
            return true;
        }
    }

    double Bed = 0.;

    const bool bNear = bSwimmingNow || (P.Z - Half < GSea.Z + 60. && P.X > Self->ShoreX(P.Y) - 6000.);
    const bool bBed = bNear && Self->BedAt(*World, P.X, P.Y, FMath::Max(P.Z, GSea.Z + 100.), Bed, &Hero);

    const double Depth = bBed ? FMath::Max(0., GSea.Z - Bed) : bSwimmingNow ? GSea.Swim + 100. : 0.;
    const int32 State = bSwimmingNow ? 2 : Depth > 10. ? 1 : 0;
    if (State != Self->SeaState)
    {
        const double Now = FPlatformTime::Seconds();
        if (Now - Self->LastSeaLine > .25 || State == 2 || Self->SeaState == 2)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_SEA state=%s was=%s depth_cm=%.0f bed_z=%.0f at=(%.0f,%.0f,%.0f) shore_x=%.0f speed=%.0f"),
                State == 2 ? TEXT("swim") : State == 1 ? TEXT("wade") : TEXT("dry"), Self->SeaState == 2 ? TEXT("swim") : Self->SeaState == 1 ? TEXT("wade") : TEXT("dry"),
                Depth, Bed, P.X, P.Y, P.Z, Self->ShoreX(P.Y), Hero.GetVelocity().Size2D());
            Self->LastSeaLine = Now;
            Self->SeaState = State;
        }
    }
    if (!bSwimmingNow && Depth <= 0.) return false;
    Out.Depth = float(Depth);
    Out.WadeMax = bSwimmingNow ? 0.f : float(WadePace(Depth));

    if (!bSwimmingNow && Depth >= Out.SwimDepth)
    {
        const double Now = FPlatformTime::Seconds();
        Out.bSplash = Now - GLastSplash > 4.;
        GLastSplash = Now;
    }
    return true;
}

void UPalmMapBeachEdges::SeaStop(ACharacter& Hero, FVector& Velocity, float WadePaceNow)
{
    const UWorld* World = Hero.GetWorld();
    const UPalmMapBeachEdges* Self = World ? World->GetSubsystem<UPalmMapBeachEdges>() : nullptr;
    if (!Self || !Self->bSeaOn) return;
    const FVector P = Hero.GetActorLocation();

    FVector Back = FVector::ZeroVector;
    const auto Line = [&Velocity, &Back](double OutX, double OutY, double Inside, double Band, double Full)
    {
        const double Outward = Velocity.X * OutX + Velocity.Y * OutY;
        const double Allowed = Full * FMath::Clamp(Inside / Band, 0., 1.);
        if (Outward > Allowed)
        {
            Velocity.X -= (Outward - Allowed) * OutX;
            Velocity.Y -= (Outward - Allowed) * OutY;
        }
        if (Inside < 0.)
        {
            Back.X += OutX * Inside;
            Back.Y += OutY * Inside;
        }
    };

    if (Self->SeaModeNow == 2)
    {
        const double Inside = Self->LineX(Self->SwimLine, P.Y) - 60. - P.X;
        if (Inside < SwimLineBand) Line(1., 0., Inside, SwimLineBand, WadePaceNow > 0.f ? double(WadePaceNow) : 620.);
    }
    else Line(1., 0., Self->ShoreX(P.Y) + GSea.Out - P.X, 1500., 260.);

    if (Self->NorthY > -1.e8) Line(0., -1., P.Y - (Self->NorthY + WaterLineOff), 600., 260.);
    if (Self->SouthY < 1.e8) Line(0., 1., (Self->SouthY - WaterLineOff) - P.Y, 600., 260.);
    if (!Back.IsNearlyZero(.5)) Hero.SetActorLocation(P + Back.GetClampedToMaxSize(40.), true);
}

bool UPalmMapBeachEdges::CoverWord(const UObject* WorldContext, FString& OutWord, int32& OutStep)
{
    const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    const UPalmMapBeachEdges* Self = World ? World->GetSubsystem<UPalmMapBeachEdges>() : nullptr;
    if (!Self || !Self->bBegun || !Self->bWord || Self->WordNow == 0) return false;

    OutWord = Self->WordNow == 1
        ? FString(TEXT("Loading the city"))
        : FString(TEXT("Changing the time of day"));
    OutStep = int32(FPlatformTime::Seconds() * 3.) % 5;
    return true;
}

FString UPalmMapBeachEdges::Status(const UObject* WorldContext)
{
    const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    const UPalmMapBeachEdges* Self = World ? World->GetSubsystem<UPalmMapBeachEdges>() : nullptr;
    if (!Self || !Self->bBegun) return TEXT("edges=0 sea=0 word=0 built=0 (this map has no edges of its own)");
    return FString::Printf(TEXT("edges=%d sea=%d sea_on=%d word=%d built=%d walls=%d hedges=%d boxes=%d wall_m=%.0f sea_planes=%d shore_rows=%d start_over=%d keys_held=%d word_now=%d sea_state=%d north_y=%.0f south_y=%.0f"),
        Self->bEdges ? 1 : 0, Self->bSea ? 1 : 0, Self->bSeaOn ? 1 : 0, Self->bWord ? 1 : 0, Self->bBuilt ? 1 : 0, Self->WallCount, Self->HedgeCount, Self->BoxCount, Self->WallMetres,
        Self->SeaPlanes.Num(), Self->Shore.Num(), Self->bStartOver ? 1 : 0, Self->bKeysHeld ? 1 : 0, Self->WordNow, Self->SeaState, Self->NorthY, Self->SouthY) +
        FString::Printf(TEXT(" lids=%d feet_set_deeper=%d"), Self->LidCount, Self->FootsDeep)

        + FString::Printf(TEXT(" pool_floors=%d pool_floor_cm=%.0f pool_now=%d"), Self->PoolFloors.Num(), Self->PoolDepthNow, Self->PoolNow)

        ;
}
