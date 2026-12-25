#pragma once

#include "CoreMinimal.h"

// Feels its way along the walls that end the city and finds the lots beside them where nothing is: no pavement, no house, only the board of the template far below.
// Where the walls run stands in the table PalmMapBeach_Edges.inl; what lies behind them is asked of the map itself.
struct FPalmYardFind
{
    /** Whether the map has anything at that place, about as high as At is, and how high it is there. */
    using FAsk = TFunctionRef<bool(const FVector& At, double& Height)>;

    // Along the front runs a street, along the back the wall, and it begins at another street that crosses the first. PalmYardPlan.h says how it is measured.
    struct FLot
    {
        FVector Foot = FVector::ZeroVector;         // the corner between the two streets, as high as their pavement
        FVector Along = FVector::ZeroVector;        // the way of the front
        double Long = 0., Deep0 = 0., Slope = 0., Hand = -1.;
    };

    /** So many more places along the walls; true when all walls are done. */
    bool Feel(int32 Many, FAsk Ask);
    /** What that has shown; the largest first. Odd: empty stretches that are no lots, as there is no straight street before them. */
    TArray<FLot> Lots(FAsk Ask, int32& Odd) const;

    int32 Places() const { return Probes.Num(); }
    /** How many square metres are empty. */
    int32 Cells() const { return FMath::RoundToInt32(Empty); }

private:
    struct FProbe { FVector At, Out; double Deep = 0.; int32 Row = 0; };        // at the foot of a wall, the way from it, and how far that way it is empty

    static double Edge(const FVector& At, const FVector& Out, FAsk Ask);
    static bool Fit(TConstArrayView<FProbe> All, FAsk Ask, FLot& Is);

    TArray<FProbe> Probes;
    double Empty = 0.;
    int32 Row = 0, Place = 0;
};
