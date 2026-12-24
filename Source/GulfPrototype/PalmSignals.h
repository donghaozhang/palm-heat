#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSignals.generated.h"

class ULevel;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The traffic lights of the city shine: green, amber and red for the cars, and white or a blinking orange for people on foot. When which one is on
// stands in PalmLightPlan.h, where the cars ask, too. A pole is known by its slots Red, Amber and Green. palm.Signals 0 gives the poles their own paint back.
UCLASS()
class GULFPROTOTYPE_API UPalmSignals : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSignals, STATGROUP_Tickables); }

private:
    enum ELamp : int32 { Red, Amber, Green, Walk, Lights };
    struct FPole
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        int32 Slot[Lights] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
        TWeakObjectPtr<UMaterialInterface> Was[Lights];         // null: the mesh's own
        int32 Axis = 0;                                         // the cars it is for drive along X (0) or Y (1) of the map
    };
    struct FSearch { TWeakObjectPtr<ULevel> Level; int32 Next = 0; };

    void LevelAdded(ULevel* Level, UWorld* World);
    void Look();                        // through a part of the actors
    void Take(UStaticMeshComponent& Part);
    bool Make(UMaterialInterface* Lamp);       // false: that lamp does not shine
    void Wear(FPole& Pole);
    void GiveBack();
    void Show(bool bAll);

    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Paint;       // by Axis * Lights + light
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Own;        // what the poles wore before: nobody else may hold it while they wear ours
    FPalmBlack Black;
    TArray<FPole> Poles;
    TArray<FSearch> Searches;
    TMap<TWeakObjectPtr<const UStaticMesh>, bool> Known;
    FDelegateHandle Added;
    double ShowAt = 0., LookSeconds = 0.;
    int32 Shown[2] = {-1, -1};          // by axis: the light, and how the people's is
    float Bright = -1.f;
    int32 Looked = 0;
    bool bOn = false, bWorn = false, bSay = false;
};
