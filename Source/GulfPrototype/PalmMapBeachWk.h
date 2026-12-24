#pragma once

#include "CoreMinimal.h"
#include "PalmPed.h"

class AGulfCharacter;
class APalmPed;
class UWorld;

namespace PalmBeachWalk
{

    void Begin(UWorld* World);

    void End();

    bool Active();

    bool Ready(UWorld* World);

    bool Hurry(UWorld* World, int32 NextIndex);

    bool Makes(int32 I);

    EPalmRole RoleFor(int32 I);

    void RosterSpot(int32 I, EPalmRole Role, FVector& P, FVector& Along);

    void Made(int32 I, EPalmRole Role, APalmPed* Ped);

    float Extent(const FVector& Home, float Own);

    // The free straight way along the pavement that begins or ends nearest to a place, none of those in Not. False: none within sixty metres.
    bool WayNear(const FVector& At, const TArray<int32>& Not, int32& OutId, FVector& OutNear, FVector& OutEnd);

    // The point of the pavements' free strips nearest to a place, and the way the strip goes there. False: none within so many cm.
    bool StripNear(const FVector& At, double Most, FVector& OutPoint, FVector& OutWay);

    // Some point of a free strip that far from a place, another one for every Dice.
    bool StripPoint(const FVector& Round, double Least, double Most, uint32 Dice, FVector& OutPoint, FVector& OutWay);

    // Whether the player sees somebody who stands there: the middle of his body, or his head, or a shoulder. Nine rays when it is before the camera.
    bool InSight(const UWorld* World, const FVector& Body);

    void RosterEnded(UWorld* World, int32 Total);

    void PlacePickups(UWorld* World);

    void Tick(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, const AGulfCharacter* Hero, float DeltaSeconds);
}
