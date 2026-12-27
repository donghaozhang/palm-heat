#pragma once

#include "CoreMinimal.h"

class ACharacter;
struct FMinimalViewInfo;

// Per player. The spring arm checks the buildings, the car hulls use the
// Pawn channel and deliberately ignore that arm. Keep their roofs in view.
struct FPalmStreetSight
{
    void Reset() { Frame = 0; Lift = Pull = 0.f; }
    void Resolve(const ACharacter& Player, FMinimalViewInfo& View, float Dt, bool bAim);

private:
    uint64 Frame = 0;
    float Lift = 0.f;
    float Pull = 0.f;
    double LoggedAt = -10.;
    FVector Previous = FVector::ZeroVector;
};
