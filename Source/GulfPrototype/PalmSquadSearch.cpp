// The police have lost him: each takes a place near by of his own, goes there with his gun up and looks round, and sees only what is before him.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadSearch(TEXT("palm.Squad.Search"), 1, TEXT("0: police who have lost him all stand round the place where he was last seen, and they and their cars notice him at once on every side (as before)"));

constexpr double Seeing = 3500.;        // while they search, ahead of them
constexpr double Hearing = 600.;        // and on every side
constexpr float Doubt = .55f;           // seconds until he is sure that it is him
constexpr int32 MostPlaces = 12;

FVector Turned(const FVector& Way, double Degrees) { return Way.RotateAngleAxis(Degrees, FVector::UpVector); }

#if !UE_BUILD_SHIPPING
FAutoConsoleCommandWithWorldAndArgs CmdSquadLose(TEXT("palm.Squad.Lose"), TEXT("palm.Squad.Lose S: for S seconds none of the police notices him, to have a look at how they search"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (UPalmSquad* const Squad = World ? World->GetSubsystem<UPalmSquad>() : nullptr) Squad->Lose(Args.Num() > 0 ? FCString::Atof(*Args[0]) : 12.f);
    }));
#endif
}

void UPalmSquad::Lose(float Seconds)
{
    BlindUntil = GetWorld()->GetTimeSeconds() + Seconds;
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD blind for=%.1f men=%d t=%.2f"), Seconds, Men.Num(), GetWorld()->GetTimeSeconds());
}

bool UPalmSquad::IsBlind() const { return BlindUntil > 0. && GetWorld()->GetTimeSeconds() < BlindUntil; }

bool UPalmSquad::SearchOn() { return IsOn() && CVarSquadSearch.GetValueOnGameThread() != 0; }

// Whether somebody could notice him from there at all. How he goes, and the night, count too.
bool UPalmSquad::InView(const FVector& From, const FVector& Ahead, const AGulfCharacter& Hero, const FVector& Target, double Wide)
{
    const FVector To = (Target - From).GetSafeNormal2D();
    const double Away = FVector::Dist2D(From, Target);
    const bool bOnFoot = Hero.IsPlayerControlled(), bLow = bOnFoot && Hero.IsCrouched();
    // Whoever asks looks about twice in a second and does not remember what he saw: so it is chance how long it takes.
    if (UPalmSquad* const Squad = SightOn() ? Of(Hero.GetWorld()) : nullptr) return FMath::FRand() < 1.3f * Squad->Catches(From, Ahead, Hero, Target, Wide, false);
    if (Away < Hearing * (bLow ? .45 : bOnFoot && Hero.GetVelocity().SizeSquared2D() < FMath::Square(200.) ? .7 : 1.)) return true;
    return Away < Seeing * (bLow ? .5 : 1.) * (bOnFoot && PalmCity::IsNight(&Hero) ? .75 : 1.) && (To | Ahead.GetSafeNormal2D()) > FMath::Cos(FMath::DegreesToRadians(Wide));
}

bool UPalmSquad::MayNotice(APalmPed& Man, AGulfCharacter& Hero, const FVector& Target)
{
    if (IsBlind()) return false;
    if (SightOn()) return Gaze(Man, Hero, Target);
    return !SearchOn() || !Hero.IsSearching() || InView(Man.GetActorLocation(), Man.GetActorForwardVector(), Hero, Target, 60.);
}

// He has just seen somebody. True: it is him.
bool UPalmSquad::Notices(APalmPed& Man, const AGulfCharacter& Hero, const FVector& Target, float Step)
{
    if (!SearchOn() || !Hero.IsSearching() || !Hero.IsPlayerControlled() || SightOn()) return true;
    FMan* const M = Find(Man);
    if (!M) return true;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - M->NoticedAt > 1.) M->Noticed = 0.f;
    M->NoticedAt = Now;
    M->Noticed += Step;
    if (M->Noticed >= Doubt)
    {
        M->Noticed = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD found by=%d dist=%.0f after=%.1f t=%.2f"), Man.GetRosterIndex(), FVector::Dist2D(Man.GetActorLocation(), Target), Now - SearchedAt, Now);
        return true;
    }
    M->Glimpse = Target;                    // he stops and looks there
    M->GlimpseUntil = Now + .8;
    return false;
}

void UPalmSquad::BeginSearch(const AGulfCharacter& Hero, double Now)
{
    Places.Reset();
    SearchedAt = Now;
    Rings = 0;
    const FVector Lost = Hero.GetLastKnownPosition();
    const auto Add = [this](const FVector& At, bool bCar)
    {
        if (Places.Num() >= MostPlaces) return;
        for (const FPlace& P : Places) if (FVector::DistSquared2D(P.At, At) < FMath::Square(450.)) return;
        FPlace& New = Places.AddDefaulted_GetRef();
        New.At = At;
        New.bCar = bCar;
    };
    Add(Lost, false);
    const FVector Went = GoesTo.IsNearlyZero() ? Axis * -1. : GoesTo;       // on the way he had, or away from them
    Add(Lost + Went * 900., false);
    // Behind the cars that stand there: on the side one does not see from where he was.
    int32 Behind = 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Behind >= 4 || Car->IsHidden() || Car->IsInTraffic() || Car->GetVehicleKind() != EPalmVehicleKind::Car || Car->GetSpeedKmh() > 3.6f) continue;
        const FVector To = Car->GetActorLocation() - Lost;
        if (To.SizeSquared2D() > FMath::Square(2200.) || To.SizeSquared2D() < FMath::Square(250.) || FMath::Abs(To.Z) > 250.) continue;
        const UBoxComponent* const Box = Cast<UBoxComponent>(Car->GetRootComponent());
        const FVector F = Car->GetActorForwardVector().GetSafeNormal2D(), S(-F.Y, F.X, 0.), Half = Box ? Box->GetUnscaledBoxExtent() : Car->GetHullExtentOld();
        const double Side = (To | S) > 0. ? 1. : -1.;
        Add(Car->GetActorLocation() + S * Side * (Half.Y + 110.), true);
        ++Behind;
    }
    Add(Lost + Turned(Went, 45.) * 1200., false);
    Add(Lost + Turned(Went, -45.) * 1200., false);
    Add(Lost + Went * 1800., false);
    Add(Lost + Turned(Went, 110.) * 1100., false);
    Add(Lost + Turned(Went, -110.) * 1100., false);
    for (FMan& M : Men) { M.Place = INDEX_NONE; M.Noticed = 0.f; }
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD search lost=(%.0f,%.0f) went=%.0f places=%d behind_cars=%d men=%d t=%.2f"), Lost.X, Lost.Y, Went.Rotation().Yaw, Places.Num(), Behind, Men.Num(), Now);
}

// One place in each frame: from where he was one must be able to walk there, else it ends before the wall.
void UPalmSquad::CheckPlaces()
{
    for (FPlace& P : Places)
    {
        if (P.bChecked) continue;
        P.bChecked = true;
        ++Sweeps;
        UWorld* const World = GetWorld();
        const double Ground = PalmAction::Floor(World, Him, 0.f).Z;
        const FVector Up(0., 0., 97.), From(Him.X, Him.Y, Ground);
        FVector To(P.At.X, P.At.Y, Ground);
        const double Long = FVector::Dist2D(From, To);
        FHitResult Hit;
        if (Long > 60. && World->SweepSingleByObjectType(Hit, From + Up, To + Up, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmSquadSearch), false)))
        {
            const double Goes = Hit.Distance - 70.;
            if (Goes < 400.) { P.bDone = true; return; }
            To = From + (To - From) * (Goes / Long);
        }
        P.At = PalmAction::Floor(World, To, 92.f);
        for (const FPlace& Other : Places) if (&Other != &P && Other.bChecked && !Other.bDone && FVector::DistSquared2D(Other.At, P.At) < FMath::Square(300.)) P.bDone = true;
        if (Long > 60. && (FMath::Abs(P.At.Z - 92. - Ground) > 120. || PalmSquadCover::IsCar(*World, P.At))) P.bDone = true;
        return;
    }
}

int32 UPalmSquad::PickPlace(const FMan& M) const
{
    const FVector Here = M.Ped->GetActorLocation();
    int32 Best = INDEX_NONE;
    double Least = MAX_dbl;
    for (int32 I = 0; I < Places.Num(); ++I)
    {
        const FPlace& P = Places[I];
        if (!P.bChecked || P.bDone) continue;
        bool bFree = true;
        for (const FMan& Other : Men)
            if (&Other != &M && Other.Duty == EPalmDuty::Search && Places.IsValidIndex(Other.Place) && (Other.Place == I || FVector::DistSquared2D(Places[Other.Place].At, P.At) < FMath::Square(500.))) { bFree = false; break; }
        const double Cost = FVector::Dist2D(Here, P.At) + .4 * FVector::Dist2D(Him, P.At);
        if (bFree && Cost < Least) { Least = Cost; Best = I; }
    }
    return Best;
}

void UPalmSquad::Search(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation();
    M.bAsks = false;
    M.Cover = FPalmCover();
    if (M.Duty != EPalmDuty::Search) { M.Place = INDEX_NONE; M.bVia = false; Set(M, EPalmDuty::Search, Now); }
    if (Places.IsEmpty()) BeginSearch(Hero, Now);

    const auto LooksRound = [&](double Wide)
    {
        FVector Out = (Here - Him).GetSafeNormal2D();
        if (Out.IsNearlyZero() || FVector::DistSquared2D(Here, Him) < FMath::Square(150.)) Out = Turned(Axis, M.Bearing);
        M.LooksAt = Here + Turned(Out, Wide * FMath::Sin((Now - M.WentAt) * 1.7 + (P.GetRosterIndex() % 2 ? 0. : PI))) * 600.;
    };
    if (Now < M.GlimpseUntil)               // somebody is there
    {
        M.LooksAt = M.Glimpse;
        M.WentAt = Now;
        Halt(M);
        Tell(M, Hero, FPalmPoliceOrder::Aim);
        return;
    }
    if (!Places.IsValidIndex(M.Place) || Places[M.Place].bDone)
    {
        M.bThere = M.bVia = false;
        M.Place = PickPlace(M);
        if (M.Place != INDEX_NONE)
        {
            M.WentAt = Now;
            M.WentFrom = Here;
            M.Spot = Places[M.Place].At;
            FHitResult Hit;
            ++Sweeps;
            const FVector Up(0., 0., 5.);
            M.bVia = FVector::DistSquared2D(Here, Him) > FMath::Square(300.) && GetWorld()->SweepSingleByObjectType(Hit, Here + Up, FVector(M.Spot.X, M.Spot.Y, Here.Z) + Up, FQuat::Identity,
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmSquadSearchWay), false, &P));
            if (Places[M.Place].bCar) Talk.Say(P, Hero, EPalmLine::Search);
        }
        else
        {
            bool bBusy = false;
            for (const FPlace& Each : Places) bBusy |= !Each.bChecked;
            for (const FMan& Other : Men) bBusy |= &Other != &M && Other.Duty == EPalmDuty::Search && Places.IsValidIndex(Other.Place);
            if (!bBusy && Rings < 3)
            {
                // Nothing near by: a wider round, more on the side to which he went.
                ++Rings;
                Places.Reset();
                const double Turn = FMath::FRandRange(0., 60.);
                for (int32 I = 0; I < 6; ++I)
                {
                    FPlace& New = Places.AddDefaulted_GetRef();
                    New.At = Him + Turned(Axis, Turn + 60. * I) * (1300. + 700. * Rings) + GoesTo * 500.;
                }
            }
            LooksRound(70.);
            Halt(M);
            Tell(M, Hero, FPalmPoliceOrder::Aim);
            return;
        }
    }

    const FVector Where = M.bVia ? Him : M.Spot;
    const double Left = FVector::Dist2D(Here, Where);
    if (M.bVia && Left < 180.) M.bVia = false;
    if (!M.bThere && !M.bVia && FVector::DistSquared2D(Here, M.Spot) < FMath::Square(95.))
    {
        M.bThere = true;
        M.WentAt = Now;
        M.Until = Now + FMath::FRandRange(1.8, 3.);
    }
    if (M.bThere)
    {
        LooksRound(55.);
        Halt(M);
        Tell(M, Hero, FPalmPoliceOrder::Aim);
        if (Now < M.Until) return;
        Places[M.Place].bDone = true;
        M.Place = INDEX_NONE;
        if (FMath::FRand() < .5f) Talk.Say(P, Hero, EPalmLine::Nothing);
        return;
    }
    if (FVector::DistSquared2D(Here, M.WentFrom) > FMath::Square(20.)) { M.WentFrom = Here; M.WentAt = Now; }
    else if (Now - M.WentAt > 1.2) { Places[M.Place].bDone = true; return; }        // no way on: something else, then
    const bool bRuns = FVector::DistSquared2D(Here, Him) > FMath::Square(2600.) && Left > 1200.;
    Go(M, Where, 45.f, bRuns ? RunsAt(P) : FMath::Min(185.f, .8f * RunsAt(P)), Now);
    const FVector Way = (P.Goal - Here).GetSafeNormal2D();
    M.LooksAt = Here + Turned(Way.IsNearlyZero() ? P.GetActorForwardVector() : Way, 24. * FMath::Sin(Now * 1.6 + P.GetRosterIndex())) * 600.;
    Tell(M, Hero, bRuns ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
}

// Nobody is wanted. A crash, a blast or somebody who falls: the two nearest officers go to have a look.
void UPalmSquad::ListenIdly(double Now)
{
    if (Now < LookedAt && LookedAt < Now + 2.) return;
    LookedAt = Now + .5;
    for (int32 I = Lookers.Num() - 1; I >= 0; --I) if (!Lookers[I].Ped.IsValid() || !Lookers[I].Ped->IsAvailable() || Now - Lookers[I].Since > 40.) Lookers.RemoveAt(I);
    FVector Where = FVector::ZeroVector;
    bool bNews = false;
    PalmCity::Since(GetWorld(), Heard, [&](const FPalmEvent& E)
    {
        if (E.Kind != EPalmEvent::Crash && E.Kind != EPalmEvent::Blast && E.Kind != EPalmEvent::Down && E.Kind != EPalmEvent::Collapse) return;
        Where = E.Where;
        bNews = true;
    });
    // Whoever is after the player, or soon will be, does not go to look at old noises; nor afterwards.
    const APalmController* const PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    if (const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr; Hero && Hero->GetWantedLevel() > 0) { Lookers.Reset(); return; }
    if (!bNews || !SearchOn()) return;
    for (int32 Pass = 0; Pass < 2 && Lookers.Num() < 2; ++Pass)
    {
        APalmPed* Best = nullptr;
        double Least = FMath::Square(6000.);
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            APalmPed* const P = Cast<APalmPed>(Each.Get());
            if (!P || P->GetRole() != EPalmRole::Officer || !P->IsAvailable() || P->IsHidden() || P->bAsked || P->bTaken || Rests.ContainsByPredicate([P](const FRest& R) { return R.Ped.Get() == P; }) || Lookers.ContainsByPredicate([P](const FLook& L) { return L.Ped.Get() == P; })) continue;
            const double Away = FVector::DistSquared2D(P->GetActorLocation(), Where);
            if (Away < Least && FMath::Abs(P->GetActorLocation().Z - Where.Z) < 900.) { Least = Away; Best = P; }
        }
        if (!Best) return;
        FLook& L = Lookers.AddDefaulted_GetRef();
        L.Ped = Best;
        L.Where = Where;
        const FVector Out = (Best->GetActorLocation() - Where).GetSafeNormal2D();
        L.Spot = Where + Turned(Out.IsNearlyZero() ? FVector::ForwardVector : Out, Lookers.Num() > 1 ? 40. : 0.) * 700.;
        L.Since = Now;
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD curious man=%d where=(%.0f,%.0f) dist=%.0f t=%.2f"), Best->GetRosterIndex(), Where.X, Where.Y, FMath::Sqrt(Least), Now);
    }
}

bool UPalmSquad::Curious(APalmPed& Man)
{
    if (Resting(Man, GetWorld()->GetTimeSeconds())) return true;
    const int32 I = Lookers.IndexOfByPredicate([&Man](const FLook& L) { return L.Ped.Get() == &Man; });
    if (I == INDEX_NONE) return false;
    FLook& L = Lookers[I];
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Here = Man.GetActorLocation();
    const bool bStuck = Now - L.Since > 1.5 && FVector::DistSquared2D(Here, Man.LastPosition) < FMath::Square(15.);
    if (L.There < 0. && (bStuck || Now - L.Since > 25. || FVector::DistSquared2D(Here, L.Spot) < FMath::Square(120.) || FVector::DistSquared2D(Here, L.Where) < FMath::Square(600.)))
    {
        L.There = Now;
        if (AGulfCharacter* const Hero = Man.Player.Get()) Talk.Say(Man, *Hero, EPalmLine::WhatWasThat);
    }
    if (L.There < 0.)
    {
        Man.Phase = 0.f;
        Man.Goal = L.Spot;
        Man.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(320.f, .75f * RunsAt(Man));
        return true;
    }
    if (Now - L.There > 6.)
    {
        Lookers.RemoveAt(I);
        Man.NextStop();                     // back to his beat
        return true;
    }
    Man.Phase = 1.f;
    Man.Goal = Here;
    Man.Faces = L.Where;
    Man.FacesFor = .8f;
    return true;
}
