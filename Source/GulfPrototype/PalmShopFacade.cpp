#include "PalmShopShapes.h"

namespace PalmShopShapes
{
using I = EPalmInk;
using P = EPalmPic;
using V = FVector;

namespace
{
// Painted walls, see PalmShopArt::Worn: boards that stand, boards that lie, small tiles, plaster.
enum EWall : int32 { RedBoards, DarkBoards, CoalTiles, VioletTiles, GreenBoards, CreamPlaster, WhiteBoards, NavyBoards, TealBoards, CoralPlaster, Concrete, BrickPlaster };
// How a quarter builds: posts, panels, trimmings, window frames, what posts and panels are made of, what the wall below the window is laid with, and its colours for cloth
// and tin. The first coat of each is what the quarter is known by; with one coat for all of them a street looked like one long shop.
struct FQuarterStyle { I Post, Panel, Trim, Frame; EWall Posts, Panels; int32 Riser; double Tile; I Cloth[4]; int32 Cloths; };
const FQuarterStyle Styles[Quarters][Coats] = {
    {{I::Lacquer, I::Forest, I::Gold, I::Wine, RedBoards, DarkBoards, PalmShopArt::Bricks, 42., {I::Jade, I::Forest, I::Jade, I::Forest}, 2},
     {I::Forest, I::Lacquer, I::Gold, I::Forest, DarkBoards, RedBoards, PalmShopArt::Bricks, 42., {I::Jade, I::Forest, I::Jade, I::Forest}, 2},
     {I::Lacquer, I::Cream, I::Gold, I::Lacquer, RedBoards, CreamPlaster, PalmShopArt::Bamboo, 60., {I::Jade, I::Forest, I::Jade, I::Forest}, 2},
     {I::Teal, I::Lacquer, I::Gold, I::Gold, TealBoards, RedBoards, PalmShopArt::Bricks, 42., {I::Jade, I::Forest, I::Jade, I::Forest}, 2}},
    {{I::Coal, I::Violet, I::Chrome, I::Coal, CoalTiles, VioletTiles, PalmShopArt::Checker, 48., {I::Navy, I::Violet, I::Navy, I::Violet}, 2},
     {I::Lacquer, I::Cream, I::Chrome, I::Wine, RedBoards, CreamPlaster, PalmShopArt::Checker, 48., {I::Navy, I::Violet, I::Navy, I::Violet}, 2},
     {I::Teal, I::Coal, I::Chrome, I::Chrome, TealBoards, CoalTiles, PalmShopArt::Subway, 48., {I::Navy, I::Violet, I::Navy, I::Violet}, 2},
     {I::Coal, I::Coral, I::Gold, I::Coal, CoalTiles, CoralPlaster, PalmShopArt::Terrazzo, 60., {I::Navy, I::Violet, I::Navy, I::Violet}, 2}},
    {{I::Forest, I::Cream, I::Brass, I::Forest, GreenBoards, CreamPlaster, PalmShopArt::Planks, 60., {I::Cream, I::Forest, I::Cream, I::Forest}, 2},
     {I::Lacquer, I::Cream, I::Brass, I::Wine, RedBoards, CreamPlaster, PalmShopArt::Bricks, 42., {I::Cream, I::Lacquer, I::Cream, I::Lacquer}, 2},
     {I::Teal, I::White, I::Brass, I::White, TealBoards, WhiteBoards, PalmShopArt::Subway, 48., {I::White, I::Teal, I::White, I::Teal}, 2},
     {I::Cream, I::Coral, I::Brass, I::Cream, CreamPlaster, CoralPlaster, PalmShopArt::Terrazzo, 60., {I::Amber, I::Cream, I::Amber, I::Cream}, 2}},
    {{I::White, I::Navy, I::Brass, I::White, WhiteBoards, NavyBoards, PalmShopArt::Subway, 48., {I::White, I::Blue, I::White, I::Blue}, 2},
     {I::Navy, I::White, I::Brass, I::Navy, NavyBoards, WhiteBoards, PalmShopArt::Planks, 60., {I::White, I::Red, I::White, I::Red}, 2},
     {I::White, I::Teal, I::Brass, I::White, WhiteBoards, TealBoards, PalmShopArt::Subway, 48., {I::White, I::Teal, I::White, I::Teal}, 2},
     {I::Slate, I::White, I::Brass, I::Lacquer, Concrete, WhiteBoards, PalmShopArt::Bricks, 42., {I::Cream, I::Navy, I::Cream, I::Navy}, 2}},
    {{I::Teal, I::Coral, I::Yellow, I::Aqua, TealBoards, CoralPlaster, PalmShopArt::Terrazzo, 60., {I::Coral, I::Yellow, I::Aqua, I::White}, 4},
     {I::Coral, I::Cream, I::Teal, I::White, CoralPlaster, CreamPlaster, PalmShopArt::Planks, 60., {I::Coral, I::White, I::Coral, I::White}, 2},
     {I::White, I::Teal, I::Yellow, I::Coral, WhiteBoards, TealBoards, PalmShopArt::Terrazzo, 60., {I::Aqua, I::White, I::Aqua, I::White}, 2},
     {I::Cream, I::Navy, I::Yellow, I::White, CreamPlaster, NavyBoards, PalmShopArt::Subway, 48., {I::Yellow, I::White, I::Yellow, I::White}, 2}},
    {{I::Slate, I::Brick, I::Steel, I::Coal, Concrete, BrickPlaster, PalmShopArt::Bricks, 42., {I::Steel, I::Ash, I::Steel, I::Slate}, 4},
     {I::Coal, I::Slate, I::Steel, I::Coal, CoalTiles, Concrete, PalmShopArt::Checker, 48., {I::Steel, I::Ash, I::Steel, I::Slate}, 4},
     {I::Brick, I::Slate, I::Steel, I::Wine, BrickPlaster, Concrete, PalmShopArt::Bricks, 42., {I::Steel, I::Ash, I::Steel, I::Slate}, 4},
     {I::Forest, I::Brick, I::Steel, I::Forest, DarkBoards, BrickPlaster, PalmShopArt::Planks, 60., {I::Steel, I::Ash, I::Steel, I::Slate}, 4}}};

double Way(const FShop& Shop) { return Shop.bDoorLeft ? 1. : -1.; }

// Cloth over the pavement, in stripes, on two iron arms. Drop: how far it hangs down in front, with a round or a straight edge.
void Awn(FPalmModel& M, const FQuarterStyle& S, double Stripe, double Back, double High, double Front, double Low, double Drop, bool bRound)
{
    const int32 Of = FMath::RoundToInt32(604. / Stripe);
    const double Wide = 604. / Of;
    for (int32 K = 0; K < Of; ++K)
    {
        const double R0 = -302. + K * Wide, R1 = R0 + Wide;
        const I Ink = S.Cloth[K % S.Cloths];
        // It sags a little between its bars.
        const double Mo = (Back + Front) * .5, Mu = (High + Low) * .5 - 3.;
        M.Quad(V(R0, High, Back), V(R1, High, Back), V(R1, Mu, Mo), V(R0, Mu, Mo), Ink, .97f);
        M.Quad(V(R0, Mu, Mo), V(R1, Mu, Mo), V(R1, Low, Front), V(R0, Low, Front), Ink, .97f);
        if (!bRound) { M.Quad(V(R0, Low, Front), V(R1, Low, Front), V(R1, Low - Drop, Front + 1.), V(R0, Low - Drop, Front + 1.), Ink, .9f); continue; }
        const double Rm = (R0 + R1) * .5, Straight = Low - Drop * .45;
        M.Quad(V(R0, Low, Front), V(R1, Low, Front), V(R1, Straight, Front + .6), V(R0, Straight, Front + .6), Ink, .92f);
        for (int32 N = 0; N < 4; ++N)
        {
            const double A = UE_DOUBLE_PI * N / 4., B = UE_DOUBLE_PI * (N + 1) / 4.;
            const auto At = [&](double Turn) { return V(Rm - FMath::Cos(Turn) * Wide * .5, Straight - FMath::Sin(Turn) * Drop * .55, Front + 1.); };
            M.Tri(V(Rm, Straight, Front + .8), At(B), At(A), Ink, .9f);
        }
    }
    for (const double R : {-302., 302.})
    {
        M.Tri(V(R, High, Back), V(R, Low, Front), V(R, Low - 2., Back), S.Cloth[1 % S.Cloths], .8f);
        M.Pipe(V(R * .985, Low - 22., 90.), V(R * .985, Low - 2., Front - 2.), 1.3, I::Slate, 1.f, 4);
    }
    M.Pipe(V(-302., Low - .8, Front - .8), V(302., Low - .8, Front - .8), 1.2, I::Slate, 1.f, 4);
}

// One tongue of a hem: cloth on both sides, a cord sewn along its edge, and its foot swings out a little.
void Tongue(FPalmModel& M, double R0, double R1, double Up, double Out, double Drop, bool bRound, I Ink, I Cord, float Light)
{
    constexpr int32 Of = 6;
    const double Wide = R1 - R0, Straight = Drop * (bRound ? .4 : 1.);
    TArray<V, TInlineAllocator<Of + 1>> Edge;
    for (int32 N = 0; N <= Of; ++N)
    {
        const double A = UE_DOUBLE_PI * N / Of, Down = bRound ? Straight + FMath::Sin(A) * (Drop - Straight) : Straight;
        Edge.Emplace(bRound ? (R0 + R1) * .5 - FMath::Cos(A) * Wide * .5 : R0 + Wide * N / Of, Up - Down, Out + Down * .07);
    }
    for (int32 N = 0; N < Of; ++N)
    {
        const V A(Edge[N].X, Up, Out), B(Edge[N + 1].X, Up, Out), In(0., 0., -.9);
        M.Quad(A, B, Edge[N + 1], Edge[N], Ink, Light);
        M.Quad(B + In, A + In, Edge[N] + In, Edge[N + 1] + In, Ink, Light * .7f);
        M.Pipe(Edge[N], Edge[N + 1], .75, Cord, 1.f, 3);
    }
}

// The same awning as it is sewn and hung: it has an underside, hangs through between its rafters, is bleached here and there, and one sees the iron that carries it.
void Sewn(FPalmModel& M, const FQuarterStyle& S, double Stripe, double Back, double High, double Front, double Low, int32 Seed)
{
    constexpr int32 Steps = 5;
    constexpr double Bay = 151.;
    const int32 Of = FMath::RoundToInt32(604. / Stripe);
    const double Wide = 604. / Of;
    FRandomStream Dice(Seed * 13 + 7);
    const auto On = [&](double R, double T, double Under)
    {
        const double Belly = FMath::Abs(FMath::Sin(UE_DOUBLE_PI * (R + 302.) / Bay));
        return V(R, FMath::Lerp(High, Low, T) - FMath::Sin(UE_DOUBLE_PI * T) * (1.5 + 5. * Belly) - Under, FMath::Lerp(Back, Front, T));
    };
    for (int32 K = 0; K < Of; ++K)
    {
        const double R0 = -302. + K * Wide, R1 = R0 + Wide;
        const I Ink = S.Cloth[K % S.Cloths];
        const float Worn = Dice.FRandRange(.90f, 1.02f);
        for (int32 N = 0; N < Steps; ++N)
        {
            const double T0 = double(N) / Steps, T1 = double(N + 1) / Steps;
            // Rain leaves its dirt where the cloth is lowest.
            const float Light = Worn * (1.f - .10f * float(T1 * T1));
            M.Quad(On(R0, T0, 0.), On(R1, T0, 0.), On(R1, T1, 0.), On(R0, T1, 0.), Ink, Light);
            M.Quad(On(R1, T0, 1.1), On(R0, T0, 1.1), On(R0, T1, 1.1), On(R1, T1, 1.1), Ink, Light * .74f);
        }
    }
    // The box it is rolled up in, the rafters, and the arms that push it out, each with its joint.
    M.Box(V(0., High + 2.5, Back + 3.), V(305., 5., 6.), I::Slate);
    M.Pipe(V(-303., Low - 2.4, Front - 2.), V(303., Low - 2.4, Front - 2.), 1.7, I::Slate, 1.f, 6);
    for (int32 K = 0; K <= 4; ++K)
    {
        const double R = FMath::Clamp(-302. + K * Bay, -300., 300.);
        M.Pipe(V(R, High - 3.4, Back + 2.), V(R, Low - 3., Front - 2.), 1.2, I::Slate, .95f, 5);
        if (K != 0 && K != 4) continue;
        M.Tri(V(R, High, Back), V(R, Low, Front), V(R, Low - 2., Back), S.Cloth[1 % S.Cloths], .84f);
        M.Tri(V(R, Low, Front), V(R, High, Back), V(R, Low - 2., Back), S.Cloth[1 % S.Cloths], .64f);
        const V Joint(R * .985, Low - 15., (90. + Front) * .5 + 6.);
        M.Pipe(V(R * .985, Low - 42., 90.), Joint, 1.6, I::Slate, 1.f, 6);
        M.Pipe(Joint, V(R * .985, Low - 3., Front - 3.), 1.4, I::Slate, 1.f, 6);
        M.Blob(Joint, V(2.6, 2.6, 2.6), 6, 4, I::Steel);
        M.Box(V(R * .985, Low - 42., 91.), V(3., 7., 1.4), I::Slate);
    }
}

void Eaves(FPalmModel& M)
{
    // Glazed tiles over the pavement; the corners turn up, and lanterns hang from the edge.
    constexpr int32 Of = 24;
    const auto Lift = [](double R) { return 30. * FMath::Pow(FMath::Abs(R) / 312., 5.); };
    const double Outs[] = {8., 66., 124., 176.}, Ups[] = {386., 352., 328., 318.};
    for (int32 K = 0; K < Of; ++K)
    {
        const double R0 = -312. + K * 26., R1 = R0 + 26.;
        for (int32 N = 0; N < 3; ++N)
        {
            const double L0 = N / 3., L1 = (N + 1) / 3.;
            M.Quad(V(R0, Ups[N] + Lift(R0) * L0, Outs[N]), V(R1, Ups[N] + Lift(R1) * L0, Outs[N]), V(R1, Ups[N + 1] + Lift(R1) * L1, Outs[N + 1]), V(R0, Ups[N + 1] + Lift(R0) * L1, Outs[N + 1]), K & 1 ? I::Jade : I::Forest, 1.f);
            M.Pipe(V(R0, Ups[N] + Lift(R0) * L0 + 1.5, Outs[N]), V(R0, Ups[N + 1] + Lift(R0) * L1 + 1.5, Outs[N + 1]), 2.4, I::Jade, 1.1f, 4);
        }
        M.Quad(V(R0, 318. + Lift(R0), 177.), V(R1, 318. + Lift(R1), 177.), V(R1, 305. + Lift(R1), 175.), V(R0, 305. + Lift(R0), 175.), I::Lacquer, 1.f);
        M.Quad(V(R0, 319. + Lift(R0), 178.), V(R1, 319. + Lift(R1), 178.), V(R1, 315.5 + Lift(R1), 178.), V(R0, 315.5 + Lift(R0), 178.), I::Gold, 1.1f);
        M.Quad(V(R0, 305. + Lift(R0), 175.), V(R1, 305. + Lift(R1), 175.), V(R1, 306., 92.), V(R0, 306., 92.), I::Wine, .8f);
    }
    M.Box(V(0., 389., 9.), V(312., 5., 8.), I::Gold);
    for (const double R : {-286., 286.}) M.Pipe(V(R, 262., 90.), V(R, 306., 160.), 3., I::Lacquer, 1.f, 4);
    for (int32 K = 0; K < 6; ++K)
    {
        const V Foot(-255. + K * 102., 262., 164.);
        M.Lathe(Foot, {{5.f, 0.f}, {12.f, 5.f}, {15.f, 13.f}, {12.f, 21.f}, {5.f, 26.f}}, 9, K % 3 == 1 ? I::Amber : I::Red, 1.f, 0.f, FPalmModel::Lamp);
        M.Lathe(Foot + V(0., -2., 0.), {{5.5f, 0.f}, {5.5f, 2.5f}}, 6, I::Gold); M.Lathe(Foot + V(0., 26., 0.), {{5.5f, 0.f}, {5.5f, 2.5f}, {0.f, 2.5f}}, 6, I::Gold);
        M.Pipe(Foot + V(0., -13., 0.), Foot + V(0., -2., 0.), .8, I::Gold, 1.f, 3); M.Pipe(Foot + V(0., 28., 0.), Foot + V(0., 43., 0.), .5, I::Coal, 1.f, 3);
    }
}

void Marquee(FPalmModel& M, const FShop& Shop)
{
    M.Box(V(0., 330., 97.), V(308., 15., 89.), I::Coal);
    const I Line = Shop.Seed & 1 ? I::Magenta : I::Cyan, Other = Shop.Seed & 1 ? I::Cyan : I::Magenta;
    for (const double U : {344., 316.}) M.Box(V(0., U, 187.), V(307., 1.4, 1.4), U > 330. ? Line : Other, 1.f, FPalmModel::Lamp);
    M.Quad(V(-306., 342., 186.6), V(306., 342., 186.6), V(306., 318., 186.6), V(-306., 318., 186.6), Shop.Seed & 1 ? I::Navy : I::Purple, 1.1f);
    for (int32 K = 0; K < 26; ++K) M.Blob(V(-296. + K * 23.7, 330., 187.6), V(3.6, 3.6, 3.), 6, 3, I::Warm, 1.f, 0.f, FPalmModel::Lamp);
    for (const double R : {-308.6, 308.6}) for (int32 K = 0; K < 6; ++K) M.Blob(V(R, 330., 172. - K * 23.), V(3., 3.6, 3.6), 5, 3, I::Warm, 1.f, 0.f, FPalmModel::Lamp);
    M.Quad(V(-304., 314.6, 184.), V(304., 314.6, 184.), V(304., 314.6, 92.), V(-304., 314.6, 92.), I::Bone, .9f);
    for (int32 K = 0; K < 12; ++K) M.Lathe(V(-270. + (K % 6) * 108., 311.6, K < 6 ? 116. : 158.), {{0.f, 0.f}, {6.f, .5f}, {7.f, 2.6f}}, 8, I::Warm, 1.f, 0.f, FPalmModel::Lamp);
}

void Barrel(FPalmModel& M, const FQuarterStyle& S, bool bFine)
{
    constexpr int32 Of = 16, Bend = 5;
    const double Wide = 604. / Of;
    const auto At = [](double R, int32 N) { const double A = UE_DOUBLE_PI * .5 * N / Bend; return V(R, 306. + FMath::Cos(A) * 80., 10. + FMath::Sin(A) * 166.); };
    for (int32 K = 0; K < Of; ++K)
    {
        const double R0 = -302. + K * Wide;
        for (int32 N = 0; N < Bend; ++N) M.Quad(At(R0, N), At(R0 + Wide, N), At(R0 + Wide, N + 1), At(R0, N + 1), S.Cloth[K % S.Cloths], 1.f - N * .02f);
        if (!bFine) { M.Quad(V(R0, 306., 176.), V(R0 + Wide, 306., 176.), V(R0 + Wide, 292., 177.), V(R0, 292., 177.), S.Cloth[(K + 1) % S.Cloths], .95f); continue; }
        for (int32 N = 0; N < Bend; ++N) M.Quad(At(R0 + Wide, N) - V(0., 1.1, .6), At(R0, N) - V(0., 1.1, .6), At(R0, N + 1) - V(0., 1.1, .6), At(R0 + Wide, N + 1) - V(0., 1.1, .6), S.Cloth[K % S.Cloths], .74f);
    }
    if (bFine)
        for (const double R : {-299., -150., 0., 150., 299.})
            for (int32 N = 0; N < Bend; ++N) M.Pipe(At(R, N) - V(0., 2.6, 1.6), At(R, N + 1) - V(0., 2.6, 1.6), 1.3, I::White, .92f, 5);
    for (const double R : {-302., 302.}) for (int32 N = 0; N < Bend; ++N) M.Tri(V(R, 306., 10.), At(R, N), At(R, N + 1), S.Cloth[1], .85f);
    for (const double R : {-298., 0., 298.}) M.Pipe(V(R, 294., 90.), V(R, 304., 175.), 1.3, I::White, 1.f, 4);
}

void Tin(FPalmModel& M, const FShop& Shop)
{
    // Corrugated iron, rusty where the rain runs, and one tube under its edge.
    constexpr int32 Of = 44;
    const double Wide = 608. / Of;
    FRandomStream Dice(Shop.Seed * 7 + 3);
    for (int32 K = 0; K < Of; ++K)
    {
        const double R0 = -304. + K * Wide, R1 = R0 + Wide, A = K & 1 ? 0. : 3.4, B = 3.4 - A;
        const bool bRust = Dice.FRand() < .22f;
        const float Dull = Dice.FRandRange(.72f, 1.05f);
        M.Quad(V(R0, 366. + A, 6.), V(R1, 366. + B, 6.), V(R1, 334. + B, 96.), V(R0, 334. + A, 96.), I::Ash, Dull);
        M.Quad(V(R0, 334. + A, 96.), V(R1, 334. + B, 96.), V(R1, 308. + B, 180.), V(R0, 308. + A, 180.), bRust ? I::Terra : I::Ash, bRust ? Dull * .6f : Dull);
    }
    for (const double R : {-290., 0., 290.}) M.Pipe(V(R, 268., 90.), V(R, 306., 168.), 2., I::Slate, 1.f, 4);
    M.Box(V(0., 305., 172.), V(303., 3., 2.4), I::Slate);
    M.Box(V(0., 299.6, 174.), V(290., 1.6, 1.6), Shop.Seed % 3 == 0 ? I::Cyan : Shop.Seed % 3 == 1 ? I::Magenta : I::Amber, 1.f, FPalmModel::Lamp);
}

// ---- what is put out on the pavement. Each stands with its back to the shop on the given spot and looks at the street.

void Crate(FPalmModel& M, const V& Foot, const V& Size, I Ink)
{
    const V Middle = Foot + V(0., Size.Y * .5, 0.);
    for (int32 K = 0; K < 3; ++K)
    {
        const double U = Foot.Y + Size.Y * (.17 + K * .33);
        M.Box(V(Middle.X, U, Middle.Z + Size.Z * .5), V(Size.X * .5, Size.Y * .13, .9), Ink, 1.f - .08f * K);
        M.Box(V(Middle.X, U, Middle.Z - Size.Z * .5), V(Size.X * .5, Size.Y * .13, .9), Ink, .85f);
        for (const double E : {-.5, .5}) M.Box(V(Middle.X + E * Size.X, U, Middle.Z), V(.9, Size.Y * .13, Size.Z * .5), Ink, .92f);
    }
    M.Quad(V(Middle.X - Size.X * .5, Foot.Y + 2., Middle.Z - Size.Z * .5), V(Middle.X + Size.X * .5, Foot.Y + 2., Middle.Z - Size.Z * .5), V(Middle.X + Size.X * .5, Foot.Y + 2., Middle.Z + Size.Z * .5), V(Middle.X - Size.X * .5, Foot.Y + 2., Middle.Z + Size.Z * .5), Ink, .5f);
}

void Fruit(FPalmModel& M, const V& Foot, int32 Seed)
{
    // Two steps of crates, each full of one kind.
    const I Kind[] = {I::Orange, I::Red, I::Lime, I::Yellow, I::Leaf, I::Wine, I::Amber};
    FRandomStream Dice(Seed + 9);
    M.Box(Foot + V(0., 17., -4.), V(62., 17., 22.), I::Walnut, .8f);
    for (int32 K = 0; K < 4; ++K)
    {
        const V On = Foot + V(-30. + (K & 1) * 60., K < 2 ? 34. : 14., K < 2 ? -8. : 22.);
        Crate(M, On, V(54., 17., 26.), I::Wood);
        for (int32 N = 0; N < 12; ++N) M.Blob(On + V(-20. + (N % 4) * 13. + Dice.FRandRange(-1.5f, 1.5f), 17. + Dice.FRandRange(-1.f, 3.f), -8.5 + (N / 4) * 8.5), V(6.2, 5.4, 5.6), 5, 3, Kind[(Seed + K * 2) % 7], Dice.FRandRange(.85f, 1.1f));
        M.Picture(On + V(0., 28., -13.), 13., 6.4, P::Door, 3 + (Seed + K) % 3, FPalmModel::Cut);
    }
}

void Pots(FPalmModel& M, const V& Foot, int32 Seed, int32 Of)
{
    const I Tin[] = {I::Steel, I::Terra, I::White, I::Aqua, I::Yellow};
    for (int32 K = 0; K < Of; ++K)
    {
        const double High = 27. + (K * 5 + Seed) % 3 * 4.;
        const V At = Foot + V((K - (Of - 1) * .5) * 31., K & 1 ? 0. : 16., K & 1 ? 12. : -10.);
        if (!(K & 1)) M.Box(At + V(0., -8., 0.), V(15., 8., 13.), I::Wood);
        M.Lathe(At, {{float(High * .3), 0.f}, {float(High * .44), float(High)}, {float(High * .4), float(High)}, {0.f, float(High * .85)}}, 9, Tin[(K + Seed) % 5]);
        for (int32 N = 0; N < 3; ++N) M.Picture(At + V(0., High * 1.45, (N - 1) * 5.), High * .92, High * .92, P::Flower, (K * 3 + Seed) % 7, FPalmModel::Cut, (N - 1) * -8., (N - 1) * 55.);
    }
}

void Easel(FPalmModel& M, const V& Foot, int32 Which, double Turn)
{
    M.Picture(Foot + V(0., 47., 7.), 30., 45., P::Board, Which, FPalmModel::Cut, 14., Turn);
    M.Picture(Foot + V(0., 47., -9.), 30., 45., P::Board, Which + 1, FPalmModel::Cut, -14., Turn);
    for (const double R : {-27., 27.}) M.Pipe(Foot + V(R, 0., 14.), Foot + V(R, 91., -.5), 1.4, I::Wood, 1.f, 4);
}

void Newsbox(FPalmModel& M, const V& Foot, I Ink)
{
    M.Lathe(Foot, {{15.f, 0.f}, {13.f, 3.f}, {3.f, 5.f}, {3.f, 42.f}}, 8, I::Slate);
    M.Box(Foot + V(0., 71., 0.), V(22., 29., 19.), Ink);
    M.Quad(Foot + V(-22., 108., -19.), Foot + V(22., 108., -19.), Foot + V(22., 100., 19.), Foot + V(-22., 100., 19.), Ink, 1.1f);
    M.Picture(Foot + V(0., 79., 19.6), 17., 16., P::Paper, 0, FPalmModel::Solid, 0., 0., 0.f, 1.f, 0.f, .7f);
    M.Box(Foot + V(0., 56., 20.), V(15., 5., 1.), I::Chrome);
}

void Cooler(FPalmModel& M, const V& Foot, I Ink)
{
    M.Box(Foot + V(0., 44., 0.), V(58., 42., 24.), Ink);
    M.Box(Foot + V(0., 88., 0.), V(60., 3.5, 26.), I::Chrome, 1.05f);
    M.Picture(Foot + V(0., 52., 24.8), 50., 19., P::Pane, 4);
    M.Box(Foot + V(0., 12., 24.6), V(56., 1.5, .8), I::Red);
}

void Bike(FPalmModel& M, const V& Foot, I Ink)
{
    // It leans at the shop.
    const auto At = [&](double R, double U) { return Foot + V(R, U, 6. - U * .16); };
    for (const double R : {-50., 50.})
    {
        for (int32 K = 0; K < 14; ++K) { const double A = UE_DOUBLE_TWO_PI * K / 14., B = UE_DOUBLE_TWO_PI * (K + 1) / 14.; M.Pipe(At(R + FMath::Cos(A) * 31., 33. + FMath::Sin(A) * 31.), At(R + FMath::Cos(B) * 31., 33. + FMath::Sin(B) * 31.), 1.8, I::Coal, 1.f, 4); }
        for (int32 K = 0; K < 6; ++K) { const double A = UE_DOUBLE_PI * K / 6.; M.Pipe(At(R + FMath::Cos(A) * 30., 33. + FMath::Sin(A) * 30.), At(R - FMath::Cos(A) * 30., 33. - FMath::Sin(A) * 30.), .28, I::Chrome, 1.f, 3); }
        M.Pipe(At(R - 26., 55.), At(R + 26., 57.), 2., I::Chrome, 1.f, 4);
    }
    const V Tubes[][2] = {{At(-50., 33.), At(-6., 30.)}, {At(-6., 30.), At(-17., 78.)}, {At(-50., 33.), At(-17., 74.)}, {At(-6., 30.), At(36., 72.)}, {At(-16., 72.), At(34., 80.)}, {At(33., 86.), At(50., 33.)}};
    for (const auto& Tube : Tubes) M.Pipe(Tube[0], Tube[1], 1.7, Ink, 1.f, 5);
    M.Box(At(-18., 81.), V(12., 2.6, 5.), I::Coal);
    M.Pipe(At(33., 86.), At(30., 97.), 1.3, I::Chrome, 1.f, 4); M.Pipe(At(30., 97.) + V(0., 0., -20.), At(30., 97.) + V(0., 0., 20.), 1.3, I::Chrome, 1.f, 4);
    for (const double E : {-20., 20.}) M.Pipe(At(30., 97.) + V(0., 0., E), At(18., 95.) + V(0., 0., E), 1.7, I::Coal, 1.f, 4);
    M.Lathe(At(-6., 24.), {{7.f, 0.f}, {7.f, 1.f}}, 8, I::Chrome);
}

void Terrace(FPalmModel& M, const V& Foot, I Ink, int32 Seed)
{
    M.Lathe(Foot, {{17.f, 0.f}, {15.f, 2.f}, {2.5f, 4.f}, {2.5f, 70.f}, {27.f, 71.f}, {28.f, 73.f}, {0.f, 73.5f}}, 14, I::White);
    M.Lathe(Foot + V(7., 73.5, 4.), {{5.f, 0.f}, {5.5f, .8f}, {2.6f, 1.f}, {3.6f, 6.f}}, 8, I::Cream); M.Lathe(Foot + V(-8., 73.5, -5.), {{2.5f, 0.f}, {3.4f, 11.f}}, 7, I::Red);
    for (const double Side : {-1., 1.})
    {
        const V Seat = Foot + V(Side * 52., 0., 2.);
        for (const double A : {-14., 14.}) for (const double B : {-14., 14.}) M.Pipe(Seat + V(A * 1.1, 0., B * 1.1), Seat + V(A, 45., B), 1.1, I::Chrome, 1.f, 4);
        M.Box(Seat + V(0., 46., 0.), V(18., 1.6, 18.), Ink);
        M.Quad(Seat + V(Side * 19., 84., -16.), Seat + V(Side * 19., 84., 16.), Seat + V(Side * 16., 58., 17.), Seat + V(Side * 16., 58., -17.), Ink);
        for (const double B : {-15., 15.}) M.Pipe(Seat + V(Side * 16., 46., B), Seat + V(Side * 19., 85., B), 1., I::Chrome, 1.f, 4);
    }
}

void Bags(FPalmModel& M, const V& Foot, int32 Seed)
{
    FRandomStream Dice(Seed * 3 + 1);
    for (int32 K = 0; K < 4; ++K)
    {
        const double Big = Dice.FRandRange(19.f, 26.f);
        const V Middle = Foot + V(-34. + K * 24., Big * .72 + (K == 1 ? 24. : 0.), Dice.FRandRange(-9.f, 9.f) - (K == 1 ? 6. : 0.));
        M.Blob(Middle, V(Big, Big * .8, Big * .85), 8, 5, I::Coal, Dice.FRandRange(.8f, 1.3f), .3f);
        M.Lathe(Middle + V(2., Big * .7, 0.), {{4.f, 0.f}, {2.f, 5.f}, {6.f, 11.f}}, 5, I::Coal, 1.1f);
    }
    M.Box(Foot + V(54., 14., -2.), V(21., 14., 15.), I::Tan, .8f); M.Quad(Foot + V(33., 28., -17.), Foot + V(75., 28., -17.), Foot + V(79., 36., -34.), Foot + V(37., 36., -34.), I::Tan, .7f);
    M.Picture(Foot + V(54., 14., 13.4), 12., 8., P::Label, Seed, FPalmModel::Solid);
}

void Tub(FPalmModel& M, const V& Foot, I Ink, int32 Seed)
{
    // A small palm in a tub: fronds bent over, in two pieces each.
    M.Lathe(Foot, {{16.f, 0.f}, {21.f, 34.f}, {23.f, 37.f}, {20.f, 38.f}, {0.f, 35.f}}, 10, Ink);
    M.Pipe(Foot + V(0., 34., 0.), Foot + V(2., 84., 0.), 4., I::Brown, 1.f, 6);
    for (int32 K = 0; K < 11; ++K)
    {
        const double A = K * .571 + Seed, C = FMath::Cos(A), S = FMath::Sin(A), Long = 31. + K * 7 % 9;
        const V From = Foot + V(2., 84., 0.), Mid = From + V(C * Long * .62, 24. - K % 3 * 4., S * Long * .55), Tip = From + V(C * Long * 1.25, 2. - K % 4 * 5., S * Long);
        const V Aside(-S * 6.5, 0., C * 6.5);
        M.Quad(From, From + Aside * .2, Mid + Aside, Mid - Aside, K & 1 ? I::Leaf : I::Green, .9f);
        M.Quad(Mid - Aside, Mid + Aside, Tip + Aside * .1, Tip - Aside * .1, K & 1 ? I::Leaf : I::Green, 1.f);
    }
}

void Spare(FPalmModel& M, const V& Foot, int32 Quarter, int32 Seed)
{
    switch (Quarter)
    {
    case Lanterns: if (Seed & 1) { Tub(M, Foot, I::Lacquer, Seed); break; } for (int32 K = 0; K < 3; ++K) Crate(M, Foot + V(K == 2 ? 2. : -24. + K * 50., K == 2 ? 27. : 0., 0.), V(46., 26., 32.), K == 1 ? I::Red : I::Wood); break;
    case Marquees: Newsbox(M, Foot + V(-24., 0., 0.), Seed & 1 ? I::Magenta : I::Yellow); Newsbox(M, Foot + V(24., 0., 0.), I::Blue); break;
    case Gardens: Tub(M, Foot, I::Terra, Seed); break;
    case Harbour:
        Crate(M, Foot + V(-20., 0., 0.), V(52., 27., 34.), I::Ash);
        for (int32 K = 0; K < 3; ++K) M.Lathe(Foot + V(38., K * 5., 0.), {{17.f, 0.f}, {19.f, 2.5f}, {17.f, 5.f}, {10.f, 5.f}, {10.f, 0.f}}, 12, I::Sand);
        for (int32 K = 0; K < 3; ++K) M.Blob(Foot + V(-34. + K * 14., 31., K * 4. - 4.), V(8.5, 8.5, 8.5), 8, 5, K & 1 ? I::White : I::Orange);
        break;
    case Surf:
        // Boards against the wall.
        for (int32 K = 0; K < 2; ++K)
        {
            const V Middle = Foot + V(-16. + K * 30., 104. - K * 6., -9.);
            const I Ink = (Seed + K) % 3 == 0 ? I::Yellow : (Seed + K) % 3 == 1 ? I::Aqua : I::Coral;
            constexpr int32 Of = 9;
            for (int32 N = 0; N < Of; ++N)
            {
                const auto Wide = [](double T) { return 24. * FMath::Pow(FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(.04 + T * .92, 0., 1.)), .55); };
                const double T0 = double(N) / Of, T1 = double(N + 1) / Of, U0 = 98. - T0 * 196., U1 = 98. - T1 * 196., O0 = -U0 * .1, O1 = -U1 * .1;
                M.Quad(Middle + V(-Wide(T0), U0, O0), Middle + V(Wide(T0), U0, O0), Middle + V(Wide(T1), U1, O1), Middle + V(-Wide(T1), U1, O1), Ink, 1.05f);
                M.Quad(Middle + V(-2., U0, O0 + .8), Middle + V(2., U0, O0 + .8), Middle + V(2., U1, O1 + .8), Middle + V(-2., U1, O1 + .8), I::White, 1.f);
            }
        }
        break;
    default: Bags(M, Foot, Seed); break;
    }
}
}

void Front(FPalmModel& Into, const FShop& Shop)
{
    FPalmModel& M = Into;
    M.bInside = false;
    const int32 Quarter = (Shop.Quarter % Quarters + Quarters) % Quarters;
    const FQuarterStyle& S = Styles[Quarter][Shop.bFine ? CoatOf(Shop.Seed) : 0];
    const double Side = Way(Shop), Door = -Side * 200., Floor = Deck(Shop.Trade), From = FMath::Min(-Side * 92., Side * 286.), To = FMath::Max(-Side * 92., Side * 286.), Mid = (From + To) * .5, Wide = (To - From) * .5;
    // Posts at both ends and beside the door, the beam above, and a lid on it.
    const int32 Posts = S.Posts, Panels = S.Panels;
    for (const double R : {-293., 293.}) { M.Clad(V(R, 143., 44.), V(7., 143., 44.), P::Worn, Posts, 100.); M.Box(V(R, 9., 46.), V(8.6, 9., 45.), S.Trim, .8f); M.Box(V(R, 281., 46.), V(8.6, 5., 45.), S.Trim); M.Box(V(R, 150., 88.6), V(3.4, 118., .8), S.Trim, .8f); }
    M.Clad(V(-Side * 97., 143., 44.), V(5., 143., 43.), P::Worn, Posts, 100.);
    M.Clad(V(0., 297., 45.), V(300., 11., 46.), P::Worn, Panels, 100.); M.Quad(V(-300., 286., 91.), V(300., 286., 91.), V(300., 286., 0.), V(-300., 286., 0.), S.Panel, .7f);
    for (const double U : {288., 305.}) M.Box(V(0., U, 91.6), V(300., 1.6, 1.2), S.Trim);
    M.Box(V(0., 310., 46.), V(302., 2.4, 48.), S.Post, .8f);
    // Below the window.
    M.Tiles(From, 8., To, Floor - 1., 85., S.Riser, S.Tile);
    M.Box(V(Mid, 4., 43.), V(Wide, 4., 45.), S.Post, .8f);
    M.Box(V(Mid, Floor + 2., 85.), V(Wide, 3., 7.), S.Frame);
    M.Box(V(Mid, 283., 82.), V(Wide, 3., 4.), S.Frame);
    if (Shop.bShut)
    {
        // Iron shutters, and what somebody sprayed on them.
        const auto Slats = [&](double R0, double R1, double Low, double Out)
        {
            for (double U = 286.; U > Low + 1.; U -= 11.) { M.Quad(V(R0, U, Out), V(R1, U, Out), V(R1, U - 8., Out + 2.6), V(R0, U - 8., Out + 2.6), I::Ash, .95f); M.Quad(V(R0, U - 8., Out + 2.6), V(R1, U - 8., Out + 2.6), V(R1, U - 11., Out), V(R0, U - 11., Out), I::Ash, .55f); }
        };
        Slats(From, To, Floor + 5., 78.);
        M.Picture(V(Mid, (Floor + 286.) * .5, 81.6), 132., 66., P::Tag, Shop.Seed);
    }
    else
    {
        for (const double R : {-1., 1.}) M.Box(V(Mid + R * Wide * .36, (Floor + 283.) * .5, 81.), V(1.7, (283. - Floor) * .5, 2.6), S.Frame);
        M.Picture(V(Mid - Side * Wide * .1, Floor + 32., 80.4), 58., 21.7, P::Pane, Shop.Trade);
    }
    // The door stands back from the pavement.
    const double Step = 46.;
    for (const double E : {-1., 1.})
    {
        M.Clad(V(Door + E * 74., 143., Step), V(19., 143., 3.), P::Worn, Panels, 100.);
        M.Box(V(Door + E * 74., 120., Step + 3.6), V(12., 62., .8), S.Frame);
        M.Box(V(Door + E * 50., 108., Step), V(5., 108., 3.4), S.Frame);
    }
    M.Box(V(Door, 220., Step), V(55., 4.5, 3.6), S.Frame);
    M.Clad(V(Door, 19., Step), V(45., 19., 2.6), P::Worn, Panels, 100.);
    M.Box(V(Door, 38., Step + 1.), V(46., 2., 2.6), S.Frame); M.Box(V(Door, 211., Step), V(46., 5., 2.6), S.Frame);
    M.Box(V(Door, 104., Step + 5.), V(43., 1.7, 1.7), S.Trim);
    M.Quad(V(Door - 48., 1.4, 54.), V(Door + 48., 1.4, 54.), V(Door + 48., 1.4, 88.), V(Door - 48., 1.4, 88.), I::Coal, 1.1f);
    M.Picture(V(Door + Side * 30., 190., Step + 3.), 12., 6., P::Door, Shop.bShut ? 1 : 2, FPalmModel::Solid);
    M.Lathe(V(Door, 281., 68.), {{0.f, 0.f}, {9.f, .6f}, {10.f, 4.f}}, 9, I::Warm, 1.f, 0.f, FPalmModel::Lamp);
    if (Shop.bFine)
    {
        // What a hand and a foot find on it: a plate below, a bar to pull, hinges, what shuts it, and a worn step of stone.
        const double Pull = Door - Side * 35., Hinge = Door + Side * 47.;
        M.Box(V(Door, 12., Step + 3.), V(42., 9.5, .6), S.Trim, .9f);
        M.Pipe(V(Pull, 82., Step + 9.), V(Pull, 132., Step + 9.), 1.5, S.Trim, 1.1f, 7);
        for (const double U : {87., 127.}) M.Pipe(V(Pull, U, Step + 2.), V(Pull, U, Step + 9.), 1.1, S.Trim, 1.f, 5);
        for (const double U : {26., 112., 198.}) M.Pipe(V(Hinge, U - 5., Step + 4.), V(Hinge, U + 5., Step + 4.), 1.5, I::Steel, 1.f, 6);
        M.Box(V(Door + Side * 22., 205., Step + 5.), V(12., 2.8, 2.8), I::Slate);
        M.Pipe(V(Door + Side * 12., 208., Step + 6.), V(Door - Side * 10., 214., Step + 4.), .8, I::Steel, 1.f, 4);
        M.Quad(V(Door - 55., 3., Step), V(Door + 55., 3., Step), V(Door + 55., 1.8, Step + 14.), V(Door - 55., 1.8, Step + 14.), I::Ash, .9f);
    }
    if (Shop.bShut) { for (double U = 215.; U > 6.; U -= 11.) { M.Quad(V(Door - 46., U, Step + 5.), V(Door + 46., U, Step + 5.), V(Door + 46., U - 8., Step + 7.), V(Door - 46., U - 8., Step + 7.), I::Ash, .9f); M.Quad(V(Door - 46., U - 8., Step + 7.), V(Door + 46., U - 8., Step + 7.), V(Door + 46., U - 11., Step + 5.), V(Door - 46., U - 11., Step + 5.), I::Ash, .5f); } }
    switch (Quarter)
    {
    case Lanterns: Eaves(M); break;
    case Marquees: Marquee(M, Shop); break;
    case Gardens: if (Shop.bFine) Sewn(M, S, 30., 6., 388., 172., 318., Shop.Seed); else Awn(M, S, 30., 6., 388., 172., 318., 24., true); break;
    case Harbour: Barrel(M, S, Shop.bFine); break;
    case Surf: if (Shop.bFine) Sewn(M, S, 26., 6., 382., 178., 322., Shop.Seed); else Awn(M, S, 26., 6., 382., 178., 322., 13., false); M.Pipe(V(-316., 321., 180.), V(316., 321., 180.), 3.4, I::Tan, 1.f, 6); break;
    default: Tin(M, Shop); break;
    }
    if (Shop.Trade == 9)
    {
        // The bracket and the caps of the pole that turns.
        const V Foot(-Side * 97., 128., 104.);
        for (const double U : {-5., 88.}) { M.Lathe(Foot + V(0., U, 0.), {{4.f, -4.f}, {12.f, 0.f}, {12.f, 6.f}, {4.f, 10.f}}, 10, I::Chrome); M.Box(Foot + V(0., U + 3., -11.), V(3., 2.5, 9.), I::Chrome); }
    }
}

bool Hem(FPalmModel& Into, int32 Quarter, int32 Coat, double& Up, double& Long)
{
    Into.bInside = false;
    Quarter = (Quarter % Quarters + Quarters) % Quarters;
    const FQuarterStyle& S = Styles[Quarter][FMath::Clamp(Coat, 0, Coats - 1)];
    // One tongue to every stripe of the cloth above, see Front.
    const auto Sew = [&Into, &S, &Up, &Long, Quarter](int32 Of, double Out, bool bRound, int32 Shift)
    {
        FRandomStream Dice(Quarter * 13 + 7);
        const double Wide = 604. / Of;
        for (int32 K = 0; K < Of; ++K)
            Tongue(Into, -302. + K * Wide, -302. + (K + 1) * Wide, Up, Out, Long, bRound, S.Cloth[(K + Shift) % S.Cloths], S.Cloth[(K + 1 - Shift) % S.Cloths], Dice.FRandRange(.87f, .97f));
        return true;
    };
    switch (Quarter)
    {
    case Gardens: Up = 318.; Long = 24.; return Sew(20, 172.4, true, 0);
    case Harbour: Up = 306.; Long = 17.; return Sew(16, 176.4, true, 1);
    case Surf: Up = 322.; Long = 13.; return Sew(23, 178.4, false, 0);
    default: Up = Long = 0.; return false;
    }
}

void Pole(FPalmModel& Into)
{
    Into.bInside = false;
    const auto At = [](double Turn, double U) { return V(FMath::Sin(Turn) * 9., U, FMath::Cos(Turn) * 9.); };
    const I Ink[] = {I::White, I::Red, I::White, I::Blue};
    for (int32 K = 0; K < 14; ++K)
        for (int32 S = 0; S < 12; ++S)
        {
            const double U0 = K * 82. / 14., U1 = (K + 1) * 82. / 14., A = UE_DOUBLE_TWO_PI / 12.;
            Into.Quad(At((S + K + 1) * A, U1), At((S + K + 2) * A, U1), At((S + K + 1) * A, U0), At((S + K) * A, U0), Ink[S / 3], 1.f, FPalmModel::Lamp);
        }
}

void Outside(FPalmModel& Into, const FShop& Shop)
{
    FPalmModel& M = Into;
    M.bInside = false;
    const double Side = Way(Shop);
    const int32 Quarter = (Shop.Quarter % Quarters + Quarters) % Quarters;
    // Three places before the window; the door stays free.
    const V Spot[] = {V(Side * 232., 0., 118.), V(Side * 96., 0., 118.), V(-Side * 34., 0., 118.)};
    Spare(M, Spot[Shop.Seed % 2 ? 0 : 1], Quarter, Shop.Seed);
    if (Shop.bShut) { if (Quarter != Nights) Bags(M, Spot[Shop.Seed % 2 ? 1 : 0], Shop.Seed); return; }
    const V One = Spot[Shop.Seed % 2 ? 1 : 0], Two = Spot[2];
    switch ((Shop.Trade % PalmShopArt::Trades + PalmShopArt::Trades) % PalmShopArt::Trades)
    {
    case 0: for (int32 K = 0; K < 2; ++K) { Crate(M, One + V(-24. + K * 48., 24., 0.), V(44., 34., 32.), I::Aqua); for (int32 N = 0; N < 3; ++N) M.Blob(One + V(-34. + K * 48. + N * 10., 58., 0.), V(9., 6., 11.), 6, 4, N == 1 ? I::Coral : N ? I::White : I::Yellow); for (const double E : {-18., 18.}) M.Blob(One + V(-24. + K * 48. + E, 5., 0.), V(5., 5., 2.), 6, 4, I::Coal); M.Pipe(One + V(-24. + K * 48., 5., 0.), One + V(-24. + K * 48., 24., 0.), 2., I::Chrome); } Easel(M, Two, 1, 8.); break;
    case 1: Terrace(M, One, I::Red, Shop.Seed); Easel(M, Two, 0, -8.); break;
    case 2: M.Box(One + V(0., 50., 0.), V(30., 50., 22.), I::Navy); M.Picture(One + V(0., 66., 22.8), 27., 10., P::Pane, 2); M.Box(One + V(0., 88., 22.4), V(20., 3., .8), I::Black); M.Picture(One + V(-52., 62., 0.), 27., 40., P::Poster, Shop.Seed, FPalmModel::Cut, 12., 10.); Easel(M, Two, 3, 6.); break;
    case 3: Bike(M, One, I::Teal); M.Picture(One + V(0., 66., 14.), 11., 5.5, P::Door, 6, FPalmModel::Solid); break;
    case 4: Cooler(M, One, I::White); Crate(M, Two, V(46., 27., 33.), I::Red); Crate(M, Two + V(0., 28., 0.), V(46., 27., 33.), I::Yellow); break;
    case 5: Easel(M, One, 1, -6.); for (int32 K = 0; K < 5; ++K) M.Box(Two + V((K % 2) * 3., 7. + K * 14., 0.), V(20., 6.6, 13.), K % 3 == 0 ? I::Rose : K % 3 == 1 ? I::White : I::Navy); break;
    case 6: Cooler(M, One, I::Sky); for (int32 K = 0; K < 3; ++K) { M.Lathe(Two + V(-26. + K * 26., 0., 0.), {{10.f, 0.f}, {13.f, 28.f}, {12.f, 28.f}, {11.5f, 22.f}, {0.f, 22.f}}, 10, K == 1 ? I::Yellow : I::Steel); } for (int32 K = 0; K < 4; ++K) M.Pipe(Two + V(-3. + K * 2., 6., 0.), Two + V(-22. + K * 15., 172., -26.), .9, K & 1 ? I::Red : I::Tan, 1.f, 4); break;
    case 7: Terrace(M, One, I::Forest, Shop.Seed); Easel(M, Two, 2, 6.); break;
    case 8:
        for (int32 K = 0; K < 2; ++K)
        {
            const V Foot = One + V(-30. + K * 60., 0., 0.);
            M.Box(Foot + V(0., 27., 0.), V(27., 27., 18.), I::Walnut); Crate(M, Foot + V(0., 54., 0.), V(52., 19., 36.), I::Wood);
            for (int32 N = 0; N < 7; ++N) M.Picture(Foot + V(-1. + N % 3, 72. + N % 2, -14. + N * 4.6), 21., 15.5, P::Cover, N * 5 + K * 3 + Shop.Seed, FPalmModel::Solid, 5.);
        }
        Easel(M, Two, 3, -8.);
        break;
    case 9: for (const double R : {-36., 36.}) { const V Seat = One + V(R, 0., -4.); for (const double A : {-18., 18.}) for (const double B : {-16., 16.}) M.Pipe(Seat + V(A, 0., B), Seat + V(A, 42., B), 1.2, I::Chrome, 1.f, 4); M.Box(Seat + V(0., 44., 0.), V(21., 3., 19.), I::Lacquer); M.Box(Seat + V(0., 72., -18.), V(21., 17., 2.), I::Lacquer); } break;
    case 10: for (int32 K = 0; K < 3; ++K) { M.Lathe(One + V(-46. + K * 46., 0., 0.), {{16.f, 0.f}, {20.f, 52.f}, {18.f, 52.f}, {17.5f, 44.f}, {0.f, 44.f}}, 11, K == 1 ? I::Steel : I::Wood); for (int32 N = 0; N < 5; ++N) { const V Top = One + V(-46. + K * 46. + (N - 2) * 11., 128. + N % 3 * 9., N % 2 * 12. - 6.); M.Pipe(One + V(-46. + K * 46. + (N - 2) * 4., 20., 0.), Top, 1.3, N & 1 ? I::Tan : I::Red, 1.f, 4); M.Box(Top + V(0., 6., 0.), V(K == 1 ? 8. : 3., 8., 3.), K == 1 ? I::Bread : I::Steel); } } for (int32 K = 0; K < 5; ++K) M.Lathe(Two + V(-22. + (K % 3) * 22. + K / 3 * 11., K / 3 * 24., 0.), {{10.f, 0.f}, {10.5f, 23.f}, {0.f, 23.f}}, 10, K & 1 ? I::White : I::Steel); break;
    case 11: Fruit(M, One, Shop.Seed); Fruit(M, Two + V(-Side * 8., 0., 0.), Shop.Seed + 3); break;
    case 12: Bike(M, One, I::Magenta); Easel(M, Two, 3, 8.); break;
    case 13: Tub(M, One, I::White, Shop.Seed); Easel(M, Two, 5, 6.); break;
    case 14: Pots(M, One, Shop.Seed, 5); Pots(M, Two, Shop.Seed + 4, 3); if (Quarter != Surf) Pots(M, Spot[Shop.Seed % 2 ? 0 : 1] + V(0., 0., 14.), Shop.Seed + 2, 2); break;
    default: for (int32 K = 0; K < 3; ++K) { const V Middle = One + V(K == 2 ? 4. : -28. + K * 58., K == 2 ? 63. : 21., 0.); M.Box(Middle, V(26., 20., 17.), K == 1 ? I::Coal : I::Walnut); M.Box(Middle + V(-4., 0., 17.6), V(19., 15.5, .8), I::Slate); M.Picture(Middle + V(-4., 0., 18.8), 17., 13.5, P::Screen, 1, FPalmModel::Solid); } Easel(M, Two, 1, -8.); break;
    }
}

void Gap(FPalmModel& Into, int32 Quarter, double Wide, int32 Seed, bool bFine)
{
    FPalmModel& M = Into;
    M.bInside = false;
    if (Wide < 60.) return;
    Quarter = (Quarter % Quarters + Quarters) % Quarters;
    const V Was = M.Origin;
    if (bFine)
    {
        // The windows of the house are painted on its wall, and nobody hangs bills and pipes on glass. A skin of boards or plaster in the colours of the quarter goes over
        // them, with a foot, a ledge and a post at either end. It is thick enough not to flicker with the wall from the far end of the street.
        const FQuarterStyle& S = Styles[Quarter][CoatOf(Seed)];
        const double Middle = Wide * .5, Broad = Wide * .5 + 3.;
        M.Clad(V(Middle, 184., 2.), V(Broad, 180., 2.), P::Worn, S.Panels, 100.);
        for (const double R : {2., Wide - 2.}) M.Clad(V(R, 184., 3.2), V(5., 180., 3.2), P::Worn, S.Posts, 100.);
        M.Box(V(Middle, 13., 3.4), V(Broad, 13., 3.4), S.Post, .8f);
        M.Box(V(Middle, 27.4, 3.), V(Broad, 1.4, 3.), S.Trim, .9f);
        M.Box(V(Middle, 359., 3.6), V(Broad, 4., 3.6), S.Post);
        M.Box(V(Middle, 366., 5.), V(Broad, 3., 5.), S.Trim);
        M.Origin.Z += 3.8;
    }
    FRandomStream Dice(Seed * 17 + Quarter * 5 + 2);
    // A pipe from the roof and the meters; then bills, one over the other; then spray.
    const double Pipe = Dice.FRand() < .5f ? 16. : Wide - 16.;
    M.Pipe(V(Pipe, 6., 9.), V(Pipe, 396., 9.), 4.6, Quarter == Harbour || Quarter == Gardens ? I::White : I::Slate, 1.f, 7);
    for (const double U : {40., 160., 280.}) M.Box(V(Pipe, U, 6.), V(7., 2.4, 6.), I::Slate);
    M.Pipe(V(Pipe, 7., 9.), V(Pipe, 2., 24.), 4.6, I::Slate, 1.f, 7);
    const double Inner = Pipe < 40. ? 34. : 8., Room = Wide - 44.;
    if (Room > 84.)
    {
        const double Box = Inner + Dice.FRandRange(.06f, .16f) * Room;
        M.Box(V(Box + 15., 158., 8.), V(15., 22., 7.), I::Ash); M.Box(V(Box + 15., 163., 15.4), V(7., 7., .8), I::Chrome); M.Pipe(V(Box + 15., 180., 7.), V(Box + 15., 396., 7.), 1.8, I::Ash, 1.f, 5);
    }
    const int32 Bills = FMath::Clamp(int32(Room / 62.), 1, 6);
    for (int32 K = 0; K < Bills; ++K)
    {
        const double R = Inner + Room * (K + .5) / Bills + Dice.FRandRange(-8.f, 8.f), U = Dice.FRandRange(118.f, 158.f);
        const int32 Which = Dice.RandRange(0, 7);
        const double Big = Dice.FRandRange(30.f, 38.f);
        M.Picture(V(R, U, 1.6 + K * .25), Big, Big * 1.5, P::Poster, Which);
        if (Dice.FRand() < .45f) M.Picture(V(R + 14., U - 26., 2.9 + K * .25), Big * .8, Big * 1.2, P::Poster, Which + 3);
    }
    if (Quarter == Nights || Quarter == Lanterns || Quarter == Marquees || Dice.FRand() < .3f) M.Picture(V(Wide * .5, 66., 1.2), FMath::Min(Wide * .42, 118.), FMath::Min(Wide * .42, 118.) * .5, P::Tag, Dice.RandRange(0, 3));
    if (Wide < 200.) { M.Origin = Was; return; }
    const V Foot(Wide * .5 + Dice.FRandRange(-20.f, 20.f), 0., 34.);
    switch (Quarter)
    {
    case Lanterns: Fruit(M, Foot, Seed); break;
    case Marquees: Newsbox(M, Foot + V(-50., 0., 0.), I::Red); Newsbox(M, Foot, I::Yellow); Newsbox(M, Foot + V(50., 0., 0.), I::Aqua); break;
    case Gardens: Pots(M, Foot, Seed, 4); if (Wide > 300.) Tub(M, Foot + V(-110., 0., 0.), I::Terra, Seed); break;
    case Harbour: Spare(M, Foot, Harbour, Seed); if (Wide > 300.) Bike(M, Foot + V(-118., 0., -14.), I::Blue); break;
    case Surf: Spare(M, Foot + V(0., 0., -18.), Surf, Seed); if (Wide > 300.) Bike(M, Foot + V(110., 0., -14.), I::Coral); break;
    default: Bags(M, Foot, Seed); if (Wide > 300.) { Crate(M, Foot + V(124., 0., 0.), V(48., 27., 34.), I::Blue); Crate(M, Foot + V(122., 28., 0.), V(48., 27., 34.), I::Red); } break;
    }
    if (Wide > 240.)
    {
        // The box that cools the rooms behind, and what drips from it.
        const V Middle(Wide * .5, 262., 22.);
        M.Box(Middle, V(36., 23., 20.), I::Bone, .85f); M.Box(Middle + V(-6., 0., 20.6), V(24., 17., .8), I::Slate); for (int32 K = 0; K < 5; ++K) M.Box(Middle + V(-6., -13. + K * 6.5, 21.6), V(24., 1., .6), I::Ash);
        for (const double E : {-28., 28.}) M.Pipe(Middle + V(E, -23., 16.), Middle + V(E, -44., -20.), 1.4, I::Slate, 1.f, 4);
    }
    M.Origin = Was;
}
}
