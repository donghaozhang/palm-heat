#pragma once

#include "CoreMinimal.h"
#include "PalmPed.h"

class AGulfCharacter;
class APalmPed;
class APawn;
class APlayerController;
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

    // The free strips one by one: both ends on the ground, and how far one can keep from the middle. After those of the pavements come short ways on the sand.
    int32 StripCount();
    bool Strip(int32 Which, FVector& OutFrom, FVector& OutTo, float& OutHalf, bool& bOutSand);

    // Every free strip that comes nearer to a place than so many cm: its ends and its nearest point on the ground, half of its width, and how far away it is.
    struct FStretch { int32 Id = 0; FVector From = FVector::ZeroVector, To = FVector::ZeroVector, Near = FVector::ZeroVector; double Half = 0., Away = 0.; };
    void Stretches(const FVector& At, double Most, TArray<FStretch, TInlineAllocator<16>>& Out);

    // One of the people who walk far off, where the player does not look, goes on from this place on the ground instead, a woman for a woman if there is one. False: nobody can, or the place is not free.
    bool TakeOver(UWorld* World, const FVector& Ground, const FVector& Way, bool bWoman);
    // The same, but it works near the end of a way as well, and tells who has come. He must be out of sight and at least Away from the eye. bAny: rather a man for a woman than nobody.
    APalmPed* StandIn(UWorld* World, const FVector& Ground, const FVector& Way, bool bWoman, double Away, bool bAny);

    // How fast he goes, and where to. A car is moved without a movement component, so only the car itself knows.
    FVector Going(const APawn& Him);

    // Where the next picture is taken from. A camera that films stands there already; the camera manager follows it only after the world has ticked. False: there is no camera.
    bool View(const APlayerController& PC, FVector& OutAt, FRotator& OutWay, float& OutFov);

    // Tells when another film camera takes over, or the same one stands somewhere else all at once: a few steps aside, or a third of a right angle round. His own camera never counts, for it may
    // jump when a wall comes too near, and then he would see people appear. Who wants to know keeps one of these and asks it once a tick.
    class FCutWatch
    {
    public:
        bool Jumps(const APlayerController& PC, double DeltaSeconds);
    private:
        FVector At = FVector::ZeroVector, Way = FVector::ForwardVector;
        bool bKnown = false;
    };

    // For a film: whoever is missing in the picture there is comes into it at once, as after a cut.
    void FillAgain();

    // Whether no house stands between him, or a camera beside him, and a place on the ground, wherever he looks just now. One ray; always true with palm.Walk.Front 0 and on the other maps.
    bool InFront(const UWorld* World, const FVector& Ground);

    // Whether the player sees somebody who stands there: the middle of his body, or his head, or a shoulder. Nine rays when it is before the camera.
    bool InSight(const UWorld* World, const FVector& Body);

    void RosterEnded(UWorld* World, int32 Total);

    void PlacePickups(UWorld* World);

    void Tick(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, const AGulfCharacter* Hero, float DeltaSeconds);
}
