#include "PalmPoliceDoor.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmClips.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmPoliceDoor, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarPoliceDoor(TEXT("palm.PoliceDoor"), 2, TEXT("0: the police do not make him get out of a car that stands, they only stand beside it; 1: the first of them stands right behind the door, where he wants to step out; 2: further back"));

constexpr double Ring = 1400.;          // from here on each of them has a place of his own at the car, in centimetres
constexpr float Rolls = 9.f;            // km/h: faster than this it is on its way, and they run after it
constexpr float Stops = 2.6f;           // km/h: slower than this he can be made to get out
constexpr float Waits = 2.25f;          // time after the first warning, not including the previous AI tick
constexpr float Tries = 5.f;            // seconds to get to the door, then he shouts from where he is
constexpr double AtHisPlace = 80.;

// Where they stand. The first one stands behind the door, where it does not hit him. With room he also leaves the driver, who opens it himself and comes round
// its rear edge to shut it, the place to do that.
void PlacesAt(const APalmVehicle& Car, bool bOtherDoor, bool bRoom, FVector (&Out)[6], FVector& OutDoor)
{
    const UBoxComponent* const Hull = Cast<UBoxComponent>(Car.GetRootComponent());
    const FVector Half = Hull ? Hull->GetScaledBoxExtent() : Car.GetHullExtentOld();
    const FTransform Frame(FRotator(0., Car.GetActorRotation().Yaw, 0.), Car.GetActorLocation());
    FVector Door = Frame.InverseTransformPosition(Car.DriversDoor());
    if (bOtherDoor) Door.Y = -Door.Y;
    const double Side = Door.Y < 0. ? -1. : 1.;
    const double Behind = FMath::Max(Door.X - (bRoom ? 207. : 112.), -Half.X + 15.);
    const FVector Local[6] = {
        {Behind, Side * (Half.Y + (bRoom ? 95. : 58.)), 0.},
        {FMath::Min(Door.X + 180., Half.X - 10.), Side * (Half.Y + 100.), 0.},
        {Behind, -Side * (Half.Y + 75.), 0.},
        {Half.X * .6, -Side * (Half.Y + 100.), 0.},
        {-Half.X - 95., Side * 62., 0.},
        {-Half.X - 95., -Side * 62., 0.}};
    for (int32 I = 0; I < 6; ++I) Out[I] = Frame.TransformPosition(Local[I]);
    OutDoor = Frame.TransformPosition(Door);
}

// A wall or a car that stands there: not one of the people, and not the traffic that goes by.
bool IsShut(const APalmVehicle& Car, const FVector& At)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceDoorRoom), false, &Car);
    TArray<FOverlapResult> Found;
    Car.GetWorld()->OverlapMultiByChannel(Found, At + FVector(0., 0., 45.), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.f, 60.f), Query);
    return Found.ContainsByPredicate([](const FOverlapResult& Each)
    {
        const AActor* const What = Each.GetActor();
        const APalmVehicle* const Other = Cast<APalmVehicle>(What);
        return Each.bBlockingHit && What && !What->IsA<ACharacter>() && !(Other && Other->GetSpeedKmh() > Rolls);
    });
}
}

bool FPalmPoliceDoor::Decide(APalmPed& P, AGulfCharacter& Hero, APawn* Current, float Step, bool bSees, FVector& Goal)
{
    const bool bWas = P.bAtCar;
    Away(P);
    APalmVehicle* const Car = Cast<APalmVehicle>(Current);
    if (!Car) { P.RoundCar = 0.f; return false; }   // on foot: his patience belongs to the arrest
    const bool bRoad = Car->GetVehicleKind() == EPalmVehicleKind::Car || Car->GetVehicleKind() == EPalmVehicleKind::Bike;
    const double Away2D = FVector::Dist2D(P.GetActorLocation(), Car->GetActorLocation());
    if (Car->IsTracked() || CVarPoliceDoor.GetValueOnGameThread() == 0 || !bRoad || Car->GetSpeedKmh() > Rolls || !(bSees || bWas) || Away2D > Ring)
    {
        P.Contact = P.RoundCar = 0.f;
        return false;
    }

    FVector Places[6], Door;
    const bool bRoom = CVarPoliceDoor.GetValueOnGameThread() >= 2 && Car->GetVehicleKind() == EPalmVehicleKind::Car;
    PlacesAt(*Car, false, bRoom, Places, Door);
    if (bRoom && IsShut(*Car, Places[0])) PlacesAt(*Car, false, false, Places, Door);       // a wall close by: up to the door then
    if (IsShut(*Car, Places[0])) PlacesAt(*Car, true, bRoom, Places, Door);

    // Each place goes to whoever is nearest to it, the door first: so they all come to the same answer without a word. Who has one keeps it against somebody as
    // near; one with a wall there is none; and who does not see the car from behind a fence gets none.
    TArray<const APalmPed*, TInlineAllocator<8>> Men;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(P.GetWorld()))
        if (const APalmPed* const Man = Cast<APalmPed>(Each.Get()); Man && (Man == &P || Man->bAtCar) && Man->IsOfficer() && Man->IsAvailable() && Man->bChasing && !Man->IsHidden()
            && FVector::DistSquared2D(Man->GetActorLocation(), Car->GetActorLocation()) < Ring * Ring) Men.Add(Man);
    int32 Mine = INDEX_NONE;
    for (int32 I = 0; I < UE_ARRAY_COUNT(Places) && Men.Num() > 0 && Mine == INDEX_NONE; ++I)
    {
        if (I > 0 && IsShut(*Car, Places[I])) continue;
        int32 Best = 0;
        double Least = MAX_dbl;
        for (int32 J = 0; J < Men.Num(); ++J)
        {
            const bool bHas = (Men[J] != &P || bWas) && Men[J]->CarPlace == I;
            const double Far = FVector::Dist2D(Men[J]->GetActorLocation(), Places[I]) - (I == 0 && Men[J]->Contact > 0.f ? 300. : bHas ? 200. : 0.);
            if (Far < Least) { Least = Far; Best = J; }
        }
        if (Men[Best] == &P) Mine = I;
        else Men.RemoveAt(Best);
    }
    P.CarPlace = Mine;
    const bool bNear = Away2D < Car->GetHullExtentOld().Size2D() + 300., bStill = Car->GetSpeedKmh() <= Stops && !Car->IsBoarding();
    if (Mine == INDEX_NONE)             // no room for him: he stays where he is, the gun up
    {
        P.Contact = P.RoundCar = 0.f;
        if (!bNear) return false;
        P.bAtCar = true;
        P.StopsAt = 34.f;
        Goal = P.GetActorLocation();
        P.Faces = Car->GetActorLocation();
        P.FacesFor = .6f;
        FPalmPoliceFire::Cover(P, Hero, true);
        return true;
    }

    const double Left = FVector::Dist2D(P.GetActorLocation(), Places[Mine]);
    P.RoundCar = Mine == 0 && bStill && bNear && Left >= AtHisPlace ? P.RoundCar + Step : 0.f;
    const bool bNoWay = P.RoundCar > Tries;         // a wall on one side, a car on the other
    P.bAtCar = true;
    P.StopsAt = 34.f;
    Goal = bNoWay ? P.GetActorLocation() : Places[Mine];
    if (Mine == 1 || Mine == 3)         // round whoever stands behind the door, not between him and the car
    {
        const FVector Ahead = Car->GetActorForwardVector().GetSafeNormal2D(), By = P.GetActorLocation() - Places[Mine - 1];
        FVector Out = Places[Mine - 1] - Car->GetActorLocation();
        Out = (Out - Ahead * (Out | Ahead)).GetSafeNormal2D();
        if ((By | Ahead) < 40. && By.Size2D() < 200.) Goal = Places[Mine - 1] + Ahead * 90. + Out * 90.;
    }
    UCharacterMovementComponent* const Move = P.GetCharacterMovement();
    Move->MaxWalkSpeed = FMath::Min(Move->MaxWalkSpeed, float(200. + 1.2 * Left));      // he runs there, and not past it
    const bool bThere = Left < AtHisPlace || bNoWay;
    if (bThere) { P.Faces = Mine == 0 ? Door : Car->GetActorLocation(); P.FacesFor = .6f; }
    FPalmPoliceFire::Cover(P, Hero, bThere && Mine != 0);
    if (Mine != 0 || !bThere || !bStill) { P.Contact = 0.f; return true; }

    // A detour timer must never let someone reach through an adjacent
    // van or a garden wall. Keep the order to surround, but restart the
    // countdown if the route to the actual door has closed.
    const FVector Hand = P.GetActorLocation() + FVector(0., 0., 33.);
    const FVector Handle = Door + FVector(0., 0., 32.);
    FCollisionQueryParams Reach(SCENE_QUERY_STAT(PalmPoliceHandle), false, &P);
    Reach.AddIgnoredActor(Car);
    Reach.AddIgnoredActor(&Hero);
    if (FVector::DistSquared2D(Hand, Handle) > FMath::Square(315.) ||
        P.GetWorld()->LineTraceTestByChannel(Hand, Handle, ECC_Visibility, Reach))
    {
        P.Contact = 0.f;
        return true;
    }
    if (const double Now = P.GetWorld()->GetTimeSeconds(); P.Contact <= 0.f && Now > P.QuietUntil)
    {
        P.QuietUntil = Now + 5.;        // not again each time the car rolls a little
        Hero.Feedback(P.ContextLabel() + (Car->GetVehicleKind() == EPalmVehicleKind::Bike ? TEXT(": Get off the bike!") : TEXT(": Step out of the car!")), 2.2f);
        PalmAction::Sound(&P, P.GetRole() == EPalmRole::Swat ? TEXT("swat_shout") : TEXT("cop_shout"), .7f);
        P.Motion.Gesture(TEXT("Talk"));
        UE_LOG(LogPalmPoliceDoor, Display, TEXT("PALM_COPDOOR officer=%d at the door of %s, %d of them t=%.2f"), P.GetRosterIndex(), *Car->GetDisplayName(), Men.Num(), Now);
    }
    P.Contact = P.Contact <= 0.f ? .001f : P.Contact + Step;
    if (P.Contact < Waits) return true;
    const bool bOut = Car->TryExit();
    P.Contact = bOut ? 0.f : .01f;                  // no room for the door: he tries again, and does not shout again
    UE_LOG(LogPalmPoliceDoor, Display, TEXT("PALM_COPDOOR officer=%d opens the door of %s: %s t=%.2f"), P.GetRosterIndex(), *Car->GetDisplayName(), bOut ? TEXT("out") : TEXT("it does not open"), P.GetWorld()->GetTimeSeconds());
    if (bOut) PalmClips::Mark(TEXT("pulled-out"), 5.f);
    return true;
}

float FPalmPoliceDoor::Pressure(const APalmPed& P, const APalmVehicle& Car)
{
    if (!P.bAtCar || P.CarPlace != 0 || !P.IsAvailable() || !P.IsOfficer() || !P.bChasing
        || Car.IsBoarding() || Car.GetSpeedKmh() > Rolls || P.GetSquaredDistanceTo(&Car) > Ring * Ring)
        return -1.f;
    return FMath::Clamp(P.Contact / Waits, 0.f, 1.f);
}

void FPalmPoliceDoor::Away(APalmPed& P)
{
    P.bAtCar = false;
    P.StopsAt = 115.f;
}
