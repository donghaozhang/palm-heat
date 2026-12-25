#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmCarWreck.generated.h"

class APalmVehicle;
struct FStaticMeshLODResources;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class USceneComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FMinimalViewInfo;

/** The parts of a car that a blow changes: UPalmCarWreck::MetalOf. */
struct FPalmCarMetal
{
    UStaticMeshComponent* Pieces[3] = {};           // the body, the left door, the right one
    TArray<UStaticMeshComponent*, TInlineAllocator<8>> Extras;
    USceneComponent* Model = nullptr;
    UBoxComponent* Hull = nullptr;
    FVector Size = FVector(450., 180., 140.);
    bool bBends = false;                            // it is a car of the pack
};

struct FPalmCarWreckOne
{
    enum EPart : uint8 { Main, Hood, BumperF, BumperR, LampL, LampR, Spoiler, RearPane, DoorL, DoorR, MirrorL, MirrorR, PaneL, PaneR, PartCount };
    struct FVert { FVector P = FVector::ZeroVector, N = FVector::UpVector, T = FVector::ForwardVector; float Sign = 1.f; FVector2f Uv[4]; FVector4f C = FVector4f(1.f, 1.f, 1.f, 1.f); };
    struct FTri { int32 V[3]; int32 Slot; };
    struct FPart
    {
        TArray<FVert> V;
        TArray<FTri> T;
        int32 Uvs = 1;
        TWeakObjectPtr<UStaticMeshComponent> Comp, From;
        TWeakObjectPtr<UStaticMesh> Source;
        FVector Offset = FVector::ZeroVector;
        FBox Box = FBox(ForceInit);
        bool bGone = false;
    };
    struct FDent { FVector C, Dir; double R, Depth; };

    TWeakObjectPtr<APalmVehicle> His;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Behind;
    TArray<double> BehindAt;
    FPart PartsOf[PartCount];
    TArray<FDent> DentList;
    double Depth = 0., Skew = -30., Tent = 0., Latch = 0., Nose = 235.;
    int32 Stage = 0;

    double TailDepth = 0., TailAt = -236.;
    int32 TailStage = 0;
    TMap<TWeakObjectPtr<USceneComponent>, double> TailCards;
    double BonnetTop = 0.;

    FVector Kick = FVector::ZeroVector, KickV = FVector::ZeroVector;
    float Heave = 0.f, HeaveV = 0.f, Rough = 0.f, Clock = 0.f, Ahead = 0.f, AheadV = 0.f;
    FQuat BaseTurn = FQuat::Identity;
    FVector BasePlace = FVector::ZeroVector;
    bool bLaid = false;
};

UCLASS()
class UPalmCarWreck : public UTickableWorldSubsystem, public FPalmCarWreckOne
{
    GENERATED_BODY()
public:
    static bool Asked();
    static UPalmCarWreck* In(const UObject* WorldContext);
    bool Is(const APalmVehicle& Car) const { return His.Get() == &Car; }

    void Wall(APalmVehicle& Car, const FVector& WorldAt, int32 Stage);

    void Pushed(const FVector& WorldAt, float Lost);
    void Shake(float Amount) { Trauma = FMath::Min(1.f, Trauma + Amount); }
    void Rumble(float Amount) { Rough = FMath::Max(Rough, Amount); }

    /** As it was built: no dents, whole windows and wheels, shut doors. false for the one he drives and for those that have their own bent skin. */
    static bool Mend(APalmVehicle& Car);
    /** Its sheet metal has been bent for real, and the dents of the materials do not show on it. */
    static bool Reshaped(const APalmVehicle& Car);
    /** Tells the skin of a damaged car once more what its dents are. */
    static void Redraw(APalmVehicle& Car);
    /** What of it can be dented. */
    static FPalmCarMetal MetalOf(const APalmVehicle& Car);

    static void Before(APalmVehicle& Car);
    static void After(APalmVehicle& Car, float Dt);
    static void Lens(const APalmVehicle& Car, float Dt, FMinimalViewInfo& Out);
    int32 GetStage() const { return Stage; }
    TArray<FVector> TakeShards() { return MoveTemp(Shards); }
    FVector Bonnet() const;

    static double OverBonnet(const APalmVehicle& Car, double Z);

    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override { Cutting.Wait(); Super::Deinitialize(); }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarWreck, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FSpark { FVector X, V; float Life; };

    struct FRest { FPalmCarWreckOne One; TWeakObjectPtr<UInstancedStaticMeshComponent> SparkPart; TWeakObjectPtr<UMaterialInstanceDynamic> Dirt; };

    // What is read off one mesh of the car. Everything that needs the game thread is asked for beforehand, so that the cutting can run beside the game.
    struct FSource { const FStaticMeshLODResources* Lod = nullptr; TWeakObjectPtr<UStaticMeshComponent> From; TWeakObjectPtr<UStaticMesh> Mesh; TArray<FString> Slots; FVector Offset = FVector::ZeroVector; int32 Side = 0; };
    struct FReady { TWeakObjectPtr<APalmVehicle> Car; FPart Parts[PartCount]; FString Say; double Ms = 0.; };

    void Prepare(APalmVehicle& Car);
    static void Read(const FSource& In, FPart* Parts);
    static void Fine(FPart& Part, bool bTail);
    bool Take(APalmVehicle& Car);
    void Rest();
    bool TakeUp(const APalmVehicle& Car);
    void Tail(APalmVehicle& Car, int32 Next);
    void Pane(uint8 Which, const FTransform& Model);
    FVector Bent(const FVector& P, uint8 Which) const;
    UStaticMesh* Make(const FPart& Part, uint8 Which);
    void Shape();
    void ComeOff(uint8 Which, const FVector& Extra, const FVector& Spin);
    void Dents(int32 Count, const FBox& Where, const FVector& Dir, double Low, double High, double RLow, double RHigh);
    void Sparks(const FVector& At, const FVector& V, int32 Count);

    TSharedPtr<FReady> Ready;           // the skin of the car he sits in, cut fine before he needs it
    UE::Tasks::FTask Cutting;
    UPROPERTY() TArray<TObjectPtr<UObject>> Kept;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SparkPart;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Dirt;
    TArray<FRest> Shelf;
    TArray<FSpark> SparkList;
    TArray<FVector> Shards;
    FRandomStream Rng = FRandomStream(8117);
    double LastWall = -10.;
    float Trauma = 0.f;
    double LensAt = -1.;
};
