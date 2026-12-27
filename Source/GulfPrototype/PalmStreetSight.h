#pragma once

#include "CoreMinimal.h"

class ACharacter;
class APalmVehicle;
struct FMinimalViewInfo;

// Per player. The spring arm checks the buildings, the car hulls use the
// Pawn channel and deliberately ignore that arm. Keep their roofs in view.
struct FPalmStreetSight
{
    static bool Covers(const APalmVehicle& Vehicle);
    void Reset() { Frame = 0; Lift = Pull = SideView = 0.f; }
    void Holding(const FVector& At,double Now)
    {
        // Retain only the nearest caller during a frame with two officers.
        if (Now-HeldAt>.002 || FVector::DistSquared2D(At,Previous)<FVector::DistSquared2D(Officer,Previous))
        {
            Officer=At;
            HeldAt=Now;
        }
    }
    void Resolve(const ACharacter& Player, FMinimalViewInfo& View, float Dt, bool bAim);

private:
    uint64 Frame = 0;
    float Lift = 0.f;
    float Pull = 0.f;
    double LoggedAt = -10.;
    double HeldAt=-10., ReportedAt=-10.;
    float SideView=0.f;
    FVector Officer=FVector::ZeroVector;
    FVector Previous = FVector::ZeroVector;
};
