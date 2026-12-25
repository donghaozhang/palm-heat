#include "PalmMapBeachProps.h"
#include "PalmBlast.h"
#include "PalmHedge.h"
#include "PalmImpactFeedback.h"
#include "PalmMap.h"
#include "PalmVehicle.h"
#include "PalmWorldDamage.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "PhysicsEngine/BodySetup.h"
#include "TimerManager.h"

namespace
{
const FPalmBeachPropRow GFuRows[] = {

#define PALM_BEACH_PROP(Mesh, Label, Class, Kg, Level, Rides, Canopy, Start) {FName(Mesh), FName(Label), Class, Kg, Level, (Rides) != 0, (Canopy) != 0, Start},

#include "PalmMapBeach_Props.inl"
#undef PALM_BEACH_PROP

    // What the measured table has not: the boxes with plants that stand free before the terraces. They are known by what they are, see FuIsBox; what grows in them rides on them.
    {NAME_None, FName(TEXT("Pack_PlantBox")), 0, 85.f, 2, false, false, 0},
};
constexpr int32 FuOwnRows = 1;

TAutoConsoleVariable<int32> CVarFuBoxes(TEXT("palm.Map.PackProps.Boxes"), 1,
    TEXT("1 = the wooden boxes with plants before the terraces give way to a car like the pots do; 0 = as before, they are walls."));

TAutoConsoleVariable<int32> CVarFuFold(TEXT("palm.Map.PackProps.Fold"), 1,
    TEXT("1 = a folded parasol stops only what meets its pole; 0 = as before, it has the wide roof of an open one, which nobody sees and everything runs into."));

bool FuCounts(int32 Row)
{
    return Row < int32(UE_ARRAY_COUNT(GFuRows)) - FuOwnRows || CVarFuBoxes.GetValueOnGameThread() != 0;
}

// Not one that is a length of wall or a part of the street.
bool FuIsBox(const UStaticMesh& Mesh)
{
    if (!Mesh.GetName().Contains(TEXT("Planter"))) return false;
    const FVector Size = 2. * Mesh.GetBounds().BoxExtent;
    return Size.GetMax() < 140. && Size.Z > 35. && Mesh.GetBounds().Origin.Z > Size.Z * .3;
}

TAutoConsoleVariable<int32> CVarFuProps(TEXT("palm.Map.PackProps"), -1,

    TEXT("BEACH FU, on a map whose record has bPackProps: -1 = the record's own (2 since build 51); 0 = build 47 on this map: every thing on a pavement is a wall to a car;\n")
    TEXT("1 = the first group of props gives way to a car as the old map's street props do (chairs, tables, parasols, A-boards, pots, with what rides on them): build 50;\n")
    TEXT("2 = also the level-2 kinds (litter bins, trash cans, refuse sacks, cartons, pallets, benches, street signs)."));

TAutoConsoleVariable<int32> CVarFuTrace(TEXT("palm.Map.PackProps.Trace"), 0,
    TEXT("BEACH FU: 1 = one line (PALM_FU stay ...) for every piece of the table a car's box meets and that does not give way, with the reason."));

TAutoConsoleVariable<int32> CVarFuLying(TEXT("palm.Map.PackProps.Lying"), 1,
    TEXT("BEACH FU (the repair after the check), on a map whose record has bPackProps: 1 = a thing of the table that LIES at rest is never ground for a car and never stops one:\n")
    TEXT("the car's box does not meet it, and a car that moves at more than a crawl knocks it on by the old map's knock and pays by its weight;\n")
    TEXT("0 = as first built: a body at rest blocks the car's box and the old map's seam alone decides (a lying thing can hold a car)."));
TAutoConsoleVariable<int32> CVarFuPace(TEXT("palm.Map.PackProps.Pace"), 1,
    TEXT("BEACH FU, on a map whose record has bPackProps: 1 = the pace a thing of the table takes from a car goes by its weight (kg x 1.3 / the car's kg of the pace across\n")
    TEXT("the face; never more than the old map's 16 %, 4.7 km/h); 0 = the old map's flat rule for every thing (16 %, up to 4.7 km/h)."));
TAutoConsoleVariable<float> CVarFuPaceFactor(TEXT("palm.Map.PackProps.PaceFactor"), 1.3f,
    TEXT("BEACH FU, with palm.Map.PackProps.Pace 1: the share of the pace a thing takes is its kg x THIS / the car's kg (1.3 = 1 + e, e 0.3; 0 to 2.6)."));

const FName FuLooseTag(TEXT("PalmImpactDebris"));

int32 FuSwitch()
{
    const int32 Value = CVarFuProps.GetValueOnGameThread();

    return Value < 0 ? 2 : FMath::Clamp(Value, 0, 2);

}

UPalmBeachPropsKeeper* FuKeeper(const UWorld* World)
{
    return World ? World->GetSubsystem<UPalmBeachPropsKeeper>() : nullptr;
}

bool FuStands(const UStaticMeshComponent* Part)
{
    return Part && Part->IsVisible() && Part->IsRegistered();
}

float FuKgOf(const UStaticMeshComponent* Body)
{
    return Body->BodyInstance.bOverrideMass ? Body->BodyInstance.GetMassOverride() : Body->GetMass();
}

constexpr float FuBounce = .3f;
constexpr float FuFlatShare = .16f;
constexpr float FuFlatMaxCm = 130.f;
constexpr float FuCrawlCm = 12.f;

float FuTaken(float Kg, float CarKg, float PaceCm)
{
    const float Factor = FMath::Clamp(CVarFuPaceFactor.GetValueOnGameThread(), 0.f, 2.6f);
    const float Share = CVarFuPace.GetValueOnGameThread() != 0 ? FMath::Min(Kg * Factor / FMath::Max(CarKg, 1.f), FuFlatShare) : FuFlatShare;
    return FMath::Min(PaceCm * Share, FuFlatMaxCm);
}

TAutoConsoleVariable<int32> CVarCnAside(TEXT("palm.Map.PackProps.Aside"), 0,
    TEXT("BEACH CN, on a map whose record has bPackProps: 0 (DEFAULT) = build 50a: the old map's knock alone (along the car's line at the car's pace);\n")
    TEXT("1 = a thing of the table struck by a car is thrown AWAY FROM THE CAR'S LINE (to the side it stands on, a little along and up, at palm.Map.PackProps.Aside.Share of the\n")
    TEXT("car's pace in all). Experimental."));
TAutoConsoleVariable<float> CVarCnShare(TEXT("palm.Map.PackProps.Aside.Share"), .6f,
    TEXT("BEACH CN: the pace a struck thing starts with, as a share of the car's pace (default 0.6, range 0.1 to 1)."));
TAutoConsoleVariable<float> CVarCnFromKmh(TEXT("palm.Map.PackProps.Aside.FromKmh"), 45.f,
    TEXT("BEACH CN: under this pace of the car the old map's knock stays as it is (a slower car shoves a thing ahead of it: it stays BEYOND the car in the picture); default 45\n")
    TEXT("(measured: with 12 a parasol left behind at 30 km/h stood between the camera and the car for 16 frames; build 50a: 2)."));
TAutoConsoleVariable<float> CVarCnFullKmh(TEXT("palm.Map.PackProps.Aside.FullKmh"), 65.f,
    TEXT("BEACH CN: from this pace of the car on the throw is wholly the one away from its line; between FromKmh and this the two starts are blended; default 65."));
TAutoConsoleVariable<int32> CVarCnFoot(TEXT("palm.Map.PackProps.FootHeavy"), 1,
    TEXT("BEACH CN (the check's F5): 1 (DEFAULT) = an open parasol's centre of mass is 18 % of its height above its foot (25 kg of foot, 7 kg of pole and canopy): measured, none\n")
    TEXT("came to rest foot up, but about one in five stands upright again after the blow; 0 = build 50a: the middle of its hull, 252 of 289 cm up (measured: 8 of 13 came to rest\n")
    TEXT("canopy down, the foot in the air). Read when a parasol becomes a body."));

int32 GCnThrown = 0, GCnFootSet = 0, GCnTables = 0;

struct FCnKind
{
    float Along, Side, Up, SpinMin, SpinMax, SpinPerCm, AngularDamping;
    bool bSide, bCanopy;
    const TCHAR* Name;
};

const FPalmBeachPropRow* CnRowOf(const UStaticMeshComponent* Body)
{
    const UStaticMesh* Mesh = Body ? Body->GetStaticMesh() : nullptr;
    if (!Mesh) return nullptr;
    const FName Name = Mesh->GetFName();
    for (const FPalmBeachPropRow& Row : GFuRows)
        if (Row.Mesh == Name) return &Row;
    return nullptr;
}

FCnKind CnKindOf(const FPalmBeachPropRow* Row, float Kg)
{
    if (Row && Row->bCanopy) return {.28f, .52f, .05f, 3.f, 4.5f, .0040f, .4f, true, true, TEXT("parasol")};
    if (Row && Row->Class == 4) return {.32f, .50f, .07f, 0.f, 2.2f, .0016f, .7f, true, false, TEXT("table")};
    if (Kg >= 30.f) return {.34f, .48f, .04f, 0.f, 1.2f, .0010f, .9f, true, false, TEXT("heavy")};
    return {.30f, .50f, .14f, 0.f, 5.f, .0040f, .5f, false, false, TEXT("chair")};
}

FVector CnFootLocal(const UStaticMesh* Mesh, float UpShare)
{
    const FBoxSphereBounds Bounds = Mesh->GetBounds();
    const bool bOriginUnder = FMath::Abs(Bounds.Origin.X) < Bounds.BoxExtent.X * .6 && FMath::Abs(Bounds.Origin.Y) < Bounds.BoxExtent.Y * .6;
    return FVector(bOriginUnder ? 0. : Bounds.Origin.X, bOriginUnder ? 0. : Bounds.Origin.Y, Bounds.Origin.Z - Bounds.BoxExtent.Z + 2. * Bounds.BoxExtent.Z * UpShare);
}

void CnFootHeavy(UStaticMeshComponent* Body, const FPalmBeachPropRow& Row)
{
    if (!Row.bCanopy || !Body || !Body->GetStaticMesh() || CVarCnFoot.GetValueOnGameThread() == 0) return;
    const FBodyInstance* Instance = Body->GetBodyInstance();
    if (!Instance || !Instance->IsValidBodyInstance()) return;
    const FTransform At = Body->GetComponentTransform();
    const FVector Now = Body->GetCenterOfMass();
    if (FVector::DistSquared(Now, Body->Bounds.Origin) > FMath::Square(Body->Bounds.SphereRadius)) return;
    const FVector Want = At.TransformPosition(CnFootLocal(Body->GetStaticMesh(), .18f));
    Body->SetCenterOfMass(At.GetRotation().UnrotateVector(Want - Now));
    if (++GCnFootSet <= 3)
    {
        const FBoxSphereBounds Own = Body->GetStaticMesh()->GetBounds();
        UE_LOG(LogTemp, Display, TEXT("PALM_CN foot n=%d label=%s kg=%.1f hull_middle_above_foot_cm=%.1f now_above_foot_cm=%.1f moved_cm=%.1f mesh_middle=%s mesh_half=%s hull_middle_own=%s scale=%s"), GCnFootSet, *Row.Label.ToString(),
            FuKgOf(Body), float(Now.Z - At.TransformPosition(CnFootLocal(Body->GetStaticMesh(), 0.f)).Z), float(Body->GetCenterOfMass().Z - At.TransformPosition(CnFootLocal(Body->GetStaticMesh(), 0.f)).Z),
            float(FVector::Dist(Want, Now)), *Own.Origin.ToCompactString(), *Own.BoxExtent.ToCompactString(), *At.InverseTransformPosition(Now).ToCompactString(), *At.GetScale3D().ToCompactString());
    }
}

bool CnWallToward(UWorld* World, const AActor* Debris, const AActor* Vehicle, const FVector& From, const FVector& Dir, double ReachCm, double& AtCm)
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmCnSide), false, Debris);
    Params.AddIgnoredActor(Vehicle);
    for (int32 Try = 0; Try < 8; ++Try)
    {
        FHitResult Hit;
        if (!World->SweepSingleByObjectType(Hit, From, From + Dir * ReachCm, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(25.f), Params)) return false;
        const auto* Met = Cast<UStaticMeshComponent>(Hit.GetComponent());
        if (Hit.ImpactNormal.Z <= .7 && !(Met && CnRowOf(Met)))
        {
            AtCm = Hit.Distance;
            return true;
        }
        if (!Hit.GetActor()) return false;
        Params.AddIgnoredActor(Hit.GetActor());
    }
    return false;
}

void CnThrowAside(AStaticMeshActor* Debris, const FVector& CarVelocity, float ClosingCm, const AActor* Vehicle)
{
    UStaticMeshComponent* Body = Debris ? Debris->GetStaticMeshComponent() : nullptr;
    if (!Body || !Vehicle || !Body->IsSimulatingPhysics() || CVarCnAside.GetValueOnGameThread() == 0) return;
    FVector Along = CarVelocity.GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along = Vehicle->GetActorForwardVector().GetSafeNormal2D();
    if (Along.IsNearlyZero()) return;
    const FVector Side(-Along.Y, Along.X, 0.);

    const double Off = FVector::DotProduct(Body->Bounds.Origin - Vehicle->GetActorLocation(), Side);
    double Sign = Off >= 0. ? 1. : -1.;

    const FVector Low(Body->Bounds.Origin.X, Body->Bounds.Origin.Y, Body->Bounds.Origin.Z - Body->Bounds.BoxExtent.Z + 60.);
    double WallOwn = 0., WallOther = 0.;
    const float Kg = FuKgOf(Body);
    const FCnKind Kind = CnKindOf(CnRowOf(Body), Kg);
    const bool bOwnWall = CnWallToward(Vehicle->GetWorld(), Debris, Vehicle, Low, Side * Sign, 300., WallOwn);

    const bool bCross = bOwnWall && !Kind.bCanopy && !CnWallToward(Vehicle->GetWorld(), Debris, Vehicle, Low, Side * -Sign, 300., WallOther);
    if (bCross) Sign = -Sign;
    const bool bLean = bOwnWall && Kind.bCanopy;
    FVector Was = Body->GetPhysicsLinearVelocity();
    const double WasSide = FVector::DotProduct(Was, Side);
    if (WasSide * Sign < 0.) Was -= Side * (2. * WasSide);
    const FVector SpinWas = Body->GetPhysicsAngularVelocityInRadians();
    const float CarCm = FMath::Max(float(CarVelocity.Size2D()), ClosingCm);
    const float From = FMath::Max(CVarCnFromKmh.GetValueOnGameThread(), 0.f);
    const float Full = FMath::Max(CVarCnFullKmh.GetValueOnGameThread(), From + .1f);
    const float Weight = FMath::SmoothStep(From, Full, CarCm * .036f);
    const float Go = FMath::Min(CarCm, 2500.f) * FMath::Clamp(CVarCnShare.GetValueOnGameThread(), .1f, 1.f) / .6f;
    const FVector Flat = bLean ? Side * (Sign * .2) : Along * Kind.Along + Side * (Sign * Kind.Side);
    const FVector Out = bLean ? Flat * FMath::Min(Go, 1500.f) : Flat * Go + FVector::UpVector * FMath::Clamp(Go * Kind.Up, 15.f, 420.f);
    const FVector Spin = FVector::CrossProduct(FVector::UpVector, Kind.bSide ? Side * Sign : Flat.GetSafeNormal2D()) * FMath::Clamp(Go * Kind.SpinPerCm, Kind.SpinMin, Kind.SpinMax);
    const FVector Start = FMath::Lerp(Was, Out, Weight);
    Body->SetPhysicsLinearVelocity(Start);
    Body->SetPhysicsAngularVelocityInRadians(FMath::Lerp(SpinWas, Spin, Weight));
    Body->SetAngularDamping(FMath::Lerp(.5f, Kind.AngularDamping, Weight));
    ++GCnThrown;
    UE_LOG(LogTemp, Display, TEXT("PALM_CN aside n=%d kind=%s kg=%.1f car_kmh=%.1f off_cm=%.0f side=%s weight=%.2f start_kmh=%.1f along_kmh=%.1f side_kmh=%.1f up_kmh=%.1f knock_was_kmh=%.1f wall_own_cm=%.0f crossed=%d"), GCnThrown,
        Kind.Name, Kg, CarCm * .036f, float(Off), Sign > 0. ? TEXT("R") : TEXT("L"), Weight, float(Start.Size()) * .036f, float(FVector::DotProduct(Start, Along)) * .036f,
        float(FVector::DotProduct(Start, Side) * Sign) * .036f, float(Start.Z) * .036f, float(Was.Size()) * .036f, bOwnWall ? float(WallOwn) : -1.f, bLean ? 2 : bCross ? 1 : 0);
}

TAutoConsoleVariable<int32> CVarL2(TEXT("palm.Map.PackProps.L2"), 1,
    TEXT("BEACH L2 (build 52), on a map whose record has bPackProps: 1 (DEFAULT) = a struck road sign folds at its foot and falls forward and aside, a struck bench slides and\n")
    TEXT("tips over (the table's column start), and a pile of things of the table gives way as one from its lowest piece; 0 = build 51: the old map's knock for every kind\n")
    TEXT("(a sign at 1.18 of the car's pace, a bench tumbling) and the piece the box met alone with what is on it."));
TAutoConsoleVariable<float> CVarL2Post(TEXT("palm.Map.PackProps.L2.PostShare"), .25f,
    TEXT("BEACH L2: how fast a struck post folds at its foot: its turn is the car's pace x THIS / its height, kept between 1 and 2.2 rad/s (0.25: 1.5 rad/s for a 2.7 m sign at 60 km/h)."));
TAutoConsoleVariable<float> CVarL2Slide(TEXT("palm.Map.PackProps.L2.SlideShare"), .30f,
    TEXT("BEACH L2: the share of the car's pace a struck heavy thing (a bench) starts with along the car's line, never more than 17 km/h (0.30: 9 km/h at 30, 17 from 57 on); 0.1 to 0.8."));

int32 GL2Posts = 0, GL2Slides = 0, GL2Shoved = 0, GL2Piles = 0;

bool L2LiesOn(const UStaticMeshComponent* Part, const UStaticMeshComponent* Carrier)
{
    const double Lowest = Part->Bounds.Origin.Z - Part->Bounds.BoxExtent.Z;
    const double Top = Carrier->Bounds.Origin.Z + Carrier->Bounds.BoxExtent.Z;
    return Lowest > Top - 12. && Lowest < Top + 6.
        && FMath::Abs(Part->Bounds.Origin.X - Carrier->Bounds.Origin.X) < Carrier->Bounds.BoxExtent.X * .6
        && FMath::Abs(Part->Bounds.Origin.Y - Carrier->Bounds.Origin.Y) < Carrier->Bounds.BoxExtent.Y * .6;
}

void L2Start(AStaticMeshActor* Debris, const FVector& CarVelocity, float ClosingCm, const AActor* Vehicle, bool bLying)
{
    UStaticMeshComponent* Body = Debris ? Debris->GetStaticMeshComponent() : nullptr;
    if (!Body || !Vehicle || !Body->GetStaticMesh() || !Body->IsSimulatingPhysics() || CVarL2.GetValueOnGameThread() == 0) return;
    const FPalmBeachPropRow* Row = CnRowOf(Body);
    if (!Row || Row->Start == 0) return;
    FVector Along = CarVelocity.GetSafeNormal2D();
    if (Along.IsNearlyZero()) Along = Vehicle->GetActorForwardVector().GetSafeNormal2D();
    if (Along.IsNearlyZero()) return;
    const FVector Side(-Along.Y, Along.X, 0.);
    const double Off = FVector::DotProduct(Body->Bounds.Origin - Vehicle->GetActorLocation(), Side);
    const double Sign = Off >= 0. ? 1. : -1.;
    const float CarCm = FMath::Min(FMath::Max(float(CarVelocity.Size2D()), ClosingCm), 2500.f);
    const float Was = float(Body->GetPhysicsLinearVelocity().Size());
    FVector Out, Spin;
    float Damping = .6f, Turn = 0.f;
    const TCHAR* Kind = TEXT("shove");
    if (bLying)
    {

        const float Go = CarCm * .30f;
        Turn = FMath::Clamp(Go * .003f, .4f, 2.f);
        Out = Along * Go + Side * (Sign * Go * .55) + FVector::UpVector * 10.;
        Spin = FVector::UpVector * (Sign * Turn);
        Damping = 1.2f;
        ++GL2Shoved;
    }
    else if (Row->Start == 1)
    {

        const FTransform At = Body->GetComponentTransform();
        const FVector Foot = At.TransformPosition(CnFootLocal(Body->GetStaticMesh(), 0.f));
        const FVector Fall = (Along * .8 + Side * (Sign * .6)).GetSafeNormal2D();
        const float Tall = FMath::Max(float(2. * Body->Bounds.BoxExtent.Z), 60.f);
        Turn = FMath::Clamp(CarCm * FMath::Clamp(CVarL2Post.GetValueOnGameThread(), .05f, 1.f) / Tall, 1.f, 2.2f);
        Spin = FVector::CrossProduct(FVector::UpVector, Fall) * Turn;

        Out = FVector::CrossProduct(Spin, Body->GetCenterOfMass() - Foot) * .5;
        Body->SetLinearDamping(.8f);
        Kind = TEXT("post");
        ++GL2Posts;
    }
    else
    {

        const float Go = FMath::Min(CarCm * FMath::Clamp(CVarL2Slide.GetValueOnGameThread(), .1f, .8f), 470.f);
        Turn = FMath::Clamp(Go * .004f, 1.2f, 2.6f);
        Out = Along * Go + Side * (Sign * Go * .18) + FVector::UpVector * 12.;
        Spin = FVector::CrossProduct(FVector::UpVector, Along) * Turn;
        Damping = 1.f;
        Body->SetLinearDamping(1.2f);
        Kind = TEXT("slide");
        ++GL2Slides;
    }
    Body->SetPhysicsLinearVelocity(Out);
    Body->SetPhysicsAngularVelocityInRadians(Spin);
    Body->SetAngularDamping(Damping);
    UE_LOG(LogTemp, Display, TEXT("PALM_L2 start kind=%s label=%s kg=%.1f car_kmh=%.1f side=%s start_kmh=%.1f along_kmh=%.1f side_kmh=%.1f up_kmh=%.1f turn_rad_s=%.2f knock_was_kmh=%.1f at=%s"), Kind, *Row->Label.ToString(),
        FuKgOf(Body), CarCm * .036f, Sign > 0. ? TEXT("R") : TEXT("L"), float(Out.Size()) * .036f, float(FVector::DotProduct(Out, Along)) * .036f, float(FVector::DotProduct(Out, Side) * Sign) * .036f,
        float(Out.Z) * .036f, Turn, Was * .036f, *Body->Bounds.Origin.ToCompactString());
}

}

bool FPalmBeachProps::Record(const UWorld* World)
{
    return World && PalmMap::Of(World).bPackProps;
}

bool FPalmBeachProps::On(const UWorld* World)
{
    return Record(World) && FuSwitch() > 0;
}

int32 FPalmBeachProps::GiveWay(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle)
{
    UPalmBeachPropsKeeper* Self = Vehicle ? FuKeeper(Vehicle->GetWorld()) : nullptr;
    return Self ? Self->GiveWay(Hit, Velocity, ClosingSpeedCm, Vehicle) : -1;
}

bool FPalmBeachProps::Owns(const AStaticMeshActor* Body)
{
    const UPalmBeachPropsKeeper* Self = Body ? FuKeeper(Body->GetWorld()) : nullptr;
    return Self && Self->OutOfPlace.Contains(const_cast<AStaticMeshActor*>(Body));
}

bool FPalmBeachProps::HomeOf(const AStaticMeshActor* Body, FTransform& Home, FBoxSphereBounds& Local)
{
    const UPalmBeachPropsKeeper* Self = Body ? FuKeeper(Body->GetWorld()) : nullptr;
    const UPalmBeachPropsKeeper::FOut* Out = Self ? Self->OutOfPlace.Find(const_cast<AStaticMeshActor*>(Body)) : nullptr;
    const UStaticMeshComponent* Part = Out && Out->Parts.Num() > 0 ? Out->Parts[0].Get() : nullptr;
    const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
    if (!Mesh) return false;
    Home = Out->Home;
    Local = Mesh->GetBounds();
    return true;
}

bool FPalmBeachProps::Sunk(const AStaticMeshActor* Body)
{
    const UPalmBeachPropsKeeper* Self = Body ? FuKeeper(Body->GetWorld()) : nullptr;
    const UPalmBeachPropsKeeper::FOut* Out = Self ? Self->OutOfPlace.Find(const_cast<AStaticMeshActor*>(Body)) : nullptr;
    const UStaticMeshComponent* Part = Body ? Body->GetStaticMeshComponent() : nullptr;
    return Out && Part && Part->Bounds.Origin.Z + Part->Bounds.BoxExtent.Z < Out->Home.GetLocation().Z - 120.;
}

void FPalmBeachProps::PutBack(AStaticMeshActor* Body, double AfterSeconds)
{
    UPalmBeachPropsKeeper* Self = Body ? FuKeeper(Body->GetWorld()) : nullptr;
    if (!Self) return;
    UPalmBeachPropsKeeper::FOut Out;
    if (!Self->OutOfPlace.RemoveAndCopyValue(Body, Out)) return;

    for (int32 I = 0; I < Out.Parts.Num(); ++I)
        if (UStaticMeshComponent* Part = Out.Parts[I].Get())
        {
            Part->SetVisibility(true, false);
            Part->SetCollisionEnabled(ECollisionEnabled::Type(Out.CollisionWas[I]));
        }
    ++Self->Back;
    UE_LOG(LogTemp, Display, TEXT("PALM_FU back n=%d label=%s home=%s lay_at=%s after_s=%.1f parts=%d out_of_place=%d"), Self->Back, *Out.Label.ToString(),
        *Out.Home.GetLocation().ToCompactString(), *Body->GetActorLocation().ToCompactString(), AfterSeconds, Out.Parts.Num(), Self->OutOfPlace.Num());
    Body->Destroy();
}

void FPalmBeachProps::StandingNear(UWorld* World, const FVector& Where, double ReachCm, TArray<FPalmBeachPropStanding>& Out, TArray<UPrimitiveComponent*>& NoShield)
{
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    if (!Self) return;
    Self->Begin();
    Self->FindPieces();
    const int32 Want = FuSwitch();
    for (const UPalmBeachPropsKeeper::FPiece& Piece : Self->Pieces)
    {
        UStaticMeshComponent* Part = Piece.Part.Get();
        const FPalmBeachPropRow& Row = GFuRows[Piece.Row];
        if (!FuCounts(Piece.Row) || !FuStands(Part) || Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision) continue;
        const FVector Foot = Part->GetComponentLocation();

        if (FVector::DistSquared2D(Foot, Where) < FMath::Square(ReachCm + 400.)) NoShield.Add(Part);
        if (Row.bRides || Row.Level > Want) continue;
        if (FVector::DistSquared(Foot + FVector(0., 0., 50.), Where) > FMath::Square(ReachCm)) continue;
        Out.Add({Part, Foot, Row.Class, Row.Kg, Row.Label});
    }
    Out.Sort([&Where](const FPalmBeachPropStanding& A, const FPalmBeachPropStanding& B)
        { return FVector::DistSquared(A.Foot, Where) < FVector::DistSquared(B.Foot, Where); });
}

AStaticMeshActor* FPalmBeachProps::Loosen(UWorld* World, const FPalmBeachPropStanding& Piece)
{
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    UStaticMeshComponent* Part = Piece.Part.Get();
    const FPalmBeachPropRow* Row = Self && FuStands(Part) ? Self->RowOf(Part->GetStaticMesh()) : nullptr;
    if (!Row) return nullptr;
    AStaticMeshActor* Body = Self->Loosen(Part, *Row, false, nullptr);
    if (Body) ++Self->Blasted;
    return Body;
}

UStaticMeshComponent* FPalmBeachProps::Movable(const UWorld* World, UStaticMeshComponent* Met, float MostKg, const FPalmBeachPropRow*& Row)
{
    const UPalmBeachPropsKeeper* Self = FuKeeper(World);
    Row = Self && FuStands(Met) ? Self->RowOf(Met->GetStaticMesh()) : nullptr;
    if (!Row || Met->IsA<UInstancedStaticMeshComponent>()) return nullptr;
    if (Row->bRides)
    {
        Met = Self->CarrierOf(Met);
        Row = Met ? Self->RowOf(Met->GetStaticMesh()) : nullptr;
    }
    const bool bMoves = Row && !(Met->GetOwner() && Met->GetOwner()->ActorHasTag(FuLooseTag)) && !Row->bRides && !Row->bCanopy && Row->Start == 0 && Row->Kg <= MostKg && Row->Level <= FuSwitch() && Met->GetCollisionEnabled() != ECollisionEnabled::NoCollision;
    return bMoves ? Met : nullptr;
}

bool FPalmBeachProps::LoosenAll(UWorld* World, UStaticMeshComponent* Part, TArray<AStaticMeshActor*>& Bodies)
{
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    const FPalmBeachPropRow* Row = Self && FuStands(Part) ? Self->RowOf(Part->GetStaticMesh()) : nullptr;
    if (!Row) return false;
    if (Self->OutOfPlace.Num() > 0) Self->Sweep();
    AStaticMeshActor* First = Self->Loosen(Part, *Row, true, &Bodies);
    if (First) Bodies.Insert(First, 0);
    return First != nullptr;
}

int32 FPalmBeachProps::Each(UWorld* World, int32 Known, TFunctionRef<void(UStaticMeshComponent&, const FPalmBeachPropRow&)> Do)
{
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    if (!Self || !Record(World)) return 0;
    Self->Begin();
    Self->FindPieces();
    if (Self->Pieces.Num() != Known)
        for (const UPalmBeachPropsKeeper::FPiece& Piece : Self->Pieces)
            if (UStaticMeshComponent* Part = FuCounts(Piece.Row) ? Piece.Part.Get() : nullptr) Do(*Part, GFuRows[Piece.Row]);
    return Self->Pieces.Num();
}

FPalmBeachLoose* FPalmBeachProps::Loosened(const UWorld* World)
{
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    return Self ? &Self->OnLoose : nullptr;
}

bool UPalmBeachPropsKeeper::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPalmBeachPropsKeeper::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!FPalmBeachProps::Record(&InWorld)) return;
    InWorld.GetTimerManager().SetTimer(EarlyTimer, this, &UPalmBeachPropsKeeper::LookEarly, 2.f, true);
}

void UPalmBeachPropsKeeper::LookEarly()
{
    UWorld* World = GetWorld();
    if (!World) return;
    Begin();
    const int32 Before = PiecesLevels;
    FindPieces();
    CalmLooks = Before == PiecesLevels ? CalmLooks + 1 : 0;
    if (++EarlyLooks >= 60 || CalmLooks >= 5) World->GetTimerManager().ClearTimer(EarlyTimer);
}

const FPalmBeachPropRow* UPalmBeachPropsKeeper::RowOf(const UStaticMesh* Mesh) const
{
    const int32* Index = Mesh ? ByMesh.Find(Mesh->GetFName()) : nullptr;
    return Index && FuCounts(*Index) ? &GFuRows[*Index] : nullptr;
}

void UPalmBeachPropsKeeper::Begin()
{
    if (bBegun) return;
    bBegun = true;
    int32 First = 0, Second = 0, Riding = 0;
    for (int32 I = 0; I < UE_ARRAY_COUNT(GFuRows); ++I)
    {
        if (I < int32(UE_ARRAY_COUNT(GFuRows)) - FuOwnRows) ByMesh.Add(GFuRows[I].Mesh, I);
        if (GFuRows[I].bRides) ++Riding;
        else if (GFuRows[I].Level <= 1) ++First;
        else ++Second;
    }
    const IConsoleVariable* Blast = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.PropBlast"));
    const IConsoleVariable* Solid = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.PropBlast.Solid"));
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    UE_LOG(LogTemp, Display, TEXT("PALM_FU start map=%s record=%d switch=%d rows=%d give_way=%d proposed=%d ride=%d prop_blast=%d solid=%d put_back=%d after_s=%.0f beyond_cm=%.0f shove_kg=%.0f (a piece of the pack that a car's box meets is hidden, loses its collision and a body of the engine takes its place; no file is changed)"),
        *GetWorld()->GetMapName(), FPalmBeachProps::Record(GetWorld()) ? 1 : 0, FuSwitch(), int32(UE_ARRAY_COUNT(GFuRows)), First, Second, Riding,
        Blast ? Blast->GetInt() : -1, Solid ? Solid->GetInt() : -1, Rule->PutBack, Rule->PutBackSeconds, Rule->PutBackDistanceCm, Rule->ShoveMaxKg);

    UE_LOG(LogTemp, Display, TEXT("PALM_CN start aside=%d share=%.2f from_kmh=%.0f full_kmh=%.0f foot_heavy=%d (a thing of the table struck by a car is thrown away from the car's line; an open parasol's weight is in its foot)"),
        CVarCnAside.GetValueOnGameThread(), CVarCnShare.GetValueOnGameThread(), CVarCnFromKmh.GetValueOnGameThread(), CVarCnFullKmh.GetValueOnGameThread(), CVarCnFoot.GetValueOnGameThread());

    int32 Posts = 0, Slides = 0;
    for (const FPalmBeachPropRow& Each : GFuRows)
    {
        if (Each.Start == 1) ++Posts;
        if (Each.Start == 2) ++Slides;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_L2 begin switch=%d post_kinds=%d slide_kinds=%d post_share=%.2f slide_share=%.2f (a struck road sign folds at its foot, a struck bench slides and tips over, a pile of things of the table gives way as one)"),
        CVarL2.GetValueOnGameThread(), Posts, Slides, CVarL2Post.GetValueOnGameThread(), CVarL2Slide.GetValueOnGameThread());

}

void UPalmBeachPropsKeeper::FindPieces()
{
    UWorld* World = GetWorld();
    if (!World || PiecesLevels == World->GetNumLevels()) return;
    const double Began = FPlatformTime::Seconds();
    PiecesLevels = World->GetNumLevels();
    Pieces.Reset();
    int32 Actors = 0;
    for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
    {
        ++Actors;
        if (It->ActorHasTag(FuLooseTag)) continue;
        UStaticMeshComponent* Part = It->GetStaticMeshComponent();
        const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
        if (!Mesh) continue;
        const int32* Index = ByMesh.Find(Mesh->GetFName());
        if (!Index && !Asked.Contains(Mesh->GetFName()))
        {
            Asked.Add(Mesh->GetFName());
            if (FuIsBox(*Mesh)) Index = &ByMesh.Add(Mesh->GetFName(), int32(UE_ARRAY_COUNT(GFuRows)) - FuOwnRows);
        }
        if (!Index) continue;
        Pieces.Add({Part, *Index});

        if (GFuRows[*Index].bCanopy && Part->GetCollisionResponseToChannel(ECC_PhysicsBody) != ECR_Ignore)
        {
            Part->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
            ++Canopies;
        }
    }
    PiecesActors = Actors;
    Fold();
    LookMs = (FPlatformTime::Seconds() - Began) * 1000.;
    UE_LOG(LogTemp, Display, TEXT("PALM_FU pieces=%d of static_mesh_actors=%d levels=%d look_ms=%.2f canopies_that_let_bodies_through=%d"), Pieces.Num(), Actors, PiecesLevels, LookMs, Canopies);
}

// The folded parasols came with the body of the open ones: three metres of roof above a pole, which held up the camera, a jump and whatever is thrown. A part of a body that is far wider
// than all that is drawn stops nothing. Asked whenever the pieces are looked for, and when it is switched.
void UPalmBeachPropsKeeper::Fold()
{
    static bool bTold = false;
    if (!bTold)
    {
        bTold = true;
        CVarFuFold.AsVariable()->SetOnChangedCallback(FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*)
        {
            for (TObjectIterator<UPalmBeachPropsKeeper> It; It; ++It) if (It->Pieces.Num()) It->Fold();
        }));
    }
    ECollisionEnabled::Type From = ECollisionEnabled::QueryAndPhysics, To = ECollisionEnabled::NoCollision;
    if (CVarFuFold.GetValueOnGameThread() == 0) Swap(From, To);
    TArray<const UBodySetup*, TInlineAllocator<4>> Turned;
    int32 Parts = 0;
    for (const FPiece& Piece : Pieces)
    {
        UStaticMeshComponent* Part = Piece.Part.Get();
        const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
        UBodySetup* Setup = Mesh ? Mesh->GetBodySetup() : nullptr;
        if (!Setup) continue;
        const FVector Seen = Mesh->GetBoundingBox().GetSize();
        for (FKConvexElem& Each : Setup->AggGeom.ConvexElems)
        {
            const FVector Its = Each.CalcAABB(FTransform::Identity, FVector::OneVector).GetSize();
            if (Its.X < 2.5 * Seen.X || Its.Y < 2.5 * Seen.Y || Each.GetCollisionEnabled() != From) continue;
            Each.SetCollisionEnabled(To);
            Turned.AddUnique(Setup);
        }
        if (!Turned.Contains(Setup)) continue;
        Part->RecreatePhysicsState();
        ++Parts;
    }
    if (Parts > 0) UE_LOG(LogTemp, Display, TEXT("PALM_FU folded=%d shapes=%d parts=%d"), To == ECollisionEnabled::NoCollision ? 1 : 0, Turned.Num(), Parts);
}

UStaticMeshComponent* UPalmBeachPropsKeeper::CarrierOf(const UStaticMeshComponent* Part) const
{
    UWorld* World = GetWorld();
    if (!World || !Part) return nullptr;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmFuCarrier), false, Part->GetOwner());
    const FVector Set = Part->GetComponentLocation();
    const FVector From(Set.X, Set.Y, Part->Bounds.Origin.Z + Part->Bounds.BoxExtent.Z + 2.);
    const FVector To(Set.X, Set.Y, FMath::Min(Set.Z, Part->Bounds.Origin.Z - Part->Bounds.BoxExtent.Z) - 25.);
    for (int32 Try = 0; Try < 6; ++Try)
    {
        FHitResult Under;
        if (!World->LineTraceSingleByObjectType(Under, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return nullptr;
        auto* Met = Cast<UStaticMeshComponent>(Under.GetComponent());
        const FPalmBeachPropRow* Row = Met ? RowOf(Met->GetStaticMesh()) : nullptr;
        if (!Row) return nullptr;
        if (!Row->bRides) return Met;
        Params.AddIgnoredActor(Under.GetActor());
    }
    return nullptr;
}

void UPalmBeachPropsKeeper::OnTop(const UStaticMeshComponent* Carrier, TArray<UStaticMeshComponent*>& Riders, TArray<UStaticMeshComponent*>& Standing, int32 Depth) const
{
    if (!Carrier || Depth > 6) return;
    const FVector Middle = Carrier->Bounds.Origin;
    const double Bottom = Middle.Z - Carrier->Bounds.BoxExtent.Z;
    const double Reach = Carrier->Bounds.SphereRadius + 160.;
    for (const FPiece& Piece : Pieces)
    {
        UStaticMeshComponent* Part = Piece.Part.Get();
        if (!FuCounts(Piece.Row) || !FuStands(Part) || Part == Carrier) continue;
        if (FVector::DistSquared2D(Part->Bounds.Origin, Middle) > FMath::Square(Reach)) continue;

        const bool bRides = GFuRows[Piece.Row].bRides;
        if (!bRides && Part->Bounds.Origin.Z - Part->Bounds.BoxExtent.Z < Bottom + 4.) continue;

        if (CarrierOf(Part) != Carrier && !(CVarL2.GetValueOnGameThread() != 0 && L2LiesOn(Part, Carrier))) continue;

        (bRides ? Riders : Standing).Add(Part);
    }
}

void UPalmBeachPropsKeeper::Sweep()
{
    for (auto It = OutOfPlace.CreateIterator(); It; ++It)
    {
        if (It.Key().IsValid()) continue;
        for (int32 I = 0; I < It.Value().Parts.Num(); ++I)
            if (UStaticMeshComponent* Part = It.Value().Parts[I].Get())
            {
                Part->SetVisibility(true, false);
                Part->SetCollisionEnabled(ECollisionEnabled::Type(It.Value().CollisionWas[I]));
            }
        ++Back;
        UE_LOG(LogTemp, Display, TEXT("PALM_FU back n=%d label=%s home=%s why=its-body-ended out_of_place=%d"), Back, *It.Value().Label.ToString(),
            *It.Value().Home.GetLocation().ToCompactString(), OutOfPlace.Num() - 1);
        It.RemoveCurrent();
    }
}

void UPalmBeachPropsKeeper::Hide(UStaticMeshComponent* Part, FOut& Out)
{
    Out.Parts.Add(Part);
    Out.CollisionWas.Add(uint8(Part->GetCollisionEnabled()));
    Part->SetVisibility(false, false);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

AStaticMeshActor* UPalmBeachPropsKeeper::Loosen(UStaticMeshComponent* Part, const FPalmBeachPropRow& Row, bool bOwnBodies, TArray<AStaticMeshActor*>* Others)
{
    UWorld* World = GetWorld();
    UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
    if (!World || !Mesh) return nullptr;
    FindPieces();
    const FTransform At = Part->GetComponentTransform();
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    auto* Debris = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), At, Spawn);
    if (!Debris) return nullptr;
    UStaticMeshComponent* Body = Debris->GetStaticMeshComponent();
    Body->SetMobility(EComponentMobility::Movable);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetStaticMesh(Mesh);
    for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot) Body->SetMaterial(Slot, Part->GetMaterial(Slot));
    Debris->Tags.Add(FuLooseTag);
    Debris->Tags.Add(Row.Label);
    FOut Out;
    Out.Home = At;
    Out.Label = Row.Label;
    Out.At = World->GetTimeSeconds();
    float Kg = Row.Kg;
    TArray<UStaticMeshComponent*> Riders, Standing;
    OnTop(Part, Riders, Standing, 0);

    if (Row.bCanopy && bOwnBodies && Others && CVarCnAside.GetValueOnGameThread() != 0)
    {
        const FVector Foot = Part->GetComponentLocation();
        for (const FPiece& Piece : Pieces)
        {
            UStaticMeshComponent* Table = Piece.Part.Get();
            const FPalmBeachPropRow& TableRow = GFuRows[Piece.Row];
            if (TableRow.Class != 4 || TableRow.bRides || TableRow.bCanopy || TableRow.Level > FuSwitch() || !FuStands(Table) || Table == Part) continue;
            if (Table->GetCollisionEnabled() == ECollisionEnabled::NoCollision || FVector::DistSquared2D(Table->Bounds.Origin, Foot) > FMath::Square(45.)) continue;
            if (FMath::Abs(Table->Bounds.Origin.Z - Foot.Z) > 160.) continue;
            Standing.AddUnique(Table);
            ++GCnTables;
        }
    }

    Hide(Part, Out);
    if (!bOwnBodies || !Others)
    {
        Riders.Append(Standing);
        Standing.Reset();
    }
    for (UStaticMeshComponent* Rider : Riders)
    {
        const FPalmBeachPropRow* RiderRow = RowOf(Rider->GetStaticMesh());
        auto* Copy = NewObject<UStaticMeshComponent>(Debris, NAME_None, RF_Transient);
        Copy->SetMobility(EComponentMobility::Movable);
        Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Copy->SetCanEverAffectNavigation(false);
        Copy->SetStaticMesh(Rider->GetStaticMesh());
        for (int32 Slot = 0; Slot < Rider->GetNumMaterials(); ++Slot) Copy->SetMaterial(Slot, Rider->GetMaterial(Slot));
        Copy->SetupAttachment(Body);
        Copy->RegisterComponent();
        Copy->SetWorldTransform(Rider->GetComponentTransform());
        if (RiderRow) Kg += RiderRow->Kg;
        Hide(Rider, Out);
        ++RidersTaken;
    }

    Body->SetCollisionObjectType(ECC_PhysicsBody);
    Body->SetCollisionResponseToAllChannels(ECR_Ignore);
    Body->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
    Body->SetCanEverAffectNavigation(false);
    Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Body->SetMassOverrideInKg(NAME_None, FMath::Max(Kg, .5f));
    Body->SetMaxDepenetrationVelocity(NAME_None, 200.f);

    CnFootHeavy(Body, Row);

    OutOfPlace.Add(Debris, MoveTemp(Out));
    OnLoose.Broadcast(Debris);
    for (UStaticMeshComponent* More : Standing)
        if (const FPalmBeachPropRow* MoreRow = RowOf(More->GetStaticMesh()))
            if (AStaticMeshActor* MoreBody = Loosen(More, *MoreRow, true, Others))
            {
                Others->Add(MoreBody);
                ++OnTopTaken;
            }
    return Debris;
}

int32 UPalmBeachPropsKeeper::GiveWay(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle)
{
    UWorld* World = GetWorld();
    auto* Part = Cast<UStaticMeshComponent>(Hit.GetComponent());
    if (!World || !Part || Part->IsA<UInstancedStaticMeshComponent>()) return -1;
    const AActor* Owner = Part->GetOwner();
    if (!Owner || Owner->ActorHasTag(FuLooseTag))
    {

        if (Owner && OutOfPlace.Contains(const_cast<AStaticMeshActor*>(Cast<AStaticMeshActor>(Owner))))
        {
            LastGiveKg = FuKgOf(Part);
            LastGiveShare = 0.f;
            LastGiveFrame = GFrameCounter;
            LastGiveBy = Vehicle;
        }
        return -1;
    }
    Begin();
    if (OutOfPlace.Num() > 0) Sweep();
    const FPalmBeachPropRow* Row = RowOf(Part->GetStaticMesh());
    if (!Row)
    {
        float Share = 0.f;
        if (!Vehicle || !UPalmHedge::Through(Hit, Velocity, ClosingSpeedCm, *Vehicle, Share)) return -1;
        LastGiveKg = 30.f;          // it is soft: the car shows little of it
        LastGiveShare = Share;
        LastGiveFrame = GFrameCounter;
        LastGiveBy = Vehicle;
        return 1;
    }
    const bool bTrace = CVarFuTrace.GetValueOnGameThread() != 0;
    const FName Met = Row->Label;

    if (Row->bRides)
    {
        UStaticMeshComponent* Carrier = CarrierOf(Part);
        const FPalmBeachPropRow* CarrierRow = Carrier ? RowOf(Carrier->GetStaticMesh()) : nullptr;
        if (!CarrierRow || CarrierRow->bRides)
        {
            if (bTrace) UE_LOG(LogTemp, Display, TEXT("PALM_FU stay label=%s why=rides-on-a-wall at=%s"), *Met.ToString(), *Part->GetComponentLocation().ToCompactString());
            return -1;
        }
        Part = Carrier;
        Row = CarrierRow;
    }
    if (Row->Level > FuSwitch())
    {
        if (bTrace) UE_LOG(LogTemp, Display, TEXT("PALM_FU stay label=%s why=only-proposed at=%s"), *Row->Label.ToString(), *Part->GetComponentLocation().ToCompactString());
        return -1;
    }

    if (CVarL2.GetValueOnGameThread() != 0)
    {
        int32 Down = 0;
        FindPieces();
        for (; Down < 8; ++Down)
        {
            UStaticMeshComponent* Under = CarrierOf(Part);
            const FPalmBeachPropRow* UnderRow = Under && Under != Part ? RowOf(Under->GetStaticMesh()) : nullptr;
            if (!UnderRow)
                for (const FPiece& Piece : Pieces)
                {
                    UStaticMeshComponent* Other = Piece.Part.Get();
                    if (!Other || Other == Part || !FuCounts(Piece.Row) || GFuRows[Piece.Row].bRides || !FuStands(Other) || Other->GetCollisionEnabled() == ECollisionEnabled::NoCollision || !L2LiesOn(Part, Other)) continue;
                    Under = Other;
                    UnderRow = &GFuRows[Piece.Row];
                    break;
                }
            if (!UnderRow || UnderRow->bRides || UnderRow->bCanopy || UnderRow->Level > FuSwitch() || !FuStands(Under) || Under->GetCollisionEnabled() == ECollisionEnabled::NoCollision) break;

            const double Lowest = Part->Bounds.Origin.Z - Part->Bounds.BoxExtent.Z;
            if (Lowest < Under->Bounds.Origin.Z - Under->Bounds.BoxExtent.Z + 4. || Lowest < Under->Bounds.Origin.Z + Under->Bounds.BoxExtent.Z - 12.) break;
            Part = Under;
            Row = UnderRow;
        }
        if (Down > 0)
        {
            ++GL2Piles;
            if (bTrace) UE_LOG(LogTemp, Display, TEXT("PALM_L2 pile n=%d met=%s foot=%s pieces_down=%d at=%s"), GL2Piles, *Met.ToString(), *Row->Label.ToString(), Down, *Part->GetComponentLocation().ToCompactString());
        }
    }

    float Threshold = 0.f, Transfer = 0.f, Spin = 0.f;
    int32 Surface = 0;
    bool bAnchored = false;
    if (!FPalmWorldDamage::ClassNumbers(Row->Class, Threshold, Transfer, Spin, Surface, bAnchored)) return -1;
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();

    const float Need = FMath::Max(Threshold, Row->Kg > Rule->ShoveMaxKg ? 400.f * Rule->LyingThresholdShare : 0.f);
    const APalmVehicle* Car = Cast<APalmVehicle>(Vehicle);

    if (bInside) ClosingSpeedCm = FMath::Max(ClosingSpeedCm, Need + 1.f);
    if (ClosingSpeedCm < Need)
    {
        ++Stayed;
        if (bTrace) UE_LOG(LogTemp, Display, TEXT("PALM_FU stay label=%s why=too-slow closing_kmh=%.1f need_kmh=%.1f at=%s"), *Row->Label.ToString(),
            ClosingSpeedCm * .036f, Need * .036f, *Part->GetComponentLocation().ToCompactString());
        return 0;
    }
    const FVector Stood = Part->GetComponentLocation();
    const int32 RidersBefore = RidersTaken, OnTopBefore = OnTopTaken;
    TArray<AStaticMeshActor*> Bodies;
    AStaticMeshActor* First = Loosen(Part, *Row, true, &Bodies);
    if (!First) return -1;
    Bodies.Insert(First, 0);
    auto* Keeper = World->GetSubsystem<UPalmWorldDebris>();
    float Launch = 0.f, KgAll = 0.f;
    for (AStaticMeshActor* Debris : Bodies)
    {
        UStaticMeshComponent* Body = Debris->GetStaticMeshComponent();
        KgAll += FuKgOf(Body);

        if (Keeper)
        {
            Keeper->BeginKnock(nullptr, Debris->GetActorTransform());
            Keeper->Track(Debris);
            Keeper->EndKnock();
        }

        const FPalmBeachPropRow* OwnRow = CVarL2.GetValueOnGameThread() != 0 ? CnRowOf(Body) : nullptr;
        if (OwnRow && OwnRow->Start != 0)
        {
            Body->SetLinearDamping(.2f);
            Body->SetAngularDamping(.5f);
            Body->SetSimulatePhysics(true);
            L2Start(Debris, Velocity, ClosingSpeedCm, Vehicle, false);
        }
        else

        if (!Keeper || Keeper->KnockBody(Debris, Hit.ImpactNormal, Velocity, ClosingSpeedCm, Vehicle, false) != 1)
        {

            FVector Direction = Velocity.GetSafeNormal2D();
            if (Direction.IsNearlyZero()) Direction = (-Hit.ImpactNormal).GetSafeNormal2D();
            if (Direction.IsNearlyZero()) Direction = FVector::ForwardVector;
            const float Go = FMath::Clamp(ClosingSpeedCm * Transfer, 35.f, 850.f);
            Body->SetLinearDamping(.34f);
            Body->SetAngularDamping(.85f);
            Body->SetSimulatePhysics(true);
            Body->SetPhysicsLinearVelocity(Direction * Go + FVector::UpVector * FMath::Clamp(Go * .12f, 8.f, 65.f));
            Body->SetPhysicsAngularVelocityInDegrees(FVector::CrossProduct(FVector::UpVector, Direction) * FMath::Clamp(ClosingSpeedCm * Spin, 36.f, 220.f));
        }

        else CnThrowAside(Debris, Velocity, ClosingSpeedCm, Vehicle);

        if (Debris == First) Launch = float(Body->GetPhysicsLinearVelocity().Size());
    }
    if (auto* Effects = World->GetSubsystem<UPalmImpactFeedback>())
        Effects->PropBreak(Hit.ImpactPoint, Hit.ImpactNormal, ClosingSpeedCm, static_cast<EPalmDebrisSurface>(Surface), First->GetStaticMeshComponent());
    ++Given;

    LastGiveKg = KgAll;
    LastGiveShare = 0.f;
    LastGiveFrame = GFrameCounter;
    LastGiveBy = Vehicle;
    UE_LOG(LogTemp, Display, TEXT("PALM_FU give n=%d label=%s met=%s kg=%.1f class=%d closing_kmh=%.1f car_kmh=%.1f need_kmh=%.1f launch_kmh=%.1f stood=%s riders=%d on_top=%d by=%s driver=%d out_of_place=%d"),
        Given, *Row->Label.ToString(), *Met.ToString(), First->GetStaticMeshComponent()->GetMass(), Row->Class, ClosingSpeedCm * .036f, float(Velocity.Size2D()) * .036f, Need * .036f,
        Launch * .036f, *Stood.ToCompactString(), RidersTaken - RidersBefore, OnTopTaken - OnTopBefore, Car ? *Car->GetDisplayName() : TEXT("-"),
        Car && Car->GetDriverCharacter() ? 1 : 0, OutOfPlace.Num());
    return 1;
}

FVector FPalmBeachProps::ClearLying(AActor* Vehicle, UBoxComponent* Hull, const FVector& From, const FVector& Step, const FQuat& Turn, const FVector& Velocity, float CarKg)
{
    UWorld* World = Vehicle ? Vehicle->GetWorld() : nullptr;
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    if (!Self || !Hull || Self->OutOfPlace.Num() == 0 || CVarFuLying.GetValueOnGameThread() == 0) return FVector::ZeroVector;

    const FVector Own = Turn.UnrotateVector(Step);
    const FVector Extent = Hull->GetScaledBoxExtent() + FVector(FMath::Abs(Own.X) * .5 + 12., FMath::Abs(Own.Y) * .5 + 12., FMath::Abs(Own.Z) * .5 + 6.);
    TArray<FOverlapResult> Found;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmFuLying), false, Vehicle);
    if (!World->OverlapMultiByObjectType(Found, From + Step * .5, Turn, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeBox(Extent), Params))
        return FVector::ZeroVector;
    auto* Keeper = World->GetSubsystem<UPalmWorldDebris>();
    const UPalmPropBlastSettings* Rule = GetDefault<UPalmPropBlastSettings>();
    const float Pace = float(Velocity.Size2D());
    const FVector Against = -Velocity.GetSafeNormal2D();
    const APalmVehicle* Car = Cast<APalmVehicle>(Vehicle);
    FVector Lost = FVector::ZeroVector;
    TArray<AStaticMeshActor*, TInlineAllocator<16>> Seen;
    for (const FOverlapResult& Item : Found)
    {
        auto* Body = Cast<AStaticMeshActor>(Item.GetActor());
        if (!Body || Seen.Contains(Body)) continue;
        Seen.Add(Body);
        const UPalmBeachPropsKeeper::FOut* Out = Self->OutOfPlace.Find(Body);
        UStaticMeshComponent* Part = Body->GetStaticMeshComponent();

        if (!Out || !Part || Part->IsSimulatingPhysics()) continue;

        Hull->IgnoreActorWhenMoving(Body, true);
        if (Pace < FuCrawlCm || !Keeper)
        {
            ++Self->LyingPassed;
            continue;
        }

        const float Kg = FuKgOf(Part);
        const float Need = Kg > Rule->ShoveMaxKg ? 400.f * Rule->LyingThresholdShare : 0.f;
        if (Keeper->KnockBody(Body, Against, Velocity, FMath::Max(Pace, Need + 1.f), Vehicle, false) != 1) continue;

        CnThrowAside(Body, Velocity, Pace, Vehicle);

        L2Start(Body, Velocity, Pace, Vehicle, true);

        const float Took = FuTaken(Kg, CarKg, Pace);
        Lost += Against * Took;
        ++Self->LyingKnocked;
        UE_LOG(LogTemp, Display, TEXT("PALM_FU lying n=%d label=%s kg=%.1f car_kmh=%.1f took_kmh=%.2f by=%s driver=%d"), Self->LyingKnocked, *Out->Label.ToString(), Kg,
            Pace * .036f, Took * .036f, Car ? *Car->GetDisplayName() : TEXT("-"), Car && Car->GetDriverCharacter() ? 1 : 0);
    }
    return Lost;
}

bool FPalmBeachProps::GiveWayInside(const FHitResult& Hit, const FVector& Velocity, AActor* Vehicle, float CarKg, FVector& Lost)
{
    Lost = FVector::ZeroVector;
    UPalmBeachPropsKeeper* Self = Vehicle ? FuKeeper(Vehicle->GetWorld()) : nullptr;
    const float Pace = float(Velocity.Size2D());
    if (!Self || !Hit.bStartPenetrating || Pace < FuCrawlCm || CVarFuLying.GetValueOnGameThread() == 0) return false;
    Self->bInside = true;
    const int32 Gave = Self->GiveWay(Hit, Velocity, Pace, Vehicle);
    Self->bInside = false;
    if (Gave != 1) return false;
    const float Kg = Self->LastGiveKg, Share = Self->LastGiveShare;
    Self->LastGiveKg = Self->LastGiveShare = 0.f;
    Lost = -Velocity.GetSafeNormal2D() * (Share > 0.f ? Pace * Share : FuTaken(Kg, CarKg, Pace));
    ++Self->InsideGiven;
    return true;
}

float FPalmBeachProps::DentShare(const AActor* Vehicle, float CarKg, float FlatShare)
{
    const UPalmBeachPropsKeeper* Self = Vehicle ? FuKeeper(Vehicle->GetWorld()) : nullptr;
    if (!Self || Self->LastGiveFrame != GFrameCounter || Self->LastGiveBy.Get() != Vehicle || Self->LastGiveKg <= 0.f || CVarFuPace.GetValueOnGameThread() == 0) return FlatShare;
    return FMath::Min(FlatShare, FMath::Sqrt(Self->LastGiveKg / FMath::Max(CarKg, 1.f) * (1.f - FuBounce * FuBounce)));
}

FVector FPalmBeachProps::PaceByWeight(const AActor* Vehicle, const FVector& N, float ClosingSpeedCm, const FVector& YieldImpulse, float CarKg)
{
    UPalmBeachPropsKeeper* Self = Vehicle ? FuKeeper(Vehicle->GetWorld()) : nullptr;
    if (!Self || Self->LastGiveFrame != GFrameCounter || Self->LastGiveBy.Get() != Vehicle || Self->LastGiveKg <= 0.f) return FVector::ZeroVector;
    const float Kg = Self->LastGiveKg, Share = Self->LastGiveShare;
    Self->LastGiveKg = Self->LastGiveShare = 0.f;
    if (CVarFuPace.GetValueOnGameThread() == 0) return FVector::ZeroVector;
    const FVector ByWeight = N * (Share > 0.f ? ClosingSpeedCm * Share : FuTaken(Kg, CarKg, ClosingSpeedCm));
    ++Self->PacedByWeight;
    if (CVarFuTrace.GetValueOnGameThread() != 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_FU pace n=%d kg=%.1f car_kg=%.0f closing_kmh=%.1f flat_kmh=%.2f by_weight_kmh=%.2f"), Self->PacedByWeight, Kg, CarKg,
            ClosingSpeedCm * .036f, float(YieldImpulse.Size2D()) * .036f, float(ByWeight.Size2D()) * .036f);
    return ByWeight - YieldImpulse;
}

FString UPalmBeachPropsKeeper::Status(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmBeachPropsKeeper* Self = FuKeeper(World);
    if (!Self) return TEXT("none");
    int32 Simulating = 0, Bodies = 0;
    for (const auto& Pair : Self->OutOfPlace)
        if (const AStaticMeshActor* Body = Pair.Key.Get())
        {
            ++Bodies;
            if (Body->GetStaticMeshComponent() && Body->GetStaticMeshComponent()->IsSimulatingPhysics()) ++Simulating;
        }
    return FString::Printf(TEXT("record=%d switch=%d rows=%d pieces=%d given=%d stayed=%d back=%d blasted=%d riders=%d on_top=%d out_of_place=%d bodies=%d simulating=%d look_ms=%.2f lying=%d pace=%d lying_knocked=%d paced=%d"),
        FPalmBeachProps::Record(World) ? 1 : 0, FuSwitch(), int32(UE_ARRAY_COUNT(GFuRows)), Self->Pieces.Num(), Self->Given, Self->Stayed, Self->Back, Self->Blasted,
        Self->RidersTaken, Self->OnTopTaken, Self->OutOfPlace.Num(), Bodies, Simulating, Self->LookMs, CVarFuLying.GetValueOnGameThread(), CVarFuPace.GetValueOnGameThread(),
        Self->LyingKnocked, Self->PacedByWeight) + FString::Printf(TEXT(" inside_given=%d pace_factor=%.2f"), Self->InsideGiven, CVarFuPaceFactor.GetValueOnGameThread())

        + FString::Printf(TEXT(" aside=%d thrown_aside=%d foot_heavy=%d feet_set=%d tables_with_parasols=%d"), CVarCnAside.GetValueOnGameThread(), GCnThrown, CVarCnFoot.GetValueOnGameThread(), GCnFootSet, GCnTables)

        + FString::Printf(TEXT(" l2=%d l2_posts=%d l2_slides=%d l2_shoved=%d l2_piles=%d"), CVarL2.GetValueOnGameThread(), GL2Posts, GL2Slides, GL2Shoved, GL2Piles);

}

FString UPalmBeachPropsKeeper::Loose(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmBeachPropsKeeper* Self = FuKeeper(World);
    FString Text;
    if (!Self) return Text;
    for (const auto& Pair : Self->OutOfPlace)
    {
        const AStaticMeshActor* Actor = Pair.Key.Get();
        const UStaticMeshComponent* Body = Actor ? Actor->GetStaticMeshComponent() : nullptr;
        if (!Body) continue;
        const bool bLive = Body->IsSimulatingPhysics();
        const FVector At = Body->Bounds.Origin, Home = Pair.Value.Home.GetLocation();

        const FVector FootAt = Body->GetStaticMesh() ? Body->GetComponentTransform().TransformPosition(CnFootLocal(Body->GetStaticMesh(), 0.f)) : At;
        Text += FString::Printf(TEXT("%s %.1f %.1f %.1f %.1f %d %.1f %.1f %.1f %.2f %.3f %.1f %.1f\n"), *Pair.Value.Label.ToString(), At.X, At.Y, At.Z,
            bLive ? Body->GetPhysicsLinearVelocity().Size() : 0., bLive ? 1 : 0, Home.X, Home.Y, Home.Z, World->GetTimeSeconds() - Pair.Value.At,
            Body->GetUpVector().Z, FootAt.Z - (Body->Bounds.Origin.Z - Body->Bounds.BoxExtent.Z), Body->Bounds.Origin.Z + Body->Bounds.BoxExtent.Z);

    }
    return Text;
}

FString UPalmBeachPropsKeeper::Kinds(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    UPalmBeachPropsKeeper* Self = FuKeeper(World);
    FString Text;
    if (!Self) return Text;
    Self->Begin();
    Self->PiecesLevels = -1;
    Self->FindPieces();
    TArray<int32> Count, Blocking;
    TArray<const UStaticMesh*> Meshes;
    Count.SetNumZeroed(UE_ARRAY_COUNT(GFuRows));
    Blocking.SetNumZeroed(UE_ARRAY_COUNT(GFuRows));
    Meshes.SetNumZeroed(UE_ARRAY_COUNT(GFuRows));
    for (const FPiece& Piece : Self->Pieces)
    {
        const UStaticMeshComponent* Part = Piece.Part.Get();
        if (!Part) continue;
        ++Count[Piece.Row];
        Meshes[Piece.Row] = Part->GetStaticMesh();
        if (FuStands(Part) && Part->GetCollisionEnabled() != ECollisionEnabled::NoCollision && Part->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block) ++Blocking[Piece.Row];
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(GFuRows); ++I)
    {
        const UBodySetup* Setup = Meshes[I] ? Meshes[I]->GetBodySetup() : nullptr;
        const FVector Size = Meshes[I] ? Meshes[I]->GetBounds().BoxExtent * 2. : FVector::ZeroVector;
        Text += FString::Printf(TEXT("%s %s class=%d kg=%.1f level=%d rides=%d in_world=%d block_a_car=%d size=%.0fx%.0fx%.0f boxes=%d hulls=%d balls=%d capsules=%d trace=%d\n"),
            *GFuRows[I].Mesh.ToString(), *GFuRows[I].Label.ToString(), GFuRows[I].Class, GFuRows[I].Kg, GFuRows[I].Level, GFuRows[I].bRides ? 1 : 0, Count[I], Blocking[I],
            Size.X, Size.Y, Size.Z, Setup ? Setup->AggGeom.BoxElems.Num() : -1, Setup ? Setup->AggGeom.ConvexElems.Num() : -1, Setup ? Setup->AggGeom.SphereElems.Num() : -1,
            Setup ? Setup->AggGeom.SphylElems.Num() : -1, Setup ? int32(Setup->CollisionTraceFlag.GetValue()) : -1);
    }
    return Text;
}
