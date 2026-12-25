#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmHedge.generated.h"

class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FHitResult;

// A hedge is no wall to a car that comes fast. It goes through: what is left of the hedge stands on both sides of a gap as wide as the car, crushed twigs lie in between, lumps of it are
// thrown ahead and leaves come down for some seconds. It takes a good part of the pace, a high one more than a low one. A slow car is held as before, and so is everybody on foot, but not in
// the gap. When nobody has been near for a while, the hedge has grown again. Nothing is done here as long as every hedge stands. The leaves are lent to the bushes as well, see PalmShrub.
//   palm.Hedge 0   as before: a wall to every car; what is broken stands again at once
UCLASS()
class GULFPROTOTYPE_API UPalmHedge : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual bool IsTickable() const override { return Broken.Num() > 0 || Falling > 0; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmHedge, STATGROUP_Tickables); }

    /** Whether the car goes on, for what it met was a hedge and it came fast enough. Share: how much of its pace across the hedge that takes, 0 to 1. */
    static bool Through(const FHitResult& Hit, const FVector& Velocity, float ClosingCm, AActor& Car, float& Share);

    /** Some leaves off something green, which stands at Foot and which a car ran into. None with palm.Hedge 0. */
    void Shed(const FVector& Foot, double High, double Wide, const FVector& Way, double Pace, int32 Count);
    /** Those of them that are within Round of At are gone. */
    void Sweep(const FVector& At, double Round);

private:
    struct FBroken
    {
        TArray<TWeakObjectPtr<UStaticMeshComponent>, TInlineAllocator<2>> Were;       // the map's own, out of sight as long as this is here; more than one where they stand on each other
        TArray<uint8, TInlineAllocator<2>> Collided;
        TWeakObjectPtr<AActor> Holder;
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Lumps;
        FVector At;
        double Since = 0., Last = 0.;           // Last: a car went through once more
        bool bLie = false;                      // the lumps have come to rest
    };
    struct FLeaf { FVector At, V, Axis; float Angle, Turn, Size, Ground, Sway; bool bShed; };

    bool Break(const FHitResult& Hit, const FVector& Velocity, AActor& Car, float& Share);
    void Cut(UStaticMeshComponent& Was, FBroken& Into, const FVector& Way, const FVector& From, double HalfWide, double Pace, FVector& Middle, double& Gap, int32& Left);
    UStaticMeshComponent* Piece(const UStaticMeshComponent& Like, AActor& Holder, const FTransform& At) const;
    void Scatter(const FVector& Middle, const FVector& Way, double Pace, double Gap, double High, double Ground);
    void Throw(const FVector& Middle, const FVector& Way, double Pace, double Gap, double High, double Ground, int32 Count, bool bShed);
    void Grow(int32 I);
    void Ready();

    TArray<FBroken> Broken;
    UPROPERTY(Transient) TObjectPtr<AActor> LeafHolder;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> LeafShape;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> LeafPaints;
    FPalmSwarm Swarm;
    TArray<FLeaf> Leaves;
    int32 NextLeaf = 0, Falling = 0, Times = 0;
    double LooksAt = 0.;
};
