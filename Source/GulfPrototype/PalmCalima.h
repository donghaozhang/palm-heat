#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

// Assets are optional on older cooks. A missing or damaged kit leaves its parking bay free.
namespace PalmCalima
{
inline constexpr int32 Parts = 12;
struct FPackage
{
    // Body, two doors, four wheels, steering wheel, four stationary brake calipers.
    UStaticMesh* Mesh[Parts]{};
    FVector Hinge[Parts]{};
};

bool Available();
void Prepare();
bool Assemble(UObject* Owner, FPackage& Out);
void Drive(UStaticMeshComponent* Body, TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel,
           TConstArrayView<TObjectPtr<UStaticMeshComponent>> Detail, float Steer, bool bStop, bool bRunning);
/** Rain and daylight for one that is parked: it does not tick, so nobody drives it. */
void Refresh(UStaticMeshComponent* Body);
}
