#pragma once

#include "CoreMinimal.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"

class UWorld;

/**
 * The way of a bullet: what blocks sight as before, and the leaf of a car door that stands open and hangs in front of that. The bodies that cars drive, park and
 * push with stay as they are; nobody but a shot asks here. With every door shut the answer is the trace's own, bit for bit.
 *   palm.DoorShots 1     as said. 0: a shot goes through an open door, as before
 */
struct FPalmDoorShot
{
    /** Stands: where the shooter has his shoulder. The leaf that he stands in, there or at From, does not stop his shot; one that he leans on does. */
    static bool Trace(const UWorld& World, FHitResult& Hit, const FVector& From, const FVector& To, const FCollisionQueryParams& Params, const FVector* Stands = nullptr);
    /** 1 and 2: this shot ended in the left or the right door of a car, which stands open. 0: anywhere else. */
    static int32 Leaf(const FHitResult& Hit);
};
