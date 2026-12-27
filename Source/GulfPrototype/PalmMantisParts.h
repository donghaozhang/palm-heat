#pragma once

#include "CoreMinimal.h"
#include "Engine/StaticMesh.h"

// The parked model has two fracture halves. These views use the same
// vertices and both original LODs, divided by moving pivot instead.
struct FPalmMantisParts
{
    enum : int32 { Hull = 0, Tower = 2, Tube = 4, Belt = 5, Wheel = 6, Count = Wheel + 16 };
    TStrongObjectPtr<UStaticMesh> Mesh[Count];

    static FVector Pivot(int32 Index)
    {
        if (Index == Tube) return FVector(149., 0., 185.);
        if (Index < Wheel) return FVector::ZeroVector;
        const int32 Axle = Index - Wheel;
        const bool End = Axle % 4 == 3;
        return FVector((Axle < 8 ? -1. : 1.) * (End ? 251. : 39. + 70. * (Axle % 4)),
            Axle % 8 < 4 ? -131. : 131., End ? 49. : 39.);
    }
    bool Ready() const
    {
        for (const auto& Item : Mesh) if (!Item.IsValid()) return false;
        return true;
    }
};
