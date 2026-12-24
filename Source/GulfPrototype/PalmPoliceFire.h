#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;
class APalmPed;

/**
 * From two stars on the police shoot at him while he is on foot. An officer who sees him within thirty-five metres stands, raises his gun and
 * fires; between two such stands he runs closer. The nearer he is, the more often he hits; whoever runs is hit less, and what stands between
 * them stops the bullet. With one star they only come to arrest him. palm.PoliceShoot 0: they never shoot.
 */
struct FPalmPoliceFire
{
    /** One thought of an officer who is after him. True: he stands where he is. */
    static bool Decide(APalmPed& Officer, AGulfCharacter& Hero, bool bOnFoot, float Distance, bool bSees);
    /** He sits in a car that stands: from two stars on the gun is in the officer's hand, and raised at the car or not. He does not fire. */
    static void Cover(APalmPed& Officer, AGulfCharacter& Hero, bool bRaised);
    /** Every frame. True: he aims, and that is his pose. */
    static bool Tick(APalmPed& Officer, float Dt);
    /** Nobody to shoot at any more, or he lies on the ground: the gun is gone from his hand. */
    static void Away(APalmPed& Officer);
};
