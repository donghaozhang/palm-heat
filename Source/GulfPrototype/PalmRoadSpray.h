#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoadSpray.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPalmStreetWater;
class UStaticMesh;
class UStaticMeshComponent;

// What is thrown up on a wet street: a low mist behind every wheel that thickens with the speed, a sheet of water to the side where one runs through a pool, and a
// little crown round his shoe where the player steps into one. While the tyres throw their own water (UPalmTyres) the sheets are left out, and the mist is drawn only for cars further off. Six cars at most, the nearest that move, eight sheets, three crowns; three shapes for all, made at the start.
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
        float NextSheet[2] = {};                                    // how soon the left wheel, the right may throw another, as long as it runs through a pool
        bool bWanted = false, bMirror = false, bIn[2] = {};         // the wheels of the left, of the right stand in a pool
    };
    struct FSheet { FVector At = FVector::ZeroVector, Drift = FVector::ZeroVector; float Yaw = 0.f, Side = 1.f, Age = -1.f, Strength = 0.f; };
    struct FFoot { FVector Was = FVector::ZeroVector; bool bSwings = false; };
    static constexpr int32 MaxCars = 6, MaxSheets = 8, MaxCrowns = 3;

    UStaticMeshComponent* Place(UStaticMesh* Mesh, UMaterialInterface* Material);
    void Dress(bool bLamps);
    void Take(UWorld& World, const FVector& Camera, bool bSpare);
    void Walk(UWorld& World, const UPalmStreetWater& Water, float DeltaTime);
    void Splash(bool bCrown, const FVector& At, float Yaw, float Side, const FVector& Drift, float Strength);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;                // the mist of a car, the sheet of a wheel, the crown of a step
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Pieces;       // the mists first, then the sheets, then the crowns
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Reds;     // of the mists: what hangs before the tail lamps
    TArray<FMist> Mists;
    TArray<FSheet> Sheets;                      // and behind them the crowns
    FFoot Feet[2];
    float NextTake = 0.f, NextSound = 0.f, Tinted = -1.f;
    int32 Splashes = 0, Steps = 0;
    bool bPrepared = false, bShown = false, bSaid = false, bNight = false;      // the last: the mist is the one that the tail lamps light
};
