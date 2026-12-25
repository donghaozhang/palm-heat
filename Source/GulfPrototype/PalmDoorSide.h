#pragma once

#include "CoreMinimal.h"

struct FReferenceSkeleton;

// The right door is the left one seen in a mirror that stands along the middle of the car. The keys of getting in and out are written once, for a door at the left. At the right all that goes into
// them is turned over, the street, the leaf and the man, and the pose that comes out is turned back: what his left did, his right does.
struct FPalmDoorSide
{
    /** palm.Board.Right */
    static bool On();

    /** A place in the car. */
    static FVector Flip(const FVector& P) { return FVector(P.X, -P.Y, P.Z); }
    /** A door in the car: the mesh of the other one is this one turned over, so it takes its own left and right along. */
    static FTransform Leaf(const FTransform& Door);
    static FBox Leaf(const FBox& Box);
    /** The man in the car. He faces along his own Y, and the two halves of him change places. */
    static FTransform Root(const FTransform& Man);

    /** The bones of one skeleton: who is whose other half, and how the pose of the one becomes that of the other. */
    struct FHalves
    {
        /** A bone that has no other half keeps to its parent as it is. False: that goes for a limb. */
        bool Make(const FReferenceSkeleton& Ref);
        void Turn(const TArray<FTransform>& Pose, TArray<FTransform>& Out) const;
        int32 Num() const { return Other.Num(); }

    private:
        TArray<int32> Other;
        TArray<FQuat> Before, After;
    };
};
