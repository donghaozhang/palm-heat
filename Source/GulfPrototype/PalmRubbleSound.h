#pragma once

#include "CoreMinimal.h"

// What is heard of a house that is hit: the roar when it comes down, its blocks landing, its panes, a wall a car goes through.
class FPalmRubbleSound
{
public:
    static void Load(const UObject* World);
    void Fall(const UObject* World, const FVector& At, int32 Pieces, bool bHouse);          // so many lose their hold; the house itself, or a part of it
    void Land(const UObject* World, const FVector& At, double Size, double Jolt, bool bWood);
    void Panes(const UObject* World, const FVector& At, int32 Count);
    static void Ram(const UObject* World, const FVector& At, double Pace, bool bThrough, bool bCrash);   // bCrash: the car makes no noise of its own

private:
    double NextFall = 0., NextLand = 0., NextPanes = 0.;
};
