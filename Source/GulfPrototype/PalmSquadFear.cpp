// What frightens the police: a grenade among them, a bullet close by, a blow, and somebody with a gun an arm's length away.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"

#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadFear(TEXT("palm.Squad.Fear"), 1, TEXT("0: neither grenades nor bullets impress the police (as before)"));

constexpr double Danger = 750.;         // so near to where a grenade comes down they run
constexpr double TooNear = 330., FarEnough = 520.;
}

bool UPalmSquad::FearOn() { return IsOn() && CVarSquadFear.GetValueOnGameThread() != 0; }

// Down for a moment, wherever he is.
void UPalmSquad::Shy(FMan& M, double Seconds, double Now)
{
    if (!FearOn() || M.Duty == EPalmDuty::Flee || M.Duty == EPalmDuty::Arrest || Now < M.ShyNext) return;
    M.ShyUntil = Now + Seconds;
    M.ShyNext = Now + Seconds + 2.2;            // or somebody with a fast gun would never let him up again
    M.bMayFire = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD shy man=%d for=%.1f duty=%d t=%.2f"), M.Ped->GetRosterIndex(), Seconds, int32(M.Duty), Now);
}

void UPalmSquad::Hurt(APalmPed& Man)
{
    if (FMan* const M = Find(Man)) Shy(*M, FMath::FRandRange(1., 1.5), GetWorld()->GetTimeSeconds());
}

// Ten times a second: what has just happened, and where the grenades are by now.
void UPalmSquad::Listen(AGulfCharacter& Hero, double Now)
{
    bool bShot = false, bLoud = false;
    FVector Loud = FVector::ZeroVector;
    PalmCity::Since(GetWorld(), Heard, [&](const FPalmEvent& E)
    {
        if (const APalmPed* const Whose = Cast<APalmPed>(E.Who.Get()); E.Kind != EPalmEvent::Thrown && E.Kind != EPalmEvent::Lightning && !(Whose && Whose->IsOfficer())) { bLoud = true; Loud = E.Where; }
        if (E.Kind == EPalmEvent::Shot && E.Who.Get() == &Hero) bShot = true;
        else if (E.Kind == EPalmEvent::Thrown && E.Who.IsValid() && Grenades.Num() < 4) Grenades.Add({ E.Who, E.Who->GetActorLocation(), Now, 0 });
        else if (E.Kind == EPalmEvent::Blast)
            for (FMan& M : Men) if (FVector::DistSquared2D(M.Ped->GetActorLocation(), E.Where) < FMath::Square(1100.)) { M.ShyNext = 0.; Shy(M, FMath::FRandRange(.8, 1.4), Now); }
    });
    if (bLoud && HuntOn() && Hero.IsSearching()) Noise(Loud, Now);
    if (!FearOn()) { Grenades.Reset(); return; }

    if (bShot && bGuns)
        if (const APlayerController* const PC = Cast<APlayerController>(Hero.GetController()))
        {
            FVector From;
            FRotator Look;
            PC->GetPlayerViewPoint(From, Look);
            const FVector Way = Look.Vector();
            for (FMan& M : Men)
            {
                const FVector To = M.Ped->GetActorLocation() + FVector(0., 0., 30.) - From;
                const double Along = To | Way;
                if (Now - M.SawAt < 1. && Along > 300. && Along < 4500. && (To - Way * Along).SizeSquared() < FMath::Square(150.)) Shy(M, FMath::FRandRange(.9, 1.5), Now);
            }
        }

    for (int32 I = Grenades.Num() - 1; I >= 0; --I)
    {
        FGrenade& G = Grenades[I];
        const AActor* const Flies = G.Who.Get();
        if (!Flies || Flies->IsActorBeingDestroyed() || Flies->IsHidden() || Now - G.Since > 4.) { Grenades.RemoveAt(I); continue; }
        const FVector At = Flies->GetActorLocation(), Goes = Flies->GetVelocity();
        if (Now - G.Since < .1) continue;
        const FVector Lands = At + FVector(Goes.X, Goes.Y, 0.) * (Goes.SizeSquared2D() > FMath::Square(500.) ? .55 : .25);
        for (FMan& M : Men)
        {
            APalmPed& P = *M.Ped;
            const FVector Here = P.GetActorLocation();
            if (M.Duty == EPalmDuty::Flee || M.FleesAt > Now || (G.Told & (1u << (P.GetRosterIndex() & 31))) || FVector::DistSquared2D(Here, Lands) > Danger * Danger || FMath::Abs(Here.Z - At.Z) > 500.) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadGrenade), false, &P);
            Query.AddIgnoredActor(Flies);
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByObjectType(Hit, Here + FVector(0., 0., 46.), At + FVector(0., 0., 20.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) continue;      // he does not see it
            G.Told |= 1u << (P.GetRosterIndex() & 31);
            M.FleesFrom = Lands;
            M.FleesAt = Now + FMath::FRandRange(.25, .45);
            Talk.Say(P, Hero, EPalmLine::Grenade);
        }
    }
}

// True: he is busy with his fear.
bool UPalmSquad::Fears(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    if (!FearOn())
    {
        M.ShyUntil = M.FleesAt = 0.;
        M.bBacks = false;
        if (M.bShy && M.Duty != EPalmDuty::Duck) P.UnCrouch();
        M.bShy = false;
        if (M.Duty == EPalmDuty::Flee) Stand(M, .2, Now);       // and up, if he was down already
        return false;
    }
    const FVector Here = P.GetActorLocation();

    if (M.FleesAt > 0. && Now >= M.FleesAt && M.Duty != EPalmDuty::Flee)
    {
        // Away from it; round the corner of a wall if one is in the way.
        FVector Out = (Here - M.FleesFrom).GetSafeNormal2D();
        if (Out.IsNearlyZero() || FVector::DistSquared2D(Here, M.FleesFrom) < 900.) Out = (Here - Him).GetSafeNormal2D();
        if (Out.IsNearlyZero()) Out = P.GetActorForwardVector() * -1.;
        double Most = -1.;
        FVector Best = Out;
        for (const double Turn : { 0., 45., -45., 85., -85. })
        {
            const FVector Way = Out.RotateAngleAxis(Turn, FVector::UpVector);
            FHitResult Hit;
            ++Sweeps;
            const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, Here + FVector(0., 0., 5.), Here + FVector(0., 0., 5.) + Way * 850., FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
                FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmSquadFlee), false, &P));
            const double Free = (bHit ? double(Hit.Distance) : 850.) - FMath::Abs(Turn) * 2.;
            if (Free > Most) { Most = Free; Best = Way; }
            if (!bHit) break;
        }
        M.bAsks = false;
        M.Cover = FPalmCover();
        M.ShyUntil = 0.;
        M.bBacks = false;
        M.Spot = Here + Best * FMath::Max(100., FMath::Min(850., Most - 40.));
        M.Until = Now + 2.;
        M.FleesAt = 0.;
        Set(M, EPalmDuty::Flee, Now);
    }
    if (M.Duty == EPalmDuty::Flee)
    {
        if (Now < M.Until && FVector::DistSquared2D(Here, M.Spot) > FMath::Square(80.))
        {
            Go(M, M.Spot, 60.f, RunsAt(P) * 1.1f, Now);
            P.GetCharacterMovement()->MaxWalkSpeed = RunsAt(P) * 1.1f;          // he does not slow down before he is there
            Tell(M, Hero, FPalmPoliceOrder::Run);
            return true;
        }
        if (Now < M.Until)          // far enough: down, till it has gone off
        {
            Halt(M);
            P.Crouch();
            Tell(M, Hero, FPalmPoliceOrder::Duck);
            return true;
        }
        P.UnCrouch();
        M.AskAt = 0.;
        Stand(M, .4, Now);
        return false;
    }

    if (Now < M.ShyUntil)
    {
        // Behind his car he goes down anyway; whoever runs keeps running.
        if (M.Duty == EPalmDuty::Peek && M.Cover.Behind.IsValid()) { M.ShyUntil = 0.; M.Until = M.ShyNext - 1.; Set(M, EPalmDuty::Duck, Now); return false; }
        if (M.Duty == EPalmDuty::Hold && bGuns)
        {
            Halt(M);
            P.Crouch();
            M.bShy = true;
            Tell(M, Hero, FPalmPoliceOrder::Duck);
            return true;
        }
    }
    if (M.bShy)
    {
        M.bShy = false;
        if (M.Duty != EPalmDuty::Duck) P.UnCrouch();
    }

    // Too near, and armed: a few steps back, the gun on him.
    const double Away = FVector::Dist2D(Here, Hero.GetActorLocation());
    const bool bArmed = Hero.GetEquippedSlot() > 0 && Hero.IsPlayerControlled();
    if (!bGuns || bGivesUp || !bArmed || !M.bSees || (M.Duty != EPalmDuty::Hold && M.Duty != EPalmDuty::Run && M.Duty != EPalmDuty::None)) { M.bBacks = false; return false; }
    if (!M.bBacks && Away < TooNear) { M.bBacks = true; Talk.Say(P, Hero, EPalmLine::Back); }
    if (M.bBacks && Away > FarEnough) { M.bBacks = false; if (M.Duty == EPalmDuty::Hold) { M.Spot = Here; M.HimAt = Him; } }
    if (!M.bBacks) return false;
    const FVector Out = (Here - Hero.GetActorLocation()).GetSafeNormal2D();
    P.Phase = 0.f;
    P.StopsAt = 34.f;
    P.Goal = Here + (Out.IsNearlyZero() ? P.GetActorForwardVector() * -1. : Out) * 260.;
    P.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(200.f, .5f * RunsAt(P));
    Tell(M, Hero, FPalmPoliceOrder::Walk);
    return true;
}
