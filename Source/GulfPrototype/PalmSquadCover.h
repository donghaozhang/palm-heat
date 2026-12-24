#pragma once

#include "CoreMinimal.h"

class AActor;
class UWorld;

/** Behind a car that stands: he crouches at Duck, where it hides him, and steps out to Peek, beyond its end, to shoot. */
struct FPalmCover
{
    FVector Duck = FVector::ZeroVector, Peek = FVector::ZeroVector;
    TWeakObjectPtr<AActor> Behind;
    double Score = 0.;
};

namespace PalmSquadCover
{
    bool On();                      // palm.Squad.Cover
    /** The best three within Reach of Near against somebody at Him, the best first. Only reckoned: whoever takes one looks whether there is a wall. */
    void Find(const UWorld& World, const FVector& Him, const FVector& Near, const FVector& From, double Reach, TArray<FPalmCover>& Out);
    /** It still stands there and still is between the two. */
    bool Holds(const FPalmCover& Cover, const FVector& Him);
    /** Whether a car stands on this place, or so near that nobody fits. */
    bool IsCar(const UWorld& World, const FVector& Place);
}
