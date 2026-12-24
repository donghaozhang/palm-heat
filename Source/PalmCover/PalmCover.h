#pragma once

// The picture that is up while the city is read: first over the engine's own start, when nothing but Slate can draw yet, then over the
// black curtain the game holds until the city stands. It is the same widget both times, so nothing jumps where one takes over.
#include "CoreMinimal.h"

class SWidget;

namespace PalmCover
{
    /** -PalmCover=0|1. Otherwise yes, except while a script plays the game (-PalmPlaytest=): its pictures are of what is underneath. */
    PALMCOVER_API bool Wanted();

    /** The picture with its line of words and five bars that take turns. */
    PALMCOVER_API TSharedRef<SWidget> Make();

    /** The city is there: lets go of the picture's memory. */
    PALMCOVER_API void Done();
}
