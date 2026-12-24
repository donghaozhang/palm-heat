#pragma once

#include "CoreMinimal.h"

class UMaterialInstanceDynamic;

// Dyeing clothes as a dyer does it: the weave, the seams, the buttons and the prints stay, only their colour turns. Painted flat, every shirt looks cut from paper.
namespace PalmWeave
{
    /** palm.Cloth. 0: one flat colour over the whole piece, as it was. */
    bool IsOn();

    /** Turns this copy of a cloth paint into the wanted colour. Even: plain cloth in any case, for a uniform has no patches. False if it is switched off: then it is left
        to the caller, as before. */
    bool Dye(UMaterialInstanceDynamic& Ours, const FLinearColor& Wanted, bool bEven = false);

    /** How many pieces kept their own picture, and how many are too dark for that and got the plain cloth. */
    FString Tally();
}
