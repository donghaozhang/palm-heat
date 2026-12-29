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

constexpr double Step = 66.;        // both ankles forward of the front of the cushion
constexpr double Settle = 11.;      // hip 6 cm further back: the shirt reaches the backrest
constexpr double Ankle = 8.75;      // of a flat sole, above the floor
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
    Align = FMath::Clamp(float(.31 + .0026*FMath::Abs(Turn) + .003*FVector::Dist2D(Meet,Start)),.44f,.93f);
    Time = Look = Tilt = Relax = Lead = Stuck = 0.f;
    bUp = bReleased = bHeld = bStill = bAsked = bOut = false;
    Last = Start;
    // Step off from the feet he stands on, not from a template.
    const USkeletalMeshComponent* Rig = Who.GetMesh();
    const auto Foot = [&](const TCHAR* Bone, double Side)
    {
        const FVector World = Rig->GetBoneLocation(FName(Bone));
        FVector Out = Who.GetActorTransform().InverseTransformPosition(World);
        if (FVector2D(Out).SizeSquared()>FMath::Square(52.)) Out = FVector(0.,12.*Side,0.);
        Out.Z = FMath::Clamp(World.Z-Seat.GetLocation().Z+.22,PalmChair::Ankle,32.);
        return Out;
    };
    HomeLeft = Foot(TEXT("foot_l"),-1.);
    HomeRight = Foot(TEXT("foot_r"),1.);
    HomeHip = float(Rig->GetComponentTransform().InverseTransformPosition(Rig->GetBoneLocation(TEXT("pelvis"))).Z);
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
    if (Time>.14f) Rise();
    else if (Active()) bAsked = true;
}

void FPalmLoungeRest::Rise()
{
    if (bUp) return;
    bUp = true;
    // The turn towards the chair is over: neither his place nor his feet depend
    // on where he came from any more. He gets up and walks off the way he faces
    // instead of spinning round to the chair again.
    if (Time>=Align)
    {
        StartYaw = float(Seat.Rotator().Yaw);
        Turn = 0.f;
        bOut = true;
    }
}

void FPalmLoungeRest::Move(float Value)
{
    if (FMath::Abs(Value)<=.22f) return;
    // The key he came with may still be down. It has to come up once.
    bHeld = true;
    if (bReleased && Time>=Align+Lower) Stand();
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
    // Somebody has put him elsewhere: let go of the chair and leave him there.
    if (FVector::DistSquared(Who.GetActorLocation(),Last)>FMath::Square(100.))
    {
        Start = Who.GetActorLocation();
        Abort(Who);
        return;
    }
    if (Who.WantedLevel || (bAsked && Time>.14f)) Rise();
    if (!bHeld) bReleased = true;
    bHeld = false;
    const float Before = Time, Step = FMath::Clamp(Dt,0.f,.08f);
    // He sits down upright, then lets himself back. To get up his back leaves
    // the leather first.
    if (bUp) Relax = FMath::Max(0.f,Relax-Step/.45f);
    else if (Time-Align>Lower*.7f) Relax = FMath::Min(1.f,Relax+Step);
    const float Pace = bUp ? -1.08f*(1.f-.75f*FMath::SmoothStep(.3f,.9f,Relax)) : 1.f;
    Time = FMath::Clamp(Time+Step*Pace,0.f,Align+Lower);
    float Phase = 0.f, Dip = 0.f;
    const auto Position = [&](double T)
    {
        return FMath::Lerp(Start,Stance(),FMath::SmoothStep(0.,1.,T));
    };
    const auto Facing = [&](double T)
    {
        return FRotator(0.,StartYaw+Turn*FMath::SmoothStep(0.,1.,T),0.);
    };
    FVector To;
    const auto Work = [&]
    {
        Phase = FMath::Min(Time/Align,1.f);
        Dip = FMath::Max(0.f,(Time-Align)/Lower);
        To = Position(Phase)-Seat.GetUnitAxis(EAxis::X)*
            ((PalmChair::Step-PalmChair::Settle)*FMath::SmoothStep(0.f,1.f,Dip/.92f));
    };
    Work();
    const FVector Was = Who.GetActorLocation();
    const FRotator Faced = Who.GetActorRotation();
    FHitResult Hit;
    Who.SetActorLocationAndRotation(To,Facing(Phase),true,&Hit);
    if (Hit.bBlockingHit || FVector::DistSquared(Who.GetActorLocation(),To)>1.)
    {
        // Somebody is in the way. Going down he comes up again. Coming up he
        // gives them a second, then looks for another way out, and in the end
        // the chair lets go of him in any case: it never keeps the controls.
        Who.SetActorLocationAndRotation(Was,Faced,false);
        Time = Before;
        FVector From, Way;
        if (!bUp) Rise();
        else if ((Stuck+=Step)>1.1f && (Stuck>2.6f || Exit(Who,From,Way))) { Abort(Who); return; }
        Work();
    }
    else Stuck = 0.f;
    Last = Who.GetActorLocation();
    Who.Motion.Update(Who,Dt);
    auto* Body = Who.GetMesh();
    auto* Anim = Cast<UPalmMotionAnimInstance>(Body->GetAnimInstance());
    if (!Anim) { Abort(Who); return; }
    const FTransform& Mesh = Body->GetComponentTransform();
    const double Deck = Seat.GetLocation().Z-.22;
    FPalmPoseAsk& Pose = Anim->Pose;
    // A foot caught in mid-stride comes down; and he is set back on the feet
    // of the idle that runs now, which need not be the one he left.
    for (FVector* Home : {&HomeLeft,&HomeRight})
    {
        Home->Z = FMath::FInterpConstantTo(Home->Z,FMath::Min(Home->Z,11.),double(Step),70.);
        if (!bUp || !Pose.bClipFeet) continue;
        const FVector Clip = Body->GetRelativeTransform().TransformPosition(FVector(Home==&HomeLeft?Pose.ClipLeft:Pose.ClipRight));
        if (FVector2D(Clip).SizeSquared()>FMath::Square(52.)) continue;
        const FVector2D Now = FMath::Vector2DInterpConstantTo(FVector2D(*Home),FVector2D(Clip),Step,Dip>0.f?32.f:8.f);
        Home->X = Now.X;
        Home->Y = Now.Y;
    }
    Pose = {};
    Pose.Kind = EPalmPose::Sit;
    Pose.ChairPhase = Dip;
    Pose.Seed = .57f;
    Pose.ChairRelax = Relax;
    Pose.ChairHip = HomeHip;
    // The longer the way in this time, the lower he goes: a planted foot stays in reach.
    Pose.ChairBob = float(8.+.2*FVector::Dist2D(Start,Stance()))*Phase*(1.f-Phase);
    const double Ahead = FMath::SmoothStep(0.,1.,double(Phase)+(bUp?-.14:.14))-FMath::SmoothStep(0.,1.,double(Phase));
    Lead = FMath::FInterpTo(Lead,float(FMath::Clamp(Ahead*Turn,-26.,26.)),Step,11.f);
    Pose.ChairLead = Lead;
    Pose.SeatZ = float((Seat.GetLocation().Z+PalmChair::Cushion-Mesh.GetLocation().Z)/Mesh.GetScale3D().Z);
    // A large turn has four footfalls. Between two steps the ankle stays at
    // the previous landing site in world space, even as the root turns.
    const int32 Steps = FMath::Abs(Turn)>84.f?4:2;
    // The sole keeps its heading, too, until it is lifted.
    const auto Foot = [&](double Side, float& Turned)
    {
        const int32 First = (Turn>=0.f)==(Side>0.)?0:1;
        const FVector& Home = Side>0.?HomeRight:HomeLeft;
        const auto Place = [&](double T)
        {
            const bool Off = T<=0.;
            FVector There = Position(T)+Facing(T).RotateVector(Off?FVector(Home.X,Home.Y,0.):FVector(0.,12.*Side,0.));
            There.Z = Deck + (Off?Home.Z:PalmChair::Ankle*Mesh.GetScale3D().Z);
            return There;
        };
        FVector There = Place(0.);
        double Heading = 0.;        // of the turn, in degrees
        for (int32 I=First; I<Steps; I+=2)
        {
            if (Phase*Steps<=I) break;
            const double Within = FMath::Clamp(double(Phase*Steps-I),0.,1.);
            const double T = I>=Steps-2?1.:FMath::Min((I+1.5)/Steps,1.);
            const double Swing = FMath::SmoothStep(0.,1.,Within);
            There = FMath::Lerp(There,Place(T),Swing);
            Heading = FMath::Lerp(Heading,double(Turn)*FMath::SmoothStep(0.,1.,T),Swing);
            There.Z += 5.8*FMath::Sin(UE_DOUBLE_PI*Within);
        }
        Turned = float(Heading-double(Turn)*FMath::SmoothStep(0.,1.,double(Phase)));
        return FVector3f(Mesh.InverseTransformPosition(There));
    };
    Pose.StepLeft = Foot(-1.,Pose.StepTurnLeft);
    Pose.StepRight = Foot(1.,Pose.StepTurnRight);
    if (!bStill && Time>=Align+Lower)
    {
        bStill = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_LOUNGE sitting at=%s seatZ=%.2f floor=%.2f slot=%d"),
            *To.ToCompactString(),Pose.SeatZ,Deck,Who.GetEquippedSlot());
    }
    if (bUp && Time<=0.f) Leave(Who,false);
}

bool FPalmLoungeRest::Exit(const AGulfCharacter& Who, FVector& From, FVector& Out) const
{
    // The original mark is occupied only rarely. Check a fan of exits
    // with the same capsule and never teleport through a new blocker.
    // Half up he is close to whoever stands there: from the cushion there
    // may still be a way past them.
    const FVector Seated = Stance()-Seat.GetUnitAxis(EAxis::X)*(PalmChair::Step-PalmChair::Settle);
    for (const FVector& Where : {Who.GetActorLocation(),Seated})
        for (double Side : {0.,-32.,32.,-58.,58.})
        {
            Out = Side==0.?Start:Seat.TransformPosition(FVector(101.,Side,0.));
            Out.Z = Start.Z;
            From = Where;
            if (PalmChair::Clear(Who,Chair.Get(),Where,Out) && PalmChair::Clear(Who,nullptr,Out,Out)) return true;
        }
    return false;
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
    FVector From, Way;
    if (bAbort && FVector::DistSquared2D(Who.GetActorLocation(),Start)<FMath::Square(175.) && Exit(Who,From,Way))
    {
        Who.SetActorLocation(From,false);
        Who.SetActorLocation(Way,true);
    }
    if (Part) Capsule->IgnoreComponentWhenMoving(Part,false);
    Chair.Reset();
    Time = -1.f;
    Who.bHolstered = bHidden;
    Who.bFirstPerson = bFirst;
    // Through his own eyes he goes on looking the way he got up, not back at the chair.
    if (bFirst && bOut && !bAbort && Who.GetController())
        Who.GetController()->SetControlRotation(FRotator(0.,Seat.Rotator().Yaw,0.));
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
    // The curtain beside the window seat stops no sweep. Until he is down the
    // camera stays straight ahead of him, on the room's side of the linen.
    const double Round = Side<0.?32.*Down:32.;
    const FRotator Back(12.+Tilt,Seat.Rotator().Yaw+Side*Round+Look,0.);
    FVector Eye = Focus+Back.Vector()*(238.-33.*Down);
    if (Side<0.)
    {
        // Turning the view can still take it behind the linen, whose face is
        // 65 cm to the window's side of the chair and whose near edge is
        // 248 cm in front of it. Beside the linen the camera keeps to the
        // room. Past the edge it may go up to the glass again.
        const FVector Place = Seat.GetLocation();
        const double Past = FMath::SmoothStep(-244.,-184.,Eye.Y-Place.Y);
        Eye.X = FMath::Max(Eye.X,Place.X-53.-45.*Past);
        // Straight ahead stands the table. A low view grazed its edge, and the
        // lens leapt from one side of it to the other. Over the cup it is free.
        Eye.Z = FMath::Max(Eye.Z,Place.Z+72.);
        // The kick wall under the window did the same to a lens below its top.
        Eye.X = FMath::Max(Eye.X,Place.X-69.-15.5*FMath::SmoothStep(112.,126.,Eye.Z-Place.Z));
    }
    // The other chair: low views caught the edge of the table on one side and
    // his own armrest on the other. The same height clears both.
    else Eye.Z = FMath::Max(Eye.Z,Seat.GetLocation().Z+72.);
    FCollisionQueryParams Check(SCENE_QUERY_STAT(PalmSeatCamera),false,&Who);
    FHitResult Hit;
    if (Who.GetWorld()->SweepSingleByChannel(Hit,Focus,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(8.f),Check))
        Eye = Hit.Location;
    View.Location = Eye;
    View.Rotation = (Focus-Eye).Rotation();
    View.FOV = 68.f;
}

void FPalmLoungeRest::KeepIn(const AGulfCharacter& Who, FVector& Lens)
{
    // The grille stops the arm 13 cm inside the glass, so with his back to the
    // window the lens ends up between it and the linen. Same line as for the
    // seat: 50 cm in from the front of the shop. X runs out to the street.
    constexpr double Line = -50., Face = -38.4, Most = 34.9;
    if (KeptFrame != GFrameCounter)
    {
        bKept = KeptFrame+1 == GFrameCounter;
        KeptFrame = GFrameCounter;
        FreeWas = FreeNow;
        InWas = InNow;
    }
    const FVector Free = Lens;
    FreeNow = Free;
    InNow = 0.;
    const FPalmArmory* Shop = FPalmArmory::Find(Who.GetWorld());
    const FVector At = Who.GetActorLocation();
    if (!Shop || !Shop->InShowroom(At)) return;
    const FVector Body = Shop->Frame.InverseTransformPosition(At), Eye = Shop->Frame.InverseTransformPosition(Free);
    double In = 0.;
    if (Body.X <= Line-1. && Eye.X > Line && Eye.X <= 0.)
    {
        // Where the sight of his nearer arm has passed the linen's front.
        const double T = FMath::Clamp((Eye.X-Face)/FMath::Max(Eye.X-Body.X-22.,1.e-9),0.,1.);
        const double Through = FMath::Lerp(Eye.Y,Body.Y,T);
        const double Low = FMath::Min(Eye.Y,Through), High = FMath::Max(Eye.Y,Through);
        for (const FVector2D& Linen : {FVector2D(-687.,-628.),FVector2D(-352.,-295.)})
            In = FMath::Max(In,(Eye.X-Line)*(1.-FMath::SmoothStep(12.,92.,FMath::Max3(Linen.X-High,Low-Linen.Y,0.))));
    }
    const FVector Inward = Shop->Frame.TransformVectorNoScale(FVector(-1.,0.,0.));
    if (bKept)
    {
        // What the arm itself moved this frame counts. The rest waits for the next.
        const FVector Step = Free-FreeWas;
        if (Step.SizeSquared() <= 35.*35.)
        {
            const double Along = Step | Inward;
            const double Left = FMath::Sqrt(FMath::Max(0.,Most*Most-(Step.SizeSquared()-Along*Along)));
            In = FMath::Clamp(In,InWas-Along-Left,InWas-Along+Left);
        }
    }
    if (In <= 0.) return;
    Lens = Free+Inward*In;
    FCollisionQueryParams Check(SCENE_QUERY_STAT(PalmLinenCamera),false,&Who);
    FHitResult Hit;
    if (Who.GetWorld()->SweepSingleByChannel(Hit,Free,Lens,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(8.f),Check))
        Lens = Hit.bStartPenetrating ? Free : Hit.Location;
    InNow = (Lens-Free) | Inward;
}
