#pragma once

#include "CoreMinimal.h"

struct FPalmHouseShape;

// What the years do to the plaster of a house, for M_PalmHouseWall: rain that runs down from the edge of the roof and off the ends of the window sills, dust below them,
// splashes at its foot, a ground floor that is a little deeper in colour, and places that were painted over later. All houses of one shape share the picture; how it is
// broken up near by comes from the grain of the plaster, which is moved for each of them. Nothing in here knows the engine.
namespace PalmHouseWear
{
constexpr int32 Wide = 1024, High = 256;
/** One picture for all shapes, one below the other, with all its smaller copies; Rows is how many have room in it, and the last of them is always clean paint, for a
    house whose shape is not here. Red is for the walls that look along the X of the shape, green for those that look the other way, blue and alpha the same for Y.
    Across it goes along the wall, from the low end of the box round the shape to the high one, and down it goes from the top of that box to the ground. The middle grey
    is clean paint, darker is dirt, and lighter is where the sun has bleached it. */
TArray<TArray<FColor>> Paint(const TArray<FPalmHouseShape>& Shapes, int32& Rows);
}
