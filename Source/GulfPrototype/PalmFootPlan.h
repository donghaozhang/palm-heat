#pragma once

#include "CoreMinimal.h"

// What the layer that holds his shoes to the ground (FPalmGaitPose) tells the layers after it (FPalmFootGround, FPalmLegEase) about one picture. It says where a shoe is held across the
// ground; how high it stands, how it tilts, and what the knee and the hip do about it is theirs. Written and read on the same worker, one after the other.
struct FPalmFootPlan
{
    struct FShoe
    {
        float Holds = 0.f;                        // 1: held where it came down, 0: the clip has it, in between while it is taken or let go
        FVector Ball = FVector::ZeroVector;       // in the world, where the ball of the foot is held; its height is the clip's
        float Heading = 0.f;                      // degrees in the world, which way it points there
        float Load = 0.f;                         // 0: it swings, 1: it bears all of his weight; the two shoes together never more than 1
        float Frees = -1.f;                       // seconds until it leaves the ground, below 0 while nobody knows
    };
    FShoe Shoes[2];                               // left, right
    FVector HipGave = FVector::ZeroVector;        // cm in the space of the mesh: what the hip has given already so that both legs reach
    bool bStops = false, bTurns = false;          // he brakes to a stand, he turns round
    bool bOn = false;                             // false: nothing in here holds for this picture
};
