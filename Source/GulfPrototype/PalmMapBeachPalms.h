#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PalmMapBeachPalms.generated.h"

class UBodySetup;
class ULevel;
class UStaticMeshComponent;
class UWorld;

UCLASS()
class GULFPROTOTYPE_API UPalmTrunkShape : public UPrimitiveComponent
{
    GENERATED_BODY()
public:
    UPalmTrunkShape();
    virtual UBodySetup* GetBodySetup() override { return Setup; }
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

    UPROPERTY(Transient) TObjectPtr<UBodySetup> Setup;
    FBox LocalBox = FBox(ForceInit);
};

UCLASS()
class GULFPROTOTYPE_API UPalmMapBeachPalms : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Status(const UObject* WorldContext);

    static bool WallForCar(AActor& Car, FHitResult& Hit, const FVector& Fall);

    /** A string of small lights that is wound round a listed palm. It has the palm's own place. */
    struct FWound { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Kind = 0; };
    const TArray<FWound>& Wound() const { return Strings; }
    /** A place on the bark of a listed kind, in the palm's own space: how high, how far round in turns, and how much further out. */
    static FVector Bark(int32 Kind, double High, double Turn, double Out);
    static int32 Number(int32 Kind);                    // what the kind's name ends with
    float WindStops() const { return WindFar.X; }       // how far from the camera the palms stand still, in centimetres; 0 = nowhere

private:
    struct FPalm
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        TWeakObjectPtr<UPalmTrunkShape> Shape;
        int32 Kind = 0;
        int32 Row = INDEX_NONE;
        uint8 CollisionWas = 0;
    };

    void LevelAdded(ULevel* Level, UWorld* World);
    void Look(ULevel* Level);
    void Put(FPalm& Palm, bool bOurs);
    void PutAll(bool bOurs);
    void MakeKinds();
    void Summary(const TCHAR* Why);
    void Draw(UWorld& World, int32 Mode);
    FString Kinds() const;

    UPROPERTY(Transient) TArray<TObjectPtr<UBodySetup>> Setups;
    TArray<FBox> Boxes;
    TArray<int32> PerKind;
    TArray<FPalm> Palms;
    TSet<FObjectKey> Seen;
    TArray<bool> RowMatched;
    TArray<TArray<TArray<FVector>>> PackRings;
    TArray<bool> PackRingsTried;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Leaves;
    TArray<FWound> Strings;
    FVector2f WindFar = FVector2f::ZeroVector;      // up to where the wind moves the palms, and what is lower; 0 = however far
    FDelegateHandle AddedHandle;
    bool bBegun = false, bSummaryDue = false, bOursNow = true;
    int32 Levels = 0, Ticks = 0, Calm = 0, Summaries = 0, Unlisted = 0, FoliagePalms = 0, Pieces = 0, PiecesFailed = 0;
    int32 CarWalls = 0;
    double Began = 0., LookSeconds = 0., CarWallLine = -10.;
};
