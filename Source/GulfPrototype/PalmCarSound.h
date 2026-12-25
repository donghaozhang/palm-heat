#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCarSound.generated.h"

class APalmVehicle;
class UAudioComponent;
class USceneComponent;

// What cars and motorbikes sound like. The one you drive: recordings of its engine at several speeds, tuned to one note and faded into each
// other, with the gears of an automatic, the tyres and the wind. Of the others the six nearest to the camera whose engine runs.
//   palm.Car.WetTyres 0 tyres sound the same on a wet road as on a dry one, as before
//   palm.Car.Sound 0    none of it (to compare the frame time)
UCLASS()
class GULFPROTOTYPE_API UPalmCarSound : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static void Run(APalmVehicle& V, bool bRuns);       // you have sat down at the wheel, or left it

    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Tick(float Dt) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarSound, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FGears
    {
        int32 Gear = 0;
        float Since = 1.f, Rev = 0.f;
        float Turn(const APalmVehicle& V, bool bGears, float Dt);           // how fast the engine turns, from idling 0 to 1
    };
    struct FPassing
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TWeakObjectPtr<USceneComponent> At;
        TWeakObjectPtr<UAudioComponent> Engine, Tyres;
        FGears Gears;
        float Gain = 0.f;
        bool bNear = false;
    };

    UAudioComponent* Own(FName Name);
    void TuneOwn(float Dt);
    void TunePassing(const FVector& Ear, const FVector& EarMoves, float Dt);
    void Choose(const FVector& Ear);
    float Slide(const APalmVehicle& V);

    UPROPERTY() TObjectPtr<AActor> Booth;                                   // has all the voices; they change from car to car
    UPROPERTY() TMap<FName, TObjectPtr<UAudioComponent>> Voices;            // of the car you drive
    TWeakObjectPtr<APalmVehicle> Car;
    FGears Gears;
    float Running = 0.f, Squeal = 0.f, SquealMost = 0.f, SquealFrom = 0.f;
    double SquealAt = 0.;
    bool bOn = false, bLocked = false;
    FPassing Others[6];
    float Rushes = 0.f;                                                     // water under tyres that slide, or a pool under them: 0 to 1
    float NextChoice = 0.f, Wet = 0.f;                                      // how wet the road is, for the tyres
};
