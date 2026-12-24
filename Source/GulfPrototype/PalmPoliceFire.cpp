#include "PalmPoliceFire.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmImpactFeedback.h"
#include "PalmPed.h"
#include "PalmPopulation.h"
#include "PalmSound.h"
#include "PalmWeaponFit.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceShoot(TEXT("palm.PoliceShoot"), 1, TEXT("0: the police never shoot, they only run after him (as before)"));

constexpr float Reach = 3500.f;         // they shoot from here on, in centimetres
constexpr float TooClose = 330.f;       // here they reach for him and not for the trigger

// Of an officer and of a SWAT officer. Damage is that of one bullet.
struct FArm { const TCHAR* Gun; const TCHAR* Pose; const TCHAR* Sound; const TCHAR* Shout; float Damage; int32 Burst; float PauseLeast, PauseMost; };
constexpr FArm Arms[] = {
    { TEXT("pistol"), TEXT("Pistol/MF_Pistol_Idle_ADS"), TEXT("pistol_shot"), TEXT("cop_shout"), 6.f, 1, 1.1f, 2.f },
    { TEXT("smg"), TEXT("Rifle/MF_Rifle_Idle_ADS"), TEXT("smg_shot"), TEXT("swat_shout"), 3.f, 3, 1.1f, 1.8f } };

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
    FHitResult Hit;
    const bool bCovered = World->LineTraceSingleByChannel(Hit, From, Chest, ECC_Visibility, Between);
    float Chance = bCovered ? 0.f : FMath::GetMappedRangeValueClamped(FVector2f(800.f, Reach), FVector2f(.55f, .15f), Distance);
    Chance *= FMath::GetMappedRangeValueClamped(FVector2f(150.f, 600.f), FVector2f(1.f, .55f), float(Hero.GetVelocity().Size2D()));
    const bool bHit = FMath::FRand() < Chance;

    FVector Way = (Chest - From).GetSafeNormal();
    if (!bHit && !bCovered)
    {
        // Past him, on one side or over his shoulder.
        const FVector Side = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal() * (FMath::RandBool() ? 1. : -1.);
        const FVector Past = Chest + Side * FMath::FRandRange(45., 120.) + FVector(0., 0., FMath::FRandRange(-35., 70.));
        Way = (Past - From).GetSafeNormal();
        UPalmSound::Play(&Hero, TEXT("bullet_whiz"), Past, .55f);
    }
    PalmAction::Effect(&P, TEXT("Muzzle"), From, Way, .2f);
    UPalmSound::Play(&P, Arm.Sound, From, .55f);
    if (bHit) UGameplayStatics::ApplyDamage(&Hero, Arm.Damage, nullptr, &P, nullptr);
    else if (auto* Feels = World->GetSubsystem<UPalmImpactFeedback>())
    {
        // It ends in a wall, a car or the road, never in one of the people who run about: that would be his doing.
        FCollisionObjectQueryParams Things(ECC_WorldStatic);
        Things.AddObjectTypesToQuery(ECC_WorldDynamic);
        Things.AddObjectTypesToQuery(ECC_Vehicle);
        Things.AddObjectTypesToQuery(ECC_PhysicsBody);
        if (World->LineTraceSingleByObjectType(Hit, From, From + Way * 8000., Things, Between)) Feels->Bullet(From, Way, &Hit, true);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_COPSHOT officer=%d gun=%s dist=%.0f chance=%.2f covered=%d hit=%d health=%.0f t=%.2f"), P.GetRosterIndex(), Arm.Gun,
        Distance, Chance, bCovered ? 1 : 0, bHit ? 1 : 0, Hero.GetHealth(), World->GetTimeSeconds());
}
}

bool FPalmPoliceFire::Decide(APalmPed& P, AGulfCharacter& Hero, bool bOnFoot, float Distance, bool bSees)
{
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
    if (!S.bOut && !Draw(P, S)) return;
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
    if (!S || !S->bOut) return false;
    AGulfCharacter* Hero = S->Hero.Get();
    if (!Hero || Hero->IsDead() || !P.IsAvailable() || !S->Gun.IsValid() || !S->Pose.IsValid()) { Away(P); return false; }
    if (!S->bStands) return false;

    const double Want = (Hero->GetActorLocation() - P.GetActorLocation()).Rotation().Yaw;
    P.SetActorRotation(FRotator(0., FMath::FixedTurn(P.GetActorRotation().Yaw, Want, 300. * Dt), 0.));
    if (P.GetVelocity().SizeSquared2D() > FMath::Square(60.)) { S->Raised = 0.f; return false; }      // he still slows down
    P.Motion.EquipmentPose(P.GetMesh(), S->Pose.Get(), false, 1.f);
    S->Raised += Dt;
    if (S->bHolds) return true;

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
    if (UStaticMeshComponent* Gun = P.Fire->Gun.Get()) Gun->SetVisibility(false);
    P.Fire->bOut = P.Fire->bStands = false;
}
