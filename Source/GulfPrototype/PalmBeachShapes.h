#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"

// The things that stand and lie on the sand, and where. No engine in it: the places are thrown with dice that always fall the same way, and whoever puts them up asks the
// ground how high it is there.
enum class EPalmBeach : uint8 { Shade, Cabana, Tower, Boat, Boards, Net, Bin, Fence, Scuffs, Pale, Dark, Kinds };

struct FPalmBeachThing
{
    EPalmBeach Kind = EPalmBeach::Shade;
    double In = 0., Along = 0.;     // cm from the edge of the water towards the land, and along the shore
    double Turn = 0.;               // degrees to the right, for whoever looks from the water; at 0 it faces that
    double Half = 0.;               // how much room it takes to each side
    double Up = 0.;                 // the ground there, when it has been asked
    int32 Seed = 0;
};

namespace PalmBeachShapes
{
/** How far of the shore one part of it takes, which is one mesh. */
constexpr double Long = 6000.;
/** The seeds of the patches of sand from here on are those of small ones. */
constexpr int32 SmallPatch = 10000;

/** All that belongs on the shore between two places along it. Keep: people stand there, X inland and Y along, and Z how much room each wants. */
TArray<FPalmBeachThing> Plan(double From, double To, TConstArrayView<FVector> Keep);

/** One of them, its foot at M.Origin, turned by M.Yaw. By day the shades are open; Small: what is too little to be seen from afar goes there. */
void Put(const FPalmBeachThing& Thing, bool bDay, FPalmModel& M, FPalmModel& Small);
/** What a body bumps into: boxes as they stand when M.Origin is 0, right, up and out, before the turn. */
TArray<FBox> Solids(const FPalmBeachThing& Thing);
}
