#pragma once

#include "CoreMinimal.h"

// Pictures the game draws for itself when it starts, beside the game: strands of hair and eyes. No file goes with them.
namespace PalmPaint
{
    // How the strips of hair lie on the picture: every maker of hair has his own way.
    enum EHair { HairFull, HairTail, HairLong, HairBeard, HairMen, HairKinds };
    constexpr int32 HairSize = 1024;
    /** Red: where there is a hair, thin at its end. Green: how light it is, as an amount of light. Blue: to which side it leans, half is upright. */
    void Hair(EHair Kind, TArray<FColor>& Dots);

    enum EEye { EyeDark, EyeBrown, EyeHazel, EyeGreen, EyeBlue, EyeKinds };
    constexpr int32 EyeSize = 256;
    /** An eye as it looks out from under its lids: the white is grey and a little red in the corners, light gathers low in the iris. */
    void Eye(EEye Kind, TArray<FColor>& Dots);
}
