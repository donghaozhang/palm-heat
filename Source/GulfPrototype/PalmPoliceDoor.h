#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;
class APalmPed;
class APawn;
class APalmVehicle;

/**
 * He sits in a car that stands, and they are after him: one officer goes to the door on his side, the others stand round the car. When the
 * car has not moved for a moment he has to get out. On his feet he may still run; who stays is arrested. As long as he drives off in time
 * nothing happens. palm.PoliceDoor 0: they only stand beside the car.
 */
struct FPalmPoliceDoor
{
    /** One thought of an officer who is after him. True: he has a place at the car, and Goal is that place. */
    static bool Decide(APalmPed& Officer, AGulfCharacter& Hero, APawn* Current, float Step, bool bSees, FVector& Goal);
    /** Fraction of this officer's attempt, or a negative value away from the player's door. */
    static float Pressure(const APalmPed& Officer, const APalmVehicle& Car);
    /** Nobody to wait for at a car any more. */
    static void Away(APalmPed& Officer);
};
