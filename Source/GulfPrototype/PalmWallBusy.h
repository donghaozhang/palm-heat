#pragma once

#include "CoreMinimal.h"
#include "Engine/World.h"
#include "UObject/ObjectKey.h"

// What is screwed to the walls without a body that a ray could meet: pipes, meters, boxes, signs. Whoever puts them up says where they hang, before UPalmWalls looks at that wall, and
// no bill is glued behind them. Only the game thread asks and tells.
struct FPalmWallBusy
{
    /** In the world, from the wall outwards. */
    static void Add(const UWorld* World, const FBox& Where)
    {
        if (Of != FObjectKey(World)) { Of = FObjectKey(World); Kept.Reset(); }
        if (Where.IsValid) Kept.Add(Where);
    }
    static void Forget(const UWorld* World) { if (Of == FObjectKey(World)) Kept.Empty(); }
    static TConstArrayView<FBox> In(const UWorld* World) { return Of == FObjectKey(World) ? TConstArrayView<FBox>(Kept) : TConstArrayView<FBox>(); }

private:
    static inline FObjectKey Of;
    static inline TArray<FBox> Kept;
};
