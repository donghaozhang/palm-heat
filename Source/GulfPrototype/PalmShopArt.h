#pragma once

#include "CoreMinimal.h"
#include "PalmBrush.h"

// What the small shops sell, stick on their panes and hang out, painted by the program on one large picture, and the rooms behind the goods.
// All names, titles and faces are made up here. A trade is the number of a shop's name in the table of UPalmWestEnd.
enum class EPalmPic : uint8 { Inks, Guitar, Cabinet, Flank, Machine, Travel, Poster, Duck, Mirror, Board, Cover, Tag, Tool, Flower, Menu, Neon, Pattern, Worn, Paper, Screen, Shoe, Fish, Pack, Pane, Bake, Radio, Small, Label, Door, Kinds };

enum class EPalmInk : uint8
{
    White, Cream, Bone, Ash, Steel, Slate, Coal, Black, Red, Wine, Coral, Orange, Amber, Gold, Yellow, Lime, Green, Forest, Olive, Mint, Teal, Aqua, Sky, Blue, Navy, Violet, Purple, Pink, Rose,
    Skin, Tan, Wood, Walnut, Brown, Bread, Crust, Brick, Terra, Sand, Chrome, Brass, BottleGreen, BottleBrown, BottleClear, BottleBlue, Lacquer, Jade, Leaf, LeafDark, Warm, Cold, Magenta, Cyan, Inks
};

namespace PalmShopArt
{
constexpr int32 Side = 2048, Trades = 16;
/** Of the pictures called Worn, painted walls that have stood by the sea for a while: two for each quarter of PalmShopShapes, for its posts and for its panels. */
constexpr int32 Walls = 12;
enum EPattern : int32 { Checker, Subway, Terrazzo, Planks, Pegs, Bricks, Grille, Net, Weave, Bamboo, Patterns };

FIntRect Cell(EPalmPic Kind, int32 Index = 0);
int32 Many(EPalmPic Kind);
/** Spare square under the machines, or an empty rectangle if the stock layout changes. */
FIntRect DiscFace();
/** Where a plain colour lies in the picture: Light 1 is the colour itself, 0 black, and 1.3 has a shine on it. */
FVector2f Ink(EPalmInk Which, float Light);
FLinearColor Colour(EPalmInk Which);
/** What has to be drawn first, as letters are nothing a program can paint by itself. */
TConstArrayView<const TCHAR*> Words();
void Paint(FPalmPicture& Into, const FPalmLetters& Letters);
/** Only the plain colours, in the same corner of a picture that may be smaller. */
void Inks(FPalmPicture& Into);
/** The room behind the goods, as the six faces of a cube that one looks into. */
void Room(int32 Trade, int32 Wide, TArray<FPalmPicture>& Faces);

/** A palm tree as a dark shape; X and Y are its foot. */
void Palm(FPalmBrush& B, float X, float Y, float Size, const FLinearColor& Ink, float Lean);
}
