#pragma once

#include "PalmBrush.h"

// A picture the program has painted takes four bytes a point, and a large one with its smaller copies near a hundred megabytes. Here it is packed as the graphics card
// reads it, four by four points in sixteen bytes: a quarter of that. Plain arithmetic, for the background.
namespace PalmWallPack
{
/** A picture and its smaller copies: what is cut away takes the colour of what stands next to it, or the edge of everything would be dark from afar. */
void Bleed(TArray<TArray<FColor>>& Copies, int32 Wide, int32 High);
/** Colours and alpha (BC3, called DXT5 in the engine). Sides that four does not divide are filled up with their last points. */
TArray<uint8> Colours(TConstArrayView<FColor> Px, int32 Wide, int32 High);
/** Red and green alone, each as fine as the alpha above (BC5): which way a surface leans. */
TArray<uint8> Ways(TConstArrayView<FColor> Px, int32 Wide, int32 High);
}
