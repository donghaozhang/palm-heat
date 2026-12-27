#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace PalmPierArms
{
    // The counter, first person, third person and wheel all read one silhouette.
    bool Profile(int32 Slot, TArray<FVector2f>& Outline);
    UStaticMesh* Find(const FString& Asset);
    const TCHAR* Key(int32 Slot);
    const TCHAR* Label(int32 Slot, bool Chinese);
    const TCHAR* MeshId(int32 Slot);
    const TCHAR* ClassId(int32 Slot);
    double SightHeight(int32 Slot);
}
