#pragma once

#include "CoreMinimal.h"

// What is printed on the paper people read in the street: a newspaper and a map of the town, both sides of each. All of it is drawn by the program, the letters, too.
namespace PalmPrint
{
    enum ESide : int32 { NewsOutside, NewsInside, MapFront, MapBack, Sides };
    constexpr int32 Wide = 768, High = 528;         // of one side in dots, 54 by 37 cm; the sides lie one below the other in the picture

    /** On any thread. The full size first, and every smaller one. */
    void Draw(TArray<TArray<FColor>>& Mips);
}
