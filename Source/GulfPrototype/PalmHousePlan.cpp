#include "PalmHousePlan.h"

using namespace PalmHouseInk;

namespace
{
using FModel = FPalmHouseModel;
using FWall = FPalmHouseWall;
using FOrder = FPalmHouseOrder;
constexpr double Narrow = 420., Seen = 1900.;       // a gap between two houses one looks into, and how far from the street

struct FDresser
{
    const FPalmHouseShape& Shape;
    const FOrder& Order;
    FPalmHouseDress& Into;
    FModel& Big;
    FModel& Fine;
    FRandomStream Rand;
    struct FTaken { double X0, Y0, X1, Y1; };
    TArray<FTaken> Taken;
    struct { FModel::FSpot On; double Half = 0.; bool bRound = false; } Tower;      // at the corner, from the second floor up; On: its middle

    FDresser(const FPalmHouseShape& InShape, const FOrder& InOrder, FPalmHouseDress& InInto) : Shape(InShape), Order(InOrder), Into(InInto), Big(InInto.Big), Fine(InInto.Fine), Rand(InOrder.Seed * 7919 + 13) {}

    bool Chance(double Share) { return Rand.FRand() < Share; }
    double Pick(double A, double B) { return A + (B - A) * Rand.FRand(); }
    int32 Among(int32 Many) { return FMath::Clamp(int32(Rand.FRand() * Many), 0, Many - 1); }
    double RoomAt(int32 Wall) const { return Order.Room.IsValidIndex(Wall) ? Order.Room[Wall] : 0.; }
    bool Street(int32 Wall) const { return Order.Street.IsValidIndex(Wall) && Order.Street[Wall] < FOrder::Fronts; }
    // How far a place on a wall is from the nearest front of the house, on the ground.
    double Behind(const FVector& At1) const
    {
        double Least = 1.e9;
        for (int32 W = 0; W < Shape.Walls.Num(); ++W)
        {
            const FWall& Is = Shape.Walls[W];
            if (!Street(W)) continue;
            const FVector D = At1 - Is.Spot.Foot;
            const double R = D.X * Is.Spot.Right.X + D.Y * Is.Spot.Right.Y, O = D.X * Is.Spot.Out.X + D.Y * Is.Spot.Out.Y, Side = FMath::Max(0., FMath::Max(-R, R - Is.Wide));
            Least = FMath::Min(Least, FMath::Sqrt(Side * Side + O * O));
        }
        return Least;
    }
    // Which wall is the face of the house.
    double Rank(int32 W) const { return RoomAt(W) * FMath::Min(1., Shape.Walls[W].Wide / 1500.) + (Street(W) ? 9000. - Order.Street[W] : 0.); }
    void At(const FModel::FSpot& Spot) { Big.On = Spot; Fine.On = Spot; }
    bool Held(int32 Wall, double R0, double R1, double Low) const
    {
        for (const FOrder::FKeep& K : Order.Keeps) if (K.Wall == Wall && R0 < K.R1 && R1 > K.R0 && Low < K.Up) return true;
        return false;
    }
    bool Afar(int32 Wall, double R) const
    {
        for (const FOrder::FKeep& K : Order.Afar) if (K.Wall == Wall && R > K.R0 && R < K.R1) return true;
        return false;
    }
    bool InTower(int32 Wall, double R) const
    {
        const FVector D = Shape.Walls[Wall].Spot.At(R, 0., 20.) - Tower.On.Foot;
        const double X = D.X * Tower.On.Right.X + D.Y * Tower.On.Right.Y, Y = D.X * Tower.On.Out.X + D.Y * Tower.On.Out.Y;
        return Tower.bRound ? X * X + Y * Y < Tower.Half * Tower.Half : FMath::Max(FMath::Abs(X), FMath::Abs(Y)) < Tower.Half;
    }
    bool InTower(int32 Wall, double R0, double R1) const { return InTower(Wall, R0) || InTower(Wall, (R0 + R1) * .5) || InTower(Wall, R1); }
    bool Kept(int32 Wall, double R0, double R1, double Low) const
    {
        for (const FOrder::FKeep& K : Order.Signs) if (K.Wall == Wall && R0 < K.R1 && R1 > K.R0 && Low < K.Up) return true;
        return Held(Wall, R0, R1, Low) || InTower(Wall, R0, R1);
    }
    // What is left of a piece of wall at that height.
    TArray<FVector2D> Open(int32 Wall, const FVector2D& Part, double U) const
    {
        TArray<FVector2D> Is;
        Is.Add(Part);
        for (const FOrder::FKeep& K : Order.Keeps)
        {
            if (K.Wall != Wall || K.Up <= U) continue;
            TArray<FVector2D> Left;
            for (const FVector2D& E : Is)
            {
                if (K.R1 <= E.X || K.R0 >= E.Y) { Left.Add(E); continue; }
                if (K.R0 - E.X > 60.) Left.Add(FVector2D(E.X, K.R0));
                if (E.Y - K.R1 > 60.) Left.Add(FVector2D(K.R1, E.Y));
            }
            Is = Left;
        }
        return Is;
    }

    // ---- small things

    void Rail(TConstArrayView<FVector2D> Path, double U, int32 Kind)
    {
        const TArray<FVector2D> Way = Straight(Path);
        const auto Along = [&](double Up, double R, int32 Sides, int32 Ink) { TArray<FVector> P; for (const FVector2D& E : Way) P.Add(FVector(E.X, U + Up, E.Y)); Fine.Pipe(P, R, Sides, Ink); };
        switch (Kind)
        {
        case 0:     // of a ship
            for (const double Up : {24., 48., 72.}) Along(Up, 1.7, 4, White);
            Along(98., 3., 6, White);
            Fine.Bars(Way, 155., U, U + 97., 2.4, White, 3.);
            break;
        case 1:     // iron bars
            Along(9., 1.6, 4, Iron);
            Along(99., 2.8, 5, Iron);
            Along(84., 1.4, 4, Iron);
            Fine.Bars(Way, U < 1000. ? 14. : 20., U + 9., U + 84., U < 1000. ? .9 : 1.1, Iron, 7.);
            Fine.Bars(Way, 170., U, U + 98., 2., Iron, 3.);
            break;
        case 2:     // boards in colour
            Along(98., 3., 5, White);
            Fine.Bars(Way, 165., U, U + 97., 2.6, White, 3.);
            for (int32 I = 0; I + 1 < Way.Num(); ++I)
            {
                const FVector2D D = Way[I + 1] - Way[I];
                const double Long = D.Size();
                const int32 Many = FMath::Max(1, FMath::RoundToInt32(Long / 165.));
                if (Long < 40.) continue;
                const FModel::FSpot Was = Big.On;
                FModel::FSpot Is = Was;
                Is.Foot = Was.At(Way[I].X, 0., Way[I].Y);
                Is.Right = Was.Way(D.X / Long, 0., D.Y / Long);
                Is.Out = Was.Way(-D.Y / Long, 0., D.X / Long);
                Big.On = Is;
                for (int32 K = 0; K < Many; ++K) Big.Box(Long * K / Many + 6., Long * (K + 1) / Many - 6., U + 12., U + 88., -2., 2., Boards(I + K), FModel::Open | FModel::Back);
                Big.On = Was;
            }
            break;
        }
    }
    // One house has them all alike, the next one of frosted glass, a third in two colours.
    int32 Boards(int32 I) const { return Order.Seed % 3 == 0 ? (I % 4 == 1 ? Second : Accent) : Order.Seed % 3 == 1 ? int32(GlassBlue) : int32(Accent); }
    // The same way, that much further out.
    static TArray<FVector2D> Wider(TConstArrayView<FVector2D> Way, double By)
    {
        TArray<FVector2D> Is;
        for (int32 I = 0; I < Way.Num(); ++I)
        {
            const auto Out = [&](int32 K) { const FVector2D D = (Way[K + 1] - Way[K]).GetSafeNormal(); return FVector2D(-D.Y, D.X); };
            const FVector2D A = Out(FMath::Max(0, I - 1)), B = Out(FMath::Min(Way.Num() - 2, I));
            Is.Add(Way[I] + (A + B) * (By / FMath::Max(.2, 1. + A.X * B.X + A.Y * B.Y)));
        }
        return Is;
    }
    // Without its bends that are hardly any.
    static TArray<FVector2D> Straight(TConstArrayView<FVector2D> Path) { TArray<FVector2D> Is; for (const FVector2D& P : Path) if (Is.Num() == 0 || (P - Is.Last()).Size() > 1.) Is.Add(P); return Is; }

    void Plant(double R, double U, double O, double Size, int32 Bloom = INDEX_NONE)
    {
        const FVector2D Foot[] = {{Size * .20, 0.}, {Size * .30, Size * .42}, {Size * .33, Size * .44}, {Size * .33, Size * .5}, {Size * .26, Size * .5}};
        Fine.Lathe(FVector(R, U, O), Foot, 8, Chance(.7) ? Pot : White);
        const int32 Many = 9 + Among(4);
        for (int32 I = 0; I < Many; ++I)
        {
            const double A = UE_DOUBLE_TWO_PI * (I + Rand.FRand() * .5) / Many, Long = Size * Pick(.7, 1.25), Rise = Size * Pick(.5, 1.3), W = Size * .13;
            const FVector D(FMath::Cos(A), 0., FMath::Sin(A)), S(-D.Z, 0., D.X), Base(R, U + Size * .48, O), Mid = Base + D * (Long * .45) + FVector(0., Rise, 0.), Tip = Base + D * Long + FVector(0., Rise * .55, 0.);
            Fine.Sheet({Base - S * (W * .4), Mid - S * W, Mid + S * W, Base + S * (W * .4)}, I % 3 ? Leaf : LeafDark);
            Fine.Sheet({Mid - S * W, Tip, Mid + S * W}, I % 3 ? Leaf : LeafDark);
            if (Bloom != INDEX_NONE && I % 2 == 0) Fine.Box(Tip.X - 4., Tip.X + 4., Tip.Y - 3., Tip.Y + 5., Tip.Z - 4., Tip.Z + 4., Bloom, FModel::Open);
        }
    }
    void Chair(double R, double U, double O, double Turn, int32 Ink)
    {
        const FModel::FSpot Was = Fine.On;
        Fine.On = Was.Moved(R, U, O).Turned(Turn);
        for (const double X : {-24., 24.}) { Fine.Pipe({FVector(X, 0., 26.), FVector(X, 42., 22.), FVector(X, 44., -22.), FVector(X, 88., -40.)}, 1.7, 4, White); Fine.Pipe({FVector(X, 0., -30.), FVector(X, 43., -10.)}, 1.7, 4, White); }
        Fine.Sheet({FVector(-23., 46., -20.), FVector(23., 46., -20.), FVector(23., 43., 22.), FVector(-23., 43., 22.)}, Ink);
        Fine.Sheet({FVector(-23., 87., -39.), FVector(23., 87., -39.), FVector(23., 46., -21.), FVector(-23., 46., -21.)}, Ink);
        Fine.On = Was;
    }
    void Table(double R, double U, double O)
    {
        const FVector2D Leg[] = {{20., 0.}, {20., 2.}, {3., 4.}, {3., 68.}, {34., 69.}, {34., 72.}, {.0, 72.}};
        Fine.Lathe(FVector(R, U, O), Leg, 10, White);
    }
    // Hangs over a rail at that height.
    void Towel(double R, double U, double O, double W, double Drop)
    {
        const int32 A = Chance(.5) ? int32(Turquoise) : Chance(.5) ? int32(Coral) : int32(Sun), B = White;
        constexpr int32 Stripes = 5;
        for (int32 I = 0; I < Stripes; ++I)
        {
            const double R0 = R - W * .5 + W * I / Stripes, R1 = R0 + W / Stripes, L0 = Drop + 3. * FMath::Sin(I * 1.7), L1 = Drop + 3. * FMath::Sin((I + 1) * 1.7);
            const int32 Ink = I % 2 ? B : A;
            Fine.Sheet({FVector(R0, U + 4., O + 1.), FVector(R1, U + 4., O + 1.), FVector(R1, U - L1, O + 6.), FVector(R0, U - L0, O + 6.)}, Ink);
            Fine.Sheet({FVector(R1, U + 4., O + 1.), FVector(R0, U + 4., O + 1.), FVector(R0, U - L0 * .7, O - 5.), FVector(R1, U - L1 * .7, O - 5.)}, Ink);
        }
    }
    void Umbrella(double R, double U, double O, double Size)
    {
        Fine.Pipe({FVector(R, U, O), FVector(R, U + 225., O)}, 2.4, 5, White);
        constexpr int32 Ribs = 12;
        for (int32 I = 0; I < Ribs; ++I)
        {
            const double A = UE_DOUBLE_TWO_PI * I / Ribs, B = UE_DOUBLE_TWO_PI * (I + 1) / Ribs;
            const FVector T(R, U + 252., O), P(R - FMath::Cos(A) * Size, U + 205., O + FMath::Sin(A) * Size), Q(R - FMath::Cos(B) * Size, U + 205., O + FMath::Sin(B) * Size);
            Big.Face({T, Q, P}, I % 2 ? ClothB : ClothA);
            Big.Face({T, P, Q}, I % 2 ? ClothB : ClothA);
            Fine.Sheet({P, Q, Q - FVector(0., 14., 0.), P - FVector(0., 14., 0.)}, I % 2 ? ClothB : ClothA);
        }
    }
    // A cooler in the window or a condenser on the wall.
    void Cooler(double R, double U, double O, double W, double H, double Deep)
    {
        Fine.Box(R - W * .5, R + W * .5, U - H * .5, U + H * .5, O, O + Deep, Cream, FModel::Open, 1.5);
        for (int32 I = 0; I < 6; ++I) Fine.Box(R - W * .42, R + W * .42, U - H * .36 + H * .12 * I, U - H * .36 + H * .12 * I + H * .035, O + Deep, O + Deep + .8, SteelDark, FModel::Front);
        Fine.Box(R - W * .5 + 4., R - W * .5 + 8., U - H * .5 - 16., U - H * .5, O, O + Deep * .8, Rust, FModel::Open);
        Fine.Box(R + W * .5 - 8., R + W * .5 - 4., U - H * .5 - 16., U - H * .5, O, O + Deep * .8, Rust, FModel::Open);
    }

    // ---- at the windows

    void Shutters(const FWall::FPane& P, double O)
    {
        const double W = P.Wide * .42, H0 = P.U - P.High * .5 - 2., H1 = P.U + P.High * .5 + 2.;
        for (const int32 Side : {-1, 1})
        {
            const double R0 = Side < 0 ? P.R - P.Wide * .5 - 12. - W : P.R + P.Wide * .5 + 12., R1 = R0 + W;
            Fine.Box(R0, R1, H0, H1, O, O + 4., Door, FModel::Open, 1.);
            const int32 Slats = FMath::Max(5, FMath::RoundToInt32((H1 - H0 - 16.) / 17.));
            for (int32 I = 0; I < Slats; ++I)
            {
                const double U = H0 + 9. + (H1 - H0 - 18.) * I / Slats, High = (H1 - H0 - 18.) / Slats;
                Fine.Quad(FVector(R0 + 5., U + High, O + 4.2), FVector(R1 - 5., U + High, O + 4.2), FVector(R1 - 5., U + 1., O + 7.), FVector(R0 + 5., U + 1., O + 7.), Door);
            }
        }
    }
    void Awning(const FWall::FPane& P, double O)
    {
        const double R0 = P.R - P.Wide * .5 - 16., R1 = P.R + P.Wide * .5 + 16., U1 = P.U + P.High * .5 + 22., U0 = U1 - 62., Deep = 82.;
        const int32 Stripes = FMath::Max(5, FMath::RoundToInt32((R1 - R0) / 24.)) | 1;
        for (int32 I = 0; I < Stripes; ++I)
        {
            const double A = R0 + (R1 - R0) * I / Stripes, B = R0 + (R1 - R0) * (I + 1) / Stripes;
            const int32 Ink = I % 2 ? ClothB : ClothA;
            Big.Sheet({FVector(A, U1, O + 1.), FVector(B, U1, O + 1.), FVector(B, U0, O + Deep), FVector(A, U0, O + Deep)}, Ink);
            Big.Sheet({FVector(A, U0, O + Deep), FVector(B, U0, O + Deep), FVector(B, U0 - 13., O + Deep), FVector((A + B) * .5, U0 - 20., O + Deep), FVector(A, U0 - 13., O + Deep)}, Ink);
        }
        Big.Sheet({FVector(R0, U1, O), FVector(R0, U0, O + Deep), FVector(R0, U0, O)}, ClothA);
        Big.Sheet({FVector(R1, U0, O + Deep), FVector(R1, U1, O), FVector(R1, U0, O)}, ClothA);
    }
    void Eyebrow(double R0, double R1, double U, double O, double Deep)
    {
        TArray<FVector2D> Plan = FModel::Round(R0, R1, O, O + Deep, Deep * .55, 4);
        Big.Slab(Plan, U, U + 10., Trim, Trim, Shade, 2.);
    }
    void FlowerBox(double R, double U, double O, double W)
    {
        Fine.Box(R - W * .5, R + W * .5, U - 22., U, O, O + 24., Chance(.5) ? int32(WoodDark) : int32(Pot), FModel::Open, 1.5);
        const int32 Bloom = Chance(.4) ? FlowerPink : Chance(.5) ? FlowerRed : FlowerYellow, Many = FMath::Max(5, FMath::RoundToInt32(W / 13.));
        for (int32 I = 0; I < Many; ++I)
        {
            const double X = R - W * .46 + W * .92 * (I + .5) / Many + Pick(-3., 3.), Z = O + Pick(8., 22.), Up = Pick(12., 24.), S = Pick(9., 14.);
            Fine.Sheet({FVector(X - S, U + Up, Z + 5.), FVector(X + S, U + Up + 3., Z - 3.), FVector(X + S * .4, U - 2., Z), FVector(X - S * .4, U - 2., Z)}, I % 2 ? Leaf : LeafDark);
            Fine.Sheet({FVector(X - S * .6, U + 3., Z + 5.), FVector(X + S * .6, U + 2., Z + 6.), FVector(X, U - Pick(18., 42.), O + 27.)}, Leaf);
            Fine.Box(X - 4.5, X + 4.5, U + Up - 2., U + Up + 6., Z, Z + 8., Bloom, FModel::Open);
        }
    }
    // Round over a window: a half disc that stands out a little, a hood round it and a stone at its top.
    void Arch(const FWall::FPane& P, double O)
    {
        const double R = P.Wide * .5 + 12., U = P.U + P.High * .5 + 10., Flat = .62;
        constexpr int32 Steps = 10;
        TArray<FVector2D> Plate;
        for (int32 I = 0; I <= Steps; ++I) { const double A = UE_DOUBLE_PI * I / Steps; Plate.Add(FVector2D(P.R - FMath::Cos(A) * (R - 9.), U + FMath::Sin(A) * (R - 9.) * Flat)); }
        Fine.Board(Plate, O, O + 2.5, Accent, Accent);
        for (int32 I = 0; I < Steps; ++I)
        {
            const double A = UE_DOUBLE_PI * I / Steps, B = UE_DOUBLE_PI * (I + 1) / Steps;
            const auto V = [&](double Q, double Size, double Out) { return FVector(P.R - FMath::Cos(Q) * Size, U + FMath::Sin(Q) * Size * Flat, Out); };
            Fine.Quad(V(A, R, O + 10.), V(B, R, O + 10.), V(B, R - 11., O + 10.), V(A, R - 11., O + 10.), Trim);
            Fine.Quad(V(A, R, O), V(B, R, O), V(B, R, O + 10.), V(A, R, O + 10.), Trim);
            Fine.Quad(V(A, R - 11., O + 10.), V(B, R - 11., O + 10.), V(B, R - 11., O), V(A, R - 11., O), Shade);
        }
        Fine.Box(P.R - 9., P.R + 9., U + R * Flat - 16., U + R * Flat + 12., O, O + 15., Trim, FModel::Open, 2.);
    }

    // The panes on the wall have been painted with it, whatever its colour is: glass goes over them. A window that is lit at night, see UPalmFarTown, stands just before it.
    static constexpr double Proud = 2.;
    // A room with its lamp on as one sees it from the street below: the ceiling, under it the far wall, darker towards the floor, the lamp, and what hangs in the window.
    // None of it takes a turn of the dice, or everything after it on the house would be another.
    void Room(double R0, double R1, double U0, double U1, double O, const FVector& Way)
    {
        const auto Any = [R0, U1](double Salt) { return FMath::Frac(FMath::Abs(FMath::Sin(R0 * 12.9898 + U1 * 78.233 + Salt * 37.719)) * 43758.5453); };
        // From A0 to A1 above and from B0 to B1 below.
        const auto Piece = [this, &Way](double A0, double A1, double Top, double B0, double B1, double Low, double Out, int32 Above, int32 Below)
        {
            const int32 First = Big.Corners.Num();
            Big.Face({FVector(A0, Top, Out), FVector(A1, Top, Out), FVector(B1, Low, Out), FVector(B0, Low, Out)}, Above, {Way, Way, Way, Way});
            for (int32 I = First + 2; I < Big.Corners.Num(); ++I) Big.Corners[I].Ink = Below;
        };
        // Curtains drawn to the sides and tied back, or a blind let down part of the way.
        const bool bBlind = Any(2.) < .35;
        const double W = R1 - R0, H = U1 - U0, Line = U0 + H * ((bBlind ? .36 : .46) + Any(1.) * .14);
        const double Down = bBlind ? H * (.16 + Any(3.) * .2) : 0., Ceiling = U1 - Down;
        const double La = bBlind ? 0. : W * (.17 + Any(4.) * .09), Lb = La * (.45 + Any(5.) * .3), Ra = bBlind ? 0. : W * (.17 + Any(6.) * .09), Rb = Ra * (.45 + Any(7.) * .3);
        const double Part = (U1 - Line) / H, Lm = FMath::Lerp(La, Lb, Part), Rm = FMath::Lerp(Ra, Rb, Part);
        Piece(R0 + La, R1 - Ra, Ceiling, R0 + Lm, R1 - Rm, Line, O, RoomTop, RoomWall);
        Piece(R0 + Lm, R1 - Rm, Line, R0 + Lb, R1 - Rb, U0, O, RoomWall, RoomLow);
        if (bBlind) Piece(R0, R1, U1, R0, R1, Ceiling, O, RoomCloth, RoomCloth);
        else
        {
            Piece(R0, R0 + La, U1, R0, R0 + Lb, U0, O, RoomCloth, RoomLow);
            Piece(R1 - Ra, R1, U1, R1 - Rb, R1, U0, O, RoomCloth, RoomLow);
        }
        // The lamp hangs clear of the bars in the middle.
        const double X = R0 + W * (Any(8.) < .5 ? .36 : .66), Z = Line + (Ceiling - Line) * .42, Hw = FMath::Min(15., W * .1);
        Piece(X - Hw * .55, X + Hw * .55, Z + 5.5, X - Hw, X + Hw, Z - 4.5, O + .4, RoomLamp, RoomLamp);
        Piece(X - .8, X + .8, FMath::Min(Ceiling, Z + 26.), X - .8, X + .8, Z + 5.5, O + .4, RoomLow, RoomLow);
        // A picture or a cupboard on the far wall.
        const double Pw = W * (.09 + Any(9.) * .06), Px = R0 + W * (Any(8.) < .5 ? .64 : .38), Ph = (Line - U0) * (.42 + Any(10.) * .3);
        Piece(Px - Pw, Px + Pw, U0 + Ph + (Line - U0) * .14, Px - Pw, Px + Pw, U0 + (Line - U0) * .14, O + .4, RoomLow, RoomLow);
    }
    // No two panes hang quite alike, so each shows a piece of the sky of its own. Low down the upper sash and the lower one are two.
    void Glaze(double R0, double R1, double U0, double U1, double O, int32 Ink)
    {
        const auto Lean = [](double A, double B) { return (FMath::Frac(FMath::Abs(FMath::Sin(A * 12.9898 + B * 78.233)) * 43758.5453) - .5) * .07; };
        if (Ink == Lit) { Room(R0, R1, U0, U1, O, FVector(Lean(R0, U1), Lean(U1, R1), 1.)); return; }
        const double Cut = U1 - U0 > 110. && U0 < 1300. ? (U0 + U1) * .5 : U0;
        const FVector Upper(Lean(R0, U1), Lean(U1, R1), 1.), Lower(Lean(R1, U0), Lean(U0, R0), 1.);
        Big.Face({FVector(R0, U1, O), FVector(R1, U1, O), FVector(R1, Cut, O), FVector(R0, Cut, O)}, Ink, {Upper, Upper, Upper, Upper});
        if (Cut > U0) Big.Face({FVector(R0, Cut, O), FVector(R1, Cut, O), FVector(R1, U0, O), FVector(R0, U0, O)}, Ink, {Lower, Lower, Lower, Lower});
    }
    void Pane(const FWall::FPane& P)
    {
        const double Hw = P.Wide * .5 - 3., Hh = P.High * .5 - 3.;
        Glaze(P.R - Hw, P.R + Hw, P.U - Hh, P.U + Hh, P.O + Proud, Chance(.4) ? GlassBlue : Glass);
    }
    void Window(const FWall::FPane& P, int32 Look, bool bDoor, double Floor, bool bStreet)
    {
        const double Hw = P.Wide * .5 - 5., Hh = P.High * .5 - 5., O = P.O + Proud, Low = P.U - P.High * .5;
        const bool bSmall = P.Kind == 1, bClose = P.U < 1500.;
        const int32 Ink = Look == FOrder::Modern ? int32(White) : int32(Trim);
        // Far over the street only its frame.
        if (P.U > 2700.) { if (bStreet && !bSmall) Fine.Frame(P.R, P.U, Hw, Hh, 10., 8., Ink, 0., P.O); return; }
        // Behind the pane, each a little different; behind the card of a lit one, too, which stands half a centimetre before the glass.
        if (!bSmall && Chance(.42))
        {
            const double Down = P.High * Pick(.22, .72);
            Fine.Box(P.R - Hw, P.R + Hw, P.U + Hh - Down, P.U + Hh, O, O + .3, Blind, FModel::Front);
            Fine.Box(P.R - Hw, P.R + Hw, P.U + Hh - Down - 2.5, P.U + Hh - Down, O, O + 1.4, White, FModel::Front | FModel::Low);
        }
        else if (!bSmall && Chance(.4)) for (const int32 Side : {-1, 1}) { const double E = P.R + Side * Hw, In = E - Side * P.Wide * Pick(.14, .26); Fine.Box(FMath::Min(E, In), FMath::Max(E, In), P.U - Hh, P.U + Hh, O, O + .3, Cream, FModel::Front); }
        // Its bars: steel ones that lie, wooden ones that cross, or just one.
        const auto Bar1 = [&](double R0, double R1, double U0, double U1) { Fine.Quad(FVector(R0, U1, O + 2.6), FVector(R1, U1, O + 2.6), FVector(R1, U0, O + 2.6), FVector(R0, U0, O + 2.6), Ink); };
        const int32 Up = bSmall || P.Wide < 110. ? (Look == FOrder::Deco ? 0 : 1) : Look == FOrder::Modern ? 1 : P.Wide > 190. ? 3 : 2, Across = Look == FOrder::Modern ? 1 : Look == FOrder::Flats ? 1 : bSmall ? 1 : 3;
        for (int32 I = 1; I <= Up; ++I) { const double R = P.R - Hw + 2. * Hw * I / (Up + 1); Bar1(R - 2., R + 2., P.U - Hh, P.U + Hh); }
        for (int32 I = 1; I <= Across; ++I) { const double U = Look == FOrder::Modern ? P.U + Hh * .35 : P.U - Hh + 2. * Hh * I / (Across + 1); Bar1(P.R - Hw, P.R + Hw, U - 2., U + 2.); }
        const double Bar = Look == FOrder::Modern ? 7. : 12., Deep = Look == FOrder::Modern ? 12. : 9.;
        if (!bStreet) { Fine.Frame(P.R, P.U, Hw, Hh, Bar, Deep, Ink, 0., P.O); return; }
        if (bDoor && Low - Floor > 20.)
        {
            const double Mid = (P.U + Hh + Floor + 4.) * .5, Half = (P.U + Hh - Floor - 4.) * .5;
            Fine.Box(P.R - Hw, P.R + Hw, Floor + 2., Low + 8., O, O + 4., Door, FModel::Front | FModel::Top);
            for (const int32 Side : {-1, 1}) Fine.Box(P.R + Side * Hw * .5 - Hw * .36, P.R + Side * Hw * .5 + Hw * .36, Floor + 14., Low - 6., O + 4., O + 6., Door, FModel::Open, 1.);
            Fine.Box(P.R - 3., P.R + 3., Floor + 2., P.U + Hh, O, O + 6., Ink, FModel::Front | FModel::Sides);
            Fine.Frame(P.R, Mid, Hw, Half, Bar, Deep, Ink, bClose ? 1.5 : 0., P.O);
        }
        else
        {
            Fine.Frame(P.R, P.U, Hw, Hh, Bar, Deep, Ink, bClose ? 1.5 : 0., P.O);
            Fine.Box(P.R - Hw - Bar - 6., P.R + Hw + Bar + 6., Low - 12., Low - 2., O, O + 17., Ink, FModel::Open, bClose ? 1.5 : 0.);
        }
    }

    // ---- balconies: a slab under a door, a rail of the house's own kind, somebody's things

    void Life(double R0, double R1, double U, double O0, double O1, double RailUp, bool bRich)
    {
        // Between the wall and the rail.
        const double Mid = (O0 + O1) * .5;
        double R = R0 + 45.;
        while (R < R1 - 45.)
        {
            const float What = Rand.FRand();
            if (What < .20f) { Chair(R, U, Mid - 8., Pick(-35., 35.), Chance(.5) ? ClothA : Turquoise); R += 75.; if (Chance(.6) && R < R1 - 50.) { Table(R, U, Mid); R += 70.; } }
            else if (What < .52f) { Plant(R, U, O1 - 26., Pick(42., 72.), Chance(.45) ? (Chance(.5) ? FlowerPink : FlowerRed) : INDEX_NONE); R += 60.; }
            else if (What < .66f && RailUp > 0.) { Towel(R, U + RailUp, O1, Pick(60., 80.), Pick(48., 66.)); R += 90.; }
            R += bRich ? Pick(40., 150.) : Pick(110., 330.);
        }
    }
    void Balcony(double R0, double R1, double Floor, double O, int32 Look)
    {
        const double Deep = Look == FOrder::Tiled ? 92. : 122.;
        if (Look == FOrder::Deco)
        {
            const TArray<FVector2D> Plan = FModel::Round(R0, R1, O, O + Deep, 62., 5), Rim = FModel::Round(R0 + 2., R1 - 2., O, O + Deep - 2., 60., 5);
            Big.Slab(Plan, Floor - 17., Floor, Trim, Concrete, Shade, 2.);
            Big.Ribbon(Rim, 9., Floor, Floor + 66., Wall, Wall);
            Big.Slab(Plan, Floor + 66., Floor + 71., Trim, INDEX_NONE, INDEX_NONE);
            Fine.Ribbon(Plan, 11., Floor + 66., Floor + 71., Trim, Trim, true, true);
            for (const double U : {16., 32., 48.}) Fine.Ribbon(Plan, 2., Floor + U, Floor + U + 6., Accent, INDEX_NONE, true, true);
            const TArray<FVector2D> Top = FModel::Round(R0 + 6., R1 - 6., O, O + Deep - 6., 56., 5);
            TArray<FVector> Way;
            for (const FVector2D& P : Top) Way.Add(FVector(P.X, Floor + 96., P.Y));
            Fine.Pipe(Way, 2.8, 6, White);
            Fine.Bars(Top, 95., Floor + 71., Floor + 95., 1.6, White, 5.);
            Life(R0 + 12., R1 - 12., Floor, O + 10., O + Deep - 12., 96., true);
        }
        else
        {
            const FVector2D Plan[] = {{R0, O}, {R0, O + Deep}, {R1, O + Deep}, {R1, O}}, Rim[] = {{R0 + 4., O}, {R0 + 4., O + Deep - 4.}, {R1 - 4., O + Deep - 4.}, {R1 - 4., O}};
            Big.Slab(Plan, Floor - 13., Floor, Look == FOrder::Flats ? Concrete : Trim, Concrete, Shade, 2.);
            // What it rests on.
            const int32 Under = FMath::Max(2, FMath::RoundToInt32((R1 - R0) / 130.));
            for (int32 I = 0; I < Under; ++I)
            {
                const double R = R0 + 14. + (R1 - R0 - 28.) * I / (Under - 1);
                if (Look == FOrder::Tiled)
                {
                    Big.Box(R - 7., R + 7., Floor - 26., Floor - 13., O, O + 74., Trim, FModel::Open, 2.);
                    Big.Box(R - 7., R + 7., Floor - 42., Floor - 26., O, O + 40., Trim, FModel::Open, 2.);
                }
                else Fine.Pipe({FVector(R, Floor - 70., O + 2.), FVector(R, Floor - 14., O + Deep - 18.)}, 2.6, 4, Iron);
            }
            Rail(Rim, Floor, Look == FOrder::Modern ? 2 : 1);
            Life(R0 + 8., R1 - 8., Floor, O + 8., O + Deep - 8., 98., Look != FOrder::Modern);
        }
        Big.Solid(R0, R1, Floor - 15., Floor + 90., O, O + Deep);
    }

    // ---- the walls

    // Which windows of a row may have something that stands far out, from what is below them.
    void Walls()
    {
        for (int32 W = 0; W < Shape.Walls.Num(); ++W)
        {
            const FWall& Is = Shape.Walls[W];
            const double Room = RoomAt(W);
            At(Is.Spot);
            if (Room < 130.) continue;
            const bool bStreet = Street(W), bSome = Room >= Narrow;
            TArray<int32> Doors, Bare;          // panes that got a door; panes under something that hangs over them
            if (bStreet) { Fences(W); Front(W, Doors, Bare); }
            for (int32 I = 0; I < Is.Panes.Num(); ++I)
            {
                const FWall::FPane& P = Is.Panes[I];
                if ((P.U < 380. && !Order.bGround && !Afar(W, P.R)) || Held(W, P.R - 60., P.R + 60., P.U) || (P.U > 380. && InTower(W, P.R - P.Wide * .5 + 8.) && InTower(W, P.R + P.Wide * .5 - 8.))) continue;
                Pane(P);
                if (P.Kind > 1)
                {
                    // Of a shop: large panes, and a door with a light above it.
                    const int32 Panes = FMath::Max(1, FMath::RoundToInt32(P.Wide / 105.));
                    if (Order.bFar) continue;
                    Fine.Frame(P.R, P.U, P.Wide * .5 - 5., P.High * .5 - 5., 11., 9., Trim, bStreet ? 1.5 : 0., P.O);
                    for (int32 K = 1; K < Panes; ++K) { const double R = P.R - P.Wide * .5 + P.Wide * K / Panes; Fine.Box(R - 3., R + 3., P.U - P.High * .5, P.U + P.High * .5, P.O + Proud, P.O + Proud + 5., Trim, FModel::Front | FModel::Sides); }
                    if (P.Kind == 3) Fine.Box(P.R - P.Wide * .5, P.R + P.Wide * .5, P.U + P.High * .25, P.U + P.High * .25 + 7., P.O + Proud, P.O + Proud + 5., Trim, FModel::Front | FModel::Low);
                    continue;
                }
                if (Order.bFar || (!bSome && P.Kind == 1)) continue;
                if (!bStreet && Behind(Is.Spot.At(P.R, 0., 0.)) > Seen) continue;
                int32 Row = INDEX_NONE;
                for (int32 K = 0; K < Is.Rows.Num(); ++K) if (Is.Rows[K].Panes.Contains(I)) Row = K;
                bool bDoor = Doors.Contains(I);
                const double Floor = Row == INDEX_NONE ? 0. : Is.Rows[Row].Floor;
                Window(P, Order.Manner, bDoor, Floor, bStreet);
                if (bDoor || P.Kind == 1 || Row == INDEX_NONE || InTower(W, P.R - P.Wide * .5 - 45., P.R + P.Wide * .5 + 45.)) continue;
                // Somebody's cooler.
                if (bSome && Chance(Order.Manner == FOrder::Flats ? .34 : .09)) Cooler(P.R + (Chance(.5) ? -1. : 1.) * (P.Wide * .5 - 38.), P.U - P.High * .5 + 24., P.O, 62., 42., 38.);
                else if (!bStreet && bSome && Chance(.08)) Cooler(P.R + P.Wide * .5 + 58., P.U - P.High * .5 + 10., Is.Skin(P.R + P.Wide * .5 + 19., P.R + P.Wide * .5 + 97., P.U - P.High * .5 + 10.), 78., 56., 32.);
                if (!bStreet || Bare.Contains(I)) continue;
                if (Order.Manner == FOrder::Tiled)
                {
                    if (Is.Rows[Row].Ledge == INDEX_NONE || Row == Is.Rows.Num() - 1) Shutters(P, P.O);
                    if (P.U + P.High * .5 + P.Wide * .4 < Is.High - 60. && Row == Is.Rows.Num() - 1 && Is.Rows[Row].Ledge == INDEX_NONE) Arch(P, P.O);
                    if ((I + Row) % 3 != 1) FlowerBox(P.R, P.U - P.High * .5 - 12., P.O + 1., P.Wide * .9);
                }
                else if (Order.Manner == FOrder::Flats && Chance(.55) && !Kept(W, P.R - 130., P.R + 130., P.U + 20.)) Awning(P, P.O);
            }
            Pipes(W, bStreet);
            Loggias(W, bStreet);
        }
    }
    // Behind a balustrade of the house itself a door may be painted that no table knows of. A real one goes over it.
    void Loggias(int32 W, bool bStreet)
    {
        const FWall& Is = Shape.Walls[W];
        for (const FWall::FLedge& E : Is.Ledges)
        {
            if (!E.bFenced || E.Deep < 90. || E.R1 - E.R0 < 400. || E.R1 - E.R0 > 1000. || E.R0 < 0. || E.R1 > Is.Wide || Kept(W, E.R0, E.R1, E.U + 60.)) continue;
            bool bKnown = false;
            for (const FWall::FPane& P : Is.Panes) bKnown |= P.R > E.R0 && P.R < E.R1 && P.U > E.U && P.U < E.U + 300.;
            if (bKnown) continue;
            const double M = (E.R0 + E.R1) * .5 - 5., Hw = 122., Low = E.U + 2., Bar = E.U + 236., Top = E.U + 318.;
            Glaze(M - Hw, M + Hw, Low, Top, Proud, Chance(.4) ? GlassBlue : Glass);
            if (Order.bFar) continue;
            Fine.Frame(M, (Low + Top) * .5, Hw, (Top - Low) * .5, 11., 9., Trim, bStreet && E.U < 1500. ? 1.5 : 0.);
            Fine.Box(M - Hw, M + Hw, Bar, Bar + 10., Proud, Proud + 6., Trim, FModel::Front | FModel::Top | FModel::Low);
            Fine.Box(M - 5., M + 5., Low, Bar, Proud, Proud + 6., Trim, FModel::Front | FModel::Sides);
            if (Chance(.5)) Fine.Box(M - Hw, M + Hw, Bar - Pick(60., 170.), Bar, Proud, Proud + .3, Blind, FModel::Front);
        }
    }

    // Rails on the slabs the house has already: they were eaves over nothing.
    void Fences(int32 W)
    {
        const FWall& Is = Shape.Walls[W];
        for (int32 L = 0; L < Is.Ledges.Num(); ++L)
        {
            const FWall::FLedge& E = Is.Ledges[L];
            if (E.U < 350. || E.Deep < 90. || E.U > Is.High - 150.) continue;
            if (E.bFenced)
            {
                // A balcony of its own: a rail on its wall, and life behind it.
                const double R0 = E.R0 + 6., R1 = E.R1 - 6.;
                if (R1 - R0 < 150. || R1 - R0 > 5200.) continue;
                // On top of its balustrade, which is further out than the floor. A terrace whose balustrade is somewhere else gets none.
                const FWall::FLedge* On = nullptr;
                for (const FWall::FLedge& M : Is.Ledges) if (M.U > E.U + 60. && M.U < E.U + 140. && M.Deep > E.Deep + 5. && M.R0 < R0 + 60. && M.R1 > R1 - 60.) On = &M;
                if (!On) continue;
                const double O = E.Deep + 4., Up = On->U - E.U;
                Fine.Pipe({FVector(R0 + 4., E.U + Up + 16., O), FVector(R1 - 4., E.U + Up + 16., O)}, 2.6, 5, White);
                const FVector2D Way[] = {{R0 + 4., O}, {R1 - 4., O}};
                Fine.Bars(Way, 160., E.U + Up, E.U + Up + 15., 1.6, White, 4.);
                Life(R0 + 20., R1 - 20., E.U, 20., O - 8., Up + 16., false);
                continue;
            }
            if (E.R0 > 10. || E.R1 < Is.Wide - 10.) continue;       // of another wall, seen from the side
            const double O = E.Deep - 7., B = -FMath::Max(0., E.Back - 7.);
            TArray<FVector2D> Way;
            const bool bRoundLeft = E.R0 < -30., bRoundRight = E.R1 > Is.Wide + 30.;
            if (bRoundLeft) { Way.Add(FVector2D(-2., B)); Way.Add(FVector2D(E.R0 + 7., B)); } else Way.Add(FVector2D(FMath::Max(E.R0, 0.) + 7., 0.));
            Way.Add(FVector2D(E.R0 + 7., O));
            Way.Add(FVector2D(E.R1 - 7., O));
            if (bRoundRight) { Way.Add(FVector2D(E.R1 - 7., B)); Way.Add(FVector2D(Is.Wide + 2., B)); } else Way.Add(FVector2D(FMath::Min(E.R1, Is.Wide) - 7., 0.));
            // The last one is a roof: on it stands nothing.
            const bool bTop = E.U > Is.High - 330.;
            const int32 Kind = Order.Manner == FOrder::Deco ? 0 : Order.Manner == FOrder::Modern ? 2 : 1;
            // A coloured edge on the slab, with a drip under it.
            Edge(E, Is);
            if (bTop && Order.Manner != FOrder::Deco) continue;
            if (Order.Manner == FOrder::Deco && L % 2 == 1)
            {
                // Every other floor a solid one in the colour of the wall.
                Big.Ribbon(Way, 9., E.U, E.U + 64., Wall, Wall);
                Fine.Ribbon(Way, 12., E.U + 64., E.U + 69., Trim, Trim, true, true);
                TArray<FVector> Top;
                for (const FVector2D& P : Way) Top.Add(FVector(P.X, E.U + 96., P.Y));
                Fine.Pipe(Top, 2.8, 6, White);
                Fine.Bars(Way, 150., E.U + 69., E.U + 95., 1.7, White, 4.);
                for (const double U : {18., 36.}) Fine.Ribbon(Wider(Way, 1.8), 1.8, E.U + U, E.U + U + 6., Accent, INDEX_NONE, true, true);
            }
            else Rail(Way, E.U, Kind);
            Life(20., Is.Wide - 20., E.U, 20., O - 6., 98., Order.Manner != FOrder::Modern);
        }
    }
    void Edge(const FWall::FLedge& E, const FWall& Is)
    {
        // Its three sides, a thin moulding over the bare slab.
        const double B = -FMath::Max(0., E.Back - 4.);
        const FVector2D Way[] = {{E.R0 - 3., B}, {E.R0 - 3., E.Deep + 3.}, {E.R1 + 3., E.Deep + 3.}, {E.R1 + 3., B}};
        Big.Ribbon(Way, 6., E.U - 12., E.U + 3., Order.Manner == FOrder::Modern ? White : Order.Manner == FOrder::Flats ? Trim : Accent, INDEX_NONE, true, true);
    }

    // What the front of a house has of its own kind.
    void Front(int32 W, TArray<int32>& Doors, TArray<int32>& Bare)
    {
        const FWall& Is = Shape.Walls[W];
        if (Is.Rows.Num() == 0) return;
        const bool bLedges = Is.Rows[0].Ledge != INDEX_NONE;
        const double First = FMath::Max(385., Is.Rows[0].Floor);
        for (int32 K = 0; K < Is.Rows.Num(); ++K)
        {
            const FWall::FRow& Row = Is.Rows[K];
            const int32 Many = Row.Panes.Num();
            if (Many == 0) continue;
            const auto Pane = [&](int32 I) -> const FWall::FPane& { return Is.Panes[Row.Panes[I]]; };
            if (Row.Ledge != INDEX_NONE)
            {
                // There is a floor before it: every other window is a door.
                for (int32 I = 0; I < Many; ++I) if ((I + K) % 2 == 0 && !Is.Ledges[Row.Ledge].bFenced) Doors.Add(Row.Panes[I]);
                continue;
            }
            // Which of them get a balcony.
            const double Floor = Row.Floor;
            TArray<int32> With;
            if (Order.Manner == FOrder::Deco) { With.Add(0); if (Many > 2) With.Add(Many - 1); if (Many > 6) With.Add(Many / 2); }
            else if (Order.Manner == FOrder::Tiled) { for (int32 I = 0; I < Many; ++I) if (Many < 3 ? I == 0 : (I + K) % 2 == 1) With.Add(I); }
            else if (Order.Manner == FOrder::Flats) { for (int32 I = 0; I < Many; ++I) if ((I + Order.Seed) % 3 == 1 || Many < 3) With.Add(I); }
            else
            {
                // One long balcony, in pieces where there is something else.
                int32 From = 0;
                while (From < Many)
                {
                    int32 To = From;
                    const auto Good = [&](int32 I) { const FWall::FPane& P = Pane(I); return !Kept(W, P.R - P.Wide * .5 - 40., P.R + P.Wide * .5 + 40., Floor - 30.) && !Blocked(Is, P.R - P.Wide * .5 - 40., P.R + P.Wide * .5 + 40., Floor); };
                    if (!Good(From)) { ++From; continue; }
                    while (To + 1 < Many && Good(To + 1) && Pane(To + 1).R - Pane(From).R < 2300. && Pane(To + 1).R - Pane(To).R < 700.) ++To;
                    const double R0 = FMath::Max(6., Pane(From).R - Pane(From).Wide * .5 - 55.), R1 = FMath::Min(Is.Wide - 6., Pane(To).R + Pane(To).Wide * .5 + 55.);
                    // Windows of a wing count to this wall, too, but its slab ends where the wall does: no stump of one, and no door where there is none.
                    if (R1 - R0 >= 160.)
                    {
                        Balcony(R0, R1, Floor, Is.Skin(R0, R1, Floor + 60.), Order.Manner);
                        for (int32 I = From; I <= To; ++I) if (Pane(I).R > R0 && Pane(I).R < R1) { if ((I - From) % 2 == 0) Doors.Add(Row.Panes[I]); Bare.Add(Row.Panes[I]); }
                    }
                    From = To + 1;
                }
                continue;
            }
            for (const int32 I : With)
            {
                const FWall::FPane& P = Pane(I);
                const double Half = Order.Manner == FOrder::Deco ? FMath::Max(155., P.Wide * .5 + 55.) : Order.Manner == FOrder::Tiled ? P.Wide * .5 + 38. : FMath::Max(140., P.Wide * .5 + 45.);
                const double R0 = FMath::Max(4., P.R - Half), R1 = FMath::Min(Is.Wide - 4., P.R + Half);
                if (R1 - R0 < 160. || Kept(W, R0, R1, Floor - 45.) || Blocked(Is, R0, R1, Floor)) continue;
                Balcony(R0, R1, Floor, Is.Skin(R0, R1, Floor + 60.), Order.Manner);
                Doors.Add(Row.Panes[I]);
            }
            if (Order.Manner == FOrder::Deco)
                for (int32 I = 0; I < Many; ++I) { const FWall::FPane& P = Pane(I); if (!Blocked(Is, P.R - P.Wide * .5, P.R + P.Wide * .5, P.U + P.High * .5 + 20.)) Eyebrow(P.R - P.Wide * .5 - 30., P.R + P.Wide * .5 + 30., P.U + P.High * .5 + 12., P.O, 52.); }
        }
        // Upright pieces between the windows, from the second floor to the eaves.
        TArray<double> Gaps;
        const FWall::FRow& Row = Is.Rows[Is.Rows.Num() / 2];
        for (int32 I = 0; I + 1 < Row.Panes.Num(); ++I)
        {
            const FWall::FPane &A = Is.Panes[Row.Panes[I]], &B = Is.Panes[Row.Panes[I + 1]];
            const double Free = B.R - B.Wide * .5 - A.R - A.Wide * .5;
            if (Free > 90. && !Small(Is, (A.R + A.Wide * .5 + B.R - B.Wide * .5) * .5)) Gaps.Add((A.R + A.Wide * .5 + B.R - B.Wide * .5) * .5);
        }
        const double Top = Is.High - 6.;
        if ((Order.Manner == FOrder::Modern && !bLedges) || Order.Manner == FOrder::Flats)
            for (int32 I = 0; I < Gaps.Num(); ++I)
            {
                // As high as the wall is there and from its skin: a wing may be lower and further back, and between two wings there may be a court.
                const bool bFin = Order.Manner == FOrder::Modern;
                const double R = Gaps[I], Free = bFin ? 10. : 20., End = Is.Top(R);
                if (End < First + 250. || Kept(W, R - Free, R + Free, First)) continue;
                double Back = 0., Fore = -1.e9;
                for (double U = First; U < End - 20.; U += 120.) { const double O = Is.Skin(R, U); Back = FMath::Min(Back, O); Fore = FMath::Max(Fore, FMath::Min(O, 0.)); }
                if (bFin) { Big.Box(R - 5., R + 5., First - 30., End + 40., Back, Fore + 46., I % 2 ? Second : Accent, FModel::Open, 1.5); continue; }
                Big.Box(R - 21., R + 21., First, End - 46., Back, Fore + 11., Trim, FModel::Open, 2.);
                Fine.Box(R - 27., R + 27., End - 68., End - 48., Back, Fore + 17., Trim, FModel::Open, 2.);
            }
        else if (Order.Manner == FOrder::Tiled && Is.Rows.Num() > 1)
        {
            // Stones at the corners.
            for (int32 I = 0; First + I * 52. + 40. < Top - 60.; ++I) for (const bool bRight : {false, true})
            {
                const double Long = I % 2 ? 44. : 64., U = First + I * 52.;
                const double A = bRight ? Is.To - Long : Is.From, B = bRight ? Is.To : Is.From + Long;
                if (!Kept(W, A, B, U)) Fine.Box(bRight ? A : A - 5., bRight ? B + 5. : B, U, U + 44., 0., 5., Trim, FModel::Open, 1.5);
            }
        }
    }
    static bool Small(const FWall& Is, double R) { for (const FWall::FPane& P : Is.Panes) if (P.U > 380. && FMath::Abs(P.R - R) < P.Wide * .5 + 25.) return true; return false; }
    // Whether the house itself stands out there, a balcony or a wing.
    static bool Blocked(const FWall& Is, double R0, double R1, double U)
    {
        for (const FWall::FLedge& L : Is.Ledges) if (L.U > U - 130. && L.U < U + 260. && L.R0 < R1 && L.R1 > R0) return true;
        return false;
    }

    void Pipes(int32 W, bool bStreet)
    {
        const FWall& Is = Shape.Walls[W];
        // Down from the roof, where no window is.
        const int32 Many = Is.Wide > 2600. && !bStreet ? 3 : Is.Wide > 1200. ? 2 : 1;
        for (int32 I = 0; I < Many; ++I)
        {
            double R = Is.Wide * (I + .5) / Many;
            if (bStreet) R = I % 2 ? Is.To - 24. : Is.From + 24.;
            else for (int32 Try = 0; Try < 12 && Hit(Is, R); ++Try) R += Try % 2 ? 40. * Try : -40. * Try;
            if (Hit(Is, R) || R < Is.From + 10. || R > Is.To - 10. || Kept(W, R - 10., R + 10., 0.) || Is.Rows.Num() == 0) continue;
            bool bLedge = false;
            for (const FWall::FLedge& L : Is.Ledges) bLedge |= L.R0 < R + 10. && L.R1 > R - 10.;
            if (bLedge) continue;
            const int32 Ink = Chance(.5) ? Trim : Galvanised;
            Fine.Pipe({FVector(R, 30., 9.), FVector(R, Is.High - 60., 9.)}, 5., 6, Ink);
            Fine.Box(R - 13., R + 13., Is.High - 62., Is.High - 34., 0., 21., Ink, FModel::Open, 1.5);
            for (double U = 180.; U < Is.High - 100.; U += 260.) Fine.Box(R - 8., R + 8., U, U + 5., Is.Skin(R - 8., R + 8., U), 15., SteelDark, FModel::Open);
        }
    }
    static bool Hit(const FWall& Is, double R) { for (const FWall::FPane& P : Is.Panes) if (FMath::Abs(P.R - R) < P.Wide * .5 + 28.) return true; return false; }

    // ---- where the wall ends

    void Crowns()
    {
        int32 Turn = 0;
        for (int32 W = 0; W < Shape.Walls.Num(); ++W)
        {
            const FWall& Is = Shape.Walls[W];
            const double Room = RoomAt(W);
            if (Room < 130. || Is.Rows.Num() == 0) continue;
            At(Is.Spot);
            const bool bStreet = Street(W);
            const double Off = .4 * (Turn++ % 4);
            for (const FVector2D& Part : Is.Runs) for (const FVector2D& Each : Open(W, Part, Is.High - 80.)) Crown(Is, Each.X, Each.Y, Off, bStreet);
            if (!bStreet || Is.To - Is.From < 300.) continue;
            if (Order.Manner == FOrder::Deco) Stepped(W); else if (Order.Manner == FOrder::Modern) Folded(W); else if (Order.Manner == FOrder::Flats) Gable(W);
        }
    }
    // Along the top of a wall, from A to B. Off: a little of its own for each, so that two that meet do not lie in one plane.
    void Crown(const FWall& Is, double A, double B, double Off, bool bStreet)
    {
        const double Top = Is.High;
        switch (Order.Manner)
        {
        case FOrder::Deco:
            for (int32 I = 0; I < 3; ++I) Big.Box(A - 4. - Off, B + 4. + Off, Top - 26. - I * 17., Top - 18. - I * 17., 0., 5. + Off, Accent, FModel::Open, 1.);
            Big.Box(A - 7. - Off, B + 7. + Off, Top - 6., Top + 7. + Off, -34., 8. + Off, Trim, FModel::Open, 2.);
            if (bStreet && Order.Seed % 5 < 3) Tube({FVector(A + 8., Top - 12., 9.), FVector(B - 8., Top - 12., 9.)}, Shine());
            break;
        case FOrder::Tiled:
            Tiles(A - 46., B + 46., Top - 10. + Off, 62., Top + 52. + Off, -34., bStreet);
            break;
        case FOrder::Modern:
            Big.Box(A - 9. - Off, B + 9. + Off, Top - 22., Top + 12. + Off, -36., 10. + Off, White, FModel::Open, 2.);
            break;
        default:
            Big.Box(A - 26. - Off, B + 26. + Off, Top - 14., Top + 8. + Off, -34., 27. + Off, Trim, FModel::Open, 3.);
            Big.Box(A - 14. - Off, B + 14. + Off, Top - 32., Top - 14., 0., 15. + Off, Trim, FModel::Open, 2.);
            if (bStreet) for (double R = A + 12.; R < B - 8.; R += 44.) Fine.Box(R, R + 20., Top - 32., Top - 14., 14., 23., Trim, FModel::Open, 1.);
            Big.Box(A - 7. - Off, B + 7. + Off, Top - 74., Top - 66., 0., 7. + Off, Trim, FModel::Open, 1.5);
            break;
        }
        // One line round the house at each floor.
        if (Is.Ledges.Num() == 0 && Order.Manner != FOrder::Tiled)
            for (const FWall::FRow& Row : Is.Rows) { const double U = Row.U - Row.High * .5 - 34.; Big.Box(A - 3. - Off, B + 3. + Off, U, U + 8., Is.Skin(A, B, U), 4. + Off, Order.Manner == FOrder::Deco ? Accent : Trim, FModel::Open, 1.); }
    }
    // The middle of the front goes up in steps, ribbed, with a mast on it.
    void Stepped(int32 W)
    {
        const FWall& Is = Shape.Walls[W];
        const double M = (Is.From + Is.To) * .5, Half = FMath::Min((Is.To - Is.From) * .5 - 60., Pick(260., 380.)), Top = Is.High;
        if (Half < 160.) return;
        const double Up = Pick(95., 190.);
        Big.Box(M - Half, M + Half, Top, Top + Up * .4, -30., 9., Wall, FModel::All, 2.);
        Big.Box(M - Half * .7, M + Half * .7, Top + Up * .4, Top + Up * .72, -30., 9., Wall, FModel::All, 2.);
        Big.Box(M - Half * .4, M + Half * .4, Top + Up * .72, Top + Up, -30., 9., Wall, FModel::All, 2.);
        for (const FVector2D& P : {FVector2D(Half, .4), FVector2D(Half * .7, .72), FVector2D(Half * .4, 1.)}) Big.Box(M - P.X - 5., M + P.X + 5., Top + Up * P.Y - 4., Top + Up * P.Y + 5., -34., 14., Trim, FModel::All, 1.5);
        // Ribs that run down the wall as far as nothing is in their way.
        const double Low = FMath::Max(Is.Rows.Last().U + Is.Rows.Last().High * .5 + 40., Top - 320.);
        for (int32 I = -2; I <= 2; ++I)
        {
            const double R = M + I * Half * .15, High = Top + Up * (I == 0 ? 1.18 : FMath::Abs(I) == 1 ? 1.06 : .94);
            Big.Box(R - 7., R + 7., Low, High, 0., 21., I % 2 ? Second : Accent, FModel::Open | FModel::Back, 2.);
        }
        if (Chance(.6))
        {
            Big.Pipe({FVector(M, Top + Up, -10.), FVector(M, Top + Up + 330., -10.)}, 4., 6, White);
            const FVector2D Ball[] = {{0., 0.}, {9., 4.}, {12., 12.}, {9., 20.}, {0., 24.}};
            Big.Lathe(FVector(M, Top + Up + 326., -10.), Ball, 8, Sun);
            for (const double U : {90., 120., 150.}) { const FVector2D Disc[] = {{0., 0.}, {34. - (U - 90.) * .22, 0.}, {34. - (U - 90.) * .22, 5.}, {0., 5.}}; Big.Lathe(FVector(M, Top + Up + U, -10.), Disc, 14, Accent); }
        }
    }
    // Half round tiles on a slope over the wall.
    void Tiles(double R0, double R1, double U0, double O0, double U1, double O1, bool bNear)
    {
        Big.Quad(FVector(R0, U1, O1), FVector(R1, U1, O1), FVector(R1, U0, O0), FVector(R0, U0, O0), TileDark);
        Big.Quad(FVector(R0, U0 - 3., O0 - 1.), FVector(R1, U0 - 3., O0 - 1.), FVector(R1, U0 - 9., 0.), FVector(R0, U0 - 9., 0.), WoodDark);
        Big.Quad(FVector(R0, U1, O1), FVector(R0, U0, O0), FVector(R0, U0 - 9., 0.), FVector(R0, U0 - 9., O1), Trim);
        Big.Quad(FVector(R1, U0, O0), FVector(R1, U1, O1), FVector(R1, U0 - 9., O1), FVector(R1, U0 - 9., 0.), Trim);
        Big.Quad(FVector(R1, U1, O1), FVector(R0, U1, O1), FVector(R0, U0 - 60., O1), FVector(R1, U0 - 60., O1), TileDark);
        const int32 Many = FMath::Max(2, FMath::RoundToInt32((R1 - R0) / (bNear ? 27. : 62.)));
        for (int32 I = 0; I < Many; ++I)
        {
            const double A = R0 + (R1 - R0) * I / Many, B = R0 + (R1 - R0) * (I + 1) / Many, W = (B - A) * .5, H = 8.5, M = (A + B) * .5;
            const FVector N = FVector(0., O0 - O1, U1 - U0).GetSafeNormal();
            const FVector2D Cut[] = {{-W * .92, 0.}, {-W * .5, H * .85}, {W * .5, H * .85}, {W * .92, 0.}};
            const auto V = [&](const FVector2D& P, bool bTop) { return FVector(M + P.X, (bTop ? U1 : U0), bTop ? O1 : O0 + 4.) + N * P.Y; };
            for (int32 K = 0; K < 3; ++K) Big.Quad(V(Cut[K], true), V(Cut[K + 1], true), V(Cut[K + 1], false), V(Cut[K], false), I % 5 == 2 ? TileDark : Tile);
            Big.Quad(V(Cut[1], false), V(Cut[2], false), V(Cut[3], false), V(Cut[0], false), TileDark);
        }
        if (bNear) for (double R = R0 + 30.; R < R1 - 20.; R += 82.) Fine.Box(R - 6., R + 6., U0 - 24., U0 - 8., 0., O0 - 8., WoodDark, FModel::Front | FModel::Sides | FModel::Low);
    }
    // A roof of folded plates on thin posts over the front.
    void Folded(int32 W)
    {
        const FWall& Is = Shape.Walls[W];
        const double Long = FMath::Min(Is.To - Is.From - 80., Pick(900., 1500.)), R0 = Chance(.5) ? Is.From + 40. : Is.To - 40. - Long, Top = Is.High + 215.;
        if (Long < 600. || Order.Storeys > 0) return;
        const int32 Folds = FMath::Max(3, FMath::RoundToInt32(Long / 230.));
        const auto Plate = [this](double A, double B, double Ua, double Ub, double O0, double O1)
        {
            Big.Quad(FVector(A, Ua + 9., O0), FVector(B, Ub + 9., O0), FVector(B, Ub + 9., O1), FVector(A, Ua + 9., O1), White);
            Big.Quad(FVector(A, Ua, O1), FVector(B, Ub, O1), FVector(B, Ub, O0), FVector(A, Ua, O0), Accent);
            Big.Quad(FVector(A, Ua + 9., O1), FVector(B, Ub + 9., O1), FVector(B, Ub, O1), FVector(A, Ua, O1), Trim);
            Big.Quad(FVector(B, Ub + 9., O0), FVector(A, Ua + 9., O0), FVector(A, Ua, O0), FVector(B, Ub, O0), Trim);
        };
        // A low house with the evening sun behind it would lay the shade of a whole roof on what is across the street. Laths that run with the light let it through.
        const bool bLaths = Shape.Level < 1200. && Is.Spot.Out.X * Order.Evening.X + Is.Spot.Out.Y * Order.Evening.Y > .5;
        for (int32 I = 0; I < Folds * 2; ++I)
        {
            const double A = R0 + Long * I / (Folds * 2), B = R0 + Long * (I + 1) / (Folds * 2), Ua = Top + (I % 2 ? 78. : 0.), Ub = Top + (I % 2 ? 0. : 78.);
            if (!bLaths) { Plate(A, B, Ua, Ub, -330., 95.); continue; }
            for (const double O : {84., -20., -306.}) Plate(A, B, Ua, Ub, O, O + 11.);
            for (const double T : {.17, .5, .83})
            {
                const double R = FMath::Lerp(A, B, T), U = FMath::Lerp(Ua, Ub, T) + 9.;
                Big.Box(R - 3.5, R + 3.5, U, U + 9., -330., 100., Accent, FModel::All);
            }
        }
        {
            TArray<FVector> Way;
            for (int32 I = 0; I <= Folds * 2; ++I) Way.Add(FVector(R0 + Long * I / (Folds * 2), Top + (I % 2 ? 78. : 0.) - 4., 90.));
            Tube(Way, Shine());
        }
        // The roof behind this wall, which is not the one of the whole house where the wall is a low wing's or a tower's.
        const auto Deck = [&](double R, double O) { const FVector P = Is.Spot.At(R, 0., O); return Shape.Top(P.X, P.Y); };
        const auto Flat = [&](double U) { return U > Is.High - 260. && U < Is.High + 5.; };
        for (int32 I = 0; I <= Folds; ++I) for (const double O : {-14., -300.})
        {
            const double R = R0 + Long * I / Folds, U = Deck(R, O);
            Big.Pipe({FVector(R, O > -100. ? Is.High : Flat(U) ? U : Is.High - 90., O), FVector(R, Top, O)}, 5., 6, White);
        }
        Take(Is.Spot, R0, R0 + Long, -330., -20.);
        for (double R = R0 + 120.; R < R0 + Long - 80.; R += Pick(170., 260.))
        {
            const double Turn = Pick(-30., 30.), U = Deck(R, -110.), V = Deck(R + 75., -120.);
            if (Flat(U)) Chair(R, U, -110., Turn, ClothA);
            if (Chance(.6) && Flat(V)) Table(R + 75., V, -120.);
        }
        Big.Solid(R0, R0 + Long, Top - 10., Top + 90., -330., 95.);
    }
    // An old one says who built it: a low gable with a plate.
    void Gable(int32 W)
    {
        const FWall& Is = Shape.Walls[W];
        const double M = (Is.From + Is.To) * .5, Half = FMath::Min((Is.To - Is.From) * .3, 330.), Top = Is.High + 8.;
        if (Half < 150.) return;
        const FVector2D Hull[] = {{M - Half, Top}, {M - Half, Top + 40.}, {M, Top + 112.}, {M + Half, Top + 40.}, {M + Half, Top}};
        Big.Board(Hull, -26., 6., Wall, Trim, true);
        Fine.Box(M - 62., M + 62., Top + 22., Top + 62., 6., 10., Trim, FModel::Open, 1.5);
        Big.Pipe({FVector(M - Half - 6., Top + 41., 8.), FVector(M, Top + 116., 8.), FVector(M + Half + 6., Top + 41., 8.)}, 7., 5, Trim);
    }

    // ---- on the roof

    // In the space of the mesh. True when all of it is the flat roof and nobody has it.
    bool Free(const FModel::FSpot& Spot, double R0, double R1, double O0, double O1, double Level) const
    {
        const FVector A = Spot.At(R0, 0., O0), B = Spot.At(R1, 0., O1);
        const double X0 = FMath::Min(A.X, B.X), X1 = FMath::Max(A.X, B.X), Y0 = FMath::Min(A.Y, B.Y), Y1 = FMath::Max(A.Y, B.Y);
        for (const FTaken& T : Taken) if (X0 < T.X1 && X1 > T.X0 && Y0 < T.Y1 && Y1 > T.Y0) return false;
        for (double X = X0 + 5.; X < X1 + 25.; X += 50.) for (double Y = Y0 + 5.; Y < Y1 + 25.; Y += 50.) if (FMath::Abs(Shape.Top(FMath::Min(X, X1 - 1.), FMath::Min(Y, Y1 - 1.)) - Level) > 12.) return false;
        return true;
    }
    void Take(const FModel::FSpot& Spot, double R0, double R1, double O0, double O1)
    {
        const FVector A = Spot.At(R0, 0., O0), B = Spot.At(R1, 0., O1);
        Taken.Add({FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y), FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y)});
    }

    // A wall with real windows in it: a hole, its sides, the pane and what holds it. All windows as high and at the same height.
    void Pierced(double Long, double U0, double U1, TConstArrayView<double> At1, double W, double H, double Sill, int32 Ink)
    {
        const double A = U0 + Sill, B = A + H;
        constexpr double Deep = 17.;
        double From = 0.;
        const auto V = [](double R, double U, double O) { return FVector(R, U, O); };
        Big.Quad(V(0., A, 0.), V(Long, A, 0.), V(Long, U0, 0.), V(0., U0, 0.), Ink);
        Big.Quad(V(0., U1, 0.), V(Long, U1, 0.), V(Long, B, 0.), V(0., B, 0.), Ink);
        for (int32 I = 0; I <= At1.Num(); ++I)
        {
            const double To = I < At1.Num() ? At1[I] - W * .5 : Long;
            if (To > From) Big.Quad(V(From, B, 0.), V(To, B, 0.), V(To, A, 0.), V(From, A, 0.), Ink);
            if (I >= At1.Num()) break;
            const double R0 = To, R1 = To + W;
            Big.Quad(V(R0, B, 0.), V(R0, B, -Deep), V(R0, A, -Deep), V(R0, A, 0.), Shade);
            Big.Quad(V(R1, B, -Deep), V(R1, B, 0.), V(R1, A, 0.), V(R1, A, -Deep), Shade);
            Big.Quad(V(R0, B, 0.), V(R1, B, 0.), V(R1, B, -Deep), V(R0, B, -Deep), Shade);
            Big.Quad(V(R0, A, -Deep), V(R1, A, -Deep), V(R1, A, 0.), V(R0, A, 0.), Trim);
            const bool bLit = Chance(.3);
            Glaze(R0, R1, A, B, -Deep, bLit ? Lit : Glass);
            // Its bars.
            for (const double R : {R0 + W * .5 - 2.5, R0, R1 - 5.}) Fine.Box(R, R + 5., A, B, -Deep, -Deep + 6., Trim, FModel::Open);
            for (const double U : {A, A + H * .5 - 2.5, B - 5.}) Fine.Box(R0, R1, U, U + 5., -Deep, -Deep + 6.6, Trim, FModel::Open);
            Big.Box(R0 - 9., R1 + 9., A - 11., A, 0., 13., Trim, FModel::Open, 1.5);
            Fine.Frame(R0 + W * .5, (A + B) * .5, W * .5, H * .5, 9., 6., Trim);
            From = R1;
        }
    }
    // A floor on the roof: before it a terrace. Spot: its front left foot.
    void Storey(const FModel::FSpot& Spot, double Long, double Deep, double U, double High, double W, double H, int32 Look, bool bLast)
    {
        const struct { FModel::FSpot On; double Long; } Sides[] = {{Spot, Long}, {Spot.Moved(Long, 0., 0.).Turned(-90.), Deep}, {Spot.Moved(Long, 0., -Deep).Turned(180.), Long}, {Spot.Moved(0., 0., -Deep).Turned(90.), Deep}};
        for (int32 S = 0; S < 4; ++S)
        {
            At(Sides[S].On);
            const double L = Sides[S].Long;
            TArray<double> At1;
            const int32 Many = FMath::Max(1, FMath::FloorToInt32((L - 90.) / (W + (S == 2 ? 420. : 175.))));
            for (int32 I = 0; I < Many; ++I) At1.Add(L * (I + .5) / Many);
            Pierced(L, U, U + High, At1, W, H, FMath::Max(70., (High - H) * .42), Wall);
            const double Off = S * .4;
            if (Look == FOrder::Tiled) { if (bLast) Tiles(-42., L + 42., U + High - 6. + Off, 52., U + High + 46. + Off, -40., S == 0); }
            else
            {
                const double Out = Look == FOrder::Modern ? 58. : Look == FOrder::Deco ? 44. : 20.;
                Big.Box(-Out - Off, L + Out + Off, U + High - 4., U + High + 12. + Off, -30., Out + Off, Look == FOrder::Modern ? White : Trim, FModel::Open | FModel::Back, 2.5);
                if (Look == FOrder::Deco) for (const double Z : {-26., -42.}) Big.Box(-3. - Off, L + 3. + Off, U + High + Z, U + High + Z + 8., 0., 4. + Off, Accent, FModel::Open, 1.);
            }
        }
        At(Spot);
        const double Lid = U + High + (Look == FOrder::Tiled ? 30. : 2.);
        Big.Quad(FVector(0., Lid, -Deep), FVector(Long, Lid, -Deep), FVector(Long, Lid, 0.), FVector(0., Lid, 0.), Gravel);
        Big.Solid(0., Long, U, U + High, -Deep, 0.);
    }
    void Storeys()
    {
        if (Order.Storeys <= 0) return;
        // Over the front that has the most room before it.
        int32 Best = INDEX_NONE;
        for (int32 W = 0; W < Shape.Walls.Num(); ++W) if (Shape.Walls[W].Rows.Num() && FMath::Abs(Shape.Walls[W].High - Shape.Level) < 200. && (Best == INDEX_NONE || Rank(W) > Rank(Best))) Best = W;
        if (Best == INDEX_NONE) return;
        const FWall& Is = Shape.Walls[Best];
        double Back = 210., Deep = Pick(900., 1500.), R0 = Is.From + 190., R1 = Is.To - 190.;
        // One of the two ends may go in further, so that it is no smaller copy of the house.
        if (Chance(.55)) { if (Chance(.5)) R0 += Is.Wide * Pick(.12, .34); else R1 -= Is.Wide * Pick(.12, .34); }
        while (Deep > 500. && !Free(Is.Spot, R0, R1, -Back - Deep, -Back, Shape.Level)) Deep -= 100.;
        if (R1 - R0 < 420. || !Free(Is.Spot, R0, R1, -Back - Deep, -Back, Shape.Level)) return;
        Take(Is.Spot, R0 - 40., R1 + 40., -Back - Deep - 40., -Back);
        const double W = FMath::Clamp(Is.Panes[Is.Rows[0].Panes[0]].Wide * 1.1, 130., 240.), High = 318.;
        double U = Shape.Level;
        FModel::FSpot Spot = Is.Spot.Moved(R0, 0., -Back);
        double Long = R1 - R0;
        for (int32 I = 0; I < Order.Storeys; ++I)
        {
            Storey(Spot, Long, Deep, U, High, W, 165., Order.Manner, I == Order.Storeys - 1);
            U += High;
            if (I + 1 >= Order.Storeys) break;
            // The next one steps back again.
            const double In = 170.;
            if (Order.Manner != FOrder::Tiled)
            {
                At(Spot);
                const FVector2D Way[] = {{8., -In - 60.}, {8., -8.}, {Long - 8., -8.}, {Long - 8., -In - 60.}};
                Rail(Way, U + 12., Order.Manner == FOrder::Deco ? 0 : Order.Manner == FOrder::Modern ? 2 : 1);
                Life(40., Long - 40., U + 2., -In + 20., -20., 0., true);
                U += 2.;
            }
            Spot = Spot.Moved(In * .8, 0., -In);
            Long -= In * 1.6;
            Deep -= In;
            if (Long < 420. || Deep < 380.) break;
        }
        // The terrace before it.
        At(Is.Spot);
        const double Deck = Shape.Level + 3.;
        const double A = Is.From, B = Is.To;
        Big.Quad(FVector(A + 60., Deck, -Back + 4.), FVector(B - 60., Deck, -Back + 4.), FVector(B - 60., Deck, -40.), FVector(A + 60., Deck, -40.), Plank);
        Life(A + 120., B - 120., Deck, -Back + 30., -50., 0., true);
        if (Chance(.6)) for (double R = A + 260.; R < B - 200.; R += Pick(420., 700.)) Umbrella(R, Deck, -125., 128.);
        Take(Is.Spot, A, B, -Back, 0.);
    }

    void Tank(const FModel::FSpot& Spot, double U)
    {
        At(Spot);
        const double R = Pick(120., 150.), H = Pick(240., 300.), Leg = Pick(170., 260.);
        for (const double X : {-.72, .72}) for (const double Y : {-.72, .72}) Big.Box(X * R - 6., X * R + 6., U, U + Leg, Y * R - 6., Y * R + 6., SteelDark, FModel::Open | FModel::Back);
        for (const double Y : {-.72, .72}) { Fine.Pipe({FVector(-.72 * R, U + 20., Y * R), FVector(.72 * R, U + Leg - 20., Y * R)}, 2.2, 4, SteelDark); Fine.Pipe({FVector(.72 * R, U + 20., Y * R), FVector(-.72 * R, U + Leg - 20., Y * R)}, 2.2, 4, SteelDark); }
        Big.Box(-R * .95, R * .95, U + Leg, U + Leg + 14., -R * .95, R * .95, SteelDark, FModel::All);
        const bool bWood = Chance(.5);
        const FVector2D Side[] = {{R, U + Leg + 14.}, {R, U + Leg + 14. + H}}, Lid[] = {{R + 9., U + Leg + 12. + H}, {R * .5, U + Leg + 46. + H}, {0., U + Leg + 62. + H}};
        Big.Lathe(FVector(0., 0., 0.), Side, 18, bWood ? Wood : Galvanised);
        Big.Lathe(FVector(0., 0., 0.), Lid, 18, bWood ? WoodDark : SteelDark);
        for (int32 I = 0; I < 4; ++I) { const double Z = U + Leg + 40. + (H - 50.) * I / 3.; const FVector2D Hoop[] = {{R, Z}, {R + 2.5, Z}, {R + 2.5, Z + 6.}, {R, Z + 6.}}; Fine.Lathe(FVector(0., 0., 0.), Hoop, 18, bWood ? Iron : Rust); }
        for (const double X : {-16., 16.}) Fine.Pipe({FVector(X, U, R + 14.), FVector(X, U + Leg + H + 30., R + 14.)}, 1.8, 4, Iron);
        for (double Z = 30.; Z < Leg + H; Z += 34.) Fine.Pipe({FVector(-16., U + Z, R + 14.), FVector(16., U + Z, R + 14.)}, 1.3, 4, Iron);
        Fine.Pipe({FVector(R * .4, U, 0.), FVector(R * .4, U + Leg, 0.)}, 6., 6, Galvanised);
        Big.Solid(-R, R, U, U + Leg + H + 40., -R, R);
    }
    void Unit(const FModel::FSpot& Spot, double U, double W, double D, double H)
    {
        At(Spot);
        Big.Box(-W, W, U + 14., U + 14. + H, -D, D, Galvanised, FModel::All, 3.);
        for (const double X : {-W + 14., W - 24.}) Fine.Box(X, X + 10., U, U + 14., -D + 8., D - 8., SteelDark, FModel::Open | FModel::Back);
        const int32 Slats = FMath::RoundToInt32((H - 24.) / 11.);
        for (int32 I = 0; I < Slats; ++I) Fine.Quad(FVector(-W + 10., U + 33. + I * 11., D + .6), FVector(W - 10., U + 33. + I * 11., D + .6), FVector(W - 10., U + 28. + I * 11., D + 2.6), FVector(-W + 10., U + 28. + I * 11., D + 2.6), SteelDark);
        for (int32 I = 0; I < (W > 90. ? 2 : 1); ++I)
        {
            const double X = W > 90. ? (I ? W * .48 : -W * .48) : 0., R = FMath::Min(D * .78, W * .8);
            const FVector2D Ring[] = {{R, 0.}, {R, 13.}, {R - 5., 13.}, {R - 5., 3.}, {0., 3.}};
            Fine.Lathe(FVector(X, U + 14. + H, 0.), Ring, 10, SteelDark);
        }
    }
    void Aerial(const FModel::FSpot& Spot, double U)
    {
        At(Spot);
        const double H = Pick(260., 480.);
        Fine.Pipe({FVector(0., U, 0.), FVector(0., U + H, 0.)}, 2.4, 5, Galvanised);
        Fine.Pipe({FVector(0., U + H - 20., -70.), FVector(0., U + H - 20., 75.)}, 1.6, 4, Galvanised);
        for (int32 I = 0; I < 7; ++I) { const double O = -65. + I * 22., L = 62. - I * 6.; Fine.Pipe({FVector(-L, U + H - 20., O), FVector(L, U + H - 20., O)}, 1.1, 4, Galvanised); }
        for (const double X : {-90., 90.}) Fine.Pipe({FVector(X, U, X * .6), FVector(0., U + H * .7, 0.)}, .6, 3, Iron);
    }
    void Hut(const FModel::FSpot& Spot, double U)
    {
        At(Spot);
        const double W = 150., D = 190., H = 262.;
        Big.Box(-W, W, U, U + H, -D, D, Wall, FModel::Open | FModel::Back, 2.);
        Big.Box(-W - 16., W + 16., U + H, U + H + 13., -D - 16., D + 34., Trim, FModel::All, 2.);
        Fine.Box(-48., 48., U + 4., U + 212., D, D + 4., Door, FModel::Open, 1.);
        Fine.Frame(0., U + 106., 48., 108., 8., 7., Trim, 1.5, D);
        Fine.Box(-9., 9., U + 224., U + 240., D, D + 14., Bulb, FModel::Open, 2.);
        Fine.Pipe({FVector(W + 10., U, D - 40.), FVector(W + 10., U + H + 90., D - 40.)}, 5., 6, Galvanised);
        Big.Solid(-W, W, U, U + H, -D, D);
    }
    void Vents(const FModel::FSpot& Spot, double U)
    {
        At(Spot);
        for (int32 I = 0; I < 3; ++I)
        {
            const double R = I * 62. - 60., H = Pick(60., 120.);
            Fine.Pipe({FVector(R, U, 0.), FVector(R, U + H, 0.), FVector(R, U + H + 16., 10.), FVector(R, U + H + 8., 26.)}, 7., 7, Galvanised);
        }
    }
    void Dish(const FModel::FSpot& Spot, double U)
    {
        At(Spot);
        const double R = 135.;
        Big.Pipe({FVector(0., U, 0.), FVector(0., U + 130., 0.)}, 8., 7, SteelDark);
        // A bowl that looks up and out.
        const FVector N = FVector(.3, .72, .62).GetSafeNormal(), X = (N ^ FVector(0., 1., 0.)).GetSafeNormal(), Y = X ^ N, M(0., U + 165., 10.);
        const double Rings[] = {0., .4, .75, 1.};
        for (int32 K = 0; K < 3; ++K) for (int32 I = 0; I < 16; ++I)
        {
            const auto V = [&](double Q, int32 S) { const double A = UE_DOUBLE_TWO_PI * S / 16.; return M + (X * FMath::Cos(A) + Y * FMath::Sin(A)) * (R * Q) + N * (Q * Q * 42.); };
            const FVector A = V(Rings[K], I), B = V(Rings[K], I + 1), C = V(Rings[K + 1], I + 1), D = V(Rings[K + 1], I);
            if (K == 0) Big.Sheet({A, C, D}, White, Galvanised); else Big.Sheet({A, B, C, D}, White, Galvanised);
        }
        for (int32 I = 0; I < 3; ++I) { const double A = UE_DOUBLE_TWO_PI * I / 3.; Fine.Pipe({M + (X * FMath::Cos(A) + Y * FMath::Sin(A)) * R + N * 42., M + N * 120.}, 1.8, 4, SteelDark); }
    }
    void Line(const FModel::FSpot& Spot, double U)
    {
        // The washing.
        At(Spot);
        const double L = 420.;
        for (const double R : {0., L}) { Fine.Pipe({FVector(R, U, 0.), FVector(R, U + 210., 0.)}, 3.2, 5, White); Fine.Pipe({FVector(R, U + 205., -55.), FVector(R, U + 205., 55.)}, 2.2, 4, White); }
        for (const double O : {-45., 0., 45.})
        {
            Fine.Pipe({FVector(0., U + 207., O), FVector(L * .5, U + 196., O), FVector(L, U + 207., O)}, .5, 3, White);
            for (double R = 30.; R < L - 90.;)
            {
                const double W = Pick(45., 130.), H = Pick(60., 135.);
                if (Chance(.75) && R + W < L - 20.)
                {
                    const int32 Ink = Chance(.45) ? White : Chance(.35) ? ClothA : Chance(.5) ? Turquoise : Chance(.5) ? Coral : Cream;
                    const double Sway = Pick(-10., 14.);
                    Fine.Sheet({FVector(R, U + 199., O), FVector(R + W, U + 199., O), FVector(R + W, U + 199. - H * .5, O + Sway * .4), FVector(R, U + 199. - H * .5, O + Sway * .7)}, Ink);
                    Fine.Sheet({FVector(R, U + 199. - H * .5, O + Sway * .7), FVector(R + W, U + 199. - H * .5, O + Sway * .4), FVector(R + W, U + 199. - H, O + Sway), FVector(R, U + 197. - H, O + Sway * 1.3)}, Ink);
                }
                R += W + Pick(8., 50.);
            }
        }
    }
    void Bill(const FModel::FSpot& Spot, double U, double Long, double High)
    {
        // Its boards are bare: whoever has a picture for it finds it in Boards.
        At(Spot);
        const double Foot = 150., Half = Long * .5;
        for (int32 I = 0; I < 4; ++I)
        {
            const double R = -Half + 40. + (Long - 80.) * I / 3.;
            Big.Box(R - 7., R + 7., U, U + Foot + High, -22., -8., SteelDark, FModel::Open | FModel::Back);
            Big.Pipe({FVector(R, U, -230.), FVector(R, U + Foot + High * .72, -20.)}, 5., 4, SteelDark);
            Fine.Pipe({FVector(R, U + 10., -20.), FVector(R, U + Foot * .8, -165.)}, 3., 4, SteelDark);
        }
        for (const double Z : {0., .5, 1.}) Fine.Box(-Half + 20., Half - 20., U + Foot + (High - 10.) * Z, U + Foot + (High - 10.) * Z + 10., -8., 0., SteelDark, FModel::Open | FModel::Back);
        Big.Box(-Half, Half, U + Foot, U + Foot + High, 0., 9., Cream, FModel::Open | FModel::Back);
        Fine.Frame(0., U + Foot + High * .5, Half - 9., High * .5 - 9., 9., 14., SteelDark);
        // The walk before it and its lamps.
        Fine.Box(-Half, Half, U + Foot - 26., U + Foot - 20., 9., 78., Plank, FModel::All);
        for (int32 I = 0; I < 4; ++I)
        {
            const double R = -Half + Long * (I + .5) / 4.;
            Fine.Pipe({FVector(R, U + Foot - 20., 9.), FVector(R, U + Foot - 12., 100.), FVector(R, U + Foot + 6., 118.)}, 2., 4, SteelDark);
            Fine.Box(R - 20., R + 20., U + Foot, U + Foot + 12., 104., 124., SteelDark, FModel::All);
            Fine.Quad(FVector(R - 17., U + Foot + 12.5, 103.), FVector(R + 17., U + Foot + 12.5, 103.), FVector(R + 17., U + Foot + 12.5, 122.), FVector(R - 17., U + Foot + 12.5, 122.), Bulb);
        }
        Big.Solid(-Half, Half, U + Foot, U + Foot + High, -10., 12.);
        Into.Boards.Add({Spot.At(0., U + Foot + High * .5, 14.), Spot.Out, Long - 30., High - 30., false});
        Mural(Half - 14., U + Foot + 14., High - 28., 9.5);
    }
    // What is painted on it until somebody has something better: a sunset, rays, sails or a skyline. No words, no names.
    void Mural(double Half, double U, double High, double O)
    {
        double Up = O;
        const auto Flat = [&](TConstArrayView<FVector2D> Loop, int32 Ink) { TArray<FVector> P; for (const FVector2D& E : Loop) P.Add(FVector(E.X * Half, U + E.Y * High, Up)); Big.Face(P, Ink); };
        const auto Band = [&](double A, double B, int32 Ink) { Flat({{-1., B}, {1., B}, {1., A}, {-1., A}}, Ink); };
        const double Tall = High / Half;        // to keep a circle round
        const auto Disc = [&](double X, double Y, double R, double From, double To, int32 Ink)
        {
            TArray<FVector2D> P;
            for (int32 I = 0; I <= 20; ++I) { const double A = (From + (To - From) * I / 20.) * UE_DOUBLE_PI / 180.; P.Add(FVector2D(X - FMath::Cos(A) * R * Tall, Y + FMath::Sin(A) * R)); }
            Flat(P, Ink);
        };
        const auto Palm1 = [&](double X, double Size, double Lean, int32 Ink)
        {
            for (int32 I = 0; I < 5; ++I)
            {
                const double A = I / 5., B = (I + 1) / 5., Xa = X + Lean * A * A, Xb = X + Lean * B * B;
                Flat({{Xb - .009, Size * B}, {Xb + .009, Size * B}, {Xa + .012, Size * A}, {Xa - .012, Size * A}}, Ink);
            }
            for (int32 I = 0; I < 9; ++I)
            {
                const double A = UE_DOUBLE_PI * (-.18 + 1.36 * I / 8.), L = Size * .42, C = FMath::Cos(A), S = FMath::Sin(A);
                const FVector2D Top(X + Lean, Size), Mid(Top.X - C * L * .55 * Tall, Top.Y + S * L * .5 + L * .16), Tip(Top.X - C * L * Tall, Top.Y + S * L * .55 - L * .22), N(S * .05 * Tall, C * .05);
                Flat({Top, Mid + N, Tip}, Ink);
                Flat({Top, Tip, Mid + N}, Ink);
                Flat({Top, Mid - N, Tip}, Ink);
                Flat({Top, Tip, Mid - N}, Ink);
            }
        };
        switch (Order.Seed % 4)
        {
        case 0:
            Band(.72, 1., Navy); Band(.52, .72, FlowerPink); Band(.36, .52, Coral); Band(.24, .36, Sun); Band(0., .24, Turquoise);
            Up += .5;
            Disc(.12, .24, .5, 0., 180., Sun);
            Up += .5;
            for (int32 I = 0; I < 4; ++I) Band(.29 + I * .085, .29 + I * .085 + .026 - I * .004, I < 1 ? Sun : I < 2 ? Coral : FlowerPink);
            for (int32 I = 0; I < 5; ++I) Flat({{-.2 + I * .05, .2 - I * .045}, {.46 - I * .04, .2 - I * .045}, {.42 - I * .04, .185 - I * .045}, {-.16 + I * .05, .185 - I * .045}}, Cream);
            Up += .5;
            Palm1(-.66, .8, .1, Rubber); Palm1(-.84, .56, -.05, Rubber); Palm1(.86, .62, -.08, Rubber);
            break;
        case 1:
            Band(0., 1., Cream);
            Up += .5;
            for (int32 I = 0; I < 9; ++I)
            {
                const double A = UE_DOUBLE_PI * (I + .12) / 9., B = UE_DOUBLE_PI * (I + .62) / 9., R = 1.02;
                const FVector2D Pa(-FMath::Cos(A) * R, FMath::Sin(A) * .98), Pb(-FMath::Cos(B) * R, FMath::Sin(B) * .98);
                Flat({{0., 0.}, {FMath::Clamp(Pa.X, -1., 1.), Pa.Y}, {FMath::Clamp(Pb.X, -1., 1.), Pb.Y}}, I % 2 ? Coral : Sun);
            }
            Up += .5;
            Disc(0., 0., .56, 0., 180., Turquoise);
            Up += .5;
            Disc(0., 0., .44, 0., 180., Navy);
            Up += .5;
            Disc(0., 0., .32, 0., 180., Coral);
            Palm1(-.6, .7, .05, Rubber); Palm1(.62, .74, -.06, Rubber);
            break;
        case 2:
            Band(.3, 1., Cream); Band(.2, .3, Turquoise); Band(.1, .2, Navy); Band(0., .1, Turquoise);
            Up += .5;
            for (int32 I = 0; I < 4; ++I)
            {
                const double X = -.68 + I * .44, H = .5 + .14 * (I % 2);
                Flat({{X, .34 + H}, {X + .17, .36}, {X, .36}}, I % 2 ? Coral : Navy);
                Flat({{X - .02, .3 + H}, {X - .02, .38}, {X - .13, .38}}, I % 2 ? Sun : Coral);
                Flat({{X - .15, .34}, {X + .17, .34}, {X + .11, .25}, {X - .1, .25}}, White);
            }
            Disc(.8, .8, .11, 0., 360., Sun);
            break;
        default:
            Band(0., 1., Navy);
            Up += .5;
            Disc(-.45, .6, .27, 0., 360., Cream);
            Up += .5;
            for (int32 I = 0; I < 11; ++I)
            {
                const double A = -1. + I * .182, H = .2 + .1 * ((I * 7) % 5);
                const int32 Ink = I % 3 == 0 ? Coral : I % 3 == 1 ? Turquoise : FlowerPink;
                Flat({{A, H}, {A + .17, H}, {A + .17, 0.}, {A, 0.}}, Ink);
                Flat({{A + .04, H + .07}, {A + .13, H + .07}, {A + .13, H}, {A + .04, H}}, Ink);
                for (int32 K = 0; K < 3; ++K) Flat({{A + .035 + K * .037, H - .04}, {A + .055 + K * .037, H - .04}, {A + .055 + K * .037, .03}, {A + .035 + K * .037, .03}}, Navy);
            }
            break;
        }
    }
    // A bent tube that shines at night, along the points.
    void Tube(TConstArrayView<FVector> Way, int32 Ink) { Big.Pipe(Way, 2., 5, Ink); }
    int32 Shine() const { return Order.Seed % 3 == 0 ? TubePink : Order.Seed % 3 == 1 ? TubeGreen : TubeBlue; }

    void Rooftop()
    {
        const double U = Shape.Level;
        // From the front to the back: what is near the street is seen.
        TArray<int32> By;
        for (int32 W = 0; W < Shape.Walls.Num(); ++W) if (FMath::Abs(Shape.Walls[W].High - U) < 220. && Shape.Walls[W].Wide > 500.) By.Add(W);
        if (By.Num() == 0) return;
        By.Sort([this](int32 A, int32 B) { return Rank(A) > Rank(B); });
        const auto Try = [&](double HalfR, double HalfO, double Near1, double Far1, int32 Tries, auto&& Do)
        {
            for (int32 T = 0; T < Tries; ++T)
            {
                const FWall& Is = Shape.Walls[By[Chance(.7) ? 0 : Among(By.Num())]];
                if (Is.Wide < HalfR * 2. + 120.) continue;
                const double R = Pick(HalfR + 60., Is.Wide - HalfR - 60.), O = -Pick(Near1 + HalfO, Far1 + HalfO);
                if (!Free(Is.Spot, R - HalfR, R + HalfR, O - HalfO, O + HalfO, U)) continue;
                Take(Is.Spot, R - HalfR - 30., R + HalfR + 30., O - HalfO - 30., O + HalfO + 30.);
                Do(Is.Spot.Moved(R, 0., O));
                return true;
            }
            return false;
        };
        const FWall& Face = Shape.Walls[By[0]];
        if (Order.Seed % 5 == 2 && Order.Storeys == 0 && U < 2200. && Street(By[0]) && Order.Manner != FOrder::Tiled)
        {
            const double Long = FMath::Clamp(Face.Wide * .55, 620., 980.);
            Try(Long * .5, 130., 60., 90., 10, [&](const FModel::FSpot& Spot) { Bill(Spot.Moved(0., 0., 110.), U, Long, 330.); });
        }
        Try(150., 190., 420., 900., 14, [&](const FModel::FSpot& Spot) { Hut(Spot, U); });
        if (Order.Manner == FOrder::Flats || Order.Seed % 4 == 1) Try(150., 150., 110., 420., 16, [&](const FModel::FSpot& Spot) { Tank(Spot, U); });
        const FVector Size = Shape.Bounds.Max - Shape.Bounds.Min;
        const int32 Units = 2 + Among(3) + (Size.X * Size.Y > 9.e6 ? 2 : 0);
        for (int32 I = 0; I < Units; ++I) { const double W = I ? 62. : 120., D = I ? 45. : 72., H = I ? 82. : 118.; Try(W, D, I ? 70. : 150., 700., 10, [&](const FModel::FSpot& Spot) { Unit(Spot, U, W, D, H); }); }
        const int32 Aerials = Order.Manner == FOrder::Flats ? 3 : 1 + Among(2);
        for (int32 I = 0; I < Aerials; ++I) Try(65., 80., 30., 500., 8, [&](const FModel::FSpot& Spot) { Aerial(Spot, U); });
        for (int32 I = 0; I < 2; ++I) Try(95., 40., 40., 700., 6, [&](const FModel::FSpot& Spot) { Vents(Spot, U); });
        if (Order.Seed % 6 == 3) Try(140., 140., 130., 500., 10, [&](const FModel::FSpot& Spot) { Dish(Spot, U); });
        if (Order.Manner == FOrder::Flats || Order.Manner == FOrder::Tiled) Try(215., 65., 40., 330., 10, [&](const FModel::FSpot& Spot) { Line(Spot.Moved(-210., 0., 0.), U); });
        if (Order.Storeys == 0 && Order.Manner != FOrder::Flats)
            Try(300., 170., 30., 160., 10, [&](const FModel::FSpot& Spot)
            {
                // A place in the sun.
                At(Spot);
                Big.Box(-300., 300., U, U + 9., -170., 170., Plank, FModel::Open | FModel::Back);
                for (const double R : {-190., 10., 200.}) { if (Chance(.75)) Umbrella(R, U + 9., 30., 125.); Chair(R - 62., U + 9., 10., Pick(-25., 25.), ClothA); if (Chance(.7)) Chair(R + 62., U + 9., 10., Pick(-25., 25.), ClothA); }
                for (const double R : {-280., 280.}) Plant(R, U + 9., 140., 75.);
            });
    }

    // ---- a house at a crossing

    void Corner()
    {
        if (!Shape.Walls.IsValidIndex(Order.Corner)) return;
        const FWall& Is = Shape.Walls[Order.Corner];
        if (Is.Rows.Num() == 0) return;
        const double Low = FMath::Max(392., Is.Rows[0].Floor), R = 235., Side = Order.bCornerRight ? Is.Wide - 45. : 45., Top = Is.High;
        const FModel::FSpot Spot = Is.Spot.Moved(Side, 0., -45.);
        At(Spot);
        const FVector Foot(0., 0., 0.);
        Tower.On = Spot;
        Tower.Half = R + 12.;
        Tower.bRound = Order.Manner == FOrder::Deco || Order.Manner == FOrder::Modern;
        if (Order.Manner == FOrder::Deco || Order.Manner == FOrder::Modern)
        {
            // A round tower with windows all the way round it, hung on the corner.
            const bool bLedge = Is.Rows[0].Ledge != INDEX_NONE;
            const FVector2D Under[] = {{40., Low - 96.}, {110., Low - 96.}, {110., Low - 66.}, {170., Low - 66.}, {170., Low - 34.}, {R + 6., Low - 34.}, {R + 6., Low - 4.}, {R, Low - 4.}};
            if (!bLedge) Big.Lathe(Foot, Under, 24, Trim);
            for (int32 K = 0; K < Is.Rows.Num(); ++K)
            {
                const FWall::FRow& Row = Is.Rows[K];
                const double A = K ? Is.Rows[K - 1].U + Is.Rows[K - 1].High * .5 + 26. : Low - 4., Sill = Row.U - Row.High * .5, Head = Row.U + Row.High * .5 + 12.;
                const FVector2D Solid1[] = {{R, A}, {R, Sill}}, Pane[] = {{R - 12., Sill}, {R - 12., Head}};
                Big.Lathe(Foot, Solid1, 24, Wall);
                Big.Lathe(Foot, Pane, 24, K % 2 ? Glass : GlassBlue);
                const FVector2D Sill1[] = {{R + 5., Sill - 7.}, {R + 5., Sill}, {R - 12., Sill}};
                Big.Lathe(Foot, Sill1, 24, Trim);
                const FVector2D Under1[] = {{R - 12., Head}, {R + 30., Head}, {R + 30., Head + 10.}, {R, Head + 14.}};
                Big.Lathe(Foot, Under1, 24, Trim);
                for (int32 I = 0; I < 12; ++I)
                {
                    const double Q = UE_DOUBLE_TWO_PI * I / 12.;
                    const FVector P(-FMath::Cos(Q) * (R - 11.), 0., FMath::Sin(Q) * (R - 11.));
                    Big.Box(P.X - 3.5, P.X + 3.5, Sill, Head, P.Z - 3.5, P.Z + 3.5, White, FModel::Front | FModel::Back | FModel::Sides);
                }
                const FVector2D Band[] = {{R, (A + Sill) * .5 - 4.}, {R + 3., (A + Sill) * .5 - 4.}, {R + 3., (A + Sill) * .5 + 4.}, {R, (A + Sill) * .5 + 4.}};
                Big.Lathe(Foot, Band, 24, Accent);
                if (K + 1 == Is.Rows.Num())
                {
                    const double E = Head + 14.;
                    const FVector2D Drum[] = {{R, E}, {R, Top + 90.}, {R + 9., Top + 90.}, {R + 9., Top + 104.}, {R - 46., Top + 104.}, {R - 46., Top + 210.}, {R - 38., Top + 210.}, {R - 38., Top + 222.}, {R - 96., Top + 222.}, {R - 96., Top + 310.}, {R - 90., Top + 310.}, {R - 90., Top + 320.}, {0., Top + 334.}};
                    Big.Lathe(Foot, Drum, 24, Wall);
                    for (const double Z : {Top + 86., Top + 226.}) { const double Q = Z < Top + 100. ? R + 6. : R - 34.; const FVector2D Ring[] = {{Q, Z}, {Q + 4., Z}, {Q + 4., Z + 4.}, {Q, Z + 4.}}; Big.Lathe(Foot, Ring, 24, Shine()); }
                    for (int32 I = 0; I < 16; ++I)
                    {
                        const double Q = UE_DOUBLE_TWO_PI * I / 16.;
                        const FVector P(-FMath::Cos(Q) * (R - 45.), 0., FMath::Sin(Q) * (R - 45.));
                        Big.Box(P.X - 6., P.X + 6., Top + 112., Top + 236., P.Z - 6., P.Z + 6., Accent, FModel::Front | FModel::Back | FModel::Sides | FModel::Top);
                    }
                    Big.Pipe({FVector(0., Top + 320., 0.), FVector(0., Top + 700., 0.)}, 5., 6, White);
                    for (int32 I = 0; I < 3; ++I) { const double Z = Top + 410. + I * 60., W = 62. - I * 15.; const FVector2D Disc[] = {{0., Z}, {W, Z}, {W, Z + 7.}, {0., Z + 9.}}; Big.Lathe(Foot, Disc, 16, Second); }
                    const FVector2D Ball[] = {{0., Top + 694.}, {8., Top + 698.}, {11., Top + 706.}, {8., Top + 714.}, {0., Top + 718.}};
                    Fine.Lathe(Foot, Ball, 8, Red);
                }
            }
            Fin(Spot, Low + 20., Top + 60., R);
            Big.Solid(-R, R, Low - 60., Top + 300., -R, R);
        }
        else
        {
            // A square tower that looks over the roofs, tiled or with a cornice.
            const double H = 235., B = 40.;
            const FModel::FSpot Own = Is.Spot.Moved(Order.bCornerRight ? Is.Wide + B - H * 2. : -B, 0., B);
            Tower.On = Own.Moved(H, 0., -H);
            Tower.Half = H + 12.;
            for (int32 S = 0; S < 4; ++S)
            {
                const double L = H * 2.;
                const FModel::FSpot On = S == 0 ? Own : S == 1 ? Own.Moved(L, 0., 0.).Turned(-90.) : S == 2 ? Own.Moved(L, 0., -L).Turned(180.) : Own.Moved(0., 0., -L).Turned(90.);
                At(On);
                // Before the wall of the house from the second floor on, with a bay for each floor where it looks at the street.
                const double Base = Is.Rows[0].Ledge == INDEX_NONE ? Low - 20. : Low;
                Big.Quad(FVector(0., Top + 60., 0.), FVector(L, Top + 60., 0.), FVector(L, Base, 0.), FVector(0., Base, 0.), Wall);
                for (const FWall::FRow& Row : Is.Rows)
                {
                    FWall::FPane P;
                    P.R = L * .5; P.U = Row.U; P.Wide = 190.; P.High = Row.High;
                    Glaze(P.R - 95., P.R + 95., P.U - P.High * .5, P.U + P.High * .5, 1., Chance(.25) ? Lit : Glass);
                    for (const double X : {-32., 32.}) Fine.Box(P.R + X - 2.5, P.R + X + 2.5, P.U - P.High * .5, P.U + P.High * .5, 1., 5., Trim, FModel::Open);
                    Fine.Box(P.R - 95., P.R + 95., P.U - 2.5, P.U + 2.5, 1., 5.5, Trim, FModel::Open);
                    Fine.Frame(P.R, P.U, 90., P.High * .5 - 5., 12., 11., Trim);
                    Big.Box(P.R - 118., P.R + 118., P.U - P.High * .5 - 12., P.U - P.High * .5 - 1., 0., 19., Trim, FModel::Open, 1.5);
                    if (Order.Manner == FOrder::Tiled) Arch(P, 0.);
                }
                Big.Box(-8. - S * .4, L + 8. + S * .4, Top + 44., Top + 62., 0., 9. + S * .4, Trim, FModel::Open, 2.);
                // Open above, on four posts with arches between them.
                const double A = Top + 62., Z = Top + 330.;
                for (const double X : {0., L - 74.}) Big.Box(X, X + 74., A, Z, -74., 0., Wall, FModel::Open | FModel::Back, 2.);
                constexpr int32 Steps = 8;
                const double R0 = 74., R1 = L - 74., M = L * .5, Half = M - 74., Spring = Z - 40. - Half * .72;
                for (int32 I = 0; I < Steps; ++I)
                {
                    const double Q0 = UE_DOUBLE_PI * I / Steps, Q1 = UE_DOUBLE_PI * (I + 1) / Steps;
                    const FVector2D P0(M - FMath::Cos(Q0) * Half, Spring + FMath::Sin(Q0) * Half * .72), P1(M - FMath::Cos(Q1) * Half, Spring + FMath::Sin(Q1) * Half * .72);
                    Big.Sheet({FVector(P0.X, Z, -1.), FVector(P1.X, Z, -1.), FVector(P1.X, P1.Y, -1.), FVector(P0.X, P0.Y, -1.)}, Wall);
                    Big.Quad(FVector(P0.X, P0.Y, -1.), FVector(P1.X, P1.Y, -1.), FVector(P1.X, P1.Y, -30.), FVector(P0.X, P0.Y, -30.), Shade);
                    Big.Quad(FVector(P1.X, Z, -30.), FVector(P0.X, Z, -30.), FVector(P0.X, P0.Y, -30.), FVector(P1.X, P1.Y, -30.), Shade);
                }
                const FVector2D Way[] = {{R0, -16.}, {R1, -16.}};
                Rail(Way, A, 1);
                Big.Box(-10. - S * .4, L + 10. + S * .4, Z - 2., Z + 16. + S * .3, -40., 10. + S * .4, Trim, FModel::Open, 2.);
                // Its roof.
                const double E = 46., C = Order.Manner == FOrder::Tiled ? 175. : 90.;
                Big.Face({FVector(M, Z + 14. + C, -M), FVector(L + E, Z + 14., E), FVector(-E, Z + 14., E)}, Order.Manner == FOrder::Tiled ? Tile : TileDark);
                Big.Quad(FVector(-E, Z + 13., E), FVector(L + E, Z + 13., E), FVector(L, Z + 11., 0.), FVector(0., Z + 11., 0.), WoodDark);
                if (Order.Manner == FOrder::Tiled)
                    for (int32 I = 1; I < 22; ++I)
                    {
                        const double X = -E + (L + E * 2.) * I / 22., Up = 1. - FMath::Abs(X - M) / (M + E);
                        Big.Pipe({FVector(X, Z + 16., E), FVector(X + (M - X) * .02, Z + 16. + C * Up, E - (M + E) * Up)}, 7., 4, I % 4 == 1 ? TileDark : Tile);
                    }
            }
            At(Own);
            Big.Quad(FVector(0., Top + 62., -H * 2.), FVector(H * 2., Top + 62., -H * 2.), FVector(H * 2., Top + 62., 0.), FVector(0., Top + 62., 0.), Concrete);
            if (Is.Rows[0].Ledge == INDEX_NONE) Big.Slab(FModel::Round(0., H * 2., -H * 2., 0., 1., 1), Low - 34., Low - 20., Trim, INDEX_NONE, Shade);
            if (Is.Rows[0].Ledge == INDEX_NONE) for (const double X : {60., H, H * 2. - 60.}) Big.Box(X - 10., X + 10., Low - 74., Low - 34., -B, -8., Trim, FModel::Open, 2.);
            const double Peak = Top + 344. + (Order.Manner == FOrder::Tiled ? 175. : 90.);
            Fine.Pipe({FVector(H, Peak - 19., -H), FVector(H, Peak + 121., -H)}, 3., 5, Iron);
            Big.Solid(0., H * 2., Low - 34., Top + 480., -H * 2., 0.);
        }
        // Nothing else grows out of it.
        Take(Spot, -R - 30., R + 30., -R - 30., R + 30.);
    }
    // The frame of an upright sign, bare, on the way out of the corner.
    void Fin(const FModel::FSpot& Spot, double U0, double U1, double R)
    {
        const FModel::FSpot On = Spot.Turned(Order.bCornerRight ? -45. : 45.);
        // Its broad sides look along both streets.
        const FModel::FSpot Flat = On.Moved(0., 0., R).Turned(-90.);
        At(Flat);
        const double W = 118.;
        Big.Box(0., W, U0, U1, -11., 11., Accent, FModel::All, 2.);
        Big.Box(-6., W + 9., U1, U1 + 16., -17., 17., Trim, FModel::All, 2.);
        Big.Box(-6., W + 9., U0 - 16., U0, -17., 17., Trim, FModel::All, 2.);
        for (double U = U0 + 60.; U < U1; U += 230.) Fine.Box(-26., 0., U, U + 12., -5., 5., SteelDark, FModel::All);
        // Lines and arrows of light on both sides.
        for (const double O : {14., -14.})
        {
            Tube({FVector(9., U0 + 12., O), FVector(9., U1 - 12., O), FVector(W - 9., U1 - 12., O), FVector(W - 9., U0 + 12., O), FVector(9., U0 + 12., O)}, Shine());
            const int32 Many = FMath::Max(3, FMath::RoundToInt32((U1 - U0) / 130.));
            for (int32 I = 0; I < Many; ++I)
            {
                const double M = U0 + (U1 - U0) * (I + .5) / Many;
                Tube({FVector(26., M + 26., O), FVector(W * .5, M - 14., O), FVector(W - 26., M + 26., O)}, I % 2 ? Bulb : TubePink);
            }
        }
        Into.Boards.Add({Flat.At(W * .5, (U0 + U1) * .5, 17.), Flat.Out, W - 16., U1 - U0 - 20., true});
        Into.Boards.Add({Flat.At(W * .5, (U0 + U1) * .5, -17.), Flat.Out * -1., W - 16., U1 - U0 - 20., true});
    }
};
}

void FPalmHouseDress::Make(const FPalmHouseShape& Shape, const FPalmHouseOrder& Order)
{
    Big.Scheme = Fine.Scheme = Order.Scheme;
    FDresser Is(Shape, Order, *this);
    Is.Corner();
    Is.Walls();
    Is.Crowns();
    Is.Storeys();
    Is.Rooftop();
}
