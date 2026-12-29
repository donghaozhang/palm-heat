#pragma once

#include "PalmWallArt.h"

// What hangs where on one stretch of wall. Places on it are in cm: to the right for whoever looks at it, up from the ground and out towards him.
struct FPalmWallBox
{
    float R0 = 0.f, U0 = 0.f, R1 = 0.f, U1 = 0.f;
    bool Meets(const FPalmWallBox& B, float Off = 0.f) const { return R0 < B.R1 + Off && R1 > B.R0 - Off && U0 < B.U1 + Off && U1 > B.U0 - Off; }
};

// Pavement that no wall looks at: how high it is at the corners of even squares.
struct FPalmWallField
{
    static constexpr float Stride = 160.f;
    int32 Across = 0, Deep = 0;     // so many corners to the right, and outwards
    float R0 = 0.f, Out0 = 0.f;     // where the first of them is
    TArray<float> High;             // row by row; or it is nowhere, as below
    float Sand = 0.f;               // how near the beach is: 1 beside it, 0 far away
};

struct FPalmWallStretch
{
    float Long = 0.f, High = 0.f;
    TArray<FPalmWallBox> Not;       // windows, doors, shops, boxes and pipes: nothing touches them
    TArray<FPalmWallBox> Sills;     // rain runs down from under these
    TArray<FPalmWallBox> Gaps;      // there is no wall at all: a gate, or the air over a piece that is lower than the others
    TArray<FPalmWallBox> Front;     // pipes, meters and boxes that stand out from it: paint goes on behind them, paper does not
    bool bEdge = false;             // and from its upper edge
    bool bFoot = true;              // it stands on the ground
    float Step = 0.f;               // so high is the base that stands out from it by a hand's breadth; 0: it has none
    float Floor = 0.f, Over = 0.f;  // above Floor the wall stands so much farther out than below: less than nothing where a new ground floor stands before an old house
    float Bills = 1.f, Paint = 1.f, Dirt = 1.f;     // how much of each: 0 none, 1 a back street
    static constexpr float Reach = 150.f, Nowhere = -1.e5f;
    TArray<FVector2f> Ground;       // how high the pavement is at the wall and so far out from it, at even steps from the left end to the right one; or it is nowhere
    static constexpr int32 Rows = 4;
    static constexpr float Stride = 160.f;
    TArray<float> Walk;             // and beyond that, where people walk: a row of such heights for every further stride. Empty where nobody has looked
    TArray<FVector2f> Doors;        // from here to there somebody sweeps it, or there is no wall that would hold the dust
    float Along = 0.f;              // where on its street the left end is: two walls in one line share what lies before them
    enum ECoat : uint8 { Bare, Worn, Plots };
    ECoat Coat = Bare;              // of a long plain wall: nothing, what the weather does to it, or besides that painted in pieces, each by another hand
    float Cracks = 0.f;             // how many: 1 on an old garden wall
    int32 Big = 0, Bigs = 2;        // which of the large paintings comes first, counted along the whole street, and for how many of either sort this stretch is good
    TArray<FVector2f> Crown;        // of a wall whose top leans back to a ridge: how far below that and how far back, from its upper edge to there. Else none
    TArray<FVector3f> Caps;         // and the pieces that have one, from here to there, with the height of the ridge
    float Vast = 1.f;               // so much larger they may be: where nobody comes there is time and a ladder
    TArray<FVector2f> Slats;        // of a roller shutter: heights and how far it stands out there, from the ground to its upper edge, straight from one to the next. It is painted from
                                    // end to end with the long painting that Big says, or, where that is past the last of them, with the creature that comes so much later and, if there
                                    // is room, the one that Bigs says. Of anything else: none
    FPalmWallField Field;           // of a piece of pavement with no wall at all. Then nothing else is looked at
    bool bMurals = false;           // the large paintings are the new ones: no two of them have come off in the same way, and the joints, cracks and rain of the wall go through them
    static constexpr float Share = 1800.f;      // of a street's length for one large painting of either sort
    int32 Place = 0;                // with bMurals: whose turn it is on the first such share of this wall, counted the same way on both sides of the street,
    bool bOther = false;            // and whether this is the side that runs against the count. What hangs here hangs over there half a round farther on
    TArray<FIntPoint> Turns;        // with bMurals: which long one and which tall one each such share gets, -1 for none, as FPalmWallTurns has dealt them. Empty: by Place
    int32 Seed = 1;
};

// Which large painting hangs where in the whole town. By counting alone a corner, a house behind a garden wall or a narrow alley would show the same one twice, so whoever
// hangs keeps away from its like, and where every one of them has its like too near by there is none. It goes by where the walls are, not by the way he drives.
struct FPalmWallTurns
{
    static constexpr float Apart = 4650.f;      // 44 m, and what a large one may reach beyond its share
    struct FWall
    {
        FVector2f At, Out;          // its left end and the way it looks
        float Long = 0.f, Along = 0.f;
        int32 Many = 0, Place = 0, Rank = 0;        // for how many it is good; those of a lower rank choose first
        bool bOther = false;
        TArray<FIntPoint> Turns;    // what it has already stays as it is
    };
    /** How many were wanted, and how many places have none. */
    static FIntPoint Deal(TArray<FWall>& Walls);
};

struct FPalmWallFace { FVector3f P[3]; FVector2f Uv[3]; };

struct FPalmWallPlan
{
    /** Which of so many it is whose turn it is on the share K of a wall. */
    static int32 Deal(int32 Place, int32 K, int32 Many, bool bOther) { return bOther ? Place - K + Many / 2 : Place + K; }

    TArray<FPalmWallFace> Flat;     // on the wall itself: what comes later lies on top
    TArray<FPalmWallFace> Loose;    // corners that have come off, printed in front
    TArray<FPalmWallFace> Backs;    // and blank behind
    TArray<FPalmWallBox> Sheets, Paints;
    TArray<FPalmWallBox> Large;     // of the latter: the words and creatures one drives by for
    int32 Bills = 0, Flyers = 0, Pieces = 0, Tags = 0, Patches = 0, Drips = 0, Ghosts = 0, Feet = 0, Corners = 0, Rips = 0, Coats = 0, Cracks = 0, Crowns = 0, Dust = 0, Litter = 0, Flakes = 0;
    int32 Left = 0;                 // places where something would have hung if there had been room

    static FPalmWallPlan Of(const FPalmWallStretch& On);
    /** Sheets that lie more than two deep, touch what they must not or reach over the end of the wall: should all be 0. */
    FIntVector Faults(const FPalmWallStretch& On) const;
};
