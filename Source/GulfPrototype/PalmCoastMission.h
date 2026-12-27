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
    float RetryHold() const { return RetrySeconds / 1.15f; }
private:
    TWeakObjectPtr<APalmVehicle> Ride;
    FVector Was = FVector::ZeroVector;
    double CheckAt = -1.;
    uint32 Fired = 0, Life = 0;
    float RetrySeconds = 0.f, SearchLeft = -1.f;
    bool bHere = false, bCalled = false, bMayRetry = false;
};
