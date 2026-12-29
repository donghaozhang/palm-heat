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
    TeeWall, Shelves,
    // The shops that came later: records, flowers, bread, a barber.
    FloorDark, FloorClay, FloorCream, FloorChess, WallPlum, WallSage, WallWhite, WallWine, CoverWall, RecordBin, FlowerStand, FlowerShelf, HangPlant, BreadRack, BarberStation, BarberGlow, BarberChair,
    PoleGlow, Strip, Groove, SignRecords, SignFlowers, SignBakery, SignBarber, DeckRecords, DeckFlowers, DeckBakery, DeckBarber, Shapes };
enum EKind : int { Cafe, Surf, Gift, Records, Flowers, Bakery, Barber, Kinds };

struct FBlock { double X0, X1, Y0, Y1, Z0, Z1; };
struct FPane { double X, Y0, Y1, Z0, Z1; };
struct FWindow { double Y0, Y1, Low; };                 // Low: of its glass, above the floor
struct FLeaf { double X, Y; FBlock Is; };               // of a door: where it turns, and the box round it as it stands
struct FSeat { double X, Y; };                          // a chair on the pavement
struct FMetre { double X, Off; bool bLeft; };           // a metre of a wall at the side: its middle, and how far it is from the middle of the glass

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
    // Only of the shops of seven kinds:
    bool bOwnLeft = false, bOwnRight = false;           // the hall goes on there, and the next shop is in it: a wall of ours parts them
    std::vector<FMetre> Sides;                          // the walls at either side that the map has
    std::vector<double> Fronts;                         // how near one gets to the street, for each of the 81 lines from -1000 to 1000
    std::vector<FWindow> Panes;                         // what the glass of this front is made of
    std::vector<FBlock> Keep;                           // before the other doors of the hall: nothing goes there
};

/** One front on the avenue. */
struct FFront
{
    FPane Is{};
    FRoom Room;
    double Floor = 0.;
    int Seats = 0, Kind = -1;
    bool bTaken = false;
    double Mid() const { return (Is.Y0 + Is.Y1) * .5; }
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
    /** Where the room begins between two lines; the front may step back beside a bay. */
    double Front(double Y0, double Y1) const
    {
        double Is = -Room.Reveal;
        for (size_t K = 0; K < Room.Fronts.size(); ++K) if (const double Y = double(K) * 25. - 1000.; Y > Y0 - 13. && Y < Y1 + 13.) Is = std::min(Is, Room.Fronts[K]);
        return Is;
    }
    bool HasWay() const { return Room.bDoor && Room.Gap > 0.; }    // one comes in here; glass down to the ground may be a window all the same

    void Lamp(double X, double Y, double Z)
    {
        Put(Pendant, X, Y, Z); Put(PendantGlow, X, Y, Z);
        if (Room.Tall > Z + 30.) Fit(Cord, X, Y, Z + 27., 1., 1., (Room.Tall - Z - 27.) * .01);
    }
    void Ground(int Shape, double To)
    {
        const double From = -Room.Reveal - 1., Long = From - To, Wide = Left() - Right() - 2.;
        const int Rows = std::max(1, int(std::lround(Long / 100.))), Lines = std::max(1, int(std::lround(Wide / 100.)));
        for (int J = 0; J < Lines; ++J)
        {
            const double Y = Right() + 1. + (J + .5) * Wide / Lines, Half = Wide / Lines * .5 - 2., Near = std::min(From, Front(Y - Half, Y + Half) - 1.);
            for (int I = 0; I < Rows; ++I) Fit(Shape, Near - (I + .5) * (Near - To) / Rows, Y, .8, (Near - To) / Rows * .01, Wide / Lines * .01, 1.);
        }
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
        for (const double S : {-1., 1.}) if (Room.bDoor && Room.Half - Room.Gap > 110.) Put(Planter, -108., S * (Room.Half - (Room.Fronts.empty() ? 44. : 24.)), 0., S * 70., .8);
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

    // ---- Shops of seven kinds. Each has a floor, walls, a light and a window of its own, so that one knows it from across the avenue.
    double Rear = 0.;                                               // where the shop ends: at the far wall of the hall, or at one of ours before it

    void Set(int Shape, double X, double Y, double Z, double Yaw, double Sx, double Sy, double Sz) { Into.push_back({Shape, X, Y, Z, Yaw, Sx, Sy, Sz, 0.}); }
    double Lane() const { return HasWay() ? 82. : 40.; }            // half of what stays free from the door to the far end
    /** How far the wall at a side is, at a depth. */
    double Side(bool bLeft, double X) const
    {
        if (!(bLeft ? Room.bOwnLeft : Room.bOwnRight)) for (const FMetre& M : Room.Sides) if (M.bLeft == bLeft && std::fabs(M.X - X) <= 50.) return M.Off;
        return bLeft ? Left() : -Right();
    }
    /** Whether there is a flat wall at a side all along a thing that hangs there. */
    bool Solid(bool bLeft, double X, double Half) const
    {
        if (X - Half < Rear + 6.) return false;
        const double Y = Side(bLeft, X);
        if (bLeft ? Room.bOwnLeft : Room.bOwnRight) return X + Half < Front(bLeft ? Y - 40. : -Y, bLeft ? Y : 40. - Y) - 4.;
        double Has = 0.;
        for (const FMetre& M : Room.Sides) if (M.bLeft == bLeft && std::fabs(M.Off - Y) < 2.) Has += std::max(0., std::min(M.X + 50., X + Half) - std::max(M.X - 50., X - Half));
        return Has > Half * 2. - 1.;
    }
    void Hang(int Shape, bool bLeft, double X, double Z = 0., double Off = 2.) { const double Y = Side(bLeft, X) - Off; Put(Shape, X, bLeft ? Y : -Y, Z, bLeft ? -90. : 90.); }
    template <class FEach> void Along(double Wide, FEach&& Each, double Edge = 6.) const
    {
        const int Many = int((Left() - Right() - Edge * 2.) / Wide);
        for (int I = 0; I < Many; ++I) Each((Left() + Right()) * .5 + (I - (Many - 1) * .5) * Wide, I);
    }
    double Middle() const { return (Left() + Right()) * .5; }

    /** The floor, and the walls round the shop. Low: another skin for the lowest metre. Where the hall goes on, behind or beside, the wall is ours. */
    void Shell(int Floor, int Wall, int Low, double Far)
    {
        Rear = Room.Deep < Far + 110. ? -Room.Deep : -Far;
        Ground(Floor, Rear + 1.);
        const auto Rise = [&](double X, double Y, double Yaw, double Wide)
        {
            const double From = Low == Wall ? 0. : 100., Step = (Room.Tall - From) / std::max(1., std::round((Room.Tall - From) / 100.));
            if (From > 0.) Set(Low, X, Y, 0., Yaw, 1., Wide * .01, 1.);
            for (double Z = From; Z < Room.Tall - 1.; Z += Step) Set(Wall, X, Y, Z, Yaw, 1., Wide * .01, Step * .01);
        };
        const double L = Side(true, Rear + 40.), R = -Side(false, Rear + 40.);
        if (Rear > 1. - Room.Deep)
        {
            const int Many = std::max(1, int(std::lround((L - R) / 100.)));
            for (int I = 0; I < Many; ++I) Rise(Rear + 1., R + (I + .5) * (L - R) / Many, 0., (L - R) / Many);
        }
        else for (const double Y : Room.Walls) if (Inside(Y, 44.)) Rise(Rear + 1., Y, 0., 100.);
        for (const FMetre& M : Room.Sides) if (M.X > Rear + 40.) Rise(M.X, M.bLeft ? M.Off - 1. : 1. - M.Off, M.bLeft ? -90. : 90., 100.);
        Part(Wall, Low, Rear);
    }
    /** Our walls to the shops beside this one. */
    void Part(int Wall, int Low, double To)
    {
        for (const bool bLeft : {true, false})
        {
            if (!(bLeft ? Room.bOwnLeft : Room.bOwnRight)) continue;
            const double Y = bLeft ? Left() : Right(), Near = Front(Y - 8., Y + 8.), Long = Near - To, From = Low == Wall ? 0. : 100.;
            const int Many = std::max(1, int(std::lround(Long / 100.))), High = std::max(1, int(std::lround((Room.Tall - From) / 100.)));
            for (int K = 0; K < Many; ++K)
            {
                const double X = Near - (K + .5) * Long / Many;
                if (From > 0.) Set(Low, X, Y, 0., bLeft ? -90. : 90., 1., Long / Many * .01, 1.);
                for (int I = 0; I < High; ++I) Set(Wall, X, Y, From + I * (Room.Tall - From) / High, bLeft ? -90. : 90., 1., Long / Many * .01, (Room.Tall - From) / High * .01);
            }
        }
    }
    /** What the street sees first: goods on a stand behind each pane, and the name above them. A doorway has nothing before it. */
    void Window(int Deck, int Sign)
    {
        const auto Behind = [&](double Y) { return Front(Y - 60., Y + 60.) - 30.; };
        if (HasWay())
        {
            // A little smaller, so that the leaves of the door swing free of it.
            if (Room.Half - Room.Gap > 160.) for (const double S : {-1., 1.}) Put(Deck, Behind(S * (Room.Half - 60.)) + 4., S * (Room.Half - 60.), 0., 0., .8);
            for (const FWindow& Each : Room.Wings) if (Each.Y1 - Each.Y0 > 156. && Each.Low < 70.) Put(Deck, Behind((Each.Y0 + Each.Y1) * .5), (Each.Y0 + Each.Y1) * .5);
            return;
        }
        std::vector<double> At;
        for (const FWindow& Each : Room.Panes) if (Each.Y1 - Each.Y0 > 156. && Inside((Each.Y0 + Each.Y1) * .5, 73.)) At.push_back((Each.Y0 + Each.Y1) * .5);
        for (const double Y : At) Put(Deck, Behind(Y), Y);
        if (At.empty()) return;
        const double Y = At[At.size() / 2], Z = Room.GlassTop - 42.;
        Set(Sign, -Room.Reveal - 6., Y, Z, 0., .58, .58, .58);
        for (const double S : {-50., 50.}) if (Room.Tall > Z + 40.) Fit(Cord, -Room.Reveal - 6., Y + S, Z + 30., 1., 1., (Room.Tall - Z - 30.) * .01);
        Put(OpenCard, -5., At[0] - 66., Room.GlassLow < 14. ? 176. : Room.GlassLow + 142.);
    }
    /** A long light under the ceiling, as white as the day. */
    void Light(double X, double Y)
    {
        const double Z = std::min(Room.Tall - 34., 312.);
        if (!Inside(Y, 60.) || X < Rear + 40.) return;
        Put(Strip, X, Y, Z);
        for (const double S : {-44., 44.}) Fit(Cord, X, Y + S, Z + 3., 1., 1., (Room.Tall - Z - 3.) * .01);
    }
    void Plant(double X, double Y, double Z)
    {
        if (!Inside(Y, 30.) || X < Rear + 40.) return;
        Put(HangPlant, X, Y, Z);
        Fit(Cord, X, Y, Z + 44., 1., 1., (Room.Tall - Z - 44.) * .01);
    }
    double Over() const { return std::min(Room.Tall - 58., 306.); }  // the middle of a sign on the far wall

    void SurfShop()
    {
        Shell(FloorOak, WallBeads, WallBeads, 600.);
        Along(100., [&](double Y, int) { Put(TeeWall, Rear + 3., Y); });
        if (HasWay()) Put(SignSurf, Rear + 8., Middle(), Over());
        const double Stand = Left() - 164.;
        if (Stand - 152. > Lane()) Put(Boards, Rear + 88., Stand);
        for (const double X : {-250., -372.}) for (const double S : {-1., 1.})
            if (const double Y = S * (Lane() + 84.); X > Rear + 150. && Inside(Y, 78.) && !(S > 0. && Stand - 152. > Lane() && X < Rear + 170.)) Put(Rail, X, Y, 0., X < -300. ? 8. : -6.);
        for (const double X : {-150., -330.}) for (const double Y : {-210., 0., 210.}) Light(X, Y);
        Window(DeckSurf, SignSurf);
        Door();
    }
    void GiftShop()
    {
        Shell(FloorOak, WallTiles, WallTiles, 600.);
        Along(100., [&](double Y, int) { Put(Shelves, Rear + 20., Y); });
        if (HasWay()) Put(SignGift, Rear + 8., Middle(), Over());
        for (const double X : {-230., -385.}) for (const double S : {-1., 1.})
            if (const double Y = S * (Lane() + 84.); X > Rear + 130. && Inside(Y, 80.)) { Put(DeckGift, X, Y, 0., S * 9.); Lamp(X, Y, 226.); }
        Window(DeckGift, SignGift);
        Door();
    }
    void RecordShop()
    {
        Shell(FloorDark, WallPlum, WallPlum, 560.);
        Along(200., [&](double Y, int) { Put(CoverWall, Rear + 2., Y); });
        for (const bool bLeft : {true, false}) for (const double X : {-222., -424.}) if (Solid(bLeft, X, 100.)) Hang(CoverWall, bLeft, X);
        // Bins to leaf through on both hands, and a way between them.
        for (const double X : {-222., -372.}) for (const double S : {-1., 1.}) for (const double Off : {52., 154., 256.})
            if (const double Y = S * (Lane() + Off); X > Rear + 120. && Inside(Y, 58.)) { Put(RecordBin, X, Y); if (Off > 100. || Room.Half < 120.) Lamp(X, Y, 232.); }
        if (HasWay()) Put(SignRecords, Rear + 8., Middle(), Over());
        if (HasWay() && Inside(Middle() - 156., 46.)) Put(Groove, Rear + 8., Middle() - 156., Over());
        if (!HasWay()) Put(Groove, Rear + 8., Middle(), Over());
        if (HasWay() && Room.Half - Room.Gap > 160.) Put(Groove, -12., Room.Half - 78., 236., 0., .62);
        Window(DeckRecords, SignRecords);
        Door();
    }
    void FlowerShop()
    {
        Shell(FloorClay, WallSage, WallSage, 500.);
        Along(102., [&](double Y, int) { Put(FlowerShelf, Rear + 19., Y); });
        if (HasWay()) Put(SignFlowers, Rear + 8., Middle(), Over() + 4.);
        for (const double X : {-196., -330.}) for (const double S : {-1., 1.}) for (const double Off : {76., 222.})
            if (const double Y = S * (Lane() + Off); X > Rear + 110. && Inside(Y, 74.)) Put(FlowerStand, X, Y, 0., S * -5.);
        for (const double Y : {-300., -100., 100., 300.}) { Plant(-104., Y, 214.); Plant(-264., Y + 50., 222.); }
        for (const double Y : {-200., 0., 200.}) Light(-180., Y);
        Window(DeckFlowers, SignFlowers);
        Door();
    }
    void BreadShop()
    {
        Shell(FloorCream, WallWhite, WallWhite, 560.);
        Along(100., [&](double Y, int) { Put(BreadRack, Rear + 22., Y); Put(BackGlow, Rear + 22., Y); });
        const double Desk = Rear + 186.;
        // One end of the counter is left open for whoever works there.
        Along(100., [&](double Y, int I) { if (I) { Put(Counter, Desk, Y); Lamp(Desk + 4., Y, 224.); } }, 10.);
        int Many = 0;
        Along(100., [&](double, int) { ++Many; }, 10.);
        const double First = Middle() - (Many - 1) * 50. + 100.;
        for (int I = 0; I + 1 < Many; ++I) if (I == 0) Put(Till, Desk, First, 107., 180.); else if (I % 5 == 2 || I % 5 == 4) { const double Y = First + I * 100. - 34. * (I % 5 == 4); if (Y + 60. < First + (Many - 2) * 100. + 52.) { Put(Case, Desk + 4., Y, 107.); Put(CaseGlow, Desk + 4., Y, 107.); } }
        // The prices are on the wall, and beside them the name, if it does not hang in the window.
        Put(Menu2, Rear + 8., Middle() - (HasWay() && Left() - Right() > 380. ? 104. : 0.), Over());
        if (HasWay() && Left() - Right() > 380.) Put(SignBakery, Rear + 8., Middle() + 82., Over());
        for (const double S : {-1., 1.}) if (const double Y = S * (Lane() + 82.); -212. > Desk + 110. && Inside(Y, 78.)) Put(DeckBakery, -218., Y, 0., S * 6.);
        Window(DeckBakery, SignBakery);
        Door();
    }
    void BarberShop()
    {
        Shell(FloorChess, WallBeads, WallWine, 470.);
        // Mirrors along the far wall and a chair before each; one is turned to the street, as it waits for the next.
        Along(130., [&](double Y, int I) { Put(BarberStation, Rear + 4., Y); Put(BarberGlow, Rear + 4., Y); Put(BarberChair, Rear + 128., Y, 0., I == 0 ? 24. : I % 2 ? 196. : 166.); }, 4.);
        if (HasWay()) Put(SignBarber, Rear + 8., Middle(), Over() + 2.);
        for (const bool bLeft : {true, false})
        {
            if (Solid(bLeft, -190., 50.)) Hang(bLeft ? Frame2 : Frame0, bLeft, -190., 172., 3.);
            for (const double X : {-150., -212.}) if (const double Y = Side(bLeft, X) - 30.; X > Rear + 190. && Solid(bLeft, X, 30.) && Y > Lane() + 26.) Put(Chair, X, bLeft ? Y : -Y, 0., bLeft ? -90. : 90.);
        }
        for (const double Y : {-210., -70., 70., 210.}) Light(-240., Y);
        Window(DeckBarber, SignBarber);
        // The pole that says what it is without a word.
        const size_t Decks = Into.size();
        for (size_t I = 0; I < Decks; ++I) if (const FPut Is = Into[I]; Is.Shape == DeckBarber) Put(PoleGlow, Is.X, Is.Y, 0., 0., Is.Sx);
        Door();
    }
};

/** Nobody has to walk round anything within a metre and a half of the doorway. */
inline bool InTheWay(const FRoom& Room, const FPut& P)
{
    if (P.Shape > WallBeads && (P.Shape < FloorDark || P.Shape > WallWine) && std::any_of(Room.Keep.begin(), Room.Keep.end(), [&](const FBlock& B) { return P.X > B.X0 && P.X < B.X1 && P.Y > B.Y0 && P.Y < B.Y1; })) return true;
    if (!Room.bDoor || Room.Gap <= 0.) return false;
    if (P.Shape <= WallBeads || (P.Shape >= Pendant && P.Shape <= Cord) || (P.Shape >= Neon && P.Shape <= Pull) || (P.Shape >= FloorDark && P.Shape <= WallWine) || P.Shape == HangPlant || P.Shape == Strip || P.Shape == Groove) return false;
    return P.X > -165. && std::fabs(P.Y) < Room.Gap + 34.;
}

/** bSeven: each kind has its own look. Else the three kinds of before. */
inline void Furnish(const FRoom& Room, int Kind, bool bSeven, std::vector<FPut>& Into)
{
    FPlanner Plan{Room, Into};
    if (Kind == Cafe)
    {
        Plan.Coffee();
        if (bSeven) Plan.Part(WallSlats, WallSlats, -Room.Deep);
    }
    else if (!bSeven) Plan.Things(Kind == Surf);
    else if (Kind == Surf) Plan.SurfShop();
    else if (Kind == Gift) Plan.GiftShop();
    else if (Kind == Records) Plan.RecordShop();
    else if (Kind == Flowers) Plan.FlowerShop();
    else if (Kind == Bakery) Plan.BreadShop();
    else Plan.BarberShop();
    Into.erase(std::remove_if(Into.begin(), Into.end(), [&](const FPut& P) { return InTheWay(Room, P); }), Into.end());
}

/** The fronts of the avenue in their order. Panes in one plane with a post between them are one window, the doorway is between the hinges of two leaves, and the windows beside a door that look into the
    same hall are of the same shop. Seen: how many there were, Bare: those with no room behind them. */
inline std::vector<FFront> Find(std::vector<FPane> Panes, const std::vector<FLeaf>& Leaves, const std::vector<FSeat>& Chairs, const std::vector<FBlock>& Walls, const std::vector<FBlock>& Flats, int& Seen, int& Bare)
{
    std::sort(Panes.begin(), Panes.end(), [](const FPane& A, const FPane& B) { return A.Y0 < B.Y0; });
    std::vector<FFront> All;
    for (const FPane& Pane : Panes)
    {
        // The leaves of the doors have glass, too, but that hangs a little behind.
        const double Y = (Pane.Y0 + Pane.Y1) * .5, Z = (Pane.Z0 + Pane.Z1) * .5;
        if (Pane.Y1 - Pane.Y0 < 130. && std::any_of(Leaves.begin(), Leaves.end(), [&](const FLeaf& L) { return Pane.X >= L.Is.X0 - 4. && Pane.X <= L.Is.X1 + 4. && Y >= L.Is.Y0 - 4. && Y <= L.Is.Y1 + 4. && Z >= L.Is.Z0 - 4. && Z <= L.Is.Z1 + 4.; })) continue;
        const auto Same = std::find_if(All.begin(), All.end(), [&](const FFront& F) { return std::fabs(F.Is.X - Pane.X) < 12. && std::fabs(F.Is.Z0 - Pane.Z0) < 12. && Pane.Y0 - F.Is.Y1 < 45. && Pane.Y1 > F.Is.Y0 - 45.; });
        const bool bNew = Same == All.end();
        FFront& Front = bNew ? All.emplace_back() : *Same;
        if (!bNew) { Front.Is.Y0 = std::min(Front.Is.Y0, Pane.Y0); Front.Is.Y1 = std::max(Front.Is.Y1, Pane.Y1); }
        else Front.Is = Pane;
        Front.Room.Panes.push_back({Pane.Y0, Pane.Y1, Pane.Z0});
    }
    Seen = int(All.size());
    All.erase(std::remove_if(All.begin(), All.end(), [&](FFront& F) { return F.Is.Y1 - F.Is.Y0 < 150. || !Measure(Walls, Flats, F.Is, F.Room, F.Floor); }), All.end());
    Bare = Seen - int(All.size());
    for (FFront& Each : All)
    {
        const double Mid = Each.Mid();
        for (FWindow& W : Each.Room.Panes) W = {W.Y0 - Mid, W.Y1 - Mid, W.Low - Each.Floor};
        for (const FSeat& Chair : Chairs) Each.Seats += Chair.X > Each.Is.X && Chair.X < Each.Is.X + 1100. && std::fabs(Chair.Y - Mid) < 1000.;
        if (!Each.Room.bDoor) continue;
        for (const FLeaf& Leaf : Leaves)
        {
            if (std::fabs(Leaf.X - Each.Is.X) > 40. || std::fabs(Leaf.Y - Mid) > Each.Room.Half || std::fabs(Leaf.Y - Mid) < 50.) continue;
            Each.Room.Gap = std::max(Each.Room.Gap, std::fabs(Leaf.Y - Mid));
            Each.Room.Head = std::max(Each.Room.Head, Leaf.Is.Z1 - Each.Floor);
        }
        for (FFront& Other : All)
        {
            const double Off = Other.Mid() - Mid;
            if (Other.Room.bDoor || Other.bTaken || std::fabs(Off) > 960. || std::fabs(Other.Is.X - Each.Is.X) > 12. || std::fabs(Other.Floor - Each.Floor) > 5. || Off > Each.Room.Left || -Off > Each.Room.Right) continue;
            Other.bTaken = true;
            Each.Room.Wings.push_back({Other.Is.Y0 - Mid, Other.Is.Y1 - Mid, Other.Is.Z0 - Other.Floor});
        }
    }
    All.erase(std::remove_if(All.begin(), All.end(), [](const FFront& F) { return F.bTaken; }), All.end());
    return All;
}

/** As it was with three kinds: a door with chairs outside is a cafe, the others take turns. */
inline void ShareThree(std::vector<FFront>& All)
{
    const int Many = int(All.size());
    for (int I = 0; I < Many; ++I) if (All[I].Room.bDoor && All[I].Seats > 3 && (I == 0 || All[I - 1].Kind != Cafe)) All[I].Kind = Cafe;
    for (int I = 0, Turn = 0; I < Many; ++I)
        if (All[I].Kind < 0)
        {
            const int Before = I ? All[I - 1].Kind : -1, After = I + 1 < Many ? All[I + 1].Kind : -1, Row[] = {Surf, Gift, Cafe};
            for (int K = 0; K < 3; ++K) if (const int Is = Row[(Turn + K) % 3]; Is != Before && Is != After) { All[I].Kind = Is; Turn = (Turn + K + 1) % 3; break; }
        }
}

/** Who sells what: what suits the front, less what the avenue has already, and never the same as next door. Nothing is left to chance, so it is the same every time. */
inline void ShareSeven(std::vector<FFront>& All)
{
    const int Many = int(All.size());
    // One cafe on the whole avenue: the door that has windows on either side, and of those the one with most chairs outside.
    int Best = -1, Most = -1;
    for (int I = 0; I < Many; ++I)
        if (const FRoom& Room = All[I].Room; Room.Gap > 0. && Room.Half > 200. && Room.Deep > 420.)
            if (const int Is = int(Room.Wings.size()) * 1000 + All[I].Seats; Is > Most) { Most = Is; Best = I; }
    if (Best >= 0) All[Best].Kind = Cafe;
    int Used[Kinds] = {};
    for (int I = 0; I < Many; ++I)
    {
        if (All[I].Kind >= 0) continue;
        const FRoom& Room = All[I].Room;
        // Narrow windows, windows, doors, long windows.
        const int Look = Room.Gap > 0. ? 2 : Room.Half < 120. ? 0 : Room.Half < 350. ? 1 : 3;
        static constexpr int Suits[Kinds][4] = {{-99, -99, -99, -99}, {0, 14, 20, 30}, {10, 10, 10, 10}, {10, 16, 28, 18}, {28, 18, 12, 10}, {14, 26, 16, 14}, {30, 12, 10, 0}};
        const int Before = I ? All[I - 1].Kind : -1, After = I + 1 < Many ? All[I + 1].Kind : -1;
        int Now = Gift, Top = -999;
        for (int K = 0; K < Kinds; ++K) if (const int Is = Suits[K][Look] - 20 * Used[K]; K != Before && K != After && Is > Top) { Top = Is; Now = K; }
        All[I].Kind = Now;
        ++Used[Now];
    }
}

/** Shops that look into one hall get a wall between them, half way from glass to glass. How near the front is and where the walls at the sides are is taken line by line, since bays and piers stand out.
    Windows into a side street and the other doors of a hall stay free. */
inline void Divide(std::vector<FFront>& All, const std::vector<FBlock>& Walls, const std::vector<FBlock>& Flats, const std::vector<FBlock>& Glasses, const std::vector<FLeaf>& Leaves)
{
    const auto Edge = [](const FFront& F, bool bUp)
    {
        double Y = bUp ? F.Is.Y1 : F.Is.Y0;
        for (const FWindow& W : F.Room.Wings) Y = bUp ? std::max(Y, F.Mid() + W.Y1) : std::min(Y, F.Mid() + W.Y0);
        return Y;
    };
    for (size_t I = 0; I + 1 < All.size(); ++I)
    {
        FFront &A = All[I], &B = All[I + 1];
        const double Up = Edge(A, true), Low = Edge(B, false), At = (Up + Low) * .5;
        if (std::fabs(A.Floor - B.Floor) > 5. || std::fabs(A.Is.X - B.Is.X) > 150. || Low < Up || (A.Mid() + A.Room.Left < Low && B.Mid() - B.Room.Right > Up)) continue;
        A.Room.Left = At - A.Mid() - 4.; A.Room.bOwnLeft = true;
        B.Room.Right = B.Mid() - At - 4.; B.Room.bOwnRight = true;
    }
    for (FFront& Each : All)
    {
        FRoom& Room = Each.Room;
        const double X = Each.Is.X, Mid = Each.Mid(), Z = Each.Floor + 140.;
        Room.Fronts.clear();
        Room.Sides.clear();
        Room.Keep.clear();
        for (int K = -40; K <= 40; ++K)
        {
            // To the wall in front, and no farther than there is a floor to stand on.
            const double Near = Reach(Walls, X - 150., Mid + K * 25., Z, true, 1., 150. - Room.Reveal) - 150.;
            double Is = Near, Ground = 0.;
            while (Is > Near - 120. && !Level(Flats, X + Is - 6., Mid + K * 25., Each.Floor + 4., false, 8., Ground)) Is -= 10.;
            Room.Fronts.push_back(Is > Near - 120. ? Is : Near);
        }
        for (const FLeaf& Leaf : Leaves)
        {
            const FBlock& B = Leaf.Is;
            if ((std::fabs(Leaf.X - X) < 40. && std::fabs(Leaf.Y - Mid) < Room.Half) || B.Z0 > Each.Floor + 90. || B.Z1 < Each.Floor + 90.) continue;
            if (B.X1 < X - Room.Deep - 40. || B.X0 > X || B.Y0 > Mid + Room.Left + 60. || B.Y1 < Mid - Room.Right - 60.) continue;
            Room.Keep.push_back({B.X0 - X - 90., B.X1 - X + 90., B.Y0 - Mid - 90., B.Y1 - Mid + 90., 0., 0.});
        }
        for (const bool bLeft : {true, false})
        {
            if (bLeft ? Room.bOwnLeft : Room.bOwnRight) continue;
            for (double At = -78.; At > 40. - Room.Deep; At -= 100.)
            {
                double Least = 1e9, Most = 0.;
                for (const double D : {-47., 0., 47.}) { const double Is = Reach(Walls, X + At + D, Mid, Z, false, bLeft ? 1. : -1., 1000.); Least = std::min(Least, Is); Most = std::max(Most, Is); }
                const double Y = bLeft ? Mid + Least : Mid - Least;
                if (Most > 995. || Most - Least > 2.) continue;
                // What stands under the open sky is a garden wall beyond the house, not a side of the hall.
                if (double Roof = 0.; !Level(Flats, X + At, bLeft ? Y - 12. : Y + 12., Z, true, 420., Roof)) continue;
                const auto There = [&](const FBlock& G) { return G.X0 < X + At + 50. && G.X1 > X + At - 50. && G.Y0 < Y + 45. && G.Y1 > Y - 45. && G.Z1 > Each.Floor + 20. && G.Z0 < Each.Floor + 330.; };
                if (std::any_of(Glasses.begin(), Glasses.end(), There) || std::any_of(Leaves.begin(), Leaves.end(), [&](const FLeaf& L) { return There(L.Is); })) continue;
                Room.Sides.push_back({At, Least, bLeft});
            }
        }
    }
}
}
