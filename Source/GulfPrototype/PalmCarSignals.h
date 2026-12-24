#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarSignals.generated.h"

class APalmVehicle;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// Brake lamps, reversing lamps, indicators and hazard lamps of the cars near the camera and of his own. The lamps of the cars have the first two in their
// materials; the indicators, and a glow round the brake lamps, are small cards out of one box, which are not parts of the cars. palm.CarSignals 0: none.
UCLASS()
class GULFPROTOTYPE_API UPalmCarSignals : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarSignals, STATGROUP_Tickables); }

    /** One line in the log: how many cars it minds and what they show. */
    void Tell() const;

private:
    struct FCar
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TArray<TWeakObjectPtr<UMaterialInstanceDynamic>, TInlineAllocator<2>> Lamps;
        float Front = 230.f, Rear = -230.f, Middle = 0.f, Side = 55.f, HeadUp = 60.f, TailUp = 70.f;        // where the lamps are, in the space of the model
        float Stop = 0.f, Back = 0.f;       // as the material has them now
        double BrakeUntil = -1., TurnUntil = -1., BlinkFrom = 0.;
        int8 Turn = 0;                      // -1 left, 1 right, 2 both
        bool bBrakes = false, bBacks = false;
    };
    TArray<FCar> Near;                      // the nearest first
    double LookAt = 0.;
    TSet<FString> Said;

    // One box for all cards: what is hung on a car counts as a part of it elsewhere.
    UPROPERTY(Transient) TObjectPtr<AActor> Box;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Ambers;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Reds;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Amber;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Red;
    float AmberShown = -1.f, RedShown = -1.f, GlowOwn = 1.f;
    int32 AmbersOut = 0, RedsOut = 0;

    bool OpenBox();
    void Choose(const FVector& Eye, const APalmVehicle* His, double Now);
    void Meet(FCar& Entry, APalmVehicle& V);
    void Light(FCar& Entry, float Stop, float Back);
    void Put(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, const FVector& Place, bool bAhead, const FVector& Eye, float Size);
    void Off();
};
