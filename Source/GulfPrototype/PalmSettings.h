#pragma once

// The settings page: its rows, what they say, what one step does and where the choice is kept. A row nobody touched stays what the project's
// files say. An automatic run neither reads nor writes the choices, so that every run starts the same; -PalmKeepSettings lets it.
#include "CoreMinimal.h"

class APalmController;

namespace PalmSettings
{
    constexpr int32 Rows = 10;

    /** The left half of a row, the right half as it is now, and what the row does. In English; the words are changed where they are drawn. */
    const TCHAR* Name(int32 Row);
    FString Value(int32 Row, const APalmController& Controller);
    const TCHAR* Hint(int32 Row);

    /** One step to the left (-1) or to the right (+1). */
    void Step(int32 Row, int32 Direction, APalmController& Controller);

    /** Puts back what was chosen last time. Once for every player's controller, when it begins to play. */
    void Begin(APalmController& Controller);

    /** Every frame. The sharpness is kept in lines of the picture, so another size of the window needs another share of it. */
    void Watch(const APalmController& Controller);

    /** How loud the sounds of the place are, 0 to 1. */
    float Ambience();
}
