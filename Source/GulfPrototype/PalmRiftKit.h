#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
struct FPalmMantisParts;

// Mantis 07 is drawn by the same vertex-colour/roughness/metallic path as
// our vehicle trim. Two matched halves, two independent track runs, then
// the torn metal and the six short-lived bands of heat on each broken edge.
namespace PalmRiftKit
{
enum : int32
{
    Stand, Aft, Fore, WheelsAft, WheelsFore, TearAft, TearFore, Chip,
    Heat, Bands = 6, Count = Heat + 2 * Bands, OnStreet = 4
};

// On the game thread. The caller immediately assigns these temporary
// references to the components on Owner. No partial kit on failure.
bool Build(UObject* Owner, UStaticMesh* (&Parts)[Count], FPalmMantisParts* Mobile = nullptr);
}
