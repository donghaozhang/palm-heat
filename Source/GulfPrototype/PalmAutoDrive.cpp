#include "PalmAutoDrive.h"
#include "PalmCityState.h"
#include "PalmLightPlan.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmPortSeams.h"
#include "PalmRoster.h"
#include "PalmTyre.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"

#include "PalmMapBeach_Lanes.inl"

namespace
{
constexpr double Bit = 150.;                // between two points of the line, cm
constexpr double Calm = 330., Hard = 620.;  // how he brakes, cm/s²

/** On a wet road the tyres have less to give: he brakes sooner and takes the bends slower. */
double InRain(const UWorld* World, double Asks) { return Asks * FMath::Lerp(1., .74, double(UPalmTyres::Wet(World))); }
constexpr double Reaches = 13000.;          // so much of the line is always laid ahead
constexpr double Fastest = 2600.;           // when he races, cm/s: he still has to see far enough to stop
constexpr double LeftBend = 800.;           // how wide he turns left in a crossing

struct FStreet { FVector2D A, B, On; double Long; };

FStreet StreetOf(int32 Lane)
{
    const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[Lane];
    FStreet S{FVector2D(L.az, L.ax) * 100., FVector2D(L.bz, L.bx) * 100., FVector2D::ZeroVector, 0.};
    S.Long = FVector2D::Distance(S.A, S.B);
    S.On = (S.B - S.A) / FMath::Max(1., S.Long);
    return S;
}

// Half its length and half its width: the box that really runs into things.
FVector2D BoxOf(const APalmVehicle& Car)
{
    const UBoxComponent* const Hull = Cast<UBoxComponent>(Car.GetRootComponent());
    return FVector2D(Hull ? Hull->GetScaledBoxExtent() : Car.GetHullExtentOld());
}

constexpr int32 LaneTotal = UE_ARRAY_COUNT(PalmMapBeach::Lanes);
bool IsLane(int32 Lane) { return Lane >= 0 && Lane < LaneTotal; }

// Same right-hand stop as the pilot presets. Keep the pin on the straight,
// well away from the junction and the bend that connects neighbouring lanes.
bool NavigationKerb(int32 Lane, const FStreet& S, FVector2D Target, FVector2D& Pin)
{
    const auto& L = PalmMapBeach::Lanes[Lane];
    if (L.entry || L.exit || S.Long < 1800.) return false;
    const double Margin = FMath::Min(1200., S.Long * .4);
    const double Along = FMath::Clamp(FVector2D::DotProduct(Target - S.A, S.On), Margin, S.Long - Margin);
    Pin = S.A + S.On * Along + FVector2D(-S.On.Y, S.On.X) * 155.;
    return true;
}

// The table says at which crossings lights hang; what they show is one plan for the whole city.
const PalmMapBeach::FJunction* LitCrossing(int32 Lane)
{
    const int32 J = IsLane(Lane) ? PalmMapBeach::Lanes[Lane].junctionB : INDEX_NONE;
    return J >= 0 && J < PalmMapBeach::JunctionCount && PalmMapBeach::Junctions[J].signal && PalmMapBeach::Junctions[J].arms > 2 ? &PalmMapBeach::Junctions[J] : nullptr;
}
PalmLights::ELight LightFor(const UWorld* World, const FVector2D& Heading, double Later = 0.) { return PalmLights::LightAt(PalmLights::FPlan(), FMath::Max(0., PalmCity::Clock(World) + Later), 0., Heading); }
}

FVector2D FPalmAutoDrive::Side(int32 I) const
{
    const FVector2D On = (Way[FMath::Min(I + 1, Way.Num() - 1)] - Way[FMath::Max(I - 1, 0)]).GetSafeNormal();
    return FVector2D(-On.Y, On.X);
}

double FPalmAutoDrive::Bends(double From, double To) const
{
    if (!Way.IsValidIndex(Here + 2) || !Far.IsValidIndex(Way.Num() - 1)) return 0.;
    const auto Goes = [this](double On)
    {
        int32 I = Here;
        while (I < Way.Num() - 2 && Far[I] < Far[Here] + On) ++I;
        return (Way[I + 1] - Way[I]).GetSafeNormal();
    };
    const FVector2D A = Goes(From), B = Goes(To);
    return FMath::RadiansToDegrees(FMath::Atan2(A.X * B.Y - A.Y * B.X, A.X * B.X + A.Y * B.Y));
}

// The bend from the end of the line into the lane, and the lane itself.
void FPalmAutoDrive::Lay(int32 Lane, double From)
{
    const FStreet S = StreetOf(Lane);
    const auto Put = [this, Lane](const FVector2D& P)
    {
        const double Step = FVector2D::Distance(P, Way.Last());
        if (Step < 40.) return;
        Far.Add(Far.Last() + Step);
        Way.Add(P);
        Pace.Add(0.);
        Of.Add(Lane);
    };
    FVector2D P0 = Way.Last(), P3 = S.A + S.On * FMath::Clamp(From, 0., S.Long);
    const FVector2D In = P3;
    // To the left he drives into the crossing first. Straight across he would meet whoever comes out of the street on the left and turns right.
    if (const double Bends = FVector2D::CrossProduct(Heading, S.On); Bends < -.35)
    {
        const double Before = FVector2D::CrossProduct(P3 - P0, S.On) / Bends - LeftBend, After = FVector2D::CrossProduct(Heading, P3 - P0) / Bends - LeftBend;
        if (Before > 0. && After > 0.)
        {
            for (double On = Bit; On < Before; On += Bit) Put(P0 + Heading * On);
            P0 += Heading * Before;
            P3 -= S.On * After;
            Put(P0);
        }
    }
    const double Chord = FVector2D::Distance(P0, P3), Along = FVector2D::DotProduct(Heading, S.On);
    const double Arm = Chord * (Along > .95 ? .33 : Along < -.9 ? .9 : .5);
    const FVector2D P1 = P0 + Heading * Arm, P2 = P3 - S.On * Arm;
    const int32 Count = FMath::Max(1, FMath::CeilToInt32(Chord * 1.15 / Bit));
    for (int32 I = 1; I <= Count; ++I)
    {
        const double U = double(I) / Count, V = 1. - U;
        Put(P0 * (V * V * V) + P1 * (3. * V * V * U) + P2 * (3. * V * U * U) + P3 * (U * U * U));
    }
    for (double On = Bit, Long = FVector2D::Distance(P3, In); On < Long; On += Bit) Put(P3 + S.On * On);
    for (double On = FMath::Max(0., From) + Bit; On < S.Long; On += Bit) Put(S.A + S.On * On);
    Put(S.B);
    Heading = S.On;
}

int32 FPalmAutoDrive::Next(int32 Lane)
{
    if (Plan.Num())
    {
        const int32 First = Plan[0];
        Plan.RemoveAt(0);
        return First;
    }
    const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[Lane];
    int32 Best = INDEX_NONE;
    float Least = MAX_flt;
    for (int32 I = 0; I < L.nextCount; ++I)
    {
        const int32 To2 = L.next[I];
        if (!IsLane(To2) || PalmMapBeach::Lanes[To2].exit) continue;        // out of town the road is closed
        float Cost = Been.FindRef(To2) + FMath::FRand() * .7f + (To2 == Shun ? 3.f : 0.f);
        if (bHurries)           // a long street, and not one full of cars
        {
            const FStreet S = StreetOf(To2);
            int32 Cars = 0;
            for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(HisWorld))
                if (const APalmVehicle* const Other = Each.Get(); Other && !Other->IsHidden())
                {
                    const FVector2D D = FVector2D(Other->GetActorLocation()) - S.A;
                    const double On = FVector2D::DotProduct(D, S.On);
                    if (On > -600. && On < FMath::Min(S.Long, 9000.) && FMath::Abs(FVector2D::CrossProduct(S.On, D)) < 200.) ++Cars;
                }
            Cost = Been.FindRef(To2) * .35f + FMath::FRand() * .4f + float(Cars) * .45f - float(FMath::Min(S.Long, 20000.)) / 20000.f;
        }
        else if (bRaces && FVector2D::DotProduct(StreetOf(To2).On, StreetOf(Lane).On) > .95) Cost -= 1.5f;
        if (Cost < Least) { Least = Cost; Best = To2; }
    }
    if (Best == INDEX_NONE) Best = IsLane(L.uturn) ? L.uturn : L.nextCount > 0 ? L.next[0] : INDEX_NONE;
    if (Best != INDEX_NONE) Been.FindOrAdd(Best) += 1.f;
    return Best;
}

// The shortest way over the lanes from so far along this one to one that passes the place, on the side where the place is if there is one.
void FPalmAutoDrive::Find(int32 From, double Along)
{
    if (Find(From, Along, false)) return;
    if (NavigationLane != INDEX_NONE) { Quit(); return; } // no unplanned cruise after losing a GPS route
    Find(From, Along, true);
}

bool FPalmAutoDrive::Find(int32 From, double Along, bool bAnySide)
{
    Plan.Reset();
    const auto Passes = [this, bAnySide](int32 Lane, double After)
    {
        if (NavigationLane != INDEX_NONE && Lane != NavigationLane) return false;
        const FStreet S = StreetOf(Lane);
        const double On = FVector2D::DotProduct(Place - S.A, S.On), Right = FVector2D::CrossProduct(S.On, Place - S.A);
        return On > After && On < S.Long && Right < 1150. && Right > (bAnySide ? -1150. : 0.);
    };
    if (Passes(From, Along + 300.)) return true;
    TArray<double> Cost;
    TArray<int32> By;
    TArray<bool> Done;
    Cost.Init(UE_BIG_NUMBER, LaneTotal);
    By.Init(INDEX_NONE, LaneTotal);
    Done.Init(false, LaneTotal);
    const auto Open = [&](int32 Lane, double Until)
    {
        const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[Lane];
        const auto Try = [&](int32 To2, double More)
        {
            if (!IsLane(To2) || PalmMapBeach::Lanes[To2].exit || Until + More >= Cost[To2]) return;
            Cost[To2] = Until + More;
            By[To2] = Lane;
        };
        for (int32 I = 0; I < L.nextCount; ++I) Try(L.next[I], StreetOf(L.next[I]).Long + (L.next[I] == Shun ? 80000. : 0.));
        if (IsLane(L.uturn)) Try(L.uturn, StreetOf(L.uturn).Long + 200000.);     // rather round the block than over the kerb
    };
    Open(From, 0.);
    for (int32 Round = 0; Round < LaneTotal; ++Round)
    {
        int32 At = INDEX_NONE;
        for (int32 I = 0; I < LaneTotal; ++I) if (!Done[I] && Cost[I] < UE_BIG_NUMBER && (At == INDEX_NONE || Cost[I] < Cost[At])) At = I;
        if (At == INDEX_NONE) return false;
        Done[At] = true;
        if (Passes(At, 0.))
        {
            for (int32 I = At, Guard = 0; I != INDEX_NONE && Guard < LaneTotal; I = By[I], ++Guard)
            {
                Plan.Insert(I, 0);
                if (By[I] == From) break;
            }
            return true;
        }
        Open(At, Cost[At]);
    }
    return false;
}

// The line as far as the lane he is on; from there on another way.
void FPalmAutoDrive::Replan()
{
    if (!Way.IsValidIndex(Here)) return;
    const int32 Lane = Of[Here];
    int32 Last = Here;
    while (Last + 1 < Way.Num() && Of[Last + 1] == Lane) ++Last;
    Way.SetNum(Last + 1);
    Far.SetNum(Last + 1);
    Pace.SetNum(Last + 1);
    Of.SetNum(Last + 1);
    const FStreet S = StreetOf(Lane);
    Heading = S.On;
    StopFar = -1.;
    Plan.Reset();
    if (bPlace) Find(Lane, FVector2D::DotProduct(Way[Here] - S.A, S.On));
}

bool FPalmAutoDrive::Begin(const APalmVehicle& Car)
{
    const FVector2D P(Car.GetActorLocation()), Nose = FVector2D(Car.GetActorForwardVector()).GetSafeNormal();
    int32 Best = INDEX_NONE;
    double Least = 6000., On = 0.;
    for (int32 I = 0; I < LaneTotal; ++I)
    {
        if (PalmMapBeach::Lanes[I].exit) continue;
        const FStreet S = StreetOf(I);
        const double Along = FVector2D::DotProduct(P - S.A, S.On);
        if (Along < -4200. || Along > S.Long - 900.) continue;          // on a crossing: the lane that begins behind it
        const double Cost = FMath::Abs(FVector2D::CrossProduct(S.On, P - S.A)) + 1500. * (1. - FVector2D::DotProduct(Nose, S.On)) + .3 * FMath::Max(0., -Along);
        if (Cost < Least) { Least = Cost; Best = I; On = FMath::Max(0., Along); }
    }
    const double Off = Best == INDEX_NONE ? 0. : FMath::Abs(FVector2D::CrossProduct(StreetOf(Best).On, P - StreetOf(Best).A));
    Start(P, Nose, Best, On, On + FMath::Clamp(Off * 3., 700., 1600.));
    return Best != INDEX_NONE;
}

// A new line from here: a bend into the lane, so far along it, and on.
void FPalmAutoDrive::Start(const FVector2D& P, const FVector2D& Nose, int32 Lane, double On, double From)
{
    Way.Reset(); Far.Reset(); Pace.Reset(); Of.Reset(); Plan.Reset();
    Here = 0;
    StopFar = -1.;
    Aside = AsideTo = 0.;
    Passing = nullptr;
    bFalls = bTurns = bIn = bAsks = false;
    BackUntil = -1.;
    Held = Stuck = 0.f;
    if (Lane == INDEX_NONE) return;
    Way.Add(P); Far.Add(0.); Pace.Add(0.); Of.Add(Lane);
    Heading = Nose;
    Lay(Lane, From);
    if (bPlace) Find(Lane, On);
}

// Into the other half of the street, the way he came from.
bool FPalmAutoDrive::TurnRound(const APalmVehicle& Car, bool bOnlyLooks)
{
    if (!Way.IsValidIndex(Here)) return false;
    const FVector2D P(Car.GetActorLocation()), Mine = StreetOf(Of[Here]).On;
    int32 Best = INDEX_NONE;
    double Least = 1300., On = 0.;
    for (int32 I = 0; I < LaneTotal; ++I)
    {
        if (PalmMapBeach::Lanes[I].exit) continue;
        const FStreet S = StreetOf(I);
        const double Along = FVector2D::DotProduct(P - S.A, S.On), Off = FMath::Abs(FVector2D::CrossProduct(S.On, P - S.A));
        if (FVector2D::DotProduct(S.On, Mine) > -.9 || Along < 0. || Along > S.Long - 2500. || Off >= Least) continue;
        Least = Off; Best = I; On = Along;
    }
    if (Best == INDEX_NONE || bOnlyLooks) return Best != INDEX_NONE;
    Start(P, FVector2D(Car.GetActorForwardVector()).GetSafeNormal(), Best, On, On + 650.);
    FedUpUntil = -1.;
    Lately.Reset();             // another row, or none: it counts from here
    SlowFor = 0.f;
    ++Turned;
    return true;
}

bool FPalmAutoDrive::NavigationRoute(const APawn& Pawn, FVector2D Target, bool bSnap, TArray<FVector2D>& OutLine, FVector& OutStop)
{
    OutLine.Reset();
    OutStop = FVector::ZeroVector;
    const FVector2D P(Pawn.GetActorLocation());
    if (P.ContainsNaN() || Target.ContainsNaN()) return false;

    // Never advance the live driver or ask Next() for a random continuation.
    FPalmAutoDrive Route;
    const APalmVehicle* Vehicle = Cast<APalmVehicle>(&Pawn);
    const bool bStarted = Vehicle && Route.Begin(*Vehicle);
    const FVector2D Nose = Vehicle ? FVector2D(Pawn.GetActorForwardVector()).GetSafeNormal() : (Target - P).GetSafeNormal();
    struct FChoice { int32 Lane; FVector2D Point; double Cost; };
    TArray<FChoice> Joins, Stops;
    for (int32 I = 0; I < LaneTotal; ++I)
    {
        if (PalmMapBeach::Lanes[I].exit) continue;
        const FStreet S = StreetOf(I);
        if (S.Long < 1.) continue;
        // On foot, in a car park or on a disconnected lane: try another
        // nearby approach. The normal car start still has first refusal.
        if (!bStarted || I != Route.Of[0])
        {
            const double Along = FMath::Clamp(FVector2D::DotProduct(P - S.A, S.On), 0., S.Long);
            const FVector2D Join = S.A + S.On * Along;
            const double Gap = FVector2D::Distance(P, Join);
            if (Gap <= 15000.)
                Joins.Add(FChoice{I, Join, Gap + (Vehicle ? 1500. : 240.) * (1. - FVector2D::DotProduct(Nose, S.On))});
        }
        FVector2D Pin;
        if (!NavigationKerb(I, S, Target, Pin)) continue;
        const double Gap = FVector2D::Distance(Target, Pin);
        // A recalc must never move a pin across the street or down the block.
        if (Gap <= (bSnap ? 15000. : 1.)) Stops.Add(FChoice{I, bSnap ? Pin : Target, Gap});
    }
    if (Stops.IsEmpty()) return false;
    const auto Closer = [](const FChoice& A, const FChoice& B) { return A.Cost != B.Cost ? A.Cost < B.Cost : A.Lane < B.Lane; };
    Stops.Sort(Closer);
    if (Stops.Num() > 6) Stops.SetNum(6);
    // Don't snap a fresh click onto a bollard, wall or other permanent
    // obstruction. Moving traffic is temporary and must not move a GPS pin.
    // Test just the closest candidates, never the entire network or a reroute.
    if (const UWorld* World = Pawn.GetWorld(); bSnap && World && PalmBeachTraffic::Active())
    {
        const FCollisionQueryParams Ignore(SCENE_QUERY_STAT(PalmNavigationPin), false, &Pawn);
        const FCollisionObjectQueryParams StaticOnly(ECC_WorldStatic);
        for (int32 K = Stops.Num() - 1; K >= 0; --K)
        {
            const FVector2D Pin = Stops[K].Point;
            const FVector At(Pin.X, Pin.Y, PalmBeachTraffic::RoadZ() + 100.);
            if (World->OverlapAnyTestByObjectType(At, FQuat::Identity, StaticOnly, FCollisionShape::MakeSphere(65.f), Ignore))
                Stops.RemoveAt(K);
        }
    }
    if (Stops.IsEmpty()) return false;
    Joins.Sort(Closer);
    for (int32 J = bStarted ? -1 : 0; J < FMath::Min(3, Joins.Num()); ++J)
    {
        if (J >= 0)
        {
            const FChoice& Join = Joins[J];
            const FStreet S = StreetOf(Join.Lane);
            const double On = FVector2D::DotProduct(Join.Point - S.A, S.On);
            Route.Start(P, S.On, Join.Lane, On, On + 700.);
        }
        const int32 From = Route.Of[0];
        const FStreet First = StreetOf(From);
        const double Along = FVector2D::DotProduct(P - First.A, First.On);
        // Compare the two kerbs on the same block, never another street or
        // another starting lane just because it would shorten the journey.
        // Preserve an exact click, a confirmed stop and an on-foot approach.
        const double Speed = Vehicle ? FMath::Max(0., double(Vehicle->GetSignedSpeed())) : 0.;
        const double Approach = 1200. + Speed * Speed / (2. * Calm * .74); // wet braking distance + pull-in
        const FChoice* Preferred = nullptr;
        double BestScore = UE_BIG_NUMBER;
        for (const FChoice& Stop : Stops)
        {
            if (Preferred)
            {
                if (Stop.Lane != PalmMapBeach::Lanes[Preferred->Lane].uturn ||
                    FVector2D::Distance(Preferred->Point, Stop.Point) > 1100. ||
                    FVector2D::Distance(P, Stop.Point) < Approach) continue;
            }
            if (FVector2D::Distance(P, Stop.Point) <= 400.)
            {
                OutLine.Add(P);
                OutLine.Add(Stop.Point);
                OutStop = FVector(Stop.Point.X, Stop.Point.Y, 0.);
                return true;
            }
            // Lay() appends and trims samples. Both estimates must start
            // with the same pull-out curve, heading and lane history.
            FPalmAutoDrive Trial = Route;
            Trial.Place = Stop.Point;
            Trial.NavigationLane = Stop.Lane;
            if (!Trial.Find(From, Along, false)) continue;
            // Only trim the final approach. The route may pass the same
            // address on the opposite carriageway long before it arrives.
            int32 LastStart = 0;
            for (const int32 Lane : Trial.Plan)
            {
                LastStart = Trial.Way.Num();
                Trial.Lay(Lane, 0.);
            }
            int32 End = LastStart;
            for (int32 I = LastStart + 1; I < Trial.Way.Num(); ++I)
                if (FVector2D::DistSquared(Trial.Way[I], Stop.Point) < FVector2D::DistSquared(Trial.Way[End], Stop.Point)) End = I;
            // Ease the centreline towards the kerb over the last few metres
            // so the last sample does not read as an extra right turn.
            Trial.Way.SetNum(FMath::Max(1, End));
            const int32 Tail = FMath::Max(LastStart, Trial.Way.Num() - 5);
            const FStreet Road = StreetOf(Stop.Lane);
            const FVector2D Shift = FVector2D(-Road.On.Y, Road.On.X) * 155.;
            for (int32 I = Tail + 1; I < Trial.Way.Num(); ++I)
            {
                const double T = double(I - Tail) / (Trial.Way.Num() - Tail);
                Trial.Way[I] += Shift * (T * T * (3. - 2. * T));
            }
            Trial.Way.Add(Stop.Point);
            // Require a substantial saving to ask the player to cross
            // the road: 60 m plus five times the extra walk, in cm.
            double Score = Preferred ? 6000. + 5. * (Stop.Cost - Preferred->Cost) : 0.;
            for (int32 I = 1; I < Trial.Way.Num(); ++I)
                Score += FVector2D::Distance(Trial.Way[I - 1], Trial.Way[I]);
            if (Score >= BestScore) continue;
            BestScore = Score;
            OutLine = MoveTemp(Trial.Way);
            OutStop = FVector(Stop.Point.X, Stop.Point.Y, 0.);
            if (!bSnap || !bStarted || Stop.Cost <= 1. || Preferred || BestScore <= 6000.) return true;
            Preferred = &Stop;
        }
        if (Preferred) return true;
    }
    return false;
}

bool FPalmAutoDrive::PreferWalk(const APalmVehicle& Car, FVector2D Target, const FVector& Stop, int32 DriveMetres)
{
    const FVector2D P(Car.GetActorLocation()), Pin(Stop);
    const double Direct = FVector2D::Distance(P, Target);
    const double LastLeg = FVector2D::Distance(Pin, Target);
    // Keep a precise kerb click, even on the opposite carriageway. Use
    // the same extra-walking penalty as the two-kerb driving comparison.
    if (DriveMetres <= 60 || LastLeg <= 1. || Car.GetSpeedKmh() >= .4f ||
        DriveMetres * 100. <= 6000. + 5. * FMath::Max(0., Direct - LastLeg)) return false;

    FPalmAutoDrive Origin;
    if (!Origin.Begin(Car)) return false;
    const int32 Lane = Origin.Of[0];
    const auto& L = PalmMapBeach::Lanes[Lane];
    const FStreet S = StreetOf(Lane);
    const double Side = FVector2D::CrossProduct(S.On, P - S.A);
    FVector2D Parked, Check;
    // A car waiting at a light or angled across a live lane isn't parked.
    if (Side < FMath::Max(260., L.width * 52.) || Side > L.kerbRoom * 100. ||
        FVector2D::DotProduct(FVector2D(Car.GetActorForwardVector()).GetSafeNormal(), S.On) < .96 ||
        !NavigationKerb(Lane, S, P, Parked) || FVector2D::Distance(P, Parked) > 400.) return false;

    const auto OnBlock = [&](int32 I)
    {
        return IsLane(I) && NavigationKerb(I, StreetOf(I), Pin, Check) && FVector2D::Distance(Pin, Check) <= 1.;
    };
    if (!OnBlock(Lane) && !OnBlock(L.uturn)) return false;
    // For a distant beach pin, only skip the drive if we are already
    // directly opposite its road access on the same block.
    return Direct <= 3000. || FVector2D::Distance(Parked, Pin) <= 1100.;
}

bool FPalmAutoDrive::ToNavigationStop(const FVector& Where)
{
    if (Where.ContainsNaN() || !Of.IsValidIndex(Here)) return false;
    const FVector2D Pin(Where);
    if (FVector2D::Distance(Way[Here], Pin) <= 400.) return false; // already here, do not send the car round the block
    const int32 From = Of[Here];
    const FStreet S = StreetOf(From);
    const double Along = FVector2D::DotProduct(Way[Here] - S.A, S.On);
    for (int32 I = 0; I < LaneTotal; ++I)
    {
        FVector2D Kerb;
        if (!NavigationKerb(I, StreetOf(I), Pin, Kerb) || FVector2D::Distance(Kerb, Pin) > 1.) continue;
        // Trim whatever the driver had queued and resolve the exact approach.
        bPlace = false;
        Replan();
        NavigationLane = I;
        Place = Pin;
        bPlace = Find(From, Along, false);
        if (bPlace) return true;
        NavigationLane = INDEX_NONE;
    }
    return false;
}

double FPalmAutoDrive::KerbRouteCost(const FVector2D& Where) const
{
    if (!Way.IsValidIndex(Here) || !Of.IsValidIndex(Here) || !IsLane(Of[Here])) return -1.;
    int32 Lane=Of[Here];
    FStreet Street=StreetOf(Lane);
    double Along=FVector2D::DotProduct(Way[Here]-Street.A,Street.On);
    // Estimating a trip must not change the current route, line, or signal state.
    FPalmAutoDrive Trial;
    Trial.Place=Where;
    Trial.Shun=Shun;
    if (!Trial.Find(Lane,Along,false)) return -1.;
    double Travel=0.;
    for (const int32 NextLane : Trial.Plan)
    {
        const FStreet NextStreet=StreetOf(NextLane);
        Travel+=FMath::Max(0.,Street.Long-Along)+FVector2D::Distance(Street.B,NextStreet.A);
        // As in Find(), prefer a protected turn round the block to a U-turn.
        if (PalmMapBeach::Lanes[Lane].uturn==NextLane) Travel+=200000.;
        Lane=NextLane;
        Street=NextStreet;
        Along=0.;
    }
    return Travel+FVector2D::DotProduct(Where-Street.A,Street.On)-Along;
}

void FPalmAutoDrive::To(const FVector& Where)
{
    if (NavigationLane == INDEX_NONE && bPlace && FVector2D::DistSquared(Place, FVector2D(Where)) < 250. * 250.) return;
    NavigationLane = INDEX_NONE;
    bPlace = true;
    Place = FVector2D(Where);
    Replan();
}

void FPalmAutoDrive::Anywhere()
{
    if (!bPlace) return;
    NavigationLane = INDEX_NONE;
    bPlace = false;
    Replan();
}

// The point of the line that is nearest to the place, once the line gets there.
void FPalmAutoDrive::FindStop()
{
    StopFar = -1.;
    if (!bPlace || (NavigationLane != INDEX_NONE && !Plan.IsEmpty())) return;
    double Least = 1200. * 1200.;
    for (int32 I = Here; I < Way.Num(); ++I)
    {
        if (NavigationLane != INDEX_NONE && Of[I] != NavigationLane) continue;
        const double Away = FVector2D::DistSquared(Way[I], Place);
        if (Away < Least) { Least = Away; StopFar = Far[I]; }
        else if (StopFar >= 0. && Far[I] > StopFar + 3000.) break;
    }
}

void FPalmAutoDrive::Measure(bool bHaste)
{
    const bool bQuick = !bHaste && bRaces;
    const double Grip = InRain(HisWorld, bHaste ? 560. : bQuick ? 430. : 300.), Slow = InRain(HisWorld, bHaste || bQuick ? Hard : Calm);
    for (int32 I = Here; I < Way.Num(); ++I)
    {
        double V = double(PalmMapBeach::Lanes[Of[I]].speedLimit) * 100. * (bHaste ? 1.7 : bQuick ? 2.3 : 1.25);
        if (bQuick) V = FMath::Min(V, Fastest);
        const FVector2D &A = Way[FMath::Max(0, I - 3)], &B = Way[I], &C = Way[FMath::Min(Way.Num() - 1, I + 3)];
        const double Area = FMath::Abs(FVector2D::CrossProduct(B - A, C - A));
        if (Area > 1.) V = FMath::Min(V, FMath::Sqrt(Grip * FVector2D::Distance(A, B) * FVector2D::Distance(B, C) * FVector2D::Distance(C, A) / (2. * Area)));
        if (const FStreet S = StreetOf(Of[I]); !bHaste && FVector2D::DotProduct(B - S.A, S.On) < -50.) V = FMath::Min(V, bQuick && FMath::Abs(FVector2D::CrossProduct(S.On, B - S.A)) < 60. ? 1700. : 950.);      // on a crossing
        Pace[I] = FMath::Max(V, 260.);
    }
    for (int32 I = Way.Num() - 2; I >= Here; --I) Pace[I] = FMath::Min(Pace[I], FMath::Sqrt(FMath::Square(Pace[I + 1]) + 2. * Slow * (Far[I + 1] - Far[I])));
}

// The first car or person in the way along the line, moved aside by so much. bMoves: where they will be by the time the bumper gets there.
FPalmAutoDrive::FAhead FPalmAutoDrive::Ahead(const APalmVehicle& Car, double Beside, double Within, double Speed, bool bMoves) const
{
    FAhead Best;
    const UWorld* const World = Car.GetWorld();
    const FVector2D Half(BoxOf(Car)), P(Car.GetActorLocation());
    const double Level = Car.GetActorLocation().Z;
    const auto Test = [&](const AActor& Who, const FVector2D& Nose, const FVector2D& Its, const FVector2D& Goes, double Margin, bool bPerson, bool bOfficer, const TArray<FVector2D>* Theirs)
    {
        const FVector2D At(Who.GetActorLocation());
        if (FMath::Abs(Who.GetActorLocation().Z - Level) > 300. || FVector2D::DistSquared(At, P) > FMath::Square(Within + 2500.)) return;
        for (int32 I = Here; I < Way.Num(); ++I)
        {
            const double Room = Far[I] - Far[Here] - Half.X;
            if (Room < -60.) continue;
            if (Room > Within || Room >= Best.Room) break;
            const double When = bMoves ? FMath::Min(2.5, FMath::Max(0., Room) / FMath::Max(Speed, 350.)) : 0.;
            FVector2D There = At + Goes * When, Looks = Nose;
            if (Theirs)             // it drives round a corner
            {
                const double On2 = Goes.Size() * When / Bit;
                const int32 K = FMath::Min(int32(On2), Theirs->Num() - 2);
                There = (*Theirs)[K] + ((*Theirs)[K + 1] - (*Theirs)[K]) * FMath::Min(1., On2 - K);
                Looks = ((*Theirs)[K + 1] - (*Theirs)[K]).GetSafeNormal();
            }
            const FVector2D To2 = Way[I] + Side(I) * Beside - There;
            const double X = FMath::Max(0., FMath::Abs(FVector2D::DotProduct(To2, Looks)) - Its.X), Y = FMath::Max(0., FMath::Abs(FVector2D::CrossProduct(Looks, To2)) - Its.Y);
            if (X * X + Y * Y >= FMath::Square(Half.Y + Margin)) continue;
            Best.Room = FMath::Max(0., Room);
            const FVector2D Right2 = Side(I), On(Right2.Y, -Right2.X);
            Best.Goes = bMoves ? 0. : FVector2D::DotProduct(Goes, On);
            Best.Long = 2. * FMath::Max(Its.X, Its.Y);
            Best.Who = &Who;
            Best.bPerson = bPerson;
            Best.bOfficer = bOfficer;
            Best.bAcross = !bPerson && FVector2D::DotProduct(Nose, On) < .5;
            Best.bStands = Goes.SizeSquared() < 150. * 150.;
            break;
        }
    };
    TArray<FVector2D> Theirs;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || Other->GetVehicleKind() == EPalmVehicleKind::Boat || Other->GetVehicleKind() == EPalmVehicleKind::Helicopter) continue;
        const FVector2D Nose = FVector2D(Other->GetActorForwardVector()).GetSafeNormal();
        const bool bKnown = bMoves && Other->GetSignedSpeed() > 60.f && FVector2D::DistSquared(FVector2D(Other->GetActorLocation()), P) < FMath::Square(5000.) && FPalmTrafficPort::Way(*Other, 3600., Theirs) && Theirs.Num() > 1;
        Test(*Other, Nose, BoxOf(*Other), Nose * Other->GetSignedSpeed(), 28., false, false, bKnown ? &Theirs : nullptr);
    }
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        const ACharacter* const Person = Each.Get();
        if (!Person || Person->IsHidden() || !Person->GetActorEnableCollision()) continue;
        const APalmPed* const Ped = Cast<APalmPed>(Person);
        if (Ped && !Ped->IsAvailable()) continue;
        Test(*Person, FVector2D(1., 0.), FVector2D(34., 34.), FVector2D(Person->GetVelocity()), 55., true, Ped && Ped->IsOfficer(), nullptr);
    }
    return Best;
}

bool FPalmAutoDrive::Behind(const APalmVehicle& Car, double Within) const
{
    const FVector Nose = Car.GetActorForwardVector().GetSafeNormal2D();
    const FVector Tail = Car.GetActorLocation() - Nose * (BoxOf(Car).X + 45.) + FVector(0., 0., 20.);
    FHitResult Hit;
    const FCollisionQueryParams Query(NAME_None, false, &Car);
    return Car.GetWorld()->SweepSingleByChannel(Hit, Tail, Tail - Nose * Within, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(40.f), Query);
}

bool FPalmAutoDrive::IsWall(const APalmVehicle& Car, double Hand) const
{
    const FVector Nose = Car.GetActorForwardVector().GetSafeNormal2D(), Right(-Nose.Y, Nose.X, 0.);
    const FVector From = Car.GetActorLocation() + Nose * (BoxOf(Car).X - 40.) + FVector(0., 0., 20.), To = From + (Nose * .8 + Right * (.6 * Hand)) * 520.;
    FCollisionQueryParams Query(NAME_None, false, &Car);
    for (int32 Look = 0; Look < 4; ++Look)
    {
        FHitResult Hit;
        if (!Car.GetWorld()->SweepSingleByChannel(Hit, From, To, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(55.f), Query)) return false;
        if (!Cast<APalmVehicle>(Hit.GetActor()) && !Cast<ACharacter>(Hit.GetActor())) return true;
        Query.AddIgnoredActor(Hit.GetActor());      // that one gives way
    }
    return false;
}

void FPalmAutoDrive::Back(const APalmVehicle& Car, double Seconds, float Steer, double Long)
{
    if (Clock > FailedAt + 25. || FVector2D::DistSquared(FVector2D(Car.GetActorLocation()), BackFrom) > FMath::Square(bHurries ? 1200. : 3000.)) Fails = 0;       // that was another jam
    FailedAt = Clock;
    ++Fails;
    Held = Stuck = 0.f;
    BackFor = Seconds;
    BackSteer = Steer;
    BackFrom = FVector2D(Car.GetActorLocation());
    BackLong = Long;
    bAsks = Behind(Car, FMath::Clamp(Long - 60., 60., 200.));
    if (bAsks && bHurries)          // whoever is behind him does not make room for him: out past the corner of what stands before him, pushing it
    {
        bAsks = bTurns = false;
        ShovesUntil = Clock + 2.2;
        const auto Good = [this, &Car](double Hand)
        {
            if (IsWall(Car, Hand)) return -1.e6;
            return FMath::Min(Ahead(Car, 330. * Hand, 1200., 500., false).Room, 1200.) - (IsRoad(Car, 330. * Hand, 900., 260.) ? 0. : 1000.) - (Fails > 1 && ShoveWas == float(Hand) ? 1500. : 0.);
        };
        ShoveSide = Good(-1.) >= Good(1.) ? -1.f : 1.f;
        ShoveWas = ShoveSide;
        ++Shoves;
        return;
    }
    if (!bAsks) BackUntil = Clock + Seconds;
}

// Nobody in the other half of the road for so long a way, and nobody who comes that far in the meantime.
bool FPalmAutoDrive::IsLeftFree(const APalmVehicle& Car, double Beside, double Long, double Lasts) const
{
    const FStreet S = StreetOf(Of[Here]);
    const FVector2D P(Car.GetActorLocation()), Half(BoxOf(Car));
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || FMath::Abs(Other->GetActorLocation().Z - Car.GetActorLocation().Z) > 300.) continue;
        const FVector2D To2 = FVector2D(Other->GetActorLocation()) - S.A, Nose = FVector2D(Other->GetActorForwardVector()).GetSafeNormal(), Its(BoxOf(*Other));
        const double Wide = FMath::Lerp(Its.Y, Its.X, FMath::Abs(FVector2D::CrossProduct(S.On, Nose))), Right = FVector2D::CrossProduct(S.On, To2);
        if (Right > Beside + Half.Y + Wide || Right < Beside - Half.Y - Wide - 160.) continue;
        const double Before = FVector2D::DotProduct(To2 - (P - S.A), S.On), Comes = FMath::Max(0., -FVector2D::DotProduct(S.On, Nose) * Other->GetSignedSpeed());
        if (Before > -Its.X - Half.X && Before - Its.X < Long + Comes * Lasts + 1000.) return false;
    }
    return true;
}

// Room to get back in before the slow one: the next car is far enough ahead of it.
bool FPalmAutoDrive::HasRoomBefore(const APalmVehicle& Car, const APalmVehicle& Slow) const
{
    const FStreet S = StreetOf(Of[Here]);
    const FVector2D From(Slow.GetActorLocation()), Half(BoxOf(Car));
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other == &Slow || Other->IsHidden()) continue;
        const FVector2D At(Other->GetActorLocation()), Its(BoxOf(*Other));
        const double Before = FVector2D::DotProduct(At - From, S.On);
        if (Before > 0. && FMath::Abs(FVector2D::CrossProduct(S.On, At - S.A)) < Half.Y + Its.Y + 30. && Before < BoxOf(Slow).X + Its.X + 2. * Half.X + 1100.) return false;
    }
    return true;
}

bool FPalmAutoDrive::IsStraight(double Long) const
{
    const FStreet S = StreetOf(Of[Here]);
    for (int32 I = Here; I < Way.Num(); ++I)
    {
        if (Of[I] != Of[Here] || FMath::Abs(FVector2D::CrossProduct(S.On, Way[I] - S.A)) > 60.) return false;
        if (Far[I] - Far[Here] >= Long) return true;
    }
    return false;
}

bool FPalmAutoDrive::IsRoad(const APalmVehicle& Car, double Beside, double Long, double Over) const
{
    const double Wheels = Beside + FMath::Sign(Beside) * BoxOf(Car).Y;
    for (int32 I = Here; I < Way.Num() && Far[I] - Far[Here] < Long; I += 2)
    {
        const FVector2D At = Way[I] + Side(I) * Wheels;
        double Out = 0.;
        if (!PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Out) && Out > Over) return false;
    }
    return true;
}

double FPalmAutoDrive::ToCrossing(const APalmVehicle& Car) const
{
    const FStreet S = StreetOf(Of[Here]);
    const double On = FVector2D::DotProduct(FVector2D(Car.GetActorLocation()) - S.A, S.On);
    return On < -50. ? On : S.Long - On;
}

// First come, first served, as in the traffic: who is in the crossing already, or comes and is nearer to it. Only if the two ways meet, and only if the
// other one is not through before he gets there.
bool FPalmAutoDrive::GivesWay(const APalmVehicle& Car, double Speed) const
{
    const int32 J = PalmMapBeach::Lanes[Of[Here]].junctionB;
    if (J < 0 || PalmBeachTraffic::IsBend(J)) return false;
    const FVector2D P(Car.GetActorLocation()), Middle(PalmBeachTraffic::JunctionCentre(J)), Half(BoxOf(Car));
    int32 In = Here;
    while (In + 1 < Way.Num() && Of[In] == Of[Here]) ++In;
    const FStreet S = StreetOf(Of[In]);
    int32 Out = In;
    while (Out + 1 < Way.Num() && FVector2D::DotProduct(Way[Out] - S.A, S.On) < 200.) ++Out;
    const double Mine = FVector2D::Distance(P, Middle);
    const PalmMapBeach::FJunction* const Lit = bLights ? LitCrossing(Of[Here]) : nullptr;
    TArray<FVector2D> Theirs;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || FMath::Abs(Other->GetActorLocation().Z - Car.GetActorLocation().Z) > 300.) continue;
        const FVector2D At(Other->GetActorLocation()), Nose = FVector2D(Other->GetActorForwardVector()).GetSafeNormal(), Its(BoxOf(*Other));
        const double Goes = Other->GetSignedSpeed(), Away = FVector2D::Distance(At, Middle);
        if (Away > 2600. || (Away > 1100. && (Goes < 60. || Away > Mine || FVector2D::DotProduct(Middle - At, Nose) <= 0.))) continue;
        if (Lit && Goes < 60. && Away > Lit->reach * 70. && LightFor(HisWorld, Nose) == PalmLights::ELight::Red) continue;       // it waits at its line
        if (!FPalmTrafficPort::Way(*Other, 3000., Theirs))
        {
            if (Goes < 60.) continue;       // nobody drives it: to go round, not to wait for
            Theirs.Reset();
            for (double Gone = 0.; Gone < Goes * 2.5; Gone += Bit) Theirs.Add(At + Nose * Gone);
        }
        bool bMeets = false;
        for (int32 I = In; I <= Out && !bMeets; ++I)
            for (int32 K = 0; K < Theirs.Num(); ++K)
            {
                if (FVector2D::DistSquared(Way[I], Theirs[K]) > FMath::Square(Half.Y + Its.Y + 40.)) continue;
                bMeets = true;
                const FVector2D Right2 = Side(I), Way2 = K + 1 < Theirs.Num() ? (Theirs[K + 1] - Theirs[K]).GetSafeNormal() : Nose;
                if (FVector2D::DotProduct(FVector2D(Right2.Y, -Right2.X), Way2) > .8) break;        // the same way as he: he follows it
                const double Through = (K * Bit + Its.X + Half.Y + 60.) / FMath::Max(Goes, 350.), Comes = (Far[I] - Far[Here] - Half.X) / FMath::Max(Speed, 450.);
                if (Through + .6 > Comes) return true;
                break;
            }
    }
    return false;
}

double FPalmAutoDrive::PastRow(const APalmVehicle& Car, double Past) const
{
    const FStreet S = StreetOf(Of[Here]);
    const double Me = FVector2D::DotProduct(FVector2D(Car.GetActorLocation()) - S.A, S.On), Room = 2. * BoxOf(Car).X + 500.;
    TArray<FVector2D, TInlineAllocator<16>> Row;            // from, to
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || FMath::Abs(Other->GetSignedSpeed()) > 150.) continue;
        const FVector2D To2 = FVector2D(Other->GetActorLocation()) - S.A;
        const double On = FVector2D::DotProduct(To2, S.On), Its = BoxOf(*Other).X;
        if (On > Me && FMath::Abs(FVector2D::CrossProduct(S.On, To2)) < 160.) Row.Emplace(On - Its, On + Its);
    }
    Row.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X; });
    double End = Me + Past;
    for (const FVector2D& Each : Row) if (Each.X < End + 1800.) End = FMath::Max(End, Each.Y + Room);
    return End - Me;
}

double FPalmAutoDrive::Beside(const APalmVehicle& Car, double Past, double Lasts) const
{
    static const double Sides[] = {-170., -250., -330., -410., 170., 250., 330., 410., -490.};
    // Over the kerb stand palms, lamps and walls, and Ahead knows only cars and people.
    const auto IsBarred = [this, &Car, Past](double To2)
    {
        const FVector Nose = Car.GetActorForwardVector(), P = Car.GetActorLocation();
        const double Rise = FMath::Clamp(Nose.Z / FMath::Max(.1, Nose.Size2D()), -.2, .2), End = FMath::Min(Past, 4500.);
        const auto At = [&](int32 I) { const FVector2D On = Way[I] + Side(I) * To2; return FVector(On.X, On.Y, P.Z + 30. + Rise * (Far[I] - Far[Here])); };
        int32 From = Here;
        while (From + 1 < Way.Num() && Far[From] - Far[Here] < BoxOf(Car).X) ++From;
        for (int32 I = From + 1; I < Way.Num() && Far[From] - Far[Here] < End; ++I)
        {
            if (Far[I] - Far[From] < 900. && Far[I] - Far[Here] < End && I + 1 < Way.Num()) continue;
            FCollisionQueryParams Query(NAME_None, false, &Car);
            for (int32 Look = 0; Look < 4; ++Look)
            {
                FHitResult Hit;
                if (!Car.GetWorld()->SweepSingleByChannel(Hit, At(From), At(I), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(55.f), Query)) break;
                if (!Cast<APalmVehicle>(Hit.GetActor()) && !Cast<ACharacter>(Hit.GetActor())) return true;
                Query.AddIgnoredActor(Hit.GetActor());
            }
            From = I;
        }
        return false;
    };
    for (int32 K = 0; K < (bHurries ? 9 : 6); ++K)
    {
        const double To2 = Sides[K];
        if (!IsRoad(Car, To2, Past, bHurries ? 260. : 25.)) continue;
        if (Ahead(Car, To2, Past, 500., false).Who.IsValid() || Ahead(Car, To2, Past + (bHurries ? 500. : 1500.), 500., true).Who.IsValid()) continue;
        if (To2 < -200. && !IsLeftFree(Car, To2, Past, Lasts)) continue;
        if (bHurries && !IsRoad(Car, To2, Past, 25.) && IsBarred(To2)) continue;
        return To2;
    }
    return 0.;
}

// All the looks along the line, and the sweeps over the kerb, are too much for every frame in which he stands before something.
double FPalmAutoDrive::LookBeside(const APalmVehicle& Car, double Past, double Lasts, bool bSure)
{
    const AActor* const Who = Seen.Who.Get();
    const FVector2D P(Car.GetActorLocation()), Its = Who ? FVector2D(Who->GetActorLocation()) : P;
    const double Since = Clock - Looked.At;
    const bool bMine = Looked.Car.Get() == &Car && Looked.Lane == Of[Here] && Looked.bHurried == bHurries;
    const bool bSame = Looked.Who.Get() == Who && FVector2D::DistSquared(Looked.From, P) < 100. * 100. && FVector2D::DistSquared(Looked.Its, Its) < 60. * 60. && FMath::Abs(Looked.Past - Past) < 150.;
    // Two of them who take turns at being the nearest do not bring back a look in every frame.
    if (bSure || !bMine || Since < 0. || Since >= LooksEvery || (!bSame && Since >= FMath::Min(.05, LooksEvery)))
    {
        Looked.Car = &Car;
        Looked.Who = Who;
        Looked.From = P;
        Looked.Its = Its;
        Looked.At = Clock;
        Looked.Past = Past;
        Looked.Lane = Of[Here];
        Looked.bHurried = bHurries;
        Looked.Free = Beside(Car, Past, Lasts);
    }
    return Looked.Free;
}

bool FPalmAutoDrive::IsToldOff(const APalmVehicle& Car) const
{
    const FVector P = Car.GetActorLocation();
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || !Other->IsDeserted() || FVector::DistSquared(Other->GetActorLocation(), P) > 1400. * 1400.) continue;
        const double Near = BoxOf(*Other).X + 250.;
        for (const TWeakObjectPtr<ACharacter>& Man : UPalmRoster::People(Car.GetWorld()))
        {
            const APalmPed* const Ped = Cast<APalmPed>(Man.Get());
            if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || Ped->IsOfficer() || Ped->GetVelocity().SizeSquared2D() >= 260. * 260.
                || FVector::DistSquared(Ped->GetActorLocation(), Other->GetActorLocation()) >= FMath::Square(Near)) continue;
            if (Ped->IsAsked() || (Ped != Loud && FVector::DistSquared(Ped->GetActorLocation(), Other->GetActorLocation()) < FMath::Square(Near - 90.) && !(Loud.IsValid() && Clock < LoudAt + 1.2))) Loud = Ped;
            if (Ped == Loud) LoudAt = Clock;
            if (Ped->IsAsked()) return true;
        }
    }
    return false;
}

// A slow one ahead: past it on the left, if the other half of the road stays free for as long as that takes. If it does not, back in behind it.
void FPalmAutoDrive::Pass(const APalmVehicle& Car, const FAhead& First, double Speed, float DeltaSeconds, bool bHaste)
{
    const FVector2D P(Car.GetActorLocation()), Nose = FVector2D(Car.GetActorForwardVector()).GetSafeNormal(), Half(BoxOf(Car));
    if (Passing.IsStale()) { Passing = nullptr; bFalls = false; AsideTo = 0.; }
    if (const APalmVehicle* const Slow = Passing.Get())
    {
        const double Before = FVector2D::DotProduct(FVector2D(Slow->GetActorLocation()) - P, Nose), Both = Half.X + BoxOf(*Slow).X;
        const double Lasts = FMath::Clamp((Before + Both + 330.) / FMath::Max(200., Speed - Slow->GetSignedSpeed()), 0., 6.);
        const bool bDone = Before < -Both - 330. && IsLeftFree(Car, 0., -600., 0.);        // and nobody is where he wants to get back in
        bFalls = !bDone && (Clock > PassEnds || Before > 3500. || !IsLeftFree(Car, AsideTo, Speed * Lasts, Lasts));
        Falls = bFalls && Clock > BackUntil && !bAsks ? Falls + DeltaSeconds : 0.f;
        if (Falls > 3.f && FMath::Abs(Slow->GetSignedSpeed()) < 60.f)       // it has stopped as well, beside him: backwards until there is room behind it
        {
            Falls = 0.f;
            Back(Car, 9., 0.f, FMath::Max(0., Both + 1300. - Before));
        }
        if (!bDone && !(bFalls && Before > Both + 100.)) return;
        if (bDone) { ++Passed; Fails = 0; }
        PassAt = Clock + (bDone ? 1. : 5.);
        Passing = nullptr;
        bFalls = false;
        AsideTo = 0.;
        return;
    }
    const APalmVehicle* const Slow = Cast<APalmVehicle>(First.Who.Get());
    const double Free = Pace[Here];
    const bool bSlow = Slow && AsideTo == 0. && Clock > PassAt && First.Goes > 80. && First.Goes < Free - 250. && First.Room < 1800. && Speed > 150.;
    Follows = bSlow ? Follows + DeltaSeconds : FMath::Max(0.f, Follows - DeltaSeconds);
    if (!bSlow || Follows < (bHaste || bRaces ? .4f : 2.f)) return;
    const double Goes = FMath::Min(bRaces && !bHaste ? FMath::Min(Free * 1.2, Fastest) : Free * 1.2, First.Goes + 900.), Gain = Goes - First.Goes;
    if (Gain < 250.) return;
    const double Lasts = (First.Room + First.Long + 2. * Half.X + 500.) / Gain + 1.2, Long = Goes * Lasts, Over = Half.Y + BoxOf(*Slow).Y + 85.;
    if (Lasts > 9. || !IsStraight(Long + 1200.) || (StopFar >= 0. && StopFar - Far[Here] < Long + 2500.)) return;
    if (!IsLeftFree(Car, -Over, Long, Lasts) || !HasRoomBefore(Car, *Slow) || Ahead(Car, -Over, Long, Speed, false).Who.IsValid()) return;
    Passing = Slow;
    PassEnds = Clock + Lasts + 3.;
    Follows = Falls = 0.f;
    AsideTo = -Over;
    AsideEnds = UE_BIG_NUMBER;
}

double FPalmAutoDrive::ToRed(const APalmVehicle& Car, double Speed)
{
    const bool bWas = bAtRed;
    bLight = bAtRed = false;
    const PalmMapBeach::FJunction* const J = LitCrossing(Of[Here]);
    if (!J) return UE_BIG_NUMBER;
    const FStreet S = StreetOf(Of[Here]);
    const double Room = FVector2D::DotProduct(FVector2D(PalmBeachTraffic::JunctionCentre(J->id)) - FVector2D(Car.GetActorLocation()), S.On) - J->reach * 100. - BoxOf(Car).X;
    if (Room < (bWas ? -150. : -20.) || Room > 7000.) return UE_BIG_NUMBER;         // over the line already: on, and out of the way
    const PalmLights::ELight Light = LightFor(HisWorld, S.On);
    // A row takes a moment to get going after the light has changed; not the whole green, though, or far back in it he would never see that it is stuck.
    bLight = Light != PalmLights::ELight::Green || LightFor(HisWorld, S.On, -FMath::Min(6., 2. + FMath::Max(0., Room) / 700.)) == PalmLights::ELight::Red;
    const double Stops = Speed * Speed / (2. * InRain(HisWorld, bRaces ? Hard : 380.));
    if (Light == PalmLights::ELight::Green || (!bWas && Stops > FMath::Max(0., Room) + (Light == PalmLights::ELight::Red ? 250. : 0.))) return UE_BIG_NUMBER;        // too late to stop for it
    bAtRed = true;
    return FMath::Max(0., Room - 20.);
}

float FPalmAutoDrive::Crawl() const
{
    if (Lately.Num() < 15) return MAX_flt;
    float Sum = 0.f;
    for (const float Each : Lately) Sum += Each;
    return Sum / Lately.Num();
}

bool FPalmAutoDrive::IsInTheWay(const APalmVehicle& Car) const { return Way.IsValidIndex(Here) && (ToCrossing(Car) < BoxOf(Car).X || Really < -120.); }

bool FPalmAutoDrive::GoRound(const APalmVehicle& Car)
{
    if (!Way.IsValidIndex(Here) || !Cast<APalmVehicle>(Seen.Who.Get())) return false;
    const double Past = PastRow(Car, Seen.Room + Seen.Long + BoxOf(Car).X * 2. + 500.), Before = ToCrossing(Car);
    // A row that reaches to the crossing leaves no room to get back in: then the other way, unless his place is just ahead.
    if (Before > 0. && Past > Before ? StopFar >= 0. || !TurnRound(Car, true) : Beside(Car, Past, 5. + Past / 200.) == 0.) return false;
    Shun = Of[Here];
    FedUpUntil = Clock + 14.;
    return true;
}

bool FPalmAutoDrive::TurnOff(const APalmVehicle& Car)
{
    if (!Way.IsValidIndex(Here)) return false;
    const int32 Lane = Of[Here];
    const FVector2D On = StreetOf(Lane).On;
    int32 Last = Here, Best = INDEX_NONE, Least = MAX_int32;
    while (Last + 1 < Way.Num() && Of[Last + 1] == Lane) ++Last;
    if (StopFar >= 0. && StopFar <= Far[Last]) return false;
    if (Last + 1 < Way.Num() && FMath::Abs(FVector2D::DotProduct(StreetOf(Of[Last + 1]).On, On)) < .7) return true;       // he turns there anyway
    const PalmMapBeach::FLane& L = PalmMapBeach::Lanes[Lane];
    for (int32 I = 0; I < L.nextCount; ++I)
    {
        const int32 To2 = L.next[I];
        if (!IsLane(To2) || PalmMapBeach::Lanes[To2].exit) continue;
        const FStreet S = StreetOf(To2);
        if (FMath::Abs(FVector2D::DotProduct(S.On, On)) > .7) continue;
        int32 Cars = 0;
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
            if (const APalmVehicle* const Other = Each.Get(); Other && Other != &Car && !Other->IsHidden())
            {
                const FVector2D D = FVector2D(Other->GetActorLocation()) - S.A;
                const double Along = FVector2D::DotProduct(D, S.On);
                if (Along > -600. && Along < FMath::Min(S.Long, 9000.) && FMath::Abs(FVector2D::CrossProduct(S.On, D)) < 200.) ++Cars;
            }
        if (Cars < Least) { Least = Cars; Best = To2; }
    }
    if (Best == INDEX_NONE) return false;
    Shun = Lane;
    Replan();
    Plan.Reset();
    if (bPlace) Find(Best, 0.);
    Plan.Insert(Best, 0);
    return true;
}

bool FPalmAutoDrive::MayRace(const APalmVehicle& Car) const
{
    if (!Way.IsValidIndex(Here) || !IsOnStraight()) return false;
    const FStreet S = StreetOf(Of[Here]);
    const FVector2D P(Car.GetActorLocation());
    const double Me = FVector2D::DotProduct(P - S.A, S.On), Left = S.Long - Me;
    if (Left < 9000.) return false;
    if (bLights && LitCrossing(Of[Here]) && LightFor(Car.GetWorld(), S.On, Left / 1900.) != PalmLights::ELight::Green) return false;
    int32 Cars = 0;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
        if (const APalmVehicle* const Other = Each.Get(); Other && Other != &Car && !Other->IsHidden())
        {
            const FVector2D D = FVector2D(Other->GetActorLocation()) - S.A;
            const double On = FVector2D::DotProduct(D, S.On) - Me;
            if (On <= 0. || On >= 9000. || FMath::Abs(FVector2D::CrossProduct(S.On, D)) >= 200.) continue;
            if (bRoom && On < 3500.) return false;          // right behind somebody no road is empty
            ++Cars;
        }
    return Cars <= 2;
}

FVector2D FPalmAutoDrive::Step(const APalmVehicle& Car, float DeltaSeconds, bool bHaste, bool bStand, bool& bOutHorn)
{
    bOutHorn = false;
    bHurries = bHaste && bBold;
    HisWorld = Car.GetWorld();
    Clock += DeltaSeconds;
    if (bStand && (bHurries || Clock < ShovesUntil)) ShovesUntil = Clock;       // somebody gets out: no pushing now
    const FVector2D P(Car.GetActorLocation()), Nose = FVector2D(Car.GetActorForwardVector()).GetSafeNormal();
    const double V = Car.GetSignedSpeed();
    const auto Lost = [this, DeltaSeconds] { LostFor += DeltaSeconds; if (LostFor > 3.f) Fails = 5; return FVector2D::ZeroVector; };
    if (!Way.IsValidIndex(Here) && !Begin(Car)) return Lost();
    if (bAsks && (bStand || Clock > FailedAt + (bHaste ? 2. : 8.)))         // whoever is behind him stays there
    {
        bAsks = bTurns = false;
        if (bRound) { AsideTo = Aside = 0.; bRound = false; }
    }
    if (bAsks && !Behind(Car, FMath::Clamp(BackLong - 60., 60., 200.))) { bAsks = false; BackUntil = Clock + BackFor; BackFrom = P; }
    // Before he turns round he lets by who comes along the other half.
    const bool bMinds = bManners && !bHaste, bNow = bTurns && !bAsks && Clock >= BackUntil, bWaits = bNow && Clock < BackUntil + (bHaste ? 2. : bMinds ? 9. : 6.);
    const bool bTaken = (bWaits || (bNow && bMinds)) && FVector2D::DotProduct(P - Way[Here], Side(Here)) > -100. && !IsLeftFree(Car, -480., 0., 4.), bLooks = bWaits && bTaken;
    if (bNow && !bLooks)
    {
        bTurns = false;
        if (bTaken) { Held = 0.f; Hemmed = FMath::Min(Hemmed, 12.f); }      // they keep coming, as in a long row at night: he stays where he is, and tries it again later
        else TurnRound(Car);
    }

    // The nearest point of the line: further on, or behind the last one while he backs and just after.
    int32 Near = FMath::Max(0, Clock < BackUntil + 1. ? Here - 14 : Here);
    for (int32 I = Near, Last = FMath::Min(Way.Num(), Here + 14); I < Last; ++I) if (FVector2D::DistSquared(P, Way[I]) < FVector2D::DistSquared(P, Way[Near])) Near = I;
    Here = Near;
    if (Clock >= BackUntil && FVector2D::Distance(P, Way[Here]) > 1000. && !Begin(Car)) return Lost();       // pushed off it
    LostFor = 0.f;
    if (Here > 120)
    {
        const int32 Gone = Here - 20;
        Way.RemoveAt(0, Gone); Far.RemoveAt(0, Gone); Pace.RemoveAt(0, Gone); Of.RemoveAt(0, Gone);
        Here -= Gone;
    }
    for (int32 Guard = 0; Guard < 6 && Far.Last() - Far[Here] < Reaches; ++Guard)
    {
        const int32 After = Next(Of.Last());
        if (After == INDEX_NONE) break;
        Lay(After, 0.);
    }
    Measure(bHaste);
    FindStop();

    // What he was to go round has driven on by itself, and nothing else stands there: then he stays in his lane.
    if (bRound && !bIn)
        if (const FAhead Old = Ahead(Car, 0., FMath::Max(0., AsideEnds - Far[Here]), V, false); (!Old.Who.IsValid() || Old.Goes > 150.) && PastRow(Car, 0.) <= 0. && IsLeftFree(Car, 0., -600., 0.))
        {
            AsideTo = 0.;
            Fails = 0;
            bRound = bAsks = false;
            BackUntil = FMath::Min(BackUntil, Clock);
        }

    // How fast.
    const double Slow = InRain(HisWorld, bHaste || bRaces ? Hard : Calm);
    double Want = Pace[Here] * (Passing.IsValid() ? 1.2 : 1.);
    if (bRaces && !bHaste) Want = FMath::Min(Want, Fastest);
    if (StopFar >= 0.) Want = FMath::Min(Want, FMath::Sqrt(2. * Slow * FMath::Max(0., StopFar - Far[Here] - 40.)));
    if (bIn) Want = FMath::Min(Want, 450.);
    const double Within = FMath::Clamp(V * V / (2. * Slow) + 1300., 1500., 6000.), Long = BoxOf(Car).X, Before = ToCrossing(Car);
    double Clear = 0.;                                  // so far away he would be out of the crossing again
    if (!bHaste && AsideTo == 0. && Before > Long - 60. && Before < Within)
    {
        int32 After = Here;
        while (After + 1 < Way.Num() && Of[After] == Of[Here]) ++After;
        const FStreet S = StreetOf(Of[After]);
        while (After + 1 < Way.Num() && FVector2D::DotProduct(Way[After] - S.A, S.On) < 0.) ++After;
        Clear = Far[After] - Far[Here] + 2. * Long + 150.;
    }
    const FAhead Now = Ahead(Car, Aside, FMath::Max(Within, Clear), V, false), Then = Ahead(Car, Aside, FMath::Min(Within, 3000.), V, true);
    // Before a car that stands across his way he leaves room to swing out. Officers who stand before the bumper to get at him are pushed aside, gently.
    const auto Keeps = [this, bHaste](const FAhead& A) { return bHaste ? (!bHurries || A.bPerson || !A.bStands ? 90. : 420.) : A.bPerson ? 320. : A.bAcross ? 500. : 260.; };
    // Behind one that drives he stays most of a second back. When it brakes there is room, and from behind him one sees more than its boot. Not while he goes
    // past somebody: held back by whoever drives before that one, he would stay beside it in the other half of the road.
    const auto Allows = [&](const FAhead& A)
    {
        const double Goes = FMath::Max(0., A.Goes), Gap = bRoom && !bHaste && !bRaces && !Passing.IsValid() && !A.bPerson && !A.bAcross ? FMath::Min(.8 * Goes, 900.) : 0.;
        const double Over = A.Room - Keeps(A) - Gap;
        const double To2 = Gap > 0. && Over < 0. ? FMath::Max(Goes * .7, Goes + Over * .4) : FMath::Sqrt(FMath::Square(Goes) + 2. * Slow * FMath::Max(0., Over));
        return bHaste && A.bOfficer ? FMath::Max(300., To2) : To2;
    };
    Seen = Allows(Now) <= Allows(Then) ? Now : Then;
    Want = FMath::Min(Want, Allows(Seen));
    if (bFalls) if (const APalmVehicle* const Slow2 = Passing.Get()) Want = FMath::Min(Want, FMath::Max(0., Slow2->GetSignedSpeed() - 400.));
    // Not into a crossing he could not leave again: he waits before it while somebody stands in it, or close behind it.
    const double AtLine = FMath::Sqrt(2. * Slow * FMath::Max(0., Before - Long - 50.));
    if (Clock > GoesUntil && Now.Who.IsValid() && Now.bStands && Now.Room + Long > Before + 100. && Now.Room + Long < Clear) Want = FMath::Min(Want, AtLine);
    // Nor before others whose turn it is, as long as he can still stop there; though not for ever, or nobody would let him in at all.
    if (Clear > 0. && Clock > GoesUntil && Before - Long > V * V / 1400. - 30. && GivesWay(Car, V)) GivesTill = Clock + .4;
    const bool bGives = Clock < GivesTill && Clear > 0.;
    if (bGives) Want = FMath::Min(Want, AtLine);
    GivesFor = bGives && FMath::Abs(V) < 60. ? GivesFor + DeltaSeconds : FMath::Max(0.f, GivesFor - DeltaSeconds);
    if (GivesFor > 6.f) { GivesFor = 0.f; GoesUntil = Clock + 6.; }
    if (bRound && (AsideTo == 0. || FMath::Abs(FVector2D::DotProduct(P - Way[Here], Side(Here)) - AsideTo) < 80.)) bRound = false;
    if (bRound) Want = FMath::Min(Want, 260.);
    else if (AsideTo != 0. && !Passing.IsValid()) Want = FMath::Min(Want, bHaste || bRaces ? 1200. : 750.);       // close by something that stands there
    const double Off = FVector2D::DotProduct(P - Way[Here], Side(Here));       // where he really is: the car is not over there yet
    Really = Off;
    if (FMath::Abs(Off - Aside) > 40.)
        if (const FAhead By = Ahead(Car, Off, Within, V, false); By.Who.IsValid()) Want = FMath::Min(Want, FMath::Max(bIn ? 0. : 260., Allows(By)));
    // Beside his lane he looks along that as well, since he wants to get back into it. What will not drive on by itself he goes past too.
    if (Passing.IsValid() || (AsideTo == 0. ? FMath::Abs(Off) > 80. : Far[Here] > AsideEnds - 1000.))
        if (const FAhead In = Ahead(Car, 0., Within, V, false); In.Who.IsValid() && In.Who.Get() != Passing.Get())
        {
            const APalmVehicle* const There = Cast<APalmVehicle>(In.Who.Get());
            if (AsideTo != 0. && !Passing.IsValid() && There && FMath::Abs(In.Goes) < 60. && (bHaste || !There->IsInTraffic()))
                AsideEnds = FMath::Max(AsideEnds, Far[Here] + PastRow(Car, In.Room + In.Long + 2. * Long + 500.));
            else if (Allows(In) < Want) { Want = Allows(In); Seen = In; }
        }
    double Red = UE_BIG_NUMBER;                         // to the line where he stops for the light
    if (bLights && !bHaste) Red = ToRed(Car, V);
    else bLight = bAtRed = false;
    if (bLight) LitAt = Clock;
    if (Red < 1.e6) Want = FMath::Min(Want, FMath::Sqrt(2. * Slow * Red));
    if (bStand || bLooks) Want = 0.;
    Wants = Want;

    // Something stands there. The horn, then round it, on the side that is free; if there is none, back a little and look again. In a row of cars before a
    // crossing he waits like all of them.
    const bool bBlocked = !bStand && Seen.Who.IsValid() && !(bHaste && Seen.bOfficer) && (Want < 60. || Seen.Room < Keeps(Seen) + 60.) && FMath::Abs(V) < 60. && (StopFar < 0. || StopFar - Far[Here] > 300.);
    // Whoever stands in the traffic before a red light is not in the way, nor what is beyond the line where he stops himself. But a row that has not come on
    // for longer than the lights take to go once round (25 s) does not wait for them.
    const APalmVehicle* const InRow = bLight ? Cast<APalmVehicle>(Seen.Who.Get()) : nullptr;
    const bool bFirst = bAtRed && Red <= Seen.Room + (Seen.bPerson ? 300. : 0.);
    // Whoever got out of the car he has run into says what there is to say: about twenty seconds, then he goes on as ever.
    if (!bMinds) bHears = false;
    else if (Clock >= HearAt)
    {
        HearAt = Clock + .3;
        const bool bThere = bBlocked && IsToldOff(Car);
        if (bThere && Clock > HeardAt + 4.) HeardFrom = Clock;
        if (bThere) HeardAt = Clock;
        bHears = bThere && Clock < HeardFrom + 24.;
    }
    if (bStand || bHaste) { Lately.Reset(); Crept = CreptFor = SlowFor = 0.f; }
    else if (bFirst)            // at the next green he is away: only then he counts again, and not at once
    {
        SlowFor = 0.f;
        if (Lately.Num() > 5) Lately.RemoveAt(0, Lately.Num() - 5);
    }
    else if (!bHears)
    {
        Crept += float(FMath::Abs(V)) * DeltaSeconds;
        CreptFor += DeltaSeconds;
        if (CreptFor >= 1.f)
        {
            if (Lately.Num() >= 15) Lately.RemoveAt(0);
            Lately.Add(Crept * .036f / CreptFor);
            Crept = CreptFor = 0.f;
            const float Kmh = Crawl();
            SlowFor = Kmh < 6.f ? SlowFor + 1.f : 0.f;
            if (Kmh > 10.f && Lately.Num() >= 15) Jam = 0;          // he gets on again
        }
    }
    const bool bFedUp = !bHaste && Clock < FedUpUntil;
    const bool bPatient = Hemmed < 35.f && (bFirst || bHears || (!bFedUp && InRow && InRow->IsInTraffic() && !Seen.bAcross));
    Held = bBlocked && !bPatient ? Held + DeltaSeconds : FMath::Max(0.f, Held - 2.f * DeltaSeconds);
    const APalmVehicle* const First = Cast<APalmVehicle>(Seen.Who.Get());
    const bool bRow = First && First->IsInTraffic() && !Seen.bAcross;
    // Somebody who lets people out at the kerb, or the end of a long row, drives on in a moment; and in a car whose driver has just got out nobody hears it.
    if (Held > (bMinds && First && (First->IsInTraffic() || First->IsDeserted()) ? 6.f : 2.5f) && !bGives && Clock > HornAt) { bOutHorn = true; HornAt = Clock + 6.; }
    Hemmed = bBlocked ? Hemmed + DeltaSeconds : FMath::Abs(V) > 200. ? 0.f : Hemmed;
    if (Hemmed > 60.f) Fails = 5;
    // Whoever sits in a car he has just run into needs up to seven seconds to stand beside it (UPalmDrivers).
    const float Patience = bHaste ? .6f : bRow && Before < 5000. ? bFedUp ? 1.5f : 14.f : bMinds && First && First->IsDeserted() && Seen.Room < 400. ? 7.f : 4.f;
    if (Seen.Who.IsValid() && Held > Patience && FMath::Abs(Seen.Goes) < 60. && Clock > BackUntil && Clock > ShovesUntil && !bAsks && !bLooks)
    {
        const double Past = PastRow(Car, Seen.Room + Seen.Long + Long * 2. + 500.);
        const bool bQueue = !bHaste && bRow && Before > 0. && Past > Before;         // it reaches to the crossing: there is no getting back in
        const bool bEnough = Held > (bHaste ? 1.2f : bFedUp ? Patience + 1.f : FMath::Max(9.f, Patience + 2.f));
        const double Free = bQueue ? 0. : LookBeside(Car, Past, 5. + Past / 200., bEnough);
        const double Needs = FMath::Abs(Free) < 200. ? 340. : FMath::Abs(Free) < 300. ? 480. : 700.;   // to swing out before its corner
        if (bQueue && Hemmed < 30.f && !bFedUp) Held -= 3.f;
        else if (!bHaste && Seen.Room > 1000. && !IsStraight(Seen.Room)) { GoesUntil = Clock + 8.; Held = 0.f; }      // round the bend first, and close to it
        else if (Free != 0.)
        {
            AsideTo = Free;
            AsideEnds = Far[Here] + Past;
            bRound = true;
            if (Seen.Room < Needs) Back(Car, 4., Free < 0. ? .4f : -.4f, Needs - Seen.Room);
            Held = 0.f;
        }
        else if (bEnough || bQueue)          // no way round: the other way, then
        {
            Back(Car, bHaste ? 2.4 : 1.8, 1.f);
            bTurns = Clock >= ShovesUntil && (bHaste || bQueue || Fails > 1);       // if he has just begun to push, he does not turn round in the middle of it
            if (!bHaste && !(bTurns && TurnRound(Car, true))) BackSteer = 0.f;       // nothing to turn into here: straight back
        }
    }
    // What will not drive on by itself he sees from afar: out in time, and past it without a stop.
    if (const APalmVehicle* const There = Cast<APalmVehicle>(Now.Who.Get()); There && !bStand && !bIn && AsideTo == 0. && !Passing.IsValid() && Clock > LooksAt && Clock > BackUntil
        && FMath::Abs(There->GetSignedSpeed()) < 60.f && (bHaste || !There->IsInTraffic()) && Now.Room > 700. + .8 * FMath::Abs(V) && FMath::Abs(Off - Aside) < 80. && IsStraight(Now.Room))
    {
        LooksAt = Clock + .3;
        const double Past = PastRow(Car, Now.Room + Now.Long + Long * 2. + 500.);
        if ((Past < Before || Before < 0. || bHaste) && (StopFar < 0. || StopFar - Far[Here] > Past + 300.)) AsideTo = Beside(Car, Past, 2. + Past / FMath::Max(400., V));
        if (AsideTo != 0.) AsideEnds = Far[Here] + Past;
    }
    if (bIn && AsideTo <= 0.)
        for (const double Kerb : {double(PalmMapBeach::Lanes[Of[Here]].kerbRoom) * 100. - BoxOf(Car).Y - 45., 230., 170.})
        {
            if (Kerb < 100. || Ahead(Car, Kerb, 1700., V, false).Who.IsValid()) continue;
            AsideTo = Kerb;
            AsideEnds = UE_BIG_NUMBER;
            break;
        }
    if (!bStand && !bIn && (Passing.IsValid() || !bLight)) Pass(Car, Now, V, DeltaSeconds, bHaste);
    if (AsideTo != 0. && Far[Here] > AsideEnds && (Far[Here] > AsideEnds + 2000. || IsLeftFree(Car, 0., -600., 0.))) { AsideTo = 0.; Fails = 0; }
    Aside = FMath::FInterpConstantTo(Aside, AsideTo, double(DeltaSeconds), bRound && FMath::Abs(V) < 280. ? 500. : FMath::Clamp(FMath::Abs(V) * .6, 60., 320.));

    // Pushes and does not get on: something he cannot see.
    const bool bPushes = !bStand && !bAsks && !bAtRed && Want >= 60. && FMath::Abs(V) < FMath::Min(130., Want * .5) && Clock > BackUntil && Clock > ShovesUntil;
    Stuck = bPushes ? Stuck + DeltaSeconds : FMath::Max(0.f, Stuck - 2.f * DeltaSeconds);

    // Where to: a point on the line some way ahead, seen from the rear axle.
    const double Base = FMath::Max(150., Long * 1.1), Look = bRound && FMath::Abs(V) < 400. ? 330. : FMath::Clamp(420. + .55 * FMath::Abs(V), 450., 1700.);
    int32 Aim = Here;
    while (Aim + 1 < Way.Num() && Far[Aim] - Far[Here] < Look) ++Aim;
    const FVector2D Rear = P - Nose * Base * .5, To2 = Way[Aim] + Side(Aim) * Aside - Rear;
    const double Turn = 2. * FVector2D::CrossProduct(Nose, To2) / FMath::Max(1., To2.SizeSquared());
    const double Lock = FMath::Lerp(36., 8., FMath::Clamp(FMath::Abs(V) / 2800., 0., 1.));
    const float Steer = float(FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan(Turn * Base)) / Lock, -1., 1.));

    if (Stuck > 1.8f) Back(Car, 1.5, Steer > 0.f ? -.6f : .6f);
    if (Clock < ShovesUntil && (V > 700. || (V > 200. && Off * ShoveSide > 380.))) { ShovesUntil = Clock; if (FVector2D::Distance(P, BackFrom) > 400.) Fails = FMath::Max(0, Fails - 1); }
    if (Clock < ShovesUntil) return FVector2D(ShoveSide * (Clock < ShovesUntil - .7 ? 1. : -.3), 1.);
    if (Clock < BackUntil)
    {
        if (const double Got = FVector2D::Distance(P, BackFrom); Got > BackLong || Behind(Car, 50. + V * V / 1000.))
        {
            BackUntil = Clock;
            if (bRound && BackLong < 1.e6 && Got < BackLong - 60.) { bAsks = true; FailedAt = Clock; BackLong -= Got; }      // not as far as he has to: he asks
        }
        return FVector2D(BackSteer, V > (bHaste ? -450. : -230.) ? (bHaste ? -1. : -.75) : 0.);
    }
    if (bAsks) return FVector2D(0., V < -20. ? 1. : -.07);          // the reverse gear: they see the light. Any more of it would roll him into the car behind
    if (Want < 5. && FMath::Abs(V) < 8.) return FVector2D(Steer, 0.);
    return FVector2D(Steer, FMath::Clamp((Want - V) / 200., -1., bHaste || bRaces ? 1. : .8));
}

bool FPalmAutoDrive::IsThere(const APalmVehicle& Car) const
{
    return bPlace && StopFar >= 0. && Way.IsValidIndex(Here) && StopFar - Far[Here] < 400. && FMath::Abs(Car.GetSignedSpeed()) < 12.f;
}

bool FPalmAutoDrive::IsOnStraight() const
{
    if (!Way.IsValidIndex(Here)) return true;
    if (Passing.IsValid() || AsideTo != 0. || bAsks || Clock < BackUntil) return false;      // first back into his lane
    const FStreet S = StreetOf(Of[Here]);
    const double On = FVector2D::DotProduct(Way[Here] - S.A, S.On);
    return On > 1500. && On < S.Long - 2500. && FMath::Abs(FVector2D::CrossProduct(S.On, Way[Here] - S.A)) < 60.;
}

FString FPalmAutoDrive::Say() const
{
    const AActor* const Who = Seen.Who.Get();
    return FString::Printf(TEXT("lane=%d want_kmh=%.0f room_m=%.1f who=%s aside_m=%.1f held=%.1f fails=%d turned=%d passed=%d%s stop_m=%.0f%s shoves=%d hemmed=%.0f"), Of.IsValidIndex(Here) ? Of[Here] : -1, Wants * .036,
        Who ? Seen.Room * .01 : -1., Who ? *Who->GetName() : TEXT("-"), Aside * .01, Held, Fails, Turned, Passed, bFalls ? TEXT("-") : Passing.IsValid() ? TEXT("+") : TEXT(""), StopFar >= 0. ? (StopFar - Far[Here]) * .01 : -1.,
        bAsks ? TEXT(" asks") : bHears ? TEXT(" hears") : bAtRed ? TEXT(" red") : bRaces ? TEXT(" races") : Clock < GivesTill ? TEXT(" gives") : TEXT(""), Shoves, Hemmed);
}
