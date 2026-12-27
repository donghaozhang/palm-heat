#pragma once

#include "CoreMinimal.h"
#include "PalmCoastRun.h"

class APalmController;
class APalmVehicle;

// Exists only for a game launched with -PalmPursuitStart. The world and
// player own the vehicles, health, weapons, dispatch and actual search.
struct FPalmCoastMission
{
    void Tick(APalmController& PC, float Dt);
    FString Prompt(bool Chinese, const APalmVehicle* Current) const;
    float Progress() const;
    APalmVehicle* GetRide() const;
    FPalmCoastRun State;
    bool Ready() const { return bHere; }
private:
    TWeakObjectPtr<APalmVehicle> Ride;
    FVector Was = FVector::ZeroVector;
    double CheckAt = -1.;
    uint32 Fired = 0, Life = 0;
    bool bHere = false, bCalled = false;
};
