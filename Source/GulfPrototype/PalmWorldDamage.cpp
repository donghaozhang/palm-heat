#include "PalmWorldDamage.h"
#include "PalmMap.h"

#include "PalmMapBeachProps.h"

#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmBlast.h"
#include "PalmCrashFx.h"
#include "PalmImpactFeedback.h"
#include "PalmPropFracture.h"
#include "PalmVehicle.h"
#include "PalmWorldInstances.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/BodySetup.h"
#include "TimerManager.h"

namespace
{
enum class EStreetProp : uint8 { Bin, Meter, Bench, Chair, Table, Board, Box, Crate, Cone, Sign, Lamp };
struct FPropModel
{
    FName Mesh;
    FName Label;
    EStreetProp Kind;
};
const FPropModel Models[] = {
#include "PalmWorldDamageCatalog.inl"
};

struct FPropResponse
{
    float Threshold, Mass, Transfer, Spin, PointThreshold;
    EPalmDebrisSurface Material;
};
const FPropResponse& Response(EStreetProp Kind)
{
    using S = EPalmDebrisSurface;
    static const FPropResponse Profiles[] = {
        {180.f, 28.f, .40f, .17f, 0.f, S::Metal},
        {520.f, 52.f, .25f, .12f, 0.f, S::Metal},
        {550.f, 86.f, .26f, .12f, 0.f, S::Timber},
        { 90.f,  7.f, .63f, .27f, 0.f, S::Metal},
        {140.f, 18.f, .46f, .18f, 0.f, S::Metal},
        {100.f,  9.f, .53f, .25f, 12.f,S::Timber},
        { 65.f,  3.f, .57f, .30f,  4.f,S::Timber},
        {120.f, 16.f, .45f, .19f, 16.f,S::Timber},
        { 65.f,  3.f, .70f, .33f, 0.f, S::Plastic},
        {390.f, 22.f, .27f, .18f, 0.f, S::Metal},
        {900.f,155.f, .12f, .07f, 0.f, S::Metal}
    };
    return Profiles[static_cast<uint8>(Kind)];
}

const FPropModel* FindModel(const UInstancedStaticMeshComponent* Instances)
{
    const UStaticMesh* Mesh = Instances ? Instances->GetStaticMesh() : nullptr;
    if (!Mesh) return nullptr;
    const FName Name = Mesh->GetFName();
    for (const auto& Model : Models)
        if (Name == Model.Mesh) return &Model;
    return nullptr;
}

int32 FindInstance(UInstancedStaticMeshComponent* Cluster, const FHitResult& Hit)
{
    if (Hit.Item >= 0 && Hit.Item < Cluster->GetInstanceCount()) return Hit.Item;

    const TArray<int32> Neighbors = Cluster->GetInstancesOverlappingSphere(Hit.ImpactPoint, 6.f, true);
    return Neighbors.Num() == 1 ? Neighbors[0] : INDEX_NONE;
}

void ExtinguishFixture(UWorld* World, const FVector& Base)
{
    for (TActorIterator<APointLight> It(World); It; ++It)
        if (It->ActorHasTag(TEXT("PalmLamp")) && FVector::DistSquared2D(It->GetActorLocation(), Base) < FMath::Square(3.f))
        {

            auto* Keeper = World->GetSubsystem<UPalmWorldDebris>();
            if (!Keeper || !Keeper->DimLight(*It)) It->Destroy();
            return;
        }
}

bool Detach(const FHitResult& Hit, FVector Direction, float Speed, AActor* Source, float PointDamage)
{
    auto* Cluster = Cast<UHierarchicalInstancedStaticMeshComponent>(Hit.GetComponent());
    const FPropModel* Model = FindModel(Cluster);
    if (!Model || !Source || !Hit.bBlockingHit) return false;
    UWorld* World = Source->GetWorld();
    if (!World || Cluster->GetWorld() != World) return false;
    const FPropResponse& Setting = Response(Model->Kind);
    const bool bPoint = PointDamage > 0.f;
    if (bPoint ? (Setting.PointThreshold <= 0.f || PointDamage < Setting.PointThreshold) : Speed < Setting.Threshold)
        return false;
    const int32 Id = FindInstance(Cluster, Hit);
    FTransform Transform;
    if (Id == INDEX_NONE || !Cluster->GetInstanceTransform(Id, Transform, true)) return false;

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    auto* Debris = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, Spawn);
    if (!Debris) return false;
    auto* Body = Debris->GetStaticMeshComponent();
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetStaticMesh(Cluster->GetStaticMesh());
    for (int32 Slot = 0; Slot < Cluster->OverrideMaterials.Num(); ++Slot)
        Body->SetMaterial(Slot, Cluster->GetMaterial(Slot));
    if (!Cluster->RemoveInstance(Id))
    {
        Debris->Destroy();
        return false;
    }

    Debris->Tags.Add(TEXT("PalmImpactDebris"));
    Debris->Tags.Add(Model->Label);

    auto* Keeper = World->GetSubsystem<UPalmWorldDebris>();
    if (Keeper) Keeper->BeginKnock(Cluster, Transform);
    if (!FPalmPropFracture::TrySplit(Debris, Model->Label, Direction, Speed, bPoint))
    {
        Body->SetCollisionObjectType(ECC_PhysicsBody);
        Body->SetCollisionResponseToAllChannels(ECR_Ignore);
        Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Body->SetCanEverAffectNavigation(false);
        Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Body->SetMassOverrideInKg(NAME_None, Setting.Mass);
        Body->SetLinearDamping(.34f);
        Body->SetAngularDamping(.85f);
        Body->SetSimulatePhysics(true);
        Direction = Direction.GetSafeNormal2D();
        if (Direction.IsNearlyZero()) Direction = (-Hit.ImpactNormal).GetSafeNormal2D();
        if (Direction.IsNearlyZero()) Direction = FVector::ForwardVector;
        const float LaunchSpeed = FMath::Clamp(Speed * Setting.Transfer, 35.f, 850.f);
        const float Lift = FMath::Clamp(LaunchSpeed * .12f, 8.f, 65.f);
        Body->SetPhysicsLinearVelocity(Direction * LaunchSpeed + FVector::UpVector * Lift);
        const FVector TipAxis = FVector::CrossProduct(FVector::UpVector, Direction);
        const float Spin = FMath::Clamp(Speed * Setting.Spin, 36.f, 220.f);
        const float OffCenter = FVector::DotProduct(Hit.ImpactPoint - Transform.GetLocation(), TipAxis);
        Body->SetPhysicsAngularVelocityInDegrees(TipAxis * Spin + FVector::UpVector * FMath::Clamp(-OffCenter * .7f, -85.f, 85.f));
        Debris->SetLifeSpan(90.f);
        if (auto* Budget = World->GetSubsystem<UPalmWorldDebris>()) Budget->Track(Debris);
    }
    if (Keeper) Keeper->EndKnock();
    if (Model->Kind == EStreetProp::Lamp) ExtinguishFixture(World, Transform.GetLocation());
    if (auto* Effects = World->GetSubsystem<UPalmImpactFeedback>())
        Effects->PropBreak(Hit.ImpactPoint, Hit.ImpactNormal, Speed, Setting.Material);
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_BREAK type=%s location=%s normal_speed=%.0f remaining=%d point=%d"),
        *Model->Label.ToString(), *Transform.GetLocation().ToCompactString(), Speed, Cluster->GetInstanceCount(), bPoint);
    return true;
}
}

namespace
{
TAutoConsoleVariable<int32> CVarPalmPropBlast(TEXT("palm.PropBlast"), 0,
    TEXT("1: a rocket's or a grenade's burst throws the street's furniture (chairs, tables, bins, cones, boxes; crates and menu boards burst; signs, meters and lamps only near the centre); heavy things are shoved, light ones fly; what fell lies where it fell.\n")
    TEXT("2: the same with the Unity game's plain numbers (every prop starts at the same speed, whatever it weighs).\n")
    TEXT("0: the game as it was, a burst moves no prop. Start value: Config/DefaultPalmPropBlast.ini, then the start switch -PalmPropBlast=0|1|2."));

TAutoConsoleVariable<int32> CVarPalmPropSolid(TEXT("palm.PropBlast.Solid"), 0,
    TEXT("1 (with palm.PropBlast on): a street prop that lies at rest is solid for him, for walkers and for cars: he steps round it or shoves it with his body (up to ShoveMaxKg), a car knocks it away; heavy ones stop a slow car.\n")
    TEXT("0: figures and cars pass through lying props (the first state). Start value: Config/DefaultPalmPropBlast.ini (Solid), then -PalmPropSolid=0|1."));
TAutoConsoleVariable<int32> CVarPalmPropFloor(TEXT("palm.PropBlast.Floor"), 0,
    TEXT("1 (with palm.PropBlast on): the shards of a crate or a menu board are kept on the pavement (a plate under each shard while it moves), and a loose prop that sinks into the street is set back on it.\n")
    TEXT("0: as it was (small shards sink through the street). Start value: Config/DefaultPalmPropBlast.ini (Floor), then -PalmPropFloor=0|1."));
bool GPropBlastStartRead = false;
const TCHAR* GPropBlastFrom = TEXT("config");
const FName ShardTag(TEXT("PalmFracturePiece"));
const FName PlatedTag(TEXT("PalmPropPlated"));
const FName TankTag(TEXT("PalmTankWreck"));
const FName LooseTag(TEXT("PalmImpactDebris"));

constexpr int32 DebrisLimit = 48;
constexpr int32 DebrisHardLimit = 96;

bool PropBlastOn() { return CVarPalmPropBlast.GetValueOnGameThread() != 0; }
bool SolidOn() { return PropBlastOn() && CVarPalmPropSolid.GetValueOnGameThread() != 0; }
bool FloorOn() { return PropBlastOn() && CVarPalmPropFloor.GetValueOnGameThread() != 0; }

float MassOf(const UStaticMeshComponent* Body)
{
    return Body->BodyInstance.bOverrideMass ? Body->BodyInstance.GetMassOverride() : Body->GetMass();
}

const FPropModel* ModelOfLoose(const AActor* Actor)
{
    for (const auto& Model : Models)
        if (Actor->Tags.Contains(Model.Label)) return &Model;
    return nullptr;
}

void SetSolid(AStaticMeshActor* Actor, bool bOn)
{
    UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
    if (!Body) return;

    if (bOn)
    {
        const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
        const bool bShoved = MassOf(Body) <= Rule->ShoveMaxKg;
        Body->CanCharacterStepUpOn = bShoved ? ECB_No : ECB_Yes;

        Body->SetWalkableSlopeOverride(bShoved && Rule->ShovedIsGround == 0 ? FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f) : FWalkableSlopeOverride());
    }
    Body->SetCollisionResponseToChannel(ECC_Pawn, bOn ? ECR_Block : ECR_Ignore);
}

bool FigureAt(UWorld* World, const UStaticMeshComponent* Body, FVector& Away, bool& bCar)
{
    const UStaticMesh* Mesh = Body ? Body->GetStaticMesh() : nullptr;
    if (!Mesh) return false;
    const FBoxSphereBounds Local = Mesh->GetBounds();
    const FTransform At = Body->GetComponentTransform();
    TArray<FOverlapResult> Found;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmPropSolid), false, Body->GetOwner());
    if (!World->OverlapMultiByObjectType(Found, At.TransformPosition(Local.Origin), At.GetRotation(), FCollisionObjectQueryParams(ECC_Pawn),
        FCollisionShape::MakeBox(Local.BoxExtent * At.GetScale3D().GetAbs()), Params)) return false;
    for (const FOverlapResult& Item : Found)
        if (const AActor* Other = Item.GetActor())
        {
            Away = (Body->Bounds.Origin - Other->GetActorLocation()).GetSafeNormal2D();
            if (Away.IsNearlyZero()) Away = FVector::ForwardVector;
            bCar = !Other->IsA<ACharacter>();
            return true;
        }
    return false;
}

double LowestPoint(const UStaticMeshComponent* Body, FVector& AtPoint)
{
    const UStaticMesh* Mesh = Body->GetStaticMesh();
    const UBodySetup* Setup = Mesh ? Mesh->GetBodySetup() : nullptr;
    const FTransform At = Body->GetComponentTransform();
    double Low = TNumericLimits<double>::Max();
    const auto Take = [&](const FVector& Point)
    {
        if (Point.Z < Low)
        {
            Low = Point.Z;
            AtPoint = Point;
        }
    };
    if (Setup)
    {
        for (const FKConvexElem& Hull : Setup->AggGeom.ConvexElems)
        {
            const FTransform HullAt = Hull.GetTransform() * At;
            for (const FVector& Vertex : Hull.VertexData) Take(HullAt.TransformPosition(Vertex));
        }
        for (const FKBoxElem& Box : Setup->AggGeom.BoxElems)
        {
            const FTransform BoxAt = Box.GetTransform() * At;
            for (int32 Corner = 0; Corner < 8; ++Corner)
                Take(BoxAt.TransformPosition(FVector((Corner & 1 ? .5 : -.5) * Box.X, (Corner & 2 ? .5 : -.5) * Box.Y, (Corner & 4 ? .5 : -.5) * Box.Z)));
        }
    }
    if (Low > 1.e30)
    {
        AtPoint = Body->Bounds.Origin - FVector(0., 0., Body->Bounds.BoxExtent.Z);
        Low = AtPoint.Z;
    }
    return Low;
}

float MassShare(float Mass)
{
    if (CVarPalmPropBlast.GetValueOnGameThread() == 2 || Mass <= 0.f) return 1.f;
    return FMath::Min(1.f, (60.f / Mass + 3.f) / 9.f);
}

bool IsAnchored(EStreetProp Kind)
{
    return Kind == EStreetProp::Lamp || Kind == EStreetProp::Meter || Kind == EStreetProp::Sign || Kind == EStreetProp::Bench;
}

bool LiesStill(const AStaticMeshActor* Actor)
{
    const UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
    if (!Body || !Body->IsSimulatingPhysics()) return true;
    if (Actor->GetGameTimeSinceCreation() < .5f) return false;
    return !Body->RigidBodyIsAwake() || (Body->GetPhysicsLinearVelocity().SizeSquared() < 100. &&
        Body->GetPhysicsAngularVelocityInRadians().SizeSquared() < .01);
}

void PutToRest(AStaticMeshActor* Actor)
{
    UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
    if (!Body || !Body->IsSimulatingPhysics()) return;
    Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
    Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
    Body->SetSimulatePhysics(false);
}

AStaticMeshActor* SpawnLoose(UWorld* World, UHierarchicalInstancedStaticMeshComponent* Cluster, const FTransform& Transform, FName Label)
{
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    auto* Debris = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), Transform, Spawn);
    if (!Debris) return nullptr;
    auto* Body = Debris->GetStaticMeshComponent();
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetStaticMesh(Cluster->GetStaticMesh());
    for (int32 Slot = 0; Slot < Cluster->OverrideMaterials.Num(); ++Slot)
        Body->SetMaterial(Slot, Cluster->GetMaterial(Slot));
    Debris->Tags.Add(TEXT("PalmImpactDebris"));
    Debris->Tags.Add(Label);
    return Debris;
}

float AirDamping(float Mass)
{
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    if (Rule->LightDragKg <= 0.f || Mass <= 0.f || Mass >= Rule->LightDragKg) return .05f;
    return .05f + Rule->LightDrag * (1.f - Mass / Rule->LightDragKg);
}

void ThrowLoose(AStaticMeshActor* Debris, float Mass, bool bAnchored, const FVector& Velocity, FRandomStream& Random)
{
    auto* Body = Debris->GetStaticMeshComponent();
    if (Mass > 0.f)
    {
        Body->SetCollisionObjectType(ECC_PhysicsBody);
        Body->SetCollisionResponseToAllChannels(ECR_Ignore);
        Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
        Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
        Body->SetCanEverAffectNavigation(false);
        Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Body->SetMassOverrideInKg(NAME_None, Mass);
        Body->SetLinearDamping(AirDamping(Mass));
        Body->SetAngularDamping(.3f);

        Body->SetMaxDepenetrationVelocity(NAME_None, 200.f);

        Body->SetUseCCD(true);
    }
    Body->SetSimulatePhysics(true);
    Body->SetPhysicsLinearVelocity(Velocity);
    const float MetresPerSecond = float(Velocity.Size()) * .01f;
    const FVector Axis = FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal());
    Body->SetPhysicsAngularVelocityInRadians(Axis * FMath::Min(6.f, MetresPerSecond * (bAnchored ? .25f : .5f)) + Random.VRand() * .6f);
}

UPalmWorldDebris* DebrisOf(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    return World ? World->GetSubsystem<UPalmWorldDebris>() : nullptr;
}
}

void UPalmWorldDebris::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);

    if (!FPalmBeachProps::Record(&World))

    if (!PalmMap::Of(&World).bPropDamage) return;
    int32 Count = 0;
    for (TActorIterator<APalmWorldInstances> It(&World); It; ++It)
    {
        auto* Cluster = It->Instances.Get();
        if (!FindModel(Cluster)) continue;
        const UBodySetup* Body = Cluster->GetStaticMesh()->GetBodySetup();
        if (!Body || Body->AggGeom.GetElementCount() == 0) continue;
        It->SetActorEnableCollision(true);
        Cluster->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
        Cluster->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Count += Cluster->GetInstanceCount();
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_READY obstacles=%d"), Count);

    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    if (!GPropBlastStartRead)
    {
        GPropBlastStartRead = true;
        int32 Value = Rule->Default;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPropBlast="), Value);
        CVarPalmPropBlast->Set(FMath::Clamp(Value, 0, 2), bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        GPropBlastFrom = bLine ? TEXT("command-line") : TEXT("config");
        int32 Solid = Rule->Solid, Floor = Rule->Floor;
        const bool bSolidLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPropSolid="), Solid);
        const bool bFloorLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmPropFloor="), Floor);
        CVarPalmPropSolid->Set(Solid != 0 ? 1 : 0, bSolidLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        CVarPalmPropFloor->Set(Floor != 0 ? 1 : 0, bFloorLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    }
    StandingAtStart = Count;
    if (auto* Watch = World.GetSubsystem<UPalmPropBlastWatch>()) Watch->OnBlast.AddUObject(this, &UPalmWorldDebris::HearBlast);
    UE_LOG(LogTemp, Display, TEXT("PALM_PROPBLAST start value=%d from=%s put_back=%d after_s=%.0f beyond_cm=%.0f shield_cm=%.0f solid=%d floor=%d shove_kg=%.0f shoved_is_ground=%d light_drag_kg=%.0f thrown_grip=%.0f explosive=%d traffic_yield=%d back_unseen=%d floor_plate_lifts=%d door_yield=%d"),
        CVarPalmPropBlast.GetValueOnGameThread(), GPropBlastFrom, Rule->PutBack, Rule->PutBackSeconds, Rule->PutBackDistanceCm, Rule->ShieldHeightCm,
        CVarPalmPropSolid.GetValueOnGameThread(), CVarPalmPropFloor.GetValueOnGameThread(), Rule->ShoveMaxKg, Rule->ShovedIsGround, Rule->LightDragKg, Rule->ThrownGrip,
        Rule->Explosive, Rule->TrafficYield, Rule->PutBackUnseen, Rule->FloorPlateLifts, Rule->DoorYield);

    if (PropBlastOn()) World.GetTimerManager().SetTimer(StateTimer, this, &UPalmWorldDebris::SayState, 3.f, false);

    if (PropBlastOn() && Rule->Explosive != 0) FindTanks();
}

void UPalmWorldDebris::Track(AStaticMeshActor* Actor)
{
    if (PropBlastOn())
    {

        Actor->SetLifeSpan(0.f);

        if (UStaticMeshComponent* Body = Actor->GetStaticMeshComponent())
        {
            Body->SetUseCCD(true);

            Body->OnComponentHit.AddUniqueDynamic(this, &UPalmWorldDebris::OnLooseHit);
        }
        if (!Knocks.IsValidIndex(OpenKnock))
        {

            FPalmPropBlastKnock& Stray = Knocks.AddDefaulted_GetRef();
            Stray.Home = Actor->GetActorTransform();
            Stray.KnockedAt = GetWorld()->GetTimeSeconds();
            OpenKnock = LastKnock = Knocks.Num() - 1;
            Knocks[OpenKnock].Bodies.AddUnique(Actor);
            EndKnock();
        }
        else Knocks[OpenKnock].Bodies.AddUnique(Actor);
        Hold(Actor);
        return;
    }
    Detached.RemoveAll([](const TWeakObjectPtr<AStaticMeshActor>& Item) { return !Item.IsValid(); });
    constexpr int32 Limit = 48;
    if (Detached.Num() >= Limit)
    {
        Detached[0]->Destroy();
        Detached.RemoveAt(0);
    }
    Detached.Add(Actor);
}

bool FPalmWorldDamage::TryBreak(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle)
{
    if (UPalmCrashFx* const Fx = UPalmCrashFx::In(Vehicle); Fx && Fx->Shear(Hit, Velocity, ClosingSpeedCm)) return true;

    if (Vehicle && FPalmBeachProps::On(Vehicle->GetWorld()))
    {
        const int32 Gave = FPalmBeachProps::GiveWay(Hit, Velocity, ClosingSpeedCm, Vehicle);
        if (Gave >= 0) return Gave > 0;
    }

    if (SolidOn() && Vehicle)
        if (UPalmWorldDebris* Keeper = DebrisOf(Vehicle))
        {
            const int32 Loose = Keeper->KnockLoose(Hit, Velocity, ClosingSpeedCm, Vehicle);
            if (Loose >= 0) return Loose > 0;
        }
    return Detach(Hit, Velocity, ClosingSpeedCm, Vehicle, 0.f);
}

bool FPalmWorldDamage::ClassNumbers(int32 Class, float& ThresholdCm, float& Transfer, float& Spin, int32& Surface, bool& bAnchored)
{
    if (Class < 0 || Class > int32(EStreetProp::Lamp)) return false;
    const EStreetProp Kind = static_cast<EStreetProp>(Class);
    const FPropResponse& Setting = Response(Kind);
    ThresholdCm = Setting.Threshold;
    Transfer = Setting.Transfer;
    Spin = Setting.Spin;
    Surface = int32(Setting.Material);
    bAnchored = IsAnchored(Kind);
    return true;
}

bool FPalmWorldDamage::IsLooseProp(const FHitResult& Hit)
{
    if (!SolidOn()) return false;
    const AActor* Actor = Hit.GetActor();
    return Actor && Actor->ActorHasTag(LooseTag);
}

bool FPalmWorldDamage::TryPointDamage(const FHitResult& Hit, const FVector& ShotDirection, float Damage, AActor* Source)
{
    if (Damage <= 0.f) return false;

    if (PropBlastOn() && Source)
        if (UPalmWorldDebris* Keeper = DebrisOf(Source))
            if (Keeper->TankHit(Hit, Damage)) return true;
    return Detach(Hit, ShotDirection, FMath::Clamp(Damage * 7.f, 115.f, 540.f), Source, Damage);
}

int32 FPalmWorldDamage::Blast(UWorld* World, const FVector& Where, float RadiusCm, AActor* Source, bool bGrenade)
{
    if (!PropBlastOn()) return 0;
    auto* Debris = World ? World->GetSubsystem<UPalmWorldDebris>() : nullptr;
    return Debris ? Debris->Blast(Where, RadiusCm, Source, bGrenade) : 0;
}

void UPalmWorldDebris::HearBlast(const FPalmPropBlastEvent& Event)
{
    if (!PropBlastOn()) return;
    Blast(Event.Where, Event.RadiusCm, Event.Instigator.Get(), Event.bGrenade);
}

void UPalmWorldDebris::FindClusters()
{
    if (bClustersFound) return;
    bClustersFound = true;
    for (TActorIterator<APalmWorldInstances> It(GetWorld()); It; ++It)
    {
        auto* Cluster = It->Instances.Get();
        if (!FindModel(Cluster)) continue;
        const UBodySetup* Body = Cluster->GetStaticMesh()->GetBodySetup();
        if (!Body || Body->AggGeom.GetElementCount() == 0) continue;
        Clusters.Add(Cluster);
    }
}

void UPalmWorldDebris::BeginKnock(UHierarchicalInstancedStaticMeshComponent* Cluster, const FTransform& Home)
{
    if (!PropBlastOn()) return;
    FPalmPropBlastKnock& Knock = Knocks.AddDefaulted_GetRef();
    Knock.Cluster = Cluster;
    Knock.Home = Home;
    Knock.KnockedAt = GetWorld()->GetTimeSeconds();
    OpenKnock = LastKnock = Knocks.Num() - 1;
}

void UPalmWorldDebris::EndKnock()
{
    if (OpenKnock == INDEX_NONE) return;
    OpenKnock = INDEX_NONE;
    UWorld* World = GetWorld();
    if (World && !World->GetTimerManager().IsTimerActive(KeepTimer))
        World->GetTimerManager().SetTimer(KeepTimer, this, &UPalmWorldDebris::KeepStreet, .5f, true);
}

bool UPalmWorldDebris::DimLight(AActor* Light)
{
    if (!PropBlastOn() || !Light || !Knocks.IsValidIndex(LastKnock)) return false;
    Light->SetActorHiddenInGame(true);
    Knocks[LastKnock].Light = Light;
    return true;
}

void UPalmWorldDebris::Hold(AStaticMeshActor* Actor)
{
    ++Tracked;
    if ((FloorOn() || SolidOn() || GetDefault<UPalmPropBlastSettings>()->ThrownGrip > 0.f) && !FloorHandle.IsValid())
        FloorHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmWorldDebris::GuardFloor);
    Detached.RemoveAll([](const TWeakObjectPtr<AStaticMeshActor>& Item) { return !Item.IsValid(); });
    Detached.Remove(Actor);
    while (Detached.Num() >= DebrisLimit)
    {
        int32 Pick = INDEX_NONE;
        for (int32 I = 0; I < Detached.Num() && Pick == INDEX_NONE; ++I)
            if (LiesStill(Detached[I].Get())) Pick = I;
        if (Pick == INDEX_NONE)
        {
            if (Detached.Num() < DebrisHardLimit) break;
            Pick = 0;
        }
        PutToRest(Detached[Pick].Get());
        Detached.RemoveAt(Pick);
    }
    Detached.Add(Actor);
}

void UPalmWorldDebris::KeepStreet()
{
    UWorld* World = GetWorld();
    if (!World || !PropBlastOn()) return;
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    const double Now = World->GetTimeSeconds();
    const APlayerController* Player = World->GetFirstPlayerController();
    const APawn* Hero = Player ? Player->GetPawn() : nullptr;
    const FVector HeroAt = Hero ? Hero->GetActorLocation() : FVector::ZeroVector;
    const double Far = FMath::Square(double(Rule->PutBackDistanceCm));
    const bool bSolidRule = SolidOn();
    const bool bFloorRule = FloorOn();
    const auto Gone = [](const TWeakObjectPtr<AStaticMeshActor>& Item) { return !Item.IsValid(); };

    struct FSelfDriven
    {
        AActor* Car;
        FVector At, Ahead, Right, Half;
    };
    TArray<FSelfDriven, TInlineAllocator<48>> SelfDriven;
    if (bSolidRule && Rule->TrafficYield != 0)
        for (TActorIterator<APalmVehicle> It(World); It; ++It)
        {
            const UBoxComponent* Hull = Cast<UBoxComponent>(It->GetRootComponent());
            if (!Hull || It->GetDriverCharacter() || !It->IsActorTickEnabled()) continue;
            if (It->GetVehicleKind() != EPalmVehicleKind::Car && It->GetVehicleKind() != EPalmVehicleKind::Bike) continue;
            SelfDriven.Add({*It, It->GetActorLocation(), Hull->GetForwardVector(), Hull->GetRightVector(), Hull->GetScaledBoxExtent()});
        }

    struct FStanding
    {
        FVector At, Ahead, Right, Half;
    };
    TArray<FStanding, TInlineAllocator<64>> Standing;
    if (bSolidRule && Rule->DoorYield != 0)
        for (TActorIterator<APalmVehicle> It(World); It; ++It)
        {
            const UBoxComponent* Hull = Cast<UBoxComponent>(It->GetRootComponent());

            if (!Hull || It->GetDriverCharacter() || It->GetSpeedKmh() > 3.f) continue;
            if (It->GetVehicleKind() != EPalmVehicleKind::Car && It->GetVehicleKind() != EPalmVehicleKind::Bike) continue;
            Standing.Add({It->GetActorLocation(), Hull->GetForwardVector(), Hull->GetRightVector(), Hull->GetScaledBoxExtent()});
        }
    Yielding = 0;
    for (int32 I = Knocks.Num() - 1; I >= 0; --I)
    {
        FPalmPropBlastKnock& Knock = Knocks[I];
        Knock.Bodies.RemoveAll(Gone);
        if (!Knock.bResting)
        {
            for (const auto& Item : Knock.Bodies)
            {
                AStaticMeshActor* Body = Item.Get();
                if (Body->GetActorLocation().Z < Knock.Home.GetLocation().Z - 3000.)
                {

                    Detached.Remove(Body);
                    Body->Destroy();
                }
            }
            Knock.Bodies.RemoveAll(Gone);

            bool bStill = Knock.Seen.Num() == Knock.Bodies.Num();
            bool bNearlyStill = bStill;
            TArray<FTransform> Places;
            Places.Reserve(Knock.Bodies.Num());
            for (int32 B = 0; B < Knock.Bodies.Num(); ++B)
            {
                const FTransform At = Knock.Bodies[B]->GetActorTransform();
                if (bStill && (!At.GetLocation().Equals(Knock.Seen[B].GetLocation(), 5.) ||
                    At.GetRotation().AngularDistance(Knock.Seen[B].GetRotation()) > .05)) bStill = false;
                if (bNearlyStill && (!At.GetLocation().Equals(Knock.Seen[B].GetLocation(), 3.) ||
                    At.GetRotation().AngularDistance(Knock.Seen[B].GetRotation()) > .2)) bNearlyStill = false;
                Places.Add(At);
            }
            Knock.Seen = MoveTemp(Places);
            if (!bStill) Knock.StillSince = -1.;
            else if (Knock.StillSince < 0.) Knock.StillSince = Now;

            double Limit = Rule->RestLimitSeconds;
            if (bFloorRule && bNearlyStill && Knock.Bodies.Num() > 0 && Knock.Bodies[0]->ActorHasTag(ShardTag)) Limit = FMath::Min(Limit, 6.);
            if ((bStill && Now - Knock.StillSince >= Rule->RestSeconds) || Now - Knock.KnockedAt >= Limit)
            {

                AStaticMeshActor* Alone = bSolidRule && Knock.Bodies.Num() == 1 ? Knock.Bodies[0].Get() : nullptr;
                FVector Away = FVector::ZeroVector;
                bool bCar = false;
                if (Alone && !Alone->ActorHasTag(ShardTag) && Knock.Evictions < 2 && FigureAt(World, Alone->GetStaticMeshComponent(), Away, bCar))
                {
                    ++Knock.Evictions;
                    ++Evicted;
                    Rouse(Knock, Alone, Away * (bCar ? 420. : 240.) + FVector(0., 0., 70.), FVector::ZeroVector);
                    Knock.Grip = 250.f;
                    Knock.Car = nullptr;
                    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_OUT of=%s at=%s time=%d"), bCar ? TEXT("car") : TEXT("walker"),
                        *Alone->GetActorLocation().ToCompactString(), Knock.Evictions);
                    continue;
                }
                for (const auto& Item : Knock.Bodies)
                {
                    PutToRest(Item.Get());
                    Detached.Remove(Item.Get());

                    UStaticMeshComponent* Body = Item->GetStaticMeshComponent();
                    FHitResult Floor;
                    FVector LowAt = FVector::ZeroVector;
                    if (bFloorRule && Body && Item->ActorHasTag(ShardTag) && FloorUnder(Body->Bounds.Origin + FVector(0., 0., Body->Bounds.BoxExtent.Z + 40.),
                        Body->Bounds.Origin - FVector(0., 0., Body->Bounds.BoxExtent.Z + 30.), Floor))
                    {
                        const double Deep = Floor.ImpactPoint.Z + .2 - LowestPoint(Body, LowAt);
                        if (Deep > 0.) Body->AddWorldOffset(FVector(0., 0., Deep), false, nullptr, ETeleportType::TeleportPhysics);
                    }
                }
                Knock.bResting = true;
            }
            continue;
        }

        AActor* Coming = nullptr;
        if (bSolidRule && Knock.Bodies.Num() == 1 && !SelfDriven.IsEmpty() && !Knock.Bodies[0]->ActorHasTag(ShardTag))
        {
            const UStaticMeshComponent* Lying = Knock.Bodies[0]->GetStaticMeshComponent();
            const FVector Middle = Lying ? Lying->Bounds.Origin : Knock.Bodies[0]->GetActorLocation();
            const double Girth = Lying ? Lying->Bounds.SphereRadius : 60.;
            for (const FSelfDriven& Each : SelfDriven)
            {
                const FVector Off = Middle - Each.At;
                const double Along = FVector::DotProduct(Off, Each.Ahead);
                if (Along < -Each.Half.X || Along > Each.Half.X + Rule->TrafficYieldCm) continue;
                if (FMath::Abs(FVector::DotProduct(Off, Each.Right)) > Each.Half.Y + Girth + 45. || FMath::Abs(Off.Z) > 260.) continue;
                Coming = Each.Car;
                break;
            }
        }
        if (Coming)
        {
            if (Knock.Yield.Get() != Coming)
            {
                Knock.Yield = Coming;
                Knock.YieldAt = Coming->GetActorLocation();
                ++Yielded;
            }
            if (Knock.bSolid)
            {
                SetSolid(Knock.Bodies[0].Get(), false);
                Knock.bSolid = false;
            }
            ++Yielding;
            if (!FloorHandle.IsValid()) FloorHandle = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmWorldDebris::GuardFloor);
        }
        else Knock.Yield = nullptr;

        bool bAtDoor = false;
        if (!Coming && bSolidRule && Knock.Bodies.Num() == 1 && !Standing.IsEmpty() && !Knock.Bodies[0]->ActorHasTag(ShardTag))
        {
            const UStaticMeshComponent* Lying = Knock.Bodies[0]->GetStaticMeshComponent();
            const FVector Middle = Lying ? Lying->Bounds.Origin : Knock.Bodies[0]->GetActorLocation();
            const double Girth = Lying ? Lying->Bounds.SphereRadius : 60.;
            for (const FStanding& Each : Standing)
            {
                const FVector Off = Middle - Each.At;
                if (FMath::Abs(Off.Z) > 260.) continue;

                if (FMath::Abs(FVector::DotProduct(Off, Each.Ahead)) > Each.Half.X + 30.) continue;
                if (FMath::Abs(FVector::DotProduct(Off, Each.Right)) > Each.Half.Y + Rule->DoorYieldCm + Girth) continue;
                bAtDoor = true;
                break;
            }
        }
        if (bAtDoor != Knock.bAtDoor)
        {
            Knock.bAtDoor = bAtDoor;
            if (bAtDoor)
            {
                ++DoorYields;
                UE_LOG(LogTemp, Display, TEXT("PALM_PROP_DOOR n=%d at=%s solid_before=%d"), DoorYields, *Knock.Bodies[0]->GetActorLocation().ToCompactString(), Knock.bSolid ? 1 : 0);
            }
        }
        if (bAtDoor && Knock.bSolid)
        {
            SetSolid(Knock.Bodies[0].Get(), false);
            Knock.bSolid = false;
        }

        if (Knock.Bodies.Num() == 1 && Knock.bSolid != bSolidRule && !Coming && !bAtDoor)
        {
            AStaticMeshActor* Alone = Knock.Bodies[0].Get();
            UStaticMeshComponent* Body = Alone ? Alone->GetStaticMeshComponent() : nullptr;
            FVector Away = FVector::ZeroVector;
            bool bCar = false;
            if (!bSolidRule)
            {
                SetSolid(Alone, false);
                Knock.bSolid = false;
            }
            else if (Body && !Alone->ActorHasTag(ShardTag) && !Body->IsSimulatingPhysics() && !FigureAt(World, Body, Away, bCar))
            {
                SetSolid(Alone, true);
                Knock.bSolid = true;
            }
        }
        UHierarchicalInstancedStaticMeshComponent* Cluster = Knock.Cluster.Get();

        if (!Cluster && Knock.Bodies.Num() == 1 && FPalmBeachProps::Owns(Knock.Bodies[0].Get()))
        {
            AStaticMeshActor* Lying = Knock.Bodies[0].Get();
            FTransform FuHome;
            FBoxSphereBounds FuLocal;
            if (Rule->PutBack == 0 || !Hero || Now - Knock.KnockedAt < Rule->PutBackSeconds || !FPalmBeachProps::HomeOf(Lying, FuHome, FuLocal)) continue;
            if (FVector::DistSquared(HeroAt, FuHome.GetLocation()) < Far || FVector::DistSquared(HeroAt, Lying->GetActorLocation()) < Far) continue;
            if (Rule->PutBackUnseen != 0 && (SeenByHim(FuHome.GetLocation() + FVector(0., 0., 60.)) || SeenByHim(Lying->GetActorLocation() + FVector(0., 0., 20.)) ||
                World->OverlapAnyTestByObjectType(FuHome.TransformPosition(FuLocal.Origin), FuHome.GetRotation(), FCollisionObjectQueryParams(ECC_Pawn),
                    FCollisionShape::MakeBox(FuLocal.BoxExtent * FuHome.GetScale3D().GetAbs()), FCollisionQueryParams(SCENE_QUERY_STAT(PalmPropBack), false))))
            {
                ++PutBackHeld;
                continue;
            }
            Detached.Remove(Lying);
            FPalmBeachProps::PutBack(Lying, Now - Knock.KnockedAt);
            ++PutBack;
            Knocks.RemoveAtSwap(I);
            continue;
        }

        if (Rule->PutBack == 0 || !Hero || !Cluster || Now - Knock.KnockedAt < Rule->PutBackSeconds) continue;
        if (FVector::DistSquared(HeroAt, Knock.Home.GetLocation()) < Far) continue;
        bool bNear = false;
        for (const auto& Item : Knock.Bodies)
            if (FVector::DistSquared(HeroAt, Item->GetActorLocation()) < Far) bNear = true;
        if (bNear) continue;

        if (Rule->PutBackUnseen != 0)
        {
            bool bHeld = SeenByHim(Knock.Home.GetLocation() + FVector(0., 0., 60.));
            for (const auto& Item : Knock.Bodies)
                if (!bHeld && SeenByHim(Item->GetActorLocation() + FVector(0., 0., 20.))) bHeld = true;
            if (!bHeld)
                if (const UStaticMesh* Mesh = Cluster->GetStaticMesh())
                {
                    const FBoxSphereBounds Local = Mesh->GetBounds();
                    bHeld = World->OverlapAnyTestByObjectType(Knock.Home.TransformPosition(Local.Origin), Knock.Home.GetRotation(), FCollisionObjectQueryParams(ECC_Pawn),
                        FCollisionShape::MakeBox(Local.BoxExtent * Knock.Home.GetScale3D().GetAbs()), FCollisionQueryParams(SCENE_QUERY_STAT(PalmPropBack), false));
                }
            if (bHeld)
            {
                ++PutBackHeld;
                continue;
            }
        }

        Cluster->AddInstance(Knock.Home, true);
        if (bTanksFound && TankShapes == 0 && TankClusters.Contains(Cluster)) MakeTankTarget(Cluster, Knock.Home);
        for (const auto& Item : Knock.Bodies) Item->Destroy();
        if (AActor* Light = Knock.Light.Get()) Light->SetActorHiddenInGame(false);
        ++PutBack;
        const FPropModel* Model = FindModel(Cluster);
        UE_LOG(LogTemp, Display, TEXT("PALM_PROP_BACK type=%s location=%s after_s=%.1f standing=%d"), Model ? *Model->Label.ToString() : TEXT("-"),
            *Knock.Home.GetLocation().ToCompactString(), Now - Knock.KnockedAt, Cluster->GetInstanceCount());
        Knocks.RemoveAtSwap(I);
    }
    OpenKnock = LastKnock = INDEX_NONE;
    if (Knocks.IsEmpty()) World->GetTimerManager().ClearTimer(KeepTimer);
}

int32 UPalmWorldDebris::Blast(const FVector& Where, float RadiusCm, AActor* Source, bool bGrenade)
{
    UWorld* World = GetWorld();
    if (!PropBlastOn() || !World || RadiusCm <= 1.f || Where.ContainsNaN()) return 0;
    const double Began = FPlatformTime::Seconds();
    FindClusters();
    const double Reach = RadiusCm;
    const double Now = World->GetTimeSeconds();
    const int32 Serial = ++Bursts;

    struct FNear
    {
        UHierarchicalInstancedStaticMeshComponent* Cluster;
        const FPropModel* Model;
    };
    TArray<FNear, TInlineAllocator<32>> Near;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(PalmPropBlast), false);
    for (const auto& Item : Clusters)
    {
        auto* Cluster = Item.Get();
        const FPropModel* Model = FindModel(Cluster);
        if (!Model || Cluster->GetInstanceCount() == 0) continue;
        if (FVector::DistSquared(Cluster->Bounds.Origin, Where) > FMath::Square(Cluster->Bounds.SphereRadius + Reach + 60.)) continue;
        Near.Add({Cluster, Model});
        Sight.AddIgnoredActor(Cluster->GetOwner());
    }

    const float Tall = GetDefault<UPalmPropBlastSettings>()->ShieldHeightCm;
    const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
    FVector Eye = Where;
    if (Tall > 0.f)
    {
        FHitResult Above;
        Eye.Z += World->LineTraceSingleByObjectType(Above, Where, Where + FVector(0., 0., Tall), Walls, Sight)
            ? FMath::Max(0.f, Above.Distance - 10.f) : Tall;
    }
    const auto Shielded = [&](const FVector& Foot, double Distance)
    {
        return Tall > 0.f && Distance > 60. && World->LineTraceTestByObjectType(Eye, Foot + FVector(0., 0., Tall), Walls, Sight);
    };
    FRandomStream Random(HashCombine(GetTypeHash(Where), GetTypeHash(Serial)));
    int32 Walled = 0;

    int32 Pushed = 0;
    const FVector PushFrom = Where - FVector(0., 0., 60.);
    for (const auto& Item : Detached)
    {
        AStaticMeshActor* Loose = Item.Get();
        UStaticMeshComponent* Body = Loose ? Loose->GetStaticMeshComponent() : nullptr;
        if (!Body || !Body->IsSimulatingPhysics()) continue;
        const FVector Centre = Body->GetCenterOfMass();
        const double Distance = FVector::Dist(Centre, Where);
        if (Distance > Reach) continue;
        if (Shielded(Centre, Distance)) { ++Walled; continue; }
        const float Mass = Body->GetMass();
        const float NewtonSeconds = FMath::Min(Mass * 9.f, 60.f + Mass * 3.f) * (bGrenade ? .5f : 1.f) * float(1. - Distance / Reach);
        Body->AddImpulse((Centre - PushFrom).GetSafeNormal() * NewtonSeconds * 100.f);
        ++Pushed;
    }

    const int32 Room = FMath::Clamp(DebrisHardLimit - Detached.Num(), 0, DebrisLimit);

    int32 Bodies = 0, Woken = 0;
    for (FPalmPropBlastKnock& Knock : Knocks)
    {
        const FPropModel* Model = FindModel(Knock.Cluster.Get());
        const bool bAnchored = Model && Knock.Bodies.Num() == 1 && IsAnchored(Model->Kind);
        for (const auto& Item : Knock.Bodies)
        {
            AStaticMeshActor* Lying = Item.Get();
            UStaticMeshComponent* Body = Lying ? Lying->GetStaticMeshComponent() : nullptr;
            if (!Body || Body->IsSimulatingPhysics() || Bodies >= Room) continue;
            const FVector Centre = Body->Bounds.Origin;
            const FVector Away = Centre - Where;
            const double Distance = Away.Size();
            if (Distance > Reach) continue;
            const float F = float(1. - Distance / Reach);
            if (bAnchored && F < .45f) continue;
            if (Shielded(Centre, Distance)) { ++Walled; continue; }
            SetSolid(Lying, false);
            Knock.bSolid = false;
            Knock.Grip = Knock.Bodies.Num() == 1 ? GetDefault<UPalmPropBlastSettings>()->ThrownGrip : 0.f;
            Knock.Car = nullptr;
            if (Knock.Bodies.Num() == 1)
            {
                Body->SetLinearDamping(AirDamping(MassOf(Body)));
                Body->SetAngularDamping(.3f);
            }
            ThrowLoose(Lying, 0.f, bAnchored, (Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector) * (4.f + 14.f * F) +
                FVector::UpVector * (2.f + 5.f * F)) * 100.f * MassShare(Body->GetMass()), Random);
            Hold(Lying);
            Knock.bResting = false;
            Knock.StillSince = -1.;
            Knock.Seen.Reset();
            Knock.KnockedAt = Now;
            ++Bodies;
            ++Woken;
        }
    }

    struct FFound
    {
        int32 Near, Id;
        FTransform Transform;
        FVector Away;
        double Distance;
        float F;
        AStaticMeshActor* Debris;
    };
    TArray<FFound> Found;
    int32 InSphere = 0, AnchoredKept = 0;
    for (int32 N = 0; N < Near.Num(); ++N)
    {
        auto* Cluster = Near[N].Cluster;
        const bool bAnchored = IsAnchored(Near[N].Model->Kind);
        for (int32 Id = Cluster->GetInstanceCount() - 1; Id >= 0; --Id)
        {
            FTransform Transform;
            if (!Cluster->GetInstanceTransform(Id, Transform, true)) continue;
            const FVector Away = Transform.GetLocation() + FVector(0., 0., 50.) - Where;
            const double Distance = Away.Size();
            if (Distance > Reach) continue;
            ++InSphere;
            const float F = float(1. - Distance / Reach);
            if (bAnchored && F < .45f) { ++AnchoredKept; continue; }
            if (Shielded(Transform.GetLocation(), Distance)) { ++Walled; continue; }
            Found.Add({N, Id, Transform, Away, Distance, F, nullptr});
        }
    }

    Found.Sort([](const FFound& A, const FFound& B) { return A.Distance < B.Distance; });
    const UPalmFractureLibrary* Library = World->GetSubsystem<UPalmFractureLibrary>();
    int32 Take = 0;
    for (; Take < Found.Num() && Bodies < Room; ++Take)
    {
        const auto* Shards = Library ? Library->Find(Near[Found[Take].Near].Model->Label) : nullptr;
        Bodies += Shards && Shards->Num() >= 2 ? Shards->Num() : 1;
    }
    const int32 OverCap = Found.Num() - Take;
    Found.SetNum(Take);

    for (FFound& Prop : Found)
        Prop.Debris = SpawnLoose(World, Near[Prop.Near].Cluster, Prop.Transform, Near[Prop.Near].Model->Label);
    for (int32 N = 0; N < Near.Num(); ++N)
    {
        TArray<int32> Ids;
        for (const FFound& Prop : Found)
            if (Prop.Near == N && Prop.Debris) Ids.Add(Prop.Id);
        if (Ids.IsEmpty()) continue;
        Ids.Sort(TGreater<int32>());
        if (Near[N].Cluster->RemoveInstances(Ids, true)) continue;
        for (FFound& Prop : Found)
            if (Prop.Near == N && Prop.Debris)
            {
                Prop.Debris->Destroy();
                Prop.Debris = nullptr;
            }
    }

    int32 Thrown = 0, Split = 0, Sounded = 0;
    auto* Effects = World->GetSubsystem<UPalmImpactFeedback>();
    for (const FFound& Prop : Found)
    {
        if (!Prop.Debris) continue;
        const FPropModel* Model = Near[Prop.Near].Model;
        const FPropResponse& Setting = Response(Model->Kind);
        const FVector Out = Prop.Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
        const float Speed = (4.f + 14.f * Prop.F) * 100.f;
        const float Share = MassShare(Setting.Mass);
        BeginKnock(Near[Prop.Near].Cluster, Prop.Transform);

        if (FPalmPropFracture::TrySplit(Prop.Debris, Model->Label, Out, Speed, false)) ++Split;
        else
        {
            ThrowLoose(Prop.Debris, Setting.Mass, IsAnchored(Model->Kind), (Out * Speed + FVector::UpVector * (2.f + 5.f * Prop.F) * 100.f) * Share, Random);
            Track(Prop.Debris);
            if (Knocks.IsValidIndex(OpenKnock)) Knocks[OpenKnock].Grip = GetDefault<UPalmPropBlastSettings>()->ThrownGrip;
        }
        EndKnock();
        ++Thrown;
        const FVector Foot = Prop.Transform.GetLocation();
        if (Model->Kind == EStreetProp::Lamp) ExtinguishFixture(World, Foot);

        if (Effects && Sounded++ < 6) Effects->PropBreak(Foot + FVector(0., 0., 50.), -Out, Speed, Setting.Material);
        UE_LOG(LogTemp, Display, TEXT("PALM_PROP_BREAK type=%s location=%s normal_speed=%.0f remaining=%d point=0 blast=%d"),
            *Model->Label.ToString(), *Foot.ToCompactString(), Speed * Share, Near[Prop.Near].Cluster->GetInstanceCount(), Serial);
    }

    int32 TanksLit = 0;
    if (bTanksFound)
    {
        const UPalmPropBlastSettings* TankRule = GetDefault<UPalmPropBlastSettings>();
        for (const auto& Item : TankClusters)
        {
            auto* Cluster = Item.Get();
            if (!Cluster) continue;
            for (int32 Id = Cluster->GetInstanceCount() - 1; Id >= 0; --Id)
            {
                FTransform Transform;
                if (!Cluster->GetInstanceTransform(Id, Transform, true)) continue;
                const double Distance = FVector::Dist(Transform.GetLocation() + FVector(0., 0., 50.), Where);
                if (Distance > Reach || Shielded(Transform.GetLocation(), Distance)) continue;
                FPalmPropBlastTank& Tank = TankAt(Cluster, Transform.GetLocation());
                if (Tank.bBurst) continue;
                const double Due = Now + TankRule->ExplosiveDelay + .25 * (Distance / Reach);
                if (Tank.BlowAt < 0. || Due < Tank.BlowAt)
                {
                    Tank.BlowAt = Due;
                    Tank.bBullet = false;
                    Tank.Link = TankLink;
                }
                ++TanksLit;
            }
        }
        if (TanksLit > 0 && !World->GetTimerManager().IsTimerActive(TankTimer))
            World->GetTimerManager().SetTimer(TankTimer, this, &UPalmWorldDebris::TankTick, .04f, true);
        TankLink = 0;
    }

    int32 FuThrown = 0, FuOverCap = 0;
    if (FPalmBeachProps::On(World))
    {
        TArray<FPalmBeachPropStanding> FuStanding;
        TArray<UPrimitiveComponent*> FuNoShield;
        FPalmBeachProps::StandingNear(World, Where, Reach, FuStanding, FuNoShield);

        for (UPrimitiveComponent* Piece : FuNoShield) Sight.AddIgnoredComponent(Piece);
        for (const FPalmBeachPropStanding& Piece : FuStanding)
        {
            float FuThreshold = 0.f, FuTransfer = 0.f, FuSpin = 0.f;
            int32 FuSurface = 0;
            bool bFuAnchored = false;
            if (!FPalmWorldDamage::ClassNumbers(Piece.Class, FuThreshold, FuTransfer, FuSpin, FuSurface, bFuAnchored)) continue;
            const FVector Away = Piece.Foot + FVector(0., 0., 50.) - Where;
            const double Distance = Away.Size();
            const float F = float(1. - Distance / Reach);
            ++InSphere;
            if (bFuAnchored && F < .45f) { ++AnchoredKept; continue; }
            if (Shielded(Piece.Foot, Distance)) { ++Walled; continue; }
            if (Bodies >= Room) { ++FuOverCap; continue; }
            AStaticMeshActor* Debris = FPalmBeachProps::Loosen(World, Piece);
            if (!Debris) continue;
            const FVector Out = Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
            const float Speed = (4.f + 14.f * F) * 100.f;
            const float Mass = MassOf(Debris->GetStaticMeshComponent());
            BeginKnock(nullptr, Debris->GetActorTransform());
            ThrowLoose(Debris, Mass, bFuAnchored, (Out * Speed + FVector::UpVector * (2.f + 5.f * F) * 100.f) * MassShare(Mass), Random);
            Track(Debris);
            if (Knocks.IsValidIndex(OpenKnock)) Knocks[OpenKnock].Grip = GetDefault<UPalmPropBlastSettings>()->ThrownGrip;
            EndKnock();
            ++Bodies;
            ++Thrown;
            ++FuThrown;
            if (Effects && Sounded++ < 6) Effects->PropBreak(Piece.Foot + FVector(0., 0., 50.), -Out, Speed, static_cast<EPalmDebrisSurface>(FuSurface), Debris->GetStaticMeshComponent());
            UE_LOG(LogTemp, Display, TEXT("PALM_PROP_BREAK type=%s location=%s normal_speed=%.0f remaining=-1 point=0 blast=%d"),
                *Piece.Label.ToString(), *Piece.Foot.ToCompactString(), Speed * MassShare(Mass), Serial);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_FU blast n=%d at=%s radius=%.0f standing_in_reach=%d thrown=%d over_cap=%d"), Serial, *Where.ToCompactString(), RadiusCm,
            FuStanding.Num(), FuThrown, FuOverCap);
    }

    LastWhere = Where;
    LastFound = InSphere;
    LastThrown = Thrown;
    LastSplit = Split;
    LastPushed = Pushed;
    LastMs = (FPlatformTime::Seconds() - Began) * 1000.;
    WorstMs = FMath::Max(WorstMs, LastMs);
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_BLAST n=%d value=%d at=%s radius=%.0f grenade=%d in_sphere=%d thrown=%d split=%d anchored_kept=%d shielded=%d over_cap=%d pushed=%d woken=%d simulating=%d out_of_place=%d ms=%.2f tanks_lit=%d"),
        Serial, CVarPalmPropBlast.GetValueOnGameThread(), *Where.ToCompactString(), RadiusCm, bGrenade ? 1 : 0, InSphere, Thrown, Split, AnchoredKept,
        Walled, OverCap, Pushed, Woken, Detached.Num(), Knocks.Num(), LastMs, TanksLit);
    return Thrown;
}

FString UPalmWorldDebris::PropBlastStatus(const UObject* WorldContext)
{
    UPalmWorldDebris* Self = DebrisOf(WorldContext);
    if (!Self) return TEXT("none");
    Self->FindClusters();
    int32 Standing = 0, Simulating = 0, Moving = 0, Lying = 0, Bodies = 0;
    for (const auto& Item : Self->Clusters)
        if (const auto* Cluster = Item.Get()) Standing += Cluster->GetInstanceCount();
    for (const auto& Item : Self->Detached)
        if (const AStaticMeshActor* Loose = Item.Get())
        {
            ++Simulating;
            if (!LiesStill(Loose)) ++Moving;
        }
    for (const FPalmPropBlastKnock& Knock : Self->Knocks)
    {
        if (Knock.bResting) ++Lying;
        for (const auto& Item : Knock.Bodies)
            if (Item.IsValid()) ++Bodies;
    }
    int32 Solid = 0;
    for (const FPalmPropBlastKnock& Knock : Self->Knocks)
        if (Knock.bSolid) ++Solid;
    int32 TanksStanding = 0;
    for (const auto& Item : Self->TankClusters)
        if (const auto* Cluster = Item.Get()) TanksStanding += Cluster->GetInstanceCount();
    return FString::Printf(TEXT("value=%d clusters=%d standing=%d simulating=%d moving=%d out_of_place=%d resting=%d bodies=%d put_back=%d tracked=%d bursts=%d last_at=%.1f;%.1f;%.1f last_in_sphere=%d last_thrown=%d last_split=%d last_pushed=%d last_ms=%.3f worst_ms=%.3f solid_var=%d floor_var=%d solid=%d shoved=%d knocked=%d moved_out=%d lifted=%d seated=%d tanks=%d exploded=%d yielding=%d yielded=%d bumper=%d back_held=%d"),
        CVarPalmPropBlast.GetValueOnGameThread(), Self->Clusters.Num(), Standing, Simulating, Moving, Self->Knocks.Num(), Lying, Bodies, Self->PutBack,
        Self->Tracked, Self->Bursts, Self->LastWhere.X, Self->LastWhere.Y, Self->LastWhere.Z, Self->LastFound, Self->LastThrown, Self->LastSplit,
        Self->LastPushed, Self->LastMs, Self->WorstMs, CVarPalmPropSolid.GetValueOnGameThread(), CVarPalmPropFloor.GetValueOnGameThread(), Solid,
        Self->Shoved, Self->Knocked, Self->Evicted, Self->Lifted, Self->Seated, TanksStanding, Self->Exploded, Self->Yielding, Self->Yielded, Self->BumperKnocks, Self->PutBackHeld);
}

FString UPalmWorldDebris::PropBlastStanding(const UObject* WorldContext, FVector Center, float RadiusCm)
{
    UPalmWorldDebris* Self = DebrisOf(WorldContext);
    FString Out;
    if (!Self) return Out;
    Self->FindClusters();
    for (const auto& Item : Self->Clusters)
    {
        const auto* Cluster = Item.Get();
        const FPropModel* Model = FindModel(Cluster);
        if (!Model) continue;
        for (int32 Id = 0; Id < Cluster->GetInstanceCount(); ++Id)
        {
            FTransform Transform;
            if (!Cluster->GetInstanceTransform(Id, Transform, true)) continue;
            const FVector At = Transform.GetLocation();
            if (RadiusCm > 0.f && FVector::DistSquared(At, Center) > FMath::Square(double(RadiusCm))) continue;
            Out += FString::Printf(TEXT("%s %.1f %.1f %.1f\n"), *Model->Label.ToString(), At.X, At.Y, At.Z);
        }
    }
    return Out;
}

FString UPalmWorldDebris::PropBlastLoose(const UObject* WorldContext)
{
    UPalmWorldDebris* Self = DebrisOf(WorldContext);
    FString Out;
    if (!Self) return Out;
    for (const FPalmPropBlastKnock& Knock : Self->Knocks)
    {
        const FPropModel* Model = FindModel(Knock.Cluster.Get());
        const FVector Home = Knock.Home.GetLocation();
        for (const auto& Item : Knock.Bodies)
        {
            const AStaticMeshActor* Actor = Item.Get();
            const UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
            if (!Body) continue;
            if (!Model) Model = ModelOfLoose(Actor);
            const bool bLive = Body->IsSimulatingPhysics();
            const FVector At = Body->Bounds.Origin;
            Out += FString::Printf(TEXT("%s %s %.1f %.1f %.1f %.1f %.2f %.1f %.1f %.1f\n"),
                !bLive ? (Knock.bSolid ? TEXT("solid") : TEXT("resting")) : LiesStill(Actor) ? TEXT("still") : TEXT("moving"), Model ? *Model->Label.ToString() : TEXT("-"),
                At.X, At.Y, At.Z, bLive ? Body->GetPhysicsLinearVelocity().Size() : 0., Self->GetWorld()->GetTimeSeconds() - Knock.KnockedAt, Home.X, Home.Y, Home.Z);
        }
    }
    return Out;
}

int32 UPalmWorldDebris::PropBlastTest(const UObject* WorldContext, FVector Where, float RadiusCm, bool bGrenade)
{
    UPalmWorldDebris* Self = DebrisOf(WorldContext);
    return Self ? Self->Blast(Where, RadiusCm, nullptr, bGrenade) : 0;
}

void UPalmWorldDebris::FindTanks()
{
    if (bTanksFound) return;
    bTanksFound = true;
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    CharMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    int32 Standing = 0;
    FString Places;
    for (TActorIterator<APalmWorldInstances> It(GetWorld()); It; ++It)
    {
        auto* Cluster = It->Instances.Get();
        const UStaticMesh* Mesh = Cluster ? Cluster->GetStaticMesh() : nullptr;
        if (!Mesh || Mesh->GetName() != Rule->ExplosiveModel) continue;
        TankClusters.Add(Cluster);
        const UBodySetup* Setup = Mesh->GetBodySetup();
        TankShapes = Setup ? Setup->AggGeom.GetElementCount() : 0;

        if (TankShapes > 0)
        {
            It->SetActorEnableCollision(true);
            Cluster->SetCollisionObjectType(ECC_Destructible);
            Cluster->SetCollisionResponseToAllChannels(ECR_Ignore);
            Cluster->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
            Cluster->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        }
        else It->SetActorEnableCollision(true);
        for (int32 Id = 0; Id < Cluster->GetInstanceCount(); ++Id)
        {
            FTransform Transform;
            if (!Cluster->GetInstanceTransform(Id, Transform, true)) continue;
            ++Standing;
            Places += FString::Printf(TEXT(" %.0f;%.0f;%.0f"), Transform.GetLocation().X, Transform.GetLocation().Y, Transform.GetLocation().Z);

            if (TankShapes == 0) MakeTankTarget(Cluster, Transform);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_PROPBLAST explosive=1 model=%s standing=%d clusters=%d shapes=%d bullet_boxes=%d health=%.0f delay_s=%.2f wreck_kg=%.0f burnt=%d swap_s=%.2f at=%s"),
        *Rule->ExplosiveModel, Standing, TankClusters.Num(), TankShapes, TankTargets.Num(), Rule->ExplosiveHealth, Rule->ExplosiveDelay, Rule->ExplosiveKg,
        CharMaterial ? 1 : 0, Rule->ExplosiveSwapDelay, *Places);
}

void UPalmWorldDebris::MakeTankTarget(UHierarchicalInstancedStaticMeshComponent* Cluster, const FTransform& Home)
{
    AActor* Owner = Cluster ? Cluster->GetOwner() : nullptr;
    const UStaticMesh* Mesh = Cluster ? Cluster->GetStaticMesh() : nullptr;
    if (!Owner || !Mesh) return;
    const FBoxSphereBounds Local = Mesh->GetBounds();
    UBoxComponent* Box = NewObject<UBoxComponent>(Owner, NAME_None, RF_Transient);
    Box->SetMobility(EComponentMobility::Movable);

    Box->SetBoxExtent(Local.BoxExtent * Home.GetScale3D().GetAbs() + FVector(6.), false);
    Box->SetCollisionObjectType(ECC_Destructible);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCanEverAffectNavigation(false);
    Box->SetGenerateOverlapEvents(false);
    Box->SetHiddenInGame(true);
    Box->SetWorldLocationAndRotation(Home.TransformPosition(Local.Origin), Home.GetRotation());
    Box->RegisterComponent();
    TankTargets.Add({Box, Cluster, Home.GetLocation()});
}

FPalmPropBlastTank& UPalmWorldDebris::TankAt(UHierarchicalInstancedStaticMeshComponent* Cluster, const FVector& Foot)
{
    for (FPalmPropBlastTank& Tank : Tanks)
        if (Tank.Cluster.Get() == Cluster && Tank.Foot.Equals(Foot, 2.)) return Tank;
    FPalmPropBlastTank& Tank = Tanks.AddDefaulted_GetRef();
    Tank.Cluster = Cluster;
    Tank.Foot = Foot;
    Tank.Health = GetDefault<UPalmPropBlastSettings>()->ExplosiveHealth;
    return Tank;
}

bool UPalmWorldDebris::TankHit(const FHitResult& Hit, float Damage)
{
    if (!bTanksFound || !PropBlastOn()) return false;
    const UPrimitiveComponent* Met = Hit.GetComponent();
    auto* Cluster = Cast<UHierarchicalInstancedStaticMeshComponent>(Hit.GetComponent());
    FVector Foot = FVector::ZeroVector;
    if (Cluster && TankClusters.Contains(Cluster))
    {
        FTransform Transform;
        if (Hit.Item < 0 || !Cluster->GetInstanceTransform(Hit.Item, Transform, true)) return true;
        Foot = Transform.GetLocation();
    }
    else
    {
        Cluster = nullptr;
        for (const FPalmPropBlastTarget& Target : TankTargets)
            if (Met && Target.Box.Get() == Met)
            {
                Cluster = Target.Cluster.Get();
                Foot = Target.Foot;
            }
        if (!Cluster) return false;
    }
    UWorld* World = GetWorld();
    FPalmPropBlastTank& Tank = TankAt(Cluster, Foot);
    Tank.Health -= Damage;
    if (Tank.Health <= 0.f && Tank.BlowAt < 0.)
    {
        Tank.BlowAt = World->GetTimeSeconds() + .06;
        Tank.bBullet = true;
        Tank.Link = 0;
        if (!World->GetTimerManager().IsTimerActive(TankTimer)) World->GetTimerManager().SetTimer(TankTimer, this, &UPalmWorldDebris::TankTick, .04f, true);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_TANK hit damage=%.0f health=%.0f at=%s"), Damage, FMath::Max(0.f, Tank.Health), *Tank.Foot.ToCompactString());
    return true;
}

void UPalmWorldDebris::TankTick()
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();
    bool bWaiting = false;
    for (int32 I = Tanks.Num() - 1; I >= 0; --I)
    {
        if (Tanks[I].BlowAt < 0.) continue;
        if (Tanks[I].BlowAt > Now) { bWaiting = true; continue; }

        const float SwapDelay = GetDefault<UPalmPropBlastSettings>()->ExplosiveSwapDelay;
        if (SwapDelay > 0.f && !Tanks[I].bBurst && PropBlastOn())
        {
            Tanks[I].bBurst = true;
            Tanks[I].BlowAt = Now + SwapDelay;
            const FPalmPropBlastTank Tank = Tanks[I];
            bool bStands = false;
            if (auto* Cluster = Tank.Cluster.Get())
                for (int32 Id = Cluster->GetInstanceCount() - 1; Id >= 0 && !bStands; --Id)
                {
                    FTransform Transform;
                    bStands = Cluster->GetInstanceTransform(Id, Transform, true) && Transform.GetLocation().Equals(Tank.Foot, 2.);
                }
            if (!bStands)
            {
                Tanks.RemoveAtSwap(I);
                continue;
            }

            for (int32 T = TankTargets.Num() - 1; T >= 0; --T)
                if (TankTargets[T].Cluster.Get() == Tank.Cluster.Get() && TankTargets[T].Foot.Equals(Tank.Foot, 2.))
                {
                    if (UPrimitiveComponent* Box = TankTargets[T].Box.Get()) Box->DestroyComponent();
                    TankTargets.RemoveAtSwap(T);
                }
            const bool bMade = BurstTank(Tank, Tank.Foot);
            UE_LOG(LogTemp, Display, TEXT("PALM_PROP_TANK burst by=%s link=%d at=%s wreck_in_s=%.2f burst=%d"), Tank.bBullet ? TEXT("bullets") : TEXT("burst"), Tank.Link,
                *Tank.Foot.ToCompactString(), SwapDelay, bMade ? 1 : 0);
            bWaiting = true;
            continue;
        }
        const FPalmPropBlastTank Tank = Tanks[I];
        Tanks.RemoveAtSwap(I);
        if (PropBlastOn()) BlowTank(Tank);
    }
    if (!bWaiting) World->GetTimerManager().ClearTimer(TankTimer);
}

bool UPalmWorldDebris::BurstTank(const FPalmPropBlastTank& Tank, const FVector& Foot)
{
    UWorld* World = GetWorld();
    if (!World) return false;
    TankLink = Tank.Link + 1;
    AGulfCharacter* Hero = Cast<AGulfCharacter>(UGameplayStatics::GetPlayerCharacter(World, 0));
    if (!Hero)
        for (TActorIterator<AGulfCharacter> It(World); It && !Hero; ++It) Hero = *It;
    if (Hero) APalmArcadeProjectile::Launch(Hero, Foot + FVector(0., 0., 70.), FVector(0., 0., -1.), false);
    return Hero != nullptr;
}

void UPalmWorldDebris::BlowTank(const FPalmPropBlastTank& Tank)
{
    UWorld* World = GetWorld();
    auto* Cluster = Tank.Cluster.Get();
    if (!World || !Cluster) return;
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    int32 Id = INDEX_NONE;
    FTransform Home;
    for (int32 I = Cluster->GetInstanceCount() - 1; I >= 0 && Id == INDEX_NONE; --I)
    {
        FTransform Transform;
        if (Cluster->GetInstanceTransform(I, Transform, true) && Transform.GetLocation().Equals(Tank.Foot, 2.))
        {
            Id = I;
            Home = Transform;
        }
    }
    if (Id == INDEX_NONE) return;
    for (int32 T = TankTargets.Num() - 1; T >= 0; --T)
        if (TankTargets[T].Cluster.Get() == Cluster && TankTargets[T].Foot.Equals(Tank.Foot, 2.))
        {
            if (UPrimitiveComponent* Box = TankTargets[T].Box.Get()) Box->DestroyComponent();
            TankTargets.RemoveAtSwap(T);
        }

    AStaticMeshActor* Wreck = SpawnLoose(World, Cluster, Home, TankTag);
    if (!Wreck) return;
    if (!Cluster->RemoveInstance(Id))
    {
        Wreck->Destroy();
        return;
    }
    UStaticMeshComponent* Body = Wreck->GetStaticMeshComponent();
    if (CharMaterial)
        for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
            if (UMaterialInstanceDynamic* Burnt = UMaterialInstanceDynamic::Create(CharMaterial, Wreck))
            {
                Burnt->SetVectorParameterValue(TEXT("Color"), FLinearColor(.012f, .011f, .010f));
                Body->SetMaterial(Slot, Burnt);
            }
    BeginKnock(Cluster, Home);
    FRandomStream Random(GetTypeHash(Tank.Foot));
    if (TankShapes > 0)
    {

        ThrowLoose(Wreck, Rule->ExplosiveKg, true, FVector(Random.FRandRange(-80.f, 80.f), Random.FRandRange(-80.f, 80.f), 320.f), Random);
        Track(Wreck);
        if (Knocks.IsValidIndex(OpenKnock)) Knocks[OpenKnock].Grip = Rule->ThrownGrip;
    }
    else if (Knocks.IsValidIndex(OpenKnock))
    {

        const FVector Half = Cluster->GetStaticMesh()->GetBounds().BoxExtent * Home.GetScale3D().GetAbs();
        Wreck->SetActorLocationAndRotation(Home.GetLocation() + FVector(0., 0., Half.Y * .6), (Home.GetRotation() * FQuat(FVector::ForwardVector, FMath::DegreesToRadians(82.f))).Rotator());
        Knocks[OpenKnock].Bodies.AddUnique(Wreck);
    }
    EndKnock();
    ++Exploded;

    const bool bMade = Tank.bBurst || BurstTank(Tank, Home.GetLocation());
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_EXPLODE n=%d model=%s by=%s link=%d at=%s standing_left=%d wreck=%s burst=%d order=%s"), Exploded, *Rule->ExplosiveModel,
        Tank.bBullet ? TEXT("bullets") : TEXT("burst"), Tank.Link, *Home.GetLocation().ToCompactString(), Cluster->GetInstanceCount(),
        TankShapes > 0 ? TEXT("thrown") : TEXT("laid"), bMade ? 1 : 0, Tank.bBurst ? TEXT("burst-first") : TEXT("wreck-first"));
}

bool UPalmWorldDebris::SeenByHim(const FVector& Place) const
{
    const UWorld* World = GetWorld();
    const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
    const APlayerCameraManager* Camera = Player ? Player->PlayerCameraManager.Get() : nullptr;
    if (!Camera) return false;
    const FVector Eye = Camera->GetCameraLocation();
    const FVector To = Place - Eye;
    const double Far = To.Size();
    if (Far < 1. || Far > 60000.) return Far < 1.;

    const double HalfAngle = FMath::DegreesToRadians(double(Camera->GetFOVAngle()) * .5 + 9.);
    if (FVector::DotProduct(Camera->GetCameraRotation().Vector(), To / Far) < FMath::Cos(HalfAngle)) return false;
    FHitResult Wall;
    return !World->LineTraceSingleByObjectType(Wall, Eye, Place, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmPropSeen), false))
        || Wall.Distance > Far - 150.;
}

FPalmPropBlastKnock* UPalmWorldDebris::KnockOf(const AStaticMeshActor* Actor)
{
    for (FPalmPropBlastKnock& Knock : Knocks)
        for (const auto& Item : Knock.Bodies)
            if (Item.Get() == Actor) return &Knock;
    return nullptr;
}

void UPalmWorldDebris::Rouse(FPalmPropBlastKnock& Knock, AStaticMeshActor* Actor, const FVector& Velocity, const FVector& SpinRadians)
{
    UStaticMeshComponent* Body = Actor->GetStaticMeshComponent();
    Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
    if (!Body->IsSimulatingPhysics()) Body->SetSimulatePhysics(true);
    Body->SetPhysicsLinearVelocity(Velocity);
    Body->SetPhysicsAngularVelocityInRadians(SpinRadians);
    Hold(Actor);
    Knock.bResting = Knock.bSolid = Knock.bShovePending = false;
    Knock.StillSince = -1.;
    Knock.Seen.Reset();
    Knock.KnockedAt = GetWorld()->GetTimeSeconds();
}

void UPalmWorldDebris::SayState()
{
    FindClusters();
    int32 Standing = 0;
    for (const auto& Item : Clusters)
        if (const auto* Cluster = Item.Get()) Standing += Cluster->GetInstanceCount();
    UE_LOG(LogTemp, Display, TEXT("PALM_PROPBLAST state=%s standing=%d at_start=%d cleared_by_others=%d clusters=%d solid=%d floor=%d"),
        PropBlastOn() ? TEXT("on") : TEXT("off"), Standing, StandingAtStart, StandingAtStart - Standing - Knocks.Num(), Clusters.Num(),
        CVarPalmPropSolid.GetValueOnGameThread(), CVarPalmPropFloor.GetValueOnGameThread());
}

void UPalmWorldDebris::OnLooseHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
    if (!SolidOn()) return;
    const ACharacter* Walker = Cast<ACharacter>(OtherActor);
    auto* Body = Cast<UStaticMeshComponent>(HitComponent);
    auto* Actor = Body ? Cast<AStaticMeshActor>(Body->GetOwner()) : nullptr;
    if (!Walker || !Actor || Body->IsSimulatingPhysics()) return;
    FPalmPropBlastKnock* Knock = KnockOf(Actor);
    if (!Knock || Knock->bShovePending) return;
    if (MassOf(Body) > GetDefault<UPalmPropBlastSettings>()->ShoveMaxKg) return;

    const FVector Push = (-Hit.ImpactNormal).GetSafeNormal2D();
    const FVector Pace = Walker->GetVelocity();
    const UCharacterMovementComponent* Legs = Walker->GetCharacterMovement();
    const FVector Wish = Legs ? Legs->GetCurrentAcceleration() : FVector::ZeroVector;
    FVector Along = Pace.Size2D() > 30. ? Pace.GetSafeNormal2D() : Wish.GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along = Push;
    if (Along.IsNearlyZero()) Along = Walker->GetActorForwardVector().GetSafeNormal2D();
    const float Stride = FMath::Max(float(Pace.Size2D()), Legs && !Wish.IsNearlyZero() ? Legs->GetMaxSpeed() : 0.f);
    const float Speed = FMath::Clamp(Stride * 1.25f, 160.f, 560.f);
    const FVector Side(-Along.Y, Along.X, 0.);
    const double Off = FVector::DotProduct(Body->Bounds.Origin - Walker->GetActorLocation(), Side);
    const double Sign = FMath::Abs(Off) > 8. ? FMath::Sign(Off) : (Shoved & 1 ? 1. : -1.);
    const FVector Go = (Along * .77 + Side * (Sign * .64)).GetSafeNormal2D();
    FPalmPropBlastShove& Shove = Shoves.AddDefaulted_GetRef();
    Shove.Body = Actor;
    Shove.Velocity = Go * Speed + FVector::UpVector * FMath::Clamp(Speed * .15f, 15.f, 60.f);
    Shove.Spin = FVector::CrossProduct(FVector::UpVector, Go) * FMath::Min(5.f, Speed * .008f);
    Shove.MoverSpeed = Stride;
    Shove.bHero = Walker->IsPlayerControlled();
    Shove.Mover = OtherActor;
    Knock->bShovePending = true;
    if (Shoves.Num() == 1) GetWorld()->GetTimerManager().SetTimerForNextTick(this, &UPalmWorldDebris::ApplyShoves);
}

void UPalmWorldDebris::ApplyShoves()
{
    const TArray<FPalmPropBlastShove> Due = MoveTemp(Shoves);
    Shoves.Reset();
    for (const FPalmPropBlastShove& Shove : Due)
    {
        AStaticMeshActor* Actor = Shove.Body.Get();
        FPalmPropBlastKnock* Knock = Actor ? KnockOf(Actor) : nullptr;
        if (!Knock) continue;
        Knock->bShovePending = false;
        UStaticMeshComponent* Body = Actor->GetStaticMeshComponent();
        if (!Body || Body->IsSimulatingPhysics() || !SolidOn()) continue;
        Body->SetLinearDamping(.34f);
        Body->SetAngularDamping(.85f);
        Rouse(*Knock, Actor, Shove.Velocity, Shove.Spin);
        Knock->Grip = 400.f;
        Knock->Car = Shove.Mover;
        if (const AActor* Mover = Shove.Mover.Get()) Knock->CarAt = Mover->GetActorLocation();
        ++Shoved;
        const FPropModel* Model = ModelOfLoose(Actor);
        UE_LOG(LogTemp, Display, TEXT("PALM_PROP_SHOVE n=%d by=%s type=%s kg=%.0f pace=%.0f speed=%.0f at=%s"), Shoved, Shove.bHero ? TEXT("hero") : TEXT("walker"),
            Model ? *Model->Label.ToString() : TEXT("-"), MassOf(Body), Shove.MoverSpeed, float(Shove.Velocity.Size2D()), *Actor->GetActorLocation().ToCompactString());
    }
}

int32 UPalmWorldDebris::KnockLoose(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle)
{
    return KnockBody(Cast<AStaticMeshActor>(Hit.GetActor()), Hit.ImpactNormal, Velocity, ClosingSpeedCm, Vehicle, false);
}

int32 UPalmWorldDebris::KnockBody(AStaticMeshActor* Actor, const FVector& Normal, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle, bool bBumper)
{
    if (!SolidOn()) return -1;
    if (!Actor || !Actor->ActorHasTag(LooseTag)) return -1;
    UStaticMeshComponent* Body = Actor->GetStaticMeshComponent();
    FPalmPropBlastKnock* Knock = KnockOf(Actor);
    if (!Knock || !Body) return -1;
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    const double Now = GetWorld()->GetTimeSeconds();
    const float Mass = MassOf(Body);
    const FPropModel* Model = ModelOfLoose(Actor);
    const float Need = Mass > Rule->ShoveMaxKg ? (Model ? Response(Model->Kind).Threshold : 400.f) * Rule->LyingThresholdShare : 0.f;
    bool bPressed = false;
    if (ClosingSpeedCm < Need)
    {
        if (!bBumper)
        {
            if (Knock->PressedLast < 0. || Now - Knock->PressedLast > .35) Knock->PressedSince = Now;
            Knock->PressedLast = Now;
            if (Now - Knock->PressedSince < Rule->PressSeconds) return 0;
        }
        bPressed = true;
    }
    Knock->PressedSince = Knock->PressedLast = -1.;
    FVector Along = Velocity.GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along = (-Normal).GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along = Vehicle->GetActorForwardVector().GetSafeNormal2D();
    const float CarSpeed = FMath::Max(float(Velocity.Size2D()), ClosingSpeedCm);
    const float Share = FMath::Clamp(.55f + 14.f / FMath::Max(Mass, 1.f), .6f, 1.15f);
    const float Go = bPressed ? FMath::Max(CarSpeed, 140.f) : FMath::Clamp(CarSpeed * Share, 60.f, 2400.f);
    const bool bLight = Mass < 10.f;
    const FVector Side(-Along.Y, Along.X, 0.);
    const double Off = FVector::DotProduct(Body->Bounds.Origin - Vehicle->GetActorLocation(), Side);
    const double Sign = FMath::Abs(Off) > 12. ? FMath::Sign(Off) : (Knocked & 1 ? 1. : -1.);
    const FVector Out = Along * Go + Side * (Sign * Go * (bLight ? .34 : .22)) + FVector::UpVector * FMath::Clamp(Go * (bLight ? .22f : .08f), 15.f, 420.f);
    Body->SetLinearDamping(.2f);
    Body->SetAngularDamping(.5f);
    Rouse(*Knock, Actor, Out, FVector::CrossProduct(FVector::UpVector, Along) * FMath::Min(7.f, Go * .01f * (bLight ? .9f : .35f)));
    Knock->Grip = 650.f;
    Knock->Car = Vehicle;
    Knock->CarAt = Vehicle->GetActorLocation();
    Knock->Yield = nullptr;
    ++Knocked;
    if (bBumper) ++BumperKnocks;
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_KNOCK n=%d by=%s type=%s kg=%.0f closing=%.0f car=%.0f need=%.0f pressed=%d launch=%.0f at=%s"), Knocked, bBumper ? TEXT("traffic") : TEXT("car"),
        Model ? *Model->Label.ToString() : TEXT("-"), Mass, ClosingSpeedCm, CarSpeed, Need, bPressed ? 1 : 0, Go, *Actor->GetActorLocation().ToCompactString());
    return 1;
}

bool UPalmWorldDebris::FloorUnder(const FVector& From, const FVector& To, FHitResult& Out) const
{
    UWorld* World = GetWorld();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmPropFloor), false);
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    for (int32 Try = 0; World && Try < 4; ++Try)
    {
        if (!World->LineTraceSingleByObjectType(Out, From, To, Static, Params)) return false;
        if (!Cast<APalmWorldInstances>(Out.GetActor())) return Out.ImpactNormal.Z > .7f;
        Params.AddIgnoredActor(Out.GetActor());
    }
    return false;
}

void UPalmWorldDebris::SeatShard(AStaticMeshActor* Piece)
{
    if (!FloorOn()) return;
    UStaticMeshComponent* Body = Piece ? Piece->GetStaticMeshComponent() : nullptr;
    if (!Body) return;
    FVector LowAt = FVector::ZeroVector;
    const double Low = LowestPoint(Body, LowAt);
    FHitResult Floor;
    const double Top = Body->Bounds.Origin.Z + Body->Bounds.BoxExtent.Z;
    if (FloorUnder(FVector(LowAt.X, LowAt.Y, Top + 40.), FVector(LowAt.X, LowAt.Y, Low - 60.), Floor))
    {
        const double Gap = Low - Floor.ImpactPoint.Z;
        if (Gap < 1.) Body->AddWorldOffset(FVector(0., 0., 1. - Gap), false, nullptr, ETeleportType::TeleportPhysics);
        if (Gap < 12.)
        {
            FVector Start = Body->GetPhysicsLinearVelocity();
            if (Start.Z < 40.)
            {
                Start.Z = 40.;
                Body->SetPhysicsLinearVelocity(Start);
            }
        }
        ++Seated;
    }

    UBoxComponent* Plate = NewObject<UBoxComponent>(Piece, TEXT("PalmPropFloorPlate"), RF_Transient);
    Plate->SetMobility(EComponentMobility::Movable);
    Plate->SetBoxExtent(FVector(45., 45., 10.), false);
    Plate->SetCollisionObjectType(ECC_WorldStatic);
    Plate->SetCollisionResponseToAllChannels(ECR_Ignore);
    Plate->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    Plate->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Plate->SetCanEverAffectNavigation(false);
    Plate->SetGenerateOverlapEvents(false);
    Plate->SetHiddenInGame(true);
    const FVector Centre = Body->Bounds.Origin;
    FHitResult Under;
    const double PlateZ = FloorUnder(FVector(Centre.X, Centre.Y, Top + 40.), FVector(Centre.X, Centre.Y, Centre.Z - 400.), Under) ? Under.ImpactPoint.Z : Centre.Z - 400.;
    Plate->SetWorldLocationAndRotation(FVector(Centre.X, Centre.Y, PlateZ - 10.), FQuat::Identity);
    Plate->RegisterComponent();
}

void UPalmWorldDebris::LayPlate(AStaticMeshActor* Piece)
{
    UStaticMeshComponent* Body = Piece ? Piece->GetStaticMeshComponent() : nullptr;
    if (!Body || Piece->ActorHasTag(PlatedTag) || Piece->ActorHasTag(ShardTag)) return;
    const FVector Centre = Body->Bounds.Origin;
    const double Top = Centre.Z + Body->Bounds.BoxExtent.Z;

    const double Half = FMath::Clamp(FMath::Max(Body->Bounds.BoxExtent.X, Body->Bounds.BoxExtent.Y) + 25., 45., 80.);
    UBoxComponent* Plate = NewObject<UBoxComponent>(Piece, TEXT("PalmPropFloorPlate"), RF_Transient);
    Plate->SetMobility(EComponentMobility::Movable);
    Plate->SetBoxExtent(FVector(Half, Half, 10.), false);
    Plate->SetCollisionObjectType(ECC_WorldStatic);
    Plate->SetCollisionResponseToAllChannels(ECR_Ignore);
    Plate->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    Plate->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Plate->SetCanEverAffectNavigation(false);
    Plate->SetGenerateOverlapEvents(false);
    Plate->SetHiddenInGame(true);
    FHitResult Under;
    const double PlateZ = FloorUnder(FVector(Centre.X, Centre.Y, Top + 40.), FVector(Centre.X, Centre.Y, Centre.Z - 400.), Under) ? Under.ImpactPoint.Z : Centre.Z - 400.;
    Plate->SetWorldLocationAndRotation(FVector(Centre.X, Centre.Y, PlateZ - 10.), FQuat::Identity);
    Plate->RegisterComponent();
    Piece->Tags.Insert(PlatedTag, 0);
    ++Plated;
    UE_LOG(LogTemp, Display, TEXT("PALM_PROP_PLATE n=%d at=%s half_cm=%.0f ground_z=%.1f"), Plated, *Centre.ToCompactString(), Half, PlateZ);
}

void UPalmWorldDebris::GuardFloor(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    if (World != GetWorld()) return;
    Detached.RemoveAll([](const TWeakObjectPtr<AStaticMeshActor>& Item) { return !Item.IsValid(); });
    const bool bFloorRule = FloorOn(), bSolidRule = SolidOn();
    const bool bGripRule = PropBlastOn() && GetDefault<UPalmPropBlastSettings>()->ThrownGrip > 0.f;
    if ((!bFloorRule && !bSolidRule && !bGripRule) || (Detached.IsEmpty() && (Yielding == 0 || !bSolidRule)))
    {
        FWorldDelegates::OnWorldPostActorTick.Remove(FloorHandle);
        FloorHandle.Reset();
        return;
    }

    if (bSolidRule && Yielding > 0 && DeltaSeconds > 1.e-4f)
        for (FPalmPropBlastKnock& Knock : Knocks)
        {
            AActor* Car = Knock.Yield.Get();
            if (!Car || !Knock.bResting || Knock.Bodies.Num() != 1) continue;
            AStaticMeshActor* Actor = Knock.Bodies[0].Get();
            UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
            const UBoxComponent* Hull = Cast<UBoxComponent>(Car->GetRootComponent());
            const UStaticMesh* Mesh = Body ? Body->GetStaticMesh() : nullptr;
            if (!Hull || !Mesh || Body->IsSimulatingPhysics()) continue;
            const FVector CarNow = Car->GetActorLocation();
            const FVector CarSpeed = (CarNow - Knock.YieldAt) / DeltaSeconds;
            Knock.YieldAt = CarNow;
            const double Pace = CarSpeed.Size2D();
            if (Pace < 15. || Pace > 6000.) continue;
            const FTransform At = Body->GetComponentTransform();
            const FVector Half = Mesh->GetBounds().BoxExtent * At.GetScale3D().GetAbs();
            const FVector HullX = Hull->GetForwardVector(), HullY = Hull->GetRightVector(), HullHalf = Hull->GetScaledBoxExtent();
            const auto Reach = [&](const FVector& Axis)
            {
                return FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::X), Axis)) * Half.X + FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::Y), Axis)) * Half.Y +
                    FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::Z), Axis)) * Half.Z;
            };
            const FVector Off = Body->Bounds.Origin - CarNow;
            if (FMath::Abs(FVector::DotProduct(Off, HullX)) < HullHalf.X + Reach(HullX) + 8. && FMath::Abs(FVector::DotProduct(Off, HullY)) < HullHalf.Y + Reach(HullY) &&
                FMath::Abs(Off.Z) < HullHalf.Z + 140. && FVector::DotProduct(Off, CarSpeed) > 0.)
                KnockBody(Actor, -CarSpeed.GetSafeNormal2D(), CarSpeed, float(Pace), Car, true);
        }

    if (bSolidRule || bGripRule)
        for (FPalmPropBlastKnock& Knock : Knocks)
        {
            if (Knock.bResting || Knock.Bodies.Num() != 1 || (Knock.Grip <= 0.f && !Knock.Car.IsValid())) continue;
            AStaticMeshActor* Actor = Knock.Bodies[0].Get();
            UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
            if (!Body || !Body->IsSimulatingPhysics()) continue;
            const FVector Centre = Body->Bounds.Origin;
            FVector Speed = Body->GetPhysicsLinearVelocity();
            bool bChanged = false;
            FHitResult Floor;
            FVector LowAt = FVector::ZeroVector;
            if (Knock.Grip > 0.f && Speed.Z < 60. && FloorUnder(Centre + FVector(0., 0., Body->Bounds.BoxExtent.Z + 40.), Centre - FVector(0., 0., Body->Bounds.BoxExtent.Z + 30.), Floor) &&
                LowestPoint(Body, LowAt) - Floor.ImpactPoint.Z < 6.)
            {
                const double Slide = Speed.Size2D();
                const double Keep = Slide > 1. ? FMath::Max(0., Slide - double(Knock.Grip) * DeltaSeconds) / Slide : 0.;
                Speed.X *= Keep;
                Speed.Y *= Keep;
                Body->SetPhysicsAngularVelocityInRadians(Body->GetPhysicsAngularVelocityInRadians() * FMath::Max(0., 1. - 1.2 * DeltaSeconds));
                bChanged = true;
            }
            AActor* Car = Knock.Car.Get();
            const UBoxComponent* Hull = Car ? Cast<UBoxComponent>(Car->GetRootComponent()) : nullptr;
            const ACharacter* Legs = Hull ? nullptr : Cast<ACharacter>(Car);
            if ((Hull || Legs) && DeltaSeconds > 1.e-4f)
            {
                const FVector CarNow = Car->GetActorLocation();
                const FVector CarSpeed = (CarNow - Knock.CarAt) / DeltaSeconds;
                Knock.CarAt = CarNow;
                const UStaticMesh* Mesh = Body->GetStaticMesh();
                const double Pace = CarSpeed.Size2D();
                if (Mesh && Pace > 30. && Pace < 6000.)
                {
                    const FTransform At = Body->GetComponentTransform();
                    const FVector Half = Mesh->GetBounds().BoxExtent * At.GetScale3D().GetAbs();
                    const FVector Heading = CarSpeed.GetSafeNormal2D();
                    const FVector HullX = Hull ? Hull->GetForwardVector() : Heading, HullY = Hull ? Hull->GetRightVector() : FVector(-Heading.Y, Heading.X, 0.);
                    const FVector HullHalf = Hull ? Hull->GetScaledBoxExtent() : FVector(Legs->GetCapsuleComponent()->GetScaledCapsuleRadius(),
                        Legs->GetCapsuleComponent()->GetScaledCapsuleRadius(), Legs->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                    const auto Reach = [&](const FVector& Axis)
                    {
                        return FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::X), Axis)) * Half.X + FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::Y), Axis)) * Half.Y +
                            FMath::Abs(FVector::DotProduct(At.GetUnitAxis(EAxis::Z), Axis)) * Half.Z;
                    };
                    const FVector Off = Centre - CarNow;
                    const double OffX = FVector::DotProduct(Off, HullX), OffY = FVector::DotProduct(Off, HullY);
                    const FVector Along = CarSpeed.GetSafeNormal2D();
                    if (FMath::Abs(OffX) < HullHalf.X + Reach(HullX) + 6. && FMath::Abs(OffY) < HullHalf.Y + Reach(HullY) && FMath::Abs(Off.Z) < HullHalf.Z + 120. &&
                        FVector::DotProduct(Off, Along) > 0.)
                    {
                        const double Ahead = FVector::DotProduct(Speed, Along);
                        const double Lead = Hull ? 1.06 : 1.12;
                        if (Ahead < Pace * Lead) Speed += Along * (Pace * Lead - Ahead);
                        const FVector Side(-Along.Y, Along.X, 0.);
                        const double SideOff = FVector::DotProduct(Off, Side);
                        const double Sign = SideOff >= 0. ? 1. : -1.;
                        const double Aside = FVector::DotProduct(Speed, Side) * Sign;
                        const double Want = Hull ? Pace * .22 + 90. : Pace * .55 + 60.;
                        if (Aside < Want) Speed += Side * (Sign * (Want - Aside));
                        bChanged = true;
                    }
                }
            }
            if (bChanged) Body->SetPhysicsLinearVelocity(Speed);
        }
    if (bFloorRule)
    for (const auto& Item : Detached)
    {
        AStaticMeshActor* Actor = Item.Get();
        UStaticMeshComponent* Body = Actor->GetStaticMeshComponent();
        if (!Body || !Body->IsSimulatingPhysics()) continue;
        const FVector Centre = Body->Bounds.Origin;
        const double Top = Centre.Z + Body->Bounds.BoxExtent.Z;
        FHitResult Floor;
        if (Actor->ActorHasTag(ShardTag) || Actor->ActorHasTag(PlatedTag))
        {

            UBoxComponent* Plate = Actor->FindComponentByClass<UBoxComponent>();
            if (Plate && FloorUnder(FVector(Centre.X, Centre.Y, Top + 40.), FVector(Centre.X, Centre.Y, Centre.Z - 400.), Floor))
            {
                const FVector Want(Centre.X, Centre.Y, Floor.ImpactPoint.Z - 10.);
                const FVector Has = Plate->GetComponentLocation();
                if (FVector::DistSquared2D(Want, Has) > FMath::Square(14.) || FMath::Abs(Want.Z - Has.Z) > .5)
                    Plate->SetWorldLocation(Want, false, nullptr, ETeleportType::TeleportPhysics);
            }
        }

        if (FPalmBeachProps::Owns(Actor) && !FPalmBeachProps::Sunk(Actor)) continue;

        FVector LowAt = FVector::ZeroVector;

        if (!FloorUnder(FVector(Centre.X, Centre.Y, Top + 40.), FVector(Centre.X, Centre.Y, Centre.Z + 1.5), Floor))
        {

            if (Actor->ActorHasTag(ShardTag) && FloorUnder(FVector(Centre.X, Centre.Y, Top + 40.), FVector(Centre.X, Centre.Y, Centre.Z - 60.), Floor) &&
                LowestPoint(Body, LowAt) - Floor.ImpactPoint.Z < 4. && Body->GetPhysicsLinearVelocity().SizeSquared() < FMath::Square(70.) &&
                Body->GetPhysicsAngularVelocityInRadians().SizeSquared() < FMath::Square(1.5))
            {
                const FVector Slow = Body->GetPhysicsLinearVelocity() * .5;
                Body->SetPhysicsLinearVelocity(FVector(Slow.X, Slow.Y, FMath::Min(0., Slow.Z * 2.)));
                Body->SetPhysicsAngularVelocityInRadians(Body->GetPhysicsAngularVelocityInRadians() * .5);
            }
            continue;
        }
        const double Sunk = Floor.ImpactPoint.Z - LowestPoint(Body, LowAt);
        if (Sunk <= 0.) continue;
        Body->AddWorldOffset(FVector(0., 0., Sunk + .5), false, nullptr, ETeleportType::TeleportPhysics);
        FVector Speed = Body->GetPhysicsLinearVelocity();
        if (Speed.Z < 0.)
        {
            Speed.Z = 0.;
            Body->SetPhysicsLinearVelocity(Speed);
        }
        ++Lifted;

        const int32 PlateLifts = GetDefault<UPalmPropBlastSettings>()->FloorPlateLifts;
        if (PlateLifts > 0 && !Actor->ActorHasTag(ShardTag) && !Actor->ActorHasTag(PlatedTag))
        {
            if (FloorLifts.Num() > 64)
                for (auto It = FloorLifts.CreateIterator(); It; ++It)
                    if (!It.Key().IsValid()) It.RemoveCurrent();
            int32& Times = FloorLifts.FindOrAdd(Actor);
            if (++Times >= PlateLifts)
            {
                FloorLifts.Remove(Actor);
                LayPlate(Actor);
            }
        }
    }
}

bool UPalmWorldDebris::PropBlastDrop(const UObject* WorldContext, FName Label, FVector Where, FRotator Turn)
{
    UPalmWorldDebris* Self = DebrisOf(WorldContext);
    if (!Self || !PropBlastOn()) return false;
    Self->FindClusters();
    for (const auto& Item : Self->Clusters)
    {
        auto* Cluster = Item.Get();
        const FPropModel* Model = FindModel(Cluster);
        if (!Model || Model->Label != Label) continue;
        AStaticMeshActor* Debris = SpawnLoose(Self->GetWorld(), Cluster, FTransform(Turn, Where + FVector(0., 0., 25.)), Model->Label);
        if (!Debris) return false;
        FRandomStream Random(GetTypeHash(Where));
        ThrowLoose(Debris, Response(Model->Kind).Mass, IsAnchored(Model->Kind), FVector::ZeroVector, Random);
        Self->Track(Debris);
        return true;
    }
    return false;
}
