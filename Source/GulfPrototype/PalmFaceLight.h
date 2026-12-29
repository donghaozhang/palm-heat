#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFaceLight.generated.h"

class ACharacter;
class UPalmRim;
class UPointLightComponent;
class UPrimitiveComponent;
class USpotLightComponent;

// Against a low sun or a bright shop window faces are black. One weak light without a shadow goes with the camera, a little above it and to one side, and shines on
// nothing but the people within fifteen metres. At night half of it is left: palm.FaceLight.Night. palm.FaceLight 0 puts it out for good. palm.FaceLight.Near makes it a lamp
// with a size, so that it leaves a spark in the eyes, and shows it the player too while a film camera looks at him. While UPalmRim is at work it shines on him in his own view as
// well, and on the car he drives: from higher up then, and as wide as a sail, for a point would only leave a dot on the paint.
// A white shirt takes four times as much of it as a face does. So in a film whoever the picture is about gets a small lamp of his own as well, from the side and above, with a
// cone no wider than his head: the face comes out of the dark and the shirt below stays as it is. palm.FaceLight.Key 0 = without it.
UCLASS()
class GULFPROTOTYPE_API UPalmFaceLight : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFaceLight, STATGROUP_Tickables); }

    /** Somebody else (UPalmRim) minds from now on which of the player's parts are told of the people's lights: he gets the list of those this one has told. */
    void HandOver(TArray<TWeakObjectPtr<UPrimitiveComponent>>& To);
    /** It shines now: whoever is told of it or forgets it changes his colour at once. */
    bool Glows() const { return Shines > .01f; }

private:
    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Key;
    TWeakObjectPtr<const ACharacter> KeyOn;                 // whose face it is on
    float KeyShines = 0.f, KeySide = -1.f;                  // how strong it is, and on which side of the camera it stands: -1 left, 1 right
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Marked;     // told to mind this light
    TArray<TWeakObjectPtr<UPrimitiveComponent>> HeroMarked; // the player's, only while he is filmed
    FVector EyeWas = FVector::ZeroVector, Arm = FVector::ZeroVector;     // Arm: how far to the left of the camera and how far above it the light stands, and how far it reaches
    FRotator LookedWas = FRotator::ZeroRotator;
    double NextLook = 0.;
    float Shines = 0.f, Fresh = 0.f;
    bool bAnybody = false, bNear = false, bHero = false, bCar = false, bBroad = false;

    void Off();
    void MindHero(bool bMinds);
    void Shape(bool bForCar, bool bForHim);
    float MindFace(const UPalmRim* Rim, const FVector& Eye, bool bFilm, float DeltaSeconds);
};
