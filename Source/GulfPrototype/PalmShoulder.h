#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmShoulder.generated.h"

class ACharacter;
class AStaticMeshActor;
class UPrimitiveComponent;
class UStaticMeshComponent;
struct FHitResult;
struct FPalmBeachPropRow;

// A chair is no wall. What a grown man can move of the things on a pavement gives way when he walks into it: at a walk it is pushed aside, at a run it flies, a table is shoved a few steps
// and takes some of his pace. So it does for anybody else who runs, or who gets no further. What it is thrown against comes loose as well, and it is heard when it lands.
// UPalmBeachPropsKeeper knows the pieces with their weights and makes bodies of them, as it does for a car; UPalmWorldDebris lets them come to rest and puts them back when nobody
// looks. This class only listens to what people run into: nothing is asked of the world from frame to frame.
//   palm.Shoulder 0         as before: whatever stands there is a wall to everybody on foot
//   palm.Shoulder.Chain 0   a thing that is thrown moves nothing else and makes no sound
UCLASS()
class GULFPROTOTYPE_API UPalmShoulder : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmShoulder, STATGROUP_Tickables); }

private:
    struct FBump                    // somebody ran into a piece
    {
        TWeakObjectPtr<ACharacter> Who;
        TWeakObjectPtr<UStaticMeshComponent> Part;
        FVector At, Pace;           // where, and how he went before it stopped him
        bool bPressed = false;      // he stood against it and pushed
    };
    struct FStart                   // a body that moves off in the next frame
    {
        TWeakObjectPtr<AStaticMeshActor> Body;
        FVector Velocity, Spin;
    };
    struct FBody                    // one that is listened to, until it lies
    {
        TWeakObjectPtr<AStaticMeshActor> Body;
        double Since = 0., Heard = 0.;
        int32 Deep = 0;             // how many knocks away from whoever began it
    };
    struct FKnock                   // a body flew against a piece that still stands
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        FVector At, Go;
        int32 Deep = 0;
    };
    struct FPress { TWeakObjectPtr<UStaticMeshComponent> Part; double Since = 0., Last = 0.; };

    UFUNCTION() void OnBump(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit);
    UFUNCTION() void OnFlies(UPrimitiveComponent* Mine, AActor* Other, UPrimitiveComponent* Theirs, FVector Impulse, const FHitResult& Hit);
    void Turn(bool bTo);
    void Listen();
    void Watch(AStaticMeshActor* Body);
    void Give(const FBump& Bump);
    void Pass(const FKnock& Knock);
    void Sound(const FVector& At, const FPalmBeachPropRow& Row, float Pace) const;

    TArray<FBump> Bumps;
    TArray<FStart> Starts;
    TArray<FKnock> Knocks;
    TArray<FBody> Flying;
    TMap<TWeakObjectPtr<ACharacter>, FPress> Presses;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> NoStep;        // nobody climbs these by walking on, as long as it is on
    FDelegateHandle Loose;
    bool bOn = false;
    int32 Pieces = 0, Given = 0, Passed = 0, Deep = 0;
    int32 Lately = 0;               // so many were knocked on in this second
    double LooksAt = 0.;
};
