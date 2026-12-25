#pragma once

#include "CoreMinimal.h"

class APawn;
class UWorld;

/**
 * What a tyre that slides leaves behind: a strip of rubber on the road and smoke. Only near the camera, only on asphalt and concrete, and on a wet road
 * no rubber and hardly any smoke. The strips are a fixed number of decals, the oldest is taken for the next one; nothing runs while no tyre slides.
 *   palm.Ride.Skids 0    neither, as before
 *   palm.Ride.Smoke 0    a thin haze instead of the thick white smoke of a slide in a film (M_PalmTyreSmoke, pictures of real smoke)
 */
struct FPalmSkid
{
    /** With the first car of a map, and when he starts an engine: what it needs is loaded then and not in the middle of the first bend. */
    static void Ready(UWorld* World);

    /** Once a frame for a wheel that slides. Ground: where it touches the road. Slip: 0 to 1. Smokes: how much of the thick smoke it makes for all that, 0 to 1; the rubber it leaves is the same. */
    static void Wheel(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes = 1.f);

    /** Takes the rubber off the road again. */
    static void Sweep();
};
