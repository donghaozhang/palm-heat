#pragma once

#include "CoreMinimal.h"

class APawn;
class UWorld;

/**
 * What a tyre that slides leaves behind: a strip of rubber on the road and smoke. Only near the camera, only on asphalt and concrete, and on a wet road
 * no rubber and hardly any smoke. The strips are a fixed number of decals, the oldest is taken for the next one; nothing runs while no tyre slides.
 *   palm.Ride.Skids 0    neither, as before
 * On a dry beach the rear wheels throw up the sand, the faster the more.
 *   palm.Ride.Dust 0     they do not, as before
 *   palm.Ride.Smoke 0    a thin haze instead of the thick white smoke of a slide in a film (M_PalmTyreSmoke, pictures of real smoke)
 * A wheel that rolls presses a rut into the sand of a beach, and on a wet road it presses the water aside: a dull strip that closes again after some seconds.
 *   palm.Ride.Tracks 0   neither, as before
 * In a bend the outer tyres leave more than the inner ones, and out of a pool a tyre carries water onto the dry road, two dark prints that dry.
 *   palm.Tyre 0          neither, as before
 */
struct FPalmSkid
{
    /** With the first car of a map, and when he starts an engine: what it needs is loaded then and not in the middle of the first bend. */
    static void Ready(UWorld* World);

    /** Once a frame for a wheel that slides. Ground: where it touches the road. Slip: 0 to 1. Smokes: how much of the thick smoke it makes for all that, 0 to 1; the rubber it leaves is the same. */
    static void Wheel(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Slip, float Dt, float Smokes = 1.f);

    /** Once a frame for a wheel that rolls. bSand: over the sand of a beach, that is where it leaves a rut. On a dry road it leaves nothing, unless it comes out of a pool. */
    static void Roll(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, bool bSand, float Dt);

    /** Is it sand that this wheel stands on? All bare land counts as sand here, a lawn too. One ray, so not at every frame. */
    static bool IsSand(const APawn& Car, const FVector& Ground);

    /** Once a frame for a wheel that rolls over sand. Much: 0 to 1. */
    static void Dust(const APawn& Car, int32 Corner, const FVector& Ground, const FVector& Speed, float Much, float Dt);

    /** Takes the rubber off the road again, and the ruts out of the sand. */
    static void Sweep();
};
