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
    if (Car->Driver || Car->IsBoarding() || Car->bDeserted) return Finish(TEXT("its driver has left it"));
    if (!Car->IsInTraffic() || Time < Car->HurryUntil) return Finish(TEXT("something came between"));
    const float T = float(Time - Since);
    if (Stage == EStage::PullsIn)
    {
        const FVector To = Car->CurbAt - Car->GetActorLocation();
        if (Time > Car->CurbUntil) return Finish(TEXT("it did not get there"));
        if (FMath::Abs(Car->GetSpeedKmh()) > .8f || FMath::Abs(FVector::DotProduct(To, Car->GetActorForwardVector())) > 220.) { FreeAt = Time; return; }
        if (Time < FreeAt + .4) return;
        APalmPed* Ped = Who.Get();
        const UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld());
        if (Drivers && (!Ped || !Ped->MayAsk() || Drivers->IsSeen(*Ped)))       // that one is in the picture by now, or busy: somebody like them
        {
            Ped = Drivers->StandIn(Ped);
            Who = Ped;
            if (Ped && Guest.Make(*Car, *Car->ModelRoot, Car->ModelId, *Ped, false)) Guest.Pose(1.f);
        }
        float Side = 0.f;
        if (!Ped || !Ped->MayAsk() || !Guest.IsThere() || !Car->SelectDoor(Ped, 1.f, Door, Side) || Side < 0.f) return Finish(TEXT("no room for the door"));
        UPalmDrivers::Keep(*Ped, true);
        Guest.StandAt(Door, Car->GetActorRotation().Yaw + 80.);
        Car->CurbUntil = Time + 20.;
        Car->PlayCue(TEXT("car_door_open"), .6f);
        bOut = false;
        Stage = EStage::LetsOut;
        Since = Time;
        UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS stands at=(%.0f,%.0f) who=%d t=%.1f"), Car->GetActorLocation().X, Car->GetActorLocation().Y, Ped->GetRosterIndex(), Time);
        return;
    }
    if (Stage == EStage::LetsOut)
    {
        Car->SetDoorOpening(1.f, T < Opens ? T / Opens : T < OnFeet ? 1.f : FMath::Max(0.f, 1.f - (T - OnFeet) / (Shuts - OnFeet)));
        if (T >= Opens && Guest.IsThere()) Guest.Pose(1.f - (T - Opens) / (OnFeet - Opens));
        if (T >= OnFeet && !bOut)
        {
            bOut = true;
            Guest.Gone();
            if (APalmPed* const Ped = Who.Get())
            {
                UPalmDrivers::SetDown(*Ped, Door, Car->GetActorRotation().Yaw + 80., Car->GetActorForwardVector());
                UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS out who=%d at=(%.0f,%.0f)"), Ped->GetRosterIndex(), Door.X, Door.Y);
            }
        }
        if (T < Shuts) return;
        Car->SetDoorOpening(1.f, 0.f);
        Car->PlayCue(TEXT("car_door_close"), .6f);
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
    Finish(TEXT("done"));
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
        Since = FreeAt = GetWorld()->GetTimeSeconds();
        UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS pulls in from=(%.0f,%.0f) to=(%.0f,%.0f) aside=%.0f far=%.0f t=%.1f"), Car->GetActorLocation().X, Car->GetActorLocation().Y,
            Car->CurbAt.X, Car->CurbAt.Y, Car->CurbAside, Far, Since);
        return true;
    }
    return false;
}

void UPalmCabs::Finish(const TCHAR* Why)
{
    UE_LOG(LogPalmCabs, Display, TEXT("PALM_CABS over: %s"), Why);
    if (APalmPed* const Ped = Who.Get(); Ped && Stage == EStage::LetsOut && !bOut) UPalmDrivers::Keep(*Ped, false);
    Guest.Gone();
    if (APalmVehicle* const Car = Cab.Get())
    {
        Car->CurbUntil = -1.;
        if (Stage == EStage::LetsOut) Car->SetDoorOpening(1.f, 0.f);
    }
    Cab = nullptr;
    Who = nullptr;
    Stage = EStage::None;
    Next = GetWorld()->GetTimeSeconds() + (AskedUntil > GetWorld()->GetTimeSeconds() ? 0. : FMath::FRandRange(20.f, 45.f));
}
