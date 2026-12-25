// The red and the blue that a police car on a call throws on what stands round it at night.
#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class UPointLightComponent;
class USceneComponent;
class UWorld;

// A lens of a bar as a wet road would show it.
struct FPalmPoliceFlash
{
    TWeakObjectPtr<APalmVehicle> Car;
    FVector At = FVector::ZeroVector;
    FLinearColor Tint = FLinearColor::Black;
    float Power = 0.f, GroundZ = 0.f;       // 0 to 1 as it flashes, and how high the street is under the car
    int32 Side = 0;                         // 0 red, 1 blue
    double Away = 0.;                       // the car from the camera
};

struct FPalmPoliceWash
{
    // In each frame, for a car with a bar: At is the middle of the bar, on Parent. Turns counts how often red and blue have both flashed.
    static void Shine(APalmVehicle& V, USceneComponent* Parent, const FVector& At, bool bShines, double Turns);

    /** How far the night has come for the lights below, 0 to 1. 0 by day and with palm.Police.Throw 0: then all is as Shine and the two small lamps have it. */
    static float Night(const UWorld* World);

    // How bright one side of the bar is now, 0 to 1. The lens, the walls and the wet road all go by this one number, so that they come and go in the same picture.
    static float Beat(double Turns, int32 Side);
    /** The two lamps of a bar are made for it, or are again what they were. */
    static void Dress(UPointLightComponent& Lamp, int32 Side, bool bThrows, float RadiusWas, const FLinearColor& TintWas);
    /** In each frame instead of Shine: the bar's own two lamps light walls, people, cars and the road, red and blue in turn. Shines: how bright the lenses are now. GroundZ: the street under the car. */
    static void Throw(APalmVehicle& V, const TWeakObjectPtr<UPointLightComponent> (&Lamps)[2], const FVector (&Lens)[2], const float (&Shines)[2], bool bShines, double Turns, double GroundZ);
    /** The lenses that throw light now, those of the nearest cars first, two for each. */
    static void Flashes(int32 Cars, TArray<FPalmPoliceFlash>& Out);

    // In each frame, once: a car that is blown up says nothing more, and must not leave its light on.
    static void Rest();
};
