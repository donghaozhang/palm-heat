#include "PalmPoliceCrew.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmCityState.h"
#include "PalmClips.h"
#include "PalmDrivers.h"
#include "PalmGuest.h"
#include "PalmMapBeachTraffic.h"
#include "PalmPed.h"
#include "PalmPoliceDoor.h"
#include "PalmPoliceFire.h"
#include "PalmPoliceNear.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmSquad.h"
#include "PalmVehicle.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceCrew(TEXT("palm.PoliceCrew"), 1, TEXT("0: the patrol car stops straight in its lane and the officers come from behind it (as before)"));
TAutoConsoleVariable<int32> CVarPoliceCrewBehind(TEXT("palm.PoliceCrew.Behind"), 1, TEXT("0: a patrol car held up behind the standing truck more than 29 m from him stops straight in its lane (as before). 1: it swings there too, up to 38 m"));

TAutoConsoleVariable<int32> CVarPoliceCrewBack(TEXT("palm.PoliceCrew.Back"), 1, TEXT("0: when he drives off a police car goes after him and leaves the officers who got out of it in the street (as before). 1: they run back to its doors and get in first"));

TAutoConsoleVariable<int32> CVarPoliceCutoff(TEXT("palm.Police.Cutoff"), 1, TEXT("0: when he runs, the patrol car waits until he is 45 m away and then follows, empty (as before). 1: one of the two stays at the wheel, goes past him and slews to a stand across the street before him"));

constexpr double Begins = 1900., Askew = 38., Releases = 4500.;
constexpr double PassTop = 2200., PassSlews = 1150.;                            // cm/s past him, and when the hand brake goes on
constexpr double SlewLong = 720., SlewLasts = 1.4, SlewHand = 45.;             // so far it slides then and so long, and the hand brake is off again when it has turned so many degrees: it comes to rest at seventy
constexpr double PassLeast = 1000., PassLead = 1.95;                           // it comes to rest so far before him, and so many seconds of his running farther: as many as the two need to get out
constexpr double SlewWaits = 1.7, SlewFar = 2600.;                            // somebody is on either side: so long it rolls on before him until that one is by, and no farther from him than this
constexpr double PassWide = -240.;                                            // and no farther to the left of the middle of its lane than this when it goes past the truck: beyond that the others come
constexpr double SlewWide = 440.;                                             // so far to the right of the middle of its lane its nose comes if it swings to that side: the kerb has to be farther
constexpr float PassMotor = 900.f, PassBrake = 1300.f, PassGrip = 950.f;      // as the cars have that chase him while he drives
constexpr float Opens = .28f, OnFeet = 1.15f;      // seconds after the hand is on the door

struct FHalt
{
    enum EStage : uint8 { Comes, Swings, Stands, Passes };
    TWeakObjectPtr<APalmVehicle> Car;
    EStage Stage = Comes;
    FVector Way = FVector::ForwardVector, From = FVector::ZeroVector;
    double Since = 0., FarSince = -1.;
    bool bStays = false;
    // Past him.
    double RunsSince = -1., RunsAt = 0., Line = 0.;     // he runs since then, and did the last time then; Line: where it drives, to the right of its lane's middle
    double RollsSince = -1.;                            // slow enough to swing since then
    float Turns = -1.f;                                 // its nose to the middle of the road; 1: to the kerb
    bool bBrakes = false, bCut = false, bTuned = false, bHand = false;
    float MotorWas = 0.f, TopWas = 0.f, BrakeWas = 0.f, GripWas = 0.f;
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
    enum EBack : uint8 { Stays, Runs, Turns, Sits, Left };
    EBack Back = Stays;                             // and then he goes back to it, or it goes without him
    double BackAt = 0., TurnsAt = 0.;
    double FarSince = -1.;                          // he left on foot and is a good way off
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

// The truck, if it is beside it or before it on the same side of the road.
const APalmVehicle* TruckBy(const APalmVehicle& Car, const FVector& Here, const FVector& Way)
{
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
    {
        const APalmVehicle* const W = Each.Get();
        if (!W || W == &Car || W->IsHidden() || !FPalmPoliceNear::Swat(*W)) continue;
        const FVector To = W->GetActorLocation() - Here;
        if ((To | Way) > -750. && (To | Way) < 3000. && FMath::Abs(Side2D(Way, To)) < 700. && FMath::Abs(To.Z) < 300.) return W;
    }
    return nullptr;
}

// As far as they know he runs along the street, this way: so far ahead of the car, and so far to its right.
bool RunsAlong(const APalmVehicle& Car, const FPalmBelief& B, const FVector& Way, double& Ahead, double& Aside)
{
    const FVector To = B.At - Car.GetActorLocation();
    Ahead = To | Way;
    Aside = Side2D(Way, To);
    const double Pace = B.Goes.Size2D();
    return (B.How == FPalmBelief::EHow::Sees || B.How == FPalmBelief::EHow::Reckons) && !B.bDrives && Pace > 250. && (B.Goes | Way) > Pace * .8 && FMath::Abs(Aside) < 1600. && FMath::Abs(To.Z) < 400.;
}

// Nobody is just getting out of it, and the one at the wheel has not.
bool Manned(const APalmVehicle& Car)
{
    return !Outs.ContainsByPredicate([&Car](const FOut& O) { return O.Car.Get() == &Car && (!O.bOut || O.Side < 0.f); });
}
}

bool FPalmPoliceCrew::On() { return CVarPoliceCrew.GetValueOnGameThread() != 0; }
bool FPalmPoliceCrew::CutsOff() { return CVarPoliceCutoff.GetValueOnGameThread() != 0 && FPalmBelief::On(); }

void FPalmPoliceCrew::Tune(APalmVehicle& Car)
{
    if (Halt.bTuned) return;
    Halt.bTuned = true;
    Halt.MotorWas = Car.BaseMotorAcceleration; Halt.TopWas = Car.Road.TopSpeed; Halt.BrakeWas = Car.Road.BrakeDeceleration; Halt.GripWas = Car.BaseTyreGrip;
    Car.BaseMotorAcceleration = FMath::Max(Halt.MotorWas, PassMotor);
    Car.Road.MotorAcceleration = Car.BaseMotorAcceleration * Car.GetPowerFactor();
    Car.Road.TopSpeed = FMath::Max(Halt.TopWas, float(PassTop) * 1.2f);
    Car.Road.BrakeDeceleration = FMath::Max(Halt.BrakeWas, PassBrake);
    Car.BaseTyreGrip = FMath::Max(Halt.GripWas, PassGrip);
    Car.Road.TyreGrip = Car.BaseTyreGrip * (1.f - .38f * Car.GetWheelDamage());
}

void FPalmPoliceCrew::Ease()
{
    if (APalmVehicle* const Car = Halt.bHand ? Halt.Car.Get() : nullptr) Car->bBrake = false;
    Halt.bHand = false;
    if (APalmVehicle* const Car = Halt.bTuned ? Halt.Car.Get() : nullptr)
    {
        Car->BaseMotorAcceleration = Halt.MotorWas;
        Car->Road.MotorAcceleration = Halt.MotorWas * Car->GetPowerFactor();
        Car->Road.TopSpeed = Halt.TopWas;
        Car->Road.BrakeDeceleration = Halt.BrakeWas;
        Car->BaseTyreGrip = Halt.GripWas;
        Car->Road.TyreGrip = Halt.GripWas * (1.f - .38f * Car->GetWheelDamage());
    }
    Halt.bTuned = false;
}

void FPalmPoliceCrew::Forget()
{
    Ease();
    Halt = FHalt();
}

int32 FPalmPoliceCrew::Busy()
{
    int32 Many = 0;
    for (const FOut& O : Outs) Many += !O.bOut;
    return Many;
}

int32 FPalmPoliceCrew::Left(const APalmVehicle& Car)
{
    int32 Many = 0;
    for (const FOut& O : Outs) Many += O.Car.Get() == &Car;
    return Many;
}

bool FPalmPoliceCrew::Brought(const APalmPed& Man)
{
    return Outs.ContainsByPredicate([&Man](const FOut& O) { return O.bOut && O.Man.Get() == &Man; });
}

bool FPalmPoliceCrew::Waits(APalmVehicle& Car)
{
    if (!Car.bCrewOut || !On() || CVarPoliceCrewBack.GetValueOnGameThread() == 0) return false;
    const APlayerController* const PC = Car.GetWorld()->GetFirstPlayerController();
    const APalmVehicle* const His = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    // As long as he only sits there they stay where they are, and so does it.
    bool bGoes = His && (His->GetSpeedKmh() > 12.f || FVector::DistSquared2D(His->GetActorLocation(), Car.GetActorLocation()) > FMath::Square(4500.));
    // On foot and a good way off, as far as they know: it drives after him, and they go on without it. That is what the patrol car does.
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    FVector Where = Car.GetActorLocation();
    if (FPalmBelief::On())
    {
        const FPalmBelief& B = FPalmBelief::Of(*Car.GetWorld());
        bGoes = His && B.bDrives && (B.Goes.Size2D() > 333. || FVector::DistSquared2D(B.At, Car.GetActorLocation()) > FMath::Square(4500.));
        if (Him && !B.bDrives) Where = B.At;
    }
    else if (Him && !His) FPalmPoliceNear::Knows(*Him, Where);
    const bool bFar = FVector::DistSquared2D(Where, Car.GetActorLocation()) > FMath::Square(Releases);
    const double Now = Car.GetWorld()->GetTimeSeconds();
    bool bWaits = false;
    for (FOut& O : Outs)
    {
        if (O.Car.Get() != &Car) continue;
        if (!bFar || O.FarSince > Now) O.FarSince = -1.;
        else if (O.FarSince < 0.) O.FarSince = Now;
        if (O.bOut && O.Back == FOut::Stays && O.FarSince >= 0. && Now - O.FarSince > 1.5)
        {
            O.Back = FOut::Left; O.BackAt = Now;
            UE_LOG(LogTemp, Display, TEXT("PALM_CREW follows car=%s far=%.0f t=%.2f"), *Car.GetName(), FVector::Dist2D(Where, Car.GetActorLocation()), Now);
        }
        if (O.bOut && O.Back == FOut::Stays && bGoes)
        {
            APalmPed* const Man = O.Man.Get();
            const double Off = Man ? FVector::Dist2D(Man->GetActorLocation(), Car.GetActorLocation()) : 0.;
            O.Back = Man && Man->IsAvailable() && !Man->IsHidden() && Off < 1500. ? FOut::Runs : FOut::Left;
            O.BackAt = Now;
            if (O.Back == FOut::Runs)
            {
                if (UPalmSquad* const Squad = UPalmSquad::Of(Car.GetWorld())) Squad->Leave(*Man);
                FPalmPoliceFire::Away(*Man);
                FPalmPoliceDoor::Away(*Man);
                Man->bChasing = false;
                Man->bAsked = true;
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_CREW calls man=%d car=%s back=%d off=%.0f t=%.2f"), Man ? Man->GetRosterIndex() : -1, *Car.GetName(), O.Back == FOut::Runs ? 1 : 0, Off, Now);
        }
        bWaits |= O.Back != FOut::Left;
    }
    return bWaits;
}

void FPalmPoliceCrew::Go(APalmVehicle& Car)
{
    if (Halt.Car.Get() == &Car) Forget();
}

bool FPalmPoliceCrew::Stays(const APalmVehicle& Car) { return Halt.bStays && Halt.Car.Get() == &Car; }

bool FPalmPoliceCrew::Passes(const APalmVehicle& Car, double* Line)
{
    if (Halt.Stage != FHalt::Passes || Halt.Car.Get() != &Car) return false;
    if (Line) *Line = Halt.Line;
    return true;
}

const APalmVehicle* FPalmPoliceCrew::Passer() { return Halt.Stage == FHalt::Passes ? Halt.Car.Get() : nullptr; }

bool FPalmPoliceCrew::Slews(const APalmVehicle& Car) { return Halt.bCut && (Halt.Stage == FHalt::Swings || Halt.Stage == FHalt::Stands) && Halt.Car.Get() == &Car; }

bool FPalmPoliceCrew::Cuts(const APalmVehicle& Car) { return Halt.bCut && Halt.Stage == FHalt::Stands && Halt.Car.Get() == &Car; }

bool FPalmPoliceCrew::AtWheel(const APalmVehicle& Car)
{
    if (!On() || !CutsOff() || Halt.Car.Get() != &Car || Halt.bCut) return false;
    const FPalmBelief& B = FPalmBelief::Of(*Car.GetWorld());
    // He does not run, or is behind it, where it could not follow him.
    if (B.How == FPalmBelief::EHow::Nobody || B.bDrives || B.Stands > 15. || (!B.Lost() && ((B.At - Car.GetActorLocation()) | Halt.Way) < -600.)) return false;
    // Nor while the other one lies in the street.
    return !Outs.ContainsByPredicate([&Car](const FOut& O) { return O.Car.Get() == &Car && O.bOut && O.Side > 0.f && O.Man.IsValid() && !O.Man->IsAvailable(); });
}

float FPalmPoliceCrew::Stand(APalmVehicle& Car, const FVector& Him, float Want)
{
    if (!On() || Car.ModelId != TEXT("PoliceCruiser")) { Go(Car); return Want; }
    if (Halt.Car.Get() != &Car) { Forget(); Halt.Car = &Car; }
    const double Now = Car.GetWorld()->GetTimeSeconds();
    const FVector Here = Car.GetActorLocation(), Fwd = Car.GetActorForwardVector().GetSafeNormal2D();
    const double Gap = FVector::Dist2D(Here, Him);
    if (Now < Halt.Since) Forget();
    Halt.Car = &Car;
    Halt.bStays = false;
    if (Halt.bHand) Car.bBrake = Halt.bHand = false;
    // Not into somebody who drives beside it or comes along there, or is parked there.
    const auto Free = [&Car, &Here](const FVector& Way, double Room, float Turns)
    {
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(Car.GetWorld()))
        {
            const APalmVehicle* const W = Each.Get();
            if (!W || W == &Car || W->IsHidden() || W->Kind == EPalmVehicleKind::Boat || W->Kind == EPalmVehicleKind::Helicopter) continue;
            const FVector To = W->GetActorLocation() - Here;
            const double Ahead = To | Way, Aside = Side2D(Way, To) * Turns, Comes = -(W->Road.Velocity | Way);
            if (FMath::Abs(To.Z) < 300. && Aside > -60. && Aside < 560. && Ahead > -350. && Ahead < Room + FMath::Max(0., Comes) * 1.6 && FMath::Abs(Ahead) + FMath::Abs(Aside) > 1.) return false;
        }
        return true;
    };
    const auto Swings = [&Here, &Free, Now](const FVector& Way, double Room, float Turns)
    {
        Halt.Way = Way;
        Halt.From = Here;
        Halt.Since = Now;
        Halt.Turns = Turns;
        Halt.Stage = Free(Way, Room, Turns) ? FHalt::Swings : FHalt::Stands;
    };

    if (CutsOff() && (Halt.Stage == FHalt::Comes || Halt.Stage == FHalt::Stands))
    {
        const FPalmBelief& B = FPalmBelief::Of(*Car.GetWorld());
        FVector Way = Halt.Way;
        double Ahead = 0., Aside = 0.;
        // As far as it has to go past him the street should go on; and from the place where it stood askew it knows which way that is.
        const bool bRuns = Manned(Car) && (Halt.Stage == FHalt::Stands || FPalmPoliceNear::LaneAlong(Here, Fwd, Way)) && RunsAlong(Car, B, Way, Ahead, Aside) && Ahead > -200. && Ahead < 7000.
            && FPalmPoliceNear::LaneLeft(Here, Way) > Ahead + 4500.;
        if (!bRuns) Halt.RunsSince = -1.;
        else if (Halt.RunsSince < 0.) Halt.RunsSince = Now;
        if (bRuns && Now - Halt.RunsSince > .35)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_CUTOFF goes unit=%s at=(%.0f,%.0f) behind=%.0f aside=%.0f his=%.0f stood=%d t=%.2f"), *Car.GetName(), Here.X, Here.Y, Ahead, Aside, B.Goes.Size2D(), Halt.Stage == FHalt::Stands ? 1 : 0, Now);
            Halt.Stage = FHalt::Passes;
            Halt.Way = Way;
            Halt.Since = Halt.RunsAt = Now;
            Halt.Line = 0.;
            Halt.RollsSince = -1.;
            Halt.bBrakes = Halt.bCut = false;
            Tune(Car);
        }
    }
    if (Halt.Stage == FHalt::Passes)
    {
        const FPalmBelief& B = FPalmBelief::Of(*Car.GetWorld());
        FPalmPoliceNear::LaneAlong(Here, Fwd, Halt.Way);
        double Ahead = 0., Aside = 0.;
        if (RunsAlong(Car, B, Halt.Way, Ahead, Aside)) Halt.RunsAt = Now;
        const FVector Half = Car.Hull->GetUnscaledBoxExtent();
        const double Speed = FMath::Max(0., double(Car.Speed)), Slows = Car.Road.BrakeDeceleration * .75, His = FMath::Max(0., B.Goes | Halt.Way);
        const double Over = FMath::Max(Speed - PassSlews, 0.);
        const double Then = -Ahead + Over * (Speed + PassSlews) / (2. * Slows) - His * (Over / Slows + SlewLasts) + SlewLong;        // so far before him it will be when it has come to rest
        double Mine = 0.;
        const double Left = FPalmPoliceNear::LaneLeft(Here, Halt.Way, &Mine);
        const bool bOver = Now - Halt.RunsAt > (Ahead > 2600. ? .8 : 1.8);      // near him it does not stop for a step or two that he walks: past him, and he is cut off all the same
        if (!Halt.bBrakes)
        {
            Halt.bBrakes = Then > PassLeast + PassLead * His || (Ahead < -600. && Left < Speed * Speed / (2. * Slows) + 900.) || (bOver && Ahead < 600.);
            if (!Halt.bBrakes && (bOver || Left < 0. || Now - Halt.Since > 14. || !CutsOff()))
            {
                // He stands, has turned off or is out of sight before it has caught up with him.
                UE_LOG(LogTemp, Display, TEXT("PALM_CUTOFF gives up unit=%s at=(%.0f,%.0f) behind=%.0f after=%.1f t=%.2f"), *Car.GetName(), Here.X, Here.Y, Ahead, Now - Halt.Since, Now);
                Forget();
                Halt.Car = &Car;
                return FMath::Min(Want, float(FMath::Max(Speed - 300., 0.)));
            }
        }
        if (Halt.bBrakes)
        {
            Want = FMath::Min(Want, float(PassSlews));
            if (Speed < PassSlews + 60. && Halt.RollsSince < 0.) Halt.RollsSince = Now;
            // Its nose to the side where he runs, right before him. To the kerb only where that is far enough and nobody is parked, and never while he is beside it.
            const bool bKerb = Halt.RollsSince >= 0. && -Ahead > 500. && PalmBeachTraffic::KerbRoom(Here, Halt.Way) - Mine > SlewWide && Free(Halt.Way, 1250., 1.f);
            const bool bMiddle = Halt.RollsSince >= 0. && Free(Halt.Way, 1250., -1.f);
            const bool bRolls = !bKerb && !bMiddle && Now - Halt.RollsSince < SlewWaits && !bOver && -Ahead < SlewFar && Left > SlewLong + 600.;
            if (Speed < PassSlews + 60. && !bRolls)
            {
                Swings(FVector(Halt.Way), 1250., bKerb && (Aside > 150. || !bMiddle) ? 1.f : -1.f);
                Halt.bCut = true;
                if (UAudioComponent* const Voice = Halt.Stage == FHalt::Swings ? UPalmSound::Loop(Car.Hull, TEXT("tire_skid_loop")) : nullptr)
                {
                    Voice->bAutoDestroy = true;
                    Voice->SetVolumeMultiplier(.8f);
                    Voice->Play();
                    Voice->FadeOut(float(SlewLasts) + .2f, 0.f);
                }
                UE_LOG(LogTemp, Display, TEXT("PALM_CUTOFF slews unit=%s at=(%.0f,%.0f) before=%.0f own=%.0f swings=%d rolled=%.1f after=%.1f t=%.2f"), *Car.GetName(), Here.X, Here.Y, -Ahead, Speed, Halt.Stage != FHalt::Swings ? 0 : Halt.Turns > 0.f ? 2 : 1, Now - Halt.RollsSince,
                    Now - Halt.RunsSince, Now);
            }
        }
        if (Halt.Stage == FHalt::Passes)
        {
            // He runs in the road: past him on the side where there is more room; and never over him.
            const double HisLine = Mine + Aside;
            Halt.Line = FMath::Abs(HisLine) >= 330. || Ahead < -300. ? 0. : HisLine > -190. ? HisLine - 330. : HisLine + 330.;
            // The truck keeps to the kerb for it: past its side, then. In the middle of the lane it came up behind it, and unless nobody came the other way just then it stayed there until he was gone.
            if (const APalmVehicle* const Truck = TruckBy(Car, Here, Halt.Way))
            {
                const double Its = Mine + Side2D(Halt.Way, Truck->GetActorLocation() - Here) - Half.Y - Truck->Hull->GetUnscaledBoxExtent().Y - 75.;
                if (Its > PassWide) Halt.Line = FMath::Min(Halt.Line, Its);
            }
            const double Room = Ahead - Half.X - 60.;
            const double Lets = Ahead > -Half.X && FMath::Abs(Aside) < Half.Y + 110. ? FMath::Sqrt(His * His + 2. * Slows * FMath::Max(0., Room - 400.)) : PassTop;
            // How fast it would go, and which car keeps it from that, ClipPathClear has noted already: if that one stands, Round goes past it. A wish noted here once more made it forget that car, and it stood
            // behind it until he was gone. There is nothing to go round when it is he who is right before it, or while somebody is just getting out of it.
            const bool bWaits = !Manned(Car);
            if (bWaits || Lets < 320.) FPalmPoliceNear::Wish(Car, 0.f);
            return bWaits ? 0.f : FMath::Min(Want, float(Lets));
        }
    }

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
        if (CutsOff() && Car.Speed > 900.f) return 0.f;          // it was on its way past him: not at that pace
        FVector Way = Fwd;
        FPalmPoliceNear::LaneAlong(Here, Fwd, Way);
        Swings(Way, 950., -1.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_CREW stops unit=%s at=(%.0f,%.0f) gap=%.0f own=%.0f swings=%d t=%.2f"), *Car.GetName(), Here.X, Here.Y, Gap, Car.Speed, Halt.Stage == FHalt::Swings ? 1 : 0, Now);
    }
    if (Halt.Stage == FHalt::Swings)
    {
        const double Turned = FMath::Abs(FMath::FindDeltaAngleDegrees(Halt.Way.Rotation().Yaw, double(Car.GetActorRotation().Yaw)));
        if (Halt.bCut)
        {
            // Hand brake and full lock, until the tail has come round far enough to go on by itself; then the wheels straight and the foot down.
            const double Slides = Car.Road.Velocity.Size2D();
            if (Slides > 45. && Now - Halt.Since < 3.)
            {
                Car.bBrake = Halt.bHand = Turned < SlewHand && Slides > 250.;
                Car.Steering = Halt.bHand ? Halt.Turns : 0.f;
                FPalmPoliceNear::Wish(Car, 0.f);
                return Halt.bHand ? FMath::Max(Car.Speed, 1.f) : 0.f;
            }
            Halt.Stage = FHalt::Stands;
            UE_LOG(LogTemp, Display, TEXT("PALM_CUTOFF across unit=%s at=(%.0f,%.0f) yaw=%.0f before=%.0f slid=%.0f after=%.1f t=%.2f"), *Car.GetName(), Here.X, Here.Y, Turned, (Here - Him) | Halt.Way,
                FVector::Dist2D(Here, Halt.From), Now - Halt.Since, Now);
        }
        bool bEnds = Halt.bCut || Turned >= Askew - 5. || FVector::DistSquared2D(Here, Halt.From) > FMath::Square(700.) || Now - Halt.Since > 4. || Gap < 850.;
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
        if (!Halt.bCut) UE_LOG(LogTemp, Display, TEXT("PALM_CREW parked unit=%s at=(%.0f,%.0f) yaw=%.0f gap=%.0f after=%.1f t=%.2f"), *Car.GetName(), Here.X, Here.Y, Turned, Gap, Now - Halt.Since, Now);
    }
    // It stays, wherever he goes, until he is a good way off.
    if (Gap < Releases) Halt.FarSince = -1.;
    else if (Halt.FarSince < 0.) Halt.FarSince = Now;
    if (Halt.FarSince >= 0. && Now - Halt.FarSince > 1.5) { Forget(); return Want; }
    if (Halt.bTuned && FMath::Abs(Car.Speed) < 30.f) Ease();
    Halt.bStays = true;
    Car.Steering = 0.f;
    FPalmPoliceNear::Wish(Car, 0.f);
    return 0.f;
}

bool FPalmPoliceCrew::GetOut(APalmVehicle& Car, APalmPed& Man, float Side)
{
    if ((Halt.Stage == FHalt::Swings || (Halt.Stage == FHalt::Passes && FPalmPoliceNear::GoesRound(Car))) && Halt.Car.Get() == &Car) return false;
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
    // Whoever takes it, or is called off with it, drives it as it was built.
    if (const APalmVehicle* const Tuned = Halt.bTuned ? Halt.Car.Get() : nullptr; Tuned && (Tuned->Driver || Tuned->IsBoarding() || Tuned->IsHidden() || !Tuned->bResponding)) Forget();
    // Back to the door, round the car if it is between them, and in as he came out. False: that is over, and he sits in it if his stage says so.
    const auto GoesBack = [&World, Now](FOut& O, APalmVehicle& Car)
    {
        APalmPed* const Man = O.Man.Get();
        const double T = Now - O.BackAt;
        if (O.Back == FOut::Sits)
        {
            O.Body.Pose(FMath::Clamp(float(T) / .7f, 0.f, 1.f));
            if (T > .7) Car.SetDoorOpening(O.Side, FMath::Max(0.f, 1.f - float(T - .7) / .25f));
            return T < .95;
        }
        const APlayerController* const PC = World.GetFirstPlayerController();
        if (!Man || !Man->IsAvailable() || T < 0. || T > 4.5 || !PC || !Cast<APalmVehicle>(PC->GetPawn())) return false;
        if (O.Back == FOut::Runs)
        {
            const FTransform Frame(Car.GetActorRotation(), Car.GetActorLocation());
            const FVector Is = Frame.InverseTransformPosition(Man->GetActorLocation()), Half = Car.Hull->GetUnscaledBoxExtent();
            const bool bRound = Is.Y * O.Side < Half.Y * .8;
            const double End = Is.X < 0. ? -1. : 1., Edge = FMath::Abs(Is.X) < Half.X + 40. ? -1. : 1.;       // first past the end of it on his side, then over to the other; anybody who walks stops 60 cm short
            const FVector To = bRound ? Frame.TransformPosition(FVector(End * (Half.X + 130.), Edge * O.Side * (Half.Y + 90.), Is.Z)) : O.Stands;
            if (UPalmDrivers::Lead(*Man, To, 480.f, bRound ? 50. : 75.) && !bRound) { O.Back = FOut::Turns; O.TurnsAt = Now; }
            return true;
        }
        Man->SetActorRotation(FRotator(0., FMath::FixedTurn(Man->GetActorRotation().Yaw, Car.GetActorRotation().Yaw - O.Side * 68., 500. * World.GetDeltaSeconds()), 0.));
        if (Now - O.TurnsAt < .22) return true;
        UPalmDrivers* const Drivers = UPalmDrivers::Of(&World);
        if (!Drivers || !O.Body.Make(Car, *Car.ModelRoot, Car.ModelId, *Man, O.Side < 0.f)) return false;
        O.Body.Pose(0.f);
        Drivers->Seated(*Man);              // he is on his beat again once nobody looks there
        O.Back = FOut::Sits;
        O.BackAt = Now;
        return true;
    };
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
        const bool bGoesBack = O.bOut && (O.Back == FOut::Runs || O.Back == FOut::Turns || O.Back == FOut::Sits);
        bool bOver = bLost || (O.bOut && (bTaken || Car->GetSpeedKmh() > 3.f || !Car->bResponding || !On()));
        if (bGoesBack && !bOver && !GoesBack(O, *Car))
        {
            bOver = true;
            UE_LOG(LogTemp, Display, TEXT("PALM_CREW back man=%d car=%s door=%s sits=%d t=%.2f"), Man ? Man->GetRosterIndex() : -1, *Car->GetName(), O.Side < 0.f ? TEXT("left") : TEXT("right"), O.Back == FOut::Sits ? 1 : 0, Now);
        }
        if (bOver && bGoesBack)
        {
            O.Body.Gone();
            if (Man && O.Back != FOut::Sits) UPalmDrivers::Keep(*Man, false);
        }
        if (bOver)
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
