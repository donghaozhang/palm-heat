#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarPart.generated.h"

class APalmVehicle;

// What a car is made of. Whether something hides a part the renderer asks of the frame before. When a post, a wall or another car went by just before the lens it hid the whole of a door or
// a wheel; in the first frame after it that part was still left out, and one looked through the car. A part that stays is not asked for: it is drawn whenever it is in the picture.
UCLASS()
class GULFPROTOTYPE_API UPalmCarPart : public UStaticMeshComponent
{
    GENERATED_BODY()
public:
    /** True when that is new: the renderer takes the part in anew then. */
    bool Stay(bool bWants);
    bool Stays() const { return bStays; }

    virtual FPrimitiveSceneProxy* CreateStaticMeshSceneProxy(Nanite::FMaterialAudit& NaniteMaterials, bool bCreateNanite) override;

private:
    bool bStays = false;
};

// Only one car has it at a time, and only while a camera is within some metres of it: the one he sits in, gets into or out of, or stands beside. All others, and everything else, are asked for as before.
// palm.CarStays 0 = nobody, as before.
UCLASS()
class GULFPROTOTYPE_API UPalmCarStays : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarStays, STATGROUP_Tickables); }

private:
    TWeakObjectPtr<const APalmVehicle> His, Told;           // the one he has to do with, and the one whose parts stay
    TArray<TWeakObjectPtr<UPalmCarPart>> Parts;
    FVector EyeWas = FVector::ZeroVector;
    double NextLook = 0.;

    const APalmVehicle* Whose(const UWorld& World) const;
};
