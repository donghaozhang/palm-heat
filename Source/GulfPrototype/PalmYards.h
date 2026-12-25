#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "PalmYardFind.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmYards.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// Under the whole city lies one board of the engine's own template, in squares of grey, a metre and a half below the streets, and wherever the map has nothing on it one
// saw that board: behind the long walls at the end of the city there was a pit a hundred metres long. While the game starts this feels its way along those walls, finds
// the lots that are empty, and fills each up to the pavement with yards: the pool of a motel, a painted ball court, a car park, a garden (PalmYardPlan.h). The board
// itself becomes the ground it would be there, sand and gravel and dry grass. Nothing is written down of where that is.
//   palm.Yards 0   as before, at once: the pit and the grey squares
UCLASS()
class GULFPROTOTYPE_API UPalmYards : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmYards, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Feels, Plans, Builds, Stands };
    struct FStock;                                          // what is made in the background
    struct FBoard { TWeakObjectPtr<UStaticMeshComponent> Is; FBox Box = FBox(ForceInit); };
    struct FLot { FTransform At; double Long = 0., Hand = -1.; FVector Pool = FVector::ZeroVector; };

    void Clear();
    bool Step();                        // the next one; true when it is done or has to wait
    bool Look();                        // for the board, and for plants of the map to borrow
    bool Ground(const FVector& At, double& Height) const;           // anything there but the board
    void Start();                       // off with the lots to the background
    bool Raise();                       // one piece
    void Skins();
    UStaticMeshComponent* Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bShade, bool bSolid = false);
    void Park(int32 Which, const FTransform& At);
    void Grow(TConstArrayView<TObjectPtr<UStaticMesh>> Kinds, bool bPalm);
    void Wild(bool bOurs);              // the board
    void Show(bool bShow);
    void Light();
    void Keep();                        // while they stand

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Wastes;   // on the boards, one for each of them
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Water;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Wire;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Were;       // on the boards, for each of them; null for the map's own
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Palms;             // of the map, the lowest kinds first
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Bushes;
    TArray<FBoard> Boards;
    FPalmYardFind Find;
    TArray<FLot> Lots;
    struct FLamp { TWeakObjectPtr<UPointLightComponent> Is; FVector At; float Power = 0.f; };
    TArray<FLamp> Lamps;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    TArray<UE::Tasks::FTask> Jobs;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 Lot = 0, Next = 0, Yards = 0, Cars = 0, Plants = 0, Tris = 0, Levels = 0, Tries = 0;
    float DarkWas = -1.f, WetWas = -1.f, RainWas = -1.f;
    double LooksAt = 0., Seconds = 0.;
    bool bShown = true, bNew = false, bPool = false;
};
