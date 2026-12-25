// They have lost him and look for him as people do who have learnt it: at first all of them run to where he was last seen, then they go in twos from corner to corner, one
// looks and the other one keeps his back; they kneel down before the cars, ask who walks by, and the less they find the quieter they get.
// Where one can walk they find out for themselves, some steps in every frame, from the place where they lost him outwards: so they come round corners and into passages.
#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Algo/Reverse.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "TimerManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarSquadHunt(TEXT("palm.Squad.Hunt"), 1, TEXT("0: each of the police searches for himself, and only the places to which it is straight on from where he was last seen (as before). 1: they go in twos, round corners and into passages, look under the cars and ask whoever comes by"));

TAutoConsoleVariable<int32> CVarSquadPosts(TEXT("palm.Squad.Posts"), 1, TEXT("0: police who search always go in twos, and look first where they come by first (as before). 1: as long as there are four of them or fewer each has a place of his own; if there is a passage near where they lost him one goes in and one keeps its corner"));

TAutoConsoleVariable<int32> CVarSquadSlip(TEXT("palm.Squad.Slip"), 1, TEXT("0: police who search and meet somebody in a narrow passage stand there breast to breast (as before). 1: they go past each other, each on his right"));

constexpr int32 HuntAlone = 4;                          // so many of them have a place each
constexpr float HuntQuiet = .6f, HuntOver = .86f;       // of the time they look for him: from here on the guns hang down, from there on they have given up
const TCHAR* const HuntActs[] = {TEXT("rush"), TEXT("look"), TEXT("go"), TEXT("check"), TEXT("under"), TEXT("ask"), TEXT("meet"), TEXT("guard")};
static_assert(UE_ARRAY_COUNT(HuntActs) == int32(EPalmHunt::Num), "One name for each act");

FVector HuntFeet(const APalmPed& P) { return P.GetActorLocation() - FVector(0., 0., P.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()); }
FVector HuntTurned(const FVector& Way, double Degrees) { return Way.RotateAngleAxis(Degrees, FVector::UpVector); }

// A wall stands in his way and nobody has looked at the ground there: along it to the nearer one of its two ends, and round that.
void HuntRound(const APalmPed& P, const FVector& To, TArray<FVector>& Out)
{
    const UWorld& World = *P.GetWorld();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHuntRound), false, &P);
    const FVector Here = HuntFeet(P), Up(0., 0., 97.), Ahead = (To - Here).GetSafeNormal2D();
    FHitResult Hit;
    const auto IsShut = [&](const FVector& From, const FVector& Way, double Long, float Radius)
    {
        return World.SweepSingleByObjectType(Hit, From + Up, From + Up + Way * Long, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(Radius, 50.f), Query);
    };
    FVector Into = Ahead;
    if (IsShut(Here, Ahead, 200., 28.f) && !Hit.ImpactNormal.GetSafeNormal2D().IsNearlyZero()) Into = -Hit.ImpactNormal.GetSafeNormal2D();
    const FVector From = Here - Into * 60., Left(-Into.Y, Into.X, 0.), Ways[] = {(Left | Ahead) < 0. ? -Left : Left, (Left | Ahead) < 0. ? Left : -Left};       // rather on than back
    double Free[2];
    for (int32 I = 0; I < 2; ++I) Free[I] = IsShut(From, Ways[I], 6000., 28.f) ? FMath::Max(Hit.Distance - 30., 0.) : 6000.;
    Out.Reset();
    for (double Off = 200.; Off < FMath::Max(Free[0], Free[1]); Off += 400.)
        for (int32 I = 0; I < 2; ++I)
            if (const FVector At = From + Ways[I] * Off; Off < Free[I] && !IsShut(At, Into, 900., 34.f))
            {
                Out.Append({At, At + Into * 600., To});
                return;
            }
    const int32 Most = Free[0] >= Free[1] ? 0 : 1;
    Out.Append({From + Ways[Most] * Free[Most], To});
}
}

// The ground round the place where they lost him, in squares, as far as one can walk from there; and where in it somebody could be.
struct FPalmHunt
{
    static constexpr int32 Wide = 51, Count = Wide * Wide, MostHides = 280;
    static constexpr double Cell = 180., Reaches = 4800.;

    struct FCell
    {
        FVector At = FVector::ZeroVector;       // the floor there
        float Far = 0.f;                        // so long is the way to it
        uint8 Open = 0, Asked = 0;              // a bit for each of its four sides
        uint8 Walls = 0;                        // whether houses stand on both sides of either way through it: asked, and the answer
        bool bIn = false, bAside = false;       // Aside: only beside its middle there was room, so nobody cuts across it
    };
    struct FHide
    {
        FVector At = FVector::ZeroVector, Into = FVector::ZeroVector;       // where one stands and what one looks at
        float Worth = 0.f;
        TWeakObjectPtr<AActor> Car;
        bool bDone = false, bHeard = false;     // Heard: something was there, so they go at once
        bool bInside = false;                   // of the passage: he runs to its mouth and walks from there
    };
    TArray<FCell> Cells;
    TArray<int32> Wave;
    TArray<FHide> Hides;
    FVector Last = FVector::ZeroVector, Lost = FVector::ZeroVector, Went = FVector::ForwardVector;     // his own place, the floor under it, and which way he went
    int32 Front = 0, Side = 0, Rays = 0, Hidden = 0;
    double Began = 0., Spent = 0.;
    bool bGrown = false, bElsewhere = false, bFarther = false;
    int32 Door = INDEX_NONE, DoorWay = 0, Inside = INDEX_NONE;      // the mouth of a passage near by, on which side of it that leads in, and as far in as they mean to go
    double DoorAt = 0.;
    int32 Mouths = 0;                                               // passages by their width alone, before their walls were asked for; -1: said that there is none

    void Seed(const FVector& Floor)
    {
        Lost = Floor;
        Cells.Reset();
        Cells.SetNum(Count);
        Cells[Count / 2].bIn = true;
        Cells[Count / 2].At = Lost;
        Wave.Reset();
        Wave.Add(Count / 2);
        Front = Side = 0;
        bGrown = bFarther = false;
        Door = Inside = INDEX_NONE;
        Mouths = 0;
    }
    /** One of them stands within the squares and knows no way from there: past the rim as well, then. For the ways only, there are places enough to look at. */
    void Farther()
    {
        Front = Side = 0;
        bGrown = false;
        bFarther = true;
    }
    static int32 Beside(int32 I, int32 D)
    {
        const int32 X = I % Wide, Y = I / Wide;
        switch (D)
        {
        case 0: return X + 1 < Wide ? I + 1 : INDEX_NONE;
        case 1: return Y + 1 < Wide ? I + Wide : INDEX_NONE;
        case 2: return X > 0 ? I - 1 : INDEX_NONE;
        default: return Y > 0 ? I - Wide : INDEX_NONE;
        }
    }
    static int32 Across(int32 D) { return (D + 2) & 3; }
    /** It looked open, but one of them has stood against something there twice. */
    void Shut(const FVector& From, const FVector& To)
    {
        const int32 I = Near(From);
        const FVector Way = (To - From).GetSafeNormal2D();
        for (int32 D = 0; D < 4 && I != INDEX_NONE; ++D)
        {
            const int32 N = (WayOf(D) | Way) > .38 ? Beside(I, D) : INDEX_NONE;
            if (N == INDEX_NONE) continue;
            Cells[I].Open &= ~(1 << D);
            Cells[N].Open &= ~(1 << Across(D));
        }
    }
    static FVector WayOf(int32 D) { return D == 0 ? FVector(1., 0., 0.) : D == 1 ? FVector(0., 1., 0.) : D == 2 ? FVector(-1., 0., 0.) : FVector(0., -1., 0.); }
    FVector Middle(int32 I) const { return Lost + FVector((I % Wide - Wide / 2) * Cell, (I / Wide - Wide / 2) * Cell, 0.); }
    int32 CellAt(const FVector& P) const
    {
        const int32 X = FMath::RoundToInt32((P.X - Lost.X) / Cell) + Wide / 2, Y = FMath::RoundToInt32((P.Y - Lost.Y) / Cell) + Wide / 2;
        return X >= 0 && X < Wide && Y >= 0 && Y < Wide ? Y * Wide + X : INDEX_NONE;
    }
    bool IsIn(int32 I, double Height) const { return I != INDEX_NONE && Cells[I].bIn && FMath::Abs(Cells[I].At.Z - Height) < 130.; }
    /** Under a car that has driven off there is nothing to look for. */
    void Cars()
    {
        for (FHide& H : Hides)
            if (const AActor* const Car = H.Car.Get(); Car && FVector::DistSquared2D(Car->GetActorLocation(), H.Into) > FMath::Square(150.)) { H.Car = nullptr; H.bDone = true; }
    }
    /** The square he stands in, or the next one beside it. */
    int32 Near(const FVector& Feet) const
    {
        const int32 Own = CellAt(Feet);
        if (Own == INDEX_NONE || IsIn(Own, Feet.Z)) return Own;
        int32 Best = INDEX_NONE;
        double Least = FMath::Square(340.);
        for (int32 K = 0; K < 9; ++K)
        {
            const int32 I = CellAt(Feet + FVector((K % 3 - 1) * Cell, (K / 3 - 1) * Cell, 0.));
            if (!IsIn(I, Feet.Z)) continue;
            if (const double Away = FVector::DistSquared2D(Cells[I].At, Feet); Away < Least) { Least = Away; Best = I; }
        }
        return Best;
    }
    bool IsOpen(int32 I, int32 D) const { return (Cells[I].Open & (1 << D)) != 0 && Beside(I, D) != INDEX_NONE; }
    /** Over the corner of a square one only goes if all four sides that meet there are open. */
    int32 Slant(int32 I, int32 D) const
    {
        const int32 E = (D + 1) & 3;
        if (!IsOpen(I, D) || !IsOpen(I, E)) return INDEX_NONE;
        const int32 A = Beside(I, D), B = Beside(I, E);
        return IsOpen(A, E) && IsOpen(B, D) ? Beside(A, E) : INDEX_NONE;
    }

    bool Under(UWorld& World, FVector& P, double From) const
    {
        FHitResult Hit;
        if (!World.LineTraceSingleByObjectType(Hit, FVector(P.X, P.Y, From + 150.), FVector(P.X, P.Y, From - 220.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntFloor), false))
            || Hit.ImpactNormal.Z < .6) return false;
        P.Z = Hit.ImpactPoint.Z;
        return true;
    }
    // Stairs and a ramp go up little by little, a wall does not.
    bool Climbs(UWorld& World, const FVector& A, const FVector& B)
    {
        double Was = A.Z;
        for (int32 K = 1; K <= 4; ++K)
        {
            FVector P = FMath::Lerp(A, B, K * .25);
            if (K < 4) { ++Rays; if (!Under(World, P, P.Z)) return false; }
            if (FMath::Abs(P.Z - Was) > 48.) return false;
            Was = P.Z;
        }
        return true;
    }
    void Tread(UWorld& World, int32 I, int32 D, int32 N)
    {
        const FVector Up(0., 0., 97.);          // over a kerb
        const FVector Aside = D & 1 ? FVector(1., 0., 0.) : FVector(0., 1., 0.);
        FCell& A = Cells[I];
        FCell& B = Cells[N];
        for (const double Off : {0., 55., -55.})        // the passage is not where the middle of the square is
        {
            FVector To = B.bIn ? B.At : Middle(N) + Aside * Off;
            if (!B.bIn)
            {
                ++Rays;
                if (!Under(World, To, A.At.Z) || FMath::Abs(To.Z - A.At.Z) > 115. || (FMath::Abs(To.Z - A.At.Z) > 40. && !Climbs(World, A.At, To))) continue;
            }
            ++Rays;
            FHitResult Hit;
            const bool bShut = World.SweepSingleByObjectType(Hit, A.At + Up, To + Up, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(28.f, 50.f),
                FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntTread), false));
            if (!bShut)
            {
                A.Open |= 1 << D;
                B.Open |= 1 << Across(D);
                if (!B.bIn)
                {
                    B.bIn = true;
                    B.bAside = Off != 0.;
                    B.At = To;
                    B.Far = A.Far + float(FVector::Dist(A.At, To));
                    Wave.Add(N);
                }
                return;
            }
            if (B.bIn) return;
        }
    }
    // Whether somebody could be there: a dead end is best, then a corner, then a passage; of the open ground they look at some spots. What one could see from where
    // he was lost is worth little, unless it is far off.
    void Judge(UWorld& World, int32 I)
    {
        const FCell& C = Cells[I];
        if (C.Far < 420.f || C.Far > Reaches - Cell || Hides.Num() >= MostHides) return;
        static const FVector Ways[] = {FVector(1., 0., 0.), FVector(0., 1., 0.), FVector(-1., 0., 0.), FVector(0., -1., 0.)};
        int32 Shut = 0;
        FVector Into = FVector::ZeroVector;
        for (int32 D = 0; D < 4; ++D) if (!(C.Open & (1 << D))) { ++Shut; Into += Ways[D]; }
        const bool bBetween = Shut == 2 && Into.IsNearlyZero();
        if (Shut < 2 && (I % Wide + 2 * (I / Wide)) % 5 != 0) return;
        if (Shut < 2 && PalmMap::Of(&World).bLanes && PalmBeachTraffic::OnCarriageway(C.At.X, C.At.Y)) return;        // nobody hides on the road, nor stands there to look round
        ++Rays;
        FHitResult Hit;
        const bool bHidden = World.LineTraceSingleByObjectType(Hit, Lost + FVector(0., 0., 155.), C.At + FVector(0., 0., 95.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntHides), false));
        Hidden += bHidden;
        FHide& New = Hides.AddDefaulted_GetRef();
        New.At = C.At;
        New.Into = C.At + (Into.IsNearlyZero() ? (C.At - Lost).GetSafeNormal2D() : Into.GetSafeNormal()) * 260. + FVector(0., 0., 80.);
        New.Worth = (Shut >= 3 ? 1.f : bBetween ? .55f : Shut == 2 ? .8f : Shut == 1 ? .3f : .12f) * (bHidden ? 1.f : FMath::GetMappedRangeValueClamped(FVector2f(800.f, 2600.f), FVector2f(.15f, .7f), float(FVector::Dist2D(Lost, C.At))));
    }
    int32 Until(int32 I, int32 D, int32 Most) const
    {
        int32 K = 0;
        for (; K < Most && IsOpen(I, D); ++K) I = Beside(I, D);
        return K;
    }
    /** An alley or a yard, seven metres between the walls at the most: he would rather go there than along the street. */
    bool IsNarrow(int32 I) const { return Until(I, 0, 4) + Until(I, 2, 4) < 4 || Until(I, 1, 4) + Until(I, 3, 4) < 4; }

    static constexpr int32 Unknown = 99, MostAsks = 12;
    /** So many squares from wall to wall across a way that leads along D. */
    int32 Breadth(int32 I, int32 D) const
    {
        int32 Many = 1;
        for (const int32 S : {(D + 1) & 3, (D + 3) & 3})
        {
            int32 J = I;
            for (int32 K = 0; K < 4; ++K)
            {
                if (!(Cells[J].Asked & (1 << S))) return Unknown;
                if (!IsOpen(J, S)) break;
                J = Beside(J, S);
                ++Many;
            }
        }
        return Many;
    }
    /** Walls higher than a man on both sides, no tables or hedges, and no ceiling, or it is a house: in there nobody sees him. Asked once a square. */
    bool IsWalled(const UWorld& World, int32 I, int32 D, int32& Asks)
    {
        FCell& C = Cells[I];
        const int32 Yes = 4 << (D & 1), Known = 1 << (D & 1);
        if (!(C.Walls & Known))
        {
            if (++Asks > MostAsks) return false;    // the next time
            C.Walls |= Known;
            // A house goes straight up; an awning, a sunshade or a row of railings does not, and the terrace of a cafe is no alley.
            const auto Wall = [&World, &C](const FVector& Over)
            {
                FHitResult Low, High;
                const FVector From = C.At + FVector(0., 0., 175.), Up(0., 0., 130.);
                const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
                const FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmHuntWalls), false);
                return World.LineTraceSingleByObjectType(Low, From, From + Over, Walls, Params) && World.LineTraceSingleByObjectType(High, From + Up, From + Up + Over, Walls, Params)
                    && FMath::Abs(Low.ImpactNormal.Z) < .4 && FMath::Abs(High.ImpactNormal.Z) < .4;
            };
            const FVector Over = WayOf((D + 1) & 3) * 800.;
            if (Wall(Over) && Wall(-Over)
                && !World.LineTraceTestByObjectType(C.At + FVector(0., 0., 175.), C.At + FVector(0., 0., 620.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntRoof), false))) C.Walls |= Yes;
        }
        return (C.Walls & Yes) != 0;
    }
    /** A gap between two houses, seven metres wide at the most, that goes on for a while: whoever runs from them is soonest gone in there. Rather one that lay on his way; at first, as long as they do not know the half of what is round about, only a good one. */
    bool FindDoor(const UWorld& World, double Least)
    {
        double Most = Least;
        int32 Asks = 0;
        Mouths = 0;
        for (const int32 I : Wave)
        {
            const FCell& C = Cells[I];
            if (C.Far < 150.f || C.Far > 2200.f) continue;
            for (int32 D = 0; D < 4; ++D)
            {
                if (!IsOpen(I, D) || !IsOpen(I, Across(D))) continue;
                const int32 In = Breadth(I, D);
                if (In > 4) continue;
                const int32 Before = Beside(I, Across(D)), Out = Breadth(Before, D);
                if (Out == Unknown || Out <= In) continue;
                int32 J = I, Deep = 0;
                for (; Deep < 7 && IsOpen(J, D) && Breadth(Beside(J, D), D) <= 4; ++Deep) J = Beside(J, D);
                if (Deep < 2 || (Deep == 2 && IsOpen(J, D))) continue;          // a short one only if it ends there: a yard
                const double Value = (1.2 + .5 * (WayOf(D) | Went) + .7 * ((C.At - Lost).GetSafeNormal2D() | Went)) * (.6 + .1 * Deep) / (1. + C.Far / 900.);
                ++Mouths;
                if (Value <= Most) continue;
                // Beside its mouth there may well be an open porch: it is an alley if there are walls a few steps further in.
                bool bWalled = false;
                for (int32 K = 0, Further = I; K < FMath::Min(Deep, 3) && !bWalled; ++K) { Further = Beside(Further, D); bWalled = IsWalled(World, Further, D, Asks); }
                // And before it there is the street: much wider, or at least with no walls beside it.
                if (bWalled && (Out >= In + 3 || !IsWalled(World, Before, D, Asks))) { Most = Value; Door = I; DoorWay = D; Inside = J; }
            }
        }
        if (Asks > MostAsks) { Door = INDEX_NONE; DoorAt -= .35; }          // it is not the best yet: on with it soon
        return Door != INDEX_NONE;
    }
    /** Where one stands who keeps it: just outside, at the corner that is nearer to him, and not in the way of whoever goes in. */
    FVector Corner(const FVector& From) const
    {
        const int32 Back = Across(DoorWay);
        const bool bTight = Breadth(Door, DoorWay) == 1;
        FVector Best = Cells[Beside(Door, Back)].At;
        double Least = MAX_dbl;
        for (const int32 S : {(DoorWay + 1) & 3, (DoorWay + 3) & 3})
        {
            int32 J = Door;
            for (int32 K = 0; K < 4 && IsOpen(J, S); ++K) J = Beside(J, S);
            if (!IsOpen(J, Back)) continue;
            int32 K = Beside(J, Back);
            if (bTight && !IsOpen(K, S)) continue;
            const FVector At = bTight ? Cells[Beside(K, S)].At : FMath::Lerp(Cells[J].At, Cells[K].At, .7) + WayOf(S) * 35.;
            if (const double Away = FVector::DistSquared2D(At, From); Away < Least) { Least = Away; Best = At; }
        }
        return Best;
    }
    /** And what he has his gun on. */
    FVector Watched() const { return Cells[Door].At + WayOf(DoorWay) * (Breadth(Door, DoorWay) == 1 ? 100. : 700.) + FVector(0., 0., 90.); }
    bool IsInside(const FVector& P) const { const FVector To = P - Cells[Door].At, In = WayOf(DoorWay); return (To | In) > 0. && (To | In) < 2600. && FMath::Abs(To.X * In.Y - To.Y * In.X) < 700.; }

    void Grow(UWorld& World, int32 Budget, double Milliseconds)
    {
        if (bGrown) return;
        const uint64 From = FPlatformTime::Cycles64();
        for (const int32 Until = Rays + Budget; Rays < Until && Front < Wave.Num() && FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - From) < Milliseconds;)
        {
            const int32 I = Wave[Front], D = Side, N = Beside(I, D);
            if (N == INDEX_NONE) Cells[I].Open |= 1 << D;        // only the map ends here
            else if (!(Cells[I].Asked & (1 << D)) && (bFarther || Cells[I].Far < Reaches))
            {
                Cells[I].Asked |= 1 << D;
                Cells[N].Asked |= 1 << Across(D);
                Tread(World, I, D, N);
            }
            if (++Side < 4) continue;
            Side = 0;
            ++Front;
            if (!bFarther) Judge(World, I);
        }
        Spent += FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - From);
        if (Front < Wave.Num()) return;
        bGrown = true;
        const double Now = World.GetTimeSeconds();
        if (bFarther)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_HUNT ground farther squares=%d rays=%d ms=%.2f after=%.1f t=%.2f"), Wave.Num(), Rays, Spent, Now - Began, Now);
            return;
        }
        int32 Narrow = 0;                       // only now one knows how far it is to the walls
        for (FHide& H : Hides)
            if (const int32 I = CellAt(H.At); !H.Car.IsValid() && !H.bHeard && I != INDEX_NONE && Cells[I].bIn && Cells[I].Far < Reaches - 4. * Cell && IsNarrow(I)) { ++Narrow; H.Worth = FMath::Max(H.Worth, .7f); }
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT ground squares=%d hides=%d hidden=%d narrow=%d rays=%d ms=%.2f after=%.1f t=%.2f"), Wave.Num(), Hides.Num(), Hidden, Narrow, Rays, Spent, Now - Began, Now);
    }

    /** Whether one can walk straight from there, in the square A, to the middle of the square B, with both shoulders. */
    bool Clear(const FVector& Start, int32 A, int32 B) const
    {
        const FVector To = Cells[B].At, Own = Middle(A), Way = (To - Start).GetSafeNormal2D();
        const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(Start, To) / 45.);
        for (const double Off : {0., 42., -42.})
        {
            const FVector Shift(-Way.Y * Off, Way.X * Off, 0.);
            FVector From = Start + Shift;
            From.X = FMath::Clamp(From.X, Own.X - .48 * Cell, Own.X + .48 * Cell);
            From.Y = FMath::Clamp(From.Y, Own.Y - .48 * Cell, Own.Y + .48 * Cell);
            int32 On = A;
            for (int32 K = 1; K <= Steps; ++K)
            {
                const int32 N = CellAt(FMath::Lerp(From, To + Shift, double(K) / Steps));
                if (N == On) continue;
                if (N == INDEX_NONE || !Cells[N].bIn || (Cells[N].bAside && N != B)) return false;
                bool bFree = false;
                for (int32 D = 0; D < 4 && !bFree; ++D) bFree = (IsOpen(On, D) && Beside(On, D) == N) || Slant(On, D) == N;
                if (!bFree) return false;
                On = N;
            }
            if (On != B) return false;
        }
        return true;
    }
    /** Nor anything between them that is smaller than the squares: a bin, a post, the end of some steps. From floor to floor. */
    static bool IsFree(const UWorld& World, const FVector& From, const FVector& To, float Radius = 30.f)
    {
        const FVector Up(0., 0., 97.);
        FHitResult Hit;
        return !World.SweepSingleByObjectType(Hit, From + Up, To + Up, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(Radius, 50.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntStraight), false));
    }
    bool Route(const UWorld& World, const FVector& From, const FVector& To, TArray<FVector>& Out) const
    {
        const int32 A = Near(From), B = Near(To);
        Out.Reset();
        if (A == INDEX_NONE || B == INDEX_NONE || !Cells[A].bIn || !Cells[B].bIn) return false;
        struct FOpen { float Cost; int32 I; bool operator<(const FOpen& O) const { return Cost < O.Cost; } };
        static TArray<float> Costs;             // game thread only
        static TArray<int32> Back, Path;
        static TArray<FOpen> Heap;
        Costs.Init(MAX_flt, Count);
        Back.Init(INDEX_NONE, Count);
        Heap.Reset();
        const auto Left = [&](int32 I) { return float(FVector::Dist2D(Cells[I].At, Cells[B].At)); };
        Costs[A] = 0.f;
        Heap.HeapPush({Left(A), A});
        while (!Heap.IsEmpty())
        {
            FOpen Top;
            Heap.HeapPop(Top, EAllowShrinking::No);
            const int32 I = Top.I;
            if (I == B) break;
            if (Top.Cost > Costs[I] + Left(I) + 1.f) continue;
            for (int32 D = 0; D < 8; ++D)
            {
                const int32 N = D < 4 ? (IsOpen(I, D) ? Beside(I, D) : INDEX_NONE) : Slant(I, D - 4);
                if (N == INDEX_NONE || !Cells[N].bIn) continue;
                const float Cost = Costs[I] + float(FVector::Dist2D(Cells[I].At, Cells[N].At)) + 30.f * float(4 - FMath::CountBits(uint32(Cells[N].Open & 15)));       // rather not along the wall
                if (Cost >= Costs[N]) continue;
                Costs[N] = Cost;
                Back[N] = I;
                Heap.HeapPush({Cost + Left(N), N});
            }
        }
        if (A != B && Back[B] == INDEX_NONE) return false;
        Path.Reset();
        for (int32 I = B; I != INDEX_NONE && I != A; I = Back[I]) Path.Add(I);
        Algo::Reverse(Path);
        // Straight on wherever the ground between two of them is open.
        int32 On = A;
        FVector Here = From;
        for (int32 K = 0; K < Path.Num();)
        {
            int32 Most = K, Tries = 4;
            for (int32 J = FMath::Min(K + 12, Path.Num() - 1); J > K && Tries > 0; --J) if (Clear(Here, On, Path[J]) && Tries-- > 0 && IsFree(World, Here, Cells[Path[J]].At)) { Most = J; break; }
            On = Path[Most];
            Here = Cells[On].At;
            Out.Add(Here);
            K = Most + 1;
        }
        if (Out.IsEmpty()) Out.Add(To); else Out.Last() = To;
        return true;
    }
};

bool UPalmSquad::HuntOn() { return SearchOn() && CVarSquadHunt.GetValueOnGameThread() != 0; }

void UPalmSquad::BeginHunt(const AGulfCharacter& Hero, double Now)
{
    UWorld* const World = GetWorld();
    Map = MakeShared<FPalmHunt>();
    FPalmHunt& H = *Map;
    H.Last = Hero.GetLastKnownPosition();
    H.Began = SearchedAt = Now;
    FVector Floor = H.Last;
    if (!H.Under(*World, Floor, H.Last.Z)) Floor.Z -= 92.;
    H.Seed(Floor);
    H.Went = GoesTo.IsNearlyZero() ? Axis * -1. : GoesTo;       // on the way he had, or away from them

    // Behind the cars that stand there: on the side one does not see from where he was.
    TArray<TPair<double, const APalmVehicle*>, TInlineAllocator<16>> Stand;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        if (const APalmVehicle* const Car = Each.Get(); Car && !Car->IsHidden() && !Car->IsInTraffic() && Car->GetVehicleKind() == EPalmVehicleKind::Car && Car->GetSpeedKmh() < 3.6f)
            if (const FVector To = Car->GetActorLocation() - H.Last; To.SizeSquared2D() < FMath::Square(2800.) && To.SizeSquared2D() > FMath::Square(250.) && FMath::Abs(To.Z) < 250.) Stand.Emplace(To.SizeSquared2D(), Car);
    Stand.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
    for (int32 I = 0; I < FMath::Min(Stand.Num(), 6); ++I)
    {
        const APalmVehicle& Car = *Stand[I].Value;
        const UBoxComponent* const Box = Cast<UBoxComponent>(Car.GetRootComponent());
        const FVector F = Car.GetActorForwardVector().GetSafeNormal2D(), S(-F.Y, F.X, 0.), Half = Box ? Box->GetUnscaledBoxExtent() : Car.GetHullExtentOld();
        FPalmHunt::FHide& New = H.Hides.AddDefaulted_GetRef();
        New.At = Car.GetActorLocation() + S * (((Car.GetActorLocation() - H.Last) | S) > 0. ? 1. : -1.) * (Half.Y + 105.);
        New.At.Z = H.Lost.Z;
        New.Into = FVector(Car.GetActorLocation().X, Car.GetActorLocation().Y, H.Lost.Z + 25.);
        New.Worth = .85f;
        New.Car = const_cast<APalmVehicle*>(&Car);
    }
    Asked.Reset();
    PairsAt = 0.;
    for (FMan& M : Men)
    {
        M.Hide = INDEX_NONE;
        M.Mate = nullptr;
        M.bLeads = true;
        M.Trail.Reset();
        if (M.Duty == EPalmDuty::Search) Begin(M, EPalmHunt::Rush, 0., Now);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HUNT begins lost=(%.0f,%.0f) went=%.0f cars=%d men=%d left=%.0f t=%.2f"), H.Last.X, H.Last.Y, H.Went.Rotation().Yaw, FMath::Min(Stand.Num(), 6), Men.Num(), Hero.GetEscapeLeft(), Now);
}

// Some steps of the look at the ground in each frame, in the order in which one would walk.
void UPalmSquad::Survey(float DeltaSeconds)
{
    if (!Map) return;
    // Quicker at first: before they are there it should be known whether there is a passage.
    const bool bSoon = CVarSquadPosts.GetValueOnGameThread() != 0 && GetWorld()->GetTimeSeconds() < Map->Began + 3.;
    Map->Grow(*GetWorld(), FMath::Clamp(FMath::CeilToInt32((bSoon ? 2000.f : 1000.f) * DeltaSeconds), 4, 40), PalmCity::Now(this).Late > .2f ? .05 : .12);
    if (!Map->bGrown || Map->bElsewhere || Map->Wave.Num() >= 14) return;
    // Nobody can walk to where he was, on a roof or in the water: then round the place from which the nearest of them has looked up to it.
    Map->bElsewhere = true;
    const FMan* Best = nullptr;
    for (const FMan& M : Men) if (M.Duty == EPalmDuty::Search && (!Best || FVector::DistSquared2D(M.Ped->GetActorLocation(), Map->Last) < FVector::DistSquared2D(Best->Ped->GetActorLocation(), Map->Last))) Best = &M;
    if (Best) Map->Seed(HuntFeet(*Best->Ped));
}

// Out to the place from which it is nearest to where he lives.
void UPalmSquad::WayHome(const APalmPed& P, TArray<FVector>& Out) const
{
    Out.Reset();
    if (!Map) return;
    int32 Best = INDEX_NONE;
    double Least = MAX_dbl;
    for (const int32 I : Map->Wave)
        if (const double Away = FVector::DistSquared2D(Map->Cells[I].At, P.Home); Away < Least) { Least = Away; Best = I; }
    if (Best != INDEX_NONE) Map->Route(*GetWorld(), HuntFeet(P), Map->Cells[Best].At, Out);
}

// 0 when they have just lost him, 1 when they give up.
float UPalmSquad::CalmOf(const AGulfCharacter& Hero, double Now) const
{
    const double Gone = Map ? Now - Map->Began : 0., Left = Hero.GetEscapeLeft();
    return Left < 0. || Gone + Left < .1 ? 0.f : float(Gone / (Gone + Left));
}

void UPalmSquad::Begin(FMan& M, EPalmHunt Act, double Seconds, double Now)
{
    APalmPed& P = *M.Ped;
    if (M.bKneels) { M.bKneels = false; P.UnCrouch(); }
    M.Act = Act;
    M.ActAt = M.WentAt = Now;
    M.ActFor = Seconds;
    M.WentFrom = P.GetActorLocation();
    M.bSaid = M.bThere = M.bJogs = false;
    M.Route.Reset();
    M.Leg = 0;
    M.RouteAt = -100.;
    UE_LOG(LogTemp, Display, TEXT("PALM_HUNT man=%d act=%s leads=%d mate=%d at=(%.0f,%.0f) hide=%d t=%.2f"), P.GetRosterIndex(), HuntActs[int32(Act)], M.bLeads ? 1 : 0, M.Mate.IsValid() ? M.Mate->GetRosterIndex() : -1,
        P.GetActorLocation().X, P.GetActorLocation().Y, M.Hide, Now);
}

// Two by two, whoever stands nearest to whom. The one nearer to the place goes first. As long as there are few of them each goes by himself, until they give up.
void UPalmSquad::Pairs(double Now)
{
    if (Now < PairsAt) return;
    PairsAt = Now + .5;
    Map->Cars();
    const AGulfCharacter* const Hero = Player.Get();
    const int32 Alone = CVarSquadPosts.GetValueOnGameThread() != 0 && Hero && CalmOf(*Hero, Now) < HuntOver ? HuntAlone : 0;
    TArray<const FMan*, TInlineAllocator<HuntAlone>> Own;
    for (FMan& M : Men)
    {
        if (M.Duty == EPalmDuty::Search && Own.Num() < Alone)
        {
            Own.Add(&M);
            M.Mate = nullptr;
            M.bLeads = true;
            continue;
        }
        const FMan* const Its = M.Mate.IsValid() ? Find(*M.Mate) : nullptr;
        if (Its && M.Duty == EPalmDuty::Search && Its->Duty == EPalmDuty::Search && Its->Mate == M.Ped && Its->bLeads != M.bLeads) continue;
        M.Mate = nullptr;
        M.bLeads = true;
    }
    for (;;)
    {
        FMan* A = nullptr;
        FMan* B = nullptr;
        double Least = FMath::Square(3000.);
        for (int32 I = 0; I < Men.Num(); ++I)
            for (int32 J = I + 1; J < Men.Num(); ++J)
                if (Men[I].Duty == EPalmDuty::Search && Men[J].Duty == EPalmDuty::Search && !Own.Contains(&Men[I]) && !Own.Contains(&Men[J]) && !Men[I].Mate.IsValid() && !Men[J].Mate.IsValid() && Men[I].Ped.IsValid() && Men[J].Ped.IsValid())
                    if (const double Away = FVector::DistSquared2D(Men[I].Ped->GetActorLocation(), Men[J].Ped->GetActorLocation()); Away < Least) { Least = Away; A = &Men[I]; B = &Men[J]; }
        if (!A) return;
        A->bLeads = FVector::DistSquared2D(A->Ped->GetActorLocation(), Map->Lost) <= FVector::DistSquared2D(B->Ped->GetActorLocation(), Map->Lost);
        B->bLeads = !A->bLeads;
        A->Mate = B->Ped;
        B->Mate = A->Ped;
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT pair leads=%d follows=%d apart=%.0f t=%.2f"), (A->bLeads ? A : B)->Ped->GetRosterIndex(), (A->bLeads ? B : A)->Ped->GetRosterIndex(), FMath::Sqrt(Least), Now);
    }
}

// Beside the place where they lost him a passage leads off: the nearest of them runs to its corner and stays there, his gun up, and the next one goes in past him.
void UPalmSquad::Posts(double Now)
{
    FPalmHunt& H = *Map;
    if (H.Door != INDEX_NONE || Now < H.Began + .9 || Now < H.DoorAt || Now > H.Began + 7. || CVarSquadPosts.GetValueOnGameThread() == 0) return;
    H.DoorAt = Now + .4;
    if (FPalmBelief::Of(*GetWorld()).bDrives || H.Mouths < 0) return;
    if (!H.FindDoor(*GetWorld(), Now < H.Began + 2.6 ? 1. : !H.bGrown && Now < H.Began + 4.6 ? .85 : 0.))
    {
        if (!H.bGrown || Now < H.Began + 2.6 || H.DoorAt < Now + .3) return;            // there is more to see, or to ask
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT no posts: mouths=%d none with walls beside it, after=%.1f t=%.2f"), H.Mouths, Now - H.Began, Now);
        H.Mouths = -1;
        return;
    }
    const FVector Mouth = H.Cells[H.Door].At, End = H.Cells[H.Inside].At;
    FMan* Goes = nullptr;
    FMan* Stays = nullptr;
    double GoesOff = FMath::Square(3500.), StaysOff = GoesOff;
    for (FMan& M : Men)
    {
        if (M.Duty != EPalmDuty::Search || !M.bLeads || M.Mate.IsValid() || !M.Ped.IsValid() || Now < M.GlimpseUntil || M.bSuspects) continue;
        if (M.Act != EPalmHunt::Rush && M.Act != EPalmHunt::Look && M.Act != EPalmHunt::Go) continue;
        if (H.Hides.IsValidIndex(M.Hide) && H.Hides[M.Hide].bHeard) continue;
        const double Off = FVector::DistSquared2D(M.Ped->GetActorLocation(), Mouth);
        if (Off < StaysOff) { Goes = Stays; GoesOff = StaysOff; Stays = &M; StaysOff = Off; }
        else if (Off < GoesOff) { Goes = &M; GoesOff = Off; }
    }
    if (!Goes) Swap(Goes, Stays);               // by himself he keeps no corner
    if (!Goes) { H.Door = INDEX_NONE; return; }

    FPalmHunt::FHide& New = H.Hides.AddDefaulted_GetRef();
    New.At = End;
    New.Into = End + FPalmHunt::WayOf(H.DoorWay) * 260. + FVector(0., 0., 80.);
    New.Worth = 2.f;
    New.bInside = true;
    Goes->Hide = H.Hides.Num() - 1;
    Goes->Spot = End;
    Goes->bHolstered = false;
    Begin(*Goes, EPalmHunt::Go, 18., Now);
    FindRoute(*Goes, End, Now);
    if (Stays)
    {
        Stays->Hide = INDEX_NONE;
        Stays->Spot = H.Corner(Stays->Ped->GetActorLocation());
        Stays->bHolstered = false;
        Begin(*Stays, EPalmHunt::Guard, 24., Now);
        FindRoute(*Stays, Stays->Spot, Now);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HUNT posts goes=%d stays=%d mouth=(%.0f,%.0f) corner=(%.0f,%.0f) end=(%.0f,%.0f) broad=%d of=%d men=%d after=%.1f t=%.2f"), Goes->Ped->GetRosterIndex(), Stays ? Stays->Ped->GetRosterIndex() : -1,
        Mouth.X, Mouth.Y, Stays ? Stays->Spot.X : 0., Stays ? Stays->Spot.Y : 0., End.X, End.Y, H.Breadth(H.Door, H.DoorWay), H.Mouths, Men.Num(), Now - H.Began, Now);
}

int32 UPalmSquad::PickHide(const FMan& M, float Calm) const
{
    const FVector Here = M.Ped->GetActorLocation();
    int32 Best = INDEX_NONE;
    double Most = 0.;
    for (int32 I = 0; I < Map->Hides.Num(); ++I)
    {
        const FPalmHunt::FHide& H = Map->Hides[I];
        if (H.bDone) continue;
        const FVector Out = H.At - Map->Lost;
        double Value = H.Worth * (1. + .45 * (Out.GetSafeNormal2D() | Map->Went)) / (1. + FVector::Dist2D(Here, H.At) / 900.);
        if (Out.SizeSquared2D() > FMath::Square(1200. + 3600. * Calm)) Value *= .45;        // first what is near
        if (Calm > HuntQuiet) Value *= Out.SizeSquared2D() > FMath::Square(1500.) ? 1.5 : .6;       // farther and farther out
        if (H.Car.IsValid() && FVector::DistSquared2D(Here, H.At) > FMath::Square(2000.)) Value *= .5;
        // Where another two of them go nobody else has to, nor on the same side.
        for (const FMan& Other : Men)
        {
            if (&Other == &M || Other.Duty != EPalmDuty::Search || !Other.bLeads || (Other.Act != EPalmHunt::Guard && !Map->Hides.IsValidIndex(Other.Hide))) continue;
            const FVector& Its = Other.Act == EPalmHunt::Guard ? Other.Spot : Map->Hides[Other.Hide].At;
            if (FVector::DistSquared2D(Its, H.At) < FMath::Square(900.)) Value *= .06;
            else if (((Its - Map->Lost).GetSafeNormal2D() | Out.GetSafeNormal2D()) > .7) Value *= .4;
        }
        if (Value > Most && Map->Near(H.At) != INDEX_NONE) { Most = Value; Best = I; }
    }
    return Best;
}

void UPalmSquad::FindRoute(FMan& M, const FVector& To, double Now)
{
    M.Leg = 0;
    M.RouteAt = Now;
    M.bGuess = !Map->Route(*GetWorld(), HuntFeet(*M.Ped), To, M.Route);
    if (M.bGuess) M.Route.Add(To);              // the ground is not known so far yet: straight on
}

// He stands against somebody who has come the other way or stands there: where there is room for one neither would give way. Each keeps to his right, and for that moment
// they are no wall to each other.
FVector UPalmSquad::Slips(FMan& M, const FVector& To, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation(), Way = (To - Here).GetSafeNormal2D();
    if (Now >= M.PastUntil && Now - M.WentAt > .45 && CVarSquadSlip.GetValueOnGameThread() != 0)
    {
        FHitResult Hit;
        const bool bHit = GetWorld()->SweepSingleByObjectType(Hit, Here, Here + Way * 60., FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(34.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmHuntSlips), false, &P));
        if (APalmPed* const Other = bHit ? Cast<APalmPed>(Hit.GetActor()) : nullptr)
        {
            const auto Pass = [](APalmPed& A, APalmPed& B, bool bFreely)
            {
                A.GetCapsuleComponent()->IgnoreActorWhenMoving(&B, bFreely);
                B.GetCapsuleComponent()->IgnoreActorWhenMoving(&A, bFreely);
            };
            Pass(P, *Other, true);
            FTimerHandle Later;
            GetWorld()->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(Other, [Pass, Other, Me = TWeakObjectPtr<APalmPed>(&P)] { if (APalmPed* const Him = Me.Get()) Pass(*Him, *Other, false); }), 2.f, false);
            M.Past = Other;
            M.PastUntil = Now + 2.;
            M.WentAt = Now;
            if (FMan* const Its = Find(*Other); Its && Now >= Its->PastUntil) { Its->Past = &P; Its->PastUntil = M.PastUntil; }
            UE_LOG(LogTemp, Display, TEXT("PALM_HUNT man=%d slips past=%d at=(%.0f,%.0f) t=%.2f"), P.GetRosterIndex(), Other->GetRosterIndex(), Here.X, Here.Y, Now);
        }
    }
    const APalmPed* const Other = Now < M.PastUntil ? M.Past.Get() : nullptr;
    if (!Other) return To;
    const FVector Off = Other->GetActorLocation() - Here;
    return (Off | Way) < -20. || Off.SizeSquared2D() > FMath::Square(260.) ? To : Here + Way * 110. + FVector(-Way.Y, Way.X, 0.) * 42.;
}

// On along his way. What is left of it, or less than nothing: something is in it that the look at the ground did not find.
double UPalmSquad::Along(FMan& M, float Pace, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation();
    for (; M.Leg + 1 < M.Route.Num(); ++M.Leg)
    {
        const double Off = FVector::DistSquared2D(Here, M.Route[M.Leg]);
        if (Off > FMath::Square(90.) || (Off > FMath::Square(40.) && !FPalmHunt::IsFree(*GetWorld(), HuntFeet(P), M.Route[M.Leg + 1], 34.f))) break;     // who cuts a corner too soon stands against it
    }
    if (!M.Route.IsValidIndex(M.Leg)) return 0.;
    double Left = FVector::Dist2D(Here, M.Route[M.Leg]);
    for (int32 I = M.Leg + 1; I < M.Route.Num(); ++I) Left += FVector::Dist2D(M.Route[I - 1], M.Route[I]);
    Go(M, Slips(M, M.Route[M.Leg], Now), 34.f, Pace, Now);
    if (Now > M.AsideAt && !M.Lets.IsValid()) P.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(Pace, 90.f + 2.f * float(Left));     // he slows down for the end of his way and not for each corner of it
    // To and fro on one spot is no way either. One of them did so for fifteen seconds before a car that waited for him, and the gap he wanted into was beside that car.
    if (Now - M.WalkedAt > .6 || FVector::DistSquared2D(Here, M.RoundFrom) > FMath::Square(260.)) { M.RoundFrom = Here; M.RoundSince = Now; }
    M.WalkedAt = Now;
    if (M.Lets.IsValid()) { M.WentFrom = Here; M.WentAt = Now; M.RoundSince = FMath::Max(M.RoundSince, Now - 2.); }     // he stands there on purpose
    if (Now - M.RoundSince > 4. && MakesRoom())
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT man=%d gets no farther at=(%.0f,%.0f) to=(%.0f,%.0f) t=%.2f"), P.GetRosterIndex(), Here.X, Here.Y, M.Route[M.Leg].X, M.Route[M.Leg].Y, Now);
        M.RoundSince = Now;
        return -1.;
    }
    if (FVector::DistSquared2D(Here, M.WentFrom) > FMath::Square(20.)) { M.WentFrom = Here; M.WentAt = Now; }
    else if (Now - M.WentAt > 1.2)
    {
        if (const FVector Feet = HuntFeet(P); Map->Near(Feet) == INDEX_NONE)        // he comes from farther off than they know the ground
        {
            if (Map->bGrown && !Map->bFarther && Map->CellAt(Feet) != INDEX_NONE) Map->Farther();
            const FVector To = M.Route.Last();
            HuntRound(P, To, M.Route);
            const double Long = FVector::Dist2D(Here, M.Route[0]) + (M.Route.Num() > 2 ? 600. : 0.);
            M.Leg = 0;
            M.WentAt = Now;
            M.RouteAt = Now + Long / FMath::Max(Pace, 100.f);           // he is round it before anybody looks for his way anew
            M.bGuess = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_HUNT man=%d round at=(%.0f,%.0f) by=%.0f t=%.2f"), P.GetRosterIndex(), Here.X, Here.Y, Long, Now);
            return Left;
        }
        const bool bAgain = MakesRoom() && FVector::DistSquared2D(Here, M.StuckAt) < FMath::Square(60.);
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT man=%d stuck at=(%.0f,%.0f) to=(%.0f,%.0f) again=%d t=%.2f"), P.GetRosterIndex(), Here.X, Here.Y, M.Route[M.Leg].X, M.Route[M.Leg].Y, bAgain ? 1 : 0, Now);
        if (bAgain) Map->Shut(HuntFeet(P), M.Route[M.Leg]);         // each place he picks after that would lead him past the same thing
        M.StuckAt = Here;
        M.WentAt = Now;
        return -1.;
    }
    return Left;
}

// How he holds himself; his eyes wander farther than his gun does.
void UPalmSquad::Carry(FMan& M, AGulfCharacter& Hero, int32 Pose)
{
    APalmPed& P = *M.Ped;
    M.bLow = true;
    if (!M.bHolstered) Tell(M, Hero, Pose);
    const double Now = GetWorld()->GetTimeSeconds() + 7.3 * P.GetRosterIndex();
    const double Aside = (M.Act == EPalmHunt::Ask || M.Act == EPalmHunt::Meet || GetWorld()->GetTimeSeconds() < M.GlimpseUntil ? 0. : M.bLow ? 46. : 22.) * FMath::Sin(Now * 1.3) * (.6 + .4 * FMath::Sin(Now * .37));
    const FVector To = M.LooksAt - P.GetActorLocation();
    FPalmPoliceFire::Glance(P, P.GetActorLocation() + HuntTurned(To.GetSafeNormal2D(), Aside) * FMath::Max(To.Size2D(), 100.) + FVector(0., 0., To.Z), .6f);
}

void UPalmSquad::Onward(FMan& M, AGulfCharacter& Hero, float Calm, double Now)
{
    M.Hide = INDEX_NONE;
    M.Asks = nullptr;
    if (Calm > HuntOver) return Begin(M, EPalmHunt::Meet, 60., Now);
    M.bHolstered = false;
    if (Calm > .25f && Witness(M, Now)) return Begin(M, EPalmHunt::Ask, 9., Now);
    M.Hide = PickHide(M, Calm);
    if (M.Hide == INDEX_NONE) return Begin(M, EPalmHunt::Look, 1.1, Now);
    Begin(M, EPalmHunt::Go, 15., Now);
    FindRoute(M, Map->Hides[M.Hide].At, Now);
    M.Spot = Map->Hides[M.Hide].At;
    const bool bCar = Map->Hides[M.Hide].Car.IsValid();
    if (bCar || M.Mate.IsValid()) Talk.Say(*M.Ped, Hero, bCar ? EPalmLine::Search : EPalmLine::Corner);     // whoever goes by himself has nobody to cover him
}

// Somebody who walks by and has not been asked yet.
bool UPalmSquad::Witness(FMan& M, double Now)
{
    if (Now < AskedAt + 7.) return false;
    const FVector Here = M.Ped->GetActorLocation();
    APalmPed* Best = nullptr;
    double Least = FMath::Square(1400.);
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const P = Cast<APalmPed>(Each.Get());
        if (!P || !P->MayAsk() || P->bChasing || FMath::Abs(P->GetActorLocation().Z - Here.Z) > 120.) continue;
        const double Away = FVector::DistSquared2D(P->GetActorLocation(), Here);
        if (Away < Least && !Asked.Contains(P) && Map->Near(HuntFeet(*P)) != INDEX_NONE) { Least = Away; Best = P; }
    }
    if (!Best) return false;
    Asked.Add(Best);
    AskedAt = Now;
    M.Asks = Best;
    return true;
}

void UPalmSquad::Asking(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    APalmPed* const Q = M.Asks.Get();
    if (!Q || !Q->IsAvailable() || Q->IsHidden() || Q->FleeLeft > 0.f || Q->bTaken || Now - M.ActAt > M.ActFor) return Onward(M, Hero, CalmOf(Hero, Now), Now);
    const FVector Here = P.GetActorLocation(), There = Q->GetActorLocation();
    const double Away = FVector::Dist2D(Here, There);
    if (Away < 560. || M.bThere)            // he sees who comes to him, and waits
    {
        Q->Phase = 1.5f;
        Q->Faces = Here;
        Q->FacesFor = .8f;
    }
    M.LooksAt = There + FVector(0., 0., 60.);
    if (!M.bHolstered && Away < 700.) { M.bHolstered = true; FPalmPoliceFire::PutAway(P, .1f); }       // not with a gun in his hand
    if (!M.bThere)
    {
        if (Away < 190.) { M.bThere = true; M.ActAt = Now; M.ActFor = 5.; M.Until = 0.; }
        else
        {
            if (Now > M.RouteAt + .8) FindRoute(M, There, Now);
            if (Along(M, Away > 700. ? 300.f : 170.f, Now) < 0.) return Onward(M, Hero, CalmOf(Hero, Now), Now);
            return Carry(M, Hero, FPalmPoliceOrder::Run);
        }
    }
    Halt(M);
    Carry(M, Hero, FPalmPoliceOrder::Run);
    const double Gone = Now - M.ActAt;
    if (!M.bSaid && Gone > .3) { M.bSaid = true; Talk.Say(P, Hero, EPalmLine::Ask); P.Motion.Gesture(TEXT("Talk")); }
    if (M.Until <= 0. && Gone > 2.)
    {
        // Only who can see him now, or nearly, knows anything.
        M.Until = Now;
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHuntWitness), false, Q);
        Query.AddIgnoredActor(&Hero);
        const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
        const FVector Truly = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : Hero.GetActorLocation();
        const bool bSaw = FVector::DistSquared(Truly, There) < FMath::Square(2600.) && !GetWorld()->LineTraceSingleByObjectType(Hit, There + FVector(0., 0., 60.), Truly + FVector(0., 0., 30.), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
        Talk.Say(*Q, Hero, bSaw ? EPalmLine::SawHim : EPalmLine::SawNone);
        Q->Motion.Gesture(bSaw ? TEXT("Wave") : TEXT("Talk"));
        if (bSaw)
        {
            FPalmHunt::FHide& New = Map->Hides.AddDefaulted_GetRef();
            New.At = Truly + HuntTurned(FVector::ForwardVector, FMath::FRandRange(0., 360.)) * FMath::FRandRange(150., 500.);
            New.At.Z = Truly.Z - 92.;
            New.Into = Truly;
            New.Worth = 6.f;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HUNT asks man=%d whom=%d saw=%d dist=%.0f t=%.2f"), P.GetRosterIndex(), Q->GetRosterIndex(), bSaw ? 1 : 0, FVector::Dist2D(Truly, There), Now);
    }
    if (Gone > 3.8) Onward(M, Hero, CalmOf(Hero, Now), Now);
}

// A shot, a crash, somebody who cries out: the nearest two go there.
void UPalmSquad::Noise(const FVector& Where, double Now)
{
    if (!Map || Map->Hides.ContainsByPredicate([&Where](const FPalmHunt::FHide& H) { return H.bHeard && !H.bDone && FVector::DistSquared2D(H.Into, Where) < FMath::Square(1000.); })) return;
    FMan* Best = nullptr;
    double Least = FMath::Square(6000.);
    for (FMan& M : Men)
    {
        if (M.Duty != EPalmDuty::Search || !M.bLeads || (Map->Hides.IsValidIndex(M.Hide) && Map->Hides[M.Hide].bHeard)) continue;
        if (const double Away = FVector::DistSquared2D(M.Ped->GetActorLocation(), Where); Away < Least) { Least = Away; Best = &M; }
    }
    if (!Best) return;
    FPalmHunt::FHide& New = Map->Hides.AddDefaulted_GetRef();
    New.At = FVector(Where.X, Where.Y, Map->Lost.Z);
    New.Into = Where;
    New.Worth = 3.f;
    New.bHeard = true;
    Best->Hide = Map->Hides.Num() - 1;
    Best->bHolstered = false;
    Begin(*Best, EPalmHunt::Go, 15., Now);
    FindRoute(*Best, New.At, Now);
    if (AGulfCharacter* const Hero = Player.Get()) Talk.Say(*Best->Ped, *Hero, EPalmLine::OverThere);
    UE_LOG(LogTemp, Display, TEXT("PALM_HUNT noise man=%d where=(%.0f,%.0f) dist=%.0f t=%.2f"), Best->Ped->GetRosterIndex(), Where.X, Where.Y, FMath::Sqrt(Least), Now);
}

// The second one of the two: some steps behind him where he has just been, and while he stands he looks the other way.
void UPalmSquad::Follows(FMan& M, FMan& Lead, AGulfCharacter& Hero, float Calm, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation(), There = Lead.Ped->GetActorLocation();
    const double Gap = FVector::Dist2D(Here, There), Hand = P.GetRosterIndex();
    const bool bMeets = Lead.Act == EPalmHunt::Meet;
    if (M.Act != Lead.Act) Begin(M, Lead.Act, Lead.ActFor, Now);
    M.Hide = INDEX_NONE;
    if (bMeets && !M.bHolstered && Now > M.ActAt + 1.) { M.bHolstered = true; FPalmPoliceFire::PutAway(P, .1f); }
    if (!bMeets && Lead.Act != EPalmHunt::Ask) M.bHolstered = false;

    const double Keeps = bMeets ? 200. : 340.;
    if (Gap < Keeps * (M.bThere ? 1.5 : 1.12))
    {
        M.bThere = true;
        M.WentAt = Now;
        const FVector Back = Gap > 1. ? (Here - There).GetSafeNormal2D() : P.GetActorForwardVector();
        if (bMeets) M.LooksAt = There + FVector(0., 0., 60.);
        else if (Lead.Act == EPalmHunt::Under) M.LooksAt = Lead.LooksAt;        // on the car, in case he jumps up
        else M.LooksAt = Here + HuntTurned(Back, 60. * FMath::Sin(Now * 1.1 + Hand)) * 700. + FVector(0., 0., 20.);
        Halt(M);
        Carry(M, Hero, Calm > HuntQuiet || bMeets || Lead.Act == EPalmHunt::Ask ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Aim);
        if (bMeets && Lead.bSaid && !M.bSaid) M.bSaid = Talk.Say(P, Hero, EPalmLine::Nothing);
        return;
    }
    M.bThere = false;
    if (Now > M.RouteAt + .6 || M.Route.IsEmpty())
    {
        FVector Where = There;
        double Long = FVector::Dist2D(There, Lead.Trail.IsEmpty() ? There : Lead.Trail.Last());
        for (int32 I = Lead.Trail.Num() - 1; I >= 0 && !bMeets; --I)
        {
            Where = Lead.Trail[I];
            if (I > 0) Long += FVector::Dist2D(Lead.Trail[I], Lead.Trail[I - 1]);
            if (Long > Keeps - 40.) break;
        }
        // Not in his very footsteps, if there is room.
        const double Feet = HuntFeet(P).Z;
        const FVector Way = (There - Where).GetSafeNormal2D();
        Where.Z = Feet;
        const FVector Beside = Where + FVector(-Way.Y, Way.X, 0.) * (P.GetRosterIndex() % 2 ? 100. : -100.);
        if (const int32 A = Map->CellAt(Where), B = Map->CellAt(Beside); Map->IsIn(A, Feet) && Map->IsIn(B, Feet) && Map->Clear(Where, A, B) && FPalmHunt::IsFree(*GetWorld(), Where, Beside)) Where = Beside;
        FindRoute(M, Where, Now);
    }
    M.bJogs = Gap > (M.bJogs ? 520. : 780.);
    const float Pace = M.bJogs ? .92f * RunsAt(P) : FMath::Max(130.f, Lead.Ped->GetCharacterMovement()->MaxWalkSpeed * (Gap > 470. ? 1.3f : 1.f));
    if (Along(M, Pace, Now) < 0.) M.RouteAt = -100.;
    const FVector Way = (P.Goal - Here).GetSafeNormal2D();
    M.LooksAt = Here + HuntTurned(Way.IsNearlyZero() ? P.GetActorForwardVector() : Way, (P.GetRosterIndex() % 2 ? 1. : -1.) * (28. + 22. * FMath::Sin(Now * 1.4 + Hand))) * 700. + FVector(0., 0., 20.);
    Carry(M, Hero, M.bJogs || Lead.bJogs || Lead.Act == EPalmHunt::Rush || Calm > HuntQuiet ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
}

void UPalmSquad::Hunt(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation();
    M.bAsks = false;
    M.Cover = FPalmCover();
    if (!Map || (Hero.IsSearching() && !Map->Last.Equals(Hero.GetLastKnownPosition(), 1.))) BeginHunt(Hero, Now);
    if (M.Duty != EPalmDuty::Search)
    {
        M.Hide = INDEX_NONE;
        M.Trail.Reset();
        M.bHolstered = false;
        Set(M, EPalmDuty::Search, Now);
        const bool bLate = CalmOf(Hero, Now) > .3f;             // he comes back to it: no need to run any more
        Begin(M, bLate ? EPalmHunt::Look : EPalmHunt::Rush, bLate ? .8 : 0., Now);
    }
    Pairs(Now);
    Posts(Now);
    const float Calm = CalmOf(Hero, Now);
    if (M.Trail.IsEmpty() || FVector::DistSquared2D(M.Trail.Last(), Here) > FMath::Square(70.))
    {
        if (M.Trail.Num() > 12) M.Trail.RemoveAt(0);
        M.Trail.Add(Here);
    }

    if (Now < M.GlimpseUntil)               // somebody is there
    {
        if (M.bKneels) { M.bKneels = false; P.UnCrouch(); }
        M.bHolstered = false;
        M.bThere = true;
        M.WentAt = Now;
        M.LooksAt = M.Glimpse + FVector(0., 0., 30.);
        Halt(M);
        Carry(M, Hero, FPalmPoliceOrder::Aim);
        return;
    }
    if (M.bSuspects)                        // he goes and looks who it was
    {
        M.bSuspects = false;
        if (FMan* const Other = !M.bLeads && M.Mate.IsValid() ? Find(*M.Mate) : nullptr) Other->bLeads = false;
        M.bLeads = true;
        FPalmHunt::FHide& New = Map->Hides.AddDefaulted_GetRef();
        New.At = M.Glimpse - FVector(0., 0., 92.);
        New.Into = M.Glimpse + FVector(0., 0., 30.);
        New.Worth = 3.f;
        New.bHeard = true;
        M.Hide = Map->Hides.Num() - 1;
        Begin(M, EPalmHunt::Go, 12., Now);
        FindRoute(M, New.At, Now);
    }
    if (FMan* const Lead = !M.bLeads && M.Mate.IsValid() ? Find(*M.Mate) : nullptr) return Follows(M, *Lead, Hero, Calm, Now);

    for (int32 I = 0; I < Map->Hides.Num(); ++I)        // what he walks past he has seen
        if (FPalmHunt::FHide& H = Map->Hides[I]; I != M.Hide && !H.bDone && !H.Car.IsValid() && FVector::DistSquared2D(H.At, Here) < FMath::Square(250.)) H.bDone = true;
    const double Gone = Now - M.ActAt;
    const auto LooksRound = [&](const FVector& Way, double Degrees, double Height) { M.LooksAt = Here + HuntTurned(Way.IsNearlyZero() ? P.GetActorForwardVector() : Way.GetSafeNormal2D(), Degrees) * 700. + FVector(0., 0., Height); };
    switch (M.Act)
    {
    case EPalmHunt::Rush:
    {
        // The nearest one goes right up to it, the others stop where they see it.
        int32 Rank = 0;
        const double Left = FVector::Dist2D(Here, Map->Lost);
        for (const FMan& Other : Men) Rank += &Other != &M && Other.Ped.IsValid() && Other.Duty == EPalmDuty::Search && Other.bLeads && FVector::Dist2D(Other.Ped->GetActorLocation(), Map->Lost) < Left;
        if (Left < 380. + 320. * Rank || Gone > 9.) return Begin(M, EPalmHunt::Look, 1. + .4 * Rank, Now);
        if (Now > M.RouteAt + 1.5) FindRoute(M, Map->Lost, Now);
        const bool bRuns = Left > 700. + 320. * Rank;
        if (Along(M, bRuns ? RunsAt(P) : 230.f, Now) < 0.) return Begin(M, EPalmHunt::Look, .6, Now);
        M.LooksAt = Map->Lost + FVector(0., 0., 130.);
        return Carry(M, Hero, bRuns ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
    }
    case EPalmHunt::Look:
        LooksRound(Map->Went, FMath::Lerp(-75., 75., FMath::SmoothStep(0., 1., Gone / FMath::Max(M.ActFor, .1))) * (P.GetRosterIndex() % 2 ? 1. : -1.), 20.);
        M.bThere = true;
        Halt(M);
        Carry(M, Hero, Calm > HuntQuiet ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Aim);
        if (Gone > M.ActFor) Onward(M, Hero, Calm, Now);
        return;

    case EPalmHunt::Go:
    {
        if (!Map->Hides.IsValidIndex(M.Hide) || Map->Hides[M.Hide].bDone || (Calm > HuntOver && !Map->Hides[M.Hide].bHeard)) return Onward(M, Hero, Calm, Now);
        FPalmHunt::FHide& H = Map->Hides[M.Hide];
        const double Off = FVector::Dist2D(Here, H.At);
        const bool bQuiet = Calm > HuntQuiet && !H.bHeard;
        // Into the passage: he runs as far as its mouth.
        const bool bBefore = H.bInside && Map->Door != INDEX_NONE && ((Here - Map->Cells[Map->Door].At) | FPalmHunt::WayOf(Map->DoorWay)) < -140.;
        if (H.bInside && !bBefore && !M.bSaid) M.bSaid = Talk.Say(P, Hero, EPalmLine::Corner);
        M.bJogs = H.bInside ? bBefore : !bQuiet && Off > (M.bJogs ? 700. : 1000.);
        if (M.bGuess && Now > M.RouteAt + 1.5) FindRoute(M, H.At, Now);         // by now they may know the ground there
        const double Left = Along(M, bBefore ? .9f * RunsAt(P) : bQuiet ? 150.f : M.bJogs ? 345.f : H.bHeard ? 160.f : 190.f, Now);
        if (Left < 0. || Gone > M.ActFor)
        {
            H.bDone |= Map->Near(HuntFeet(P)) != INDEX_NONE;            // whoever is not even near it yet says nothing about the place
            return Onward(M, Hero, Calm, Now);
        }
        if (Left < (H.Car.IsValid() || M.Leg + 1 < M.Route.Num() ? 90. : 230.)) return Begin(M, H.Car.IsValid() ? EPalmHunt::Under : EPalmHunt::Check, H.Car.IsValid() ? 2.4 : FMath::FRandRange(1.2, 1.9), Now);
        if (Off < 620.) M.LooksAt = H.Into;
        else
        {
            // Round the corner before he comes to it.
            const FVector Ahead = M.Route[M.Leg] - Here;
            const bool bTurns = M.Leg + 1 < M.Route.Num() && Ahead.SizeSquared2D() < FMath::Square(330.);
            LooksRound(bTurns ? M.Route[M.Leg + 1] - Here : Ahead, 20. * FMath::Sin(Now * 1.6 + P.GetRosterIndex()), 10.);
        }
        return Carry(M, Hero, bQuiet || M.bJogs ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
    }
    case EPalmHunt::Check:
    case EPalmHunt::Under:
    {
        if (!Map->Hides.IsValidIndex(M.Hide)) return Onward(M, Hero, Calm, Now);
        FPalmHunt::FHide& H = Map->Hides[M.Hide];
        M.bThere = true;
        Halt(M);
        if (M.Act == EPalmHunt::Under)
        {
            M.LooksAt = H.Into;
            const bool bDown = Gone > .3 && Gone < 1.8;
            if (bDown != M.bKneels) { M.bKneels = bDown; if (bDown) P.Crouch(); else P.UnCrouch(); }
        }
        else LooksRound(H.Into - Here, 45. * FMath::Sin(Gone * 3.4), 0.);
        Carry(M, Hero, M.bKneels ? FPalmPoliceOrder::Duck : Calm > HuntQuiet ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Aim);
        if (Gone < M.ActFor) return;
        const FVector Was = H.At;
        for (FPalmHunt::FHide& Each : Map->Hides) if (FVector::DistSquared2D(Each.At, Was) < FMath::Square(Each.Car.IsValid() ? 60. : 520.)) Each.bDone = true;
        H.bDone = true;
        if (FMath::FRand() < .6f) Talk.Say(P, Hero, EPalmLine::Nothing);
        return Onward(M, Hero, Calm, Now);
    }
    case EPalmHunt::Ask: return Asking(M, Hero, Now);

    case EPalmHunt::Guard:
    {
        if (Map->Door == INDEX_NONE || Calm > HuntQuiet || Gone > M.ActFor) return Onward(M, Hero, Calm, Now);
        const FVector In = Map->Watched();
        if (!M.bThere)
        {
            if (M.bGuess && Now > M.RouteAt + 1.) FindRoute(M, M.Spot, Now);
            const bool bRuns = FVector::DistSquared2D(Here, M.Spot) > FMath::Square(M.bJogs ? 260. : 420.);
            M.bJogs = bRuns;
            const double Left = Along(M, bRuns ? .9f * RunsAt(P) : 220.f, Now);
            if ((Left < 0. || Gone > 8.) && FVector::DistSquared2D(Here, M.Spot) > FMath::Square(330.)) return Onward(M, Hero, Calm, Now);
            if (Left < 40. || Gone > 8.) { M.bThere = true; M.ActAt = Now; }
            M.LooksAt = In;
            return Carry(M, Hero, bRuns ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
        }
        // Down the passage while the other one is in there, and now and then over his shoulder along the street.
        M.WentAt = Now;
        Halt(M);
        if (const double Round = FMath::Fmod(Gone, 7.); Round > 5.4) LooksRound(In - Here, P.GetRosterIndex() % 2 ? 115. : -115., 20.);
        else LooksRound(In - Here, 9. * FMath::Sin(Now * 1.1 + P.GetRosterIndex()), 10.);
        Carry(M, Hero, FPalmPoliceOrder::Aim);
        if (Gone > 9. && !Men.ContainsByPredicate([&](const FMan& Other)
            { return &Other != &M && Other.Duty == EPalmDuty::Search && Other.Ped.IsValid() && (Map->IsInside(Other.Ped->GetActorLocation()) || (Map->Hides.IsValidIndex(Other.Hide) && Map->Hides[Other.Hide].bInside)); })) Onward(M, Hero, Calm, Now);
        return;
    }
    case EPalmHunt::Meet:
    {
        const APalmPed* const Mate = M.Mate.Get();
        if (Mate) M.LooksAt = Mate->GetActorLocation() + FVector(0., 0., 60.);
        else LooksRound(Map->Went, 60. * FMath::Sin(Gone * .9), 10.);
        M.bThere = true;
        Halt(M);
        if (!M.bHolstered && Gone > .7) { M.bHolstered = true; FPalmPoliceFire::PutAway(P, 0.f); }
        Carry(M, Hero, FPalmPoliceOrder::Run);
        if (!M.bSaid && Gone > 1.5 && (!Mate || FVector::DistSquared2D(Mate->GetActorLocation(), Here) < FMath::Square(330.)) && Talk.Say(P, Hero, Mate ? EPalmLine::Anything : EPalmLine::Nothing))
        {
            M.bSaid = true;
            P.Motion.Gesture(TEXT("Talk"));
        }
        return;
    }
    default: return;
    }
}
