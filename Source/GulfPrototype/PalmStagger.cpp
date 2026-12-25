#include "PalmStagger.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmMelee.h"
#include "PalmPed.h"
#include "PalmVehicle.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "ReferenceSkeleton.h"

namespace
{
TAutoConsoleVariable<int32> CVarStagger(TEXT("palm.Stagger"), 1,
    TEXT("1 = who is hit and stays on his feet gives the way the blow goes, throws his arms out and takes a step or two before he stands again; blow after blow he stands worse. 0 = a blow moves nobody, as before."));
TAutoConsoleVariable<int32> CVarStaggerFalls(TEXT("palm.Stagger.Falls"), 1,
    TEXT("With palm.Stagger 1: 1 = who is hit too hard, or once too often, goes down the way the blow goes, hands first, and gets up again by himself. The player only for a car, a blast or the fourth fist in a row. 0 = he keeps his feet."));
TAutoConsoleVariable<float> CVarStaggerMuch(TEXT("palm.Stagger.Much"), 1.f, TEXT("How far a blow bends and moves him, times the usual."));

/** The capsule has gone on under a pose that was made for where it stood: the pose stays where it is in the world, or he would jump for one frame. */
void StaggerKeep(USkeletalMeshComponent& Mesh, const FTransform& Was)
{
    const FTransform Goes = Was.GetRelativeTransform(Mesh.GetComponentTransform());
    if (Goes.Equals(FTransform::Identity, 1.e-3)) return;
    for (FTransform& Bone : const_cast<TArray<FTransform>&>(Mesh.GetComponentSpaceTransforms())) Bone = Bone * Goes;
    Mesh.UpdateChildTransforms(EUpdateTransformFlags::OnlyUpdateIfUsingSocket);
}

bool StaggerDead(const ACharacter& Who)
{
    const AGulfCharacter* Hero = Cast<AGulfCharacter>(&Who);
    const APalmPed* Ped = Cast<APalmPed>(&Who);
    return (Hero && Hero->IsDead()) || (Ped && !Ped->IsAvailable());
}

const TCHAR* StaggerWord(EPalmHurt Kind)
{
    switch (Kind)
    {
    case EPalmHurt::Punch: return TEXT("punch");
    case EPalmHurt::Shot: return TEXT("shot");
    case EPalmHurt::Car: return TEXT("car");
    case EPalmHurt::Dazed: return TEXT("dazed");
    default: return TEXT("blast");
    }
}
const TCHAR* StaggerPart(FPalmStaggerBlow::EPart Part)
{
    switch (Part)
    {
    case FPalmStaggerBlow::Head: return TEXT("head");
    case FPalmStaggerBlow::Chest: return TEXT("chest");
    case FPalmStaggerBlow::Belly: return TEXT("belly");
    default: return TEXT("leg");
    }
}

FAutoConsoleCommandWithWorldAndArgs CmdStaggerTry(TEXT("palm.Stagger.Try"),
    TEXT("palm.Stagger.Try hero|ped punch|shot|blast left|right|front|back head|chest|belly|shoulder_l|shoulder_r|thigh_l|thigh_r [damage]: the player, or the nearest one before him, takes this blow from that side of his."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmStaggerWorld* Reels = UPalmStaggerWorld::Of(World)) Reels->Try(Args);
    }));
}

/** One who was hit not long ago. */
struct UPalmStaggerWorld::FOne
{
    TWeakObjectPtr<ACharacter> Who;
    TWeakObjectPtr<USkeletalMeshComponent> Mesh;
    TSharedPtr<const FPalmLimbs> Limbs;
    FDelegateHandle Hook;
    FPalmStaggerReel Reel;
    FVector Carry = FVector::ZeroVector;    // the capsule goes this far once the frame has its poses
    uint64 Posed = 0, HitFrame = 0;
    double HitAt = -100., Began = 0.;
    float Holds = 0.f, Gun = 0.f;
    bool bRates = false, bPinned = false, bTold = true;
    int32 Blows = 0, Fists = 0;             // Fists: so many in a row
    double FistAt = -100.;
    FVector From = FVector::ZeroVector, Way = FVector::ZeroVector;
    double LeanMost = 0., LeanOff = 0.;     // the head went this far, so many degrees beside the way of the blow

    // Down and up again.
    bool bDown = false, bThud = false, bUp = false, bThrown = false, bFloor = false;
    FPalmTumble Tumble;
    EPalmLies Lies = EPalmLies::Back;
    FTransform Stage;                       // the floor of the fall, in the world: at his feet, along the way he falls
    TArray<FTransform> Was;                 // how he stood or lay before, in the world
    float T = 0.f, Joins = .16f, Fades = 0.f, Deep = 0.f, Starts = 0.f;
    float Sole = -1.f;                      // so far over the ground his mesh begins, as he stood
    FVector Drift = FVector::ZeroVector;    // still to go along with the blow, cm
    FVector Last = FVector::ZeroVector;     // where he was a frame ago
    double DownAt = 0.;
};

UPalmStaggerWorld* UPalmStaggerWorld::Of(const UObject* Any)
{
    const UWorld* World = Any ? Any->GetWorld() : nullptr;
    return World ? World->GetSubsystem<UPalmStaggerWorld>() : nullptr;
}

bool PalmStagger::IsOn() { return CVarStagger.GetValueOnGameThread() != 0; }

bool PalmStagger::Falls() { return IsOn() && CVarStaggerFalls.GetValueOnGameThread() != 0; }

bool PalmStagger::Hit(AActor* Who, const FVector& Point, const FVector& Impulse, AActor* By, EPalmHurt Kind)
{
    ACharacter* Person = Cast<ACharacter>(Who);
    UPalmStaggerWorld* Reels = Person && IsOn() ? UPalmStaggerWorld::Of(Person) : nullptr;
    return Reels && Reels->Hit(*Person, Point, Impulse, By, Kind);
}

bool PalmStagger::Hurt(ACharacter& Who, float Applied, const FDamageEvent* Event, AActor* Causer)
{
    UPalmStaggerWorld* Reels = IsOn() ? UPalmStaggerWorld::Of(&Who) : nullptr;
    return Reels && Reels->Hurt(Who, Applied, Event, Causer);
}

bool PalmStagger::Holds(const ACharacter& Who)
{
    const UPalmStaggerWorld* Reels = IsOn() ? UPalmStaggerWorld::Of(&Who) : nullptr;
    const UPalmStaggerWorld::FOne* One = Reels ? Reels->Have(Who) : nullptr;
    return One && (One->Holds > 0.f || One->bDown);
}

bool PalmStagger::IsDown(const ACharacter& Who)
{
    const UPalmStaggerWorld* Reels = IsOn() ? UPalmStaggerWorld::Of(&Who) : nullptr;
    const UPalmStaggerWorld::FOne* One = Reels ? Reels->Have(Who) : nullptr;
    return One && One->bDown && !One->bUp;
}

bool PalmStagger::GetUp(ACharacter& Who, TArray<FTransform>&& Lay, bool bFaceUp, float Hurry)
{
    UPalmStaggerWorld* Reels = IsOn() ? UPalmStaggerWorld::Of(&Who) : nullptr;
    return Reels && Reels->GetUp(Who, MoveTemp(Lay), bFaceUp, Hurry);
}

float PalmStagger::Unsteady(const ACharacter& Who)
{
    const UPalmStaggerWorld* Reels = UPalmStaggerWorld::Of(&Who);
    const UPalmStaggerWorld::FOne* One = Reels ? Reels->Have(Who) : nullptr;
    return One ? One->Reel.Shaky : 0.f;
}

void PalmStagger::Rest(const ACharacter& Who)
{
    if (UPalmStaggerWorld* Reels = UPalmStaggerWorld::Of(&Who)) Reels->Drop(Who);
}

TStatId UPalmStaggerWorld::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStaggerWorld, STATGROUP_Tickables); }

UPalmStaggerWorld::FOne* UPalmStaggerWorld::Find(const ACharacter& Who) const
{
    for (const TSharedPtr<FOne>& One : All) if (One->Who == &Who) return One.Get();
    return nullptr;
}

const UPalmStaggerWorld::FOne* UPalmStaggerWorld::Have(const ACharacter& Who) const { return Find(Who); }

TSharedPtr<const FPalmLimbs> UPalmStaggerWorld::LimbsOf(const USkeletalMeshComponent& Mesh)
{
    const USkeletalMesh* Asset = Mesh.GetSkeletalMeshAsset();
    if (!Asset) return nullptr;
    if (const TSharedPtr<const FPalmLimbs>* Known = Limbs.Find(Asset)) return *Known;
    const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
    TArray<FName> Names;
    TArray<int32> Parents;
    for (int32 I = 0; I < Bones.GetNum(); ++I)
    {
        Names.Add(Bones.GetBoneName(I));
        Parents.Add(Bones.GetParentIndex(I));
    }
    const TSharedPtr<FPalmLimbs> New = MakeShared<FPalmLimbs>();
    New->Find(Names, Parents, Bones.GetRefBonePose());
    UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER limbs mesh=%s bones=%d good=%d leg=%.1f"), *Asset->GetName(), Names.Num(), New->bGood ? 1 : 0, New->Leg);
    Limbs.Add(Asset, New);
    return New;
}

void UPalmStaggerWorld::Let(FOne& One)
{
    if (USkeletalMeshComponent* Mesh = One.Mesh.Get())
    {
        if (One.Hook.IsValid()) Mesh->UnregisterOnBoneTransformsFinalizedDelegate(One.Hook);
        Mesh->bEnableUpdateRateOptimizations = One.bRates;
    }
    One.Hook.Reset();
    // We had taken his feet from him until he stands. Who is dead, put away with the crowd, or has stood up since and goes through the door of a car, is somebody else's.
    ACharacter* Who = One.Who.Get();
    if ((One.bPinned || (One.bDown && !One.bUp)) && Who && !StaggerDead(*Who) && !Who->GetAttachParentActor() && !(Who->IsHidden() && Who->IsA<APalmPed>()) && Who->GetCharacterMovement()->MovementMode == MOVE_None && !Who->GetMesh()->IsSimulatingPhysics())
        Who->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    One.bPinned = One.bDown = false;
}

void UPalmStaggerWorld::Drop(const ACharacter& Who)
{
    for (int32 I = All.Num() - 1; I >= 0; --I)
        if (All[I]->Who == &Who) { All[I]->bPinned = All[I]->bDown = false; Let(*All[I]); All.RemoveAtSwap(I); }
}

void UPalmStaggerWorld::Deinitialize()
{
    for (const TSharedPtr<FOne>& One : All) Let(*One);
    All.Reset();
    Super::Deinitialize();
}

void UPalmStaggerWorld::OnPoint(AActor* Damaged, float, AController*, FVector At, UPrimitiveComponent*, FName, FVector From, const UDamageType*, AActor*)
{
    Last.Frame = GFrameCounter; Last.At = At; Last.Way = From; Last.bBlast = false;
}

void UPalmStaggerWorld::OnRadial(AActor* Damaged, float, const UDamageType*, FVector Origin, const FHitResult&, AController*, AActor*)
{
    Last.Frame = GFrameCounter; Last.At = Origin; Last.Way = FVector::ZeroVector; Last.bBlast = true;
}

bool UPalmStaggerWorld::Hurt(ACharacter& Who, float Applied, const FDamageEvent* Event, AActor* Causer)
{
    if (Applied <= 0.f) return false;
    const FVector Middle = Who.GetActorLocation();
    FVector Way = Causer && Causer != &Who ? (Middle - Causer->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Way);
    const bool bEvent = Event != nullptr, bLast = !bEvent && Last.Frame == GFrameCounter;
    const bool bPoint = bEvent ? Event->IsOfType(FPointDamageEvent::ClassID) : bLast && !Last.bBlast, bBlast = bEvent ? Event->IsOfType(FRadialDamageEvent::ClassID) : bLast && Last.bBlast;
    if (bLast) Last.Frame = 0;
    if (bPoint)
    {
        const FPointDamageEvent* Point = bEvent ? static_cast<const FPointDamageEvent*>(Event) : nullptr;
        FVector At = Point ? FVector(Point->HitInfo.ImpactPoint) : Last.At;
        Way = (Point ? FVector(Point->ShotDirection) : Last.Way).GetSafeNormal2D();
        if (FVector::DistSquared2D(At, Middle) > FMath::Square(120.)) At = Middle + FVector(0., 0., 35.) - Way * 12.;
        const EPalmHurt Kind = bSays ? Says : EPalmHurt::Shot;
        return Hit(Who, At, Way * (Kind == EPalmHurt::Punch ? 120. : FMath::GetMappedRangeValueClamped(FVector2f(5.f, 60.f), FVector2f(105.f, 170.f), Applied)), Causer, Kind);
    }
    if (bBlast)
    {
        const FVector Origin = bEvent ? static_cast<const FRadialDamageEvent*>(Event)->Origin : Last.At, Off = Middle - Origin;
        return Hit(Who, Middle + FVector(0., 0., 20.), Off.GetSafeNormal2D() * FMath::GetMappedRangeValueClamped(FVector2f(200.f, 700.f), FVector2f(340.f, 230.f), float(Off.Size())), Causer, EPalmHurt::Blast);
    }
    if (const APalmVehicle* Car = Cast<APalmVehicle>(Causer))
    {
        // Out of its way first of all, and along with it.
        const FVector Ahead = Car->GetActorForwardVector().GetSafeNormal2D() * (Car->GetSignedSpeed() < 0.f ? -1. : 1.), Across = Car->GetActorRightVector().GetSafeNormal2D();
        const FVector Out = Across * (((Middle - Car->GetActorLocation()) | Across) < 0. ? -1. : 1.);
        const float Kmh = Car->GetSpeedKmh();
        Way = (Ahead * .8 + Out).GetSafeNormal2D();
        return Hit(Who, Middle - FVector(0., 0., 40.) - Way * 18., Way * FMath::Clamp(120.f + 9.f * Kmh, 120.f, 420.f), Causer, EPalmHurt::Car);
    }
    if (Way.IsNearlyZero()) return false;
    if (FVector::DistSquared2D(Middle, Causer->GetActorLocation()) > FMath::Square(260.))
    {
        // A bullet nobody has followed to the end: a shoulder, the trunk or a leg.
        const float Luck = FMath::FRand();
        const float Off = FMath::FRandRange(Luck < .4f ? 17.f : Luck < .7f ? 9.f : 0.f, Luck < .4f ? 23.f : Luck < .7f ? 13.f : 10.f) * (FMath::RandBool() ? 1.f : -1.f);
        const FVector At = Middle - Way * 14. + Side * Off + FVector(0., 0., Luck < .4f ? FMath::FRandRange(44.f, 56.f) : Luck < .7f ? FMath::FRandRange(-48.f, -28.f) : FMath::FRandRange(8.f, 46.f));
        return Hit(Who, At, Way * 105., Causer, EPalmHurt::Shot);
    }
    // Fists: a left to the jaw, a right to the jaw, one to the belt.
    const int32 N = Punches++ % 3;
    const FVector Swings = N == 2 ? Way : (Way + Side * (N ? -1.1 : 1.1)).GetSafeNormal();
    return Hit(Who, Middle + FVector(0., 0., N == 2 ? 14. : 66.) - Swings * 12., Swings * FMath::GetMappedRangeValueClamped(FVector2f(6.f, 24.f), FVector2f(110.f, 150.f), Applied), Causer, EPalmHurt::Punch);
}

UPalmStaggerWorld::FOne* UPalmStaggerWorld::Take(ACharacter& Who)
{
    USkeletalMeshComponent* Mesh = Who.GetMesh();
    const TSharedPtr<const FPalmLimbs> Known = Mesh ? LimbsOf(*Mesh) : nullptr;
    if (!Known || !Known->bGood || Mesh->GetNumBones() != Known->Parent.Num()) return nullptr;
    FOne* One = Find(Who);
    if (!One)
    {
        const TSharedPtr<FOne> New = MakeShared<FOne>();
        New->Who = &Who; New->Mesh = Mesh;
        New->bRates = Mesh->bEnableUpdateRateOptimizations;
        Mesh->bEnableUpdateRateOptimizations = false;
        const TWeakPtr<FOne> Weak = New;
        New->Hook = Mesh->RegisterOnBoneTransformsFinalizedDelegate(FOnBoneTransformsFinalizedMultiCast::FDelegate::CreateLambda([Weak]
        {
            if (const TSharedPtr<FOne> Its = Weak.Pin()) Posed(*Its);
        }));
        All.Add(New);
        One = New.Get();
    }
    One->Limbs = Known;
    return One;
}

bool UPalmStaggerWorld::Hit(ACharacter& Who, const FVector& Point, const FVector& Impulse, AActor* By, EPalmHurt Kind)
{
    USkeletalMeshComponent* Mesh = Who.GetMesh();
    UCharacterMovementComponent* Move = Who.GetCharacterMovement();
    if (!Mesh || !Move || Who.IsHidden() || Who.GetAttachParentActor() || Mesh->IsSimulatingPhysics() || Move->MovementMode == MOVE_None || Impulse.SizeSquared2D() < 1.) return false;
    AGulfCharacter* Hero = Cast<AGulfCharacter>(&Who);
    APalmPed* Ped = Cast<APalmPed>(&Who);
    if (Hero && (Hero->IsDead() || Hero->IsSwimmingNow() || Hero->IsParachuteOpen())) return false;
    if (Ped && !Ped->IsAvailable()) return false;
    const double Now = GetWorld()->GetTimeSeconds();
    // Nobody sees it, or too many reel at once: he is thrown about as he always was.
    if (Ped && !Find(Who))
    {
        const APlayerController* PC = GetWorld()->GetFirstPlayerController();
        const bool bNear = PC && PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), Who.GetActorLocation()) < FMath::Square(4000.);
        if (!bNear || !Who.WasRecentlyRendered(.5f) || All.Num() >= (PalmCity::Now(GetWorld()).Late > .2f ? 3 : 10)) return false;
    }

    FOne* One = Take(Who);
    if (!One) return false;
    const TSharedPtr<const FPalmLimbs> Known = One->Limbs;
    if (Ped) FPalmCrowdPort::Detail(*Ped, 0.f);
    One->Gun = Hero ? (Hero->GetEquippedSlot() > 1 ? 1.f : Hero->GetEquippedSlot() == 1 ? .5f : 0.f) : Ped && Ped->IsOfficer() ? .5f : 0.f;

    const FTransform& Component = Mesh->GetComponentTransform();
    const TArray<FTransform>& Space = Mesh->GetComponentSpaceTransforms();
    const FVector Hip = Space[Known->At[FPalmLimbs::Hip]].GetLocation(), Local = Component.InverseTransformPosition(Point);
    const double Tall = FMath::Max(120., Space[Known->At[FPalmLimbs::Head]].GetLocation().Z), High = Local.Z / Tall;
    FPalmStaggerBlow Blow;
    Blow.Part = High > .91 ? FPalmStaggerBlow::Head : High > .74 ? FPalmStaggerBlow::Chest : High > .54 ? FPalmStaggerBlow::Belly : FPalmStaggerBlow::Leg;
    Blow.Way = Component.InverseTransformVectorNoScale(FVector(Impulse.X, Impulse.Y, 0.)).GetSafeNormal2D();
    Blow.Point = FVector(FMath::Clamp(Local.X - Hip.X, -24., 24.), FMath::Clamp(Local.Y - Hip.Y, -14., 14.), 0.);
    const double Speed = Impulse.Size2D();
    // One bullet after the other: the body has not come back yet, and has less to give.
    const double Again = Kind == EPalmHurt::Shot && Now - One->HitAt < .35 ? .6 : 1.;
    Blow.Power = float(FMath::Clamp(Speed / 120., .4, 2.) * Again * FMath::Clamp(CVarStaggerMuch.GetValueOnGameThread(), 0.f, 3.f));
    const double Carries = Kind == EPalmHurt::Punch ? 44. : Kind == EPalmHurt::Shot ? 30. : Kind == EPalmHurt::Car ? 46. : 40.;
    // Who runs under the player's own hand is not to be thrown about at every bullet.
    const bool bRuns = Who.GetVelocity().SizeSquared2D() > FMath::Square(60.f);
    Blow.Slide = float(Carries * Blow.Power * (Hero && bRuns ? .35 : 1.) * (Blow.Part == FPalmStaggerBlow::Leg ? .7 : 1.));
    const float Costs = Kind == EPalmHurt::Punch || Kind == EPalmHurt::Dazed ? .28f : Kind == EPalmHurt::Shot ? .10f : .45f;
    const float Stood = One->Reel.Shaky;
    One->Reel.Shaky = FMath::Min(1.f, Stood + Costs * float(FMath::Clamp(Speed / 120., .4, 2.)));
    if (Kind == EPalmHurt::Punch)
    {
        One->Fists = Now - One->FistAt < 2.5 ? One->Fists + 1 : 1;
        One->FistAt = Now;
    }
    if (One->bTold)
    {
        One->bTold = false;
        One->Began = Now; One->From = Who.GetActorLocation(); One->Blows = 0;
        One->LeanMost = One->LeanOff = 0.;
    }
    One->Way = FVector(Impulse.X, Impulse.Y, 0.).GetSafeNormal();
    One->HitAt = Now; One->HitFrame = GFrameCounter; ++One->Blows;
    Blow.bWound = Kind == EPalmHurt::Shot;
    One->Reel.Blow(Blow, One->Way);
    One->Holds = Kind == EPalmHurt::Shot ? .5f : .75f;
    if (Ped)
    {
        // His feet are his business now.
        Move->Velocity = FVector(0., 0., FMath::Min(0., Move->Velocity.Z));
    }
    // A car that wants to throw him up finds him busy for this one frame.
    if (Kind == EPalmHurt::Car && Move->IsMovingOnGround()) { Move->SetMovementMode(MOVE_None); One->bPinned = true; }
    UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER hit who=%s hero=%d kind=%s part=%s from_deg=%.0f side_cm=%.0f high=%.2f speed=%.0f power=%.2f slide=%.0f shaky=%.2f blow=%d fists=%d frame=%llu t=%.3f"),
        *Who.GetName(), Hero ? 1 : 0, StaggerWord(Kind), StaggerPart(Blow.Part), FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(Blow.Way.X, -Blow.Way.Y))), Blow.Point.X, High, Speed, Blow.Power,
        Blow.Slide, One->Reel.Shaky, One->Blows, One->Fists, (unsigned long long)GFrameCounter, Now);
    if (Hero && Kind == EPalmHurt::Shot) One->Reel.Shaky = FMath::Max(Stood, FMath::Min(One->Reel.Shaky, .8f));
    // A car at thirty and more takes him along: that is for the limp body, and he gets up out of that.
    if (Ped && Kind == EPalmHurt::Car && Speed >= 390. && PalmStagger::Falls() && FPalmMelee::RagdollMode() != 0)
    {
        FVector Thrown, Chest;
        FPalmMelee::Blow(Who, 0.f, FDamageEvent(), By, Thrown, Chest);
        One->bPinned = false;
        Move->SetMovementMode(MOVE_Walking);
        One->Reel.Rest();
        if (FPalmFightPort::Fall(*Ped, Thrown, Chest, By)) return true;
        One = Find(Who);        // the limp body takes him out of our hands
        if (!One) return true;
    }
    // Whoever plays wants to stay on his feet: a car takes them from him, a blast or the fourth fist in a row, bullets never, and nothing but a car just after he has got up.
    const bool bHard = Speed >= 260., bSteady = Now - Rose > 4.;
    const bool bFells = !Hero ? bHard || One->Reel.Shaky >= .999f : Kind == EPalmHurt::Car ? bHard : bSteady && (Kind == EPalmHurt::Blast ? bHard : Kind == EPalmHurt::Punch && One->Fists >= 4);
    if (bFells) Down(Who, *One, One->Way, float(Speed), Kind);
    return true;
}

bool UPalmStaggerWorld::Down(ACharacter& Who, FOne& One, const FVector& Way, float Speed, EPalmHurt Kind)
{
    const AGulfCharacter* Hero = Cast<AGulfCharacter>(&Who);
    USkeletalMeshComponent* Mesh = Who.GetMesh();
    UCharacterMovementComponent* Move = Who.GetCharacterMovement();
    if (CVarStaggerFalls.GetValueOnGameThread() == 0 || One.bDown || (Hero && Hero->IsFirstPerson()) || Move->IsFalling()) return false;
    // With a wall at his back he stays up against it.
    const FVector Middle = Who.GetActorLocation();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmStaggerFall), false, &Who);
    FHitResult Wall;
    if (GetWorld()->LineTraceSingleByObjectType(Wall, Middle, Middle + Way * 135., FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return false;
    // The same with the side of a car.
    TArray<FHitResult> Near;
    GetWorld()->LineTraceMultiByObjectType(Near, Middle, Middle + Way * 135., FCollisionObjectQueryParams(ECC_Pawn), Params);
    for (const FHitResult& Thing : Near) if (!Thing.bStartPenetrating && Cast<APalmVehicle>(Thing.GetActor())) return false;

    const FTransform Component = Mesh->GetComponentTransform();
    const FVector Local = Component.InverseTransformVectorNoScale(Way).GetSafeNormal2D();
    const bool bSide = FMath::Abs(Local.X) > FMath::Abs(Local.Y) * 1.15;
    One.Lies = bSide ? (Local.X > 0. ? EPalmLies::Left : EPalmLies::Right) : Local.Y > 0. ? EPalmLies::Face : EPalmLies::Back;
    const FVector Falls = bSide ? FVector(FMath::Sign(Local.X), 0., 0.) : FVector(0., FMath::Sign(Local.Y), 0.);
    const double Beside = FMath::RadiansToDegrees(FMath::Atan2(Falls.X * Local.Y - Falls.Y * Local.X, FVector::DotProduct(Falls, Local)));
    One.Stage = FTransform(Component.GetRotation() * FQuat(FVector::UpVector, FMath::DegreesToRadians(Beside)), Component.GetLocation());
    One.Was = Mesh->GetComponentSpaceTransforms();
    for (FTransform& Bone : One.Was) Bone = Bone * Component;
    One.bDown = true; One.bThud = One.bUp = One.bFloor = false;
    One.Sole = -1.f;
    One.Fists = 0;
    One.Last = Middle;
    One.T = One.Fades = One.Deep = 0.f; One.Joins = .16f + .0022f * float(FMath::Abs(Beside));      // the further he has to turn
    One.bThrown = Kind == EPalmHurt::Blast;
    One.Drift = Way * (Kind == EPalmHurt::Punch ? 22. : One.bThrown ? FMath::GetMappedRangeValueClamped(FVector2f(230.f, 340.f), FVector2f(80.f, 185.f), Speed) :
        FMath::GetMappedRangeValueClamped(FVector2f(260.f, 420.f), FVector2f(40.f, 150.f), Speed));
    One.DownAt = GetWorld()->GetTimeSeconds();
    One.Tumble.Fall(One.Lies, Hero ? 0.f : FMath::FRandRange(.7f, 1.5f), Hero ? 1.95f : FMath::FRandRange(.92f, 1.1f), Kind == EPalmHurt::Punch || Kind == EPalmHurt::Shot, One.bThrown);
    // Who squats there has not so far to go, and does not squat any more when he is up.
    One.Starts = Who.IsCrouched() ? One.Tumble.Landed * .4f : 0.f;
    One.T = One.Starts;
    if (Hero && Who.IsCrouched()) Who.UnCrouch();
    One.Reel.Rest();
    One.Reel.Shaky = .5f;
    One.Carry = FVector::ZeroVector;
    One.bPinned = false;
    Move->StopMovementImmediately();
    Move->DisableMovement();
    const FVector Goes = One.Stage.TransformVectorNoScale(Falls);
    UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER down who=%s hero=%d kind=%s lies=%d push_yaw=%.0f fall_yaw=%.0f beside_deg=%.1f drift_cm=%.0f frame=%llu t=%.3f"), *Who.GetName(), Hero ? 1 : 0, StaggerWord(Kind), int32(One.Lies),
        Way.Rotation().Yaw, Goes.Rotation().Yaw, FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Goes.GetSafeNormal2D() | Way, -1., 1.))), One.Drift.Size(), (unsigned long long)GFrameCounter, One.DownAt);
    return true;
}

bool UPalmStaggerWorld::GetUp(ACharacter& Who, TArray<FTransform>&& Lay, bool bFaceUp, float Hurry)
{
    FOne* One = Take(Who);
    if (!One || Lay.Num() != One->Limbs->Parent.Num()) return false;
    const FVector Hips = Lay[One->Limbs->At[FPalmLimbs::Hip]].GetLocation(), Along = (Lay[One->Limbs->At[FPalmLimbs::Head]].GetLocation() - Hips).GetSafeNormal2D(1.e-4, Who.GetActorForwardVector());
    const FTransform Component = Who.GetMesh()->GetComponentTransform();
    One->Lies = bFaceUp ? EPalmLies::Back : EPalmLies::Face;
    One->Tumble.Rise(One->Lies, Hurry);
    // The floor so that his hips are where they lie on it: on his back his head is behind him, on his face before him.
    const FVector Front = bFaceUp ? -Along : Along;
    const FQuat Turned = FQuat(FVector::UpVector, FMath::Atan2(-Front.X, Front.Y));
    const FVector Off = Turned.RotateVector(FVector(0., bFaceUp ? -63. : 57., 0.));
    One->Stage = FTransform(Turned, FVector(Hips.X - Off.X, Hips.Y - Off.Y, Component.GetLocation().Z));
    One->Was = MoveTemp(Lay);
    One->bDown = true; One->bUp = One->bFloor = false; One->bThud = true;
    One->Sole = -1.f;
    One->T = One->Fades = One->Deep = One->Starts = 0.f; One->Joins = .5f;
    One->Last = Who.GetActorLocation();
    One->Drift = One->Carry = FVector::ZeroVector;
    One->bThrown = false;
    One->DownAt = GetWorld()->GetTimeSeconds();
    One->bTold = true;
    One->Reel.Rest();
    Who.GetCharacterMovement()->StopMovementImmediately();
    Who.GetCharacterMovement()->DisableMovement();
    return true;
}

bool UPalmStaggerWorld::Lie(ACharacter& Who, FOne& One, float Dt)
{
    AGulfCharacter* Hero = Cast<AGulfCharacter>(&Who);
    USkeletalMeshComponent* Mesh = Who.GetMesh();
    UCharacterMovementComponent* Move = Who.GetCharacterMovement();
    const FTransform Drawn = Mesh->GetComponentTransform();
    const FVector Before = One.Tumble.Root(One.T);
    One.T += Dt;
    if (!One.bUp)
    {
        // Somebody else has taken him away: a cell, a clinic, a seat.
        if (Move->MovementMode != MOVE_None || FVector::DistSquared2D(Who.GetActorLocation(), One.Stage.TransformPosition(Before)) > FMath::Square(150.))
        {
            One.bDown = false;
            One.Holds = 0.f;
            One.Was.Reset();
            return false;
        }
        if (!One.Drift.IsNearlyZero(.5))
        {
            // Through the air he goes evenly and the ground stops him; any other blow is spent at once.
            const double Flown = One.T - Dt, Lands = One.Tumble.Landed;
            const FVector Goes = One.Drift * (One.bThrown && Flown < Lands ? FMath::Min(1., .85 * Dt / (Lands - .85 * Flown)) : 1. - FMath::Exp(-Dt / (One.bThrown ? .1 : .16)));
            One.Drift -= Goes;
            One.Stage.AddToTranslation(Goes);
        }
        // The capsule goes where he goes. What stops it stops him.
        const double Half = Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        const FVector At = Who.GetActorLocation(), Root = One.Stage.TransformPosition(One.Tumble.Root(One.T)), Step(Root.X - At.X, Root.Y - At.Y, 0.);
        if (!Step.IsNearlyZero(.02))
        {
            FHitResult Stop;
            Who.AddActorWorldOffset(Step, true, &Stop);
            if (Stop.bBlockingHit) One.Stage.AddToTranslation(FVector(Who.GetActorLocation().X - Root.X, Who.GetActorLocation().Y - Root.Y, 0.));
        }
        // Down from the kerb, or up on it: the floor of the fall comes to the ground under his hips.
        FHitResult Ground;
        FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmStaggerGround), false, &Who);
        const FVector Under = Who.GetActorLocation();
        if (GetWorld()->LineTraceSingleByObjectType(Ground, Under, Under - FVector(0., 0., Half + 90.), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
        {
            One.bFloor = true;
            const double Has = One.Stage.GetLocation().Z;
            if (One.Sole < 0.f) One.Sole = FMath::Clamp(float(Has - Ground.ImpactPoint.Z), 0.f, 5.f);
            const double Wants = Ground.ImpactPoint.Z + One.Sole, Goes = FMath::Clamp(Wants - Has, -260. * Dt, 160. * Dt);
            if (FMath::Abs(Wants - Has) > .3)
            {
                One.Stage.AddToTranslation(FVector(0., 0., Goes));
                Who.AddActorWorldOffset(FVector(0., 0., Goes), false, nullptr, ETeleportType::TeleportPhysics);
            }
        }
        else if (One.bFloor)
        {
            // Over the edge of a roof or a quay: he falls as anybody does.
            One.bDown = false;
            One.Holds = 0.f;
            One.Was.Reset();
            Move->SetMovementMode(MOVE_Falling);
            return false;
        }
        // Behind the first moment nobody sees which way the capsule looks: it takes his new way, and he stands up into it.
        if (One.T - One.Starts > One.Joins + .04f)
            Who.SetActorRotation(FRotator(0., Who.GetActorRotation().Yaw + FRotator::NormalizeAxis(One.Stage.Rotator().Yaw + One.Tumble.Faces - Mesh->GetComponentRotation().Yaw), 0.), ETeleportType::TeleportPhysics);
        StaggerKeep(*Mesh, Drawn);
        if (!One.bThud && One.T >= One.Tumble.Landed - .1f)
        {
            One.bThud = true;
            PalmAction::Sound(&Who, TEXT("body_fall"), .7f);
            if (Hero) UPalmMeleeJolt::Shake(Hero->GetController(), .9f, .22f, 0.f);
        }
        if (One.T >= One.Tumble.OnFeet)
        {
            One.bUp = true;
            if (Hero) Rose = GetWorld()->GetTimeSeconds();
            Move->SetMovementMode(MOVE_Walking);
            Move->Velocity = FVector::ZeroVector;
        }
        One.Last = Who.GetActorLocation();
        return true;
    }
    // Put down somewhere else in the middle of it: there he stands.
    const bool bElsewhere = FVector::DistSquared(Who.GetActorLocation(), One.Last) > FMath::Square(150.);
    // From here on his legs are his own: he may go any time, and the rest of the way up is only a picture.
    const bool bGoes = Who.GetVelocity().SizeSquared2D() > FMath::Square(25.f) || Move->IsFalling();
    if (bGoes || One.T >= One.Tumble.Seconds() - .12f) One.Fades += Dt / (bGoes ? .24f : .22f);
    const FVector Root = One.Tumble.Root(One.T);
    if (!bGoes && !(Root - Before).IsNearlyZero(.01)) Who.AddActorWorldOffset((Mesh->GetComponentQuat() * FQuat(FVector::UpVector, FMath::DegreesToRadians(-One.Tumble.Faces))).RotateVector(Root - Before), true);
    if (!bGoes) StaggerKeep(*Mesh, Drawn);
    One.Last = Who.GetActorLocation();
    if (One.Fades < 1.f && !bElsewhere) return true;
    One.bDown = false;
    One.HitAt = GetWorld()->GetTimeSeconds();
    One.Holds = 0.f;
    One.Was.Reset();
    UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER up who=%s hero=%d lies=%d feet_s=%.2f stands_s=%.2f walks_off=%d deep_cm=%.1f at=%.0f,%.0f"), *Who.GetName(), Hero ? 1 : 0, int32(One.Lies), One.Tumble.OnFeet, One.T, bGoes ? 1 : 0, One.Deep,
        Who.GetActorLocation().X, Who.GetActorLocation().Y);
    return false;
}

// On the game thread, when the clips have made the pose and before anything is hung on it or drawn.
void UPalmStaggerWorld::Posed(FOne& One)
{
    USkeletalMeshComponent* Mesh = One.Mesh.Get();
    ACharacter* Who = One.Who.Get();
    if (!Mesh || !Who || !One.Limbs || Mesh->IsSimulatingPhysics() || (One.Reel.IsCalm() && !One.bDown)) return;
    TArray<FTransform>& Space = const_cast<TArray<FTransform>&>(Mesh->GetComponentSpaceTransforms());
    if (Space.Num() != One.Limbs->Parent.Num()) return;
    if (One.bDown)
    {
        const FTransform& Component = Mesh->GetComponentTransform();
        // Taken to a cell or a clinic this very frame: his body does not stay behind.
        if (!One.bUp && FVector::DistSquared2D(Component.GetLocation(), One.Stage.TransformPosition(One.Tumble.Root(One.T))) > FMath::Square(200.)) return;
        TArray<FTransform> Clip = Space;
        // On his feet the floor goes with him.
        const FTransform Stage = One.bUp ? FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(One.Tumble.Faces)), One.Tumble.Root(One.T)).Inverse() : One.Stage.GetRelativeTransform(Component);
        One.Deep = FMath::Max(One.Deep, One.Tumble.Pose(*One.Limbs, Stage, One.T, Space));
        if (One.T - One.Starts < One.Joins && One.Was.Num() == Space.Num())
        {
            TArray<FTransform> Was = One.Was;
            const FTransform Back = Component.Inverse();
            for (FTransform& Bone : Was) Bone = Bone * Back;
            PalmBlendPose(*One.Limbs, Was, Space, FMath::SmoothStep(0.f, 1.f, (One.T - One.Starts) / One.Joins));
        }
        if (One.Fades > 0.f) PalmBlendPose(*One.Limbs, Clip, Space, 1.f - FMath::SmoothStep(0.f, 1.f, One.Fades));
        return;
    }
    const UWorld* World = Who->GetWorld();
    const bool bAgain = One.Posed == GFrameCounter;
    const float Dt = bAgain ? 0.f : FMath::Clamp(World->GetDeltaSeconds(), 0.f, .1f);
    One.Posed = GFrameCounter;
    const UCharacterMovementComponent* Move = Who->GetCharacterMovement();
    const bool bFree = Who->GetVelocity().SizeSquared2D() > FMath::Square(45.f) || (Move->MovementMode != MOVE_Walking && Move->MovementMode != MOVE_None);
    const int32 Head = One.Limbs->At[FPalmLimbs::Head];
    const FVector Was = Space[Head].GetLocation();
    FVector Carry;
    One.Reel.Pose(*One.Limbs, Mesh->GetComponentTransform(), Dt, bFree, One.Gun, Space, Carry);
    One.Carry += Carry;
    const FVector Went = Mesh->GetComponentTransform().TransformVector(Space[Head].GetLocation() - Was);
    if (Went.Size2D() > One.LeanMost)
    {
        One.LeanMost = Went.Size2D();
        One.LeanOff = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Went.GetSafeNormal2D() | One.Way, -1., 1.)));
    }
}

// What his car runs into stays in his bones until he has got out. Then he reels a few steps: first the way he was thrown, then back.
void UPalmStaggerWorld::Shaken(APawn* Pawn, double Now)
{
    const APalmVehicle* Ride = Cast<APalmVehicle>(Pawn);
    PalmCity::Since(GetWorld(), Heard, [&](const FPalmEvent& E)
    {
        const FVector Off = Ride ? E.Where - Ride->GetActorLocation() : FVector::ZeroVector;
        if (E.Kind != EPalmEvent::Crash || !Ride || Off.SizeSquared2D() > FMath::Square(700.)) return;
        Shock.Way = Ride->GetActorTransform().InverseTransformVectorNoScale(Off).GetSafeNormal2D();
        Shock.Car = Ride;
        Shock.At = Now; Shock.Next = 0.; Shock.Left = 2;
    });
    AGulfCharacter* Hero = Cast<AGulfCharacter>(Pawn);
    const APalmVehicle* Car = Cast<APalmVehicle>(Shock.Car.Get());
    if (!Shock.Left || !PalmStagger::IsOn()) return;
    if (!Car || Now - Shock.At > 14.) { Shock.Left = 0; return; }
    if (!Hero || Now < Shock.Next || Car->IsBoarding()) return;
    FVector Way = Car->GetActorTransform().TransformVectorNoScale(Shock.Way).GetSafeNormal2D();
    if (Shock.Left == 1) Way = Way.RotateAngleAxis(150., FVector::UpVector);
    // Not back through the door.
    const FVector There = (Car->GetActorLocation() - Hero->GetActorLocation()).GetSafeNormal2D();
    Way -= There * FMath::Max(0., Way | There);
    if (Way.SizeSquared2D() < .04) Way = -There;
    if (!Hit(*Hero, Hero->GetActorLocation() + FVector(0., 0., 50.), Way.GetSafeNormal2D() * (Shock.Left == 2 ? 125. : 80.), nullptr, EPalmHurt::Dazed)) return;
    --Shock.Left;
    Shock.Next = Now + .7;
}

void UPalmStaggerWorld::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    // The player's own damage event is not handed on to us: listen for it.
    if (APawn* Pawn = PC ? PC->GetPawn().Get() : nullptr; Pawn && Pawn->IsA<AGulfCharacter>() && Watched != Pawn)
    {
        Watched = Cast<ACharacter>(Pawn);
        Pawn->OnTakePointDamage.AddUniqueDynamic(this, &UPalmStaggerWorld::OnPoint);
        Pawn->OnTakeRadialDamage.AddUniqueDynamic(this, &UPalmStaggerWorld::OnRadial);
    }
    const double Now = GetWorld()->GetTimeSeconds();
    Shaken(PC ? PC->GetPawn().Get() : nullptr, Now);
    const TArray<TSharedPtr<FOne>> These = All;        // whoever falls in here may hurt somebody else
    for (const TSharedPtr<FOne>& Its : These)
    {
        if (!All.Contains(Its)) continue;
        FOne& One = *Its;
        ACharacter* Who = One.Who.Get();
        USkeletalMeshComponent* Mesh = One.Mesh.Get();
        if (!Who || !Mesh || !PalmStagger::IsOn() || Mesh->IsSimulatingPhysics() || Who->IsHidden() || Who->GetAttachParentActor() || StaggerDead(*Who))
        {
            Let(One);
            All.RemoveSingleSwap(Its);
            continue;
        }
        if (One.bPinned)
        {
            One.bPinned = false;
            if (Who->GetCharacterMovement()->MovementMode == MOVE_None) Who->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        if (One.bDown)
        {
            Lie(*Who, One, DeltaTime);
            continue;
        }
        One.Holds = FMath::Max(0.f, One.Holds - DeltaTime);
        // The pose has counted with it already: his shoes stay where they are.
        if (!One.Carry.IsNearlyZero(.01)) Who->AddActorWorldOffset(One.Carry, true);
        One.Carry = FVector::ZeroVector;
        if (Now - One.HitAt > .9) One.Reel.Shaky = FMath::Max(0.f, One.Reel.Shaky - .35f * DeltaTime);
        // Out of sight nobody makes a pose for him: he is over it when he comes back.
        if (Now - One.HitAt > 4. && !One.Reel.IsCalm()) One.Reel.Rest();
        if (One.Reel.IsCalm() && !One.bTold)
        {
            One.bTold = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER stands who=%s blows=%d steps=%d moved_cm=%.0f head_cm=%.0f beside_deg=%.0f after_s=%.2f shaky=%.2f"), *Who->GetName(), One.Blows, One.Reel.Steps,
                FVector::Dist2D(Who->GetActorLocation(), One.From), One.LeanMost, One.LeanOff, Now - One.HitAt, One.Reel.Shaky);
            One.Reel.Steps = 0;
        }
        if (One.Reel.IsCalm() && One.Reel.Shaky <= 0.f)
        {
            Let(One);
            All.RemoveSingleSwap(Its);
        }
    }
}

void UPalmStaggerWorld::Try(const TArray<FString>& Args)
{
    if (Args.Num() < 4) return;
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ACharacter* Who = PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr;
    if (Args[0] == TEXT("ped") && PC && PC->GetPawn())
    {
        const FVector At = PC->GetPawn()->GetActorLocation(), Front = PC->GetPawn()->GetActorForwardVector();
        double Best = 1500.;
        Who = nullptr;
        for (TActorIterator<APalmPed> It(GetWorld()); It; ++It)
        {
            const FVector Off = It->GetActorLocation() - At;
            if (!It->IsAvailable() || It->IsHidden() || (Off | Front) < 0. || Off.Size() > Best) continue;
            Best = Off.Size();
            Who = *It;
        }
    }
    if (!Who || !Who->GetMesh()) return;
    // The script's other line may have done it already.
    if (const FOne* One = Find(*Who); One && One->HitFrame == GFrameCounter) return;
    const FVector Front = Who->GetActorForwardVector(), Right = Who->GetActorRightVector();
    const FString &From = Args[2], &Part = Args[3];
    const FVector Way = From == TEXT("left") ? Right : From == TEXT("right") ? -Right : From == TEXT("back") ? Front : -Front;
    const double Feet = Who->GetActorLocation().Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const double High = Part == TEXT("head") ? 160. : Part.StartsWith(TEXT("shoulder")) ? 142. : Part == TEXT("chest") ? 134. : Part == TEXT("belly") ? 108. : 55.;
    const double Side = Part.EndsWith(TEXT("_l")) ? -1. : Part.EndsWith(TEXT("_r")) ? 1. : 0.;
    if (Args[1] == TEXT("blast"))
    {
        // As one that goes off on the ground three and a half metres away.
        const float Harm = Args.Num() > 4 ? FCString::Atof(*Args[4]) : 30.f;
        FRadialDamageEvent Event;
        Event.Origin = FVector(Who->GetActorLocation().X, Who->GetActorLocation().Y, Feet + 20.) - Way * 350.;
        Event.Params = FRadialDamageParams(Harm, Harm, 0.f, 0.f, 1.f);
        Who->TakeDamage(Harm, Event, nullptr, nullptr);
        return;
    }
    FHitResult Hit;
    Hit.ImpactPoint = Hit.Location = FVector(Who->GetActorLocation().X, Who->GetActorLocation().Y, Feet + High) - Way * 14. + Right * (Side * (High < 100. ? 11. : 20.));
    bSays = true;
    Says = Args[1] == TEXT("punch") ? EPalmHurt::Punch : EPalmHurt::Shot;
    UGameplayStatics::ApplyPointDamage(Who, Args.Num() > 4 ? FCString::Atof(*Args[4]) : 8.f, Way, Hit, nullptr, nullptr, nullptr);
    bSays = false;
}
