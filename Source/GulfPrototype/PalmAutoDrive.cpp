#include "PalmAutoDrive.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"

#include "PalmMapBeach_Lanes.inl"

namespace
{
constexpr double Bit = 150.;                // between two points of the line, cm
constexpr double Calm = 330., Hard = 620.;  // how he brakes, cm/s²
constexpr double Reaches = 13000.;          // so much of the line is always laid ahead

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
}

FVector2D FPalmAutoDrive::Side(int32 I) const
{
    const FVector2D On = (Way[FMath::Min(I + 1, Way.Num() - 1)] - Way[FMath::Max(I - 1, 0)]).GetSafeNormal();
    return FVector2D(-On.Y, On.X);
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
    const FVector2D P0 = Way.Last(), P3 = S.A + S.On * FMath::Clamp(From, 0., S.Long);
    const double Chord = FVector2D::Distance(P0, P3), Along = FVector2D::DotProduct(Heading, S.On);
    const double Arm = Chord * (Along > .95 ? .33 : Along < -.9 ? .9 : .5);
    const FVector2D P1 = P0 + Heading * Arm, P2 = P3 - S.On * Arm;
    const int32 Count = FMath::Max(1, FMath::CeilToInt32(Chord * 1.15 / Bit));
    for (int32 I = 1; I <= Count; ++I)
    {
        const double U = double(I) / Count, V = 1. - U;
        Put(P0 * (V * V * V) + P1 * (3. * V * V * U) + P2 * (3. * V * U * U) + P3 * (U * U * U));
    }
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
        const float Cost = Been.FindRef(To2) + FMath::FRand() * .7f;
        if (Cost < Least) { Least = Cost; Best = To2; }
    }
    if (Best == INDEX_NONE) Best = IsLane(L.uturn) ? L.uturn : L.nextCount > 0 ? L.next[0] : INDEX_NONE;
    if (Best != INDEX_NONE) Been.FindOrAdd(Best) += 1.f;
    return Best;
}

// The shortest way over the lanes from so far along this one to one that passes the place, on the side where the place is if there is one.
void FPalmAutoDrive::Find(int32 From, double Along)
{
    if (!Find(From, Along, false)) Find(From, Along, true);
}

bool FPalmAutoDrive::Find(int32 From, double Along, bool bAnySide)
{
    Plan.Reset();
    const auto Passes = [this, bAnySide](int32 Lane, double After)
    {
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
        for (int32 I = 0; I < L.nextCount; ++I) Try(L.next[I], StreetOf(L.next[I]).Long);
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
    bFalls = bTurns = bIn = false;
    BackUntil = -1.;
    Held = Stuck = 0.f;
    if (Lane == INDEX_NONE) return;
    Way.Add(P); Far.Add(0.); Pace.Add(0.); Of.Add(Lane);
    Heading = Nose;
    Lay(Lane, From);
    if (bPlace) Find(Lane, On);
}

// Into the other half of the street, the way he came from.
bool FPalmAutoDrive::TurnRound(const APalmVehicle& Car)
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
    if (Best == INDEX_NONE) return false;
    Start(P, FVector2D(Car.GetActorForwardVector()).GetSafeNormal(), Best, On, On + 650.);
    ++Turned;
    return true;
}

void FPalmAutoDrive::To(const FVector& Where)
{
    if (bPlace && FVector2D::DistSquared(Place, FVector2D(Where)) < 250. * 250.) return;
    bPlace = true;
    Place = FVector2D(Where);
    Replan();
}

void FPalmAutoDrive::Anywhere()
{
    if (!bPlace) return;
    bPlace = false;
    Replan();
}

// The point of the line that is nearest to the place, once the line gets there.
void FPalmAutoDrive::FindStop()
{
    StopFar = -1.;
    if (!bPlace) return;
    double Least = 1200. * 1200.;
    for (int32 I = Here; I < Way.Num(); ++I)
    {
        const double Away = FVector2D::DistSquared(Way[I], Place);
        if (Away < Least) { Least = Away; StopFar = Far[I]; }
        else if (StopFar >= 0. && Far[I] > StopFar + 3000.) break;
    }
}

void FPalmAutoDrive::Measure(bool bHaste)
{
    const double Grip = bHaste ? 560. : 300., Slow = bHaste ? Hard : Calm;
    for (int32 I = Here; I < Way.Num(); ++I)
    {
        double V = double(PalmMapBeach::Lanes[Of[I]].speedLimit) * 100. * (bHaste ? 1.7 : 1.25);
        const FVector2D &A = Way[FMath::Max(0, I - 3)], &B = Way[I], &C = Way[FMath::Min(Way.Num() - 1, I + 3)];
        const double Area = FMath::Abs(FVector2D::CrossProduct(B - A, C - A));
        if (Area > 1.) V = FMath::Min(V, FMath::Sqrt(Grip * FVector2D::Distance(A, B) * FVector2D::Distance(B, C) * FVector2D::Distance(C, A) / (2. * Area)));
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
    const auto Test = [&](const AActor& Who, const FVector2D& Nose, const FVector2D& Its, const FVector2D& Goes, double Margin, bool bPerson)
    {
        const FVector2D At(Who.GetActorLocation());
        if (FMath::Abs(Who.GetActorLocation().Z - Level) > 300. || FVector2D::DistSquared(At, P) > FMath::Square(Within + 2500.)) return;
        for (int32 I = Here; I < Way.Num(); ++I)
        {
            const double Room = Far[I] - Far[Here] - Half.X;
            if (Room < -60.) continue;
            if (Room > Within || Room >= Best.Room) break;
            const double When = bMoves ? FMath::Min(2.5, FMath::Max(0., Room) / FMath::Max(Speed, 350.)) : 0.;
            const FVector2D To2 = Way[I] + Side(I) * Beside - At - Goes * When;
            const double X = FMath::Max(0., FMath::Abs(FVector2D::DotProduct(To2, Nose)) - Its.X), Y = FMath::Max(0., FMath::Abs(FVector2D::CrossProduct(Nose, To2)) - Its.Y);
            if (X * X + Y * Y >= FMath::Square(Half.Y + Margin)) continue;
            Best.Room = FMath::Max(0., Room);
            const FVector2D Right2 = Side(I);
            Best.Goes = bMoves ? 0. : FVector2D::DotProduct(Goes, FVector2D(Right2.Y, -Right2.X));
            Best.Long = 2. * FMath::Max(Its.X, Its.Y);
            Best.Who = &Who;
            Best.bPerson = bPerson;
            Best.bStands = Goes.SizeSquared() < 150. * 150.;
            break;
        }
    };
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == &Car || Other->IsHidden() || Other->GetVehicleKind() == EPalmVehicleKind::Boat || Other->GetVehicleKind() == EPalmVehicleKind::Helicopter) continue;
        const FVector2D Nose = FVector2D(Other->GetActorForwardVector()).GetSafeNormal();
        Test(*Other, Nose, BoxOf(*Other), Nose * Other->GetSignedSpeed(), 28., false);
    }
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        const ACharacter* const Person = Each.Get();
        if (!Person || Person->IsHidden() || !Person->GetActorEnableCollision()) continue;
        if (const APalmPed* const Ped = Cast<APalmPed>(Person); Ped && !Ped->IsAvailable()) continue;
        Test(*Person, FVector2D(1., 0.), FVector2D(34., 34.), FVector2D(Person->GetVelocity()), 55., true);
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

void FPalmAutoDrive::Back(const APalmVehicle& Car, double Seconds, float Steer, double Long)
{
    if (Clock > FailedAt + 25.) Fails = 0;
    FailedAt = Clock;
    ++Fails;
    Held = Stuck = 0.f;
    if (Behind(Car, 200.)) return;
    BackUntil = Clock + Seconds;
    BackSteer = Steer;
    BackFrom = FVector2D(Car.GetActorLocation());
    BackLong = Long;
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

bool FPalmAutoDrive::IsRoad(const APalmVehicle& Car, double Beside, double Long) const
{
    const double Wheels = Beside + FMath::Sign(Beside) * BoxOf(Car).Y;
    for (int32 I = Here; I < Way.Num() && Far[I] - Far[Here] < Long; I += 2)
    {
        const FVector2D At = Way[I] + Side(I) * Wheels;
        double Out = 0.;
        if (!PalmBeachTraffic::OnCarriageway(At.X, At.Y, &Out) && Out > 25.) return false;
    }
    return true;
}

double FPalmAutoDrive::ToCrossing() const
{
    const FStreet S = StreetOf(Of[Here]);
    const double On = FVector2D::DotProduct(Way[Here] - S.A, S.On);
    return On < -50. ? On : S.Long - On;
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
        const bool bDone = Before < -Both - 330.;
        bFalls = !bDone && (Clock > PassEnds || Before > 3500. || !IsLeftFree(Car, AsideTo, Speed * Lasts, Lasts));
        Falls = bFalls ? Falls + DeltaSeconds : 0.f;
        if (Falls > 3.f && FMath::Abs(Slow->GetSignedSpeed()) < 60.f)       // it has stopped as well, beside him: backwards until there is room behind it
        {
            Falls = 0.f;
            Back(Car, 6., 0.f, FMath::Max(0., Both + 650. - Before));
        }
        if (!bDone && !(bFalls && Before > Both + 100.)) return;
        if (bDone) ++Passed;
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
    if (!bSlow || Follows < (bHaste ? .4f : 2.f)) return;
    const double Goes = FMath::Min(Free * 1.2, First.Goes + 900.), Gain = Goes - First.Goes;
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

FVector2D FPalmAutoDrive::Step(const APalmVehicle& Car, float DeltaSeconds, bool bHaste, bool bStand, bool& bOutHorn)
{
    bOutHorn = false;
    Clock += DeltaSeconds;
    const FVector2D P(Car.GetActorLocation()), Nose = FVector2D(Car.GetActorForwardVector()).GetSafeNormal();
    const double V = Car.GetSignedSpeed();
    const auto Lost = [this, DeltaSeconds] { LostFor += DeltaSeconds; if (LostFor > 3.f) Fails = 5; return FVector2D::ZeroVector; };
    if (!Way.IsValidIndex(Here) && !Begin(Car)) return Lost();
    if (bTurns && Clock >= BackUntil) { bTurns = false; TurnRound(Car); }

    int32 Near = Here;
    for (int32 I = Here; I < Way.Num() && I < Here + 14; ++I) if (FVector2D::DistSquared(P, Way[I]) < FVector2D::DistSquared(P, Way[Near])) Near = I;
    Here = Near;
    if (FVector2D::Distance(P, Way[Here]) > 1000. && !Begin(Car)) return Lost();       // pushed off it
    LostFor = 0.f;
    if (Here > 120)
    {
        const int32 Gone = Here - 10;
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

    // How fast.
    const double Slow = bHaste ? Hard : Calm;
    double Want = Pace[Here] * (Passing.IsValid() ? 1.2 : 1.);
    if (StopFar >= 0.) Want = FMath::Min(Want, FMath::Sqrt(2. * Slow * FMath::Max(0., StopFar - Far[Here] - 40.)));
    if (bIn) Want = FMath::Min(Want, 450.);
    const double Within = FMath::Clamp(V * V / (2. * Slow) + 1300., 1500., 6000.), Long = BoxOf(Car).X, Before = ToCrossing();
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
    const double Keep = bHaste ? 90. : 260.;
    const auto Allows = [&](const FAhead& A) { return FMath::Sqrt(FMath::Square(FMath::Max(0., A.Goes)) + 2. * Slow * FMath::Max(0., A.Room - Keep - (A.bPerson ? 60. : 0.))); };
    Seen = Allows(Now) <= Allows(Then) ? Now : Then;
    Want = FMath::Min(Want, Allows(Seen));
    if (bFalls) if (const APalmVehicle* const Slow2 = Passing.Get()) Want = FMath::Min(Want, FMath::Max(0., Slow2->GetSignedSpeed() - 400.));
    // Not into a crossing he could not leave again: he waits before it while somebody stands in it, or close behind it.
    if (Now.Who.IsValid() && Now.bStands && Now.Room + Long > Before + 100. && Now.Room + Long < Clear) Want = FMath::Min(Want, FMath::Sqrt(2. * Slow * FMath::Max(0., Before - Long - 50.)));
    if (bRound && (AsideTo == 0. || FMath::Abs(FVector2D::DotProduct(P - Way[Here], Side(Here)) - AsideTo) < 80.)) bRound = false;
    if (bRound) Want = FMath::Min(Want, 260.);
    if (bStand) Want = 0.;
    Wants = Want;

    // Something stands there. The horn, then round it, on the side that is free; if there is none, back a little and look again. In a row of cars before a
    // crossing he waits like all of them.
    const bool bBlocked = !bStand && Seen.Who.IsValid() && (Want < 60. || Seen.Room < Keep + 60.) && FMath::Abs(V) < 60. && (StopFar < 0. || StopFar - Far[Here] > 300.);
    Held = bBlocked ? Held + DeltaSeconds : FMath::Max(0.f, Held - 2.f * DeltaSeconds);
    if (Held > 2.5f && Clock > HornAt) { bOutHorn = true; HornAt = Clock + 6.; }
    Hemmed = bBlocked ? Hemmed + DeltaSeconds : FMath::Abs(V) > 200. ? 0.f : Hemmed;
    if (Hemmed > 60.f) Fails = 5;
    const APalmVehicle* const First = Cast<APalmVehicle>(Seen.Who.Get());
    const float Patience = bHaste ? .6f : First && First->IsInTraffic() && Before < 5000. ? 14.f : 4.f;
    if (Held > Patience && FMath::Abs(Seen.Goes) < 60. && Clock > BackUntil)
    {
        const double Past = Seen.Room + Seen.Long + Long * 2. + 500.;
        double Free = 0.;
        for (const double Beside : {-170., -250., -330., -410., 170., 250.})
        {
            if (!IsRoad(Car, Beside, Past)) continue;
            if (Ahead(Car, Beside, Past, 500., false).Who.IsValid() || Ahead(Car, Beside, Past + 1500., 500., true).Who.IsValid()) continue;
            if (Beside < -200. && !IsLeftFree(Car, Beside, Past, Past / 450.)) continue;
            Free = Beside;
            break;
        }
        const double Needs = FMath::Abs(Free) < 200. ? 340. : 480.;         // to swing out before its corner
        if (Free != 0. && !bHaste && Seen.Room < 230. && Behind(Car, 200.)) Held -= 3.f;        // somebody close behind him as well
        else if (Free != 0.)
        {
            AsideTo = Free;
            AsideEnds = Far[Here] + Past;
            bRound = true;
            if (Seen.Room < Needs) Back(Car, 4., Free < 0. ? .4f : -.4f, Needs - Seen.Room);
            Held = 0.f;
        }
        else if (Held > (bHaste ? 1.2f : FMath::Max(9.f, Patience + 2.f)))          // no way round: the other way, then
        {
            Back(Car, bHaste ? 2.4 : 1.8, 1.f);
            bTurns = Clock < BackUntil && (bHaste || Fails > 1);
        }
    }
    if (bIn && AsideTo <= 0.)
        for (const double Beside : {double(PalmMapBeach::Lanes[Of[Here]].kerbRoom) * 100. - BoxOf(Car).Y - 45., 230., 170.})
        {
            if (Beside < 100. || Ahead(Car, Beside, 1700., V, false).Who.IsValid()) continue;
            AsideTo = Beside;
            AsideEnds = UE_BIG_NUMBER;
            break;
        }
    if (!bStand && !bIn) Pass(Car, Now, V, DeltaSeconds, bHaste);
    if (AsideTo != 0. && Far[Here] > AsideEnds) AsideTo = 0.;
    Aside = FMath::FInterpConstantTo(Aside, AsideTo, double(DeltaSeconds), bRound && FMath::Abs(V) < 280. ? 500. : FMath::Clamp(FMath::Abs(V) * .6, 60., 320.));

    // Pushes and does not get on: something he cannot see.
    const bool bPushes = !bStand && Want >= 60. && FMath::Abs(V) < FMath::Min(130., Want * .5) && Clock > BackUntil;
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
    if (Clock < BackUntil)
    {
        if (Behind(Car, 130.) || FVector2D::Distance(P, BackFrom) > BackLong) BackUntil = Clock;
        return FVector2D(BackSteer, V > (bHaste ? -450. : -230.) ? (bHaste ? -1. : -.75) : 0.);
    }
    if (Want < 5. && FMath::Abs(V) < 8.) return FVector2D(Steer, 0.);
    return FVector2D(Steer, FMath::Clamp((Want - V) / 200., -1., bHaste ? 1. : .8));
}

bool FPalmAutoDrive::IsThere(const APalmVehicle& Car) const
{
    return bPlace && StopFar >= 0. && Way.IsValidIndex(Here) && StopFar - Far[Here] < 400. && FMath::Abs(Car.GetSignedSpeed()) < 12.f;
}

bool FPalmAutoDrive::IsOnStraight() const
{
    if (!Way.IsValidIndex(Here)) return true;
    const FStreet S = StreetOf(Of[Here]);
    const double On = FVector2D::DotProduct(Way[Here] - S.A, S.On);
    return On > 1500. && On < S.Long - 2500. && FMath::Abs(FVector2D::CrossProduct(S.On, Way[Here] - S.A)) < 60.;
}

FString FPalmAutoDrive::Say() const
{
    const AActor* const Who = Seen.Who.Get();
    return FString::Printf(TEXT("lane=%d want_kmh=%.0f room_m=%.1f who=%s aside_m=%.1f held=%.1f fails=%d turned=%d passed=%d%s stop_m=%.0f"), Of.IsValidIndex(Here) ? Of[Here] : -1, Wants * .036,
        Who ? Seen.Room * .01 : -1., Who ? *Who->GetName() : TEXT("-"), Aside * .01, Held, Fails, Turned, Passed, bFalls ? TEXT("-") : Passing.IsValid() ? TEXT("+") : TEXT(""), StopFar >= 0. ? (StopFar - Far[Here]) * .01 : -1.);
}
