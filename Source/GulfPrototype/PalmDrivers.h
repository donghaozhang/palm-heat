#pragma once

#include "CoreMinimal.h"
#include "PalmGuest.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDrivers.generated.h"

class AGulfCharacter;
class APalmPed;
class APalmVehicle;

// Somebody at the wheel. The traffic drives by itself, and from afar nobody sees that its seats are empty; the few cars near the camera have a driver. Who has
// a gun pointed at them, or a bang beside them and no way to drive off, leaves the car and runs, and so does whoever sits in the car he takes.
// palm.Drivers 0 leaves all seats empty.
UCLASS()
class GULFPROTOTYPE_API UPalmDrivers : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmDrivers, STATGROUP_Tickables); }
    static UPalmDrivers* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmDrivers>() : nullptr; }

    /** Shots or a blast over there. If the car cannot get away, whoever drives it soon does so on foot. */
    void Frighten(const APalmVehicle& Car, const FVector& Danger);

    /** For a look at it: the nearest driver's car stands still, and he stands at the driver's door ("take"), at the other one ("other") or before it with his eyes
     *  on the driver ("gun"). */
    void Try(const FString& What);

private:
    enum class EStage : uint8 { Sits, GetsOut, Gone };
    struct FDriver
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TWeakObjectPtr<APalmPed> Who;           // whose looks these are; once they get out, the one who stands there then
        FPalmGuest Body;
        EStage Stage = EStage::Sits;
        double Since = 0., AfraidUntil = -1., MindsAt = 0.;     // of this stage, or when a police car came to a stand; so long afraid; when the next bang counts
        double TriesUntil = 0.;                 // after a bang they try to get away by car first
        float Side = -1.f, Aimed = 0.f;         // the door they get out at; seconds with a gun pointed at them
        bool bAngry = false;                    // stays to tell him what they think of him
        bool bLaw = false;                      // an officer, also when the call is over and the car is one of the traffic: leaves it to nobody
        bool bStays = false;                    // he takes the car and there is no way out for them: gone when he bends down to get in, and not before
        FVector Stands = FVector::ZeroVector, From = FVector::ZeroVector;       // beside the car; what they run from
    };
    TArray<FDriver> Drivers;
    double LookAt = 0., AimAt = 0., AskedUntil = 0.;
    FString Asked;
    FVector Eye = FVector::ZeroVector, View = FVector::ForwardVector;

    void Seat(int32 Most);
    void Aim(AGulfCharacter& Hero, float Passed, double Now);
    int32 LeftBehind() const;
    bool Show(AGulfCharacter& Hero);
    bool GetOut(FDriver& Driver, float Side, const FVector& From, const TCHAR* Why);
    bool Step(FDriver& Driver, double Now);
    bool IsSeen(const AActor& What) const;
    APalmPed* StandIn(const FDriver& Driver) const;
};
