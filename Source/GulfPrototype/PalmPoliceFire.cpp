#include "PalmPoliceFire.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmCrashFx.h"
#include "PalmAction.h"
#include "PalmImpactFeedback.h"
#include "PalmPed.h"
#include "PalmPopulation.h"
#include "PalmSound.h"
#include "PalmSquad.h"
#include "PalmWeaponFit.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceShoot(TEXT("palm.PoliceShoot"), 1, TEXT("0: the police never shoot, they only run after him (as before)"));

#if !UE_BUILD_SHIPPING
TAutoConsoleVariable<int32> CVarHarmless(TEXT("palm.Squad.Harmless"), 0, TEXT("For a look at the police: 1 = their bullets do him no harm"));
#endif

constexpr float ReloadSeconds = 1.8f;
constexpr float Reach = 3500.f;         // they shoot from here on, in centimetres
constexpr float TooClose = 330.f;       // here they reach for him and not for the trigger

// Of an officer and of a SWAT officer. Damage is that of one bullet.
struct FArm { const TCHAR* Gun; const TCHAR* Pose; const TCHAR* Sound; const TCHAR* Shout; float Damage; int32 Burst; float PauseLeast, PauseMost; int32 Rounds; const TCHAR* Family; const TCHAR* Reload; };
constexpr FArm Arms[] = {
    { TEXT("pistol"), TEXT("Pistol/MF_Pistol_Idle_ADS"), TEXT("pistol_shot"), TEXT("cop_shout"), 6.f, 1, 1.1f, 2.f, 8, TEXT("Pistol"), TEXT("Pistol/MM_Pistol_Reload") },
    { TEXT("smg"), TEXT("Rifle/MF_Rifle_Idle_ADS"), TEXT("smg_shot"), TEXT("swat_shout"), 3.f, 3, 1.1f, 1.8f, 24, TEXT("Rifle"), TEXT("Rifle/MM_Rifle_Reload") } };

const FArm& ArmOf(const APalmPed& P) { return Arms[P.GetRole() == EPalmRole::Swat ? 1 : 0]; }
}

struct FPalmPoliceFireState
{
    TWeakObjectPtr<UStaticMeshComponent> Gun;
    TWeakObjectPtr<UAnimSequence> Pose;             // PalmPreload keeps it for as long as the level lasts
    TWeakObjectPtr<AGulfCharacter> Hero;
    FVector Muzzle = FVector::ZeroVector;           // in the gun's own space
    double TurnAt = 0.;                             // he stands until then, or runs until then
    double Next = 0.;                               // the next shot
    double SawAt = 0.;
    float Raised = 0.f;                             // for so long he has been standing with the gun up
    int32 Left = 0;                                 // of this burst
    bool bOut = false, bStands = false;
    bool bHolds = false;                            // he aims and does not fire

    // What the squad says, for as long as it does.
    FPalmPoliceOrder Told;
    bool bTold = false, bSees = false;
    int32 Rounds = 0;
    double ReloadEnds = 0.;
    double StowAt = 0.;                             // then the gun goes into its holster; 0: nobody has said so
    bool bHip = false;                              // his hand is there
    FVector LooksAt = FVector::ZeroVector;
    double LooksUntil = 0.;
    float HeadYaw = 0.f, HeadPitch = 0.f;
    bool bBodyLast = false;                         // his body is posed after he has turned his head
    TWeakObjectPtr<UAnimSequence> Goes[8], Loads;   // the walk and the jog with a raised gun: ahead, right, left, back. PalmPreload and UPalmSquad keep them
};

namespace
{
bool Draw(APalmPed& P, FPalmPoliceFireState& S)
{
    const FArm& Arm = ArmOf(P);
    UStaticMeshComponent* Gun = S.Gun.Get();
    if (!Gun)
    {
        Gun = NewObject<UStaticMeshComponent>(&P, NAME_None, RF_Transient);
        Gun->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Gun->SetGenerateOverlapEvents(false);
        Gun->SetCanEverAffectNavigation(false);
        Gun->SetCullDistance(9000.f);
        Gun->SetupAttachment(P.GetMesh());
        Gun->RegisterComponent();
        S.Gun = Gun;
    }
    const FString Pose = FString(TEXT("/Game/Characters/Mannequins/Anims/")) + Arm.Pose;
    S.Pose = LoadObject<UAnimSequence>(nullptr, *(Pose + TEXT(".") + FPaths::GetCleanFilename(Pose)));
    if (!S.Pose.IsValid() || !FPalmWeaponFit::InHand(*Gun, *P.GetMesh(), Arm.Gun, S.Muzzle)) return false;
    Gun->SetVisibility(true);
    return true;
}

void Shoot(APalmPed& P, FPalmPoliceFireState& S, AGulfCharacter& Hero)
{
    UWorld* World = P.GetWorld();
    const FArm& Arm = ArmOf(P);
    const FVector From = S.Gun->GetComponentTransform().TransformPosition(S.Muzzle), Chest = Hero.GetActorLocation() + FVector(0., 0., 30.);
    const float Distance = float(FVector::Dist(From, Chest));

    FCollisionQueryParams Between(SCENE_QUERY_STAT(PalmPoliceFireBetween), false, &P);
    Between.AddIgnoredActor(&Hero);
    // A peek is permission to try a shot, never to fire through that car.
    // The lean, the target and the door may have moved since the order.
    FHitResult Hit;
    const FVector Shoulder = P.GetActorLocation() + FVector(0., 0., 44.);
    const bool bPinned = World->LineTraceSingleByChannel(Hit, Shoulder, From, ECC_Visibility, Between);
    const bool bCovered = bPinned || World->LineTraceSingleByChannel(Hit, From, Chest, ECC_Visibility, Between);
    float Chance = bCovered ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(800.f, Reach), FVector2f(.55f, .15f), Distance);
    Chance *= FMath::GetMappedRangeValueClamped(FVector2f(150.f, 600.f), FVector2f(1.f, .55f), float(Hero.GetVelocity().Size2D()));
    if (S.bTold) Chance *= S.Told.Chance;
    const bool bHit = FMath::FRand() < Chance;
    FPalmBelief::Note(*World, TEXT("shot"), P.GetRosterIndex());

    FVector Way = (Chest - From).GetSafeNormal();
    FVector Stop = bCovered ? FVector(Hit.ImpactPoint) : Chest;
    bool bImpact = bCovered;
    if (!bHit && !bCovered)
    {
        // Past him, on one side or over his shoulder.
        const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal() * (FMath::RandBool() ? 1. : -1.);
        const FVector Past = Chest + Side * FMath::FRandRange(45., 120.) + FVector(0., 0., FMath::FRandRange(-35., 70.));
        Way = (Past - From).GetSafeNormal();
        Stop = From + Way * 8000.;
        bImpact = World->LineTraceSingleByChannel(Hit, From, Stop, ECC_Visibility, Between);
        if (bImpact) Stop = Hit.ImpactPoint;
        if (!bImpact || Hit.Distance > FVector::Dist(From, Past) - 45.)
        {
            UPalmSound::Play(&Hero, TEXT("bullet_whiz"), Past, .55f);
            Hero.NoticeRound(From, false);
        }
    }
    if (!bPinned)
    {
        PalmAction::Effect(&P, TEXT("Muzzle"), From, Way, .2f);
        if (auto* FX = UPalmCrashFx::In(&P))
            FX->Round(P, From, Stop, Arm.Burst > 1 ? 2 : 0, Arm.Burst == 1 || S.Rounds % 2 == 0);
    }
    UPalmSound::Play(&P, Arm.Sound, From, .55f);
    bool bHurts = true;
#if !UE_BUILD_SHIPPING
    bHurts = CVarHarmless.GetValueOnGameThread() == 0;
#endif
    if (bHit)
    {
        if (bHurts)
        {
            Hero.NoticeRound(From, true);
            UGameplayStatics::ApplyDamage(&Hero, Arm.Damage, nullptr, &P, nullptr);
        }
    }
    else if (bImpact && !Cast<ACharacter>(Hit.GetActor()))
    {
        if (auto* Feels = World->GetSubsystem<UPalmImpactFeedback>())
        {
            const FVector Start = bPinned ? Shoulder : From;
            Feels->Bullet(Start, (Stop - Start).GetSafeNormal(), &Hit, true);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_COPSHOT officer=%d gun=%s dist=%.0f chance=%.2f covered=%d hit=%d health=%.0f t=%.2f"), P.GetRosterIndex(), Arm.Gun,
        Distance, Chance, bCovered ? 1 : 0, bHit ? 1 : 0, Hero.GetHealth(), World->GetTimeSeconds());
}

UAnimSequence* Moves(const APalmPed& P, FPalmPoliceFireState& S, bool bJog, int32 Way)
{
    TWeakObjectPtr<UAnimSequence>& Clip = S.Goes[(bJog ? 4 : 0) + Way];
    if (!Clip.IsValid())
    {
        constexpr const TCHAR* Ways[] = { TEXT("Fwd"), TEXT("Right"), TEXT("Left"), TEXT("Bwd") };
        const TCHAR* const Kind = ArmOf(P).Family;
        const TCHAR* const Gait = bJog ? TEXT("Jog") : TEXT("Walk");
        const FString Name = FString::Printf(TEXT("MF_%s_%s_%s"), Kind, Gait, Ways[Way]);
        Clip = LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("/Game/Characters/Mannequins/Anims/%s/%s/%s.%s"), Kind, Gait, *Name, *Name));
    }
    return Clip.Get();
}

UPalmMotionAnimInstance* BodyOf(const APalmPed& P) { return Cast<UPalmMotionAnimInstance>(P.GetMesh()->GetAnimInstance()); }

void Hide(FPalmPoliceFireState& S)
{
    if (UStaticMeshComponent* Gun = S.Gun.Get()) Gun->SetVisibility(false);
    S.bOut = S.bStands = S.bTold = false;
    S.ReloadEnds = 0.;
}

void Hip(APalmPed& P, FPalmPoliceFireState& S, bool bHand)
{
    if (S.bHip == bHand) return;
    S.bHip = bHand;
    if (UPalmMotionAnimInstance* const Its = BodyOf(P)) Its->Pose.Kind = bHand ? EPalmPose::OneHip : EPalmPose::None;
}

// His hand goes to his hip and comes back empty.
void Stow(APalmPed& P, FPalmPoliceFireState& S)
{
    if (S.StowAt <= 0.) return;
    const double Now = P.GetWorld()->GetTimeSeconds();
    const bool bHolster = P.GetRole() != EPalmRole::Swat, bUp = P.IsAvailable();
    if (S.bOut && (!bUp || (bHolster ? Now >= S.StowAt : !P.WasRecentlyRendered(1.f)))) Hide(S);
    Hip(P, S, bHolster && bUp && Now > S.StowAt - .42 && Now < S.StowAt + .12);
    if (!S.bOut && !S.bHip) S.StowAt = 0.;
}

// The head goes there first, and back when nobody says so any more.
void TurnHead(APalmPed& P, FPalmPoliceFireState& S, float Dt)
{
    const bool bLooks = P.IsAvailable() && P.GetWorld()->GetTimeSeconds() < S.LooksUntil;
    if (!bLooks && S.HeadYaw == 0.f && S.HeadPitch == 0.f) return;
    float Yaw = 0.f, Pitch = 0.f;
    if (bLooks)
    {
        const FRotator Way = (S.LooksAt - P.GetActorLocation() - FVector(0., 0., P.IsCrouched() ? 30. : 62.)).Rotation();
        Yaw = float(FMath::FindDeltaAngleDegrees(P.GetActorRotation().Yaw, Way.Yaw));
        Yaw = FMath::Abs(Yaw) > 130.f ? 0.f : FMath::Clamp(Yaw, -68.f, 68.f);      // nobody has eyes in the back of his head
        Pitch = float(FMath::Clamp(Way.Pitch, -38., 25.));
    }
    S.HeadYaw = FMath::FInterpTo(S.HeadYaw, Yaw, Dt, 6.f);
    S.HeadPitch = FMath::FInterpTo(S.HeadPitch, Pitch, Dt, 6.f);
    if (!bLooks && FMath::Abs(S.HeadYaw) + FMath::Abs(S.HeadPitch) < 1.f) S.HeadYaw = S.HeadPitch = 0.f;
    if (UPalmMotionAnimInstance* const Its = BodyOf(P)) { Its->HeadYaw = S.HeadYaw; Its->HeadPitch = S.HeadPitch; }
}
}

// A frame of an officer whom the squad has told what to do. True: this is his pose.
bool FPalmPoliceFire::Hold(APalmPed& P, FPalmPoliceFireState& S, AGulfCharacter& Hero, float Dt)
{
    const double Now = P.GetWorld()->GetTimeSeconds();
    const FArm& Arm = ArmOf(P);
    const FVector Here = P.GetActorLocation(), At = S.bSees ? Hero.GetActorLocation() : S.Told.At;
    const FVector Goes = P.GetVelocity();
    const float Speed = float(Goes.Size2D());
    if (S.Told.Pose == FPalmPoliceOrder::Run) { S.Raised = 0.f; return false; }

    const double Want = (At - Here).Rotation().Yaw;
    P.SetActorRotation(FRotator(0., FMath::FixedTurn(P.GetActorRotation().Yaw, Want, 300. * Dt), 0.));
    if (S.Told.Pose == FPalmPoliceOrder::Duck || P.IsCrouched()) { S.Raised = 0.f; return false; }     // as he himself crouches with a gun in his hand
    if (S.ReloadEnds > 0. && Speed < 18.f)
    {
        S.Raised = 0.f;
        if (!S.Loads.IsValid())
        {
            const FString Clip = FString(TEXT("/Game/Characters/Mannequins/Anims/")) + Arm.Reload;
            S.Loads = LoadObject<UAnimSequence>(nullptr, *(Clip + TEXT(".") + FPaths::GetCleanFilename(Clip)));
        }
        if (UAnimSequence* const Clip = S.Loads.Get()) { P.Motion.EquipmentPose(P.GetMesh(), Clip, false, Clip->GetPlayLength() / ReloadSeconds * .98f); return true; }
    }
    UAnimSequence* Pose = S.Pose.Get();
    float Rate = 1.f;
    if (Speed >= 18.f)
    {
        const FVector Local = P.GetActorRotation().UnrotateVector(Goes);
        const bool bJog = Speed >= 240.f;
        const int32 Way = FMath::Abs(Local.Y) > FMath::Abs(Local.X) ? (Local.Y > 0. ? 1 : 2) : Local.X >= 0. ? 0 : 3;
        Pose = Moves(P, S, bJog, Way);
        Rate = FMath::Clamp(Speed / (bJog ? 370.f : 155.f), .1f, 2.f);
    }
    if (!Pose) return false;
    P.Motion.EquipmentPose(P.GetMesh(), Pose, Speed >= 18.f, Rate);
    S.Raised += Dt;

    // On the move only the SWAT men shoot, and badly.
    const bool bGoes = Speed > 60.f;
    if (!S.Told.bFire || !S.bSees || S.Rounds <= 0 || S.ReloadEnds > 0. || Now < S.Next || S.Raised < .4f || (bGoes && P.GetRole() != EPalmRole::Swat)
        || FMath::Abs(FMath::FindDeltaAngleDegrees(P.GetActorRotation().Yaw, Want)) > 7.) return true;
    Shoot(P, S, Hero);
    --S.Rounds;
    if (--S.Left > 0) S.Next = Now + .1;
    else { S.Left = Arm.Burst; S.Next = Now + FMath::FRandRange(Arm.PauseLeast, Arm.PauseMost); }
    return true;
}

bool FPalmPoliceFire::Order(APalmPed& P, AGulfCharacter& Hero, const FPalmPoliceOrder& What, bool bSees)
{
    if (!HaveGuns(Hero))
    {
        if (UPalmSquad::RestOn()) PutAway(P, FMath::FRandRange(.5f, 1.8f));      // the stars go down while they search: no need for it any more
        Away(P);
        return false;
    }
    if (!P.Fire) P.Fire = MakeShared<FPalmPoliceFireState>();
    FPalmPoliceFireState& S = *P.Fire;
    const double Now = P.GetWorld()->GetTimeSeconds();
    S.Hero = &Hero;
    S.bSees = bSees;
    S.StowAt = 0.;
    Hip(P, S, false);
    if (bSees) S.SawAt = Now;
    if (!S.bOut)
    {
        if (!Draw(P, S)) return false;
        S.bOut = true;
        S.Raised = 0.f;
        S.Next = FMath::Max(S.Next, Now + FMath::FRandRange(.8, 1.3));
        S.Left = ArmOf(P).Burst;
        S.Rounds = ArmOf(P).Rounds;
        S.ReloadEnds = 0.;
    }
    if (!S.bTold || S.Told.Pose != What.Pose) { S.Next = FMath::Max(S.Next, Now + FMath::FRandRange(.5, .8)); S.Left = ArmOf(P).Burst; }
    S.Told = What;
    S.bTold = true;
    S.bStands = S.bHolds = false;
    S.TurnAt = 0.;
    return true;
}

bool FPalmPoliceFire::HaveGuns(const AGulfCharacter& Hero) { return CVarPoliceShoot.GetValueOnGameThread() != 0 && Hero.GetWantedLevel() >= 2; }
int32 FPalmPoliceFire::Rounds(const APalmPed& P) { return P.Fire && P.Fire->bOut ? P.Fire->Rounds : ArmOf(P).Rounds; }
bool FPalmPoliceFire::Muzzle(const APalmPed& P, FVector& At)
{
    const UStaticMeshComponent* const Gun = P.Fire && P.Fire->bOut ? P.Fire->Gun.Get() : nullptr;
    if (!Gun || !Gun->IsVisible()) return false;
    At = Gun->GetComponentTransform().TransformPosition(P.Fire->Muzzle);
    return true;
}
bool FPalmPoliceFire::IsReloading(const APalmPed& P) { return P.Fire && P.Fire->ReloadEnds > 0.; }
void FPalmPoliceFire::Refill(APalmPed& P) { if (P.Fire) { P.Fire->Rounds = ArmOf(P).Rounds; P.Fire->ReloadEnds = 0.; } }

void FPalmPoliceFire::Reload(APalmPed& P)
{
    if (!P.Fire || !P.Fire->bOut || P.Fire->ReloadEnds > 0.) return;
    P.Fire->ReloadEnds = P.GetWorld()->GetTimeSeconds() + ReloadSeconds;
    P.Fire->Left = ArmOf(P).Burst;
    PalmAction::Sound(&P, P.GetRole() == EPalmRole::Swat ? TEXT("smg_reload") : TEXT("pistol_reload"), .55f);
    PalmAction::Sound(&P, TEXT("mag_drop"), .3f);
}

bool FPalmPoliceFire::Decide(APalmPed& P, AGulfCharacter& Hero, bool bOnFoot, float Distance, bool bSees)
{
    if (P.Fire) P.Fire->bTold = false;
    if (CVarPoliceShoot.GetValueOnGameThread() == 0 || Hero.GetWantedLevel() < 2 || !bOnFoot) { Away(P); return false; }
    const double Now = P.GetWorld()->GetTimeSeconds();
    if (!bSees || Distance > Reach || Distance < TooClose)
    {
        if (!P.Fire) return false;
        P.Fire->bStands = false;                    // after him, the gun in his hand
        P.Fire->TurnAt = 0.;
        if (bSees) P.Fire->SawAt = Now;
        else if (Now > P.Fire->SawAt + 5.) Away(P);
        return false;
    }
    if (!P.Fire) P.Fire = MakeShared<FPalmPoliceFireState>();
    FPalmPoliceFireState& S = *P.Fire;
    S.Hero = &Hero;
    S.SawAt = Now;
    S.StowAt = 0.;
    Hip(P, S, false);
    S.bHolds = false;
    const bool bFirst = !S.bOut;
    if (bFirst)
    {
        if (!Draw(P, S)) return false;
        S.bOut = true;
        S.TurnAt = 0.;
        if (auto* People = APalmPopulation::Find(P.GetWorld()); People && People->MayShout()) PalmAction::Sound(&P, ArmOf(P).Shout, .6f);
    }
    if (Now >= S.TurnAt)
    {
        S.bStands = !S.bStands || Distance < 900.f;         // near enough: he stays where he is
        S.TurnAt = Now + (S.bStands ? FMath::FRandRange(2.8, 4.4) : FMath::FRandRange(1.2, 2.2));
        if (S.bStands)
        {
            S.Next = FMath::Max(S.Next, Now + (bFirst ? FMath::FRandRange(.8, 1.3) : FMath::FRandRange(.5, .9)));
            S.Left = ArmOf(P).Burst;
        }
        S.Raised = 0.f;
    }
    return S.bStands;
}

void FPalmPoliceFire::Cover(APalmPed& P, AGulfCharacter& Hero, bool bRaised)
{
    if (CVarPoliceShoot.GetValueOnGameThread() == 0 || Hero.GetWantedLevel() < 2) return Away(P);
    if (!P.Fire) P.Fire = MakeShared<FPalmPoliceFireState>();
    FPalmPoliceFireState& S = *P.Fire;
    S.bTold = false;
    if (!S.bOut && !Draw(P, S)) return;
    S.StowAt = 0.;
    Hip(P, S, false);
    S.Hero = &Hero;
    S.SawAt = P.GetWorld()->GetTimeSeconds();
    S.TurnAt = 0.;                                  // once he is on foot they think anew
    S.Next = FMath::Max(S.Next, S.SawAt + 2.);      // and give him the time to stand still or to run
    S.bOut = S.bHolds = true;
    S.bStands = bRaised;
}

bool FPalmPoliceFire::Tick(APalmPed& P, float Dt)
{
    FPalmPoliceFireState* S = P.Fire.Get();
    if (!S) return false;
    TurnHead(P, *S, Dt);
    Stow(P, *S);
    // Said anew in every frame: a blow that makes him stagger keeps this value and puts it back when he may have to turn with his feet again.
    P.GetCharacterMovement()->bOrientRotationToMovement = !(S->bOut && S->bTold && S->Told.Pose != FPalmPoliceOrder::Run);
    if (!S->bOut || S->StowAt > 0.) return false;
    AGulfCharacter* Hero = S->Hero.Get();
    if (!Hero || Hero->IsDead() || !P.IsAvailable() || !S->Gun.IsValid() || !S->Pose.IsValid()) { Away(P); return false; }
    if (S->ReloadEnds > 0. && P.GetWorld()->GetTimeSeconds() >= S->ReloadEnds) Refill(P);
    if (S->bTold) return Hold(P, *S, *Hero, Dt);
    if (!S->bStands) return false;

    // Towards where they think he is; and nobody shoots at a wall because he is behind it.
    const FPalmBelief* const Known = FPalmBelief::On() ? &FPalmBelief::Of(*P.GetWorld()) : nullptr;
    const bool bLost = Known && Known->Lost();
    const double Want = ((Known && Known->How != FPalmBelief::EHow::Nobody ? Known->At : Hero->GetActorLocation()) - P.GetActorLocation()).Rotation().Yaw;
    P.SetActorRotation(FRotator(0., FMath::FixedTurn(P.GetActorRotation().Yaw, Want, 300. * Dt), 0.));
    if (P.GetVelocity().SizeSquared2D() > FMath::Square(60.)) { S->Raised = 0.f; return false; }      // he still slows down
    P.Motion.EquipmentPose(P.GetMesh(), S->Pose.Get(), false, 1.f);
    S->Raised += Dt;
    if (S->bHolds || bLost) return true;

    const double Now = P.GetWorld()->GetTimeSeconds();
    if (Now < S->Next || S->Raised < .4f || FMath::Abs(FMath::FindDeltaAngleDegrees(P.GetActorRotation().Yaw, Want)) > 7.) return true;
    Shoot(P, *S, *Hero);
    const FArm& Arm = ArmOf(P);
    if (--S->Left > 0) S->Next = Now + .1;
    else { S->Left = Arm.Burst; S->Next = Now + FMath::FRandRange(Arm.PauseLeast, Arm.PauseMost); }
    return true;
}

void FPalmPoliceFire::Away(APalmPed& P)
{
    if (!P.Fire || !P.Fire->bOut) return;
    if (P.Fire->StowAt > 0. && P.IsAvailable()) return;         // he sees to it himself
    Hide(*P.Fire);
}

void FPalmPoliceFire::PutAway(APalmPed& P, float After)
{
    if (!P.Fire || !P.Fire->bOut || P.Fire->StowAt > 0.) return;
    FPalmPoliceFireState& S = *P.Fire;
    S.StowAt = P.GetWorld()->GetTimeSeconds() + FMath::Max(After, .45f);
    S.bTold = S.bStands = S.bHolds = false;
    S.ReloadEnds = 0.;
}

void FPalmPoliceFire::Glance(APalmPed& P, const FVector& At, float Seconds)
{
    if (!P.Fire) P.Fire = MakeShared<FPalmPoliceFireState>();
    FPalmPoliceFireState& S = *P.Fire;
    // At the end of each frame UPalmReact turns the heads of all who stand near by. Were he posed before his own turn, one would see that head and never his.
    if (!S.bBodyLast) { S.bBodyLast = true; P.GetMesh()->AddTickPrerequisiteActor(&P); }
    S.LooksAt = At;
    S.LooksUntil = P.GetWorld()->GetTimeSeconds() + Seconds;
}
float FPalmPoliceFire::HeadTurn(const APalmPed& P) { return P.Fire ? P.Fire->HeadYaw : 0.f; }
float FPalmPoliceFire::HeadTilt(const APalmPed& P) { return P.Fire ? P.Fire->HeadPitch : 0.f; }
