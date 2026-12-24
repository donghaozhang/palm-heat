#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSolid.generated.h"

class UPrimitiveComponent;
class UStaticMeshComponent;

// Is what one sees there, and is nothing there that one does not see? A question for the log, asked with
//   palm.Solid.Scan [metres]     round him (150), as far as 15 m beside the paths people walk on
// It looks at every shape there and walks along the paths, a millisecond a frame, and writes down by kinds, the nearest to a path first:
//   open     it is seen, and he goes through it          hidden   it is not seen, and it stops him
//   big      its body is much larger than what is seen   hollow   a part of what is seen has no body
//   blocked  a path that something fixed closes          step     higher than he can step up          hole     no ground
// Nothing is changed by it, and it costs nothing as long as nobody asks.
UCLASS()
class GULFPROTOTYPE_API UPalmSolid : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual bool IsTickable() const override { return Stage != EStage::Rests; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSolid, STATGROUP_Tickables); }

    void Scan(float Metres);

private:
    enum class EStage : uint8 { Rests, Parts, Ways };
    enum EKind : uint8 { Open, Hidden, Big, Hollow, Blocked, StepUp, Hole, Kinds };
    struct FWay { FVector A, B; };
    struct FFound { FName What; EKind Kind; int32 Many = 0; double Off = 0.; FVector At, Size; };

    bool PartStep();
    bool WayStep();
    void Judge(const UPrimitiveComponent& Part, const FBox& Box, bool bSeen, bool bStops, FName What);
    void Compare(const UStaticMeshComponent& Part, const FBox& Box, double Off, FName What);
    double Nearest(const FBox& Box, double& Foot) const;
    void Found(EKind Kind, FName What, double Off, const FVector& At, const FVector& Size);
    void Tell();

    EStage Stage = EStage::Rests;
    FVector Him;
    double Reach = 0., Walked = 0., AllMs = 0., WorstMs = 0.;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
    TArray<FWay> Ways;
    TArray<FFound> Finds;
    TSet<FName> Compared;
    int32 Next = 0, NextOne = 0, Frames = 0, Looked = 0;
    FVector Stood;
    bool bStood = false;
};
