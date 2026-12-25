#include "PalmStagger.h"
#include "GulfCharacter.h"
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
TAutoConsoleVariable<float> CVarStaggerMuch(TEXT("palm.Stagger.Much"), 1.f, TEXT("How far a blow bends and moves him, times the usual."));

const TCHAR* StaggerWord(EPalmHurt Kind)
{
    switch (Kind)
    {
    case EPalmHurt::Punch: return TEXT("punch");
    case EPalmHurt::Shot: return TEXT("shot");
    case EPalmHurt::Car: return TEXT("car");
    default: return TEXT("blast");
    }
}
const TCHAR* StaggerPart(FPalmBlow::EPart Part)
{
    switch (Part)
    {
    case FPalmBlow::Head: return TEXT("head");
    case FPalmBlow::Chest: return TEXT("chest");
    case FPalmBlow::Belly: return TEXT("belly");
    default: return TEXT("leg");
    }
}

FAutoConsoleCommandWithWorldAndArgs CmdStaggerTry(TEXT("palm.Stagger.Try"),
    TEXT("palm.Stagger.Try hero|ped punch|shot left|right|front|back head|chest|belly|shoulder_l|shoulder_r|thigh_l|thigh_r [damage]: the player, or the nearest one before him, takes this blow from that side of his."),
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
    FPalmReel Reel;
    FVector Carry = FVector::ZeroVector;    // the capsule goes this far once the frame has its poses
    uint64 Posed = 0, HitFrame = 0;
    double HitAt = -100., Began = 0.;
    float Holds = 0.f, Gun = 0.f;
    bool bRates = false, bPinned = false, bTold = true;
    int32 Blows = 0;
    FVector From = FVector::ZeroVector, Way = FVector::ZeroVector;
    double LeanMost = 0., LeanOff = 0.;     // the head went this far, so many degrees beside the way of the blow
};

UPalmStaggerWorld* UPalmStaggerWorld::Of(const UObject* Any)
{
    const UWorld* World = Any ? Any->GetWorld() : nullptr;
    return World ? World->GetSubsystem<UPalmStaggerWorld>() : nullptr;
}

bool PalmStagger::IsOn() { return CVarStagger.GetValueOnGameThread() != 0; }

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
    return One && One->Holds > 0.f;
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
    ACharacter* Who = One.Who.Get();
    if (One.bPinned && Who && Who->GetCharacterMovement()->MovementMode == MOVE_None && !Who->GetMesh()->IsSimulatingPhysics()) Who->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    One.bPinned = false;
}

void UPalmStaggerWorld::Drop(const ACharacter& Who)
{
    for (int32 I = All.Num() - 1; I >= 0; --I)
        if (All[I]->Who == &Who) { All[I]->bPinned = false; Let(*All[I]); All.RemoveAtSwap(I); }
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
        return Hit(Who, Middle + FVector(0., 0., 20.), Off.GetSafeNormal2D() * FMath::GetMappedRangeValueClamped(FVector2f(200.f, 600.f), FVector2f(330.f, 150.f), float(Off.Size())), Causer, EPalmHurt::Blast);
    }
    if (const APalmVehicle* Car = Cast<APalmVehicle>(Causer))
    {
        // Out of its way first of all, and along with it.
        const FVector Ahead = Car->GetVelocity().GetSafeNormal2D(), Across = Car->GetActorRightVector().GetSafeNormal2D();
        const FVector Out = Across * (((Middle - Car->GetActorLocation()) | Across) < 0. ? -1. : 1.);
        const float Kmh = Car->GetSpeedKmh();
        Way = (Ahead * .8 + Out).GetSafeNormal2D();
        return Hit(Who, Middle - FVector(0., 0., 40.) - Way * 18., Way * FMath::Clamp(120.f + 9.f * Kmh, 120.f, 420.f), Causer, EPalmHurt::Car);
    }
    if (Way.IsNearlyZero()) return false;
    if (FVector::DistSquared2D(Middle, Causer->GetActorLocation()) > FMath::Square(260.))
    {
        // A bullet nobody has followed to the end: somewhere from the belt to the shoulder.
        const FVector At = Middle - Way * 14. + Side * FMath::FRandRange(-20.f, 20.f) + FVector(0., 0., FMath::FRandRange(-8.f, 55.f));
        return Hit(Who, At, Way * 105., Causer, EPalmHurt::Shot);
    }
    // Fists: a left to the jaw, a right to the jaw, one to the belt.
    const int32 N = Punches++ % 3;
    const FVector Swings = N == 2 ? Way : (Way + Side * (N ? -1.1 : 1.1)).GetSafeNormal();
    return Hit(Who, Middle + FVector(0., 0., N == 2 ? 14. : 66.) - Swings * 12., Swings * FMath::GetMappedRangeValueClamped(FVector2f(6.f, 24.f), FVector2f(110.f, 150.f), Applied), Causer, EPalmHurt::Punch);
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
    const TSharedPtr<const FPalmLimbs> Known = LimbsOf(*Mesh);
    if (!Known || !Known->bGood || Mesh->GetNumBones() != Known->Parent.Num()) return false;
    const double Now = GetWorld()->GetTimeSeconds();

    FOne* One = Find(Who);
    if (!One)
    {
        const TSharedPtr<FOne> New = MakeShared<FOne>();
        New->Who = &Who; New->Mesh = Mesh; New->Limbs = Known;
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
    if (Ped) FPalmCrowdPort::Detail(*Ped, 0.f);
    One->Gun = Hero ? (Hero->GetEquippedSlot() > 0 ? 1.f : 0.f) : Ped && Ped->IsOfficer() ? .5f : 0.f;

    const FTransform& Component = Mesh->GetComponentTransform();
    const TArray<FTransform>& Space = Mesh->GetComponentSpaceTransforms();
    const FVector Hip = Space[Known->At[FPalmLimbs::Hip]].GetLocation(), Local = Component.InverseTransformPosition(Point);
    const double Tall = FMath::Max(120., Space[Known->At[FPalmLimbs::Head]].GetLocation().Z), High = Local.Z / Tall;
    FPalmBlow Blow;
    Blow.Part = High > .91 ? FPalmBlow::Head : High > .74 ? FPalmBlow::Chest : High > .54 ? FPalmBlow::Belly : FPalmBlow::Leg;
    Blow.Way = Component.InverseTransformVectorNoScale(FVector(Impulse.X, Impulse.Y, 0.)).GetSafeNormal2D();
    Blow.Point = FVector(FMath::Clamp(Local.X - Hip.X, -24., 24.), FMath::Clamp(Local.Y - Hip.Y, -14., 14.), 0.);
    const double Speed = Impulse.Size2D();
    // One bullet after the other: the body has not come back yet, and has less to give.
    const double Again = Kind == EPalmHurt::Shot && Now - One->HitAt < .35 ? .6 : 1.;
    Blow.Power = float(FMath::Clamp(Speed / 120., .4, 2.) * Again * FMath::Clamp(CVarStaggerMuch.GetValueOnGameThread(), 0.f, 3.f));
    const double Carries = Kind == EPalmHurt::Punch ? 44. : Kind == EPalmHurt::Shot ? 30. : Kind == EPalmHurt::Car ? 46. : 40.;
    // Who runs under the player's own hand is not to be thrown about at every bullet.
    const bool bRuns = Who.GetVelocity().SizeSquared2D() > FMath::Square(60.f);
    Blow.Slide = float(Carries * Blow.Power * (Hero && bRuns ? .35 : 1.) * (Blow.Part == FPalmBlow::Leg ? .7 : 1.));
    const float Costs = Kind == EPalmHurt::Punch ? .24f : Kind == EPalmHurt::Shot ? .10f : .45f;
    One->Reel.Shaky = FMath::Min(1.f, One->Reel.Shaky + Costs * float(FMath::Clamp(Speed / 120., .4, 2.)));
    if (One->bTold)
    {
        One->bTold = false;
        One->Began = Now; One->From = Who.GetActorLocation(); One->Blows = 0;
        One->LeanMost = One->LeanOff = 0.;
    }
    One->Way = FVector(Impulse.X, Impulse.Y, 0.).GetSafeNormal();
    One->HitAt = Now; One->HitFrame = GFrameCounter; ++One->Blows;
    One->Reel.Blow(Blow, One->Way);
    One->Holds = Kind == EPalmHurt::Shot ? .5f : .75f;
    if (Ped)
    {
        // His feet are his business now; a car that wants to throw him up finds him busy for this one frame.
        Move->Velocity = FVector(0., 0., FMath::Min(0., Move->Velocity.Z));
        if (Kind == EPalmHurt::Car) { Move->SetMovementMode(MOVE_None); One->bPinned = true; }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_STAGGER hit who=%s hero=%d kind=%s part=%s from_deg=%.0f side_cm=%.0f high=%.2f speed=%.0f power=%.2f slide=%.0f shaky=%.2f blow=%d frame=%llu t=%.3f"),
        *Who.GetName(), Hero ? 1 : 0, StaggerWord(Kind), StaggerPart(Blow.Part), FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(Blow.Way.X, -Blow.Way.Y))), Blow.Point.X, High, Speed, Blow.Power,
        Blow.Slide, One->Reel.Shaky, One->Blows, (unsigned long long)GFrameCounter, Now);
    return true;
}

// On the game thread, when the clips have made the pose and before anything is hung on it or drawn.
void UPalmStaggerWorld::Posed(FOne& One)
{
    USkeletalMeshComponent* Mesh = One.Mesh.Get();
    ACharacter* Who = One.Who.Get();
    if (!Mesh || !Who || !One.Limbs || Mesh->IsSimulatingPhysics() || One.Reel.IsCalm()) return;
    TArray<FTransform>& Space = const_cast<TArray<FTransform>&>(Mesh->GetComponentSpaceTransforms());
    if (Space.Num() != One.Limbs->Parent.Num()) return;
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
    for (int32 I = All.Num() - 1; I >= 0; --I)
    {
        FOne& One = *All[I];
        ACharacter* Who = One.Who.Get();
        USkeletalMeshComponent* Mesh = One.Mesh.Get();
        const AGulfCharacter* Hero = Cast<AGulfCharacter>(Who);
        if (!Who || !Mesh || !PalmStagger::IsOn() || Mesh->IsSimulatingPhysics() || Who->IsHidden() || Who->GetAttachParentActor() || (Hero && Hero->IsDead()))
        {
            Let(One);
            All.RemoveAtSwap(I);
            continue;
        }
        if (One.bPinned)
        {
            One.bPinned = false;
            if (Who->GetCharacterMovement()->MovementMode == MOVE_None) Who->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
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
            All.RemoveAtSwap(I);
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
    FHitResult Hit;
    Hit.ImpactPoint = Hit.Location = FVector(Who->GetActorLocation().X, Who->GetActorLocation().Y, Feet + High) - Way * 14. + Right * (Side * (High < 100. ? 11. : 20.));
    bSays = true;
    Says = Args[1] == TEXT("punch") ? EPalmHurt::Punch : EPalmHurt::Shot;
    UGameplayStatics::ApplyPointDamage(Who, Args.Num() > 4 ? FCString::Atof(*Args[4]) : 8.f, Way, Hit, nullptr, nullptr, nullptr);
    bSays = false;
}
