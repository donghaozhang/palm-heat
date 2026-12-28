#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

// Where things go in a shop that one sees through its glass. No engine in here, so that Tools/ShopDepth/plan.cpp can try it with boxes from anywhere.
// A place is reckoned from the middle of the glass, on the floor inside: X towards the street, so that the room has X below 0; Y to the left of whoever stands before the
// glass; Z up; centimetres. Shapes are made by Tools/ShopDepth/kit.py, in this order.
namespace PalmShopPlan
{
enum EShape : int { FloorChecker, FloorOak, WallSlats, WallTiles, WallBeads, Counter, BackBarA, BackBarB, BackGlow, Menu0, Menu1, Menu2, Espresso, Case, CaseGlow, Till, Stool, Table, Chair, Pendant,
    PendantGlow, Cord, Planter, Bench, Frame0, Frame1, Frame2, Frame3, SignCafe, SignSurf, SignGift, DeckCafe, DeckSurf, DeckGift, Neon, NeonBack, Hours, OpenCard, Bronze, Plate, Pull, Boards, Rail,
    TeeWall, Shelves, Shapes };
enum EKind : int { Cafe, Surf, Gift, Kinds };

struct FBlock { double X0, X1, Y0, Y1, Z0, Z1; };
struct FPane { double X, Y0, Y1, Z0, Z1; };
struct FWindow { double Y0, Y1, Low; };                 // Low: of its glass, above the floor

/** What has been measured behind one front. */
struct FRoom
{
    double Deep = 0., Right = 0., Left = 0., Tall = 0.; // to the far wall, to the walls on either side, to the ceiling: all above 0
    double Half = 0., GlassLow = 0., GlassTop = 0.;     // of the glass that has the door, or of the only window
    bool bDoor = false;                                 // the glass reaches the floor
    double Gap = 0., Head = 0.;                         // half of the doorway, and how high the doors are; 0: none was found
    double Reveal = 26.;                                // from the glass to the face of the wall inside
    std::vector<FWindow> Wings;                         // more windows of the same shop
    std::vector<double> Walls;                          // the middles of the metres along the far wall where it is as far as Deep says
};

/** How far one can go from a point along X or Y before a wall; Far, if there is none. */
inline double Reach(const std::vector<FBlock>& Walls, double X, double Y, double Z, bool bAlongX, double Way, double Far)
{
    double Best = Far;
    for (const FBlock& B : Walls)
    {
        if (Z < B.Z0 || Z > B.Z1 || (bAlongX ? Y < B.Y0 || Y > B.Y1 : X < B.X0 || X > B.X1)) continue;
        const double Near = bAlongX ? (Way > 0. ? B.X0 - X : X - B.X1) : (Way > 0. ? B.Y0 - Y : Y - B.Y1);
        if (Near > 0. && Near < Best) Best = Near;
    }
    return Best;
}

/** The next flat thing below a point, or above it; false when there is none within Far. */
inline bool Level(const std::vector<FBlock>& Flats, double X, double Y, double Z, bool bUp, double Far, double& Is)
{
    bool bHas = false;
    for (const FBlock& B : Flats)
    {
        if (X < B.X0 || X > B.X1 || Y < B.Y0 || Y > B.Y1) continue;
        const double At = bUp ? B.Z0 : B.Z1, Off = bUp ? At - Z : Z - At;
        if (Off < 0. || Off > Far || (bHas && (bUp ? At >= Is : At <= Is))) continue;
        Is = At; bHas = true;
    }
    return bHas;
}

/** The room behind a pane that looks along +X. Floor: how high it is there. False: there is none that is worth it. */
inline bool Measure(const std::vector<FBlock>& Walls, const std::vector<FBlock>& Flats, const FPane& Pane, FRoom& Room, double& Floor)
{
    const double Mid = (Pane.Y0 + Pane.Y1) * .5, Eye = Pane.Z0 + 74.;
    double Roof = 0.;
    if (!Level(Flats, Pane.X - 90., Mid, Eye, false, 260., Floor) || !Level(Flats, Pane.X - 90., Mid, Eye, true, 420., Roof)) return false;
    Room.Tall = Roof - Floor;
    Room.Half = (Pane.Y1 - Pane.Y0) * .5;
    Room.GlassLow = Pane.Z0 - Floor;
    Room.GlassTop = Pane.Z1 - Floor;
    Room.bDoor = Room.GlassLow < 14.;
    if (Room.Tall < 230.) return false;
    // From behind the wall that the glass stands in. The far wall is what most of the lines across the glass meet.
    const double X = Pane.X - 60., Z = Floor + 140.;
    std::vector<double> Deeps;
    for (int K = 0; K < 7; ++K) Deeps.push_back(Reach(Walls, X, Mid + Room.Half * (K - 3) / 3.4, Z, true, -1., 2400.) + 60.);
    std::sort(Deeps.begin(), Deeps.end());
    Room.Deep = Deeps[3];
    if (Room.Deep < 170.) return false;
    Room.Left = Room.Right = 2000.;
    for (const double Off : {60., .3 * Room.Deep, .6 * Room.Deep, .9 * Room.Deep})
    {
        if (Off < 60.) continue;
        Room.Left = std::min(Room.Left, Reach(Walls, Pane.X - Off, Mid, Z, false, 1., 2000.));
        Room.Right = std::min(Room.Right, Reach(Walls, Pane.X - Off, Mid, Z, false, -1., 2000.));
    }
    Room.Walls.clear();
    for (double Y = -950.; Y < 951.; Y += 100.)
        if (Y > 50. - Room.Right && Y < Room.Left - 50.)
        {
            const double A = Reach(Walls, X, Mid + Y - 46., Z, true, -1., 2400.) + 60., B = Reach(Walls, X, Mid + Y + 46., Z, true, -1., 2400.) + 60.;
            if (std::fabs(A - Room.Deep) < 6. && std::fabs(B - Room.Deep) < 6.) Room.Walls.push_back(Y);
        }
    return Room.Left + Room.Right > 180.;
}

struct FPut { int Shape; double X, Y, Z, Yaw, Sx, Sy, Sz, Pitch; };

struct FPlanner
{
    const FRoom& Room;
    std::vector<FPut>& Into;

    void Put(int Shape, double X, double Y, double Z = 0., double Yaw = 0., double Size = 1.) { Into.push_back({Shape, X, Y, Z, Yaw, Size, Size, Size, 0.}); }
    void Fit(int Shape, double X, double Y, double Z, double Sx, double Sy, double Sz) { Into.push_back({Shape, X, Y, Z, 0., Sx, Sy, Sz, 0.}); }
    double Left() const { return std::min(Room.Left, 1000.); }
    double Right() const { return -std::min(Room.Right, 1000.); }
    bool Inside(double Y, double Half) const { return Y - Half > Right() + 4. && Y + Half < Left() - 4.; }

    void Lamp(double X, double Y, double Z)
    {
        Put(Pendant, X, Y, Z); Put(PendantGlow, X, Y, Z);
        if (Room.Tall > Z + 30.) Fit(Cord, X, Y, Z + 27., 1., 1., (Room.Tall - Z - 27.) * .01);
    }
    void Ground(int Shape, double To)
    {
        const double From = -Room.Reveal - 1., Long = From - To, Wide = Left() - Right() - 2.;
        const int Rows = std::max(1, int(std::lround(Long / 100.))), Lines = std::max(1, int(std::lround(Wide / 100.)));
        for (int I = 0; I < Rows; ++I)
            for (int J = 0; J < Lines; ++J) Fit(Shape, From - (I + .5) * Long / Rows, Right() + 1. + (J + .5) * Wide / Lines, .8, Long / Rows * .01, Wide / Lines * .01, 1.);
    }
    void Cover(int Shape, double Low)
    {
        const int Rows = std::max(1, int(std::lround((Room.Tall - Low) / 100.)));
        for (const double Y : Room.Walls) for (int I = 0; I < Rows; ++I) Fit(Shape, 1. - Room.Deep, Y, Low + I * (Room.Tall - Low) / Rows, 1., 1., (Room.Tall - Low) / Rows * .01);
    }
    /** A small table and those who sit there; the chairs stand so that one gets by. */
    void Seats(double X, double Y, double Turn, bool bLamp)
    {
        if (!Inside(Y, 92.)) return;
        Put(Table, X, Y, 0., Turn * 1.7);
        for (const double A : {Turn, Turn + 180.})
        {
            const double R = A * 3.14159265358979 / 180.;
            Put(Chair, X - std::cos(R) * 53., Y - std::sin(R) * 53., 0., A);
        }
        if (bLamp) Lamp(X, Y, 206.);
    }

    /** What makes a door of a pane: a frame one can hold on to, rails, plates at the foot, a sill, and who is in when. */
    void Door()
    {
        if (!Room.bDoor) return;
        const double Top = Room.GlassTop + 3., Edge = Room.Half + 3.5, Post = Top * .01;
        for (const double S : {-1., 1.}) Fit(Bronze, -2.5, S * Edge, Top * .5, .17, .10, Post);
        Fit(Bronze, -2.5, 0., Top + 1., .18, (Edge * 2. + 10.) * .01, .12);
        if (Room.Gap <= 0.) return;
        const double Side = Room.Half - Room.Gap - 7.;
        Fit(Bronze, -2.5, 0., Room.Head + 8.5, .17, (Edge * 2.) * .01, .11);
        Fit(Bronze, -4., 0., .9, .30, Room.Gap * .02, .018);
        for (const double S : {-1., 1.})
        {
            const double Mid = S * (Room.Gap + 7. + Side * .5);
            Fit(Bronze, -2.5, S * (Room.Gap + 3.5), Top * .5, .17, .10, Post);
            if (Side < 30.) continue;
            Fit(Bronze, -2.5, Mid, 15., .13, Side * .01, .30);
            Fit(Plate, 4.3, Mid, 3.5, 1., (Side - 8.) * .01, .23);
        }
        if (Side > 60.)
        {
            Put(Hours, -1.6, Room.Gap + 7. + Side * .32, 152.);
            Put(Neon, -9., -(Room.Gap + 7. + Side * .5), 206.); Put(NeonBack, -9., -(Room.Gap + 7. + Side * .5), 206.);
        }
    }

    void Coffee()
    {
        const double Back = -Room.Deep, Way = Room.bDoor ? std::max(Room.Gap, 90.) + 55. : 0.;
        Ground(FloorChecker, Back + 1.);
        Cover(WallSlats, 0.);
        // Along the far wall: bottles and cups; where the wall ends there, shelves close the view into the rest of the hall.
        int N = 0;
        std::vector<double> Bar;
        for (const double Y : Room.Walls) if (std::fabs(Y) < 420. && Inside(Y, 50.)) { Put(N++ % 2 ? BackBarB : BackBarA, Back + 22., Y); Put(BackGlow, Back + 22., Y); Bar.push_back(Y); }
        for (double Y = -950.; Y < 951.; Y += 100.)
            if (Inside(Y, 50.) && std::fabs(Y) > 420. && std::find(Room.Walls.begin(), Room.Walls.end(), Y) == Room.Walls.end()) Put(Shelves, Back + 24., Y);
        const bool bHigh = Room.Tall > 352.;
        if (bHigh && Bar.size() > 3) { Put(Menu0, Back + 30., 138., 299.); Put(Menu1, Back + 30., 0., 299.); Put(Menu2, Back + 30., -138., 299.); }
        if (bHigh && Inside(330., 110.)) Put(SignCafe, Back + 8., 330., 302.);
        int Which = 0;
        for (const double Y : {-265., -345., -425., -505., -585.}) if (bHigh && Inside(Y, 34.)) Put(Frame0 + Which++ % 4, Back + 5., Y, Y > -430. ? 304. : 178.);
        for (double X = -230.; X > Back + 200. && Room.Right < 990.; X -= 96.) Into.push_back({Frame0 + Which++ % 4, X, Right() + 4., 176., 90., 1., 1., 1., 0.});
        // The counter before it, with room for who works there.
        const double Desk = Back + 186.;
        if (Room.Deep > 420.)
        {
            for (const double Y : {-250., -150., -50., 50., 150., 250.}) if (Inside(Y, 50.)) Put(Counter, Desk, Y);
            if (Inside(-250., 50.)) { Put(Espresso, Desk - 3., -196., 107.); for (const double Y : {-98., -160., -222., -284.}) Put(Stool, Desk + 66., Y); }
            Put(Till, Desk, -72., 107., 180.);
            if (Inside(250., 50.)) for (const double Y : {56., 190.}) { Put(Case, Desk + 4., Y, 107.); Put(CaseGlow, Desk + 4., Y, 107.); }
            for (const double Y : {-244., -122., 0., 122., 244.}) if (Inside(Y, 26.)) Lamp(Desk + 4., Y, 218.);
        }
        // Tables on both hands of the way in.
        int Line = 0;
        for (double X = -292.; X > Desk + 190.; X -= 176., ++Line)
            for (const double S : {-1., 1.})
                for (const double Off : {0., 222., 444.}) Seats(X - Off * .12, S * (Way + 78. + Off + (Line % 2) * 46.), (Line * 50. + Off * .4 + (S > 0. ? 20. : 74.)), Line % 2 == 0);
        for (const double S : {-1., 1.}) if (Room.bDoor && Room.Half - Room.Gap > 110.) Put(Planter, -108., S * (Room.Half - 44.), 0., S * 70., .8);
        if (!Room.bDoor) { Put(DeckCafe, -Room.Reveal - 27., 0.); Put(OpenCard, -5., Room.Half * .5, 214.); }
        bool bCakes = true;
        for (const FWindow& Each : Room.Wings)
        {
            const double Mid = (Each.Y0 + Each.Y1) * .5, Half = (Each.Y1 - Each.Y0) * .5;
            if (Half < 78. || Each.Low > 70.) continue;
            Put(bCakes ? DeckCafe : Bench, -Room.Reveal - 27., Mid);
            Put(OpenCard, -5., Mid + (bCakes ? Half - 34. : 34. - Half), Each.Low + 190.);
            Lamp(-Room.Reveal - 46., Mid, 226.);
            bCakes = !bCakes;
        }
        Door();
    }

    void Things(bool bSurf)
    {
        // Deep halls get a wall of goods within sight.
        const double Back = -std::min(Room.Deep, 600.), Way = Room.bDoor ? std::max(Room.Gap, 80.) + 50. : 0.;
        Ground(FloorOak, Back + 1.);
        if (Room.Deep < 610.) Cover(bSurf ? WallBeads : WallTiles, 0.);
        for (double Y = -550.; Y < 551.; Y += 100.) if (Inside(Y, 54.)) Put(bSurf ? TeeWall : Shelves, Back + (bSurf ? 3. : 20.), Y);
        if (Room.Tall > 330.) Put(bSurf ? SignSurf : SignGift, Back + 34., 0., 294.);
        if (bSurf)
        {
            if (Inside(150., 156.) && Room.Deep > 400.) Put(Boards, Back + 96., std::min(Left() - 160., 190.));
            for (const double X : {-250., -372.}) if (X > Back + 150. && Inside(-150., 80.)) Put(Rail, X, -Way - 116., 0., X < -300. ? 8. : -6.);
        }
        else if (Room.Deep > 300.)
            for (const double S : {-1., 1.}) if (Inside(S * (Way + 104.), 80.)) Put(S > 0. ? DeckGift : DeckCafe, -250. - S * 34., S * (Way + 104.), 0., S * 12.);
        for (const double Y : {-150., 0., 150.}) if (Inside(Y, 30.)) Lamp(std::max(-230., Back + 90.), Y, 232.);
        const int Deck = bSurf ? DeckSurf : DeckGift;
        if (!Room.bDoor) for (double Y = 76. - Room.Half; Y < Room.Half - 60.; Y += 158.) { Put(Deck, -Room.Reveal - 27., Y + 4.); }
        if (!Room.bDoor) Put(OpenCard, -5., Room.Half - 36., Room.GlassLow + 190.);
        for (const FWindow& Each : Room.Wings) if (Each.Y1 - Each.Y0 > 156. && Each.Low < 70.) Put(Deck, -Room.Reveal - 27., (Each.Y0 + Each.Y1) * .5);
        Door();
    }
};

/** Nobody has to walk round anything within a metre and a half of the doorway. */
inline bool InTheWay(const FRoom& Room, const FPut& P)
{
    if (!Room.bDoor || Room.Gap <= 0.) return false;
    if (P.Shape <= WallBeads || (P.Shape >= Pendant && P.Shape <= Cord) || (P.Shape >= Neon && P.Shape <= Pull)) return false;
    return P.X > -165. && std::fabs(P.Y) < Room.Gap + 34.;
}

inline void Furnish(const FRoom& Room, int Kind, std::vector<FPut>& Into)
{
    FPlanner Plan{Room, Into};
    if (Kind == Cafe) Plan.Coffee(); else Plan.Things(Kind == Surf);
    Into.erase(std::remove_if(Into.begin(), Into.end(), [&](const FPut& P) { return InTheWay(Room, P); }), Into.end());
}
}
