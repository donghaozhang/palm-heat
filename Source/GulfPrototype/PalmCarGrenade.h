#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarGrenade.generated.h"

class AGulfCharacter;
class APalmVehicle;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
struct FMinimalViewInfo;

UCLASS()
class UPalmCarGrenade : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static bool Asked();
    static UPalmCarGrenade* In(const UObject* WorldContext);
    void Throw(APalmVehicle& Car);
    int32 LeftOf(int32 Stock) const { return FMath::Max(0, Clip() ? Stock - Thrown : Stock); }
    float GetDefeatAge() const { return SinceDeath; }
    APalmVehicle* GetThrower() const;
    static void Lens(const APalmVehicle& Car, FMinimalViewInfo& Out, bool bOwn);
    static bool SeatedHead(const APalmVehicle& Car, FVector& OutPlace);

    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarGrenade, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FFlight { TWeakObjectPtr<UStaticMeshComponent> Part; FVector From = FVector::ZeroVector, Aim = FVector::ZeroVector, Last = FVector::ZeroVector; float Age = 0.f, Fly = .75f, Fuse = 0.f; double High = 80.; FVector Spin = FVector::ZeroVector; bool bKills = false; };
    void Pose(APalmVehicle& Car, float Dt);
    void Release(APalmVehicle& Car);
    void Burst(const FVector& At, FName Effect, bool bNearTruck);
    void BlowUp();
    void Prepare(APalmVehicle& Truck);

    static bool Clip();
    void ThrowFree(APalmVehicle& Car);
    APalmVehicle* InReach(const APalmVehicle& Car) const;
    void Hold();
    void WindowDown(APalmVehicle& Car);
    void LetGo();
    static void Away(UStaticMeshComponent* Grenade);
    UStaticMeshComponent* Loose(UStaticMesh* Mesh, const FTransform& At, UStaticMeshComponent* Look, double MassKg);

    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Pieces;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Soot;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Clear;
    TArray<FVector> PieceMiddle;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<APalmVehicle> His, Truck;
    TWeakObjectPtr<UPoseableMeshComponent> Rider;
    TWeakObjectPtr<UStaticMeshComponent> InHand, Hull;
    TArray<FTransform> Base;
    FVector BaseAt = FVector::ZeroVector, WheelHand = FVector::ZeroVector, RestHand = FVector::ZeroVector;
    TArray<FFlight> Flights;
    int32 Asks = 0, Thrown = 0;
    double LensAt = -1., LensLen = 1.;
    float LensIn = 0.f, LensWide = 0.f;
    float Lean = 0.f, Cycle = 0.f, After = 0.f, SinceBurst = -1.f, SinceDeath = -1.f;
    bool bPosing = false, bInCycle = false, bReleased = false, bSecond = false;

    TWeakObjectPtr<AGulfCharacter> Thrower;
    FVector SeatHead = FVector::ZeroVector, LensLook = FVector::ZeroVector;
    float LensHold = 0.f;
    float FreeCoil = 0.f;
    int32 OnTruck = 0;
    int32 Looked = 0;
    bool bAtTruck = false, bLensHis = false;
};
