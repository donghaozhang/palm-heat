#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRim.generated.h"

class AActor;
class ACharacter;
class AGulfCharacter;
class APalmVehicle;
class UPrimitiveComponent;
class USpotLightComponent;

// In the dark and against a low sun he and his car were one black shape. As on a film set two weak lights without a shadow stand behind whoever the picture is about,
// one on each side and a little higher, and shine on nobody but him, his car and the people beside him: an edge of light parts them from the street, and the street itself
// is no brighter. Each has the colour of what shines on that side: the sun while it is low, the lamps and signs at night, the moon where there are none. For a man they stand
// close to his shoulders and look at the camera past him: what is behind them, his car, a wall of people, has nothing of it. The car he stands before has a light of its own, a soft
// one that hangs between him and it and draws the line of its side.
// While a film camera is on they stand behind whom it shows, be it another man or a car. In broad daylight they are out and cost nothing. palm.Rim 0 = never.
// By day, too, a car whose side the sun does not reach was one dark blue shape before a wall in the sun: it gets some of the light at the camera then. palm.Rim.Shade 0 = not.
// With two pictures in the window (palm.Twin) both lights stood behind him for the player's half, and in the film camera's they shone into his face: a white shirt was one white patch
// there and he had no edge. Now each half has one of them. When the two cameras look at each other they stand at his sides, where each is an edge in both. palm.Rim.Twin 0 = as before.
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
    float CarFill() const { return Needs * FMath::Min(2.4f, 5.8f * Fills); }
    /** So many times brighter that light is now, for everybody: 1 by day and without this. */
    float Lift() const { return Lifts; }
    /** How much the lamps in the street give him from where the camera stands, 0 to 1: a face in the light of a shop window needs no lamp of its own. */
    float Lit() const { return Lits; }
    /** How much of the light at the camera those around him may have while he and his car are told of it, too: none in broad daylight, for it would lie on his car and turn it yellow. */
    float Crowd() const { return Crowds; }
    /** He and his car are to be told of the lights, or to forget them. The light at the camera goes out for that moment, or one would see them change from one frame to the next. */
    bool Waits() const { return bWaits; }
    /** The camera is in the car or touches it: one sees the driver or the dashboard, and no edge of the car. */
    bool Close() const { return bClose; }
    /** A car has just come into the picture at speed: its light has to be there before it stands. */
    bool Hastes() const { return Haste > 0.f; }
    /** Whom the picture is about, a man or a car; nobody by day. */
    const AActor* Whom() const { return bHolds ? Stands.Get() : nullptr; }
    /** Where the one is whom the picture is about; false while nobody is lit. */
    bool Where(FVector& At) const;

    FString Status() const;

private:
    // Told to mind the lights of the people, the third channel; told to forget them when it is over.
    struct FMarks { TWeakObjectPtr<const AActor> Whose; TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts; };
    struct FSide { FLinearColor Colour = FLinearColor::White; float Shines = 0.f; };
    static constexpr int32 Winds = 8;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Lights[2];       // on the left and on the right of the picture
    UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Wash;            // over the side of his car, while the picture is about him
    FSide Sides[2], Sheen;
    FMarks His, Cars;
    TWeakObjectPtr<const APalmVehicle> Car, Washed, Drove;     // the one he drives, drove, or stands beside; the one the light over its side hangs at; the last one he sat in
    FLinearColor Around[Winds], Sums[Winds];    // what the lamps give from each direction of the compass, and the round that is being counted
    FVector EyeWas = FVector::ZeroVector, Counted = FVector::ZeroVector;
    FRotator LookedWas = FRotator::ZeroRotator;
    TWeakObjectPtr<const AActor> Filmed;        // whom a film camera shows, a man or a car; nobody in his own view
    TWeakObjectPtr<const AActor> Stands;        // whom the lights stand behind now
    // Which place each of the two has: twice the number of the picture, and one more for its right side. Nowhere: it goes out where it is before it comes on in another one.
    static constexpr int32 Nowhere = -1;
    int32 Places[2] = { 0, 1 }, Hands[2] = { 0, 1 }, WashFor = 0, Eyes = 1;
    FVector Stood[2] = { FVector::ZeroVector, FVector::ZeroVector }, FilmAt = FVector::ZeroVector, FilmAhead = FVector::ForwardVector;
    float Quick[2] = { 0.f, 0.f };              // for so long yet it is quicker, for it has just come to another place
    bool bWashGoes = false;
    double NextLook = 0., NextLine = 0., NextFace = 0., NextShade = 0.;
    float Fills = 0.f, Lifts = 1.f, Lits = 0.f, Shades = 0.f, Idle = 0.f, Slow = 0.f, Haste = 0.f, Needs = 1.f, Crowds = 1.f;
    int32 NextLamp = 0, Keeps = 0, Shaped = -1;     // Shaped: for a man, a car or a bike
    bool bHolds = false, bWheels = false, bClose = false, bWaits = false;

    void Off();
    bool Make(UWorld& World);
    void Shape(int32 Kind);
    int32 Mark(FMarks& Its, const AActor* Whose, int32 Most);
    static void Forget(FMarks& Its);
    void Count(const UWorld& World, const FVector& At, bool bAtOnce);
    float InShade(const UWorld& World, const APalmVehicle& Ride, const FVector& Eye, float SunYaw, float SunUp) const;
    const APalmVehicle* Beside(const UWorld& World, const AGulfCharacter& Hero) const;
    const AActor* InPicture(const UWorld& World, const AActor& Him, const FVector& Eye, const FRotator& Looking, float Fov) const;
};
