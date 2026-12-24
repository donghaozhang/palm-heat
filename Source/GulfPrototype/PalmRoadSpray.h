#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoadSpray.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// What the wheels throw up on a wet street: a low mist behind each of them that thickens with the speed, and a sheet of water to the side where one runs through a pool.
// Six cars at most, the nearest that move, and eight sheets; two shapes for all, made at the start.
UCLASS()
class GULFPROTOTYPE_API UPalmRoadSpray : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

    void Prepare(UWorld& World);
    void Step(UWorld& World, const FVector& Camera, float Wet, float Dark, bool bSpare, float DeltaTime);
    void Hide();
    FString Status() const;

private:
    struct FMist
    {
        TWeakObjectPtr<APalmVehicle> Car;
        FVector2D Half = FVector2D::ZeroVector;
        float Share = 0.f, Cover = 0.f, GlowShown = -1.f, NextShape = 0.f, NextLook = 0.f, Along = 0.f, High = 1.f;
        bool bWanted = false, bMirror = false, bIn[2] = {};         // the wheels of the left, of the right stand in a pool
    };
    struct FSheet { FVector At = FVector::ZeroVector, Drift = FVector::ZeroVector; float Yaw = 0.f, Side = 1.f, Age = -1.f, Strength = 0.f; };
    static constexpr int32 MaxCars = 6, MaxSheets = 8;

    UStaticMeshComponent* Place(UStaticMesh* Mesh, UMaterialInterface* Material);
    void Take(UWorld& World, const FVector& Camera, bool bSpare);
    void Splash(const FMist& Mist, const FVector& At, float Yaw, float Side, const FVector& Velocity, float Strength);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;                // the mist of a car, the sheet of a wheel
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Pieces;       // the mists first, then the sheets
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
    TArray<FMist> Mists;
    TArray<FSheet> Sheets;
    float NextTake = 0.f, Tinted = -1.f;
    int32 Splashes = 0;
    bool bPrepared = false, bShown = false, bSaid = false;
};
