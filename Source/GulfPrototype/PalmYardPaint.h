#pragma once

#include "CoreMinimal.h"

// The pictures under M_PalmYard and M_PalmPool, painted by the program; each meets itself at its edge. Numbers, not colours. May be done in the background.
struct FPalmYardPaint
{
    typedef TArray<TArray<FColor>> FCopies;         // itself first, then each half as large as the one before

    static constexpr int32 Side = 1024, RippleSide = 512, NetSide = 128;

    FCopies Tone;       // two and a half metres. Red the grit of asphalt, green gravel, blue blades of grass, alpha cement
    FCopies Bend;       // the same: red and green how what is hard is bent, blue and alpha what lies loose
    FCopies Large;      // sixteen metres: clouds, cracks, stains, other clouds
    FCopies Ripple;     // red and green how water is bent, blue the web of light on the bottom
    FCopies Net;        // four meshes of a wire fence, the alpha is the wire; as much of it is left in the small copies as in the large one

    void Paint();
};
