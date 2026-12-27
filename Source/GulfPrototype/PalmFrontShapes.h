#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"
#include "PalmFrontArt.h"

// The ground floor of a house, built before the wall on which it was only painted: piers and beams with the windows and doors deep between them, sills, steps, canopies and
// awnings, signs that hang, and what people screw to a wall. Lengths in cm, as in FPalmModel: to the right of whoever looks at the wall, up, and out towards him.
namespace PalmFrontShapes
{
constexpr int32 Looks = 10;
constexpr double Depth = 24., Glazed = 4.2;            // how far the new floor stands before the old wall, and the glass in it

enum class EHole : uint8 { Many, Slit, Shop, Door, Taken };         // what is painted there: a window of many panes, a narrow one, a large one, a door. Taken: something else stands there
struct FHole { EHole Kind = EHole::Many; double At = 0., Wide = 0., Low = 0., High = 0.; int32 Name = 0; };     // At: of its middle, to the right. Name: who keeps the shop, if it is to be one

struct FWall
{
    double Left = 0., Right = 0., Ground = 0.;
    double Eave = 0.;           // where a slab hangs out above it; 0: none
    double Path = 1.e4;         // how far before it people walk by: what stands there or hangs low stays out of their way
    TArray<FHole> Holes;
    uint32 Seed = 0;
    int32 Look = 0;             // which colours
    bool bStreet = false;       // it looks at the street and gets a storey of its own; the others keep their wall, and only the windows are built
    bool bBusy = false;         // more shops than flats
    int32 Boardwalk = INDEX_NONE; // bespoke promenade unit, or the regular house below
    bool bVeils = false;        // the glass has no curtains of its own, see FPane: then they are made of cloth, here
};

/** A sheet with a room behind it. Lit: it shines at night. Who: somebody is in there, each number walks in his own time; 0: nobody.
    Veil: 1 to 6 curtains by colour, 7 and 8 a blind; what is behind the point is how much of the window it hides. */
struct FPane
{
    double At = 0., Up = 0., Wide = 0., High = 0.;
    int32 Room = 0;
    bool bLit = true;
    float Who = 0.f, Veil = 0.f, Sill = 95.f;  // From the floor of this room.
    double Face = Glazed;                       // A setback belongs to its own floor.
};
struct FLamp { FVector At = FVector::ZeroVector; int32 Glow = 0; bool bDown = false; float Yaw = 0.f; };     // bDown: under a roof, else on the wall. Yaw: of the wall, for whoever asks where that looks
struct FHem { FVector At = FVector::ZeroVector; double Wide = 0.; };                        // where the rain runs off
struct FEdge { FVector A = FVector::ZeroVector, B = FVector::ZeroVector; double Ground = 0.; };                                // the same in the world, from end to end

struct FMade
{
    FPalmModel Far, Near;       // Near: the small things, which one does not see from across a crossing
    FPalmModel Dirt;            // what rain and rust have left on them: all in one slot, for the picture of PalmFrontStains
    FPalmModel Flaps;           // what hangs from the front of the awnings: one layer of cloth, to be seen from both sides, that the wind may lift
    TArray<FPane> Panes;
    TArray<FBox> Bodies;        // in the measure of the mesh
    TArray<FBox> Screwed;       // the same for what hangs on the wall without a body: whoever glues bills to it wants to know
    TArray<FLamp> Lamps;
    TArray<FHem> Hems;
    int32 Windows = 0, Doors = 0, Signs = 0, Awnings = 0;
};

/** A bed that stands free on a court, with a wall round it on which one can sit. Wide to the right and Deep towards whoever looks, both round its middle on the ground. */
struct FBed { double Wide = 200., Deep = 200.; int32 Palms = 0, Look = 0; bool bRound = false; uint32 Seed = 0; };
/** What grows in it: where, how large beside one that is full-grown, and turned by so many degrees. */
struct FGreen { FVector At = FVector::ZeroVector; double Size = 1.; float Yaw = 0.f; bool bPalm = false; };

/** Which colour the walls of a look are, as one sees them, from 0 to 1. */
FLinearColor WallSeen(int32 Look);
void Storey(const FWall& Wall, FMade& Made);
void Bed(const FBed& Bed, FMade& Made, TArray<FGreen>& Greens);
}
