#pragma once

#include "Containers/ArrayView.h"
#include "CoreMinimal.h"

class UCanvas;
class UWorld;

namespace PalmWantedNow
{

    int32 Value();
    inline bool On() { return Value() != 0; }

    int32 Least(bool bExplosive);

    bool Rises(const UObject* WorldContext);

    bool Stars(UCanvas* Canvas, float W, float S, int32 Level, double Now, const FLinearColor& Lit, const FLinearColor& Unlit);

    /** On the map in the corner, while they look for him: where they do, and which way each of them looks (PalmSquadMap.cpp). Rim: what must stay free lies outside of it. */
    void Sweeps(UCanvas& Canvas, const UWorld* World, TConstArrayView<FVector2D> Rim, TFunctionRef<FVector2D(double, double)> Place, const FVector2D& Origin, float Scale);
}
