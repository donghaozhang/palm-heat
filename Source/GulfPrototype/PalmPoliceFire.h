#pragma once

#include "CoreMinimal.h"

class AActor;
class AGulfCharacter;
class APalmPed;

/** How an officer holds himself, when UPalmSquad tells him. */
struct FPalmPoliceOrder
{
    enum EPose : uint8
    {
        Run,        // the gun hangs in his hand
        Walk,       // the gun is up and points at him, whichever way he goes
        Aim,        // he stands
        Duck        // down behind something
    };
    EPose Pose = Run;
    bool bFire = false;                         // he may shoot, once he stands and has aimed
    float Chance = 1.f;                         // of a hit, times the usual one
    FVector At = FVector::ZeroVector;           // where they think he is, for as long as this officer does not see him
    TWeakObjectPtr<const AActor> Past;          // the car he leans out from behind: it does not stop his own bullets
};

/**
 * From two stars on the police shoot at him while he is on foot. An officer who sees him within thirty-five metres stands, raises his gun and
 * fires; between two such stands he runs closer. The nearer he is, the more often he hits; whoever runs is hit less, and what stands between
 * them stops the bullet. With one star they only come to arrest him. palm.PoliceShoot 0: they never shoot.
 */
struct FPalmPoliceFire
{
    /** One thought of an officer who is after him. True: he stands where he is. */
    static bool Decide(APalmPed& Officer, AGulfCharacter& Hero, bool bOnFoot, float Distance, bool bSees);
    /** The squad says how he holds himself and whether he may shoot; when each shot falls is settled here. False: he has no gun in his hand. */
    static bool Order(APalmPed& Officer, AGulfCharacter& Hero, const FPalmPoliceOrder& What, bool bSees);
    static bool HaveGuns(const AGulfCharacter& Hero);   // from two stars on, unless palm.PoliceShoot is 0
    static int32 Rounds(const APalmPed& Officer);       // left in the magazine
    static bool IsReloading(const APalmPed& Officer);
    static bool Muzzle(const APalmPed& Officer, FVector& At);       // where the end of the barrel is. False: no gun in his hand
    static void Reload(APalmPed& Officer);              // a new magazine, by hand; or a full one at once
    static void Refill(APalmPed& Officer);
    /** He sits in a car that stands: from two stars on the gun is in the officer's hand, and raised at the car or not. He does not fire. */
    static void Cover(APalmPed& Officer, AGulfCharacter& Hero, bool bRaised);
    /** Every frame. True: he aims, and that is his pose. */
    static bool Tick(APalmPed& Officer, float Dt);
    /** Nobody to shoot at any more, or he lies on the ground: the gun is gone from his hand. */
    static void Away(APalmPed& Officer);
    /** It is over: he lets the gun hang and, so many seconds from now, puts it into its holster. What is too big for one is gone once nobody looks. */
    static void PutAway(APalmPed& Officer, float After);
    /** For so long he looks there with his head, whichever way his body stands. */
    static void Glance(APalmPed& Officer, const FVector& At, float Seconds);
    static float HeadTurn(const APalmPed& Officer);     // so many degrees to the right of where his body faces
    static float HeadTilt(const APalmPed& Officer);     // and so many up

private:
    static bool Hold(APalmPed& Officer, struct FPalmPoliceFireState& State, AGulfCharacter& Hero, float Dt);     // as the squad has told him
};
