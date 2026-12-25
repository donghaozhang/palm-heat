#include "PalmGaitPeds.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "PalmCityState.h"
#include "PalmGait.h"
#include "PalmMapBeachTraffic.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmGaitPeds, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarPeds(TEXT("palm.Gait.Peds"), 1,
    TEXT("1 = people of the street stop short of what is in their way and go round it, or turn back where both sides are closed. 0 = they walk against it until they have not come on for a third of a second, as before."));

constexpr float PedLooks = .17f, PedLooksUnseen = .6f;      // seconds between two looks
constexpr double PedReach = 32., PedSeconds = .42;          // cm, and seconds of his pace, that he looks ahead
constexpr double PedNear = 120.;                            // cm to where he goes: from there on he just goes there, to a chair, a door, a hand
constexpr double PedAside = 130.;                           // cm that have to be free beside it
constexpr float PedKeeps = .6f;                             // seconds he keeps to the side he has chosen, at least
constexpr float PedHalts = .16f, PedHaltsPerson = .3f, PedHaltsClosed = .75f;       // seconds he stands before he goes round, and where he cannot
constexpr int32 PedMost = 9, PedMostLate = 4;               // looks in one frame, all together
constexpr float PedPatience = 5.5f;                         // seconds without coming any nearer to where he goes: it is not to be had this way
constexpr double PedKerb = 25.;                             // cm from the edge of the road

struct FPedCount
{
    uint64 Frame = 0;
    int32 Looks = 0, Most = PedMost;
    int32 AllLooks = 0, Met = 0, Round = 0, Closed = 0, Back = 0;
    double Said = 0.;
};
FPedCount GPedCount;

// What his own capsule would run into, over everything he could step on.
bool PedMeets(const ACharacter& Ped, const FVector& Way, double Ahead, FHitResult& Hit)
{
    const UCapsuleComponent* const Capsule = Ped.GetCapsuleComponent();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmGaitPeds), false, &Ped);
    FCollisionResponseParams Response;
    Capsule->InitSweepCollisionParams(Params, Response);
    const FVector P = Ped.GetActorLocation() + FVector(0., 0., 8.);
    ++GPedCount.Looks;
    ++GPedCount.AllLooks;
    return Ped.GetWorld()->SweepSingleByChannel(Hit, P, P + Way * Ahead, FQuat::Identity, Capsule->GetCollisionObjectType(), FCollisionShape::MakeCapsule(28.f, 52.f), Params, Response) && Hit.bBlockingHit;
}
}

bool FPalmGaitPed::GivesUp()
{
    const bool bNow = bGivesUp;
    bGivesUp = false;
    GPedCount.Back += bNow;
    return bNow;
}

FVector FPalmGaitPed::Past(const ACharacter& Ped, const FVector& Way, double Far, float Dt)
{
    if (!PalmGait::On() || CVarPeds.GetValueOnGameThread() == 0 || Way.IsNearlyZero() || Far < PedNear) { Left = Waits = 0.f; return Way; }
    if (Far < Best - 40. || Far > Was + 60.) { Best = Far; Since = 0.f; }      // nearer, or somewhere else altogether
    Was = Far;
    Since = Side != 0.f || Left > 0.f || Since > 0.f ? Since + Dt : 0.f;
    if (Since > PedPatience) { bGivesUp = true; Since = 0.f; Best = Far; }
    Next -= Dt;
    Left -= Dt;
    Waits -= Dt;
    if (Next <= 0.f) Look(Ped, Way, Far);
    if (Waits > 0.f) return FVector::ZeroVector;
    return Left > 0.f ? Way.RotateAngleAxis(Turned, FVector::UpVector) : Way;
}

void FPalmGaitPed::Look(const ACharacter& Ped, const FVector& Way, double Far)
{
    FPedCount& All = GPedCount;
    if (All.Frame != GFrameCounter)
    {
        All.Frame = GFrameCounter;
        All.Looks = 0;
        All.Most = PalmCity::Now(Ped.GetWorld()).Late > .2f ? PedMostLate : PedMost;
        if (const double Now = Ped.GetWorld()->GetTimeSeconds(); Now > All.Said + 20. || Now < All.Said)
        {
            if (All.Met > 0) UE_LOG(LogPalmGaitPeds, Display, TEXT("PALM_GAIT peds looks=%d met=%d round=%d closed=%d back=%d on=1"), All.AllLooks, All.Met, All.Round, All.Closed, All.Back);
            All.AllLooks = All.Met = All.Round = All.Closed = All.Back = 0;
            All.Said = Now;
        }
    }
    if (!Ped.WasRecentlyRendered(.3f)) { Next = PedLooksUnseen; Left = Waits = 0.f; return; }
    if (All.Looks >= All.Most) { Next = .03f; return; }       // in one of the next frames
    Next = PedLooks + .012f * float(Ped.GetUniqueID() % 6);

    const double Pace = Ped.GetCharacterMovement()->MaxWalkSpeed, Ahead = FMath::Min(PedReach + PedSeconds * Pace, Far - 40.);
    const bool bBeside = Left > 0.f;
    const FVector Goes = bBeside ? Way.RotateAngleAxis(Turned, FVector::UpVector) : Way;
    FHitResult Hit;
    if (!PedMeets(Ped, Goes, Ahead, Hit))
    {
        Closed = 0;
        if (!bBeside) Side = 0.f;       // past it: the next one is a new choice
        // Beside it: straight on again only when the straight way is free, and along it for as long as it is not.
        if (bBeside && Left < PedLooks + .1f && PedMeets(Ped, Way, Ahead, Hit)) Left = PedKeeps;
        return;
    }
    const ACharacter* const Other = Cast<ACharacter>(Hit.GetActor());
    if (Other && FVector::DotProduct(Other->GetVelocity(), Goes) > .55 * Pace) return;      // he goes the same way
    ++All.Met;

    const FVector Right(-Way.Y, Way.X, 0.), Wall = Hit.ImpactNormal.GetSafeNormal2D();
    const bool bComes = Other && FVector::DotProduct(Other->GetVelocity(), Way) < -40.;
    // Along a wall he meets at an angle he turns just so far that he goes along it.
    const double Into = Other || Wall.IsNearlyZero() ? 90. : FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(-FVector::DotProduct(Way, Wall), 0., 1.)));
    const double Easy = Into > 62. ? 0. : FVector::DotProduct(Wall, Right) > 0. ? 1. : -1.;
    // The side he has chosen stays his side. Otherwise to the right of who comes towards him, and else to where there is less of it.
    const double First = Side != 0.f ? Side : bComes ? 1. : Easy != 0. ? Easy : FVector::DotProduct(Hit.ImpactPoint - Ped.GetActorLocation(), Right) > 0. ? -1. : 1.;
    for (const double Which : {First, -First})
        for (const double Angle : {Which == Easy ? Into + 3. : 38., 38., 68., 98., 128.})
        {
            const FVector To = Way.RotateAngleAxis(Which * Angle, FVector::UpVector);
            const FVector There = Ped.GetActorLocation() + To * PedAside;
            double Off = 1.e9;
            if (PalmBeachTraffic::OnCarriageway(There.X, There.Y, &Off) || Off < PedKerb) continue;
            FHitResult Beside;
            if (PedMeets(Ped, To, PedAside, Beside)) continue;
            // The first time he stops for it; after that he only turns further.
            if (!bBeside && Waits <= 0.f && Side == 0.f && !bComes && Angle > 30.) Waits = Other ? PedHaltsPerson : PedHalts;
            Turned = float(Which * Angle);
            Side = float(Which);
            Left = PedKeeps + FMath::Max(0.f, Waits);
            Closed = 0;
            ++All.Round;
            return;
        }
    ++All.Closed;
    Waits = PedHaltsClosed;
    Left = 0.f;
    Side = 0.f;
    if (++Closed >= 2) { bGivesUp = true; Closed = 0; }
}
