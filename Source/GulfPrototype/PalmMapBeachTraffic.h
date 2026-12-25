#pragma once

#include "CoreMinimal.h"

THIRD_PARTY_INCLUDES_START
#include "ph/TrafficGraph.h"
THIRD_PARTY_INCLUDES_END

class UWorld;

namespace PalmBeachTraffic
{

    GULFPROTOTYPE_API void Begin(UWorld& World);
    GULFPROTOTYPE_API void End();

    GULFPROTOTYPE_API bool Active();

    GULFPROTOTYPE_API FVector JunctionCentre(int32 J);
    GULFPROTOTYPE_API bool IsBend(int32 J);
    // Traffic lights hang there. When they show what: PalmLightPlan.h.
    GULFPROTOTYPE_API bool HasLights(int32 J);
    // Centimetres from the middle of a crossing to the line where the cars stop.
    GULFPROTOTYPE_API double Reach(int32 J);
    // Whoever comes along the street that runs this way has the right of way there: it is the one that goes on beyond the crossing, and of two that do, the avenue.
    GULFPROTOTYPE_API bool IsMain(int32 J, const FVector2D& Way);
    // Centimetres from the middle of the lane that runs this way here to the kerb on its right. 0: no such lane.
    GULFPROTOTYPE_API double KerbRoom(const FVector& At, const FVector& Way);
    // Some rounds go straight on at crossings: then the drivers need the manners that go with it. As it was when the session began.
    GULFPROTOTYPE_API bool GoesThrough();

    GULFPROTOTYPE_API int32 LaneCount();
    GULFPROTOTYPE_API const ph::traffic::GraphLane& Lane(int32 Id);
    GULFPROTOTYPE_API bool HeavyOk(int32 LaneId);

    GULFPROTOTYPE_API uint64 CircuitMask(const TArray<FVector>& Corners, bool& bOutClosed);

    GULFPROTOTYPE_API int32 LaneOfMask(uint64 Mask, int32 K);
    GULFPROTOTYPE_API int32 CountOfMask(uint64 Mask);

    GULFPROTOTYPE_API bool Circuit(bool bHeavy, int32 Index, TArray<FVector>& OutRoute, FString& OutName);

    // The ways round one block each: the cars that go with the player are shared out over these. None where the table has none, or with palm.Traffic.Beach.Follow 0.
    GULFPROTOTYPE_API int32 RoundCount();
    GULFPROTOTYPE_API const TArray<FVector>& RoundCorners(int32 Which);
    GULFPROTOTYPE_API const FString& RoundName(int32 Which);
    // How many out of so many cars belong on each while he is there: most round his own block, some everywhere.
    GULFPROTOTYPE_API TArray<float> RoundShares(const FVector& Him, int32 Cars);

    GULFPROTOTYPE_API float HeavyShare();

    GULFPROTOTYPE_API ph::Vec3 PlayerStart();
    GULFPROTOTYPE_API float RoadZ();

    GULFPROTOTYPE_API bool Hidden(const UWorld& World, const FVector& Camera, const FVector& Point);

    GULFPROTOTYPE_API bool RoadUnder(bool bFloorFound, double FloorZ);

    GULFPROTOTYPE_API bool OnCarriageway(double X, double Y, double* OutOutsideCm = nullptr);

    GULFPROTOTYPE_API void Watch(uint32 Id, const FString& Name, const FVector* Wheels, const float* SupportZ, int32 Count, float StillSeconds, double Clock,
        const FVector& At, const FVector& Forward, const FVector2D& HullHalf);

    GULFPROTOTYPE_API void Summary(double Clock, int32 Woken, int32 Asleep, int32 Made);

    GULFPROTOTYPE_API FString Describe();
}
