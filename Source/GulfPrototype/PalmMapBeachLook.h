#pragma once

#include "CoreMinimal.h"

class ULevel;
class UWorld;

struct GULFPROTOTYPE_API FPalmBeachLook
{

    static void NightShown(UWorld& World, ULevel* NightLevel, const FString& NightPath);

    static void NightGone(UWorld& World);

    // From the sunny look straight to the ini's Dark one, without a black picture; false when there is none, or it is dark already.
    static bool GoDark(UWorld& World);

    static FString Status(const UWorld* World);
    static bool IsReferenceDay(const UWorld* World);
    // After sundown: the ini's Dark look is on.
    static bool IsReferenceNight(const UWorld* World);
};
