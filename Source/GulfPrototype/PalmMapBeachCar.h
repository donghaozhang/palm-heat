#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class UWorld;
struct FHitResult;

struct FPalmBeachCarState
{
    float WheelLevel[4] = {0.f, 0.f, 0.f, 0.f};
    bool bWheelKnown[4] = {false, false, false, false};
    int32 Blows = 0;
    int32 Crashes = 0;
    double LastLine = -10.;
    double TankAt = -10.;
    float TankInto = 0.f;
    double LeanFrom = -10., LeanLast = -10.;
    bool bGaveWay = false;
};

struct FPalmBeachCar
{

    static bool Street(const UWorld* World);

    static void Wheels(APalmVehicle& Vehicle, float Dt);

    static bool HandBrake(const APalmVehicle& Vehicle);

    static FVector Park(APalmVehicle& Vehicle, float Dt, const FVector& Forward, float RearContact);

    static void Met(APalmVehicle& Vehicle, const FHitResult& Hit);

    static void Tank(const APalmVehicle& Vehicle, const FHitResult& Hit);

    static bool CrashFeedback(const UWorld* World);
};
