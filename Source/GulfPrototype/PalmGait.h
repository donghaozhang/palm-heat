#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;

// How the player's weight goes into the ground, over the clips and the running model. palm.Gait 0: nothing of it. Every part has a switch of its own besides.
namespace PalmGait
{
    /** palm.Gait.Blocked: whatever stands in his way, his feet stop within a few pictures, at any pace and from standing as well. One hand goes to the wall and stays there while he pushes,
     *  the shoes stay where they came down, and he walks off at once when the way is free. */
    bool Blocked();

    /** What the shoes really do on the ground, whatever the switches say: a PALM_GAIT line after every walk. Game thread, once a frame, after his pose was asked for. */
    void Measure(const AGulfCharacter& Hero, float Dt);
}
