#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRim.generated.h"

class AActor;
class ACharacter;
class AGulfCharacter;
class APalmVehicle;
class UPointLightComponent;
class UPrimitiveComponent;

// In the dark and against a low sun he and his car were one black shape. As on a film set two weak lights without a shadow stand behind whoever the picture is about,
// one on each side and a little higher, and shine on nobody but him, his car and the people beside him: an edge of light parts them from the street, and the street itself
// is no brighter. Each has the colour of what shines on that side: the sun while it is low, the lamps and signs at night, the moon where there are none.
// While a film camera is on they stand behind whom it shows, be it another man or a car. In broad daylight they are out and cost nothing. palm.Rim 0 = never.
UCLASS()
class GULFPROTOTYPE_API UPalmRim : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmRim, STATGROUP_Tickables); }

    static const UPalmRim* Of(const UWorld* World);
    /** He minds the lights of the people now, whoever films him. The light at the camera (UPalmFaceLight) then leaves his marks alone. */
    bool HoldsHim() const { return bHolds && !bWheels; }
    bool HoldsCar() const { return bHolds && bWheels; }
    /** How much of the light at the camera he, or the car he drives, gets in his own view, where nobody else may be near: 0 to 1. */
    float Fill() const { return Fills; }
    /** The same for a car: its side needs twice as much as a face does, and already while the sun goes down, for before a wall in the sun it is all shade. White paint needs less. */
    float CarFill() const { return Needs * FMath::Min(2.1f, 5.f * Fills); }
    /** So many times brighter that light is now, for everybody: 1 by day and without this. */
    float Lift() const { return Lifts; }
    /** Where the one is whom the picture is about; false while nobody is lit. */
    bool Where(FVector& At) const;

    FString Status() const;

private:
    // Told to mind the lights of the people, the third channel; told to forget them when it is over.
    struct FMarks { TWeakObjectPtr<const AActor> Whose; TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts; };
    struct FSide { FLinearColor Colour = FLinearColor::White; float Shines = 0.f; };
    static constexpr int32 Winds = 8;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Lights[2];       // on the left and on the right of the picture
    FSide Sides[2];
    FMarks His, Cars;
    TWeakObjectPtr<const APalmVehicle> Car;     // the one he drives, drove, or stands beside
    FLinearColor Around[Winds], Sums[Winds];    // what the lamps give from each direction of the compass, and the round that is being counted
    FVector EyeWas = FVector::ZeroVector, Counted = FVector::ZeroVector;
    FRotator LookedWas = FRotator::ZeroRotator;
    TWeakObjectPtr<const AActor> Filmed;        // whom a film camera shows, a man or a car; nobody in his own view
    TWeakObjectPtr<const AActor> Stands;        // whom the lights stand behind now
    double NextLook = 0., NextLine = 0., NextFace = 0.;
    float Fills = 0.f, Lifts = 1.f, Idle = 0.f, Slow = 0.f, Shone = 1.f, Needs = 1.f;
    int32 NextLamp = 0, Keeps = 0;
    bool bHolds = false, bWheels = false, bShaped = false;

    void Off();
    bool Make(UWorld& World);
    void Shape(bool bForCar, float Night);
    int32 Mark(FMarks& Its, const AActor* Whose, int32 Most);
    static void Forget(FMarks& Its);
    void Count(const UWorld& World, const FVector& At, bool bAtOnce);
    const APalmVehicle* Beside(const UWorld& World, const AGulfCharacter& Hero) const;
    const AActor* InPicture(const UWorld& World, const AActor& Him, const FVector& Eye, const FRotator& Looking, float Fov) const;
};
