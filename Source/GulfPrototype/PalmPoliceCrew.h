#pragma once

#include "CoreMinimal.h"

class APalmPed;
class APalmVehicle;
class UWorld;

/**
 * He is on foot and the patrol car comes for him: some fifteen to twenty metres off it swings across the lane and stands there askew, and its two officers open
 * the doors and get out before everybody's eyes. palm.PoliceCrew 0: it stops straight, and the officers come from behind it.
 */
struct FPalmPoliceCrew
{
    static bool On();
    /** The last word about its pace while he is on foot; steers it, too, while it swings round. Him: where they think he is. */
    static float Stand(APalmVehicle& Car, const FVector& Him, float Want);
    /** Not on foot any more: it may go. */
    static void Go(APalmVehicle& Car);
    /** It has come to where its officers get out, and does not mean to go on. */
    static bool Stays(const APalmVehicle& Car);
    /** Man gets out of it, on the left (-1) or the right (1). He must not be in sight where he is now. False: no such door, no room, or somebody has just got out there. */
    static bool GetOut(APalmVehicle& Car, APalmPed& Man, float Side);
    /** Its officers stand in the street and he drives off: they run back to its doors and get in. True: it stands and waits for them. palm.PoliceCrew.Back 0: it goes without them. */
    static bool Waits(APalmVehicle& Car);
    static int32 Busy();                                    // so many are getting out at the moment
    static bool Brought(const APalmPed& Man);               // he has got out of it, and it still stands there
    static void Tick(UWorld& World, double Now);
};
