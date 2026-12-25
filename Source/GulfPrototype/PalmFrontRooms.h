#pragma once

#include "CoreMinimal.h"
#include "PalmBrush.h"

// The rooms behind the glass of the ground floors. Each is furnished with plain shapes, lamps are hung in it, and then rays find out what one sees of it from the street: where the
// light of the lamps falls, what stands in its way and what comes back from the walls. That is done once and in the background; what is left of a room is a row of pictures, its five
// walls with all that stands against them, and what stands in its middle on a card of its own, so that it moves before the walls when one walks by.
namespace PalmFrontRooms
{
constexpr int32 Rooms = 16;
/** In centimetres, as the glass reckons them. From the ground of the room; the card hangs so far behind the glass. */
constexpr float Wide = 480.f, High = 300.f, Deep = 420.f, Card = 130.f;
/** One row: the far wall, the left and the right one, the ceiling over the floor, and the card, of which the alpha is what is there. */
constexpr int32 Far = 512, Side = 256, Tall = 320, RowWide = Far + 3 * Side + Far;
constexpr int32 Copies = 5;     // each half as large as the one before; still smaller ones would run into one another

/** What it is like in a room and nothing else: another number means that kept pictures are old. */
uint32 Mark();
/** One row of pictures: most of a second for one hand, in the background. */
void Row(int32 Kind, FPalmPicture& Into);
void Halves(const FPalmPicture& Row, TArray<FPalmPicture>& Into);
/** As the graphics card reads it, sixteen points in sixteen bytes (BC3), added to what is there. */
void Pack(const FPalmPicture& From, TArray<uint8>& To);
}
