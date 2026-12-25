#include "PalmFear.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmCrowd.h"
#include "PalmLife.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMapBeachWk.h"
#include "PalmPed.h"
#include "PalmReact.h"
#include "PalmRoster.h"
#include "PalmStagger.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarFear(TEXT("palm.Fear"), 1, TEXT("1 = a bang frightens people one after the other and each in his own way: they flinch, run along the pavement, crouch, hide behind something or in a house, freeze, telephone, ")
    TEXT("and come back when it is quiet. 0 = whoever is near it runs at once and straight away from it, as before."));
TAutoConsoleVariable<int32> CVarFearCatch(TEXT("palm.Fear.Catch"), 1, TEXT("With palm.Fear: 1 = who sees others run is afraid as well, up to three times on from the first. 0 = only who has heard the bang himself."));
TAutoConsoleVariable<int32> CVarFearCars(TEXT("palm.Fear.Cars"), 1, TEXT("With palm.Fear: 1 = a car that drives where only people walk frightens everybody round it: who is before it or close beside it runs, from his table too, ")
    TEXT("the others look what it is and want to be gone, and nobody sits down beside it. 0 = only who stands in its very way jumps aside."));
TAutoConsoleVariable<int32> CVarFearOwn(TEXT("palm.Fear.Own"), 1, TEXT("With palm.Fear: 1 = some look round first, some run at once, who is close throws himself down; they hide behind whatever really stands between them and it, ")
    TEXT("dare to come out one after the other, help up who still lies there and walk back to where they were. 0 = all flinch first and end up somewhere else, as before."));

constexpr double FearBeat = .1;         // ten times a second for each of them
constexpr double FearReach = 8000.;     // so far a shot is minded; a blast half as far again
constexpr double FearHip = 94.;         // the middle of somebody who stands, above the floor
constexpr float FearJump = 495.f;       // nobody runs as fast as that but who jumps out of the way of a car: UPalmReact gives him 500
constexpr int32 FearRays = 12;          // in one frame, for all of them
constexpr int32 FearLines = 90;         // of the log, for one incident

FVector FearAside(const FVector& Way) { return FVector(-Way.Y, Way.X, 0.); }       // to the right of it

// What he is like, between 0 and 1: how long it takes him to dare.
double FearLasts(uint32 Dice) { return (Dice >> 5) % 101 / 100.; }

FVector HalfOf(const APalmVehicle& Car)
{
    const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
    return Box ? Box->GetScaledBoxExtent() : Car.GetHullExtentOld();
}

// From the side of a car to there, over the ground.
double GapTo(const APalmVehicle& Car, const FVector& P)
{
    const FVector Half = HalfOf(Car), To = P - Car.GetActorLocation(), Way = Car.GetActorForwardVector().GetSafeNormal2D();
    return FVector2D(FMath::Max(0., FMath::Abs(FVector::DotProduct(To, Way)) - Half.X), FMath::Max(0., FMath::Abs(FVector::DotProduct(To, FearAside(Way))) - Half.Y)).Size();
}
}

bool UPalmFear::IsOn() { return CVarFear.GetValueOnGameThread() != 0 && PalmBeachWalk::Active(); }
bool UPalmFear::Own() { return CVarFearOwn.GetValueOnGameThread() != 0; }

const TCHAR* UPalmFear::Name(EDoes What)
{
    static const TCHAR* const Names[int32(EDoes::Count)] = {TEXT("calm"), TEXT("waits"), TEXT("flinches"), TEXT("stares"), TEXT("freezes"), TEXT("cowers"), TEXT("runs"), TEXT("hides"), TEXT("breathes"),
        TEXT("leaves"), TEXT("phones"), TEXT("tends"), TEXT("returns"), TEXT("shelters")};
    return Names[int32(What)];
}

// ---- Who is afraid.

UPalmFear::FSoul* UPalmFear::SoulOf(const APalmPed& Ped)
{
    return Souls.IsValidIndex(Ped.FearSlot) && Souls[Ped.FearSlot].Ped.Get() == &Ped ? &Souls[Ped.FearSlot] : nullptr;
}

UPalmFear::FSoul& UPalmFear::Meet(APalmPed& Ped)
{
    if (FSoul* const Had = SoulOf(Ped)) return *Had;
    Ped.FearSlot = Souls.Num();
    FSoul& Soul = Souls.AddDefaulted_GetRef();
    Soul.Ped = &Ped;
    // What he is like stays with him; what he does this time does not.
    const uint32 Like = GetTypeHash(uint32(Ped.GetRosterIndex() * 7919 + 17) * 2654435761u);
    Soul.Nerve = (Like >> 7) % 1000 * .001f;
    Soul.Side = (Like >> 17) % 1000 * .002f - 1.f;
    Soul.Dice = HashCombineFast(Like, GetTypeHash(Incidents * 31 + 7));
    ++People;
    return Soul;
}

void UPalmFear::Drop(int32 Which)
{
    if (APalmPed* const Ped = Souls[Which].Ped.Get(); Ped && Ped->FearSlot == Which)
    {
        Ped->FearSlot = INDEX_NONE;
        Ped->bScared = false;
    }
    Souls.RemoveAtSwap(Which);
    if (Souls.IsValidIndex(Which)) if (APalmPed* const Moved = Souls[Which].Ped.Get()) Moved->FearSlot = Which;
}

// Between 0 and 1, another one each time.
double UPalmFear::Roll(FSoul& Soul) const
{
    uint32 Dice = Soul.Dice + ++Soul.Rolls * 2654435761u;
    Dice = (Dice ^ (Dice >> 15)) * 2246822519u;
    return (Dice ^ (Dice >> 13)) % 10007 / 10007.;
}

bool UPalmFear::MayFear(const APalmPed& Ped) const
{
    return Ped.IsAvailable() && !Ped.IsOfficer() && !Ped.IsHidden() && !Ped.bAsked && !Ped.bChasing && Ped.GetRosterIndex() != INDEX_NONE && !FPalmCrowd::IsAway(&Ped);
}

void UPalmFear::Stand(APalmPed& Ped)
{
    if (Ped.Phase > 1.e5f) return;
    Ped.Phase = 1.e6f;
    Ped.Goal = Ped.GetActorLocation();
    Ped.ConsumeMovementInputVector();
}

// He is his own man again, or bToOthers: UPalmLife has him from now on.
void UPalmFear::Let(FSoul& Soul, bool bToOthers)
{
    APalmPed& Ped = *Soul.Ped;
    const bool bWalksOn = Soul.Does == EDoes::Stares && Soul.bLight && !Soul.Way.IsZero();
    Soul.Does = EDoes::Calm;
    if (!Ped.bScared) return;
    Ped.bScared = false;
    Ped.FleeLeft = Ped.Swerve = Ped.FacesFor = 0.f;
    if (Ped.bTaken || bToOthers) return;        // on his chair, or where he stood with the others
    const FVector P = Ped.GetActorLocation();
    Ped.LastPosition = P;
    if (bWalksOn)
    {
        Ped.Goal = Soul.Way;
        Ped.Phase = 0.f;
        return;
    }
    // Who strolls has a new way from here; who has a stand or a terrace goes back to it.
    if (Own() && WalksHome(Ped))
    {
        Ped.NextStop();
        Ped.Goal = Ped.Home;
        Ped.Phase = 0.f;
        return;
    }
    if (const UPalmLife* const Life = UPalmLife::Of(GetWorld()); Life && (Ped.GetRole() == EPalmRole::Resident || Ped.GetRole() == EPalmRole::Beachgoer || Ped.HalfWay > 0.f) && FVector::DistSquared2D(Ped.Home, P) > FMath::Square(1500.)) Life->Settle(Ped);
    Ped.NextStop();
    Ped.Phase = FMath::Min(Ped.Phase, .6f);
}

// He ran along the pavement on which he has his walk: then he goes back along it.
bool UPalmFear::WalksHome(const APalmPed& Ped) const
{
    const FVector P = Ped.GetActorLocation();
    if ((Ped.GetRole() != EPalmRole::Resident && Ped.HalfWay <= 0.f) || FMath::Abs(P.Z - Ped.Home.Z) > 80. || FVector::DistSquared2D(P, Ped.Home) < FMath::Square(1500.) || FVector::DistSquared2D(P, Ped.Home) > FMath::Square(8000.)) return false;
    TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
    PalmBeachWalk::Stretches(Ped.Home, 300., Ways);
    return Ways.ContainsByPredicate([&P](const PalmBeachWalk::FStretch& Way) { return FMath::PointDistToSegment(FVector(P.X, P.Y, 0.), FVector(Way.From.X, Way.From.Y, 0.), FVector(Way.To.X, Way.To.Y, 0.)) < Way.Half + 130.; });
}

// A car came, and UPalmReact has told him to jump aside: for that moment he does nothing else.
bool UPalmFear::IsAside(FSoul& Soul, double Now)
{
    UCharacterMovementComponent* const Legs = Soul.Ped->GetCharacterMovement();
    if (Legs->MaxWalkSpeed < FearJump) { Soul.Aside = 0.; return false; }
    if (Soul.Aside <= 0.) Soul.Aside = Now + .7;
    if (Now < Soul.Aside) return true;
    Soul.Aside = 0.;
    Legs->MaxWalkSpeed = Soul.Speed;
    Soul.bRouted = false;
    if (Soul.bLight) Soul.Ped->FleeLeft = 0.f;
    return false;
}

bool UPalmFear::IsAimedAt(const APalmPed& Ped) const
{
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const AGulfCharacter* const Him = PC ? Cast<AGulfCharacter>(PC->GetPawn()) : nullptr;
    if (!Him || Him->GetEquippedSlot() <= 0 || !Him->IsAiming() || FVector::DistSquared2D(Him->GetActorLocation(), Ped.GetActorLocation()) > FMath::Square(1800.)) return false;
    FVector Eye;
    FRotator View;
    PC->GetPlayerViewPoint(Eye, View);
    return FVector::DotProduct((Ped.GetActorLocation() + FVector(0., 0., 30.) - Eye).GetSafeNormal(), View.Vector()) > .985;
}

bool UPalmFear::Release(APalmPed& Ped)
{
    FSoul* const Soul = SoulOf(Ped);
    if (!Soul || Soul->Does == EDoes::Calm) return true;
    if (Soul->Does != EDoes::Leaves && Soul->Does != EDoes::Phones && Soul->Does != EDoes::Breathes) return false;
    Let(*Soul, true);
    return true;
}

void UPalmFear::Deinitialize()
{
    Souls.Reset();
    Caught.Reset();
    Fell.Reset();
    Super::Deinitialize();
}

// ---- What frightens them.

void UPalmFear::Heard(const FVector& Where)
{
    if (!IsOn()) return;
    const UWorld* const World = GetWorld();
    const double Now = World->GetTimeSeconds();
    const FPalmCityState& City = PalmCity::Now(World);
    // What it was stands among the last events, but seldom in the newest: a blast throws people down before anybody is told of it, and that of a car is written down only afterwards. No shot: a blast.
    bool bShot = false, bBlast = false;
    for (uint32 Back = 0; Back < FMath::Min(City.Last, 10u); ++Back)
    {
        const FPalmEvent& Each = City.Events[(City.Last - Back) % FPalmCityState::Kept];
        if (Now - Each.At > 2. || FVector::DistSquared2D(Each.Where, Where) > FMath::Square(600.)) continue;
        bShot |= Each.Kind == EPalmEvent::Shot;
        bBlast |= Each.Kind == EPalmEvent::Blast || Each.Kind == EPalmEvent::Collapse;
    }
    bBlast |= !bShot;
    const float Loud = bBlast ? 1.5f : 1.f;
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    bHunts = Him && FVector::DistSquared2D(Him->GetActorLocation(), Where) < FMath::Square(400.);
    const bool bSays = !bIncident || Now > DangerAt + 1.5;
    Begin(Now);
    ++Bangs;
    Danger = Where;
    DangerAt = Now;
    const UPalmLife* const Life = UPalmLife::Of(World);
    int32 Near = 0, Hear = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped) continue;
        const double Far = FVector::Dist2D(Ped->GetActorLocation(), Where);
        if (Far > FearReach * Loud) continue;
        if (!MayFear(*Ped))
        {
            if (Far < 3800. && (Ped->bAsked || Ped->IsHidden()) && !FPalmCrowd::IsAway(Ped)) Ped->Alarm(Where);       // whoever waits for a lift or rides: as before
            continue;
        }
        if (Life && Life->IsSheltered(*Ped)) continue;
        ++Hear;
        Near += Far < 3800.;
        Startle(*Ped, Where, Far, Loud, 0, Now);
    }
    if (bSays) UE_LOG(LogTemp, Display, TEXT("PALM_FEAR bang %d of %d blast=%d his=%d at=(%.0f,%.0f) near=%d hear=%d t=%.1f"), Bangs, Incidents, bBlast ? 1 : 0, bHunts ? 1 : 0, Where.X, Where.Y, Near, Hear, Now);
}

void UPalmFear::Begin(double Now)
{
    if (bIncident) return;
    bIncident = true;
    Began = Now;
    ++Incidents;
    Bangs = People = Shared = Sheltered = SatAgain = Said = 0;
    FMemory::Memzero(Counts);
}

// A car where only people walk. UPalmReact makes those jump who stand in its very way, a second before it is there. Here all the others mind it as well: who is before it
// or close beside it runs, from his table too, and who is a few steps farther off looks what it is and wants to be gone. So long as it goes on there it is not quiet.
void UPalmFear::Cars(double Now)
{
    NextCars = Now + .12;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    if (!Him || CVarFearCars.GetValueOnGameThread() == 0) return;
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || Car->IsHidden() || (Car->GetVehicleKind() != EPalmVehicleKind::Car && Car->GetVehicleKind() != EPalmVehicleKind::Bike) || Car->IsInTraffic()) continue;
        const double Goes = FMath::Abs(double(Car->GetSignedSpeed()));
        const FVector At = Car->GetActorLocation(), Half = HalfOf(*Car);
        if (Goes < 280. || FVector::DistSquared2D(At, Him->GetActorLocation()) > FMath::Square(7000.)) continue;
        const FVector Way = (Car->GetActorForwardVector() * FMath::Sign(double(Car->GetSignedSpeed()))).GetSafeNormal2D(), Right = FearAside(Way), Nose = At + Way * Half.X;
        double Off = 0.;
        if (PalmBeachTraffic::OnCarriageway(Nose.X, Nose.Y, &Off) || Off < 110.) continue;
        int32 Runs = 0, Looks = 0;
        for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
        {
            APalmPed* const Ped = Cast<APalmPed>(One.Get());
            if (!Ped || !MayFear(*Ped)) continue;
            const FVector P = Ped->GetActorLocation(), To = P - At;
            const double Along = FVector::DotProduct(To, Way), Aside = FVector::DotProduct(To, Right), Ahead = Along - Half.X, Gap = GapTo(*Car, P);
            const bool bBefore = Ahead > -40. && Ahead < FMath::Min(Goes * 1.7, 2600.) && FMath::Abs(Aside) < Half.Y + 130.;
            if ((Gap > 950. && !bBefore) || FMath::Abs(To.Z) > 260. || (Life && Life->IsSheltered(*Ped))) continue;
            const FSoul* const Had = SoulOf(*Ped);
            if (!bBefore && Gap > 330.)
            {
                if (Had) continue;
                Begin(Now);
                Startle(*Ped, At, Gap, 1.f, 1, Now);
                ++Looks;
                continue;
            }
            if (Had && (Had->Does == EDoes::Runs || Had->Does == EDoes::Shelters || (Ped->bSits && Had->Does == EDoes::Cowers))) continue;       // on his way, or there is no room to get up
            if (Rays <= 2) break;       // the next time
            Begin(Now);
            // Out of its way first, not along before it.
            Chase(*Ped, !bBefore ? At : FMath::Abs(Aside) > 35. ? At + Way * Along : P - Right * (Roll(Meet(*Ped)) < .5 ? 60. : -60.));
            ++Runs;
            if (Now <= NextCry) continue;
            NextCry = Now + 1.5;
            Ped->Scream(.12f);
        }
        // Only they who are near it hear of it. The others calm down, wherever he drives.
        if (Runs + Looks == 0 && !Souls.ContainsByPredicate([&At](const FSoul& Near) { const APalmPed* const Whose = Near.Ped.Get(); return Whose && FVector::DistSquared2D(Whose->GetActorLocation(), At) < FMath::Square(2500.); })) continue;
        const bool bHis = Him == Car || Car->GetDriverCharacter() == Him;
        bHunts = bHis || (bHunts && Now < DangerAt + 12.);
        if (!bHunts) Danger = At;
        DangerAt = Now;
        if (Runs + Looks == 0 || Now < CarsSaid + 4. || ++CarLines > 60) continue;
        CarsSaid = Now;
        UE_LOG(LogTemp, Display, TEXT("PALM_FEAR car where people walk at=(%.0f,%.0f) goes=%.0f his=%d runs=%d looks=%d t=%.1f"), At.X, At.Y, Goes, bHis ? 1 : 0, Runs, Looks, Now);
    }
}

// The nearer the sooner, and no two at the same moment. Who is afraid already minds one more in his own way.
void UPalmFear::Startle(APalmPed& Ped, const FVector& Where, double Far, float Loud, uint8 Hop, double Now)
{
    if (FSoul* const Had = SoulOf(Ped))
    {
        FSoul& Soul = *Had;
        if (Hop > 0 || Soul.Does == EDoes::Waits || Soul.Does == EDoes::Flinches) return;
        Soul.From = Where;
        Soul.Loud = Loud;
        const double Long = Now - Soul.Since, U = Roll(Soul);
        switch (Soul.Does)
        {
        case EDoes::Stares:
            Soul.Then = EDoes::Leaves;
            Soul.bChooses = Soul.bChooses || Far < 4500. * Loud;
            Soul.Until = FMath::Min(Soul.Until, Now + .12 + .45 * U);
            break;
        case EDoes::Cowers:
        case EDoes::Freezes:
        case EDoes::Hides:
            if (Far < 700. && Long > 1.4 && U < .4 && !Ped.bSits && !Soul.bFlat) Do(Soul, EDoes::Runs, 7. + 6. * U, Now);        // he cannot bear it any longer
            else if (Long < 11.) Soul.Until = FMath::Max(Soul.Until, Now + 1.8 + 2.4 * U);
            break;
        case EDoes::Runs:
            Soul.Until = FMath::Max(Soul.Until, Now + 5.);
            if (Far < 2600. * Loud && (!Own() || U < .45)) Soul.LowUntil = FMath::Max(Soul.LowUntil, Now + .8 + U);
            if (FVector::DotProduct(Soul.Goal - Ped.GetActorLocation(), Ped.GetActorLocation() - Where) < 0.) Soul.bRouted = false;
            break;
        default:        // he had begun to feel safe
            Soul.Does = EDoes::Waits;
            Soul.Hop = 0;
            Soul.Since = Now;
            Soul.Until = Soul.Thinks = Now + .08 + .3 * U;
            break;
        }
        return;
    }
    FSoul& Soul = Meet(Ped);
    Soul.From = Where;
    Soul.Loud = Loud;
    Soul.Hop = Hop;
    if (Far > 4500. * Loud && Soul.Nerve > .82f) { Soul.Does = EDoes::Calm; return; }       // he goes his way
    const double U = Roll(Soul);
    Soul.Does = EDoes::Waits;
    Soul.Since = Now;
    Soul.Until = Soul.Thinks = Now + (Hop > 0 ? .2 + .55 * U : Own() && Far < 4500. ? Far / 34300. + (Far < 1200. ? .07 + .4 * U : Far < 2600. ? .1 + .62 * U : .2 + .75 * U) : Far / 34300. + (Far < 1200. ? .04 + .16 * U : Far < 2600. ? .1 + .32 * U : Far < 4500. ? .18 + .6 * U : .35 + 1.1 * U));
    if (const UPalmLife* const Life = UPalmLife::Of(GetWorld()))
    {
        bool bLeads = false;
        Soul.Mate = Life->MateOf(Ped, bLeads);
        Soul.bLeads = bLeads;
    }
}

bool UPalmFear::Chase(APalmPed& Ped, const FVector& From)
{
    if (!IsOn() || !MayFear(Ped)) return false;
    if (const UPalmLife* const Life = UPalmLife::Of(GetWorld()); Life && Life->IsSheltered(Ped)) return true;
    const double Now = GetWorld()->GetTimeSeconds();
    FSoul& Soul = Meet(Ped);
    Soul.From = From;
    Soul.Hop = 0;
    if (Soul.Does == EDoes::Runs)
    {
        Soul.Until = FMath::Max(Soul.Until, Now + 6.);
        if (FVector::DotProduct(Soul.Goal - Ped.GetActorLocation(), Ped.GetActorLocation() - From) < 0.) Soul.bRouted = false;
        return true;
    }
    Do(Soul, EDoes::Runs, 7. + 5. * Roll(Soul), Now);
    if (Ped.bSits) return true;
    // From somebody or something beside him straight away first, and then along the street.
    const FVector P = Ped.GetActorLocation(), First = P + (P - From).GetSafeNormal2D() * 320.;
    if (FVector::DistSquared2D(P, From) < FMath::Square(260.) && !PalmBeachTraffic::OnCarriageway(P.X, P.Y) && Free(Ped, First))
    {
        Soul.Goal = Ped.Goal = First;
        Soul.bRouted = true;
        Soul.Next = Now + .7;
    }
    else Steer(Soul, Now);
    return true;
}

bool UPalmFear::Aimed(APalmPed& Ped, const FVector& From)
{
    if (!IsOn() || !MayFear(Ped)) return false;
    if (const FSoul* const Had = SoulOf(Ped); Had && (Had->Does == EDoes::Flinches || Had->Does == EDoes::Freezes || Had->Does == EDoes::Cowers || Had->Does == EDoes::Runs || Had->Does == EDoes::Hides)) return true;
    const double Now = GetWorld()->GetTimeSeconds();
    FSoul& Soul = Meet(Ped);
    Soul.From = From;
    const FVector To = From - Ped.GetActorLocation();
    const bool bBefore = To.SizeSquared2D() < FMath::Square(900.) && FVector::DotProduct(To.GetSafeNormal2D(), Ped.GetActorForwardVector()) > .2;       // he looks into it
    if (Ped.bSits || To.SizeSquared2D() > FMath::Square(1400.) || Roll(Soul) > (bBefore ? .72 : .45)) return Chase(Ped, From);
    Soul.bShock = false;
    Do(Soul, EDoes::Freezes, 1.4 + 1.8 * Roll(Soul), Now);
    return true;
}

// ---- What each of them does about it.

void UPalmFear::Do(FSoul& Soul, EDoes What, double Seconds, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    const FVector P = Ped.GetActorLocation();
    const double Far = FVector::Dist2D(P, Soul.From), U = Roll(Soul);
    const bool bGoes = What == EDoes::Runs || What == EDoes::Hides || What == EDoes::Leaves || What == EDoes::Tends || What == EDoes::Returns, bNear = Far < 2600. * Soul.Loud;
    Soul.Does = What;
    Soul.Since = Now;
    Soul.Until = Now + Seconds;
    Soul.Next = Soul.Checks = Soul.Aside = Soul.SwerveUntil = Soul.Feels = Soul.Seeks = 0.;
    Soul.bRouted = Soul.bProbes = Soul.bThere = false;
    Soul.bRises = Soul.bFlat && What != EDoes::Cowers;
    Soul.bFlat = Soul.bFlat && What == EDoes::Cowers;
    Soul.Stuck = 0;
    Soul.Last = P;
    // Two side by side do not both hold their hands before their mouths.
    if (Soul.bShock && (What == EDoes::Stares || What == EDoes::Breathes) && Own() && Souls.ContainsByPredicate([&](const FSoul& Other) { return &Other != &Soul && Other.bShock && (Other.Does == EDoes::Stares || Other.Does == EDoes::Breathes || Other.Does == EDoes::Freezes) && Other.Ped.IsValid() && FVector::DistSquared2D(Other.Ped->GetActorLocation(), P) < FMath::Square(700.); })) Soul.bShock = false;
    ++Counts[int32(What)];
    // Far off he looks up from what he does, and goes on with it when it was nothing.
    Soul.bLight = What == EDoes::Stares && (Ped.bSits || Far > 4500. * Soul.Loud);
    if (Soul.bLight) Soul.Way = !Ped.bScared && !Ped.bTaken && Ped.Phase <= 0.f ? Ped.Goal : FVector::ZeroVector;
    if (!Ped.bScared) Ped.ThinkTimer = 0.f;        // so that his body is given new poses often enough from now on
    Ped.bScared = true;
    Ped.bFollowing = false;
    Ped.ReplyState = APalmPed::EReplyState::None;
    Ped.FleeLeft = Soul.bLight || (Ped.bSits && !bGoes) ? 0.f : 1000.f;        // for everybody else he is not to be had; from his chair he gets up with it
    Ped.Swerve = Ped.FacesFor = 0.f;
    if (bGoes && !Ped.bSits) Ped.Phase = 0.f;
    else if (!bGoes && !Ped.bTaken) Stand(Ped);
    if (What == EDoes::Runs || (bGoes && Ped.bSits)) Ped.Goal = P + (P - Soul.From).GetSafeNormal2D() * 600.;      // until he has looked for a way; and to that side he gets up
    switch (What)
    {
    case EDoes::Runs:
        Soul.Speed = float(bNear ? 395. + 85. * U : 330. + 90. * U);
        Soul.LowUntil = bNear && Roll(Soul) < (Own() ? .3 : .6) ? Now + 1.1 + 2.2 * U : 0.;
        Soul.Glances = Now + 1.2 + 2. * U;
        Soul.Enough = (2800. + 2000. * (1. - Soul.Nerve)) * Soul.Loud;
        if (!Ped.bSits) Ped.GetCharacterMovement()->MaxWalkSpeed = Soul.Speed;
        break;
    case EDoes::Hides:   Soul.Speed = float(400. + 70. * U); break;
    case EDoes::Leaves:  Soul.Speed = float(195. + 45. * U); break;
    case EDoes::Tends:   Soul.Speed = float(270. + 60. * U); break;
    case EDoes::Returns: Soul.Speed = float(205. + 60. * U); break;
    case EDoes::Phones:         // his back or his side to it
        Ped.Faces = P + (P - Soul.From).GetSafeNormal2D().RotateAngleAxis(U < .5 ? 70. : -70., FVector::UpVector) * 400.;
        Ped.FacesFor = 3.f;
        break;
    default: break;
    }
    if (UPalmReact* const React = UPalmReact::Of(GetWorld()); React && (What == EDoes::Stares || What == EDoes::Freezes || What == EDoes::Breathes))
        React->Notice(Ped, nullptr, Soul.From + FVector(0., 0., 60.), float(Seconds + .3));
    if (What != EDoes::Flinches && What != EDoes::Stares && What != EDoes::Breathes && ++Said <= FearLines)
        UE_LOG(LogTemp, Display, TEXT("PALM_FEAR %d %s far=%.0f hop=%d chair=%d t=%.2f"), Ped.GetRosterIndex(), Soul.bFlat ? TEXT("lies") : Name(What), Far, Soul.Hop, Ped.bSits ? 1 : 0, Now);
}

// He has got it.
void UPalmFear::Mind(FSoul& Soul, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    const double Far = FVector::Dist2D(Ped.GetActorLocation(), Soul.From) / Soul.Loud, Luck = Roll(Soul);
    Soul.bShock = Roll(Soul) < .35;
    Soul.bChooses = false;
    if (Soul.Hop > 0)       // the others run: from what?
    {
        Soul.Then = Luck < .62 ? EDoes::Runs : EDoes::Leaves;
        Do(Soul, EDoes::Stares, .3 + .5 * Roll(Soul), Now);
        Soul.bLight = false;
        if (Now > NextCry && Luck < .3)
        {
            NextCry = Now + 1.4 + Luck;
            Ped.Scream(.1f);
        }
    }
    else if (const double Way = Own() && Far < 2600. && !Ped.bSits && (Soul.bLeads || !Soul.Mate.IsValid()) ? Roll(Soul) : 1.; Way < .76)
    {
        // One is down on the ground, one is gone already, one looks round what it was; only the rest duck their heads first.
        if (Far < 1900. && Way < .24 && CanLie(Soul))
        {
            Soul.bFlat = true;
            Do(Soul, EDoes::Cowers, 4. + 3. * Luck, Now);
        }
        else if (Way < .42) Do(Soul, EDoes::Runs, 6.5 + 5.5 * Luck, Now);
        else
        {
            Soul.bChooses = true;
            Soul.bShock = Soul.bShock && Luck < .5;
            Do(Soul, EDoes::Stares, .4 + 1. * Luck, Now);
            Soul.bLight = false;
        }
    }
    else if (Far < 2600.) Do(Soul, EDoes::Flinches, .3 + .42 * Luck + (Ped.bSits ? .35 * Roll(Soul) : 0.), Now);
    else if (Far < 4500.)
    {
        Soul.bChooses = true;
        Do(Soul, EDoes::Stares, .5 + 1.1 * Luck, Now);
    }
    else
    {
        Soul.Then = Luck < .45 ? EDoes::Leaves : Luck < .6 ? EDoes::Phones : EDoes::Calm;
        Do(Soul, EDoes::Stares, 1.3 + 2. * Roll(Soul), Now);
    }
}

void UPalmFear::Choose(FSoul& Soul, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    const double Far = FVector::Dist2D(Ped.GetActorLocation(), Soul.From) / Soul.Loud, Luck = Roll(Soul), U = Roll(Soul);
    const bool bClose = Far < 1200., bNear = Far < 2600.;
    if (Ped.bSits)
    {
        if (Soul.bPinned || Luck < (bClose ? .14 : bNear ? .24 : .45)) Do(Soul, EDoes::Cowers, 3. + 4.5 * U, Now);
        else Do(Soul, EDoes::Runs, 6.5 + 5. * U, Now);
        return;
    }
    UPalmLife* const Life = UPalmLife::Of(GetWorld());
    const auto Shelters = [this, &Soul, &Ped, Life]
    {
        if (!Life || Rays <= 0) return false;
        Rays -= 8;       // he looks at one or two doors
        if (!Life->Shelter(Ped, Soul.From)) return false;
        ++Sheltered;
        Let(Soul, true);
        return true;
    };
    // Who walked behind another, or sat beside him, does what that one does.
    if (const APalmPed* const Mate = Soul.bLeads ? nullptr : Soul.Mate.Get())
    {
        if (const FSoul* const Her = SoulOf(*Mate))
        {
            if ((Her->Does == EDoes::Waits || Her->Does == EDoes::Flinches || Her->Does == EDoes::Stares) && Now - Soul.Since < 1.6) { Soul.Until = Now + .1; return; }
            if (Her->Does == EDoes::Runs || Her->Does == EDoes::Cowers || Her->Does == EDoes::Leaves) { Do(Soul, Her->Does, FMath::Max(2., Her->Until - Now + .4), Now); return; }
        }
        else if (Life && Life->IsSheltered(*Mate) && Shelters()) return;
    }
    struct FShare { EDoes What; double Share; };
    static constexpr FShare Close[] = {{EDoes::Runs, .52}, {EDoes::Cowers, .2}, {EDoes::Freezes, .13}, {EDoes::Shelters, .09}, {EDoes::Hides, .06}};
    static constexpr FShare Near[] = {{EDoes::Runs, .44}, {EDoes::Hides, .18}, {EDoes::Shelters, .16}, {EDoes::Cowers, .15}, {EDoes::Freezes, .07}};
    static constexpr FShare Off[] = {{EDoes::Runs, .38}, {EDoes::Shelters, .2}, {EDoes::Hides, .16}, {EDoes::Leaves, .2}, {EDoes::Cowers, .06}};
    static constexpr FShare OwnClose[] = {{EDoes::Runs, .4}, {EDoes::Cowers, .26}, {EDoes::Freezes, .08}, {EDoes::Shelters, .08}, {EDoes::Hides, .18}};
    static constexpr FShare OwnNear[] = {{EDoes::Runs, .34}, {EDoes::Hides, .3}, {EDoes::Shelters, .13}, {EDoes::Cowers, .17}, {EDoes::Freezes, .06}};
    static constexpr FShare OwnOff[] = {{EDoes::Runs, .3}, {EDoes::Shelters, .16}, {EDoes::Hides, .24}, {EDoes::Leaves, .24}, {EDoes::Cowers, .06}};
    const bool bOwn = Own();
    EDoes Want = EDoes::Runs;
    double Left = Luck;
    for (const FShare& Each : bClose ? (bOwn ? OwnClose : Close) : bNear ? (bOwn ? OwnNear : Near) : bOwn ? OwnOff : Off)
    {
        Want = Each.What;
        if ((Left -= Each.Share) < 0.) break;
    }
    if (bOwn && Want == EDoes::Hides && Rays < 9 && Now - Soul.Since < 1.8) { Soul.bChooses = Soul.Does == EDoes::Stares; Soul.Until = Now + .1; return; }       // others look round just now: he does so in the next moment
    if (Want == EDoes::Shelters)
    {
        if (Shelters()) return;
        Want = EDoes::Runs;
    }
    if (Want == EDoes::Hides && !FindCover(Soul)) Want = U < .35 ? EDoes::Cowers : EDoes::Runs;
    if (Want == EDoes::Cowers && PalmBeachTraffic::OnCarriageway(Ped.GetActorLocation().X, Ped.GetActorLocation().Y)) Want = EDoes::Runs;
    Soul.bShock = !bHunts || Far > 1100.;       // hands up only before him
    if (bOwn && Want == EDoes::Cowers && bNear && U < (bClose ? .75 : .45) && CanLie(Soul)) Soul.bFlat = true;
    Do(Soul, Want, Want == EDoes::Cowers ? (bClose ? 1.6 + 3. * U : 2.6 + 4. * U) : Want == EDoes::Freezes ? .9 + 1.7 * U : Want == EDoes::Hides ? 6. + 5. * U : 6.5 + 5.5 * U, Now);
}

// He sat somewhere when it began, and nobody has taken his chair since.
bool UPalmFear::GoesBack(FSoul& Soul, double Now)
{
    FVector Chair;
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    if (Now - DangerAt < 7.5 || !Life || !Life->HasLeftSeat(*Soul.Ped, Chair) || FVector::DistSquared2D(Chair, Soul.Ped->GetActorLocation()) > FMath::Square(9000.)) return false;
    if (CVarFearCars.GetValueOnGameThread() != 0)       // not beside a car that stands among the tables
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
            if (const APalmVehicle* const Car = Each.Get(); Car && !Car->IsHidden() && FVector::DistSquared2D(Car->GetActorLocation(), Chair) < FMath::Square(900.) && GapTo(*Car, Chair) < 140.) return false;
    Do(Soul, EDoes::Returns, 60., Now);
    return true;
}

void UPalmFear::Think(FSoul& Soul, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    if (Soul.Does == EDoes::Waits)
    {
        if (Now >= Soul.Until) Mind(Soul, Now);
        return;
    }
    const double Quiet = Now - DangerAt, Long = Now - Soul.Since;
    if (bHunts && Quiet < 12.) Soul.From = Danger;
    const FVector P = Ped.GetActorLocation();
    const double Here = FVector::Dist2D(P, Soul.From);
    const bool bOver = Now >= Soul.Until;
    if (!Ped.bTaken && IsAside(Soul, Now)) return;
    // He had begun to feel safe, and there he is again with his gun.
    if (bHunts && Quiet < 10. && Here < 750. && Long > .8 && !Ped.bSits && !Ped.bTaken && (Soul.Does == EDoes::Breathes || Soul.Does == EDoes::Leaves || Soul.Does == EDoes::Phones || Soul.Does == EDoes::Returns || Soul.Does == EDoes::Tends))
        Do(Soul, EDoes::Runs, 5. + 4. * Roll(Soul), Now);
    // From the ground he has to get up first, before he can run.
    if (Soul.bRises && Soul.Does != EDoes::Stares && !Ped.bTaken && !Ped.bSits)
    {
        if (Long < .45) { Stand(Ped); return; }
        Soul.bRises = false;
        Ped.Phase = 0.f;
    }
    const auto Still = [&Ped, &Soul](bool bFaces)
    {
        if (Ped.bTaken) return;
        Stand(Ped);
        if (!bFaces) return;
        Ped.Faces = Soul.From;
        Ped.FacesFor = .5f;
    };
    switch (Soul.Does)
    {
    case EDoes::Flinches:
        Still(false);
        if (bOver) Choose(Soul, Now);
        break;

    case EDoes::Stares:
        Still(!Soul.bRises || Long > 1.);
        if (!bOver) break;
        if (Soul.bChooses) { Soul.bChooses = false; Choose(Soul, Now); }
        else if (Soul.Then == EDoes::Calm || (Ped.bSits && Soul.Then != EDoes::Runs)) { if (Ped.bSits || Ped.bTaken || !UPalmLife::Resumes() || !GoesBack(Soul, Now)) Let(Soul); }
        else if (Soul.Then != EDoes::Leaves || !GoesBack(Soul, Now)) Do(Soul, Soul.Then, 6. + 6. * Roll(Soul), Now);
        break;

    case EDoes::Freezes:
        Still(true);
        if (!Soul.bShock && Long < 14. && IsAimedAt(Ped)) Soul.Until = FMath::Max(Soul.Until, Now + .5 + .4 * Soul.Nerve);        // so long as the gun points at him he keeps them up
        else if (bOver) Do(Soul, EDoes::Runs, 6.5 + 5. * Roll(Soul), Now);
        break;

    case EDoes::Cowers:
        Still(false);
        if (!Ped.bSits && !Soul.bFlat && bHunts && Here < 420. && Long > 1.2 && Quiet < 8. && Roll(Soul) < .06) { Do(Soul, EDoes::Runs, 6.5 + 5. * Roll(Soul), Now); break; }       // he comes to him
        if (!bOver) break;
        if (Quiet < 2.5 && Long < 12.) { Soul.Until = Now + .8 + Roll(Soul); break; }
        if (Own() && !Ped.bSits && Long < 80. && Quiet < (Soul.bFlat ? 9. + 36. * FearLasts(Soul.Dice) : 4. + 15. * FearLasts(Soul.Dice))) { Soul.Until = Now + .7 + Roll(Soul); break; }       // one after the other
        if (Ped.bSits && Quiet > 6.)       // he looks round to it for a while; some get up now and want to be gone
        {
            Soul.Then = Roll(Soul) < .25 && !Soul.bPinned ? EDoes::Runs : EDoes::Calm;
            Soul.bShock = false;
            Do(Soul, EDoes::Stares, 2. + 4. * Roll(Soul), Now);
            break;
        }
        if (Ped.bSits && Soul.bPinned) { Soul.Until = Now + .8 + Roll(Soul); break; }
        if (Ped.bSits) { Do(Soul, EDoes::Runs, 6.5 + 5. * Roll(Soul), Now); break; }
        Soul.Then = Quiet < 7. ? EDoes::Runs : Roll(Soul) < .3 ? EDoes::Phones : Own() && Quiet > 12. && Roll(Soul) < .55 ? EDoes::Calm : EDoes::Leaves;      // up, and a look round first
        Soul.bShock = Roll(Soul) < .4;
        Do(Soul, EDoes::Stares, (Soul.bFlat ? 2.4 : .8) + 1.2 * Roll(Soul), Now);
        Soul.bLight = false;
        break;

    case EDoes::Hides:
        if (Ped.bSits) { if (Ped.FleeLeft <= 0.f) Do(Soul, EDoes::Cowers, 3. + 4. * Roll(Soul), Now); break; }
        if (!Soul.bThere)
        {
            Ped.Phase = 0.f;
            Ped.Goal = Soul.Goal;
            Ped.GetCharacterMovement()->MaxWalkSpeed = Soul.Speed;
            if (FVector::DistSquared2D(P, Soul.Goal) < FMath::Square(72.))
            {
                Soul.bThere = true;
                Soul.Until = Now + 5. + 5. * Roll(Soul);
                if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Notice(Ped, nullptr, Soul.From + FVector(0., 0., 60.), 12.f);
            }
            else if (Long > 4.) Do(Soul, EDoes::Cowers, 2.5 + 3. * Roll(Soul), Now);
            break;
        }
        Still(true);
        if (!bOver) break;
        if (Quiet < 4. && Long < 22.) { Soul.Until = Now + 1. + 2. * Roll(Soul); break; }
        if (Own() && Long < 60. && Quiet < 6. + 24. * FearLasts(Soul.Dice)) { Soul.Until = Now + .8 + Roll(Soul); break; }
        Soul.Then = Here < 1800. && !(Own() && Quiet > 12.) ? EDoes::Runs : Roll(Soul) < .4 ? EDoes::Phones : Own() && Quiet > 12. && Roll(Soul) < .55 ? EDoes::Calm : EDoes::Leaves;
        Soul.bShock = false;
        Do(Soul, EDoes::Stares, .7 + Roll(Soul), Now);
        Soul.bLight = false;
        break;

    case EDoes::Runs:
        if (Ped.bSits)      // UPalmLife gets him up; where there is no room for that it takes the wish away again, and he stays down on his chair
        {
            if (Ped.FleeLeft <= 0.f)
            {
                Soul.bPinned = Own();
                Do(Soul, EDoes::Cowers, 3.5 + 4. * Roll(Soul), Now);
            }
            break;
        }
        if (Ped.bTaken) break;
        if (bOver || (Long > 3. && Here > Soul.Enough))
        {
            Soul.bShock = Roll(Soul) < .3;
            Do(Soul, EDoes::Breathes, 1.8 + 2. * Roll(Soul), Now);
            break;
        }
        // Some would rather get behind something than run on, if there is anything close by their way.
        if (Soul.Dice % 5 < (Own() ? 3u : 2u) && Long > .8 && Here > 800. && Here < 5500. && Now >= Soul.Seeks && Rays > 3)
        {
            Soul.Seeks = Now + .8;
            if (FindCover(Soul)) { Do(Soul, EDoes::Hides, 7. + 5. * Roll(Soul), Now); break; }
        }
        Steer(Soul, Now);
        break;

    case EDoes::Breathes:
        Still(true);
        if (!bOver) break;
        if (Quiet < 5. && Here < Soul.Enough * .75) Do(Soul, EDoes::Runs, 4. + 4. * Roll(Soul), Now);
        else if (!GoesBack(Soul, Now))
        {
            const double Luck = Roll(Soul);
            if (Luck < .3) Do(Soul, EDoes::Phones, 6. + 6. * Roll(Soul), Now);
            else if (Luck < .62)        // he stays where he is and looks back, until he goes on with his walk
            {
                Soul.Then = EDoes::Calm;
                Soul.bShock = Roll(Soul) < .35;
                Do(Soul, EDoes::Stares, FMath::Max(4. + 5. * Roll(Soul), 8. - Quiet), Now);
                Soul.bLight = false;
            }
            else Do(Soul, EDoes::Leaves, 4. + 5. * Roll(Soul), Now);
        }
        break;

    case EDoes::Leaves:
        if (Ped.bTaken) break;
        if (Quiet >= 8. && (bOver || Now >= Soul.Seeks))       // who has a chair there turns round as soon as he dares, the others when they have gone far enough
        {
            Soul.Seeks = Now + 1.;
            if (GoesBack(Soul, Now)) break;
            if (bOver) { Let(Soul); break; }
        }
        Steer(Soul, Now);
        break;

    case EDoes::Phones:
        Still(false);
        if (bOver) Do(Soul, EDoes::Leaves, 4. + 5. * Roll(Soul), Now);
        break;

    case EDoes::Tends:
    {
        const APalmPed* const Hurt = Soul.Hurt.Get();
        FSoul* const Low = Hurt && Hurt->IsAvailable() ? SoulOf(*Hurt) : nullptr;       // he is not hurt, he only does not dare to get up
        if (!Hurt || (Hurt->IsAvailable() && !(Low && Low->bFlat)) || bOver)
        {
            Soul.Then = Hurt && Hurt->IsAvailable() && Own() ? EDoes::Calm : EDoes::Leaves;
            Soul.bShock = false;
            Do(Soul, EDoes::Stares, .8 + Roll(Soul), Now);
            Soul.bLight = false;
            if (Soul.Then != EDoes::Calm || bOver || FVector::DistSquared2D(P, Hurt->GetActorLocation()) > FMath::Square(260.)) break;
            Soul.Until += 2.;       // a word to him, now that he is up again
            Soul.From = Hurt->GetActorLocation();
            if (!Ped.Motion.IsGesturing()) Ped.Motion.Gesture(TEXT("Talk"));
            break;
        }
        const FVector Lies = Hurt->Outfit && !Low ? Hurt->Outfit->Bounds.Origin : Hurt->GetActorLocation();
        const double Beside = Soul.bSecond ? 170. : 82.;
        const FVector Nose = Low ? Hurt->GetActorForwardVector().GetSafeNormal2D() : FVector::ZeroVector, Aside = FearAside(Nose), Spot = Lies + Nose * 24. + Aside * (FVector::DotProduct(P - Lies, Aside) < 0. ? -80. : 80.);
        if (!Soul.bThere)
        {
            if (Now >= Soul.Checks)
            {
                if (Soul.Checks > 0. && FVector::DistSquared2D(P, Soul.Last) < FMath::Square(30.) && ++Soul.Stuck > 3) { Let(Soul); break; }
                Soul.Checks = Now + .5;
                Soul.Last = P;
            }
            Ped.Phase = 0.f;
            Ped.Goal = Low ? Spot + (Spot - P).GetSafeNormal2D() * 32. : Lies + (P - Lies).GetSafeNormal2D() * (Beside - 40.);
            Ped.GetCharacterMovement()->MaxWalkSpeed = FVector::DistSquared2D(P, Lies) < FMath::Square(320.) ? 150.f : Soul.Speed;
            if (Low ? FVector::DistSquared2D(P, Spot) > FMath::Square(40.) : FVector::DistSquared2D(P, Lies) > FMath::Square(Beside + 22.)) break;
            Soul.bThere = true;
            Soul.Until = Now + 10. + 9. * Roll(Soul);
            Soul.Next = Now + 1.7 + 1.2 * Roll(Soul);
        }
        if (Low && Now >= Soul.Next)        // a hand on his shoulder, and up they both get
        {
            Low->Then = EDoes::Calm;
            Low->bShock = false;
            Do(*Low, EDoes::Stares, 3.5 + 3. * Roll(*Low), Now);
            Low->bLight = false;
            Low->From = P;          // he looks at him
        }
        Still(false);
        Ped.Faces = Lies + Nose * 34.;      // to his shoulders
        Ped.FacesFor = .5f;
        break;
    }

    case EDoes::Returns:
    {
        FVector Chair;
        UPalmLife* const Life = UPalmLife::Of(GetWorld());
        if (!Life || bOver || !Life->HasLeftSeat(Ped, Chair)) { Let(Soul); break; }
        if (FVector::DistSquared2D(P, Chair) < FMath::Square(1100.) && Now >= Soul.Next)
        {
            Soul.Next = Now + .8;
            --Rays;
            if (Life->SitAgain(Ped))
            {
                ++SatAgain;
                Let(Soul, true);
                break;
            }
        }
        if (Now >= Soul.Checks)
        {
            if (Soul.Checks > 0. && FVector::DistSquared2D(P, Soul.Last) < FMath::Square(25.) && ++Soul.Stuck > 4) { Let(Soul); break; }
            Soul.Checks = Now + .6;
            Soul.Last = P;
        }
        if (!Soul.bRouted)
        {
            // Along the pavement that passes the chair, if it is the one he is on.
            TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
            PalmBeachWalk::Stretches(Chair, 1600., Ways);
            const PalmBeachWalk::FStretch* Best = nullptr;
            for (const PalmBeachWalk::FStretch& Each : Ways)
                if (FMath::PointDistToSegment(FVector(P.X, P.Y, 0.), FVector(Each.From.X, Each.From.Y, 0.), FVector(Each.To.X, Each.To.Y, 0.)) < Each.Half + 260. && (!Best || Each.Away < Best->Away)) Best = &Each;
            if (!Best) { Let(Soul); break; }
            Soul.Goal = Best->Near + FearAside((Best->To - Best->From).GetSafeNormal2D()) * (Soul.Side * FMath::Min(Best->Half * .5, 80.));
            Soul.bRouted = true;
        }
        Ped.Phase = 0.f;
        Ped.Goal = Soul.Goal;
        Ped.GetCharacterMovement()->MaxWalkSpeed = FVector::DistSquared2D(P, Chair) > FMath::Square(1400.) ? Soul.Speed : FMath::Min(Soul.Speed, 165.f);
        break;
    }

    default: break;
    }
}

// ---- Where they run.

// Room for a body on the straight way there, above kerbs and below awnings; a table that was thrown over does not hold him up, so he has to mind it himself.
bool UPalmFear::Free(const APalmPed& Ped, const FVector& To, double* OutFree)
{
    --Rays;
    const FVector P = Ped.GetActorLocation() + FVector(0., 0., 8.), End(To.X, To.Y, P.Z);
    FHitResult Hit;
    FCollisionObjectQueryParams Things(ECC_WorldStatic);
    Things.AddObjectTypesToQuery(ECC_PhysicsBody);
    const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, P, End, FQuat::Identity, Things, FCollisionShape::MakeCapsule(28.f, 52.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmFearWay), false, &Ped));
    if (OutFree) *OutFree = bHit ? double(Hit.Distance) : FVector::Dist2D(P, End);
    return !bHit;
}

void UPalmFear::Steer(FSoul& Soul, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    const FVector P = Ped.GetActorLocation();
    Ped.Phase = 0.f;
    // A pair: the one who follows stays beside the other.
    if (const APalmPed* const Mate = Soul.bLeads ? nullptr : Soul.Mate.Get())
        if (const FSoul* const Her = SoulOf(*Mate); Her && Her->Does == Soul.Does && Her->bRouted && FVector::DistSquared2D(Mate->GetActorLocation(), P) < FMath::Square(1300.))
        {
            const FVector Goes = (Her->Goal - Mate->GetActorLocation()).GetSafeNormal2D();
            const double Behind = FVector::DotProduct(Mate->GetActorLocation() - P, Goes);
            Soul.Goal = Her->Goal + FearAside(Goes) * (Soul.Side < 0.f ? -78. : 78.);
            Soul.bRouted = true;
            Soul.Next = Now + 1.;
            Ped.Goal = Soul.Goal;
            Ped.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(Her->Speed * float(FMath::Clamp(1. + Behind / 700., .86, 1.16)), FearJump - 5.f);
            return;
        }
    if (Now >= Soul.Checks)
    {
        const bool bStands = Soul.Checks > 0. && FVector::DistSquared2D(P, Soul.Last) < FMath::Square(Soul.Speed * .45 * .3);
        Soul.Checks = Now + .45;
        Soul.Last = P;
        Soul.Stuck = uint8(bStands ? Soul.Stuck + 1 : FMath::Max(0, Soul.Stuck - 1));
        if (Soul.Stuck >= 4 && Soul.Does == EDoes::Runs) { Do(Soul, EDoes::Cowers, 2.5 + 3. * Roll(Soul), Now); return; }       // into a corner
        if (Soul.Stuck >= 6) { Let(Soul); return; }
        if (bStands) { Soul.bProbes = true; Soul.bRouted = false; }
    }
    if ((!Soul.bRouted || Now > Soul.Next || FVector::DistSquared2D(P, Soul.Goal) < FMath::Square(140.)) && Rays > 0)
    {
        const EDoes Was = Soul.Does;
        Route(Soul, Now);
        if (Soul.Does != Was) return;
    }
    if (!Soul.bRouted) return;
    Ped.Goal = Soul.Goal;
    Ped.GetCharacterMovement()->MaxWalkSpeed = Soul.Speed;
    if (Now >= Soul.SwerveUntil)        // round who is in his way
    {
        const FVector Goes = (Soul.Goal - P).GetSafeNormal2D(), Right = FearAside(Goes);
        float Keeps = 0.f;
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            const ACharacter* const Other = Each.Get();
            if (!Other || Other == &Ped) continue;
            const FVector To = Other->GetActorLocation() - P;
            const double Ahead = FVector::DotProduct(To, Goes), Off = FVector::DotProduct(To, Right);
            if (Ahead < 15. || Ahead > 200. || FMath::Abs(Off) > 62. || FMath::Abs(To.Z) > 150. || Other->IsHidden()) continue;
            Keeps = Off > 0. ? -27.f : 27.f;
            break;
        }
        if (Keeps == 0.f && Now >= Soul.Feels && Rays > 0)      // and round a tree, a lamp post, a table
        {
            Soul.Feels = Now + .3;
            --Rays;
            if (const UPalmLife* const Life = UPalmLife::Of(GetWorld()))
                if (const double Far = FVector::Dist2D(Soul.Goal, P); Far > 150.) Keeps = Life->Around(Ped, Goes, FMath::Min(190., Far - 40.));
            if (Keeps != 0.f) Rays -= 2;
        }
        Ped.Swerve = Keeps;
        Soul.SwerveUntil = Keeps != 0.f ? Now + .35 : 0.;
    }
    if (Soul.Does == EDoes::Runs && Now >= Soul.Glances)
    {
        Soul.Glances = Now + 2.4 + 3. * Roll(Soul);
        if (UPalmReact* const React = UPalmReact::Of(GetWorld())) React->Notice(Ped, nullptr, Soul.From + FVector(0., 0., 60.), .8f);
    }
}

// The next stretch: along a pavement that leads away from it, rather a long one and the one he is on. At its end round the corner or over the street. Where there is none
// near him, or something is in his way, the freest way among those that lead away and not onto the road.
void UPalmFear::Route(FSoul& Soul, double Now)
{
    APalmPed& Ped = *Soul.Ped;
    const FVector P = Ped.GetActorLocation(), Goes = Ped.GetVelocity().GetSafeNormal2D();
    FVector Away = (P - Soul.From).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away = Ped.GetActorForwardVector().GetSafeNormal2D();
    const double Here = FVector::Dist2D(P, Soul.From);
    const bool bProbes = Soul.bProbes;
    Soul.bProbes = false;
    // On the road he runs off it by the shortest way, and not along it before the car.
    if (!bProbes && PalmBeachTraffic::OnCarriageway(P.X, P.Y))
    {
        TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
        PalmBeachWalk::Stretches(P, 2600., Ways);
        const PalmBeachWalk::FStretch* Best = nullptr;
        double Least = 1.e9;
        for (const PalmBeachWalk::FStretch& Way : Ways)
        {
            const double Passes = FMath::PointDistToSegment(FVector(Soul.From.X, Soul.From.Y, 0.), FVector(P.X, P.Y, 0.), FVector(Way.Near.X, Way.Near.Y, 0.));
            const double Costs = Way.Away + (Here > 200. && Passes < FMath::Min(Here * .8, 300.) ? 1400. : 0.);
            if (Costs >= Least || FMath::Abs(Way.Near.Z + FearHip - P.Z) > 250.) continue;
            Least = Costs;
            Best = &Way;
        }
        if (Best)
        {
            Soul.Goal = Best->Near + FVector(0., 0., FearHip) + (Best->Near - P).GetSafeNormal2D() * FMath::Min(Best->Half * .5, 60.);
            Soul.bRouted = true;
            Soul.Next = Now + FMath::Clamp(Best->Away / Soul.Speed, .6, 5.);
            return;
        }
    }
    if (!bProbes)
    {
        struct FPlan { double Score; FVector Goal; bool bOn; };
        TArray<FPlan, TInlineAllocator<32>> Plans;
        TArray<FVector, TInlineAllocator<8>> Armed;         // nobody runs up to an officer with his gun out, if there is another way
        for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
            if (const APalmPed* const Cop = Cast<APalmPed>(One.Get()); Cop && Cop->IsOfficer() && Cop->IsAvailable() && !Cop->IsHidden() && FVector::DistSquared2D(Cop->GetActorLocation(), P) < FMath::Square(1800.)) Armed.Add(Cop->GetActorLocation());
        TArray<PalmBeachWalk::FStretch, TInlineAllocator<16>> Ways;
        PalmBeachWalk::Stretches(P, 1700., Ways);
        for (const PalmBeachWalk::FStretch& Way : Ways)
        {
            const double Whole = FVector::Dist2D(Way.From, Way.To);
            if (Whole < 500. || FMath::Abs(Way.Near.Z + FearHip - P.Z) > 250.) continue;
            const FVector Line = (Way.To - Way.From).GetSafeNormal2D();
            const double U = FMath::Clamp(FVector::DotProduct(P - Way.From, Line), 0., Whole);
            for (const double Sense : {1., -1.})
            {
                const double Room = Sense > 0. ? Whole - U : U, Gains = FVector::DotProduct(Line * Sense, Away);
                if (Room < 280. || Gains < -.3) continue;
                FVector Goal = FMath::Lerp(Way.From, Way.To, FMath::Clamp((U + Sense * FMath::Min(Room - 60., 1100. + 700. * Soul.Nerve)) / Whole, 0., 1.)) + FearAside(Line) * (Soul.Side * FMath::Min(Way.Half * .75, 130.));
                Goal.Z += FearHip;
                const double Passes = FMath::PointDistToSegment(FVector(Soul.From.X, Soul.From.Y, 0.), FVector(P.X, P.Y, 0.), FVector(Goal.X, Goal.Y, 0.));
                const FVector Soon = P + (Goal - P).GetClampedToMaxSize2D(1400.);
                const bool bMeets = Armed.ContainsByPredicate([&P, &Soon](const FVector& Cop) { return FMath::PointDistToSegment(FVector(Cop.X, Cop.Y, 0.), FVector(P.X, P.Y, 0.), FVector(Soon.X, Soon.Y, 0.)) < 190.; });
                Plans.Add({Gains * 1.2 + FMath::Min(Room, 1500.) / 3000. - Way.Away / 1700. * .9 + FVector::DotProduct(Line * Sense, Goes) * .25 - (Here > 400. && Passes < Here * .7 ? .8 : 0.) - (bMeets ? .7 : 0.) + .12 * Roll(Soul), Goal, Way.Away < Way.Half + 30.});
            }
        }
        Plans.Sort([](const FPlan& A, const FPlan& B) { return A.Score > B.Score; });
        for (int32 I = 0; I < FMath::Min(3, Plans.Num()); ++I)
        {
            if (Plans[I].Score < -.2) continue;
            double Open = 0.;
            if (!Free(Ped, P + (Plans[I].Goal - P).GetClampedToMaxSize2D(Plans[I].bOn ? 400. : 1000.), &Open) && (!Plans[I].bOn || Open < 130.)) continue;       // on the pavement something farther off is no matter, he goes round it
            Soul.Goal = Plans[I].Goal;
            Soul.bRouted = true;
            Soul.Next = Now + 3. + Roll(Soul);
            return;
        }
    }
    const double First = Roll(Soul) < .5 ? 1. : -1.;
    double Best = -1.e9, Room = 0.;
    FVector Goal = P;
    for (const double Turned : {0., 34., -34., 68., -68., 102., -102.})
    {
        if (bProbes && Turned == 0.) continue;
        const FVector Way = Away.RotateAngleAxis(Turned * First, FVector::UpVector);
        double Open = 0.;
        Free(Ped, P + Way * 750., &Open);
        const FVector End = P + Way * FMath::Max(0., Open - 45.);
        const double Score = FMath::Min(Open, 700.) / 700. - FMath::Abs(Turned) / 220. - (PalmBeachTraffic::OnCarriageway(End.X, End.Y) ? .5 : 0.);
        if (Score <= Best) continue;
        Best = Score;
        Room = Open;
        Goal = End;
        if (Score > .8) break;
    }
    if (Room < 160.)
    {
        if (Soul.Does == EDoes::Runs) Do(Soul, EDoes::Cowers, 2.5 + 3.5 * Roll(Soul), Now);
        else Let(Soul);
        return;
    }
    Soul.Goal = Goal;
    Soul.bRouted = true;
    Soul.Next = Now + .8 + .5 * Roll(Soul);
}

// A place a few steps off where something stands close before him, between him and it.
bool UPalmFear::FindCover(FSoul& Soul)
{
    const APalmPed& Ped = *Soul.Ped;
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    const FVector P = Ped.GetActorLocation();
    const FVector Away = (P - Soul.From).GetSafeNormal2D(), Eye(Soul.From.X, Soul.From.Y, FMath::Max(Soul.From.Z, P.Z) + 45.);
    if (!Life || Away.IsNearlyZero()) return false;
    if (Own() && Behind(Soul)) return true;
    const double First = Roll(Soul) < .5 ? 1. : -1.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFearCover), false, &Ped);
    if (const APlayerController* const PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn()) Query.AddIgnoredActor(PC->GetPawn());
    struct FTry { double Turned, Far; };
    for (const FTry& Each : {FTry{0., 260.}, FTry{45., 330.}, FTry{-45., 330.}, FTry{20., 560.}, FTry{-20., 560.}, FTry{90., 300.}, FTry{-90., 300.}, FTry{60., 620.}, FTry{-60., 620.}})
    {
        if (Rays <= 0) return false;
        const FVector At = P + Away.RotateAngleAxis(Each.Turned * First, FVector::UpVector) * Each.Far, Low = At - FVector(0., 0., 42.);
        double Off = 0.;
        if (PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Off)) continue;
        --Rays;
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Low, ECC_Visibility, Query)) continue;
        const double Before = FVector::Dist2D(Hit.ImpactPoint, Low);
        FVector Floor;
        if (Before < 38. || Before > 230. || !Life->Standable(At, P.Z - FearHip, Floor) || !Free(Ped, At)) continue;
        Soul.Goal = Floor + FVector(0., 0., FearHip);
        return true;
    }
    return false;
}

// What stands there tells it: lines from the danger, past him to the left and to the right. Where one is stopped by a trunk, a post, a bench or a car, there is a place on its far side.
bool UPalmFear::Behind(FSoul& Soul)
{
    const APalmPed& Ped = *Soul.Ped;
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    const FVector P = Ped.GetActorLocation(), Eye(Soul.From.X, Soul.From.Y, FMath::Max(Soul.From.Z, P.Z) + 45.), Away = (P - Soul.From).GetSafeNormal2D(), Right = FearAside(Away);
    if (Away.IsNearlyZero() || FVector::DistSquared2D(P, Soul.From) < FMath::Square(300.)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFearBehind), false, &Ped);
    if (const APlayerController* const PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn()) Query.AddIgnoredActor(PC->GetPawn());
    for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))        // nobody hides behind somebody else
        if (const ACharacter* const Who = One.Get(); Who && FVector::DistSquared2D(Who->GetActorLocation(), P) < FMath::Square(1300.)) Query.AddIgnoredActor(Who);
    const double First = Roll(Soul) < .5 ? 1. : -1.;
    double Least = 760.;
    for (int32 K = 0; K < 15 && Rays > 3; ++K)
    {
        const FVector Aim = P + Right * (First * ((K + 1) / 2) * (K % 2 ? 58. : -58.)) + Away * 480. - FVector(0., 0., 40.), Line = (Aim - Eye).GetSafeNormal();
        FHitResult Hit, Rear;
        --Rays;
        if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Aim, ECC_Visibility, Query) || FVector::DotProduct(Hit.ImpactPoint - P, Away) < -450. || Hit.ImpactNormal.Z > .7) continue;
        if (const APalmVehicle* const Car = Cast<APalmVehicle>(Hit.GetActor()); Car && (Car->IsInTraffic() || FMath::Abs(Car->GetSignedSpeed()) > 30.f)) continue;      // that one drives off
        --Rays;
        if (!GetWorld()->LineTraceSingleByChannel(Rear, Hit.ImpactPoint + Line * 300., Hit.ImpactPoint + Line, ECC_Visibility, Query) || Rear.bStartPenetrating) continue;       // a house, or something against one
        const FVector At = FVector(Rear.ImpactPoint.X, Rear.ImpactPoint.Y, P.Z) + Line.GetSafeNormal2D() * 52.;
        const double Far = FVector::Dist2D(At, P), Kerb = PalmBeachTraffic::OnCarriageway(Rear.ImpactPoint.X, Rear.ImpactPoint.Y) ? 16. : 55.;       // behind a car that is parked there he may squat right at the kerb
        FVector Floor;
        if (Far >= Least || FVector::DotProduct(At - P, Away) < -160. || !Life->Standable(At, P.Z - FearHip, Floor, true, Kerb) || !Free(Ped, At)) continue;
        if (Souls.ContainsByPredicate([&](const FSoul& Other) { return &Other != &Soul && Other.Does == EDoes::Hides && FVector::DistSquared2D(Other.Goal, At) < FMath::Square(75.); })) continue;
        Least = Far;
        Soul.Goal = Floor + FVector(0., 0., FearHip);
    }
    return Least < 760.;
}

// Room to lie there at full length, the ground even, and nobody there yet.
bool UPalmFear::CanLie(const FSoul& Soul)
{
    const APalmPed& Ped = *Soul.Ped;
    const FVector P = Ped.GetActorLocation(), Nose = Ped.GetActorForwardVector().GetSafeNormal2D(), Floor = P - FVector(0., 0., FearHip);
    if (Ped.bSits || Ped.bTaken || Rays < 4 || PalmBeachTraffic::OnCarriageway(P.X, P.Y)) return false;
    if (Souls.ContainsByPredicate([&](const FSoul& Other) { return &Other != &Soul && Other.bFlat && Other.Ped.IsValid() && FVector::DistSquared2D(Other.Ped->GetActorLocation(), P) < FMath::Square(190.); })) return false;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
        if (const APalmVehicle* const Car = Each.Get(); Car && !Car->IsHidden() && FVector::DistSquared2D(Car->GetActorLocation(), P) < FMath::Square(900.) && GapTo(*Car, P) < 105.) return false;
    Rays -= 3;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmFearLie), false, &Ped);
    FCollisionObjectQueryParams Things(ECC_WorldStatic);
    Things.AddObjectTypesToQuery(ECC_PhysicsBody);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByObjectType(Hit, Floor + Nose * 78. + FVector(0., 0., 34.), Floor - Nose * 90. + FVector(0., 0., 34.), FQuat::Identity, Things, FCollisionShape::MakeSphere(22.f), Query)) return false;
    for (const double Far : {74., -92.})
    {
        const FVector Under = Floor + Nose * Far;
        if (!GetWorld()->LineTraceSingleByObjectType(Hit, Under + FVector(0., 0., 40.), Under - FVector(0., 0., 30.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) || FMath::Abs(Hit.ImpactPoint.Z - Floor.Z) > 9.) return false;
    }
    return true;
}

// ---- What it does to the others.

void UPalmFear::Spread(FSoul& Soul, double Now)
{
    if (Soul.Hop >= 3 || Now < Soul.Shows || Now - DangerAt > 9. || CVarFearCatch.GetValueOnGameThread() == 0) return;
    if (Soul.Does != EDoes::Runs && Soul.Does != EDoes::Cowers) return;
    Soul.Shows = Now + .5;
    const APalmPed& Ped = *Soul.Ped;
    const FVector P = Ped.GetActorLocation();
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    int32 Most = 2;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Next = Cast<APalmPed>(Each.Get());
        if (!Next || Next == &Ped || FVector::DistSquared(Next->GetActorLocation(), P) > FMath::Square(850.) || SoulOf(*Next) || !MayFear(*Next) || Roll(Soul) > .45 || (Life && Life->IsSheltered(*Next)) ||
            Caught.ContainsByPredicate([Next](const FCaught& One) { return One.Ped.Get() == Next; })) continue;
        if (Rays <= 0) return;
        --Rays;
        if (GetWorld()->LineTraceTestByObjectType(P + FVector(0., 0., 60.), Next->GetActorLocation() + FVector(0., 0., 60.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmFearSees), false))) continue;
        Caught.Add({Next, Soul.From, Soul.Loud, uint8(Soul.Hop + 1)});
        if (--Most <= 0) return;
    }
}

// Once it is quiet somebody looks after those who lie there: one kneels down beside him, one stands by.
void UPalmFear::Care(double Now)
{
    if (Now < NextCare) return;
    NextCare = Now + .7;
    const double Quiet = Now - DangerAt;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        if (APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && !Ped->IsOfficer() && !Ped->IsHidden() && !Ped->bAsked && (!Ped->IsAvailable() || FPalmFightPort::Decide(*Ped, 0.f))) Fell.AddUnique(Ped);
    for (int32 I = Fell.Num() - 1; I >= 0; --I)
    {
        APalmPed* const Ped = Fell[I].Get();
        if (Ped && (!Ped->IsAvailable() || FPalmFightPort::Decide(*Ped, 0.f))) continue;
        Fell.RemoveAtSwap(I);
        if (!Ped || Quiet > 45. || !MayFear(*Ped) || SoulOf(*Ped)) continue;
        FSoul& Soul = Meet(*Ped);
        Soul.From = Danger;
        Do(Soul, Roll(Soul) < .6 ? EDoes::Runs : EDoes::Leaves, 6. + 5. * Roll(Soul), Now);
    }
    if (Quiet < 5.5 || Quiet > 70.) return;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    const UPalmLife* const Life = UPalmLife::Of(GetWorld());
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Hurt = Cast<APalmPed>(Each.Get());
        const FSoul* const Low = Own() && Hurt && Hurt->IsAvailable() ? SoulOf(*Hurt) : nullptr;       // or he only does not dare to get up
        if (!Hurt || (Hurt->IsAvailable() && !(Low && Low->bFlat && Quiet > 11.)) || Hurt->IsHidden() || !Hurt->Outfit) continue;
        const FVector Lies = Low ? Hurt->GetActorLocation() : Hurt->Outfit->Bounds.Origin;
        if ((Him && FVector::DistSquared2D(Him->GetActorLocation(), Lies) < FMath::Square(700.)) || PalmBeachTraffic::OnCarriageway(Lies.X, Lies.Y)) continue;       // not while he stands over him
        int32 There = 0;
        for (const FSoul& Soul : Souls) There += Soul.Does == EDoes::Tends && Soul.Hurt.Get() == Hurt;
        if (There >= (Low ? 1 : 2) || (There == 1 && Quiet < 9.)) continue;
        struct FNear { APalmPed* Ped; double Far; };
        TArray<FNear, TInlineAllocator<48>> Who;
        for (const TWeakObjectPtr<ACharacter>& Other : UPalmRoster::People(GetWorld()))
        {
            APalmPed* const Ped = Cast<APalmPed>(Other.Get());
            if (!Ped || !MayFear(*Ped) || Ped->bSits || (Life && Life->IsSheltered(*Ped)) || Ped->GetRosterIndex() % 5 == 3) continue;
            const FSoul* const Has = SoulOf(*Ped);
            if (Has ? Has->Does != EDoes::Leaves && Has->Does != EDoes::Phones && Has->Does != EDoes::Breathes : Ped->bTaken || Ped->FleeLeft > 0.f) continue;
            const double Far = FVector::DistSquared2D(Ped->GetActorLocation(), Lies);
            if (Far < FMath::Square(3800.) && FMath::Abs(Ped->GetActorLocation().Z - Lies.Z) < 250.) Who.Add({Ped, Far});
        }
        Who.Sort([](const FNear& A, const FNear& B) { return A.Far < B.Far; });
        for (int32 I = 0; I < FMath::Min(3, Who.Num()) && Rays > 0; ++I)
        {
            APalmPed& Ped = *Who[I].Ped;
            if (!Free(Ped, Lies + (Ped.GetActorLocation() - Lies).GetSafeNormal2D() * 90.)) continue;
            FSoul& Soul = Meet(Ped);
            Soul.From = Danger;
            Soul.Hurt = Hurt;
            Soul.bSecond = There > 0;
            Do(Soul, EDoes::Tends, 26., Now);
            return;
        }
    }
}

void UPalmFear::Over(double Now)
{
    if (!bIncident || Souls.Num() || Now - DangerAt < 14.) return;
    bIncident = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_FEAR over %d after=%.1f bangs=%d people=%d caught_from_others=%d flinches=%d runs=%d cowers=%d hides=%d into_houses=%d freezes=%d phones=%d tends=%d back_to_chairs=%d t=%.1f"),
        Incidents, Now - Began, Bangs, People, Shared, Counts[int32(EDoes::Flinches)], Counts[int32(EDoes::Runs)], Counts[int32(EDoes::Cowers)], Counts[int32(EDoes::Hides)], Sheltered, Counts[int32(EDoes::Freezes)],
        Counts[int32(EDoes::Phones)], Counts[int32(EDoes::Tends)], SatAgain, Now);
    Report();
}

void UPalmFear::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const uint64 From = FPlatformTime::Cycles64();
    const double Now = GetWorld()->GetTimeSeconds();
    Rays = (PalmCity::Now(GetWorld()).Late > .2f ? FearRays / 2 : FearRays) * (Own() ? 2 : 1);
    if (Now >= NextCars && IsOn()) Cars(Now);
    if (Souls.IsEmpty() && Caught.IsEmpty() && !bIncident) return;
    if (!IsOn())        // switched off: they run on for a moment and are as they were
    {
        for (int32 I = Souls.Num() - 1; I >= 0; --I)
        {
            if (APalmPed* const Ped = Souls[I].Ped.Get())
            {
                const bool bRuns = Souls[I].Does == EDoes::Runs && !Ped->bTaken;
                const FVector To = Ped->Goal;
                Let(Souls[I]);
                if (bRuns) { Ped->FleeLeft = 3.f; Ped->Phase = 0.f; Ped->Goal = To; }
            }
            Drop(I);
        }
        Caught.Reset();
        Fell.Reset();
        bIncident = false;
        return;
    }
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (const APawn* const Him = PC ? PC->GetPawn() : nullptr; bHunts && Him) Danger = Him->GetActorLocation();
    for (int32 I = Souls.Num() - 1; I >= 0; --I)
    {
        FSoul& Soul = Souls[I];
        APalmPed* const Ped = Soul.Ped.Get();
        if (!Ped) { Drop(I); continue; }
        // Down, struck, in a car, or put somewhere else: that is not for fear any more.
        if (!Ped->IsAvailable() || Ped->IsHidden() || Ped->bChasing || Ped->bAsked || FPalmFightPort::Decide(*Ped, 0.f) || (Soul.Does != EDoes::Waits && Soul.Does != EDoes::Calm && !Ped->bScared))
        {
            if (Ped->bScared) Ped->FleeLeft = Ped->Swerve = 0.f;
            Drop(I);
            continue;
        }
        // Who reels or lies there has no time to be afraid: it waits for him, and nobody takes him for one who runs against a wall.
        if (PalmStagger::Holds(*Ped))
        {
            for (double* const When : {&Soul.Since, &Soul.Until, &Soul.Next, &Soul.Thinks, &Soul.Seeks}) *When += DeltaSeconds;
            Soul.Checks = 0.;
            continue;
        }
        if (Soul.Does != EDoes::Calm && Now >= Soul.Thinks)
        {
            Soul.Thinks = Now + FearBeat;
            Think(Soul, Now);
            Spread(Soul, Now);
        }
        if (Soul.Does == EDoes::Calm) Drop(I);
    }
    for (const FCaught& Each : Caught)
        if (APalmPed* const Ped = Each.Ped.Get(); Ped && MayFear(*Ped) && !SoulOf(*Ped))
        {
            ++Shared;
            Startle(*Ped, Each.From, FVector::Dist2D(Ped->GetActorLocation(), Each.From), Each.Loud, Each.Hop, Now);
        }
    Caught.Reset();
    Care(Now);
    Over(Now);
    const uint64 Took = FPlatformTime::Cycles64() - From;
    Cycles += Took;
    MostCycles = FMath::Max(MostCycles, Took);
    ++Frames;
}

// ---- What the bodies show of it.

bool UPalmFear::LetsGo(const APalmPed& Ped) const
{
    const FSoul* const Soul = Ped.bScared ? SoulOf(Ped) : nullptr;
    return Soul && (Soul->Does == EDoes::Flinches || Soul->Does == EDoes::Freezes || Soul->Does == EDoes::Cowers || Soul->Does == EDoes::Runs || Soul->Does == EDoes::Hides || Soul->Does == EDoes::Tends);
}

bool UPalmFear::PoseOf(const APalmPed& Ped, bool bOnChair, EPalmPose& OutPose, float& OutRush) const
{
    const FSoul* const Soul = Ped.bScared ? SoulOf(Ped) : nullptr;
    if (!Soul) return false;
    OutPose = EPalmPose::None;
    OutRush = 1.5f;
    if (Soul->Aside > 0. && !bOnChair) return true;     // his arms are free while he jumps
    switch (Soul->Does)
    {
    case EDoes::Flinches: OutPose = bOnChair ? EPalmPose::Cringe : EPalmPose::Flinch; OutRush = 3.2f; return true;
    case EDoes::Freezes:  OutPose = bOnChair ? EPalmPose::Cringe : Soul->bShock ? EPalmPose::Shock : EPalmPose::HandsUp; OutRush = 2.4f; return true;
    case EDoes::Cowers:   OutPose = bOnChair ? EPalmPose::Cringe : Soul->bFlat ? EPalmPose::Prone : EPalmPose::Cower; OutRush = 2.2f; return true;
    case EDoes::Runs:     OutPose = bOnChair ? EPalmPose::Cringe : GetWorld()->GetTimeSeconds() < Soul->LowUntil ? EPalmPose::Shield : EPalmPose::None; OutRush = 2.f; return true;
    case EDoes::Hides:    OutPose = bOnChair ? EPalmPose::Cringe : Soul->bThere ? EPalmPose::Hide : EPalmPose::Shield; OutRush = 1.8f; return true;
    case EDoes::Stares:   if (Soul->bRises) { OutRush = .62f; return true; } if (bOnChair || (Soul->bLight && !Soul->bShock)) return false; OutPose = Soul->bShock ? EPalmPose::Shock : EPalmPose::None; return true;
    case EDoes::Breathes: OutPose = Soul->bShock ? EPalmPose::Shock : Soul->Dice % 3 ? EPalmPose::Hips : EPalmPose::None; OutRush = 1.f; return true;
    case EDoes::Phones:   OutPose = EPalmPose::Phone; OutRush = 1.f; return true;
    case EDoes::Tends:    OutPose = !Soul->bThere ? EPalmPose::None : !Soul->bSecond ? EPalmPose::Kneel : Soul->Dice % 2 ? EPalmPose::Phone : EPalmPose::Shock; OutRush = 1.f; return true;
    case EDoes::Leaves:   return true;
    default: return false;
    }
}

bool UPalmFear::Looks(const APalmPed& Ped, bool& bOutRuns) const
{
    const FSoul* const Soul = Ped.bScared ? SoulOf(Ped) : nullptr;
    bOutRuns = Soul && Soul->Does == EDoes::Runs;
    return Soul && Soul->Does != EDoes::Flinches && Soul->Does != EDoes::Cowers && Soul->Does != EDoes::Tends;
}

void UPalmFear::Report() const
{
    FString Now;
    for (const FSoul& Soul : Souls) if (const APalmPed* const Ped = Soul.Ped.Get()) Now += FString::Printf(TEXT(" %d:%s"), Ped->GetRosterIndex(), Name(Soul.Does));
    UE_LOG(LogTemp, Display, TEXT("PALM_FEAR report on=%d incidents=%d afraid=%d mean_ms=%.4f most_ms=%.3f frames=%d%s"), IsOn() ? 1 : 0, Incidents, Souls.Num(),
        Frames > 0 ? FPlatformTime::ToMilliseconds64(Cycles) / Frames : 0., FPlatformTime::ToMilliseconds64(MostCycles), Frames, *Now);
}

static FAutoConsoleCommandWithWorld GPalmFearReportCommand(TEXT("palm.Fear.Report"), TEXT("Writes who is afraid now and what he does about it, and what the thinking costs, to the log."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (const UPalmFear* const Fear = UPalmFear::Of(World)) Fear->Report(); }));
