#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"

class APalmVehicle;
class UWorld;

struct FPalmPoliceNear
{

    static int32 Value();
    static bool On() { return Value() != 0; }

    static void FleetSpawned(UWorld* World);

    static void Follow(APalmVehicle& V);

    static float Pursuit(APalmVehicle& V, const FVector& Next, float Turn, float Old, float Dt);

    static void Lights(APalmVehicle& V);

    static bool Swat(const APalmVehicle& V);
    static void SwatNext(APalmVehicle& V, FVector& Next);
    static float SwatPace(APalmVehicle& V, const FVector& Next, float Turn, float Want);

    static void SwatTrailStep(const class APawn* Pawn);

    static bool ClipOn(const UObject* WorldContext);
    static void ClipFleet(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make);
    static bool ClipNext(APalmVehicle& V, FVector& Next);
    static float ClipPathClear(APalmVehicle& V, float Want, bool bCars);

    static void AfterCall(UWorld& World, const class APlayerController& PC, const class APawn& Pawn, int32 Level, double Now);
    static void Leave(APalmVehicle& V);
    static bool Wreck(const APalmVehicle& W);
    static bool CarAlone();
    static void Officers(UWorld& World, const class APlayerController& PC, const class APawn& Pawn, int32 Level, double Now);

    struct FView;
    struct FBar;

private:
    static void WorldTick(UWorld* World, ELevelTick Type, float DeltaSeconds);
    static bool TryPut(UWorld& World, class APlayerController& PC, class APawn& Pawn, int32 Level, bool bSwat = false);
    static bool Seen(UWorld& World, const FView& View, const APalmVehicle& V, const FVector& Centre, float Yaw, const struct FCollisionQueryParams& Query, int32* OutInPicture = nullptr);
    static void MakeBar(APalmVehicle& V, FBar& Bar);
    static void Sirens();
};
