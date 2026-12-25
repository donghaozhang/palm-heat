#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDrips.generated.h"

class AActor;

// Rain that runs off what hangs over the pavement: it gathers along the hem of an awning, at the tiles of a roof and the edge of a canopy, falls, and jumps where it lands.
// Only from the few edges nearest to the camera, while it rains and for some time after. palm.Drips 0: none, as before.
UCLASS()
class GULFPROTOTYPE_API UPalmDrips : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmDrips, STATGROUP_Tickables); }

private:
    struct FEdge { FVector A, B; double Ground = 0.; int32 Places = 1; };       // Places: along it, where the water gathers
    struct FDrop { FVector At = FVector::ZeroVector; double Ground = 0.; float Waits = 0.f, Falls = 0.f; bool bOn = false; };
    struct FBit { FVector At = FVector::ZeroVector, Goes = FVector::ZeroVector; double Ground = 0.; bool bOn = false; };

    void Clear();
    void Gather();                      // all edges there are; again when a street has been put up anew
    void Choose(const FVector& Near);
    void Move(float DeltaSeconds, float Runs, const FVector& Eye);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;
    FPalmSwarm Swarm;
    TArray<FEdge> Edges;
    TArray<int32, TInlineAllocator<8>> Best;
    TArray<FDrop> Drops;
    TArray<FBit> Bits;
    uint64 Seen = 0;                    // which streets Edges are of
    double LooksAt = 0.;
    int32 NextBit = 0;
    float Shown = -1.f;                 // how bright the water is
    bool bRuns = false;
};
