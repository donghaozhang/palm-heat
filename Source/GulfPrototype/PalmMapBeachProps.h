#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Engine/TimerHandle.h"
#include "Templates/Function.h"
#include "PalmMapBeachProps.generated.h"

class AActor;
class AStaticMeshActor;
class UBoxComponent;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UWorld;
struct FHitResult;

struct FPalmBeachPropRow
{
    FName Mesh;
    FName Label;
    int32 Class = 0;
    float Kg = 0.f;
    int32 Level = 1;
    bool bRides = false;
    bool bCanopy = false;

    int32 Start = 0;

};

/** A piece of the street has come loose and is a body now, whoever or whatever did it. */
DECLARE_MULTICAST_DELEGATE_OneParam(FPalmBeachLoose, AStaticMeshActor*);

struct FPalmBeachPropStanding
{
    TWeakObjectPtr<UStaticMeshComponent> Part;
    FVector Foot = FVector::ZeroVector;
    int32 Class = 0;
    float Kg = 0.f;
    FName Label;
};

UCLASS()
class GULFPROTOTYPE_API UPalmBeachPropsKeeper : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Status(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Loose(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Kinds(const UObject* WorldContext);

private:
    friend struct FPalmBeachProps;
    struct FOut
    {
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Parts;
        TArray<uint8> CollisionWas;
        FTransform Home;
        FName Label;
        double At = 0.;
    };
    struct FPiece
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        int32 Row = 0;
    };
    const FPalmBeachPropRow* RowOf(const UStaticMesh* Mesh) const;
    void Begin();
    void FindPieces();
    void LookEarly();
    void Fold();
    UStaticMeshComponent* CarrierOf(const UStaticMeshComponent* Part) const;
    void OnTop(const UStaticMeshComponent* Carrier, TArray<UStaticMeshComponent*>& Riders, TArray<UStaticMeshComponent*>& Standing, int32 Depth) const;
    AStaticMeshActor* Loosen(UStaticMeshComponent* Part, const FPalmBeachPropRow& Row, bool bTakeWhatStandsOnIt, TArray<AStaticMeshActor*>* Others);
    void Hide(UStaticMeshComponent* Part, FOut& Out);
    void Sweep();
    int32 GiveWay(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle);

    TMap<FName, int32> ByMesh;
    TSet<FName> Asked;          // shapes the table does not name, and that were looked at
    TArray<FPiece> Pieces;
    int32 PiecesLevels = -1, PiecesActors = -1;
    TMap<TWeakObjectPtr<AStaticMeshActor>, FOut> OutOfPlace;
    bool bBegun = false;
    FTimerHandle EarlyTimer;
    int32 EarlyLooks = 0, CalmLooks = 0;
    int32 Given = 0, Stayed = 0, Back = 0, Blasted = 0, RidersTaken = 0, OnTopTaken = 0, Canopies = 0;
    double LookMs = 0.;

    float LastGiveKg = 0.f, LastGiveShare = 0.f;        // the share: what gave way does not go by its weight
    uint64 LastGiveFrame = 0;
    TWeakObjectPtr<const AActor> LastGiveBy;
    int32 LyingKnocked = 0, LyingPassed = 0, PacedByWeight = 0, InsideGiven = 0;
    bool bInside = false;
    FPalmBeachLoose OnLoose;
};

struct FPalmBeachProps
{

    static bool Record(const UWorld* World);

    static bool On(const UWorld* World);

    static int32 GiveWay(const FHitResult& Hit, const FVector& Velocity, float ClosingSpeedCm, AActor* Vehicle);

    static void StandingNear(UWorld* World, const FVector& Where, double ReachCm, TArray<FPalmBeachPropStanding>& Out, TArray<UPrimitiveComponent*>& NoShield);

    static AStaticMeshActor* Loosen(UWorld* World, const FPalmBeachPropStanding& Piece);

    /** What somebody on foot can move of it: the piece he ran into, or the one it lies on. No parasol, nothing that is screwed down, nothing heavier than that, nothing that is loose
        already. Null: he does not. Row: what it is, in any case. */
    static UStaticMeshComponent* Movable(const UWorld* World, UStaticMeshComponent* Met, float MostKg, const FPalmBeachPropRow*& Row);
    /** It becomes a body, and what stands on it becomes others. The piece itself is the first of them; none of them moves yet. */
    static bool LoosenAll(UWorld* World, UStaticMeshComponent* Part, TArray<AStaticMeshActor*>& Bodies);
    /** Every piece of the table that is in the world, unless there are as many as were known already. How many there are. */
    static int32 Each(UWorld* World, int32 Known, TFunctionRef<void(UStaticMeshComponent&, const FPalmBeachPropRow&)> Do);
    static FPalmBeachLoose* Loosened(const UWorld* World);

    static bool Owns(const AStaticMeshActor* Body);
    static bool HomeOf(const AStaticMeshActor* Body, FTransform& Home, FBoxSphereBounds& Local);
    static void PutBack(AStaticMeshActor* Body, double AfterSeconds);

    static bool Sunk(const AStaticMeshActor* Body);

    static FVector ClearLying(AActor* Vehicle, UBoxComponent* Hull, const FVector& From, const FVector& Step, const FQuat& Turn, const FVector& Velocity, float CarKg);

    static FVector PaceByWeight(const AActor* Vehicle, const FVector& N, float ClosingSpeedCm, const FVector& YieldImpulse, float CarKg);

    static bool GiveWayInside(const FHitResult& Hit, const FVector& Velocity, AActor* Vehicle, float CarKg, FVector& Lost);

    static float DentShare(const AActor* Vehicle, float CarKg, float FlatShare);
};
