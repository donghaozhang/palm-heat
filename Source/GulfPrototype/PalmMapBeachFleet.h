#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

class APalmVehicle;
class UWorld;

struct GULFPROTOTYPE_API FPalmBeachFleet
{

    static bool Spawn(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make);

    static void SpawnBikes(UWorld* World, TFunctionRef<APalmVehicle*(const TCHAR* Id, float X, float Y, float Base, float Heading)> Make);

    static bool OwnEdge(const UWorld* World);

    static bool IsWater(const APalmVehicle& Vehicle, const FVector& P, const FVector& Step);

    /** The land within a hundred metres or so of the sea, up to the fence (PalmBeachThings). The lawns behind the beach are the same piece of ground, and nothing but this tells them from the sand. */
    static bool IsBeach(const APalmVehicle& Vehicle, const FVector& P);

    static FVector Limit(const UWorld* World, const FVector& Next);

    static int32 NumPlaces();
    static bool Place(int32 Index, FVector& OutAt, float& OutYaw, int32& OutFlags);
};
