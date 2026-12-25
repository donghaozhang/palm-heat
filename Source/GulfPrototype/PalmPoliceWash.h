// The red and the blue that a police car on a call throws on the houses round it at night.
#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class USceneComponent;

struct FPalmPoliceWash
{
    // In each frame, for a car with a bar: At is the middle of the bar, on Parent. Turns counts how often red and blue have both flashed.
    static void Shine(APalmVehicle& V, USceneComponent* Parent, const FVector& At, bool bShines, double Turns);
    // In each frame, once: a car that is blown up says nothing more, and must not leave its light on.
    static void Rest();
};
