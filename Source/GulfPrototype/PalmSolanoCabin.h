#pragma once

#include "CoreMinimal.h"

class UStaticMeshComponent;

// The cabin of the Solano LM from close by, with palm.CarSurface: hide with flutes, sewn straps and seams on its seats, a soft black skin with top stitching on the dashboard and the tunnel.
// Its body is the one of the Meteora, which keeps its plain colours. Two slots of it get another material, no shape changes. The pictures are in Resources/PalmDetail/Cabin/Solano.phb,
// drawn by Tools/Vehicles/solano_cabin.py; without them the car stays as it was.
namespace PalmSolanoCabin
{
/** On the worker that reads the coachwork. */
void Read();
/** Once a frame: puts on what palm.CarSurface asks for, and does nothing else. Dented: its materials are those that move the metal. */
void Keep(UStaticMeshComponent& Body, bool bDented);
/** Just before a body gets the materials of the dents, which take over a colour and its picture and nothing else. Any other car: nothing. */
void Yield(UStaticMeshComponent& Body);
}
