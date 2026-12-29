#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UStaticMeshComponent;

// Assets are optional on older cooks. A missing or damaged kit leaves its parking bay free.
namespace PalmCalima
{
inline constexpr int32 Parts = 12;
// The twelve ordinary pieces keep their original indices. One fastback
// can also carry a retractable blade and its two linked swing arms.
inline constexpr int32 BladePart = Parts, LinkPart = Parts+1, MaxParts = Parts+2;
struct FPackage
{
    // Body, two doors, four wheels, steering wheel, four stationary brake calipers.
    UStaticMesh* Mesh[MaxParts]{};
    FVector Hinge[MaxParts]{};
};

inline constexpr const TCHAR* ElectricModels[] = {TEXT("Cybertruck"),TEXT("SU7"),TEXT("ModelS")};
bool Electric(const FString& Id);
bool Available(const FString& Id=FString());
void Prepare(const FString& Id=FString());
bool Assemble(UObject* Owner, FPackage& Out, const FString& Id=FString());
void Indicator(UStaticMeshComponent* Body, const FLinearColor& Signal);
void Drive(UStaticMeshComponent* Body, TConstArrayView<TObjectPtr<UStaticMeshComponent>> Wheel,
           TConstArrayView<TObjectPtr<UStaticMeshComponent>> Detail, float Steer, bool bStop, bool bRunning, bool bElectric=false);
/** Rain and daylight for one that is parked: it does not tick, so nobody drives it. */
void Refresh(UStaticMeshComponent* Body);
}
