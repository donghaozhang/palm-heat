#include "PalmCabs.h"
#include "PalmDrivers.h"
#include "PalmPed.h"
#include "PalmPortSeams.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmCabs, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarCabs(TEXT("palm.Cabs"), 1, TEXT("1: now and then a cab of the traffic pulls in at the kerb and lets somebody out. 0: none does, as before."));

TAutoConsoleVariable<int32> CVarCabsHail(TEXT("palm.Cabs.Hail"), 1,
    TEXT("1: every other time somebody on the pavement waves for the cab, gets in, and rides off. 2: whenever somebody stands there, also with palm.Cabs.Now. 0: cabs only let people out, as before."));

FAutoConsoleCommandWithWorld CmdCabsNow(TEXT("palm.Cabs.Now"), TEXT("The next cab before the camera that has room at the kerb lets somebody out there."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World) { if (UPalmCabs* const Cabs = UPalmCabs::Of(World)) Cabs->Now(); }));

constexpr float Opens = .35f, OnFeet = 1.35f, Shuts = 2.1f;      // seconds after it stands
}

void UPalmCabs::Deinitialize()
{
    Cab = nullptr;
    Who = nullptr;
    Super::Deinitialize();
}

void UPalmCabs::Now()
{
    AskedUntil = GetWorld()->GetTimeSeconds() + 60.;
    if (Stage == EStage::None) Next = 0.;
}

void UPalmCabs::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const double Time = GetWorld()->GetTimeSeconds();
    if (Stage == EStage::None)
    {
        const bool bAsked = Time < AskedUntil;
        if (Time < Next || (CVarCabs.GetValueOnGameThread() == 0 && !bAsked)) return;
        if (Next <= 0. && !bAsked) { Next = Time + 20.; return; }
        Next = Time + (bAsked ? .3 : 1.5);
        const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
        if (!PC || !PC->PlayerCameraManager) return;
        if (Choose(PC->PlayerCameraManager->GetCameraLocation(), PC->PlayerCameraManager->GetCameraRotation().Vector(), bAsked)) AskedUntil = -1.;
        return;
    }

    APalmVehicle* const Car = Cab.Get();
    if (!Car || Car->IsHidden()) return Finish(TEXT("the cab is gone"));
    const UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld());
    if (!Drivers) return Finish(TEXT("nobody drives"));
    const bool bTaken = Car->Driver || Car->IsBoarding(), bStands = FMath::Abs(Car->GetSpeedKmh()) < 3.f;
    const float LeftBy = Drivers->LeftBy(*Car);
    const bool bLost = bTaken || (Car->bDeserted && LeftBy != 0.f);
    if (!bTaken) TakenAt = Time;
    if (bKept)          // still in the street: they let it go
    {
        const APalmPed* const Ped = Who.Get();
        if (!Ped || !UPalmDrivers::IsCalm(*Ped)) return Finish(TEXT("they have other cares"));
        if (bLost || !Car->IsInTraffic() || Time < Car->HurryUntil) return Finish(TEXT("something came between"));
        if (Stage == EStage::PullsIn && Time > Car->CurbUntil) return Finish(TEXT("it did not get there"));
        Board(*Car, Time);
        if (bKept || Stage != EStage::GetsIn) return;
    }
    if (bLost || !Car->IsInTraffic() || Time < Car->HurryUntil)
    {
        if (bOut)
        {
            if (bTaken || !bFlees) return Finish(TEXT("something came between"));
        }
        else if (!bFlees || !bStands || bTaken)
        {
            if (bTaken && LeftBy == 0.f && Time < TakenAt + .15) return;        // the driver first: they may need the same door
            if (bStands && (Stage == EStage::LetsOut || (bLost && Time >= LookAt && LetOut(*Car))))
            {
                bFlees = true;
                if (!bTaken && LeftBy <= 0.f) return;
                StepOut(*Car);          // no time to lose at a door that somebody else needs, too
                return Finish(TEXT("they run"));
            }
            if (Stage != EStage::Rides) return Ride(*Car, TEXT("something came between"));
        }
    }
    const float T = float(Time - Since);
    if (Stage == EStage::Rides)
    {
        if (!Guest.IsThere()) return Finish(TEXT("nobody sits there"));
        if (Car->Driver || (Car->IsBoarding() && Car->GetBoardingProgress() >= Car->ApproachFraction)) return Finish(TEXT("he has the car"));
        if (Time < LookAt) return;
        LookAt = Time + .25;
        if (!Drivers->IsSeen(*Car)) return Finish(TEXT("nobody looks"));
        // They still want to get out somewhere.
        if (bHailed || T < 4.f || Time < Car->HurryUntil || (CVarCabs.GetValueOnGameThread() == 0 && Time >= AskedUntil) || !FPalmTrafficPort::Curb(*Car, 2600.)) return;
        AskedUntil = -1.;
        Stage = EStage::PullsIn;
        Since = FreeAt = Time;
        UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS pulls in again to=(%.0f,%.0f) t=%.1f"), Car->CurbAt.X, Car->CurbAt.Y, Time);
        return;
    }
    if (Stage == EStage::PullsIn)
    {
        const FVector To = Car->CurbAt - Car->GetActorLocation();
        if (Time > Car->CurbUntil) return Ride(*Car, TEXT("it did not get there"));
        if (FMath::Abs(Car->GetSpeedKmh()) > .8f || FMath::Abs(FVector::DotProduct(To, Car->GetActorForwardVector())) > 220.) { FreeAt = Time; return; }
        if (Time >= FreeAt + .4 && !LetOut(*Car)) Ride(*Car, TEXT("no room for the door"));
        return;
    }
    if (Stage == EStage::GetsIn)
    {
        Car->SetDoorOpening(1.f, T < OnFeet ? 1.f : FMath::Max(0.f, 1.f - (T - OnFeet) / (Shuts - OnFeet)));
        Guest.Pose(FMath::Clamp((T - Opens) / (OnFeet - Opens), 0.f, 1.f));
        if (T < Shuts) return;
        Car->SetDoorOpening(1.f, 0.f);
        Car->PlayCue(TEXT("car_door_close"), .6f);
        Stage = EStage::Waits;
        Since = FreeAt = Time;
        return;
    }
    if (Stage == EStage::LetsOut)
    {
        Car->SetDoorOpening(1.f, T < Opens ? T / Opens : T < OnFeet ? 1.f : FMath::Max(0.f, 1.f - (T - OnFeet) / (Shuts - OnFeet)));
        if (T >= Opens && Guest.IsThere()) Guest.Pose(1.f - (T - Opens) / (OnFeet - Opens));
        if (T >= OnFeet && !bOut) StepOut(*Car);
        if (T < Shuts) return;
        Car->SetDoorOpening(1.f, 0.f);
        Car->PlayCue(TEXT("car_door_close"), .6f);
        if (bFlees) return Finish(TEXT("they run"));
        Stage = EStage::Waits;
        Since = FreeAt = Time;
        return;
    }
    // Before it pulls out it lets by whoever comes from behind.
    const FVector Ahead = Car->GetActorForwardVector(), Right = Car->GetActorRightVector();
    bool bComes = false;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Other = Each.Get();
        if (!Other || Other == Car || Other->IsHidden() || Other->Kind == EPalmVehicleKind::Helicopter) continue;
        const FVector To = Other->GetActorLocation() - Car->GetActorLocation();
        const double On = FVector::DotProduct(To, Ahead), Off = FVector::DotProduct(To, Right), Goes = FVector::DotProduct(Other->Road.Velocity, Ahead);
        if (Off > -120. || Off < -Car->CurbAside - 150. || On > 700. || On < -700. - FMath::Max(0., Goes) * 2.5) continue;
        bComes |= On > -700. || Goes > 100.;
    }
    if (bComes) FreeAt = Time;
    if ((T < 1.2f || Time < FreeAt + .3) && T < 12.f) return;
    if (bHailed) return Ride(*Car, TEXT("with a passenger"));
    Finish(TEXT("done"));
}

// Somebody on the pavement where the cab is to stand, with nothing in the way there.
APalmPed* UPalmCabs::Waiting(const APalmVehicle& Car) const
{
    const FVector Ahead = Car.GetActorForwardVector(), Right = Car.GetActorRightVector();
    APalmPed* Best = nullptr;
    double Least = 1100.;
    for (const TWeakObjectPtr<ACharacter>& One : UPalmRoster::People(GetWorld()))
    {
        APalmPed* const Ped = Cast<APalmPed>(One.Get());
        if (!Ped || Ped->GetRole() != EPalmRole::Resident || !Ped->MayAsk()) continue;
        const FVector To = Ped->GetActorLocation() - Car.CurbAt;
        const double Off = FVector::DotProduct(To, Right), On = FMath::Abs(FVector::DotProduct(To, Ahead));
        if (Off < Car.Dimensions.Y * .5 + 90. || Off > 750. || On > Least || FMath::Abs(To.Z) > 250.) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmCabsWaiting), false, Ped);
        Query.AddIgnoredActor(&Car);
        if (GetWorld()->SweepTestByChannel(Ped->GetActorLocation(), FVector(Car.CurbAt.X, Car.CurbAt.Y, Ped->GetActorLocation().Z) + Right * (Car.Dimensions.Y * .5 + 70.), FQuat::Identity,
            ECC_Pawn, FCollisionShape::MakeSphere(30.f), Query)) continue;
        Least = On;
        Best = Ped;
    }
    return Best;
}

// They wave, come to where it will stand, wait on the pavement, and go to the door.
void UPalmCabs::Board(APalmVehicle& Car, double Time)
{
    APalmPed& Ped = *Who.Get();
    const float T = float(Time - Since);
    if (Stage == EStage::PullsIn)
    {
        const FVector Ahead = Car.GetActorForwardVector(), Right = Car.GetActorRightVector(), P = Ped.GetActorLocation(), To = Car.CurbAt - Car.GetActorLocation();
        const FVector Spot = Car.CurbAt + Right * FMath::Clamp(FVector::DotProduct(P - Car.CurbAt, Right), Car.Dimensions.Y * .5 + 130., Car.Dimensions.Y * .5 + 320.);
        if (T < 1.8f || UPalmDrivers::Lead(Ped, Spot, 175.f, 110.))
        {
            const bool bWave = Time >= WaveAt && FVector::DotProduct(To, Ahead) > 500. && Ped.GetVelocity().SizeSquared2D() < 64.;      // the last step would end the gesture
            if (bWave) WaveAt = Time + 3.4;
            UPalmDrivers::FaceTo(Ped, Car.GetActorLocation(), bWave);
        }
        if (FMath::Abs(Car.GetSpeedKmh()) > .8f || FMath::Abs(FVector::DotProduct(To, Ahead)) > 220.) { FreeAt = Time; return; }
        if (Time < FreeAt + .4) return;
        float Side = 0.f;
        if (!Car.SelectDoor(&Ped, 1.f, Door, Side) || Side < 0.f) return Finish(TEXT("no room for the door"));
        Car.CurbUntil = Time + 25.;
        Stage = EStage::Boards;
        Since = Time;
        LookAt = 0.;            // from when on they stand at the door
        UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS stands for who=%d at=(%.0f,%.0f) t=%.1f"), Ped.GetRosterIndex(), Car.GetActorLocation().X, Car.GetActorLocation().Y, Time);
        return;
    }
    if (LookAt <= 0.)
    {
        if (!UPalmDrivers::Lead(Ped, Door, 175.f, 70.))
        {
            if (T > 8.f) Finish(TEXT("they did not get to the door"));
            return;
        }
        LookAt = Time;
        Car.PlayCue(TEXT("car_door_open"), .6f);
    }
    const float Opened = float(Time - LookAt);
    UPalmDrivers::FaceTo(Ped, Ped.GetActorLocation() + FRotator(0., Car.GetActorRotation().Yaw - 68., 0.).Vector() * 200., false);
    Car.SetDoorOpening(1.f, FMath::Min(1.f, Opened / Opens));
    if (Opened < Opens) return;
    UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld());
    if (!Drivers || !Guest.Make(Car, *Car.ModelRoot, Car.ModelId, Ped, false)) return Finish(TEXT("no seat"));
    bKept = false;
    Drivers->Seated(Ped);
    Stage = EStage::GetsIn;
    Since = LookAt;
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS in who=%d t=%.1f"), Ped.GetRosterIndex(), Time);
}

// A cab in the picture, not too near, with a straight and an empty kerb before it, and somebody who could have been its passenger.
bool UPalmCabs::Choose(const FVector& Eye, const FVector& View, bool bAsked)
{
    const UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld());
    if (!Drivers) return false;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const Car = Each.Get();
        if (!Car || Car->ModelId != TEXT("PalmCab") || !Car->IsInTraffic()) continue;
        const FVector To = Car->GetActorLocation() - Eye;
        const double Far = To.Size();
        if (Far < 800. || Far > 9500.) continue;
        // Where it will stand is what counts: some twenty-six metres on.
        const FVector There = To + Car->GetActorForwardVector() * 2600.;
        const double Off = There.Size();
        if (Off < 600. || Off > (bAsked ? 9000. : 6500.) || FVector::DotProduct(There / Off, View) < .55) continue;
        if (!FPalmTrafficPort::Curb(*Car, 2600.)) continue;
        const int32 Hail = CVarCabsHail.GetValueOnGameThread();
        if (Hail >= 2 || (Hail == 1 && bHailNext && !bAsked))
            if (APalmPed* const Waits = Waiting(*Car))
            {
                UPalmDrivers::Keep(*Waits, true);
                Cab = Car;
                Who = Waits;
                Stage = EStage::PullsIn;
                bOut = bFlees = bHailNext = false;
                bHailed = bKept = true;
                LookAt = WaveAt = 0.;
                Since = FreeAt = TakenAt = GetWorld()->GetTimeSeconds();
                UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS hailed who=%d from=(%.0f,%.0f) to=(%.0f,%.0f) far=%.0f t=%.1f"), Waits->GetRosterIndex(), Car->GetActorLocation().X,
                    Car->GetActorLocation().Y, Car->CurbAt.X, Car->CurbAt.Y, Far, Since);
                return true;
            }
        APalmPed* const Ped = Drivers->StandIn(nullptr);
        if (!Ped || !Guest.Make(*Car, *Car->ModelRoot, Car->ModelId, *Ped, false))
        {
            Car->CurbUntil = -1.;
            continue;
        }
        Guest.Pose(1.f);
        Cab = Car;
        Who = Ped;
        Stage = EStage::PullsIn;
        bOut = bFlees = bHailed = bKept = false;
        bHailNext = true;
        LookAt = 0.;
        Since = FreeAt = TakenAt = GetWorld()->GetTimeSeconds();
        UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS pulls in from=(%.0f,%.0f) to=(%.0f,%.0f) aside=%.0f far=%.0f t=%.1f"), Car->GetActorLocation().X, Car->GetActorLocation().Y,
            Car->CurbAt.X, Car->CurbAt.Y, Car->CurbAside, Far, Since);
        return true;
    }
    return false;
}

// The door on the right opens for the passenger. Who then stands there is somebody like them whom nobody sees in the street at the moment. False: no room, or nobody.
bool UPalmCabs::LetOut(APalmVehicle& Car)
{
    const UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld());
    if (!Drivers || !Guest.IsThere()) return false;
    APalmPed* Ped = Who.Get();
    if (!Ped || !Ped->MayAsk() || Drivers->IsSeen(*Ped)) Ped = Drivers->StandIn(Ped);
    float Side = 0.f;
    if (!Ped || !Ped->MayAsk() || !Car.SelectDoor(Ped, 1.f, Door, Side) || Side < 0.f) return false;
    if (Ped != Who.Get() && !Guest.Make(Car, *Car.ModelRoot, Car.ModelId, *Ped, false)) return false;
    Who = Ped;
    UPalmDrivers::Keep(*Ped, true);
    Guest.StandAt(Door, Car.GetActorRotation().Yaw + 80.);
    Guest.Pose(1.f);
    const double Time = GetWorld()->GetTimeSeconds();
    Car.CurbUntil = Time + 20.;
    Car.PlayCue(TEXT("car_door_open"), .6f);
    bOut = bFlees = false;
    Stage = EStage::LetsOut;
    Since = Time;
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS stands at=(%.0f,%.0f) who=%d t=%.1f"), Car.GetActorLocation().X, Car.GetActorLocation().Y, Ped->GetRosterIndex(), Time);
    return true;
}

// The passenger is one of the street from here on.
void UPalmCabs::StepOut(const APalmVehicle& Car)
{
    bOut = true;
    Guest.Gone();
    APalmPed* const Ped = Who.Get();
    if (!Ped) return;
    const FVector Ahead = Car.GetActorForwardVector();
    UPalmDrivers::SetDown(*Ped, Door, Car.GetActorRotation().Yaw + 80., Ahead);
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS out who=%d at=(%.0f,%.0f) flees=%d"), Ped->GetRosterIndex(), Door.X, Door.Y, bFlees ? 1 : 0);
    if (!bFlees) return;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    FVector From = Him ? Him->GetActorLocation() : Car.GetActorLocation();
    // If he stands on this side of the car they run along it, and not into it.
    if (FVector::DotProduct(From - Door, Car.GetActorRightVector()) > 0.) From = Door + Ahead * (FVector::DotProduct(From - Door, Ahead) > 0. ? 300. : -300.);
    Ped->Alarm(From);
    Ped->Scream(.1f);
}

// Nothing came of it. The passenger is still in the car, and stays there as long as one sees it.
void UPalmCabs::Ride(APalmVehicle& Car, const TCHAR* Why)
{
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS rides on: %s"), Why);
    if (Stage == EStage::LetsOut)
    {
        if (APalmPed* const Ped = Who.Get()) UPalmDrivers::Keep(*Ped, false);
        Car.SetDoorOpening(1.f, 0.f);
        Guest.Pose(1.f);
    }
    if (Stage == EStage::GetsIn)
    {
        Car.SetDoorOpening(1.f, 0.f);
        Guest.Pose(1.f);
    }
    Car.CurbUntil = -1.;
    bFlees = false;
    Stage = EStage::Rides;
    Since = GetWorld()->GetTimeSeconds();
    LookAt = 0.;
}

void UPalmCabs::Finish(const TCHAR* Why)
{
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS over: %s"), Why);
    if (APalmPed* const Ped = Who.Get(); Ped && Stage == EStage::LetsOut && !bOut) UPalmDrivers::Keep(*Ped, false);
    if (APalmPed* const Ped = Who.Get(); Ped && bKept) UPalmDrivers::Keep(*Ped, false);
    bKept = false;
    Guest.Gone();
    if (APalmVehicle* const Car = Cab.Get())
    {
        Car->CurbUntil = -1.;
        if (Stage == EStage::LetsOut || Stage == EStage::Boards || Stage == EStage::GetsIn) Car->SetDoorOpening(1.f, 0.f);
    }
    Cab = nullptr;
    Who = nullptr;
    Stage = EStage::None;
    Next = GetWorld()->GetTimeSeconds() + (AskedUntil > GetWorld()->GetTimeSeconds() ? 0. : FMath::FRandRange(20.f, 45.f));
}
