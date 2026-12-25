#pragma once

#include "CoreMinimal.h"

// Pictures the game draws for itself when it starts, beside the game: strands of hair and eyes. No file goes with them.
namespace PalmPaint
{
    // How the strips of hair lie on the picture: every maker of hair has his own way.
    enum EHair { HairFull, HairTail, HairLong, HairBeard, HairMen, HairKinds };
    constexpr int32 HairSize = 1024;
    /** Red: where there is a hair, thin at its end. Green: how light it is, as an amount of light. Blue: to which side it leans, half is upright.
        bFine: a lock runs to a point and is closed near its roots only, and there with a torn edge. Else every strip is a solid board for more than half of its length. */
    void Hair(EHair Kind, TArray<FColor>& Dots, bool bFine = false);

    enum EEye { EyeDark, EyeBrown, EyeHazel, EyeGreen, EyeBlue, EyeKinds };
    constexpr int32 EyeSize = 256;
    /** An eye as it looks out from under its lids: the white is grey and a little red in the corners, light gathers low in the iris. */
    void Eye(EEye Kind, TArray<FColor>& Dots);

    constexpr int32 IrisSize = 512;
    /** An eye as it is, for a material that turns it and lays the shadow of the lids over it by itself: seen from the front, half of the picture is ninety degrees from where it looks.
        No light and no shade are in it. */
    void Iris(EEye Kind, TArray<FColor>& Dots);

    constexpr int32 LashSize = 1024;
    /** Lashes and brows. Red: where there is a hair. Two rows of them, their roots below, as the strips of both lie on their picture.
        bFine: hairs as thin as hairs, each strip with those that belong on it. Else every strip is nearly closed, also the hundred narrow ones for the loose hairs over the nose: the two brows grow together. */
    void Lash(TArray<FColor>& Dots, bool bFine = false);

    /** Takes the painted clouds out of a picture of light cloth, for they look like dirt. Broad ones go, the pale spots of a finger's width, too; seams, deep folds and threads stay.
        Keep: how much of the broad ones is left, 0 to 1. */
    void Wash(TArray<FColor>& Dots, int32 W, int32 H, float Keep);

    /** Takes dark spots out of light cloth, however deep, from Left to Right and from Top to the lower end of the picture, all of them 0 to 1. A shade of each stays, and all the threads. */
    void Clean(TArray<FColor>& Dots, int32 W, int32 H, float Left, float Right, float Top);
}
