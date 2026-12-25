#include "PalmHousePlan.h"

namespace
{
constexpr double Look = 2600.;      // how far a wall looks for the next house
constexpr double Onward = 12000.;   // a street goes on behind the place where the traffic turns
constexpr double Evening = 170.;    // which way the light goes in the last hours: from the sea into the town

FVector Turn(const FVector& V, double Yaw)
{
    const double A = FMath::DegreesToRadians(Yaw), C = FMath::Cos(A), S = FMath::Sin(A);
    return FVector(V.X * C - V.Y * S, V.X * S + V.Y * C, V.Z);
}
// How far one gets from there on the ground before that box, in its own space.
double Reach(const FBox& Box, const FVector& From, const FVector& Way, double Most)
{
    double T0 = 0., T1 = Most;
    for (int32 K = 0; K < 2; ++K)
    {
        const double P = K ? From.Y : From.X, D = K ? Way.Y : Way.X, A = K ? Box.Min.Y : Box.Min.X, B = K ? Box.Max.Y : Box.Max.X;
        if (FMath::Abs(D) < 1.e-6) { if (P < A || P > B) return Most; continue; }
        const double U = (A - P) / D, V = (B - P) / D;
        T0 = FMath::Max(T0, FMath::Min(U, V));
        T1 = FMath::Min(T1, FMath::Max(U, V));
    }
    return T0 < T1 ? T0 : Most;
}
// The walls as they were when the paint was fresh, before the sun took a fifth of it. Which neighbours are alike is judged by these, so that a tint can be
// changed without the whole town changing its colours round.
constexpr uint32 Fresh[PalmHouseInk::Schemes] = {0xEFE4CE, 0xF0B78E, 0xAFD6C0, 0xE6A3A0, 0xA5C6DB, 0xECD089, 0xC3B1D4, 0xD39A62, 0xF2ECDF, 0x79B9B0, 0xE28B73, 0xC9BFAE, 0xC98673, 0xDCC79C};

// How far apart two of the wall colours are: 0 the same, below .3 one takes them for the same paint.
double Unlike(int32 A, int32 B)
{
    const auto Seen = [](uint32 Hex) { return FLinearColor(float(Hex >> 16 & 255) / 255.f, float(Hex >> 8 & 255) / 255.f, float(Hex & 255) / 255.f); };
    const FLinearColor X = Seen(Fresh[A]), Y = Seen(Fresh[B]);
    const FVector D(double(X.R) - Y.R, double(X.G) - Y.G, double(X.B) - Y.B);
    const double Light = D.X * .3 + D.Y * .59 + D.Z * .11, Red = (D.X - D.Y) * 2., Yellow = ((D.X + D.Y) * .5 - D.Z) * 1.3;
    return FMath::Sqrt(Light * Light + Red * Red + Yellow * Yellow);
}
}

double FPalmHouseRoad::Off(const FVector& At) const
{
    const FVector D = Turn(At - FVector(X, Y, 0.), -Yaw);
    const double A = FMath::Max(0., FMath::Abs(D.X) - HalfLong), B = FMath::Max(0., FMath::Abs(D.Y) - HalfWide);
    return FMath::Sqrt(A * A + B * B);
}

TArray<FPalmHouseOrder> PalmHouseTown(TConstArrayView<FPalmHouseShape> Shapes, TConstArrayView<FPalmHouseSite> Sites, TConstArrayView<FPalmHouseRoad> Roads)
{
    TArray<FPalmHouseOrder> Made;
    Made.SetNum(Sites.Num());
    TArray<int32> Turns;
    for (int32 I = 0; I < Sites.Num(); ++I) Turns.Add(I);
    // Along the streets, which run north and south here, so that a house knows the one before it.
    Turns.Sort([&Sites](int32 A, int32 B) { const int32 X = FMath::FloorToInt32(Sites[A].At.X / 6000.), Y = FMath::FloorToInt32(Sites[B].At.X / 6000.); return X != Y ? X < Y : Sites[A].At.Y < Sites[B].At.Y; });
    const auto Clear = [&](int32 Own, const FVector& From, const FVector& Way, double Most)
    {
        double Least = Most;
        for (int32 I = 0; I < Sites.Num(); ++I)
        {
            if (I == Own || !Shapes[Sites[I].Shape].Walls.Num()) continue;
            const FVector D = From - Sites[I].At;
            if (D.X * D.X + D.Y * D.Y > 1.e8) continue;
            const FPalmHouseShape& Its = Shapes[Sites[I].Shape];
            const double Size = Sites[I].Size;
            const FVector P = Turn(D, -Sites[I].Yaw) * (1. / Size), V = Turn(Way, -Sites[I].Yaw);
            double T = Reach(Its.Bounds, P, V, Most / Size);
            // Not everywhere in the box round a house there is some of it.
            while (T * Size < Least && Its.Top(P.X + V.X * (T + 15.), P.Y + V.Y * (T + 15.)) < 250.) T += 50.;
            Least = FMath::Min(Least, T * Size);
        }
        return Least;
    };
    // How high that is which stands in the first two metres from there.
    const auto Before = [&](int32 Own, const FVector& From, const FVector& Way)
    {
        double Most = 0.;
        for (int32 I = 0; I < Sites.Num(); ++I)
        {
            const FVector D = From - Sites[I].At;
            if (I == Own || D.X * D.X + D.Y * D.Y > 1.e8) continue;
            const double Size = Sites[I].Size;
            const FVector P = Turn(D, -Sites[I].Yaw) * (1. / Size), V = Turn(Way, -Sites[I].Yaw);
            for (double T = 15.; T < 200.; T += 35.) Most = FMath::Max(Most, Shapes[Sites[I].Shape].Top(P.X + V.X * T, P.Y + V.Y * T) * Size + Sites[I].At.Z - Sites[Own].At.Z);
        }
        return Most;
    };
    const auto Road = [&](const FVector& From, const FVector& Way, double More, double Most)
    {
        double Least = Most;
        for (const FPalmHouseRoad& R : Roads)
        {
            const FBox Box(FVector(-R.HalfLong - More, -R.HalfWide, 0.), FVector(R.HalfLong + More, R.HalfWide, 0.));
            Least = FMath::Min(Least, Reach(Box, Turn(From - FVector(R.X, R.Y, 0.), -R.Yaw), Turn(Way, -R.Yaw), Most));
        }
        return Least;
    };
    TArray<uint8> Done;
    Done.Init(0, Sites.Num());
    TArray<int32> Used;                 // houses that have each of the colours
    Used.Init(0, PalmHouseInk::Schemes);
    int32 Count = 0;
    for (const int32 I : Turns)
    {
        const FPalmHouseSite& Site = Sites[I];
        const FPalmHouseShape& Shape = Shapes[Site.Shape];
        FPalmHouseOrder& Order = Made[I];
        Order.Seed = FMath::Abs(FMath::RoundToInt32(Site.At.X * .0071) * 131 + FMath::RoundToInt32(Site.At.Y * .0093) * 17 + Site.Shape) % 99991;
        Order.Evening = Turn(FVector(1., 0., 0.), Evening - Site.Yaw);
        FRandomStream Rand(Order.Seed * 31 + 7);
        const auto World = [&](const FVector& P) { return Site.At + Turn(P * Site.Size, Site.Yaw); };
        for (int32 W = 0; W < Shape.Walls.Num(); ++W)
        {
            const FPalmHouseWall& Wall = Shape.Walls[W];
            // Foot by foot: where the next house stands right before it nothing can be on it, up to the roof of that one.
            const int32 Parts = FMath::Clamp(FMath::RoundToInt32(Wall.Wide / 150.), 4, 40);
            double Room = Look;
            int32 Free = 0;
            for (int32 K = 0; K < Parts; ++K)
            {
                const FVector From = World(Wall.Spot.At(Wall.Wide * (K + .5) / Parts, 0., 3.)), Way = Turn(Wall.Spot.Out, Site.Yaw);
                const double Far = Clear(I, From, Way, Look);
                if (Far >= 190.) { Room = FMath::Min(Room, Far); ++Free; continue; }
                const double Up = Before(I, From, Way) + 60.;
                if (Up < Wall.High - 200.) ++Free;
                FPalmHouseOrder::FKeep* const Last = Order.Keeps.Num() ? &Order.Keeps.Last() : nullptr;
                if (Last && Last->Wall == W && FMath::Abs(Last->Up - Up) < 40. && Last->R1 > Wall.Wide * K / Parts) { Last->R1 = Wall.Wide * (K + 1) / Parts + 20.; Last->Up = FMath::Max(Last->Up, Up); }
                else Order.Keeps.Add({W, Wall.Wide * K / Parts - 20., Wall.Wide * (K + 1) / Parts + 20., Up});
            }
            Order.Room.Add(Free * 6 >= Parts ? Room : 0.);
        }
        // Whoever builds the ground floors comes 24 metres far from a kerb, and does all of a wall that stands within ten. What is well beyond that is ours.
        // Measured as PalmBeachTraffic::OnCarriageway does: the longer of the two ways to a road, and one that ended a while ago does not count.
        const auto Away = [&](const FVector& At)
        {
            double Least = 1.e9;
            for (const FPalmHouseRoad& R : Roads)
            {
                const double Span = R.HalfLong + R.HalfWide + 150.;
                if (FMath::Abs(At.X - R.X) > Span || FMath::Abs(At.Y - R.Y) > Span) continue;
                const FVector D = Turn(At - FVector(R.X, R.Y, 0.), -R.Yaw);
                Least = FMath::Min(Least, FMath::Max(FMath::Abs(D.X) - R.HalfLong, FMath::Abs(D.Y) - R.HalfWide));
            }
            return Least;
        };
        for (int32 W = 0; W < Shape.Walls.Num(); ++W)
        {
            const FPalmHouseWall& Wall = Shape.Walls[W];
            if (Away(World(Wall.Spot.At(Wall.Wide * .5, 0., 60.))) < 1400.) continue;
            for (const auto& Pane : Wall.Panes) if (Pane.U < 380. && Away(World(Wall.Spot.At(Pane.R, 0., 0.))) > 2450.) Order.Afar.Add({W, Pane.R - 5., Pane.R + 5., 380.});
        }
        // A wall looks at a road when most of it does and no house is between. Where none does, the road may be further off, behind a yard, or it ended a moment ago.
        struct FTry { double More, Most; };
        bool bSees = false;
        for (const FTry& Try : {FTry{0., Look}, FTry{0., Look * 2.}, FTry{Onward, Look}})
        {
            if (bSees) break;
            Order.Street.Reset();
            for (const FPalmHouseWall& Wall : Shape.Walls)
            {
                int32 Sees = 0;
                double Off = Look * 100.;
                for (const double Part : {.1, .3, .5, .7, .9})
                {
                    const FVector From = World(Wall.Spot.At(Wall.Wide * Part, 0., 3.)), Way = Turn(Wall.Spot.Out, Site.Yaw);
                    const double Far = Road(From, Way, Try.More, Try.Most);
                    if (Far >= Try.Most || Clear(I, From, Way, Try.Most) < Far) continue;
                    ++Sees;
                    Off = FMath::Min(Off, Far);
                }
                Order.Street.Add(Sees >= 3 ? FMath::Min(Off, FPalmHouseOrder::Fronts - 100.) : Look * 100.);
                bSees |= Sees >= 3;
            }
        }
        double Off = 1.e9;
        for (const FPalmHouseRoad& R : Roads) Off = FMath::Min(Off, R.Off(World((Shape.Bounds.Min + Shape.Bounds.Max) * .5)));
        Order.bFar = Roads.Num() > 0 && Off > (bSees ? Onward : 7000.);

        // What stands beside it and has its order already.
        TArray<int32> Beside;
        for (int32 K = 0; K < Sites.Num(); ++K) if (K != I && Done[K]) { const FVector D = Sites[K].At - Site.At; if (D.X * D.X + D.Y * D.Y < FMath::Square(6200.)) Beside.Add(K); }

        // A quarter is as long as three or four houses.
        const int32 Quarter = FMath::FloorToInt32((Site.At.Y + 3000.) / 11000.) * 3 + FMath::FloorToInt32(Site.At.X / 9000.) * 5;
        const int32 Main = ((Quarter % 4) + 4) % 4, Next = (Main + 1 + ((Quarter % 3) + 3) % 3) % 4;
        double Best = -1.e9;
        for (int32 Manner = 0; Manner < FPalmHouseOrder::Manners; ++Manner)
            for (int32 Scheme = 0; Scheme < PalmHouseInk::Schemes; ++Scheme)
            {
                double Is = (Manner == Main ? 1.1 : Manner == Next ? .7 : 0.) + Rand.FRand() * .9 - Used[Scheme] * .8 / (1. + double(Count) / PalmHouseInk::Schemes);
                // The tiled ones are warm or white, the old flats are not pink.
                if (Manner == FPalmHouseOrder::Tiled) Is += Scheme == 7 || Scheme == 1 || Scheme == 8 || Scheme == 13 || Scheme == 12 || Scheme == 5 ? .5 : -.7;
                if (Manner == FPalmHouseOrder::Flats) Is += Scheme == 11 || Scheme == 12 || Scheme == 0 || Scheme == 5 || Scheme == 13 || Scheme == 4 ? .5 : -.5;
                if (Manner == FPalmHouseOrder::Deco) Is += Scheme == 3 || Scheme == 2 || Scheme == 6 || Scheme == 9 || Scheme == 10 || Scheme == 0 || Scheme == 4 ? .4 : -.4;
                if (Manner == FPalmHouseOrder::Modern) Is += Scheme == 8 || Scheme == 4 || Scheme == 9 || Scheme == 0 || Scheme == 5 || Scheme == 10 ? .4 : -.4;
                // A tower is seen from everywhere: a pale one, and no farmhouse.
                if (Shape.Bounds.Max.Z > 3000.) Is += (Scheme == 0 || Scheme == 8 || Scheme == 4 || Scheme == 13 ? 1.4 : -1.4) - (Manner == FPalmHouseOrder::Tiled ? 2. : 0.);
                for (const int32 K : Beside)
                {
                    const FVector D = Sites[K].At - Site.At;
                    const double Close = 1.6 - FMath::Sqrt(D.X * D.X + D.Y * D.Y) / 5000.;
                    Is -= Close * (Made[K].Scheme == Scheme ? 4. : FMath::Max(0., 1. - Unlike(Made[K].Scheme, Scheme) / .45) * 3.);
                    if (Made[K].Manner == Manner) Is -= (Sites[K].Shape == Site.Shape ? 2.6 : .8) * Close;
                }
                if (Is > Best) { Best = Is; Order.Manner = Manner; Order.Scheme = Scheme; }
            }

        const double High = Shape.Bounds.Max.Z;
        const int32 Most = High < 1200. ? 2 : High < 1900. ? 1 : 0;
        Best = -1.e9;
        for (int32 Storeys = 0; Storeys <= Most; ++Storeys)
        {
            double Is = Rand.FRand() * 1.5 - Storeys * .1;
            for (const int32 K : Beside) Is += FMath::Min(1., FMath::Abs(High + Storeys * 330. - Shapes[Sites[K].Shape].Bounds.Max.Z - Made[K].Storeys * 330.) / 350.) * .8;
            if (Is > Best) { Best = Is; Order.Storeys = Storeys; }
        }

        // At a crossing: two walls that meet and both look at a street, and the way between them is open, too.
        if (High < 3000.)
            for (int32 W = 0; W < Shape.Walls.Num() && Order.Corner == INDEX_NONE; ++W)
                for (int32 V = 0; V < Shape.Walls.Num() && Order.Corner == INDEX_NONE; ++V)
                {
                    const FPalmHouseWall &A = Shape.Walls[W], &B = Shape.Walls[V];
                    if (V == W || Order.Street[W] > 1600. || Order.Street[V] > 1600. || !A.Rows.Num() || !B.Rows.Num() || FMath::Abs(A.High - B.High) > 60.) continue;
                    // The left end of the one is the right end of the other.
                    const FVector P = A.Spot.Foot, Q = B.Spot.At(B.Wide, 0., 0.);
                    if ((P - Q).Size() > 60.) continue;
                    const FVector Way = (A.Spot.Out + B.Spot.Out).GetSafeNormal();
                    if (Clear(I, World(P + Way * 5.), Turn(Way, Site.Yaw), Look) < 2300.) continue;
                    bool bNear = false;
                    for (const int32 K : Beside) bNear |= Made[K].Corner != INDEX_NONE && (Sites[K].At - Site.At).Size() < 4000.;
                    if (bNear) continue;
                    // Seen from its wider side.
                    Order.Corner = W;
                    Order.bCornerRight = false;
                }
        Done[I] = 1;
        ++Used[Order.Scheme];
        ++Count;
    }
    return Made;
}
