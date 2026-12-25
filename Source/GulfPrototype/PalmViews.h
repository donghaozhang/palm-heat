#pragma once

// The pictures in the window: the player's own and, while a film camera has the other half of it, that one's too. Whatever is laid out for an eye has to know of both.
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

namespace PalmViews
{
struct FPicture
{
    FVector At = FVector::ZeroVector, Ahead = FVector::ForwardVector;
    double Half = .4363;                    // half of the angle it is wide, in radians

    bool Has(const FVector& Point) const { const FVector To = Point - At; return (To | Ahead) > To.Size() * FMath::Cos(FMath::Min(Half * 1.15, 1.5)); }
};

// The player's own is the first of them. How many there are: none before he looks through a camera.
inline int32 Of(const UWorld& World, FPicture (&Out)[2])
{
    int32 Count = 0;
    for (FConstPlayerControllerIterator It = World.GetPlayerControllerIterator(); It && Count < 2; ++It)
    {
        const APlayerController* const PC = It->Get();
        if (!PC || !PC->PlayerCameraManager || !PC->GetLocalPlayer()) continue;
        Out[Count].At = PC->PlayerCameraManager->GetCameraLocation();
        Out[Count].Ahead = PC->PlayerCameraManager->GetCameraRotation().Vector();
        Out[Count].Half = FMath::DegreesToRadians(FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 5., 140.) * .5);
        ++Count;
    }
    return Count;
}

// From where a thing at Point is looked at, if there is one that can face only one way: from the picture that has it, and from the nearer one if both have it or neither.
inline FVector EyeOn(const UWorld& World, const FVector& Point, const FVector& Else)
{
    FPicture Seen[2];
    const int32 Count = Of(World, Seen);
    if (Count < 2) return Count ? Seen[0].At : Else;
    const bool bFirst = Seen[0].Has(Point), bSecond = Seen[1].Has(Point);
    return Seen[bFirst != bSecond ? (bFirst ? 0 : 1) : FVector::DistSquared(Seen[0].At, Point) <= FVector::DistSquared(Seen[1].At, Point) ? 0 : 1].At;
}
}
