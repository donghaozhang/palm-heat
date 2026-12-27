#include "PalmLoungeRest.h"

#include "GulfCharacter.h"
#include "PalmArmory.h"
#include "PalmStagger.h"
#include "PalmText.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace PalmChair
{
static TAutoConsoleVariable<int32> Marks(TEXT("palm.Lounge.Marks"),0,
    TEXT("Record the previous evaluated skeleton in chair space before advancing the sit clock."));

void Sample(const AGulfCharacter& Who, const FTransform& Seat, float At, float Phase, bool Up)
{
    if (Marks.GetValueOnGameThread() == 0) return;
    const USkeletalMeshComponent* Rig = Who.GetMesh();
    const auto Local = [&](const TCHAR* Joint)
    {
        return Seat.InverseTransformPosition(Rig->GetBoneLocation(FName(Joint)));
    };
    FString Points;
    for (const TCHAR* Name : {TEXT("pelvis"),TEXT("spine_03"),TEXT("neck_01"),TEXT("head"),
        TEXT("upperarm_l"),TEXT("lowerarm_l"),TEXT("hand_l"),TEXT("upperarm_r"),TEXT("lowerarm_r"),TEXT("hand_r"),
        TEXT("thigh_l"),TEXT("calf_l"),TEXT("foot_l"),TEXT("ball_l"),
        TEXT("thigh_r"),TEXT("calf_r"),TEXT("foot_r"),TEXT("ball_r")})
    {
        const FVector V = Local(Name);
        Points += FString::Printf(TEXT(" %s=%.2f,%.2f,%.2f"),Name,V.X,V.Y,V.Z);
    }
    UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE pose clock=%.3f dip=%.3f up=%d%s"),
        At,Phase,int32(Up),*Points);
}

constexpr double Step = 68.;        // both ankles forward of the front of the cushion
constexpr double Settle = 25.;      // hip 6 cm further back
constexpr double Cushion = 43.2;    // loaded height, measured from the underside of the base

bool Clear(const AGulfCharacter& Who, const UPrimitiveComponent* Seat, const FVector& From, const FVector& To)
{
    FCollisionQueryParams Check(SCENE_QUERY_STAT(PalmSeatPath),false,&Who);
    if (Seat) Check.AddIgnoredComponent(Seat);
    const UCapsuleComponent* Capsule = Who.GetCapsuleComponent();
    const FCollisionShape Shape = Capsule->GetCollisionShape();
    const FCollisionResponseParams Response(Capsule->GetCollisionResponseToChannels());
    return !Who.GetWorld()->SweepTestByChannel(From,To,FQuat::Identity,Capsule->GetCollisionObjectType(),Shape,Check,Response);
}

void Cut(const AGulfCharacter& Who)
{
    if (auto* PC = Cast<APlayerController>(Who.GetController()))
        if (PC->PlayerCameraManager) PC->PlayerCameraManager->SetGameCameraCutThisFrame();
}
}

UPrimitiveComponent* FPalmLoungeRest::Nearby(const AGulfCharacter& Who)
{
    const FVector At = Who.GetActorLocation();
    const FPalmArmory* Shop = FPalmArmory::Find(Who.GetWorld());
    if (!Shop || !Shop->InShowroom(At) || !Who.CanHoldWheel() || Who.bIsCrouched || Who.bWheel ||
        Who.IsWheelOpen() || Who.ShopRow!=INDEX_NONE || Who.bAiming || Who.bHipFire || Who.IsReloading() ||
        Who.bBlade || Who.IsBeanInHand() || Who.bGrenadeHand || Who.Lob.Active() || Who.bFiring ||
        Who.Volley.Tail || Who.ShotWaits || Who.JumpAsks || Who.JumpIn>0.f || Who.WantedLevel ||
        Who.GetWorld()->GetTimeSeconds() < Who.HurtAt+2. || PalmStagger::IsDown(Who) ||
        !Who.GetCharacterMovement()->IsMovingOnGround() || Who.GetVelocity().SizeSquared2D()>FMath::Square(142.) ||
        !Cast<UPalmMotionAnimInstance>(Who.GetMesh()->GetAnimInstance())) return nullptr;
    TArray<FOverlapResult> Nearby;
    FCollisionQueryParams Check(SCENE_QUERY_STAT(PalmSeatPrompt),false,&Who);
    Who.GetWorld()->OverlapMultiByObjectType(Nearby,At,FQuat::Identity,
        FCollisionObjectQueryParams::AllObjects,FCollisionShape::MakeSphere(158.f),Check);
    for (const auto& Hit : Nearby)
    {
        auto* SeatPart = Hit.GetComponent();
        if (!SeatPart || !SeatPart->ComponentHasTag(TEXT("PalmLoungeSeat"))) continue;
        const FVector Point = SeatPart->GetComponentTransform().InverseTransformPosition(At);
        if (Point.X<85. || Point.X>133. || FMath::Abs(Point.Y)>48. ||
            FMath::Abs(Point.Z-Who.GetCapsuleComponent()->GetScaledCapsuleHalfHeight())>6.) continue;
        return SeatPart;
    }
    return nullptr;
}

FVector FPalmLoungeRest::Stance() const
{
    FVector At = Seat.TransformPosition(FVector(PalmChair::Step,0.,0.));
    At.Z = Start.Z;
    return At;
}

bool FPalmLoungeRest::Sit(AGulfCharacter& Who)
{
    UPrimitiveComponent* Part = Nearby(Who);
    if (!Part) return false;
    Seat = Part->GetComponentTransform();
    Start = Who.GetActorLocation();
    StartYaw = Who.GetActorRotation().Yaw;
    Turn = FMath::FindDeltaAngleDegrees(StartYaw,float(Seat.Rotator().Yaw));
    const FVector Meet = Stance();
    const FVector End = Meet - Seat.GetUnitAxis(EAxis::X)*(PalmChair::Step-PalmChair::Settle);
    if (!PalmChair::Clear(Who,Part,Start,Meet) || !PalmChair::Clear(Who,Part,Meet,End))
    {
        Who.Feedback(PalmText::Chinese()?TEXT("请从正面靠近座椅"):TEXT("Approach the front of the chair"),1.2f);
        return true;
    }
    Chair = Part;
    Align = FMath::Clamp(float(.31 + .002*FMath::Abs(Turn) + .003*FVector::Dist2D(Meet,Start)),.44f,.93f);
    Time = Look = Tilt = 0.f;
    bUp = bReleased = bStill = false;
    bHidden = Who.bHolstered;
    bFirst = Who.bFirstPerson;
    Who.EndFire();
    Who.EndAim();
    Who.EndSprint();
    Who.EndWalk();
    Who.ReleaseMotionCommand();
    Who.WantsCarUntil = Who.HintEnds = Who.NextPromptAt = 0.;
    Who.bFirstPerson = false;
    Who.bHolstered = true;
    Who.bTurnsToView = false;
    Who.AimView = Who.GlideForward = Who.GlideTurn = 0.f;
    Who.ConsumeMovementInputVector();
    Who.GetCharacterMovement()->StopMovementImmediately();
    Who.GetCharacterMovement()->DisableMovement();
    Who.GetCapsuleComponent()->IgnoreComponentWhenMoving(Part,true);
    Who.Motion.Displaced();
    Who.Motion.NoteKeys(FVector2D::ZeroVector,Who.GetWorld()->GetTimeSeconds());
    Who.StreetSight.Reset();
    Who.UpdateView();
    PalmChair::Cut(Who);
    UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE approach chair=%s at=%s yaw=%.1f reach=%.2f first=%d slot=%d"),
        *Seat.GetLocation().ToCompactString(),*Start.ToCompactString(),Turn,Align,int32(bFirst),bHidden?0:Who.Slot+1);
    return true;
}

void FPalmLoungeRest::Stand()
{
    if (Time>.14f) bUp = true;
}

void FPalmLoungeRest::Move(float Value)
{
    // Don't immediately stand up if the key used to approach is still held.
    if (bReleased && FMath::Abs(Value)>.22f) Stand();
}

void FPalmLoungeRest::Tick(AGulfCharacter& Who, float Dt)
{
    if (!Chair.IsValid() || Who.IsDead() || !Who.IsPlayerControlled() || PalmStagger::IsDown(Who) ||
        Who.GetCharacterMovement()->MovementMode!=MOVE_None)
    {
        Abort(Who);
        return;
    }
    PalmChair::Sample(Who,Seat,Time,FMath::Max(0.f,(Time-Align)/Lower),bUp);
    if (Who.WantedLevel) bUp = true;
    if (Time>=Align+Lower) bReleased = true;
    Time = FMath::Clamp(Time + FMath::Clamp(Dt,0.f,.08f)*(bUp?-1.16f:1.f),0.f,Align+Lower);
    const float Phase = FMath::Min(Time/Align,1.f);
    const float Dip = FMath::Max(0.f,(Time-Align)/Lower);
    const auto Position = [&](double T)
    {
        return FMath::Lerp(Start,Stance(),FMath::SmoothStep(0.,1.,T));
    };
    const auto Facing = [&](double T)
    {
        return FRotator(0.,StartYaw+Turn*FMath::SmoothStep(0.,1.,T),0.);
    };
    const FVector To = Position(Phase)-Seat.GetUnitAxis(EAxis::X)*
        ((PalmChair::Step-PalmChair::Settle)*FMath::SmoothStep(0.f,1.f,Dip));
    FHitResult Hit;
    Who.SetActorLocationAndRotation(To,Facing(Phase),true,&Hit);
    if (Hit.bBlockingHit || FVector::DistSquared(Who.GetActorLocation(),To)>1.)
    {
        Abort(Who);
        return;
    }
    Who.Motion.Update(Who,Dt);
    auto* Body = Who.GetMesh();
    auto* Anim = Cast<UPalmMotionAnimInstance>(Body->GetAnimInstance());
    if (!Anim) { Abort(Who); return; }
    const FTransform& Mesh = Body->GetComponentTransform();
    const double Deck = Seat.GetLocation().Z-.22;
    FPalmPoseAsk& Pose = Anim->Pose;
    Pose = {};
    Pose.Kind = EPalmPose::Sit;
    Pose.ChairPhase = Dip;
    Pose.Seed = .57f;
    Pose.SeatZ = float((Seat.GetLocation().Z+PalmChair::Cushion-Mesh.GetLocation().Z)/Mesh.GetScale3D().Z);
    // A large turn has four footfalls. Between two steps the ankle stays at
    // the previous landing site in world space, even as the root turns.
    const int32 Steps = FMath::Abs(Turn)>84.f?4:2;
    const auto Foot = [&](double Side)
    {
        const int32 First = Turn*Side>=0.f?0:1;
        const auto Place = [&](double T)
        {
            FVector There = Position(T)+Facing(T).RotateVector(FVector(0.,12.*Side,0.));
            There.Z = Deck + 10.45*Mesh.GetScale3D().Z;
            return There;
        };
        FVector There = Place(0.);
        for (int32 I=First; I<Steps; I+=2)
        {
            if (Phase*Steps<=I) break;
            const double Within = FMath::Clamp(double(Phase*Steps-I),0.,1.);
            const double T = I>=Steps-2?1.:FMath::Min((I+1.5)/Steps,1.);
            There = FMath::Lerp(There,Place(T),FMath::SmoothStep(0.,1.,Within));
            There.Z += 5.8*FMath::Sin(UE_DOUBLE_PI*Within);
        }
        return FVector3f(Mesh.InverseTransformPosition(There));
    };
    Pose.StepLeft = Foot(-1.);
    Pose.StepRight = Foot(1.);
    if (!bStill && Time>=Align+Lower)
    {
        bStill = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE sitting at=%s seatZ=%.2f floor=%.2f slot=%d"),
            *To.ToCompactString(),Pose.SeatZ,Deck,Who.GetEquippedSlot());
    }
    if (bUp && Time<=0.f) Leave(Who,false);
}

void FPalmLoungeRest::Abort(AGulfCharacter& Who)
{
    if (Active()) Leave(Who,true);
}

void FPalmLoungeRest::Leave(AGulfCharacter& Who, bool bAbort)
{
    if (auto* Body = Cast<UPalmMotionAnimInstance>(Who.GetMesh()->GetAnimInstance()))
    {
        Body->Pose = {};
        Body->Pose.bAtOnce = true;
    }
    auto* Capsule = Who.GetCapsuleComponent();
    auto* Part = Chair.Get();
    if (bAbort && FVector::DistSquared2D(Who.GetActorLocation(),Start)<FMath::Square(175.))
    {
        // The original mark is occupied only rarely. Check a fan of exits
        // with the same capsule and never teleport through a new blocker.
        for (double Side : {0.,-32.,32.,-58.,58.})
        {
            FVector Exit = Side==0.?Start:Seat.TransformPosition(FVector(101.,Side,0.));
            Exit.Z = Start.Z;
            if (!PalmChair::Clear(Who,Part,Who.GetActorLocation(),Exit) || !PalmChair::Clear(Who,nullptr,Exit,Exit)) continue;
            Who.SetActorLocation(Exit,true);
            break;
        }
    }
    if (Part) Capsule->IgnoreComponentWhenMoving(Part,false);
    Chair.Reset();
    Time = -1.f;
    Who.bHolstered = bHidden;
    Who.bFirstPerson = bFirst;
    Who.NextPromptAt = 0.;
    Who.NextInteractAt = Who.GetWorld()->GetTimeSeconds()+.22;
    if (Who.GetCharacterMovement()->MovementMode==MOVE_None)
        Who.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Who.Motion.Displaced();
    Who.UpdateView();
    Who.UpdateSpeed();
    PalmChair::Cut(Who);
    UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE stood abort=%d at=%s first=%d slot=%d blocked=%d"),
        int32(bAbort),*Who.GetActorLocation().ToCompactString(),int32(Who.bFirstPerson),
        Who.GetEquippedSlot(),int32(Part && Capsule->GetMoveIgnoreComponents().Contains(Part)));
}

void FPalmLoungeRest::Frame(const AGulfCharacter& Who, FMinimalViewInfo& View) const
{
    // Keep the window to one side. The table can pass below the camera but
    // a wall or a raised shutter must never come between it and the player.
    const float Down = FMath::SmoothStep(Align,Align+Lower,Time);
    const FVector Focus = Who.GetActorLocation()+FVector::UpVector*(21.-31.*Down);
    const double Side = Seat.GetRotation().Rotator().Yaw < -90.?1.:-1.;
    const FRotator Back(12.+Tilt,Seat.Rotator().Yaw+Side*32.+Look,0.);
    FVector Eye = Focus+Back.Vector()*(238.-33.*Down);
    FCollisionQueryParams Check(SCENE_QUERY_STAT(PalmSeatCamera),false,&Who);
    FHitResult Hit;
    if (Who.GetWorld()->SweepSingleByChannel(Hit,Focus,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(8.f),Check))
        Eye = Hit.Location;
    View.Location = Eye;
    View.Rotation = (Focus-Eye).Rotation();
    View.FOV = 68.f;
}
