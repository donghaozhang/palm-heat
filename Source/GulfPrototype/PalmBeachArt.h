#pragma once

#include "CoreMinimal.h"
#include "PalmBrush.h"

// What lies on the sand of the beach and what the things on it are painted with, all made by the program. The first three are laid on the ground and let it show through.
namespace PalmBeachArt
{
/** A strip of the shore: across it from the dry sand to the water, and along it so far that its end meets its beginning. Wet and damp sand, the weed that the tide has
    left in a line, the tracks of a car that drives along there, and of feet. In cm: how far across and along, and how much of the first lies beyond the edge of the water. */
constexpr int32 ShoreWide = 1024, ShoreHigh = 2048;
constexpr double ShoreDeep = 5800., ShoreLong = 12000., ShoreOver = 600.;
constexpr int32 GlossWide = 256, GlossHigh = 512;
/** Gloss: a small one of the same place; its alpha is how wet it is. */
void Shore(FPalmPicture& Into, FPalmPicture& Gloss);
/** A large patch without a shape: pale where the wind has dried the sand, or darker and trodden. */
constexpr int32 PatchSide = 512;
void Patch(FPalmPicture& Into, bool bPale);
/** Sand that many feet have gone over. */
void Scuffs(FPalmPicture& Into);

/** The things: the plain colours lie where PalmShopArt has them in its larger picture, so its measure holds here, too, once the picture is laid Times as often. */
constexpr int32 ThingSide = 512, Times = 4;
enum class ECell : uint8 { Guard, Rental, Number, Towel, Net, Deck, Cells };
constexpr int32 Numbers = 6, Towels = 4;
FIntRect Cell(ECell Which, int32 Index = 0);
TConstArrayView<const TCHAR*> Words();
void Things(FPalmPicture& Into, const FPalmLetters& Letters);
}
