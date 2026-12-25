#pragma once

#include "CoreMinimal.h"
#include "PalmBrush.h"

// What the ground floors of the white houses wear: a metre of each surface in one picture, with a second one for its relief and a third for how it shines; some doors and
// small plates beside them; the boards with the names of who is in there; and the rooms one sees behind the panes. All of it is painted by the program and made up here.
enum class EPalmSkin : uint8
{
    Cream, Pink, Mint, Sky, Butter, Peach, White, Grey,                     // plaster
    TealTile, MilkTile, CoralTile, NavyTile, GoldTile, JetTile,             // glazed, a hand wide
    ShellStone, RoseStone, Chips, DarkChips,                                // blocks of shell stone; terrazzo
    Walnut, Teak, BluePlank, Cast, DarkCast, Brick, PaleBrick,
    Shutter, GreenShutter, CoralShutter,                                    // steel that rolls down
    RedCloth, GreenCloth, NavyCloth, GoldCloth, TealCloth, WineCloth,       // canvas in stripes; the last is plain
    Louvre, Slats, Blind, Flutes, PinkFlutes, Screen,                       // Screen: pierced blocks, one sees through them
    Skins
};
enum class EPalmPlate : uint8 { TealDoor, WalnutDoor, SteelDoor, SlatDoor, JetDoor, GateDoor, Meter, Bell, Boxes, Vent, Notice, Breaker, Open, Vacancy, Menu, Leaves, Fronds, Bloom, Hazard, Number, Dial, Cat, Plates };

namespace PalmFrontArt
{
constexpr int32 Side = 2048, Unit = 256, Rim = 8;       // points: the whole picture, the place one surface has in it, and how much of that goes on past the metre
constexpr int32 BoardWide = 1024, BoardHigh = 2048, Names = 14;     // one board below the other; below them plain colours that shine, and two square ones
enum EGlow : int32 { Warm, Cold, Rose, Aqua, Amber, Lime, Ruby, Moon, Glows };
constexpr int32 Rooms = 12, RoomWide = 256;             // the first six are of people who live there or pass through, the others are shops

/** The metre itself, or the whole plate. */
FIntRect Cell(EPalmSkin Skin);
FIntRect Cell(EPalmPlate Plate);
/** On the picture of the boards, from 0 to 1. */
FVector2f Glow(EGlow Which);
/** What has to be drawn first, as letters are nothing a program can paint by itself. The first Names of them are the boards. */
TConstArrayView<const TCHAR*> Words();

struct FSheets { FPalmPicture Colour, Bumps, Shine, Boards; };
/** Takes a second or so: for the background. */
void Paint(FSheets& Into, const FPalmLetters& Letters);
/** The five walls of a room as one sees them from the street: the far one, that on the left, that on the right, the ceiling and the floor. The last four begin at the pane. */
void Room(int32 Kind, TArray<FPalmPicture>& Walls);
/** The same as the six faces of a cube one looks into, as PalmShopArt::Room makes them. */
void Cube(const TArray<FPalmPicture>& Walls, TArray<FPalmPicture>& Faces);
}
