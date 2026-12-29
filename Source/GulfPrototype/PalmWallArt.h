#pragma once

#include "PalmBrush.h"

// What time has left on the walls of the back streets, on one picture: bills for shows, fights, motels and lost dogs, names and creatures from a spray can, mended
// plaster, rain marks, the splashed foot of a wall. All of it is drawn by the program, and every name on it is made up.
enum class EPalmWall : uint8
{
    Bill,       // a poster, about a metre wide
    Flyer,      // a sheet of paper, taped up
    Piece,      // a long painted name or mural
    Figure,     // a tall painted creature
    Tag,        // a name in one go
    Drip,       // rain that ran down from a sill or an edge
    Patch,      // mended plaster
    Ghost,      // paste and scraps where a bill was
    Foot,       // mud splashed up along the ground; its ends meet
    Rag,        // the white fibre along a rip; its ends meet
    Bleach,     // years of sun on a bill
    Grime,      // soot and hands
    Blank,      // the back of the paper
    Shade,      // what the edge of a sheet throws on the wall: dark above, nothing below
    Tape,
    Coat,       // the wall itself as somebody painted it once, eight metres long; its ends meet
    Crack,
    Buff,       // a name that was rolled over
    Dust,       // on the pavement, along the foot of the wall, eight metres long; its ends meet
    Litter,     // and here and there: a stain, sand from the beach, gum, a palm leaf, drops of paint, leaves, a cup
    Count
};

namespace PalmWallArt
{
constexpr int32 Side = 4096, Tall = 8192;       // the picture, across and down

int32 Num(EPalmWall Kind);
/** With bMurals there are twice as many tall paintings and two more long ones. They lie where the last six bills were, so of those there are fewer: the picture is full. */
int32 Num(EPalmWall Kind, bool bMurals);
/** Nothing is written on it, so it may look the other way. */
bool CanTurn(EPalmWall Kind, int32 Index);
/** Where it is on the picture, without the free strip round it. */
FIntRect At(EPalmWall Kind, int32 Index);
/** How large it is on a wall, in cm. */
FVector2f Size(EPalmWall Kind, int32 Index);
/** The words the bills need, for FPalmPaper::Letters. */
TConstArrayView<const TCHAR*> Words();

/** The picture is painted in so many parts, each of which touches cells of its own: every one may be given to another thread. */
int32 Parts();
/** bMurals: the large paintings are those of Mural17.png, which end where the paint ends, and what was sprayed leaves out the pores of the plaster. */
void Paint(FPalmPicture& On, const FPalmLetters& Letters, int32 Part, bool bMurals);
void Paint(FPalmPicture& On, const FPalmLetters& Letters, int32 Part);
/** Creases, the edge of the paper and the strokes of the trowel, for a cell of the finished picture: which way the surface leans there, and how smooth it is.
    To: half as wide and half as high as the picture; red and green are the way, alpha how smooth. */
void Relief(const FPalmPicture& From, FPalmPicture& To, int32 Part, bool bMurals);
void Relief(const FPalmPicture& From, FPalmPicture& To, int32 Part);
}
