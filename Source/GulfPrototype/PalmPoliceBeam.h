#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
class UWorld;

/**
 * The lamp beside the windscreen of a police car, which somebody inside turns by hand. In the dark, while they look for him, it goes to and fro over house fronts and into
 * passages, first of all where he was last seen; when he is found and stands there on foot it is on him. Two cars at the most, the nearest ones, and no shadows: each reaches
 * only as far as the first wall or car in its way. palm.Police.Beam 0: there is none (as before).
 */
struct FPalmPoliceBeam
{
    /** Each frame, with the police cars that are on the street. */
    static void Tick(UWorld& World, TConstArrayView<APalmVehicle*> Cars);
};
