#include "PalmPoliceCrew.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmClips.h"
#include "PalmGuest.h"
#include "PalmPed.h"
#include "PalmPoliceNear.h"
#include "PalmRoster.h"
#include "PalmSquad.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceCrew(TEXT("palm.PoliceCrew"), 1, TEXT("0: the patrol car stops straight in its lane and the officers come from behind it (as before)"));
TAutoConsoleVariable<int32> CVarPoliceCrewBehind(TEXT("palm.PoliceCrew.Behind"), 1, TEXT("0: a patrol car held up behind the standing truck more than 29 m from him stops straight in its lane (as before). 1: it swings there too, up to 38 m"));

constexpr double Begins = 1900., Askew = 38., Releases = 4500.;
constexpr float Opens = .28f, OnFeet = 1.15f;      // seconds after the hand is on the door

struct FHalt
{
    enum EStage : uint8 { Comes, Swings, Stands };
    TWeakObjectPtr<APalmVehicle> Car;
    EStage Stage = Comes;
    FVector Way = FVector::ForwardVector, From = FVector::ZeroVector;
    double Since = 0., FarSince = -1.;
    bool bStays = false;
};
FHalt Halt;                                         // there is one patrol car

struct FOut
{
    TWeakObjectPtr<APalmVehicle> Car;
    TWeakObjectPtr<APalmPed> Man;
    FPalmGuest Body;
    float Side = -1.f;
    double Since = 0.;
    FVector Stands = FVector::ZeroVector;
    bool bOut = false;                              // he is on his feet; the door stays open
};
TArray<FOut> Outs;

double Side2D(const FVector& Way, const FVector& To) { return To.Y * Way.X - To.X * Way.Y; }

// The truck stands close before it, in its lane.
bool TruckBefore(const APalmVehicle& Car, const FVector& Here, const FVector& Fwd)
{
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || W == &Car || W->IsHidden() || !FPalmPoliceNear::Swat(*W) || FMath::Abs(W->GetSpeedKmh()) > 5.f) continue;
        const FVector To = W->GetActorLocation() - Here;
        if ((To | Fwd) > 0. && (To | Fwd) < 2000. && FMath::Abs(Side2D(Fwd, To)) < 300. && FMath::Abs(To.Z) < 300.) return true;
    }
    return false;
}
}

bool FPalmPoliceCrew::On() { return CVarPoliceCrew.GetValueOnGameThread() != 0; }

int32 FPalmPoliceCrew::Busy()
{
    int32 Many = 0;
    for (const FOut& O : Outs) Many += !O.bOut;
    return Many;
}

bool FPalmPoliceCrew::Brought(const APalmPed& Man)
{
    return Outs.ContainsByPredicate([&Man](const FOut& O) { return O.bOut && O.Man.Get() == &Man; });
}

void FPalmPoliceCrew::Go(APalmVehicle& Car)
{
    if (Halt.Car.Get() == &Car) Halt = FHalt();
}

bool FPalmPoliceCrew::Stays(const APalmVehicle& Car) { return Halt.bStays && Halt.Car.Get() == &Car; }

float FPalmPoliceCrew::Stand(APalmVehicle& Car, const FVector& Him, float Want)
{
    if (!On() || Car.ModelId != TEXT("PoliceCruiser")) { Go(Car); return Want; }
    if (Halt.Car.Get() != &Car) { Halt = FHalt(); Halt.Car = &Car; }
    const double Now = Car.GetWorld()->GetTimeSeconds();
    const FVector Here = Car.GetActorLocation(), Fwd = Car.GetActorForwardVector().GetSafeNormal2D();
    const double Gap = FVector::Dist2D(Here, Him);
    if (Now < Halt.Since) Halt = FHalt();
    Halt.Car = &Car;
    Halt.bStays = false;

    if (Halt.Stage == FHalt::Comes)
    {
        const bool bBehind = Gap >= 2900. && Gap < 3800. && Want < 300.f && CVarPoliceCrewBehind.GetValueOnGameThread() != 0 && TruckBefore(Car, Here, Fwd);
        if ((Gap > 3200. && !bBehind) || ((Him - Here) | Fwd) < 500.) return Want;
        if (Gap > Begins) Want = FMath::Min(Want, float(FMath::Sqrt(1200. * (Gap - 1500.))));
        // Near enough; or not far off and the truck before it has come to a stand.
        const bool bNow = Gap < Begins || (Gap < 2900. && Want < 300.f) || bBehind;
        if (!bNow || FMath::Abs(Car.Speed) < 60.f)
        {
            if (Gap >= Begins - 300.) return Want;
            Halt.bStays = true;
            FPalmPoliceNear::Wish(Car, 0.f);        // it means to stand here: nothing holds it up
            return 0.f;
        }
        Halt.Way = Fwd;
        FPalmPoliceNear::LaneAlong(Here, Fwd, Halt.Way);
        Halt.From = Here;
        Halt.Since = Now;
        Halt.Stage = FHalt::Swings;
        // Not into somebody who drives beside it or comes along there.
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
        {
            const APalmVehicle* const W = Each.Get();
            if (!W || W == &Car || W->IsHidden() || W->Kind == EPalmVehicleKind::Boat || W->Kind == EPalmVehicleKind::Helicopter) continue;
            const FVector To = W->GetActorLocation() - Here;
            const double Ahead = To | Halt.Way, Aside = Side2D(Halt.Way, To), Comes = -(W->Road.Velocity | Halt.Way);
            if (FMath::Abs(To.Z) < 300. && Aside > -560. && Aside < 60. && Ahead > -350. && Ahead < 950. + FMath::Max(0., Comes) * 1.6 && FMath::Abs(Ahead) + FMath::Abs(Aside) > 1.) { Halt.Stage = FHalt::Stands; break; }
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_CREW stops unit=%s at=(%.0f,%.0f) gap=%.0f own=%.0f swings=%d t=%.2f"), *Car.GetName(), Here.X, Here.Y, Gap, Car.Speed, Halt.Stage == FHalt::Swings ? 1 : 0, Now);
    }
    if (Halt.Stage == FHalt::Swings)
    {
        const double Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(Halt.Way.Rotation().Yaw, double(Car.GetActorRotation().Yaw)));
        bool bEnds = Turned >= Askew - 5. || FVector::DistSquared2D(Here, Halt.From) > FMath::Square(700.) || Now - Halt.Since > 4. || Gap < 850.;
        const UBoxComponent* const Hull = Car.Hull;
        const FVector Nose = Here + Fwd * (Hull->GetUnscaledBoxExtent().X + 20.);
        if (!bEnds)
        {
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceCrewSwing), false, &Car);
            FHitResult Hit;
            bEnds = Car.GetWorld()->SweepSingleByChannel(Hit, Nose, Nose + Fwd * 130., Fwd.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector(15., Hull->GetUnscaledBoxExtent().Y, 35.)), Query);
        }
        if (!bEnds)
        {
            Car.Steering = -1.f;                    // to the middle of the road
            FPalmPoliceNear::Wish(Car, 0.f);
            return 320.f;
        }
        Halt.Stage = FHalt::Stands;
        UE_LOG(LogTemp, Display, TEXT("PALM_CREW parked unit=%s at=(%.0f,%.0f) yaw=%.0f gap=%.0f after=%.1f t=%.2f"), *Car.GetName(), Here.X, Here.Y, Turned, Gap, Now - Halt.Since, Now);
    }
    // It stays, wherever he goes, until he is a good way off.
    if (Gap < Releases) Halt.FarSince = -1.;
    else if (Halt.FarSince < 0.) Halt.FarSince = Now;
    if (Halt.FarSince >= 0. && Now - Halt.FarSince > 1.5) { Halt = FHalt(); return Want; }
    Halt.bStays = true;
    Car.Steering = 0.f;
    FPalmPoliceNear::Wish(Car, 0.f);
    return 0.f;
}

bool FPalmPoliceCrew::GetOut(APalmVehicle& Car, APalmPed& Man, float Side)
{
    if (!On() || Car.ModelId != TEXT("PoliceCruiser") || Car.Driver || Car.IsBoarding() || Car.Walker.IsValid() || Car.GetSpeedKmh() > 2.f || !(Side < 0.f ? Car.LeftDoor : Car.RightDoor)) return false;
    for (const FOut& O : Outs) if (O.Man.Get() == &Man) return false;       // he has got out already
    for (const FOut& O : Outs) if (O.Car.Get() == &Car && (O.Side == Side || Man.GetWorld()->GetTimeSeconds() - O.Since < .3)) return false;      // that seat is empty by now; and one body at a time
    FVector Place;
    float Which = 0.f;
    if (!Car.SelectDoor(&Man, Side, Place, Which) || Which != Side) return false;
    FOut New;
    if (!New.Body.Make(Car, *Car.ModelRoot, Car.ModelId, Man, Side < 0.f)) return false;
    New.Body.StandAt(Place, Car.GetActorRotation().Yaw + Side * 80.);
    New.Body.Pose(1.f);
    New.Car = &Car;
    New.Man = &Man;
    New.Side = Side;
    New.Since = Man.GetWorld()->GetTimeSeconds();
    New.Stands = Place;
    if (UPalmSquad* const Squad = UPalmSquad::Of(Man.GetWorld())) Squad->Leave(Man);
    Man.bAsked = true;                              // nobody else needs him meanwhile
    Car.bCrewOut = true;
    Car.PlayCue(TEXT("car_door_open"), .65f);
    PalmCity::Did(TEXT("police gets out"));
    PalmClips::Mark(TEXT("police-out"), 4.f);
    UE_LOG(LogTemp, Display, TEXT("PALM_CREW out man=%d car=%s door=%s at=(%.0f,%.0f) t=%.2f"), Man.GetRosterIndex(), *Car.GetDisplayName(), Side < 0.f ? TEXT("left") : TEXT("right"), Place.X, Place.Y, New.Since);
    Outs.Add(MoveTemp(New));
    return true;
}

void FPalmPoliceCrew::Tick(UWorld& World, double Now)
{
    for (int32 I = Outs.Num() - 1; I >= 0; --I)
    {
        FOut& O = Outs[I];
        APalmVehicle* const Car = O.Car.Get();
        APalmPed* const Man = O.Man.Get();
        const float T = float(Now - O.Since);
        const bool bLost = !Car || Car->GetWorld() != &World || Car->IsHidden() || T < 0.f;
        const bool bTaken = !bLost && (Car->Driver || Car->IsBoarding());
        if (!O.bOut && (bLost || !Man || !Man->IsAvailable() || (bTaken && Car->DoorSide == O.Side)))
        {
            O.Body.Gone();
            if (Man) Man->bAsked = false;
            O.bOut = true;
        }
        if (bLost || (O.bOut && (bTaken || Car->GetSpeedKmh() > 3.f || !Car->bResponding || !On())))
        {
            if (Car)
            {
                if (!bTaken || Car->DoorSide != O.Side) Car->SetDoorOpening(O.Side, 0.f);       // the player sees to the door he gets in by, and to no other
                if (!bTaken && !bLost) Car->PlayCue(TEXT("car_door_close"), .5f);
                Car->bCrewOut = false;
                for (int32 J = 0; J < Outs.Num(); ++J) Car->bCrewOut |= J != I && Outs[J].Car.Get() == Car;
            }
            Outs.RemoveAt(I);
            continue;
        }
        if (O.bOut) continue;
        Car->SetDoorOpening(O.Side, FMath::Min(1.f, T / Opens));
        if (T >= Opens) O.Body.Pose(FMath::Clamp(1.f - (T - Opens) / (OnFeet - Opens), 0.f, 1.f));
        if (T < OnFeet) continue;
        // The man himself, where his likeness stands by now. His beat stays where it was: he goes back to it when all is over.
        O.Body.Gone();
        O.bOut = true;
        const FVector Home = Man->Home, Along = Man->Along;
        const AGulfCharacter* const Hero = Man->Player.Get();
        const FVector Way = Hero ? (Hero->GetLastKnownPosition() - O.Stands).GetSafeNormal2D() : Car->GetActorForwardVector();
        Man->bAsked = false;
        Man->Resettle(O.Stands, Way.IsNearlyZero() ? FVector::ForwardVector : Way);
        Man->Home = Home;
        Man->Along = Along;
        Man->ConsumeMovementInputVector();
        Man->SetActorRotation(FRotator(0., Car->GetActorRotation().Yaw + O.Side * 80., 0.));      // as he came out
        Man->Goal = O.Stands;
        Man->Phase = .3f;
        Man->ThinkTimer = .02f;
        if (UPalmSquad* const Squad = UPalmSquad::Of(&World)) Squad->Arrives(*Man, 3. + (O.Side > 0.f ? 1. : 0.));
    }
}
