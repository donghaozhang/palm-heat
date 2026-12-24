#pragma once

#include "CoreMinimal.h"

class APalmVehicle;

// No two cars of the traffic alike: a colour, how old the paint is, now and then a door from another car, luggage on the tail and a bar before the grille.
// All by the number of the car, so a street looks the same in every session. Done once, while the cars are made. palm.CarPaint 0: as from the factory.
struct FPalmCarPaint
{
    static bool IsOn();

    /** How many of this model there are for one of an ordinary one: more plain cars, fewer strong ones. 1 for all when it is off. */
    static float Share(const TCHAR* Model);

    /** Cabs, police cars, trucks and his Ronin keep what they have. */
    void Dress(APalmVehicle& V);

    /** What came of it, one line in the log. */
    void Tell() const;

private:
    int32 Cars = 0, Old = 0, Doors = 0, Luggage = 0, Bars = 0, Plates = 0;
    uint32 Colours = 0;     // a bit for each that was used
};
