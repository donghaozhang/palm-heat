#pragma once

#include "CoreMinimal.h"

// Where the lenses of a body are, in the space of its model: cm, x ahead, y to the right of its middle, z up. Those on the left are their mirror.
// Without it the glow of a lamp goes to the corners of the box round the body, and hangs in the air before a sloping nose, or on the tailgate beside the lamps.
struct FPalmLampPlaces
{
    const TCHAR* Body;
    FVector Head, Tail, TurnAhead, TurnBehind;

    /** Null for a body nobody has measured. */
    static const FPalmLampPlaces* Of(const FString& Body);
    /** palm.LampPlaces: whether the glows go there, and the lamps of a car that waits stay on. 0: all as before. */
    static bool On();
};
