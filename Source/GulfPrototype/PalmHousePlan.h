#pragma once

#include "CoreMinimal.h"
#include "PalmHouseModel.h"

// How a house of the back streets gets a face of its own. The map has some hundred of them of a handful of shapes, plain boxes with their windows painted on. Here
// such a shape is read, walls, floors, eaves and roof, and then dressed in one of four manners: rounded and striped as by the sea in the thirties, tiled and arched,
// flat and bold as in the fifties, or a plain old block of flats with its iron balconies. Nothing in here knows the engine: it can be tried without it.

/** A window that is painted on a wall: its middle and where it looks, in the space of the mesh. Kind: 0 a window, 1 a small one, 2 of a shop, 3 a door. */
struct FPalmHousePane { FVector At = FVector::ZeroVector; double Yaw = 0., Wide = 0., High = 0.; int32 Kind = 0; };

struct FPalmHouseWall
{
    struct FPane { double R = 0., U = 0., O = 0., Wide = 0., High = 0.; int32 Kind = 0; };
    struct FRow { double U = 0., High = 0., Floor = 0.; int32 Ledge = INDEX_NONE; TArray<int32> Panes; };       // one floor of windows above the shops; Panes from the left
    struct FLedge { double U = 0., R0 = 0., R1 = 0., Deep = 0., Back = 0.; bool bFenced = false; };             // a slab the house has already. Back: how far it runs back round the corners

    FPalmHouseModel::FSpot Spot;        // its left end on the ground
    double Wide = 0., High = 0.;
    double From = 0., To = 0.;          // the longest part of it that goes all the way up; the rest is a lower wing or a gap
    TArray<FVector2D> Runs;             // all such parts
    TArray<FPane> Panes;
    TArray<FRow> Rows;
    TArray<FLedge> Ledges;
    struct FFace { FVector2D P[3]; double O = 0.; };
    TArray<FFace> Faces;                // where some of it lies further back between piers: all that it is made of; else empty

    /** How far out it is there: 0, or less in a bay. */
    double Skin(double R, double U) const;
    /** The same for a stretch of it: as far back as any of it is. */
    double Skin(double R0, double R1, double U) const;
    /** How high it goes there. A wing may be lower than High; 0 where there is no wall, as in a court between two wings. */
    double Top(double R) const;
};

struct FPalmHouseShape
{
    TArray<FPalmHouseWall> Walls;
    FBox Bounds = FBox(FVector::ZeroVector, FVector::ZeroVector);
    double Level = 0.;                  // of the roof, most of it
    double RoofX = 0., RoofY = 0.;
    int32 RoofWide = 0, RoofHigh = 0;
    TArray<float> Roof;                 // how high it is there, a field of RoofCell

    static constexpr double RoofCell = 50.;
    bool Read(TConstArrayView<FVector3f> Points, TConstArrayView<int32> Tris, TConstArrayView<FPalmHousePane> Panes);
    double Top(double X, double Y) const;
};

struct FPalmHouseOrder
{
    struct FKeep { int32 Wall = 0; double R0 = 0., R1 = 0., Up = 0.; };     // somebody else's: nothing may stand out there below Up
    enum EManner : int32 { Deco, Tiled, Modern, Flats, Manners };
    static constexpr double Fronts = 2400.;     // a wall with a road before it that is nearer than this is a front

    int32 Manner = Deco, Scheme = 0, Seed = 0;
    int32 Storeys = 0;                  // to put on the roof, back from the edge
    int32 Corner = INDEX_NONE;          // the wall whose left end stands at a crossing, or its right end with bCornerRight
    bool bCornerRight = false;
    TArray<double> Room;                // by wall: how far it is to the next house
    TArray<double> Street;              // by wall: how far it is to the road it looks at, a very large number when there is none before it
    FVector Evening = FVector::ZeroVector;      // which way the light goes in the last hours of the day, in the space of the mesh
    bool bFar = false;                  // nobody comes near it: only its outline is made
    bool bGround = false;               // the windows of the ground floor are wanted, too; as a rule somebody else builds that one
    TArray<FKeep> Keeps;
    TArray<FKeep> Signs;                // hangs out before the wall there: the windows behind it stay, but nothing else may stand out
    TArray<FKeep> Afar;                 // windows of the ground floor so far from the roads that nobody else makes them: wanted even without bGround
};

struct FPalmHouseDress
{
    struct FBoard { FVector At = FVector::ZeroVector, Out = FVector::ZeroVector; double Wide = 0., High = 0.; bool bUpright = false; };

    FPalmHouseModel Big;                // what makes its outline: seen from afar and casts a shadow
    FPalmHouseModel Fine;               // frames, rails, chairs, plants: only near by
    TArray<FBoard> Boards;              // empty boards for whoever wants to write on them

    void Make(const FPalmHouseShape& Shape, const FPalmHouseOrder& Order);
};

/** Where one stands: its place, how it is turned and how large it is, as the map has it. */
struct FPalmHouseSite { int32 Shape = INDEX_NONE; FVector At = FVector::ZeroVector; double Yaw = 0., Size = 1.; };

/** A straight piece of road: its middle, which way it runs, and its halves. */
struct FPalmHouseRoad
{
    double X = 0., Y = 0., Yaw = 0., HalfLong = 0., HalfWide = 0.;
    /** How far that is from its edge, 0 on it. */
    double Off(const FVector& At) const;
};

/** Gives every house its manner, colour, storeys and tower: a quarter has a manner of its own, two neighbours are never alike, and their roofs are not in one line.
    The same town every time. Room for a wall is measured between these houses only. */
TArray<FPalmHouseOrder> PalmHouseTown(TConstArrayView<FPalmHouseShape> Shapes, TConstArrayView<FPalmHouseSite> Sites, TConstArrayView<FPalmHouseRoad> Roads);
