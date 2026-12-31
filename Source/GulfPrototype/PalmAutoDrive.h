#pragma once

#include "CoreMinimal.h"

class AActor;
class APalmVehicle;
class APawn;

// How he drives by himself: along the lanes of the table, no faster than the bends and the cars ahead allow, round what stands in the way, to a place if he
// has one. It only says how far to push the stick; UPalmAuto pushes it, so the car gets what it gets from a player.
class FPalmAutoDrive
{
public:
    /** From where the car stands now. False: there is no road near. */
    bool Begin(const APalmVehicle& Car);

    /** Independent, full GPS polyline in world XY cm, without engaging any vehicle.
     *  Snap a new pin to a reachable kerb or reuse the exact kerb on reroute. */
    static bool NavigationRoute(const APawn& Pawn, FVector2D Target, bool bSnap, TArray<FVector2D>& OutLine, FVector& OutStop);
    /** A short walk from a parked car can avoid a whole circuit of the block.
     *  The normal drive plan stays available for an explicit pilot request. */
    static bool PreferWalk(const APalmVehicle& Car, FVector2D Target, const FVector& Stop, int32 DriveMetres);
    /** After Begin(), drive to the exact lane of a GPS pin. False if it is unreachable. */
    bool ToNavigationStop(const FVector& Where);

    /** Lane distance in cm plus the planner's U-turn penalty, or negative if unreachable.
     *  Called when choosing a destination, never by the per-frame steering loop. */
    double KerbRouteCost(const FVector2D& Where) const;
    /** Where to stop. Without it he drives about, and takes the streets he has seen least. */
    void To(const FVector& Where);
    void Anywhere();
    /** To the side of the road, slowly, as far as there is room. */
    void PullIn() { bIn |= !Passing.IsValid(); FedUpUntil = -1.; if (Jam != 0) bTurns = false; }
    bool IsIn() const { return bIn && AsideTo > 0. && Really > AsideTo - 40.; }

    /** The stick for this frame: right, forward. bHaste: somebody is after him. bStand: somebody gets in or out, or he does. */
    FVector2D Step(const APalmVehicle& Car, float DeltaSeconds, bool bHaste, bool bStand, bool& bOutHorn);

    /** With somebody after him he takes the emptier streets, goes over the kerb and pushes his way out when he is hemmed in. False: he drives as ever. */
    bool bBold = true;
    /** Nobody after him: he stops at a red light, and waits in the row before it without sounding the horn. */
    bool bLights = true;
    /** Nobody after him, but his foot is down: fast, straight on where he can, past whoever is slower. People and crossings he minds as ever. */
    bool bRaces = false;
    /** Seconds between two looks for a way round what stands before him; at once if that, his car or the lane is another. 0: he looks in every frame. */
    double LooksEvery = .2;
    /** Nobody after him: he hears out the driver whose car he has run into, is slower with the horn in a row of cars, and turns round only if the other half is free. */
    bool bManners = true;
    /** Nobody after him: the faster the car before him goes, the more room he leaves it. False: he drives close up behind it, as before. */
    bool bRoom = true;
    /** Somebody who got out of the car before him shouts at him, and he waits. */
    bool Hears() const { return bHears; }
    /** Whoever that is, from the moment he is out of his car. */
    const AActor* Shouts() const { return Clock < LoudAt + 1.2 ? Loud.Get() : nullptr; }
    /** A street to do that in: a long way straight on, hardly a car on it, and the light at the end not red by the time he is there. */
    bool MayRace(const APalmVehicle& Car) const;
    /** Enough of this car. */
    void Quit() { Fails = 5; }

    /** His pace over the last quarter of a minute, km/h; very large until he has driven that long. Where he is the first at a red light it does not count. */
    float Crawl() const;
    /** Below six for all that time, and he is not just moving off. Before a light it takes as long as the lights take to go once round (25 s), the first time: amber and red alone are 18. */
    bool IsJammed() const { return SlowFor > (Jam == 0 && Clock < LitAt + 8. ? 14.f : 0.f) && Lately.Last() < 8.f; }
    /** In a crossing, or in the other half of the street: no place to leave the car, nobody else would get by. */
    bool IsInTheWay(const APalmVehicle& Car) const;
    /** For a while he does not wait in the row as the others do: past it, or into the other half of the street. False: there is neither. */
    bool GoRound(const APalmVehicle& Car);
    /** At the next crossing into the emptier side street, and from there on to his place. False: there is none, or the place comes before it. */
    bool TurnOff(const APalmVehicle& Car);
    /** He has just tried something against the jam: ten seconds until the next look at his pace. */
    void Tried() { ++Jam; SlowFor = 0.f; Lately.RemoveAt(0, FMath::Min(Lately.Num(), 10)); }
    int32 Jam = 0;                          // so many things he has tried since he last got on
    /** As if there had been no jam: he waits in the row as ever, and no lane is worse than the others. */
    void Forget() { Jam = 0; FedUpUntil = -1.; Shun = INDEX_NONE; }

    bool IsThere(const APalmVehicle& Car) const;
    /** The car does not get on, whatever he tried. */
    bool GivesUp() const { return Fails >= 5; }
    /** Lane occupied by the driver, excluding planned stops and right-of-way
     *  holds. A fixed obstruction and a clear retreat still need checking. */
    int32 RecoveryLane() const
    {
        if (!Of.IsValidIndex(Here) || !Far.IsValidIndex(Here) || bAtRed || bHears || bIn ||
            Clock < GivesTill || (Seen.bPerson && Seen.Room < 600.) ||
            (StopFar >= 0. && StopFar - Far[Here] < 850.)) return INDEX_NONE;
        return Of[Here];
    }
    /** On a straight, away from the crossings: a place to leave the car. */
    bool IsOnStraight() const;
    /** How far his line turns between there and there, cm before him: degrees to the right. Who films him is in the bend before he is. */
    double Bends(double From, double To) const;
    FString Say() const;
    /** A read-only view of the same centreline used for the next steering command. */
    TConstArrayView<FVector2D> Preview() const
    {
        if (!Way.IsValidIndex(Here)) return {};
        return TConstArrayView<FVector2D>(Way.GetData()+Here,FMath::Min(96,Way.Num()-Here));
    }

    /** The steering look-ahead can run beyond the stop for braking. Only draw
     *  through the planner's actual stopping sample. An unconstrained cruise
     *  or a stop beyond the loaded stretch still gets the whole preview. */
    TConstArrayView<FVector2D> MapPreview() const
    {
        const auto Samples=Preview();
        if (!bPlace || StopFar<0. || Samples.IsEmpty()) return Samples;
        int32 Count=0;
        while (Count<Samples.Num() && Far.IsValidIndex(Here+Count) && Far[Here+Count]<=StopFar) ++Count;
        return TConstArrayView<FVector2D>(Samples.GetData(),Count);
    }

private:
    struct FAhead
    {
        double Room = UE_BIG_NUMBER;        // from the bumper to it, cm
        double Goes = 0.;                   // how fast it goes the same way, cm/s
        double Long = 0.;
        TWeakObjectPtr<const AActor> Who;
        bool bPerson = false, bStands = false;
        bool bOfficer = false;              // on foot, and after him
        bool bAcross = false;               // it does not look the way he goes: no row to wait in
    };

    TArray<FVector2D> Way;                  // the line he follows, a point about every metre and a half
    TArray<double> Far;                     // of each point from the beginning, cm
    TArray<double> Pace;                    // no faster than this there, cm/s
    TArray<int32> Of;                       // the lane each belongs to
    TArray<int32> Plan;                     // the lanes to the place, after the last one of the line
    TMap<int32, float> Been;
    FVector2D Heading = FVector2D(1., 0.);  // at the end of the line
    int32 Here = 0;

    int32 NavigationLane = INDEX_NONE; // only GPS stops are bound to a particular carriageway
    bool bPlace = false;
    FVector2D Place = FVector2D::ZeroVector;
    double StopFar = -1.;

    double Aside = 0., AsideTo = 0., AsideEnds = 0.;    // to the right of the line; until that far along it
    double Really = 0.;                                 // and where the car is
    TWeakObjectPtr<const APalmVehicle> Passing;         // the slow one he goes past on the left
    double PassAt = 0., PassEnds = 0.;
    bool bFalls = false;                                // not past it after all: back in behind it
    bool bTurns = false;                                // backs to turn round
    bool bIn = false;                                   // to the side of the road
    float Follows = 0.f;
    int32 Passed = 0;
    bool bRound = false;                                // swings out round something that stands there: slowly, until he is beside the line
    double Clock = 0., BackUntil = -1., HornAt = 0., FailedAt = -100.;
    double LooksAt = 0., GivesTill = -1., GoesUntil = -1.;     // he lets others over the crossing until then; he has waited enough and drives
    bool bAsks = false;                                 // backs if whoever stands close behind him makes room
    double BackFor = 0.;
    float Held = 0.f, Stuck = 0.f, LostFor = 0.f, Falls = 0.f, Hemmed = 0.f, GivesFor = 0.f;
    float BackSteer = 0.f;
    FVector2D BackFrom = FVector2D::ZeroVector;
    double BackLong = 0.;
    int32 Fails = 0, Turned = 0;
    bool bHurries = false;                  // somebody is after him, and bBold
    const UWorld* HisWorld = nullptr;       // of the car he drives, for as long as a Step lasts
    double ShovesUntil = -1.;               // he pushes his way out until then
    float ShoveSide = 1.f, ShoveWas = 0.f;  // to the right, or to the left; the last time
    int32 Shoves = 0;
    bool bLight = false, bAtRed = false;    // a light before him is red or was until a moment ago; he stops for it
    FAhead Seen;                            // for the log
    struct FLooked                          // what he found when he last looked for a way round
    {
        TWeakObjectPtr<const AActor> Car, Who;
        FVector2D From = FVector2D::ZeroVector, Its = FVector2D::ZeroVector;     // where both of them stood
        double At = -100., Past = 0., Free = 0.;
        int32 Lane = INDEX_NONE;
        bool bHurried = false;
    } Looked;
    bool bHears = false;
    double HearAt = 0., HeardFrom = -100., HeardAt = -100.;      // the next look for them; since when; the last time they were there
    double Wants = 0.;
    TArray<float, TInlineAllocator<16>> Lately;         // his pace in each of the last fifteen seconds, km/h
    float Crept = 0.f, CreptFor = 0.f, SlowFor = 0.f;   // the second that runs: so far, cm, and so long; how long it has been a crawl
    double FedUpUntil = -1.;                            // until then he does not wait in the row
    double LitAt = -100.;                               // the last time a light before him was red, or had been until a moment ago
    int32 Shun = INDEX_NONE;                            // the lane of the jam: not that one again

    void Lay(int32 Lane, double From);
    void Start(const FVector2D& P, const FVector2D& Nose, int32 Lane, double On, double From);
    bool TurnRound(const APalmVehicle& Car, bool bOnlyLooks = false);
    int32 Next(int32 Lane);
    void Find(int32 From, double Along);
    bool Find(int32 From, double Along, bool bAnySide);
    void Replan();
    void Measure(bool bHaste);
    /** How far he may go on before the light at the end of his street, cm; a very large number: as far as he likes. */
    double ToRed(const APalmVehicle& Car, double Speed);
    void FindStop();
    FVector2D Side(int32 I) const;
    FAhead Ahead(const APalmVehicle& Car, double Beside, double Within, double Speed, bool bMoves) const;
    bool Behind(const APalmVehicle& Car, double Within) const;
    /** A wall, a post or a fence past the front corner on that side: nothing that gives way. */
    bool IsWall(const APalmVehicle& Car, double Hand) const;
    bool IsLeftFree(const APalmVehicle& Car, double Beside, double Long, double Lasts) const;
    bool HasRoomBefore(const APalmVehicle& Car, const APalmVehicle& Slow) const;
    bool IsStraight(double Long) const;
    /** The wheels stay on the road, so far to the side and for so long a way. */
    bool IsRoad(const APalmVehicle& Car, double Beside, double Long, double Over = 25.) const;
    /** From here to where the lane ends before the crossing; negative in the bend that leads into it. */
    double ToCrossing(const APalmVehicle& Car) const;
    /** Somebody has the crossing before him, and drives across his line before he is through. */
    bool GivesWay(const APalmVehicle& Car, double Speed) const;
    /** So far along the line until there is room on his side again: behind the last of a row that stands there. */
    double PastRow(const APalmVehicle& Car, double Past) const;
    /** To the side of what stands there, for so long a way, where there is road and nobody on it. Nowhere: 0. */
    double Beside(const APalmVehicle& Car, double Past, double Lasts) const;
    /** The same, but what he found a moment ago holds as long as nothing has changed. bSure: he has to know it now. */
    double LookBeside(const APalmVehicle& Car, double Past, double Lasts, bool bSure);
    /** A car without its driver close by, and somebody beside it who is busy with him. */
    bool IsToldOff(const APalmVehicle& Car) const;
    mutable TWeakObjectPtr<const AActor> Loud;                  // the driver of the car he has run into, on his feet; when he was seen last
    mutable double LoudAt = -100.;
    void Pass(const APalmVehicle& Car, const FAhead& First, double Speed, float DeltaSeconds, bool bHaste);
    /** Whoever stands close behind him is asked for room first. */
    void Back(const APalmVehicle& Car, double Seconds, float Steer, double Long = UE_BIG_NUMBER);
};
