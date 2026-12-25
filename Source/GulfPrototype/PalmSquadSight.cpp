// What one of the police sees of him and how long it takes until he is sure that it is him; and how the others hear of it.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadSight(TEXT("palm.Squad.Sight"), 1, TEXT("0: one look at the middle of him is enough, and what one of the police has seen all of them know at once (as before). 1: how much of him shows, how far off he is, the dark, the rain, a crowd round him and another car all count, it takes its time, and the others have to be told"));

constexpr double EyeFar = 4300., EyeClose = 700.;    // somebody they do not expect there; so near he fills the eye
constexpr float EyeSure = .42f;            // seconds until one is sure of him, if he stands before one in broad daylight
constexpr float EyeFades = .2f;            // of it goes in each second without him
constexpr float EyeShadow = .3f;           // from here on somebody is there, only who?
constexpr double EyeUnheard = 1.e9;

// How dark it is about him. Whoever drives has his lamps on.
double EyeDark(const UObject* Context, bool bOnFoot) { return PalmCity::Dark(Context) * (bOnFoot ? 1. : .35); }
// From how far off one could just notice him.
double EyeReach(const UObject* Context, double Dark, bool bLow) { return EyeFar * FMath::Lerp(1., .62, Dark) * (1. - .3 * PalmCity::Now(Context).Rain) * (bLow ? .62 : 1.); }

// How much of him one can see from there, 0 to 1: his head, his chest, his legs. A car hides what is below its windows and dims the rest; people hide a part.
float ShownFrom(const UWorld& World, const FVector& Eye, const APalmPed& Man, const AGulfCharacter& Hero, const APawn& Pawn, const AActor* Past, bool bFar)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadEyes), false, &Man);
    Query.AddIgnoredActor(&Hero);
    Query.AddIgnoredActor(&Pawn);
    if (Past) Query.AddIgnoredActor(Past);
    const bool bOnFoot = &Pawn == &Hero;
    const double Half = bOnFoot ? Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.;
    const FVector At = Pawn.GetActorLocation();
    const double Floor = Man.GetActorLocation().Z - Man.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    struct FPart { double Up; float Share; double Aside; };
    // One shoulder and the other leg: three looks right above one another all end at the same lamp post.
    const double Aside = bOnFoot && FPalmBelief::On() ? 24. : 0.;
    const FVector Beside = FVector(Eye.Y - At.Y, At.X - Eye.X, 0.).GetSafeNormal();
    const FPart His[3] = {{bOnFoot ? Half - 14. : 95., .45f, 0.}, {bOnFoot ? .3 * Half : 40., .35f, Aside}, {-.45 * Half, .2f, -Aside}};
    float Shown = 0.f;
    for (int32 I = 0; I < (!bOnFoot || bFar ? 2 : 3); ++I)
    {
        const FVector To = At + Beside * His[I].Aside + FVector(0., 0., His[I].Up);
        const float Share = !bOnFoot ? .5f : bFar ? .5f : His[I].Share;
        FHitResult Hit;
        if (!World.LineTraceSingleByChannel(Hit, Eye, To, ECC_Visibility, Query)) { Shown += Share; continue; }
        AActor* const What = Hit.GetActor();
        if (Cast<ACharacter>(What)) { Shown += .5f * Share; continue; }
        const double Up = Hit.ImpactPoint.Z - Floor;
        if (!Cast<APalmVehicle>(What) || Up < 92. || Up > 160.) continue;
        FCollisionQueryParams Beyond = Query;
        Beyond.AddIgnoredActor(What);
        if (!World.LineTraceSingleByChannel(Hit, Eye, To, ECC_Visibility, Beyond)) Shown += .45f * Share;
    }
    return Shown;
}
}

bool UPalmSquad::SightOn() { return SearchOn() && CVarSquadSight.GetValueOnGameThread() != 0; }

int32 UPalmSquad::EyeOf(const APalmPed& Man)
{
    const int32 Has = Eyes.IndexOfByPredicate([&Man](const FEye& E) { return E.Ped.Get() == &Man; });
    if (Has != INDEX_NONE) return Has;
    Eyes.RemoveAllSwap([](const FEye& E) { return !E.Ped.IsValid(); });
    FEye& New = Eyes.AddDefaulted_GetRef();
    New.Ped = const_cast<APalmPed*>(&Man);
    New.KnowsAt = bWasLost ? EyeUnheard : 0.;              // who is called now hears over the radio where he is, unless nobody knows
    return Eyes.Num() - 1;
}

bool UPalmSquad::Knows(const APalmPed& Man, double Now) const
{
    const FEye* const E = Eyes.FindByPredicate([&Man](const FEye& Each) { return Each.Ped.Get() == &Man; });
    return !E || Now >= E->KnowsAt;
}

bool UPalmSquad::Lacks(const FMan& M, const AGulfCharacter& Hero, double Now) const
{
    return !M.bSees && (Hero.IsSearching() || (SightOn() && HuntOn() && !Knows(*M.Ped, Now)));
}

// He sees him, though perhaps no more than his head.
bool UPalmSquad::Spots(const APalmPed& Man, double Now) const
{
    const FEye* const E = Eyes.FindByPredicate([&Man](const FEye& Each) { return Each.Ped.Get() == &Man; });
    return E && E->bSpots && Now - E->At < .01;
}

// One of them has found him and calls the others, or, without From, a car has and says so over the radio. Whoever stands farther off needs longer.
void UPalmSquad::Word(const APalmPed* From, double Now)
{
    for (FEye& E : Eyes)
    {
        const APalmPed* const P = E.Ped.Get();
        if (!P || P == From || E.KnowsAt < EyeUnheard) continue;
        E.KnowsAt = Now + (From ? FMath::Min(.4 + FVector::Dist2D(From->GetActorLocation(), P->GetActorLocation()) / 2400., 1.9) : 1.1) + FMath::FRandRange(0., .6);
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD word from=%d to=%d after=%.2f t=%.2f"), From ? From->GetRosterIndex() : -1, P->GetRosterIndex(), E.KnowsAt - Now, Now);
    }
}

// Every frame, also while none of them is on foot: whether they have him or have lost him, and in which car they know him.
void UPalmSquad::Watch(double Now)
{
    const APalmController* const PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Hero || !Pawn || Hero->GetWantedLevel() <= 0 || Hero->IsDead())
    {
        if (bWasLost && Hero && !Hero->IsDead() && RestOn()) BeginRest(Now);
        if (!Eyes.IsEmpty()) Eyes.Reset();
        KnownIn = nullptr;
        KnownAt = FVector::ZeroVector;
        bWasLost = false;
        if (Rests.IsEmpty()) Map.Reset();
        return;
    }
    while (!Rests.IsEmpty()) EndRest(Rests.Num() - 1);          // he is wanted again
    if (const FVector Last = Hero->GetLastKnownPosition(); !Last.Equals(KnownAt, .1)) { KnownAt = Last; KnownIn = Pawn; }
    const bool bLost = Hero->IsSearching();
    if (bLost == bWasLost) return;
    bWasLost = bLost;
    if (bLost) LostAt = Now;
    if (bLost && SearchedAt < Now - .5) Map.Reset();            // it was for the last time
    if (!SightOn()) return;
    if (bLost) { for (FEye& E : Eyes) { E.KnowsAt = EyeUnheard; E.Aware = 0.f; E.bSpots = false; } return; }
    // Whoever has found him has called the others already, but not those who have joined them in the meantime. If it was none of them, it comes over the radio.
    const FEye* const By = Eyes.FindByPredicate([Now](const FEye& E) { return Now - E.SawAt < .5; });
    Word(By ? By->Ped.Get() : nullptr, Now);
}

// Half of what his head does: the eyes are there first, and nobody turns them as far as his neck.
FVector UPalmSquad::EyesOf(const APalmPed& Man) { return Man.GetActorForwardVector().RotateAngleAxis(.6 * FPalmPoliceFire::HeadTurn(Man), FVector::UpVector); }

// From how far off one who has him right before him would know him within little more than a second, as he goes now: the same reckoning as below, the other way round.
double UPalmSquad::KnownFrom(const AGulfCharacter& Hero) const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    const bool bOnFoot = Pawn == &Hero, bLow = bOnFoot && Hero.IsCrouched();
    if (!SightOn()) return 3500. * (bLow ? .5 : 1.) * (bOnFoot && PalmCity::IsNight(this) ? .75 : 1.);
    if (!bOnFoot && KnownIn.Get() != Pawn) return 400.;
    const double Speed = Pawn ? Pawn->GetVelocity().Size2D() : 0., Far = EyeReach(this, EyeDark(this, bOnFoot), bLow);
    const double Easy = !bOnFoot ? 1. : (Speed < 40. ? .75 : Speed > 420. ? 1.6 : 1.) * (bCrowd ? .35 : 1.), Needs = EyeSure / 1.3;
    return Easy <= Needs ? EyeClose * Easy / Needs : EyeClose + (Far - EyeClose) * (1. - FMath::Pow(Needs / Easy, 2. / 3.));
}

// How easily he catches the eye from there, 0 to 1, if nothing stands in between. Ahead: which way that one looks, Wide degrees to each side.
float UPalmSquad::Catches(const FVector& From, const FVector& Ahead, const AGulfCharacter& Hero, const FVector& Target, double Wide, bool bKnows)
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return 0.f;
    const FPalmCityState& City = PalmCity::Now(this);
    const bool bOnFoot = Pawn == &Hero, bLow = bOnFoot && Hero.IsCrouched();
    const FVector To = Target - From;
    const double Away = To.Size2D(), Speed = Pawn->GetVelocity().Size2D();
    const double Turn = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(To.GetSafeNormal2D() | Ahead.GetSafeNormal2D(), -1., 1.)));
    double Dark = EyeDark(this, bOnFoot);
    if (Turn < 22. && Away < 1500. && TorchOn()) Dark *= .4;       // he stands in the light of the lamp
    const double Far = bKnows ? 4900. : EyeReach(this, Dark, bLow);
    if (Away >= Far) return 0.f;
    float Out = Away <= EyeClose ? 1.f : float(FMath::Pow(1. - (Away - EyeClose) / (Far - EyeClose), 1.5));
    if (bKnows) return FMath::Max(Out, .5f);            // he looks for him just there

    const bool bBeside = Away < (bLow ? 160. : 330.);   // so near one feels him behind one's back
    if (Turn > Wide && !bBeside) Out *= Turn < 1.7 * Wide && Away < 1200. && Speed > 150. ? .15f : 0.f;      // from the corner of the eye only what moves
    else if (!bBeside) Out *= float(FMath::Lerp(1., .4, FMath::Clamp((Turn - .5 * Wide) / (.5 * Wide), 0., 1.)));
    if (bOnFoot)
    {
        Out *= Speed < 40. ? .75f : Speed > 420. ? 1.6f : 1.f;
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now >= CrowdAt || Now < CrowdAt - 2.)
        {
            CrowdAt = Now + .5;
            int32 By = 0;
            if (!bLow && Speed < 260. && Hero.GetEquippedSlot() == 0 && !Hero.IsGrenadeInHand())
                for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
                    if (const APalmPed* const P = Cast<APalmPed>(Each.Get()); P && !P->IsOfficer() && P->IsAvailable() && !P->IsHidden() && FVector::DistSquared(P->GetActorLocation(), Target) < FMath::Square(450.) && P->GetVelocity().Size2D() < 260.) ++By;
            if (bCrowd != (By >= 3)) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD crowd=%d people=%d t=%.2f"), By >= 3 ? 1 : 0, By, Now);
            bCrowd = By >= 3;
        }
        if (bCrowd && Away > 350.) Out *= Away < 1000. ? .35f : 0.f;       // one of many: from afar nobody picks him out
    }
    else if (KnownIn.Get() != Pawn) Out *= .3f * float(FMath::Clamp((600. - Away) / 350., 0., 1.));      // nobody has seen him get into this one: one has to look in at its window
    // The smoke of what has just gone off.
    const double Now = GetWorld()->GetTimeSeconds();
    if (Out > .01f)
        for (const FPalmEvent& E : City.Events)
            if (E.Serial > 0 && E.Kind == EPalmEvent::Blast && Now - E.At < 6. && FMath::PointDistToSegment(E.Where, From, Target) < 420.) { Out *= .4f; break; }
    return Out;
}

// A look of one of them, about three in a second. True: he sees him and knows that it is him.
bool UPalmSquad::Gaze(APalmPed& Man, AGulfCharacter& Hero, const FVector& Target)
{
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn) return false;
    const double Now = World->GetTimeSeconds();
    FEye& E = Eyes[EyeOf(Man)];
    const float Step = float(FMath::Clamp(Now - E.At, .05, .6));
    E.At = Now;
    E.bSpots = false;
    const bool bKnows = !Hero.IsSearching() && Now >= E.KnowsAt, bOnFoot = Pawn == &Hero;
    const FVector Here = Man.GetActorLocation(), Eye = Here + FVector(0., 0., Man.IsCrouched() ? 30. : 62.);
    const double Away = FVector::Dist2D(Here, Target);
    const float Easy = Catches(Here, EyesOf(Man), Hero, Target, 60., bKnows);
    const float Shown = Easy > .01f ? ShownFrom(*World, Eye, Man, Hero, *Pawn, CoverOf(Man), Away > 3000.) : 0.f;
    const float Was = E.Aware;
    const bool bSteps = bOnFoot && !bKnows && !Hero.IsCrouched() && Hero.GetVelocity().Size2D() > 380. && Away < 1000. && FMath::Abs(Here.Z - Target.Z) < 300.;
    if (Shown * Easy > .004f) E.Aware += Step / EyeSure * Shown * Easy * (bKnows ? 4.f : 1.f);
    else if (bSteps) E.Aware = FMath::Max(E.Aware, FMath::Min(E.Aware + .8f * Step, .6f));       // somebody runs there: he turns round, no more
    else E.Aware -= EyeFades * Step;
    E.Aware = FMath::Clamp(E.Aware, 0.f, 1.f);

    FMan* const M = Find(Man);
    if (Shown > 0.f && E.Aware >= 1.f)
    {
        E.SawAt = Now;
        E.KnowsAt = 0.;
        E.bSpots = true;
        if (M) { M->GlimpseUntil = 0.; M->bSuspects = false; }
        if (!bKnows)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD found by=%d dist=%.0f shown=%.2f easy=%.2f crowd=%d after=%.1f t=%.2f"), Man.GetRosterIndex(), Away, Shown, Easy, bCrowd ? 1 : 0, Now - SearchedAt, Now);
            if (Hero.IsSearching()) { Talk.Say(Man, Hero, EPalmLine::There); Word(&Man, Now); }
        }
        Hero.WitnessedByPolice();                       // also when only his head shows: what follows in his own thoughts looks for the middle of him
        return true;
    }
    if (!bKnows && M && E.Aware >= EyeShadow && (Shown > 0.f || bSteps))
    {
        if (Was < EyeShadow) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD doubts man=%d dist=%.0f shown=%.2f easy=%.2f steps=%d t=%.2f"), Man.GetRosterIndex(), Away, Shown, Easy, bSteps ? 1 : 0, Now);
        M->Glimpse = Target;                            // he stops and looks there
        M->GlimpseUntil = Now + .9;
        M->bSuspects = true;
        if (E.Aware > .45f && Now >= E.CallsAt && Talk.Say(Man, Hero, EPalmLine::Huh)) E.CallsAt = Now + 8.;
    }
    return false;
}
