#pragma once

#include "CoreMinimal.h"

class APalmPed;
class APalmVehicle;
class UWorld;

/**
 * He is on foot and the patrol car comes for him: some fifteen to twenty metres off it swings across the lane and stands there askew, and its two officers open
 * the doors and get out before everybody's eyes. palm.PoliceCrew 0: it stops straight, and the officers come from behind it.
 *
 * If he runs, the one at the wheel has stayed in: the car goes past him and slews to a stand across the street before him, and there they get out. Who stands still, or turns
 * off the street, is not cut off. palm.Police.Cutoff 0: both get out at the first stop, and the car stays there until he is 45 m away (as before).
 */
struct FPalmPoliceCrew
{
    static bool On();
    static bool CutsOff();                                  // whoever runs is cut off: palm.Police.Cutoff
    /** The last word about its pace while he is on foot; steers it, too, while it swings round. Him: where they think he is. */
    static float Stand(APalmVehicle& Car, const FVector& Him, float Want);
    /** Not on foot any more: it may go. */
    static void Go(APalmVehicle& Car);
    /** He runs along the street and it goes past him: so it does not keep behind him, or behind the truck. Line: how far to the right of its lane's middle. */
    static bool Passes(const APalmVehicle& Car, double* Line = nullptr);
    static const APalmVehicle* Passer();                    // the one that does so now, if there is one
    /** It slides to a stand before him now, or stands there: he is behind it, and still it is Stand that drives it. */
    static bool Slews(const APalmVehicle& Car);
    static bool Cuts(const APalmVehicle& Car);              // it stands before him, across the street: whoever sits in it gets out at once
    static bool AtWheel(const APalmVehicle& Car);           // one of the two stays in it, as long as he may still run
    /** It has come to where its officers get out, and does not mean to go on. */
    static bool Stays(const APalmVehicle& Car);
    /** Man gets out of it, on the left (-1) or the right (1). He must not be in sight where he is now. False: no such door, no room, or somebody has just got out there. */
    static bool GetOut(APalmVehicle& Car, APalmPed& Man, float Side);
    /** Its officers stand in the street and he drives off: they run back to its doors and get in. True: it stands and waits for them. palm.PoliceCrew.Back 0: it goes without them. */
    static bool Waits(APalmVehicle& Car);
    static int32 Busy();                                    // so many are getting out at the moment
    static int32 Left(const APalmVehicle& Car);             // so many have got out of this one since it stands there
    static bool Brought(const APalmPed& Man);               // he has got out of it, and it still stands there
    static void Tick(UWorld& World, double Now);

private:
    static void Tune(APalmVehicle& Car);                    // so that it gets past him
    static void Ease();                                     // its engine and brakes as they were, before anything about it is forgotten
    static void Forget();
};
