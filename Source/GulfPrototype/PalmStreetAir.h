#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetAir.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

// What the air does in the street: paper and dry leaves slide along the kerb in the gusts and whirl up behind a car, and a few covers in the road steam.
// Only near the camera. palm.StreetAir 0 leaves both out, palm.StreetAir.Steam 0 the steam.
UCLASS()
class GULFPROTOTYPE_API UPalmStreetAir : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStreetAir, STATGROUP_Tickables); }

    /** Strews all the paper on the ground before the camera and lets a gust go, for a look at it. */
    void Try();

private:
    static constexpr int32 Kinds = 4, Puffs = 9, Plumes = 2;
    struct FScrap
    {
        FVector At = FVector::ZeroVector, V = FVector::ZeroVector, Way = FVector::ForwardVector;
        FRotator Turn = FRotator::ZeroRotator, Spin = FRotator::ZeroRotator;
        double Floor = 0., Slid = 0.;
        float Size = 1.f, Grown = 0.f, Light = 1.f;         // Light: how little wind it needs
        bool bHome = false, bAir = false, bMoves = false;
    };
    struct FPlume { int32 Vent = INDEX_NONE; float Level = 0.f; };

    void Clear();
    bool Build();
    bool Home(FScrap& Scrap, const FVector& Eye, const FVector& Ahead, bool bShown);
    enum class EBelow : uint8 { Nothing, Ground, Wall };
    EBelow Below(const FVector& At, double Down, double& Z) const;
    bool Ground(const FVector& At, double& Z) const { return Below(At, 260., Z) == EBelow::Ground; }
    void Stir(double Now, const FVector& Eye);          // cars and blasts
    void Drift(FScrap& Scrap, float Dt, double Now, float Damp);
    void Steam(float Dt, double Now, const FVector& Eye);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Cloud;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Covers;
    TArray<FScrap> Scraps;              // by kind
    FPalmBlack Black;
    FPalmSwarm Swarms[Kinds];
    TArray<FVector> Vents;
    FPlume Plume[Plumes];
    TArray<FTransform> CloudAt;
    FRandomStream Dice{63};
    uint32 Heard = 0;
    double Began = -1., StirAt = 0., ChooseAt = 0., GustUntil = 0.;
    int32 Step = 0, HomeNext = 0, FloorNext = 0;
    bool bReady = false, bFailed = false, bSteams = false, bCrumpled = false;
};
