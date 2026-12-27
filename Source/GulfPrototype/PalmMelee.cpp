#include "PalmMelee.h"
#include "PalmAction.h"
#include "PalmArmory.h"
#include "PalmBean.h"
#include "PalmMotion.h"
#include "PalmPed.h"
#include "PalmRagdoll.h"
#include "PalmRiftTank.h"
#include "PalmSound.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"
#include "PalmWorldDamage.h"
#include "GulfCharacter.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "ReferenceSkeleton.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmMelee, Log, All);

struct FPalmFightState
{
    enum class EMode : uint8 { None, Stagger, Limp, Rising };
    EMode Mode = EMode::None;
    TWeakObjectPtr<APalmPed> Ped;

    float Left = 0.f, Total = 0.f, Speed = 0.f;
    FVector Push = FVector::ZeroVector;
    bool bFaceHero = true;
    TWeakObjectPtr<AActor> By;
    bool bSaved = false, bSavedOrient = true;
    float SavedBrakingFriction = 0.f, SavedBraking = 0.f, SavedGroundFriction = 0.f;
    FVector StaggerFrom = FVector::ZeroVector;

    FPalmRagdoll Body;

    float Health = 100.f;
    float LieLeft = 0.f, RiseLeft = 0.f, FellHipsZ = 0.f, Unseen = 0.f;
    bool bThud = false;
    int64 Order = 0;

    int32 Taken = 0, Falls = 0, Stood = 0;
    float LastStagger = 0.f;
    ~FPalmFightState();
    static FPalmFightState& Of(APalmPed& P);
};

namespace
{
int32 GPalmMelee = 0;
FAutoConsoleVariableRef CVarPalmMelee(TEXT("palm.Melee"), GPalmMelee,
    TEXT("The street fight. 1 = Z, or the left button with the fist chosen, throws a punch with the whole body (three clips in turn); the walker in front ")
    TEXT("takes it when the fist arrives, is knocked some steps back and runs; a punch that leaves him under 30 % of his health drops him as a limp body. ")
    TEXT("0 = the punch as it was: an instant hit on the nearest walker in any direction, a finished walker tilted like a board."),
    ECVF_Default);
int32 GPalmMeleeRagdoll = 1;
FAutoConsoleVariableRef CVarPalmMeleeRagdoll(TEXT("palm.Melee.Ragdoll"), GPalmMeleeRagdoll,
    TEXT("With palm.Melee 1: 1 = a walker a punch puts down falls as a limp body, lies as he fell and is stood up where he lies; 0 = only the blow that ")
    TEXT("finishes him puts him down, tilted and put back as before."),
    ECVF_Default);
bool GMeleeStartRead = false;

int32 GMeleeLive = 0;
int64 GMeleeOrder = 0;
TArray<TWeakPtr<FPalmFightState>> GMeleeStates;

struct FMeleePunchNow
{
    AGulfCharacter* Hero = nullptr;
    FVector Direction = FVector::ZeroVector;
} GMeleePunch;

bool MeleePortActive() { return FPalmMelee::Enabled() || GMeleeLive > 0; }

void SetFightMode(FPalmFightState& S, FPalmFightState::EMode Mode)
{
    const bool bWas = S.Mode != FPalmFightState::EMode::None, bIs = Mode != FPalmFightState::EMode::None;
    S.Mode = Mode;
    if (bIs && !bWas) ++GMeleeLive;
    if (!bIs && bWas) --GMeleeLive;
}

const TCHAR* FightModeName(FPalmFightState::EMode Mode)
{
    switch (Mode)
    {
        case FPalmFightState::EMode::Stagger: return TEXT("stagger");
        case FPalmFightState::EMode::Limp: return TEXT("limp");
        case FPalmFightState::EMode::Rising: return TEXT("rising");
        default: return TEXT("none");
    }
}

void HoldWalker(FPalmFightState& S, UCharacterMovementComponent& Move)
{
    if (S.bSaved) return;
    S.bSaved = true;
    S.bSavedOrient = Move.bOrientRotationToMovement;
    S.SavedBrakingFriction = Move.BrakingFriction;
    S.SavedBraking = Move.BrakingDecelerationWalking;
    S.SavedGroundFriction = Move.GroundFriction;
    Move.bOrientRotationToMovement = false;
    Move.BrakingFriction = 0.f;
    Move.BrakingDecelerationWalking = 0.f;
    Move.GroundFriction = 0.f;
}

void ReleaseWalker(FPalmFightState& S, UCharacterMovementComponent& Move)
{
    if (!S.bSaved) return;
    S.bSaved = false;
    Move.bOrientRotationToMovement = S.bSavedOrient;
    Move.BrakingFriction = S.SavedBrakingFriction;
    Move.BrakingDecelerationWalking = S.SavedBraking;
    Move.GroundFriction = S.SavedGroundFriction;
}

// Stop on the outward part of the authored right-hand arc. If the player
// crowds a surface, moving to a full punch before turning back would bury
// the wrist in it. Use the same root lock as the regular contact sampler.
float BundleContact(const UAnimSequence& Clip, float From, float At, double Room)
{
    const USkeleton* Skeleton = Clip.GetSkeleton();
    if (!Skeleton || At <= From) return At;
    const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
    const int32 Hand = Bones.FindBoneIndex(TEXT("hand_r"));
    if (Hand == INDEX_NONE) return At;
    auto ReachAt = [&](float Time)
    {
        FTransform Pose = FTransform::Identity;
        for (int32 I=Hand; I!=INDEX_NONE; I=Bones.GetParentIndex(I))
        {
            FTransform Local;
            if (Bones.GetParentIndex(I)==INDEX_NONE) Local=Bones.GetRefBonePose()[I];
            else Clip.GetBoneTransform(Local, FSkeletonPoseBoneIndex(I), FAnimExtractContext(double(Time)), false);
            Pose=Pose*Local;
        }
        return Pose.TransformPosition(FVector(-8.5,2.6,-.3)).Y;
    };
    if (ReachAt(At)<=Room) return At;
    // Search back from the extension, so an initial frame or a wind-up
    // that also crosses the limit cannot be mistaken for the strike.
    float Later=At;
    for (int32 I=1; I<=32; ++I)
    {
        float Earlier=FMath::Lerp(At,From,float(I)/32.f);
        if (ReachAt(Earlier)<=Room)
        {
            for (int32 J=0; J<6; ++J)
            {
                const float Middle=(Earlier+Later)*.5f;
                if (ReachAt(Middle)>Room) Later=Middle;
                else Earlier=Middle;
            }
            return Earlier;
        }
        Later=Earlier;
    }
    return From+(At-From)*.5f;
}

void MeasureMeleeContact(const UAnimSequence& Clip, float From, float End, float& OutContact, FName& OutBy, float& OutReach, float& OutHeight)
{
    static const FName Limbs[] = {TEXT("hand_r"), TEXT("hand_l"), TEXT("foot_r"), TEXT("foot_l")};
    OutContact = From;
    OutBy = NAME_None;
    OutReach = OutHeight = 0.f;
    const USkeleton* Skeleton = Clip.GetSkeleton();
    if (!Skeleton) return;
    const FReferenceSkeleton& Bones = Skeleton->GetReferenceSkeleton();
    auto Place = [&Clip, &Bones](int32 Bone, float Time)
    {
        FTransform InBody = FTransform::Identity;
        for (int32 B = Bone; B != INDEX_NONE; B = Bones.GetParentIndex(B))
        {
            FTransform Local;
            if (Bones.GetParentIndex(B) == INDEX_NONE) Local = Bones.GetRefBonePose()[B];
            else Clip.GetBoneTransform(Local, FSkeletonPoseBoneIndex(B), FAnimExtractContext(double(Time)), false);
            InBody = InBody * Local;
        }
        return InBody.GetLocation();
    };
    float Best = -TNumericLimits<float>::Max();
    auto Try = [&](float Time)
    {
        for (int32 L = 0; L < UE_ARRAY_COUNT(Limbs); ++L)
        {
            const int32 Bone = Bones.FindBoneIndex(Limbs[L]);
            if (Bone == INDEX_NONE) continue;
            const FVector At = Place(Bone, Time);
            if (L >= 2 && At.Z < 45.) continue;
            if (At.Y > Best)
            {
                Best = float(At.Y);
                OutContact = Time;
                OutBy = Limbs[L];
                OutReach = float(At.Y);
                OutHeight = float(At.Z);
            }
        }
    };
    for (float Time = From; Time <= End + 1.e-4f; Time += 1.f / 30.f) Try(FMath::Min(Time, End));
    const float Coarse = OutContact;
    for (float Time = FMath::Max(From, Coarse - 1.f / 30.f); Time <= FMath::Min(End, Coarse + 1.f / 30.f); Time += 1.f / 240.f) Try(Time);
}

void MeleeSound(const UObject* World, const TCHAR* Name, const FVector& Where, float Volume)
{
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    if (Volume > 0.f) UPalmSound::Play(World, Name, Where, Volume, FMath::FRandRange(Set->PitchLow, Set->PitchHigh));
}

bool MeleeSeen(const UWorld& World, const FVector& Place, const AActor* Body, float Beyond)
{
    const APlayerController* PC = World.GetFirstPlayerController();
    const APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Cam) return false;
    const FVector Eye = Cam->GetCameraLocation();
    const FVector To = Place - Eye;
    const double Far = To.Size();
    if (Far > Beyond) return false;
    if (Far > 60.)
    {

        const double Half = FMath::Clamp(double(Cam->GetFOVAngle()) * .5 + 12., 20., 85.);
        if (FVector::DotProduct(To / Far, Cam->GetCameraRotation().Vector()) < FMath::Cos(FMath::DegreesToRadians(Half))) return false;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmMeleeSeen), false, Body);
    if (const APawn* Pawn = PC->GetPawn()) Params.AddIgnoredActor(Pawn);
    FHitResult Wall;
    return !World.LineTraceSingleByChannel(Wall, Eye, Place, ECC_Visibility, Params);
}
}

FPalmFightState::~FPalmFightState()
{
    if (Mode != EMode::None) --GMeleeLive;
}

FPalmFightState& FPalmFightState::Of(APalmPed& P)
{
    if (!P.FightPort.IsValid())
    {
        P.FightPort = MakeShared<FPalmFightState>();
        P.FightPort->Ped = &P;
        GMeleeStates.RemoveAll([](const TWeakPtr<FPalmFightState>& Old) { return !Old.IsValid(); });
        GMeleeStates.Add(P.FightPort);
    }
    return *P.FightPort;
}

bool FPalmMelee::Enabled()
{
    if (!GMeleeStartRead)
    {
        GMeleeStartRead = true;
        const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
        int32 Value = Set->MeleeDefault;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmMelee="), Value);
        CVarPalmMelee->Set(Value != 0 ? 1 : 0, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        CVarPalmMeleeRagdoll->Set(Set->RagdollDefault != 0 ? 1 : 0, ECVF_SetByProjectSetting);
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE start value=%d from=%s now=%d ragdoll=%d damage=%.0f down_under=%.0f range=%.0f radius=%.0f cooldown=%.2f punches=%d"),
            Value != 0 ? 1 : 0, bLine ? TEXT("command-line") : TEXT("config"), GPalmMelee, GPalmMeleeRagdoll,
            Set->Damage, Set->DownUnder, Set->Range, Set->Radius, Set->Cooldown, Set->Punches.Num());
    }
    return GPalmMelee != 0;
}

int32 FPalmMelee::RagdollMode() { return GPalmMeleeRagdoll; }

bool FPalmMelee::Seen(const AActor& Body, const FVector& Where)
{
    const UWorld* World = Body.GetWorld();
    return World && MeleeSeen(*World, Where, &Body, GetDefault<UPalmMeleeSettings>()->UnseenBeyond);
}

void FPalmMelee::Swing(AGulfCharacter& Hero, FPalmMotionDriver& Motion)
{
    if (UWorld* World = Hero.GetWorld())
        if (UPalmMeleeWorld* Fight = World->GetSubsystem<UPalmMeleeWorld>()) Fight->Swing(Hero, Motion);
}

void FPalmMelee::Blow(const AActor& Body, float Damage, const FDamageEvent& Event, const AActor* Causer, FVector& Thrown, FVector& Chest)
{
    const FVector At = Body.GetActorLocation();
    FVector Way = Causer ? (At - Causer->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
    if (Event.IsOfType(FPointDamageEvent::ClassID))
    {
        Way = static_cast<const FPointDamageEvent&>(Event).ShotDirection.GetSafeNormal2D();
        Thrown = Way * 140. + FVector(0., 0., 30.);
        Chest = Way * FMath::GetMappedRangeValueClamped(FVector2f(25.f, 100.f), FVector2f(150.f, 420.f), Damage);
    }
    else if (Event.IsOfType(FRadialDamageEvent::ClassID))
    {
        const FVector Off = At - static_cast<const FRadialDamageEvent&>(Event).Origin;
        Thrown = (Off.GetSafeNormal2D() * 380. + FVector(0., 0., 290.)) * FMath::GetMappedRangeValueClamped(FVector2f(100.f, 500.f), FVector2f(1.f, .5f), float(Off.Size()));
        Chest = FVector::ZeroVector;
    }
    else if (const APalmVehicle* Car = Cast<APalmVehicle>(Causer))
    {
        // Along with the car and out of its way; the legs go first.
        const FVector Ahead = Car->GetActorForwardVector().GetSafeNormal2D();
        Way = (Ahead * ((Ahead | Way) < 0. ? -2. : 2.) + Way).GetSafeNormal2D();
        const float Speed = FMath::Min(Car->GetSpeedKmh() / .036f * .8f, 900.f);
        Thrown = Way * Speed + FVector(0., 0., 160.);
        Chest = Way * Speed * -.25;
    }
    else
    {
        Thrown = Way * 120. + FVector(0., 0., 30.);
        Chest = Way * 190.;
    }
}

bool FPalmMelee::HeroDown(AGulfCharacter& Hero, float Damage, const FDamageEvent& Event, const AActor* Causer)
{
    UPalmMeleeWorld* Fight = UWorld::GetSubsystem<UPalmMeleeWorld>(Hero.GetWorld());
    if (!Fight || RagdollMode() == 0) return false;
    FVector Thrown, Chest;
    Blow(Hero, Damage, Event, Causer, Thrown, Chest);
    return Fight->Drop(Hero, Thrown, Chest);
}

void FPalmMelee::HeroUp(AGulfCharacter& Hero, FPalmMotionDriver& Motion)
{
    if (UPalmMeleeWorld* Fight = UWorld::GetSubsystem<UPalmMeleeWorld>(Hero.GetWorld())) Fight->Lift(Hero, Motion);
}

void FPalmMelee::HeroHurt(AGulfCharacter& Hero, FPalmMotionDriver&, float Applied, AActor* Causer)
{
    PalmStagger::Hurt(Hero, Applied, nullptr, Causer);
}

void UPalmMeleeJolt::Shake(AController* Who, float Degrees, float Seconds, float Side)
{
    const auto* PC = Cast<APlayerController>(Who);
    APlayerCameraManager* Cam = PC ? PC->PlayerCameraManager.Get() : nullptr;
    if (!Cam) return;
    auto* Jolt = Cast<UPalmMeleeJolt>(Cam->FindCameraModifierByClass(StaticClass()));
    if (!Jolt) Jolt = Cast<UPalmMeleeJolt>(Cam->AddNewCameraModifier(StaticClass()));
    if (Jolt) Jolt->Kick(Degrees, Seconds, Side);
}

void UPalmMeleeJolt::Kick(float Degrees, float Seconds, float Side)
{
    Pitch = -Degrees;
    Yaw = Degrees * .6f * Side;
    Length = FMath::Max(Seconds, .02f);
    Age = 0.f;
    EnableModifier();
}

bool UPalmMeleeJolt::ModifyCamera(float DeltaTime, FMinimalViewInfo& POV)
{

    const float T = FMath::Clamp(Age / Length, 0.f, 1.f);
    const float Pulse = FMath::Cos(.5f * UE_PI * T) * (1.f - T);
    POV.Rotation.Pitch += Pitch * Pulse;
    POV.Rotation.Yaw += Yaw * Pulse;
    Age += DeltaTime;
    if (T >= 1.f) DisableModifier(true);
    return false;
}

TStatId UPalmMeleeWorld::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMeleeWorld, STATGROUP_Tickables); }

void UPalmMeleeWorld::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (FPalmMelee::RagdollMode() != 0) Limbs = FPalmRagdoll::Bodies();
    if (FPalmMelee::Enabled()) Load();
}

void UPalmMeleeWorld::Load()
{
    if (bLoaded) return;
    bLoaded = true;
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    for (const FPalmMeleeClip& Row : Set->Punches)
    {
        UAnimSequence* Clip = Row.Clip.LoadSynchronous();
        if (!Clip || !Clip->GetSkeleton() || Clip->IsValidAdditive())
        {
            UE_LOG(LogPalmMelee, Warning, TEXT("PALM_MELEE clip missing or not a full-body sequence: %s"), *Row.Clip.ToString());
            continue;
        }
        const float Length = Clip->GetPlayLength();
        FPunch Punch;
        Punch.End = Row.End < 0.f ? Length : FMath::Clamp(Row.End, 0.f, Length);
        Punch.From = FMath::Clamp(Row.From, 0.f, Punch.End);
        Punch.Step = Row.Step < 0.f ? Set->StepScale : Row.Step;
        float Measured = 0.f, Reach = 0.f, Height = 0.f;
        FName By;
        MeasureMeleeContact(*Clip, Punch.From, Punch.End, Measured, By, Reach, Height);
        Punch.Contact = Row.Contact < 0.f ? Measured : FMath::Clamp(Row.Contact, Punch.From, Punch.End);
        const FTransform First = Clip->ExtractRootTrackTransform(FAnimExtractContext(double(Punch.From)), nullptr);
        const FTransform AtContact = Clip->ExtractRootTrackTransform(FAnimExtractContext(double(Punch.Contact)), nullptr);
        const FTransform Last = Clip->ExtractRootTrackTransform(FAnimExtractContext(double(Punch.End)), nullptr);
        Punch.bRightHand = By == FName(TEXT("hand_r"));
        Punch.Reach = Reach;
        Punch.StepIn = float((AtContact.GetTranslation() - First.GetTranslation()).Size2D());
        FString Track;
        for (float Time = Punch.From; Time <= Punch.End + 1.e-4f; Time += .1f)
        {
            const FTransform At = Clip->ExtractRootTrackTransform(FAnimExtractContext(double(FMath::Min(Time, Punch.End))), nullptr);
            Track += FString::Printf(TEXT("%s%.0f"), Track.IsEmpty() ? TEXT("") : TEXT(","), (At.GetTranslation() - First.GetTranslation()).Size2D());
        }
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE root name=%s cm_every_0.1_s=%s"), *Clip->GetName(), *Track);
        Clips.Add(Clip);
        Punches.Add(Punch);
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE clip n=%d name=%s length_s=%.3f from_s=%.3f contact_s=%.3f measured_contact_s=%.3f by=%s reach_cm=%.1f height_cm=%.1f end_s=%.3f ")
            TEXT("root_to_contact_cm=%.1f root_to_end_cm=%.1f root_yaw_deg=%.1f root_motion_flag=%d force_root_lock=%d step=%.2f"),
            Clips.Num() - 1, *Clip->GetName(), Length, Punch.From, Punch.Contact, Measured, *By.ToString(), Reach, Height, Punch.End,
            (AtContact.GetTranslation() - First.GetTranslation()).Size2D(), (Last.GetTranslation() - First.GetTranslation()).Size2D(),
            FMath::FindDeltaAngleDegrees(First.GetRotation().Rotator().Yaw, Last.GetRotation().Rotator().Yaw),
            Clip->bEnableRootMotion ? 1 : 0, Clip->bForceRootLock ? 1 : 0, Punch.Step);
    }
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE loaded clips=%d of %d"), Clips.Num(), Set->Punches.Num());
}

void UPalmMeleeWorld::Swing(AGulfCharacter& Hero, FPalmMotionDriver& Motion)
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double Now = World->GetTimeSeconds();

    if (Hero.IsDead() || Hero.IsSwimmingNow() || Hero.IsParachuteOpen() || Hero.IsBoardWalking() || Now < NextSwingAt) return;
    Load();
    if (Clips.IsEmpty()) return;
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    const auto Bunch = Hero.HeldBunch();
    // The ordinary combo includes a left jab and a kick. Only a measured
    // right-hand contact can carry the pod tips through the aim line.
    const bool Knife = Hero.IsBladeInHand();
    const int32 Next = Bunch || Knife
        ? Punches.IndexOfByPredicate([](const FPunch& P) { return P.bRightHand; })
        : (Now - LastSwingAt <= Set->ComboSeconds ? (Combo + 1) % Clips.Num() : 0);
    if (Next==INDEX_NONE) return;
    const FPunch& Punch = Punches[Next];
    FPalmMeleeStrike Spec;
    Spec.Clip = Clips[Next];
    Spec.From = Punch.From;
    Spec.Contact = Punch.Contact;
    Spec.End = Set->BackSeconds <= 0.f && Set->ForwardSeconds >= 0.f ? FMath::Min(Punch.End, Punch.Contact + Set->ForwardSeconds) : Punch.End;
    Spec.Windup = Set->WindupSeconds;
    Spec.Hold = Set->HoldSeconds;
    Spec.Recover = Set->RecoverRate;
    Spec.Back = Set->BackSeconds;
    Spec.Free = Set->FreeSeconds;
    Spec.Blend = Set->BlendSeconds;
    Spec.Step = Punch.Step;
    Spec.Carry = Set->CarrySeconds;

    float StepApart = -1.f;
    FVector Face=FVector::ZeroVector;
    bool bFoundFace=false;
    if (Bunch)
    {
        Spec.Windup = FPalmBeanGrip::Windup;
        Spec.Hold = .065f;
        Spec.End = Punch.End;
        Spec.Back = 0.f;
        Spec.Recover = FMath::Clamp((Punch.End-Punch.Contact)/FPalmBeanGrip::Recovery,.5f,3.f);
        Spec.Step = FMath::Min(.41f,Punch.Step);

        // Sense real clearance before committing the step. The final damage
        // test still runs at contact and checks current positions and cover.
        const FVector Chest=Hero.GetActorLocation()+FVector(0.,0.,Set->ChestHeight);
        const FVector Ahead=Hero.GetActorForwardVector().GetSafeNormal2D();
        const FCollisionQueryParams Probe(SCENE_QUERY_STAT(PalmBundleRoom),false,&Hero);
        FHitResult Wall;
        if (World->SweepSingleByChannel(Wall,Chest,Chest+Ahead*(Set->Range+FPalmBeanGrip::Reach+8.),
            FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(9.f),Probe) && !Wall.bStartPenetrating)
        {
            Face=Wall.ImpactPoint;
            StepApart=FMath::Max(0.f,float((Face-Chest)|Ahead));
            bFoundFace=true;
            Spec.Step *= FMath::SmoothStep(151.f,197.f,StepApart);
            const float Room=StepApart-53.f-Spec.Step*Punch.StepIn;
            Spec.Contact=BundleContact(*Spec.Clip,Punch.From,Punch.Contact,FMath::Max(2.f,Room));
            if (Spec.Contact < Punch.Contact-.0001f)
            {
                // Return from this pose. Never play through the obstructed
                // segment of the animation when the player is close.
                Spec.Back=FPalmBeanGrip::Recovery;
                Spec.Step=0.f;
            }
            UE_LOG(LogPalmMelee,Log,TEXT("PALM_BEAN room=%.1f step=%.3f stop=%.3f back=%.3f"),
                StepApart,Spec.Step,Spec.Contact,Spec.Back);
        }
    }
    else if (Punch.StepIn > 1.f)
    {
        FHitResult WalkerHit, ThingHit;
        bool bThing = false;
        float Angle = 0.f;
        if (Sweep(Hero, Set->Range + Punch.StepIn, WalkerHit, ThingHit, bThing, Angle, StepApart))
            Spec.Step = Punch.Step * FMath::Clamp((StepApart - Punch.Reach - Set->ContactGap) / Punch.StepIn, 0.f, 1.f);
        else StepApart = -1.f;
    }
    if (Knife)
    {
        Spec.Windup = .17f;
        Spec.Step = FMath::Min(Spec.Step,.36f);
        Spec.Hold = .035f;
        Spec.Recover = 1.35f;
        Spec.Carry = .03f;
    }
    if (!Motion.BeginStrike(Spec, Hero)) return;
    BladeSerial = Hero.BladeGrip();
    if (Knife)
    {
        Hero.PlayKnifeSwing(Spec.Windup);
        UE_LOG(LogPalmMelee,Display,TEXT("PALM_BLADE swing serial=%u t=%.3f"),BladeSerial,Now);
    }
    Combo = Next;
    LastSwingAt = Now;
    bBeanStrike = Bunch.IsValid();
    PendingBunch = Bunch;
    if (Bunch) Bunch->Swing(Now,Face,bFoundFace);
    NextSwingAt = Now + (Bunch ? FPalmBeanGrip::Cooldown : Knife ? .53f : Set->Cooldown);
    Striker = &Hero;
    StrikerMotion = &Motion;
    SeenContacts = Motion.StrikeContacts();
    bWaiting = true;
    ++Swings;
    const FVector At = Hero.GetActorLocation();
    if (Bunch) UPalmSound::Play(this,TEXT("punch_swing"),At+FVector(0.,0.,Set->ChestHeight),.68f,1.22f);
    else MeleeSound(this, TEXT("punch_swing"), At + FVector(0., 0., Set->ChestHeight), Set->SwingVolume);
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE swing n=%d clip=%s combo=%d frame=%llu game_s=%.3f hero=%.1f,%.1f,%.1f yaw=%.1f speed=%.0f contact_clip_s=%.3f windup_s=%.3f step=%.2f in_front_cm=%.0f"),
        Swings, *Spec.Clip->GetName(), Combo, (unsigned long long)GFrameCounter, Now, At.X, At.Y, At.Z, Hero.GetActorRotation().Yaw,
        Hero.GetVelocity().Size2D(), Spec.Contact, Spec.Windup, Spec.Step, StepApart);
}

bool UPalmMeleeWorld::Drop(AGulfCharacter& Hero, const FVector& Thrown, const FVector& Chest)
{
    // In a car nobody sees him, and in the water or high in the air there is nothing for him to come to rest on.
    if (HeroBody.IsLimp() || Hero.IsHidden() || Hero.GetAttachParentActor() || Hero.IsSwimmingNow()) return false;
    const FVector At = Hero.GetActorLocation();
    FHitResult Ground;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmHeroDrop), false, &Hero);
    if (!GetWorld()->LineTraceSingleByObjectType(Ground, At, At - FVector(0., 0., 340.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) return false;

    FVector Speed = Hero.GetVelocity();
    Speed.Z = FMath::Max(Speed.Z, -300.);           // out of a fall he is on the ground already
    if (!HeroBody.Begin(Hero, Speed + Thrown, Chest)) return false;
    Fallen = &Hero;
    FellHipsZ = float(HeroBody.HipsNow().Z);
    bThud = false;
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE hero_down thrown=%.0f chest=%.0f at=%.1f,%.1f,%.1f"), Thrown.Size(), Chest.Size(), At.X, At.Y, At.Z);
    return true;
}

void UPalmMeleeWorld::Lie(float DeltaTime)
{
    AGulfCharacter* Hero = Fallen.Get();
    if (!Hero)
    {
        HeroBody = FPalmRagdoll();
        return;
    }
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    const FVector From = Hero->GetActorLocation();
    HeroBody.Follow(*Hero, DeltaTime, Set->RestCm, Set->RestSeconds, Set->SimSecondsMost);
    // The camera hangs on him: it sinks after the body instead of jumping onto it.
    const FVector Over = HeroBody.HipsNow() + FVector(0., 0., Hero->IsFirstPerson() ? -20. : 55.);
    Hero->SetActorLocation(FMath::VInterpTo(From, Over, DeltaTime, 6.f), false, nullptr, ETeleportType::TeleportPhysics);
    if (!bThud && HeroBody.HipsNow().Z < FellHipsZ - 40.f)
    {
        bThud = true;
        if (Set->BodyFallVolume > 0.f) PalmAction::Sound(Hero, TEXT("body_fall"), Set->BodyFallVolume);
    }
}

void UPalmMeleeWorld::Lift(AGulfCharacter& Hero, FPalmMotionDriver& Motion)
{
    if (HeroBody.IsLimp() && Fallen == &Hero) HeroBody.Rise(Hero, Motion, 0.f);
    Fallen.Reset();
}

void UPalmMeleeWorld::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (HeroBody.IsLimp()) Lie(DeltaTime);
    if (!bWaiting) return;
    AGulfCharacter* Hero = Striker.Get();
    if (!Hero || !StrikerMotion)
    {
        bWaiting = false;
        StrikerMotion = nullptr;
        return;
    }
    if (StrikerMotion->StrikeContacts() != SeenContacts)
    {

        SeenContacts = StrikerMotion->StrikeContacts();
        bWaiting = false;
        ++Contacts;
        Land(*Hero);
    }
    else if (!StrikerMotion->IsStriking())
    {

        bWaiting = false;
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE ended n=%d before its contact frame=%llu"), Swings, (unsigned long long)GFrameCounter);
    }
}

APalmPed* UPalmMeleeWorld::Sweep(AGulfCharacter& Hero, float Range, FHitResult& WalkerHit, FHitResult& ThingHit, bool& bThing, float& Angle, float& Apart) const
{
    UWorld* World = GetWorld();
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    const FVector Forward = Hero.GetActorForwardVector().GetSafeNormal2D();
    bThing = false;
    if (!World || Forward.IsNearlyZero()) return nullptr;
    const FVector Chest = Hero.GetActorLocation() + FVector(0., 0., Set->ChestHeight);
    FVector From = Chest - Forward * Set->ChestBack, To = From + Forward * Range;
    float Radius = Set->Radius;
    if (Hero.IsBladeInHand())
    {
        // Stop at the actual right wrist extension. A new grip invalidates
        // the pending strike. Using the chest as the start also catches
        // thin cover that a fast-moving wrist might have crossed.
        From=Chest;
        To=Chest+(Hero.BladeTip()-Chest).GetClampedToMaxSize(Range+26.);
        if (FVector::DotProduct(To-From,Forward)<15.) return nullptr;
        Radius=11.f;
    }
    else if (const auto Bunch=Hero.HeldBunch())
    {
        // Start at the chest, not beyond the wall at the hand socket. Only
        // the currently extended wrist and the actual bundle length add reach.
        const FTransform Hand=Hero.GetMesh()->GetSocketTransform(TEXT("hand_r"));
        const FVector Wrist=Hand.TransformPosition(FVector(-8.5,2.6,-.3));
        const FVector Axis=Bunch->TipAxis(Wrist,Forward,Hero.GetActorRightVector());
        const FVector Tip=Wrist + Axis*(FPalmBeanGrip::Link*FPalmBeanGrip::Links-2.);
        From=Chest;
        To=Chest+(Tip-Chest).GetClampedToMaxSize(Range+FPalmBeanGrip::Reach);
        Radius=12.f;
    }
    FCollisionObjectQueryParams Kinds;
    for (ECollisionChannel Kind : {ECC_WorldStatic, ECC_WorldDynamic, ECC_Pawn, ECC_PhysicsBody, ECC_Vehicle, ECC_Destructible}) Kinds.AddObjectTypesToQuery(Kind);
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmPunch), false, &Hero);
    TArray<FHitResult> Found;
    World->SweepMultiByObjectType(Found, From, To, FQuat::Identity, Kinds, FCollisionShape::MakeSphere(Radius), Params);
    Found.Sort([](const FHitResult& A, const FHitResult& B) { return A.Distance < B.Distance; });
    APalmPed* Walker = nullptr;
    for (const FHitResult& Hit : Found)
    {
        AActor* Other = Hit.GetActor();
        if (!Other || Other == &Hero) continue;
        if (APalmPed* Ped = Cast<APalmPed>(Other))
        {

            if (Walker || !Ped->IsAvailable() || Ped->IsHidden() || Hit.GetComponent() != Ped->GetCapsuleComponent()) continue;

            const FVector Toward = (Ped->GetActorLocation() - Hero.GetActorLocation()).GetSafeNormal2D();
            const float Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(float(FVector::DotProduct(Forward, Toward)), -1.f, 1.f)));
            if (Off > 60.f) continue;
            Walker = Ped;
            WalkerHit = Hit;
            Angle = Off;
            Apart = float(FVector::Dist2D(Ped->GetActorLocation(), Hero.GetActorLocation()));
        }
        else if (!bThing && Hit.GetComponent() && Hit.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block)
        {
            bThing = true;
            ThingHit = Hit;
        }
    }
    return Walker;
}

void UPalmMeleeWorld::Land(AGulfCharacter& Hero)
{
    UWorld* World = GetWorld();
    const auto Held=Hero.HeldBunch();
    // Changing gear, entering a vehicle or losing control cancels this
    // contact. A newly drawn bundle cannot finish the old one's strike.
    if (bBeanStrike && (!Held || Held!=PendingBunch.Pin() || Hero.IsDead() || Hero.IsBoardWalking()
        || Hero.IsSwimmingNow() || !Hero.IsPlayerControlled() || PalmStagger::IsDown(Hero)))
    {
        UE_LOG(LogPalmMelee,Log,TEXT("PALM_BEAN cancelled n=%d"),Swings);
        return;
    }
    if (!bBeanStrike && Held) return;
    if (Hero.BladeGrip()!=BladeSerial || (BladeSerial && (Hero.IsDead() || !Hero.IsPlayerControlled() ||
        Hero.IsBoardWalking() || Hero.IsSwimmingNow() || PalmStagger::IsDown(Hero))))
    {
        UE_LOG(LogPalmMelee,Display,TEXT("PALM_BLADE cancelled serial=%u"),BladeSerial);
        return;
    }
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    const FVector Forward = Hero.GetActorForwardVector().GetSafeNormal2D();
    if (!World || Forward.IsNearlyZero()) return;
    const FVector Chest = Hero.GetActorLocation() + FVector(0., 0., Set->ChestHeight);
    FHitResult WalkerHit, ThingHit;
    bool bThing = false;
    float Angle = 0.f, Apart = 0.f;
    APalmPed* Walker = Sweep(Hero, Set->Range, WalkerHit, ThingHit, bThing, Angle, Apart);
    const double Now = World->GetTimeSeconds();
    const float Impact = bBeanStrike ? FPalmBeanGrip::Damage : BladeSerial ? 46.f : Set->Damage;
    if (BladeSerial)
    {
        if (Walker && bThing && ThingHit.Distance<=WalkerHit.Distance) Walker=nullptr;
        UE_LOG(LogPalmMelee,Display,TEXT("PALM_BLADE contact serial=%u hit=%d solid=%d after=%.3f tip=%s"),
            BladeSerial,int32(Walker!=nullptr),int32(bThing),Now-LastSwingAt,*Hero.BladeTip().ToCompactString());
        if (bThing && !Walker)
        {
            if (auto* Pad=FPalmArmory::Find(World); Pad && Pad->BumpPad(Hero,ThingHit,Now))
            {
                ++Props;
                UPalmMeleeJolt::Shake(Hero.GetController(),.23f,.12f,.53f);
                return;
            }
        }
    }
    if (bBeanStrike)
    {
        FPalmArmory* Shop=FPalmArmory::Find(World);
        if (!Shop || Shop->InShowroom(Hero.GetActorLocation())) return;
        UE_LOG(LogPalmMelee,Log,TEXT("PALM_BEAN contact n=%d dt=%.3f reach=%.0f"),
            Swings,Now-LastSwingAt,bThing ? ThingHit.Distance : -1.f);
        if (bThing && (!Walker || ThingHit.Distance<=WalkerHit.Distance))
        {
            Walker=nullptr;
            if (Shop->Exhibit && Shop->Exhibit->Owns(ThingHit.GetComponent()))
            {
                const FTransform Hand=Hero.GetMesh()->GetSocketTransform(TEXT("hand_r"));
                const FVector Wrist=Hand.TransformPosition(FVector(-8.5,2.6,-.3));
                const FVector Axis=Held->TipAxis(Wrist,Forward,Hero.GetActorRightVector());
                const FVector Tip=Wrist+Axis*(FPalmBeanGrip::Links*FPalmBeanGrip::Link);
                const bool Fresh=!Shop->Exhibit->Busy() && !Shop->Exhibit->CanRestore();
                if (Shop->Exhibit->Strike(Hero,Wrist,Tip,Now))
                {
                    ++Props;
                    UPalmMeleeJolt::Shake(Hero.GetController(),Fresh ? .64f : .21f,Fresh ? .19f : .10f,.41f);
                }
                return;
            }
            // The broad phase protects the player from striking through
            // cover. Its 12 cm sweep and the square blocker around the round
            // bag cannot decide a score. Test the wrist-to-tip segment against
            // the current, possibly tilted cylinder before awarding a hit.
            if (const auto* Bag=Shop->Pad.Get(); Bag && ThingHit.GetComponent()==Bag)
            {
                const FTransform Hand=Hero.GetMesh()->GetSocketTransform(TEXT("hand_r"));
                const FVector Wrist=Hand.TransformPosition(FVector(-8.5,2.6,-.3));
                const FVector Axis=Held->TipAxis(Wrist,Forward,Hero.GetActorRightVector());
                const FVector Tip=Wrist+Axis*(FPalmBeanGrip::Links*FPalmBeanGrip::Link);
                const FTransform& Pose=Bag->GetComponentTransform();
                const FVector A=Pose.InverseTransformPosition(Wrist);
                const FVector D=Pose.InverseTransformPosition(Tip)-A;
                double Low=0.,High=1.;
                if (FMath::Abs(D.Z)>1.e-4)
                {
                    const double U=(32.-A.Z)/D.Z,V=(135.-A.Z)/D.Z;
                    Low=FMath::Max(0.,FMath::Min(U,V));
                    High=FMath::Min(1.,FMath::Max(U,V));
                }
                else if (A.Z<32. || A.Z>135.) Low=2.;
                const double Along=Low<=High ? FMath::Clamp(-(A.X*D.X+A.Y*D.Y)/
                    FMath::Max(1.e-6,D.SizeSquared2D()),Low,High) : 0.;
                const double Gap=(A+D*Along).Size2D()-27.2;
                // Only the spread of the stems is outside the centreline.
                bThing=Low<=High && Gap<=2.8;
                UE_LOG(LogPalmMelee,Log,TEXT("PALM_BEAN pad_check n=%d gap=%.2f accepted=%d"),Swings,Gap,int32(bThing));
            }
            if (bThing && Shop->BumpPad(Hero,ThingHit,Now))
            {
                ++Props;
                UPalmMeleeJolt::Shake(Hero.GetController(),.28f,.13f,.6f);
                return;
            }
        }
    }
    if (Walker)
    {

        FCollisionQueryParams Line(SCENE_QUERY_STAT(PalmPunchLine), false, &Hero);
        Line.AddIgnoredActor(Walker);
        FHitResult Wall;
        if (World->LineTraceSingleByChannel(Wall, Chest, Walker->GetActorLocation() + FVector(0., 0., Set->ChestHeight), ECC_Visibility, Line))
        {
            ++Blocked;
            UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE blocked n=%d walker=%s by=%s frame=%llu game_s=%.3f"), Swings, *Walker->GetName(),
                Wall.GetActor() ? *Wall.GetActor()->GetName() : TEXT("?"), (unsigned long long)GFrameCounter, Now);
            Walker = nullptr;
            bThing = true;
            ThingHit = Wall;
        }
    }
    if (Walker)
    {
        ++Hits;
        const FVector Point = WalkerHit.bStartPenetrating ? Walker->GetActorLocation() + FVector(0., 0., Set->ChestHeight) : FVector(WalkerHit.ImpactPoint);
        MeleeSound(this, TEXT("punch_hit"), Point, Set->HitVolume);
        UPalmMeleeJolt::Shake(Hero.GetController(), Set->JoltDegrees, Set->JoltSeconds, Combo % 2 ? -1.f : 1.f);
        const int32 LevelBefore = Hero.GetWantedLevel();
        GMeleePunch.Hero = &Hero;
        GMeleePunch.Direction = Forward;

        const float Applied = UGameplayStatics::ApplyDamage(Walker, Impact, Hero.GetController(), &Hero, nullptr);
        GMeleePunch = FMeleePunchNow();
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE hit n=%d walker=%s roster=%d apart_cm=%.0f off_deg=%.1f applied=%.1f frame=%llu game_s=%.3f after_press_s=%.3f wanted=%d->%d"),
            Swings, *Walker->GetName(), Walker->GetRosterIndex(), Apart, Angle, Applied, (unsigned long long)GFrameCounter, Now, Now - LastSwingAt,
            LevelBefore, Hero.GetWantedLevel());
        return;
    }
    if (bThing && FPalmWorldDamage::TryPointDamage(ThingHit, Forward, Impact, &Hero))
    {
        ++Props;
        MeleeSound(this, TEXT("punch_hit"), ThingHit.ImpactPoint, Set->HitVolume * .8f);
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE prop n=%d thing=%s frame=%llu game_s=%.3f"), Swings,
            ThingHit.GetActor() ? *ThingHit.GetActor()->GetName() : TEXT("?"), (unsigned long long)GFrameCounter, Now);
        return;
    }
    ++Misses;
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE miss n=%d in_the_way=%s frame=%llu game_s=%.3f after_press_s=%.3f"), Swings,
        bThing && ThingHit.GetActor() ? *ThingHit.GetActor()->GetName() : TEXT("nothing"), (unsigned long long)GFrameCounter, Now, Now - LastSwingAt);
}

FString UPalmMeleeWorld::Describe(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMeleeWorld* Fight = World ? World->GetSubsystem<UPalmMeleeWorld>() : nullptr;
    if (!Fight) return FString();
    const bool bHas = Fight->Striker.IsValid() && Fight->StrikerMotion;
    FString Out = FString::Printf(TEXT("melee enabled=%d ragdoll=%d swings=%d contacts=%d hits=%d misses=%d blocked=%d props=%d live=%d combo=%d striking=%d strike_clip_s=%.3f strike_s=%.3f"),
        FPalmMelee::Enabled() ? 1 : 0, GPalmMeleeRagdoll, Fight->Swings, Fight->Contacts, Fight->Hits, Fight->Misses, Fight->Blocked, Fight->Props, GMeleeLive, Fight->Combo,
        bHas && Fight->StrikerMotion->IsStriking() ? 1 : 0, bHas ? Fight->StrikerMotion->StrikeClock() : -1.f, bHas ? Fight->StrikerMotion->StrikeSeconds() : -1.f);
    for (const TWeakPtr<FPalmFightState>& Weak : GMeleeStates)
        if (const TSharedPtr<FPalmFightState> S = Weak.Pin())
            if (const APalmPed* Ped = S->Ped.Get())
                if (Ped->GetWorld() == World)
                {
                    const FVector At = Ped->GetActorLocation();
                    Out += FString::Printf(TEXT("\nwalker name=%s roster=%d mode=%s available=%d taken=%d health=%.0f falls=%d stood=%d at=%.1f,%.1f,%.1f yaw=%.1f speed=%.0f hips=%.1f,%.1f,%.1f lowest_hips_z=%.1f asleep=%d put_back=%d lie_left=%.2f unseen_s=%.2f last_stagger_cm=%.0f capsule=%d"),
                        *Ped->GetName(), Ped->GetRosterIndex(), FightModeName(S->Mode), Ped->IsAvailable() ? 1 : 0, S->Taken, S->Health, S->Falls, S->Stood, At.X, At.Y, At.Z,
                        Ped->GetActorRotation().Yaw, Ped->GetVelocity().Size2D(), S->Body.HipsNow().X, S->Body.HipsNow().Y, S->Body.HipsNow().Z,
                        S->Body.LowestHips(), S->Body.IsAsleep() ? 1 : 0, S->Body.WasPutBack() ? 1 : 0, S->LieLeft, S->Unseen, S->LastStagger,
                        int32(Ped->GetCapsuleComponent()->GetCollisionEnabled()));
                }
    return Out;
}

bool FPalmFightPort::TakeDamage(APalmPed& P, float Damage, const FDamageEvent& Event, AController* Source, AActor* Causer, float& OutApplied)
{
    if (!MeleePortActive()) return false;
    FPalmFightState* Have = P.FightPort.Get();
    if (Have && (Have->Mode == FPalmFightState::EMode::Limp || Have->Mode == FPalmFightState::EMode::Rising))
    {
        OutApplied = 0.f;
        return true;
    }

    if (GMeleePunch.Hero == nullptr || !FPalmMelee::Enabled()) return false;
    OutApplied = 0.f;
    if (Damage <= 0.f || !P.IsAvailable()) return true;
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    const float Applied = P.ACharacter::TakeDamage(Damage, Event, Source, Causer);
    P.Stamina = FMath::Max(0.f, P.Stamina - Applied);
    AGulfCharacter* Hero = P.Player.Get();
    if (Hero && ((Source && Source->IsPlayerController()) || Causer == Hero || (Causer && Causer->GetOwner() == Hero)))
        Hero->ReportCrime(P.IsOfficer() ? 55.f : 32.f);
    PalmAction::Sound(&P, P.Index < 40 ? TEXT("pain_m") : TEXT("pain_f"), .65f);
    OutApplied = Applied;
    FPalmFightState& S = FPalmFightState::Of(P);
    UCharacterMovementComponent* Move = P.GetCharacterMovement();
    UWorld* World = P.GetWorld();
    ++S.Taken;
    S.Health = P.Stamina;
    S.By = GMeleePunch.Hero;
    FVector Away = (P.GetActorLocation() - GMeleePunch.Hero->GetActorLocation()).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away = GMeleePunch.Direction;
    P.ReplyState = APalmPed::EReplyState::None;
    P.bFollowing = false;
    const bool bFinished = !P.IsAvailable();
    const bool bDown = bFinished || (Set->DownUnder > 0.f && P.Stamina < Set->DownUnder);
    if (!bFinished && S.Mode == FPalmFightState::EMode::None && (!bDown || PalmStagger::Falls()))
    {
        // A left and a right in turn, across the face; the one that puts him down comes straight.
        const FVector Side = FVector::CrossProduct(FVector::UpVector, GMeleePunch.Direction) * (S.Taken % 2 ? .7 : -.7), Fist = bDown ? GMeleePunch.Direction : (GMeleePunch.Direction + Side).GetSafeNormal();
        if (PalmStagger::Hit(&P, P.GetActorLocation() + FVector(0., 0., 66.) - Fist * 12., Fist * (bDown ? 270. : 140.), GMeleePunch.Hero, EPalmHurt::Punch))
        {
            P.Alarm(GMeleePunch.Hero->GetActorLocation());
            return true;
        }
    }
    if (bDown && Fall(P, GMeleePunch.Direction * Set->KnockSpeed + FVector(0., 0., Set->KnockUp), GMeleePunch.Direction * Set->KnockChest, GMeleePunch.Hero)) return true;
    if (bFinished)
    {

        if (S.Mode == FPalmFightState::EMode::Stagger) ReleaseWalker(S, *Move);
        SetFightMode(S, FPalmFightState::EMode::None);
        P.Motion.Suspend(P.GetMesh());
        P.Recovery = 25.f; P.Contact = 0.f; P.bChasing = false;
        Move->StopMovementImmediately();
        Move->DisableMovement();
        P.GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        P.Outfit->SetRelativeRotation(FRotator(0, 0, -78.f)); P.Outfit->SetRelativeLocation(FVector(0, 0, 18.f));
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE down walker=%s roster=%d limp=0 health=0 finished=1 frame=%llu game_s=%.3f"),
            *P.GetName(), P.Index, (unsigned long long)GFrameCounter, World->GetTimeSeconds());
        return true;
    }

    S.bFaceHero = FVector::DotProduct(P.GetActorForwardVector(), -Away) > -.2f;
    S.Push = Away;
    S.Total = S.Left = FMath::Max(Set->StaggerSeconds, .05f);
    S.Speed = Set->StaggerSpeed;
    S.StaggerFrom = P.GetActorLocation();
    P.bChasing = false; P.FleeLeft = 0.f; P.Phase = 0.f;
    P.Goal = P.GetActorLocation();
    HoldWalker(S, *Move);
    SetFightMode(S, FPalmFightState::EMode::Stagger);
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE stagger walker=%s roster=%d health=%.0f face_hero=%d frame=%llu game_s=%.3f"),
        *P.GetName(), P.Index, P.Stamina, S.bFaceHero ? 1 : 0, (unsigned long long)GFrameCounter, World->GetTimeSeconds());
    return true;
}

bool FPalmFightPort::Fall(APalmPed& P, const FVector& Thrown, const FVector& Chest, AActor* By)
{
    if (FPalmMelee::RagdollMode() == 0) return false;
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    FPalmFightState& S = FPalmFightState::Of(P);
    if (S.Mode == FPalmFightState::EMode::Stagger) ReleaseWalker(S, *P.GetCharacterMovement());
    if (!S.Body.Begin(P, P.GetVelocity() + Thrown, Chest)) return false;

    S.By = By;
    S.Health = P.Stamina;
    P.Stamina = 0.f;
    P.Recovery = 25.f; P.Contact = 0.f; P.bChasing = false; P.FleeLeft = 0.f;
    SetFightMode(S, FPalmFightState::EMode::Limp);
    S.LieLeft = S.Health <= 0.f ? Set->DownSeconds : Set->LieSeconds;
    S.Unseen = 0.f;
    S.FellHipsZ = float(S.Body.HipsNow().Z);
    S.bThud = false;
    S.Order = ++GMeleeOrder;
    ++S.Falls;

    int32 Limp = 0;
    FPalmFightState* Oldest = nullptr;
    for (const TWeakPtr<FPalmFightState>& Weak : GMeleeStates)
        if (const TSharedPtr<FPalmFightState> Other = Weak.Pin())
            if (Other->Mode == FPalmFightState::EMode::Limp)
            {
                ++Limp;
                if (!Oldest || Other->Order < Oldest->Order) Oldest = Other.Get();
            }
    if (Limp > FMath::Max(1, Set->LimpMost) && Oldest && Oldest != &S) Oldest->LieLeft = 0.f;
    UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE down walker=%s roster=%d by=%s thrown=%.0f limp=1 health=%.0f limp_now=%d frame=%llu game_s=%.3f at=%.1f,%.1f,%.1f hips_z=%.1f"),
        *P.GetName(), P.Index, *GetNameSafe(By), Thrown.Size(), S.Health, Limp, (unsigned long long)GFrameCounter, P.GetWorld()->GetTimeSeconds(),
        P.GetActorLocation().X, P.GetActorLocation().Y, P.GetActorLocation().Z, S.FellHipsZ);
    return true;
}

bool FPalmFightPort::Tick(APalmPed& P, float Dt)
{
    if (!MeleePortActive()) return false;
    FPalmFightState* Have = P.FightPort.Get();
    if (!Have || Have->Mode == FPalmFightState::EMode::None) return false;
    FPalmFightState& S = *Have;
    const UPalmMeleeSettings* Set = GetDefault<UPalmMeleeSettings>();
    UCharacterMovementComponent* Move = P.GetCharacterMovement();
    UWorld* World = P.GetWorld();
    const AActor* By = S.By.Get();

    auto Stands = [&P, &S, By, World]()
    {
        SetFightMode(S, FPalmFightState::EMode::None);
        ++S.Stood;
        const bool bFresh = S.Health <= 0.f;
        if (bFresh) S.Health = 100.f;
        P.Stamina = S.Health;
        P.FleeLeft = 0.f;
        if (bFresh || !By) P.NextStop();
        else P.Alarm(By->GetActorLocation());
        UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE up walker=%s roster=%d health=%.0f fresh=%d frame=%llu game_s=%.3f at=%.1f,%.1f,%.1f"),
            *P.GetName(), P.Index, S.Health, bFresh ? 1 : 0, (unsigned long long)GFrameCounter, World->GetTimeSeconds(),
            P.GetActorLocation().X, P.GetActorLocation().Y, P.GetActorLocation().Z);
    };
    switch (S.Mode)
    {
    case FPalmFightState::EMode::Stagger:
    {
        if (!P.IsAvailable())
        {

            ReleaseWalker(S, *Move);
            SetFightMode(S, FPalmFightState::EMode::None);
            return false;
        }
        S.Left -= Dt;
        const float U = FMath::Clamp(1.f - S.Left / S.Total, 0.f, 1.f);
        const float Speed = S.Speed * (1.f - U * U);
        if (S.bFaceHero && By)
        {
            const FVector Heading = (By->GetActorLocation() - P.GetActorLocation()).GetSafeNormal2D();
            if (!Heading.IsNearlyZero())
                P.SetActorRotation(FRotator(0.f, FMath::FixedTurn(P.GetActorRotation().Yaw, Heading.Rotation().Yaw, Set->StaggerTurn * Dt), 0.f));
        }
        Move->Velocity = FVector(S.Push.X * Speed, S.Push.Y * Speed, Move->Velocity.Z);
        P.Motion.Update(P, Dt);
        if (S.Left <= 0.f)
        {
            ReleaseWalker(S, *Move);
            SetFightMode(S, FPalmFightState::EMode::None);
            S.LastStagger = float(FVector::Dist2D(P.GetActorLocation(), S.StaggerFrom));
            UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE stagger_end walker=%s roster=%d travelled_cm=%.0f frame=%llu game_s=%.3f"),
                *P.GetName(), P.Index, S.LastStagger, (unsigned long long)GFrameCounter, World->GetTimeSeconds());
            P.Alarm(By ? By->GetActorLocation() : P.GetActorLocation() - S.Push * 100.);
        }
        return true;
    }
    case FPalmFightState::EMode::Limp:
    {
        S.Body.Follow(P, Dt, Set->RestCm, Set->RestSeconds, Set->SimSecondsMost);
        if (!S.bThud && S.Body.HipsNow().Z < S.FellHipsZ - 40.f)
        {
            S.bThud = true;
            if (Set->BodyFallVolume > 0.f) PalmAction::Sound(&P, TEXT("body_fall"), Set->BodyFallVolume);
        }
        S.LieLeft -= Dt;
        // Who lives gets up where he lies, seen or not, as soon as he has come to rest.
        if (S.Health > 0.f && PalmStagger::Falls())
        {
            if (S.LieLeft > Set->LieSeconds - 1.2f || (!S.Body.IsAsleep() && S.LieLeft > 0.f)) return true;
            TArray<FTransform> Lay;
            const bool bFaceUp = FPalmRagdoll::Lies(P, Lay);
            const float Limp = S.Body.Seconds(), Lowest = S.Body.LowestHips();
            if (!S.Body.Rise(P, P.Motion, 0.f)) return true;
            Stands();
            const bool bSelf = PalmStagger::GetUp(P, MoveTemp(Lay), bFaceUp, FMath::FRandRange(.9f, 1.08f));
            P.Motion.Update(P, Dt);
            FPalmRagdoll::ShowNow(P);
            UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE gets_up walker=%s roster=%d face_up=%d by_himself=%d limp_s=%.2f lowest_hips_z=%.1f feet_z=%.1f frame=%llu game_s=%.3f"), *P.GetName(), P.Index, bFaceUp ? 1 : 0, bSelf ? 1 : 0,
                Limp, Lowest, P.GetActorLocation().Z - P.GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), (unsigned long long)GFrameCounter, World->GetTimeSeconds());
            return true;
        }
        if (S.LieLeft > 0.f) return true;
        if (Set->RiseUnseenOnly != 0)
        {

            // Who is dead does not get up where he fell: somebody new sets out from his place, and nobody may see that either.
            const FVector Hips = S.Body.HipsNow();
            const bool bDead = S.Health <= 0.f;
            const bool bSeen = FPalmMelee::Seen(P, Hips) || FPalmMelee::Seen(P, Hips + FVector(0., 0., 60.)) || (bDead && FPalmMelee::Seen(P, P.Home));
            S.Unseen = bSeen ? 0.f : S.Unseen + Dt;
            if (S.Unseen < Set->UnseenSeconds) return true;
            if (S.Body.Rise(P, P.Motion, 0.f))
            {
                if (bDead) P.SetActorLocation(P.Home, false, nullptr, ETeleportType::TeleportPhysics);
                UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE stood_unseen walker=%s roster=%d frame=%llu game_s=%.3f yaw=%.1f lowest_hips_z=%.1f put_back=%d limp_s=%.2f"),
                    *P.GetName(), P.Index, (unsigned long long)GFrameCounter, World->GetTimeSeconds(), P.GetActorRotation().Yaw,
                    S.Body.LowestHips(), S.Body.WasPutBack() ? 1 : 0, S.Body.Seconds());
                Stands();
            }
            return true;
        }
        if (S.Body.Rise(P, P.Motion, Set->RiseSeconds))
        {

            SetFightMode(S, FPalmFightState::EMode::Rising);
            S.RiseLeft = Set->RiseSeconds;
            P.Motion.Update(P, Dt);
            FPalmRagdoll::ShowNow(P);
            UE_LOG(LogPalmMelee, Log, TEXT("PALM_MELEE rise walker=%s roster=%d frame=%llu game_s=%.3f yaw=%.1f lowest_hips_z=%.1f put_back=%d limp_s=%.2f"),
                *P.GetName(), P.Index, (unsigned long long)GFrameCounter, World->GetTimeSeconds(), P.GetActorRotation().Yaw,
                S.Body.LowestHips(), S.Body.WasPutBack() ? 1 : 0, S.Body.Seconds());
        }
        return true;
    }
    case FPalmFightState::EMode::Rising:
    {
        S.RiseLeft -= Dt;
        P.Motion.Update(P, Dt);
        if (S.RiseLeft <= 0.f) Stands();
        return true;
    }
    default:
        return false;
    }
}

bool FPalmFightPort::Decide(APalmPed& P, float Step)
{
    if (!MeleePortActive()) return false;
    const FPalmFightState* Have = P.FightPort.Get();
    return Have && Have->Mode != FPalmFightState::EMode::None;
}

bool FPalmFightPort::Taunt(APalmPed& P, AGulfCharacter* Hero)
{

    return false;
}
