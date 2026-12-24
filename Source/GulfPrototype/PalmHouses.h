#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmHouses.generated.h"

class UBodySetup;
class UPrimitiveComponent;
class UStaticMeshComponent;

// The rows of houses along the outer streets were made to be looked at from afar: they have no body, and he walked and drove through their walls, shop windows and all. Here every house
// that stands on the ground, is seen and stops nothing gets one. It is the shape that is drawn, a few hundred triangles; a box only where the game was packed without them. It stops
// people, cars, bullets, the camera and whoever looks for him.
// Done once while the picture is still black, and again when more of the map comes in.
//   palm.Houses 0   as before, at once: they stop nothing
UCLASS()
class GULFPROTOTYPE_API UPalmHouses : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }        // the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmHouses, STATGROUP_Tickables); }

private:
    bool Step();
    void Give(UStaticMeshComponent& House);
    void Take();

    struct FSetup { TWeakObjectPtr<UBodySetup> Setup; uint8 Was = 0; };
    TArray<FSetup> Setups;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Given;
    UPROPERTY(Transient) TObjectPtr<AActor> Holder;         // of the boxes
    FPalmBlack Black;
    int32 Level = 0, Actor = 0, Levels = -1, Looked = 0, Boxes = 0;
    double Ms = 0., LooksAt = 0.;
    bool bOn = false, bDone = false;
};
