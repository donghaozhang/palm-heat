#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmGrounding.generated.h"

class AActor;
class ACharacter;
class APalmVehicle;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;

// Where neither the sun nor a lamp with a shadow reaches, in the shade, at dusk, in an alley, people and cars seemed to float a hand above the road. So close to where a shoe or a tyre
// touches the ground, and under the floor of a car, the ground is darker: a soft patch painted on it, without a light and without a shadow map. Only near by.
// It needs /Game/PalmDetail/M_PalmContact; without it there is one line in the log and nothing else. palm.Grounding 0 = none of it.
UCLASS()
class GULFPROTOTYPE_API UPalmGrounding : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmGrounding, STATGROUP_Tickables); }

    FString Status() const;

private:
    struct FWalker { TWeakObjectPtr<ACharacter> Who; int32 Bones[4] = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE }; float Age = 0.f; };       // ankle and ball of the left foot, then of the right

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShoeSkin;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Shoes;     // two for each walker
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Floors;    // one for each car, carried by it
    TArray<FWalker> Walkers;
    TArray<TWeakObjectPtr<APalmVehicle>> Cars;
    TArray<FVector4> Shown;                         // where the patch of each shoe lies, and how big it is
    TArray<TWeakObjectPtr<ACharacter>> Clean;       // told not to take the patch on their own shoes,
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Told;       // with these of their parts; told otherwise when it is over
    double NextLook = 0., NextLine = 0.;
    float Slow = 0.f, DeepShown = -1.f, BounceWas = -1.f;       // BounceWas: the renderer's own number, while ours is in its place
    int32 Assigned = 0;
    bool bTried = false;

    bool Make(UWorld& World);
    void Off();
    void PickPeople(const UWorld& World, const FVector& Eye, const FVector& Ahead, int32 Most);
    void PickCars(const UWorld& World, const FVector& Eye, const FVector& Ahead, int32 Most);
    bool PutUnder(APalmVehicle& Car, int32 Place);
    void Step(int32 Place);
    void Corners(bool bOurs);
};
