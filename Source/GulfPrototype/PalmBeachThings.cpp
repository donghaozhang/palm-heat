#include "PalmBeachShapes.h"
#include "PalmBeachArt.h"

namespace PalmBeachShapes
{
namespace
{
using V = FVector;
using I = EPalmInk;
using PalmBeachArt::ECell;

uint32 Stir(uint32 X)
{
    X = (X ^ (X >> 16)) * 0x7feb352du;
    X = (X ^ (X >> 15)) * 0x846ca68bu;
    return X ^ (X >> 16);
}
double Dice(int32 Seed, int32 Throw) { return double(Stir(uint32(Seed) * 2654435761u ^ uint32(Throw) * 40503u) & 0xffffff) / 16777216.; }

constexpr I Gay[] = {I::Coral, I::Aqua, I::Yellow, I::Pink, I::Sky, I::Orange, I::Mint, I::Red, I::Blue, I::Violet};
I Colour(int32 Seed, int32 Throw) { return Gay[FMath::FloorToInt32(Dice(Seed, Throw) * UE_ARRAY_COUNT(Gay))]; }

void Corners(ECell Which, int32 Index, FVector2f& A, FVector2f& B)
{
    const FIntRect Is = PalmBeachArt::Cell(Which, Index);
    A = FVector2f((Is.Min.X + .5f) / PalmShopArt::Side, (Is.Min.Y + .5f) / PalmShopArt::Side);
    B = FVector2f((Is.Max.X - .5f) / PalmShopArt::Side, (Is.Max.Y - .5f) / PalmShopArt::Side);
}
void Picture(FPalmModel& M, const V& A, const V& B, const V& C, const V& D, ECell Which, int32 Index = 0, int32 Slot = FPalmModel::Solid)
{
    FVector2f Ua, Ub;
    Corners(Which, Index, Ua, Ub);
    M.Quad(A, B, C, D, Ua, Ub, Slot);
}

// A box that one may walk round: those of the shops have no back.
void Block(FPalmModel& M, const V& Middle, const V& Half, I Ink, float Light = 1.f)
{
    M.Box(Middle, Half, Ink, Light);
    const auto At = [&](double R, double U) { return Middle + V(R * Half.X, U * Half.Y, -Half.Z); };
    M.Quad(At(1., 1.), At(-1., 1.), At(-1., -1.), At(1., -1.), Ink, Light);
}

// The next piece stands beside the middle of this one.
struct FAside
{
    FPalmModel& M;
    const V Origin;
    const double Yaw;
    FAside(FPalmModel& InM, double R, double O, double Turn) : M(InM), Origin(InM.Origin), Yaw(InM.Yaw)
    {
        const double A = FMath::DegreesToRadians(Yaw), C = FMath::Cos(A), S = FMath::Sin(A);
        M.Origin = Origin + V(R * C + O * S, 0., O * C - R * S);
        M.Yaw = Yaw + Turn;
    }
    ~FAside() { M.Origin = Origin; M.Yaw = Yaw; }
};

// A board of four corners below and four above, from the left front one to the right as one sees them, then those behind.
void Slab(FPalmModel& M, const V (&Low)[4], double Thick, I Top, I Rim)
{
    const V Up(0., Thick, 0.);
    M.Quad(Low[3] + Up, Low[2] + Up, Low[1] + Up, Low[0] + Up, Top, 1.05f);
    M.Quad(Low[0], Low[1], Low[2], Low[3], Rim, .8f);
    M.Quad(Low[0] + Up, Low[1] + Up, Low[1], Low[0], Rim);
    M.Quad(Low[1] + Up, Low[2] + Up, Low[2], Low[1], Rim);
    M.Quad(Low[2] + Up, Low[3] + Up, Low[3], Low[2], Rim);
    M.Quad(Low[3] + Up, Low[0] + Up, Low[0], Low[3], Rim);
}

void Umbrella(FPalmModel& M, int32 Seed, bool bOpen)
{
    // Stuck in aslant.
    const double Lean = FMath::DegreesToRadians(3. + Dice(Seed, 1) * 9.), High = 208. + Dice(Seed, 2) * 26., C = FMath::Cos(Lean), S = FMath::Sin(Lean);
    const auto At = [&](double R, double U, double O) { return V(R, U * C - O * S, O * C + U * S); };
    const I Main = Colour(Seed, 3), Other = Dice(Seed, 4) < .62 ? I::White : I::Yellow;
    M.Pipe(At(0., -25., 0.), At(0., High + 14., 0.), 2.1, I::White, 1.f, 6);
    constexpr int32 Gores = 10;
    const auto Ring = [&](int32 K, double R, double U) { const double A = UE_DOUBLE_TWO_PI * (K % Gores) / Gores; return At(FMath::Sin(A) * R, U, FMath::Cos(A) * R); };
    const auto Band = [&](double R0, double U0, double R1, double U1, float Light)
    {
        for (int32 K = 0; K < Gores; ++K) M.Quad(Ring(K, R0, U0), Ring(K + 1, R0, U0), Ring(K + 1, R1, U1), Ring(K, R1, U1), K % 2 ? Other : Main, Light);
    };
    if (!bOpen)
    {
        // Rolled up for the night, and tied.
        Band(3., High + 8., 11., High - 62., 1.f);
        Band(11., High - 62., 7., High - 70., .8f);
        Band(7., High - 70., 13., High - 128., .95f);
        return;
    }
    const double Wide = 116. + Dice(Seed, 5) * 24.;
    for (int32 K = 0; K < Gores; ++K) M.Tri(At(0., High + 10., 0.), Ring(K + 1, Wide * .55, High - 6.), Ring(K, Wide * .55, High - 6.), K % 2 ? Other : Main, 1.08f);
    Band(Wide * .55, High - 6., Wide, High - 38., 1.f);
    Band(Wide, High - 38., Wide * 1.01, High - 53., .92f);
}

void Lounger(FPalmModel& M, I Cloth, bool bUp)
{
    // The feet to the water.
    for (const double R : {-26., 26.})
    {
        Block(M, V(R, 25., 8.), V(2.2, 2.6, 88.), I::White);
        for (const double O : {-60., 66.}) M.Pipe(V(R, -5., O), V(R, 25., O), 1.8, I::White, 1.f, 4);
    }
    Block(M, V(0., 31., 34.), V(25., 3.6, 62.), Cloth, 1.25f);
    const double Rise = bUp ? 46. : 3., Back = bUp ? 50. : 64.;
    const V Low[4] = {V(-25., 27., -28.), V(25., 27., -28.), V(25., 27. + Rise, -28. - Back), V(-25., 27. + Rise, -28. - Back)};
    Slab(M, Low, 7., Cloth, Cloth);
    for (const double R : {-12., 12.}) M.Quad(V(R - 3., 35.1, -27.), V(R + 3., 35.1, -27.), V(R + 3., 35.1, 95.), V(R - 3., 35.1, 95.), I::White, 1.25f);
}

void Towel(FPalmModel& M, int32 Seed)
{
    // On sand that is not quite flat: it has an edge down to the ground.
    const double W = 46., L = 92., U = 4.;
    Picture(M, V(-W, U, -L), V(W, U, -L), V(W, U, L), V(-W, U, L), ECell::Towel, Seed);
    M.Quad(V(-W, U, L), V(W, U, L), V(W, -5., L + 2.), V(-W, -5., L + 2.), I::Sand, .9f);
    M.Quad(V(W, U, L), V(W, U, -L), V(W + 2., -5., -L), V(W + 2., -5., L), I::Sand, .9f);
    M.Quad(V(-W, U, -L), V(-W, U, L), V(-W - 2., -5., L), V(-W - 2., -5., -L), I::Sand, .9f);
}

void Cooler(FPalmModel& M, I Ink)
{
    Block(M, V(0., 14., 0.), V(27., 16., 16.), Ink, 1.15f);
    Block(M, V(0., 32.5, 0.), V(28.5, 3.5, 17.5), I::White, 1.2f);
    for (const double S : {-1., 1.}) M.Pipe(V(S * 29., 26., -10.), V(S * 29., 26., 10.), 1.2, I::White, 1.f, 4);
}

void Ball(FPalmModel& M)
{
    constexpr int32 Gores = 6, Rings = 5;
    const auto At = [](int32 K, int32 N) { const double A = UE_DOUBLE_TWO_PI * N / Gores + .4, B = UE_DOUBLE_PI * (double(K) / Rings - .5); return V(FMath::Sin(A) * FMath::Cos(B), 1. + FMath::Sin(B), FMath::Cos(A) * FMath::Cos(B)) * 18.; };
    for (int32 N = 0; N < Gores; ++N)
        for (int32 K = 0; K < Rings; ++K) M.Quad(At(K + 1, N), At(K + 1, N + 1), At(K, N + 1), At(K, N), N % 2 ? I::White : N == 0 ? I::Red : N == 2 ? I::Yellow : I::Blue, 1.2f);
}

void Castle(FPalmModel& M, I Pail)
{
    M.Lathe(V(0., -4., 0.), {{34.f, 0.f}, {26.f, 9.f}, {0.f, 10.f}}, 9, I::Sand, 1.05f);
    for (int32 K = 0; K < 4; ++K) M.Lathe(V(K % 2 ? 13. : -13., 5., K / 2 ? 13. : -13.), {{8.f, 0.f}, {6.5f, 15.f}, {0.f, 15.5f}}, 7, I::Sand, 1.2f);
    M.Lathe(V(0., 5., 0.), {{10.f, 0.f}, {8.f, 24.f}, {0.f, 24.5f}}, 8, I::Sand, 1.25f);
    M.Pipe(V(0., 28., 0.), V(0., 42., 0.), .5, I::White, 1.f, 3);
    M.Quad(V(0., 42., 0.), V(9., 40., 0.), V(9., 36., 0.), V(0., 35., 0.), I::Red, 1.2f);
    M.Lathe(V(46., -2., 8.), {{8.f, 0.f}, {11.f, 20.f}, {9.f, 20.f}, {7.f, 6.f}, {0.f, 5.f}}, 9, Pail, 1.25f);
}

void Bag(FPalmModel& M, I Ink)
{
    Block(M, V(0., 14., 0.), V(20., 16., 8.), Ink, 1.15f);
    Block(M, V(0., 20., 8.4), V(20., 3., .5), I::White, 1.15f);
    for (const double O : {-5., 5.}) for (const double S : {-1., 1.}) M.Pipe(V(S * 11., 29., O), V(S * 4., 46., O), .8, I::Cream, 1.1f, 3);
}

void Radio(FPalmModel& M)
{
    Block(M, V(0., 12., 0.), V(26., 13., 7.), I::Steel, 1.15f);
    for (const double S : {-15., 15.}) Block(M, V(S, 11., 7.4), V(8.5, 8.5, .5), I::Black, 1.2f);
    Block(M, V(0., 17., 7.4), V(5., 3., .5), I::Chrome, 1.2f);
    M.Pipe(V(-22., 30., 0.), V(22., 30., 0.), 1.1, I::Chrome, 1.f, 4);
    M.Pipe(V(20., 25., -4.), V(37., 62., -7.), .4, I::Chrome, 1.f, 3);
}

// A strip of cloth on sticks against the wind.
void Windbreak(FPalmModel& M, I Ink)
{
    const V Foot[4] = {V(-150., 0., -20.), V(-52., 0., -48.), V(52., 0., -48.), V(150., 0., -20.)};
    for (const V& Each : Foot) M.Pipe(Each + V(0., -20., 0.), Each + V(0., 118., 0.), 1.6, I::Tan, 1.f, 5);
    for (int32 K = 0; K < 3; ++K)
        for (int32 N = 0; N < 5; ++N)
        {
            const V A = FMath::Lerp(Foot[K], Foot[K + 1], N / 5.), B = FMath::Lerp(Foot[K], Foot[K + 1], (N + 1) / 5.);
            M.Quad(A + V(0., 108., 0.), B + V(0., 108., 0.), B + V(0., 6., 0.), A + V(0., 6., 0.), (N + K) % 2 ? I::White : Ink, 1.1f);
        }
}

void Shade(FPalmModel& M, FPalmModel& Small, int32 Seed, bool bDay)
{
    const int32 Kind = FMath::FloorToInt32(Dice(Seed, 11) * 5.);
    const I Cloth = Colour(Seed, 12);
    Umbrella(M, Seed, bDay);
    if (Kind <= 1)
    {
        // Two hired loungers stay out in the night.
        for (const double S : {-1., 1.})
        {
            const FAside Here(Small, S * (62. + Dice(Seed, 13) * 14.), 18. + S * 8., S * -4. + Dice(Seed, S > 0. ? 14 : 15) * 7.);
            Lounger(Small, Cloth, bDay && Dice(Seed, S > 0. ? 16 : 17) > .25);
        }
        if (bDay && Kind == 0) { const FAside Here(Small, 4., -58., 12.); Cooler(Small, Colour(Seed, 18)); }
        return;
    }
    if (!bDay) return;
    { const FAside Here(Small, -72., 34., -9. + Dice(Seed, 19) * 14.); Towel(Small, Seed); }
    if (Kind != 3) { const FAside Here(Small, 68., 44., -4. + Dice(Seed, 20) * 16.); Towel(Small, Seed / 5 + 1); }
    { const FAside Here(Small, 14., -52., 20. - Dice(Seed, 21) * 40.); Cooler(Small, Colour(Seed, 22)); }
    if (Kind == 2) { { const FAside Here(Small, 168., 90., 0.); Ball(Small); } { const FAside Here(Small, -40., -66., 24.); Radio(Small); } }
    else if (Kind == 3) { { const FAside Here(Small, 104., 120., 15.); Castle(Small, Colour(Seed, 23)); } { const FAside Here(Small, 58., -34., -18.); Bag(Small, Colour(Seed, 24)); } }
    else { { const FAside Here(M, 0., -120., 0.); Windbreak(M, Cloth); } { const FAside Here(Small, -40., -58., 10.); Bag(Small, Colour(Seed, 24)); } }
}

void Cabana(FPalmModel& M, FPalmModel& Small, int32 Seed, bool bDay)
{
    // All of a row in one colour; its seed is the place in the row, and a hundred for each colour.
    const I Cloth = Gay[(Seed / 100) % UE_ARRAY_COUNT(Gay)];
    constexpr double W = 118., H = 208.;
    for (const double R : {-W, W}) for (const double O : {-W, W}) M.Pipe(V(R, -25., O), V(R, H, O), 3.2, I::White, 1.f, 6);
    const V Top(0., H + 74., 0.);
    const V Corner[5] = {V(-W - 7., H, W + 7.), V(W + 7., H, W + 7.), V(W + 7., H, -W - 7.), V(-W - 7., H, -W - 7.), V(-W - 7., H, W + 7.)};
    for (int32 S = 0; S < 4; ++S)
        for (int32 K = 0; K < 6; ++K)
        {
            const V A = FMath::Lerp(Corner[S], Corner[S + 1], K / 6.), B = FMath::Lerp(Corner[S], Corner[S + 1], (K + 1) / 6.);
            const I Ink = K % 2 ? I::White : Cloth;
            M.Tri(Top, B, A, Ink, 1.08f);
            M.Quad(A, B, B - V(0., 24., 0.), A - V(0., 24., 0.), Ink);
            // Cloth behind and at the sides, and at night before it, too.
            if (S == 0 && bDay) continue;
            const V Ga = A * V(W / (W + 7.), 1., W / (W + 7.)), Gb = B * V(W / (W + 7.), 1., W / (W + 7.));
            M.Quad(Ga, Gb, V(Gb.X, 3., Gb.Z), V(Ga.X, 3., Ga.Z), Ink, .96f);
        }
    M.Pipe(Top, Top + V(0., 26., 0.), 1.4, I::White, 1.f, 4);
    M.Tri(Top + V(0., 26., 0.), Top + V(26., 18., 0.), Top + V(0., 11., 0.), Cloth, 1.2f);
    if (!bDay) return;
    Block(Small, V(0., 20., -40.), V(88., 22., 46.), I::White, 1.1f);
    Block(Small, V(0., 45., -40.), V(85., 5., 44.), I::Cream, 1.15f);
    for (const double S : {-50., 0., 50.}) Block(Small, V(S, 58., -74.), V(20., 13., 6.), S == 0. ? Cloth : I::White, 1.1f);
    Small.Lathe(V(60., 0., 52.), {{14.f, 0.f}, {13.f, 1.5f}, {2.f, 3.f}, {2.f, 44.f}, {20.f, 45.f}, {0.f, 46.f}}, 10, I::White);
}

// Where the guard sits: a hut on stilts with a ramp to the land and a roof like a wave.
constexpr double TowerDeck = 168., TowerWide = 170., TowerRamp = 430.;
void Tower(FPalmModel& M, int32 Seed)
{
    static constexpr I Looks[][3] = {{I::Yellow, I::Coral, I::Aqua}, {I::Pink, I::Aqua, I::Yellow}, {I::Mint, I::Orange, I::Violet}, {I::Sky, I::Yellow, I::Red}, {I::Coral, I::Mint, I::Blue}, {I::Aqua, I::Pink, I::Orange}};
    const auto& Look = Looks[(Seed % 6 + 6) % 6];
    constexpr double D = TowerDeck, W = TowerWide;
    for (const double R : {-W + 22., W - 22.})
        for (const double O : {-W + 22., W - 22.})
        {
            M.Pipe(V(R, -40., O), V(R, D - 8., O), 9., I::White, 1.f, 8);
            M.Pipe(V(R, 22., O), V(-R, D - 26., O), 3., I::White, .96f, 4);
        }
    for (const double R : {-W + 22., W - 22.}) { M.Pipe(V(R, 22., -W + 22.), V(R, D - 26., W - 22.), 3., I::White, .96f, 4); M.Pipe(V(R, 22., W - 22.), V(R, D - 26., -W + 22.), 3., I::White, .96f, 4); }
    Block(M, V(0., D - 6., 0.), V(W, 6., W), Look[1]);
    for (double O = -W; O < W - 1.; O += 85.) for (double R = -W; R < W - 1.; R += 85.) Picture(M, V(R, D + .4, O), V(R + 85., D + .4, O), V(R + 85., D + .4, O + 85.), V(R, D + .4, O + 85.), ECell::Deck);

    // The hut, nearer to the land, so that there is a porch towards the water.
    constexpr double H = 116., Back = -148., Front = 52., Top = D + 214.;
    Block(M, V(0., (D + Top) * .5, (Back + Front) * .5), V(H, (Top - D) * .5, (Front - Back) * .5), Look[0]);
    // Boards lie one over the other, and a band of the second colour runs round below the window.
    for (int32 K = 1; K < 10; ++K) Block(M, V(0., D + K * 21.4, (Back + Front) * .5), V(H + .9, .7, (Front - Back) * .5 + .9), Look[0], .72f);
    Block(M, V(0., D + 60., (Back + Front) * .5), V(H + 1.6, 9., (Front - Back) * .5 + 1.6), Look[1], 1.05f);
    Block(M, V(0., D + 78., (Back + Front) * .5), V(H + 1.6, 4., (Front - Back) * .5 + 1.6), I::White, 1.1f);
    // A wide window with the flap up, and what is behind it lies in the dark.
    M.Quad(V(-88., D + 182., Front + 2.), V(88., D + 182., Front + 2.), V(88., D + 96., Front + 2.), V(-88., D + 96., Front + 2.), I::Coal, .55f);
    for (const double U : {D + 94., D + 184.}) Block(M, V(0., U, Front + 2.5), V(94., 4., 3.5), I::White, 1.1f);
    for (const double R : {-91., 0., 91.}) Block(M, V(R, D + 139., Front + 2.5), V(3.5, 44., 3.2), I::White, 1.1f);
    const V Flap[4] = {V(-92., D + 190., Front + 5.), V(92., D + 190., Front + 5.), V(92., D + 208., Front + 84.), V(-92., D + 208., Front + 84.)};
    Slab(M, Flap, 4., Look[1], I::White);
    for (const double R : {-84., 84.}) M.Pipe(V(R, D + 120., Front + 4.), V(R, D + 206., Front + 78.), 1.4, I::White, 1.f, 4);
    // A round window on either side, and the door to the ramp.
    for (const double S : {-1., 1.})
        for (int32 K = 0; K < 14; ++K)
        {
            const auto Rim = [&](int32 N, double R, double Off) { const double A = UE_DOUBLE_TWO_PI * N / 14.; return V(S * (H + Off), D + 142. + FMath::Cos(A) * R, -48. + FMath::Sin(A) * R); };
            const V Middle(S * (H + 2.2), D + 142., -48.);
            if (S > 0.) { M.Tri(Middle, Rim(K, 33., 2.2), Rim(K + 1, 33., 2.2), I::Coal, .6f); M.Quad(Rim(K, 41., 3.), Rim(K + 1, 41., 3.), Rim(K + 1, 31., 3.4), Rim(K, 31., 3.4), I::White, 1.1f); }
            else { M.Tri(Middle, Rim(K + 1, 33., 2.2), Rim(K, 33., 2.2), I::Coal, .6f); M.Quad(Rim(K + 1, 41., 3.), Rim(K, 41., 3.), Rim(K, 31., 3.4), Rim(K + 1, 31., 3.4), I::White, 1.1f); }
        }
    Block(M, V(0., D + 96., Back - 2.), V(43., 96., 2.5), Look[2]);
    Block(M, V(30., D + 92., Back - 5.), V(3., 3., 2.), I::Chrome, 1.2f);
    // The number at both sides, and what it is over the window, under the roof.
    const int32 Number = (Seed % PalmBeachArt::Numbers + PalmBeachArt::Numbers) % PalmBeachArt::Numbers;
    Picture(M, V(H + 3.2, D + 176., 38.), V(H + 3.2, D + 176., -4.), V(H + 3.2, D + 112., -4.), V(H + 3.2, D + 112., 38.), ECell::Number, Number);
    Picture(M, V(-H - 3.2, D + 176., -4.), V(-H - 3.2, D + 176., 38.), V(-H - 3.2, D + 112., 38.), V(-H - 3.2, D + 112., -4.), ECell::Number, Number);
    for (const double O : {W + 1.5}) Picture(M, V(-96., D + 2., O), V(96., D + 2., O), V(96., D - 44., O), V(-96., D - 44., O), ECell::Guard);
    M.Quad(V(96., D + 2., W + .5), V(-96., D + 2., W + .5), V(-96., D - 44., W + .5), V(96., D - 44., W + .5), I::White, .9f);
    // Three roofs, each a little smaller than the one below, bent up towards the water.
    for (int32 K = 0; K < 3; ++K)
    {
        const double In = K * 26., U = Top + K * 9., Lift[4] = {10., 0., 8., 40.}, Out[4] = {-W - 14. + In, -60., 60., W + 34. - In};
        for (int32 N = 0; N < 3; ++N)
        {
            const V Low[4] = {V(-W + 6. + In, U + Lift[N + 1], Out[N + 1]), V(W - 6. - In, U + Lift[N + 1], Out[N + 1]), V(W - 6. - In, U + Lift[N], Out[N]), V(-W + 6. + In, U + Lift[N], Out[N])};
            Slab(M, Low, 9., K == 1 ? I::White : Look[K ? 2 : 1], K == 1 ? I::White : Look[K ? 2 : 1]);
        }
    }
    for (const double R : {-W + 12., W - 12.}) M.Pipe(V(R, D, W - 8.), V(R, Top + 30., W - 8.), 4., I::White, 1.f, 6);
    // A rail round the porch, open where the ramp comes up.
    const V Posts[] = {V(-52., 0., -W + 5.), V(-W + 5., 0., -W + 5.), V(-W + 5., 0., -40.), V(-W + 5., 0., 60.), V(-W + 5., 0., W - 5.), V(-56., 0., W - 5.), V(56., 0., W - 5.), V(W - 5., 0., W - 5.), V(W - 5., 0., 60.), V(W - 5., 0., -40.), V(W - 5., 0., -W + 5.), V(52., 0., -W + 5.)};
    for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Posts)); ++K)
    {
        M.Pipe(Posts[K] + V(0., D, 0.), Posts[K] + V(0., D + 98., 0.), 2.6, I::White, 1.f, 5);
        if (K) for (const double U : {D + 50., D + 97.}) M.Pipe(Posts[K - 1] + V(0., U, 0.), Posts[K] + V(0., U, 0.), 2.4, I::White, 1.f, 5);
    }
    const V Ramp[4] = {V(-50., D - 8., -W), V(50., D - 8., -W), V(50., -12., -W - TowerRamp), V(-50., -12., -W - TowerRamp)};
    Slab(M, Ramp, 8., I::Tan, I::White);
    for (const double S : {-48., 48.})
    {
        M.Pipe(V(S, D + 96., -W + 5.), V(S, 90., -W - TowerRamp + 12.), 2.4, I::White, 1.f, 5);
        for (int32 K = 1; K <= 3; ++K) { const double T = K / 3.; M.Pipe(V(S, FMath::Lerp(D, 0., T), -W - (TowerRamp - 12.) * T), V(S, FMath::Lerp(D + 96., 90., T), -W - (TowerRamp - 12.) * T), 2.2, I::White, 1.f, 5); }
    }
    // A ring to throw, a board to swim out on, and the flag of the day.
    for (int32 K = 0; K < 12; ++K)
    {
        const auto At = [&](int32 N) { const double A = UE_DOUBLE_TWO_PI * N / 12.; return V(FMath::Cos(A) * 27. + 142., D + 74. + FMath::Sin(A) * 27., W - 1.); };
        M.Pipe(At(K), At(K + 1), 6., K % 3 ? I::Orange : I::White, 1.1f, 6);
    }
    Block(M, V(-H - 14., D + 112., -110.), V(4., 112., 25.), I::White, 1.1f);
    Block(M, V(-H - 18.4, D + 112., -110.), V(.6, 90., 7.), I::Red, 1.1f);
    M.Pipe(V(W - 12., Top + 34., W - 8.), V(W - 12., Top + 250., W - 8.), 2.4, I::White, 1.f, 5);
    for (int32 K = 0; K < 4; ++K)
    {
        const auto At = [&](int32 N, double U) { return V(W - 10. + N * 27., Top + U - N * 3., W - 8. + 9. * FMath::Sin(N * 1.7)); };
        M.Quad(At(K, 246.), At(K + 1, 246.), At(K + 1, 178.), At(K, 178.), Seed % 3 == 0 ? I::Yellow : I::Green, 1.1f);
    }
}

void Board(FPalmModel& M, I Ink, I Stripe, double Half)
{
    // Its tail in the sand; it leans back.
    constexpr int32 Of = 9;
    const auto Wide = [](double T) { return 25. * FMath::Pow(FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(.05 + T * .90, 0., 1.)), .55); };
    for (int32 N = 0; N < Of; ++N)
    {
        const double T0 = double(N) / Of, T1 = double(N + 1) / Of, U0 = Half * 2. - 28. - T0 * Half * 2., U1 = Half * 2. - 28. - T1 * Half * 2., O0 = -U0 * .14, O1 = -U1 * .14;
        M.Quad(V(-Wide(T0), U0, O0 + 2.), V(Wide(T0), U0, O0 + 2.), V(Wide(T1), U1, O1 + 2.), V(-Wide(T1), U1, O1 + 2.), Ink, 1.08f);
        M.Quad(V(Wide(T0), U0, O0 - 2.), V(-Wide(T0), U0, O0 - 2.), V(-Wide(T1), U1, O1 - 2.), V(Wide(T1), U1, O1 - 2.), Ink, .95f);
        for (const double S : {-1., 1.}) { const V A(S * Wide(T0), U0, O0), B(S * Wide(T1), U1, O1), Z(0., 0., 2.); if (S > 0.) M.Quad(A + Z, A - Z, B - Z, B + Z, I::White); else M.Quad(A - Z, A + Z, B + Z, B - Z, I::White); }
        M.Quad(V(-3., U0, O0 + 2.5), V(3., U0, O0 + 2.5), V(3., U1, O1 + 2.5), V(-3., U1, O1 + 2.5), Stripe, 1.1f);
        if (N == 2 || N == 3) M.Quad(V(-Wide(T0), U0, O0 + 2.4), V(Wide(T0), U0, O0 + 2.4), V(Wide(T1), U1, O1 + 2.4), V(-Wide(T1), U1, O1 + 2.4), Stripe, 1.1f);
    }
}

void Boards(FPalmModel& M, int32 Seed)
{
    for (int32 K = 0; K < 6; ++K)
    {
        const FAside Here(M, -190. + K * 70., 14. * FMath::Sin(K * 2.1), -10. + 20. * Dice(Seed, 40 + K));
        Board(M, Colour(Seed, 50 + K), K % 2 ? I::White : I::Navy, 96. + 16. * Dice(Seed, 60 + K));
    }
    for (const double R : {-86., 86.}) M.Pipe(V(R + 26., -25., 74.), V(R + 26., 172., 74.), 3.4, I::White, 1.f, 6);
    const V S(26., 0., 0.);
    Picture(M, S + V(-96., 176., 78.), S + V(96., 176., 78.), S + V(96., 128., 78.), S + V(-96., 128., 78.), ECell::Rental);
    M.Quad(S + V(96., 176., 70.), S + V(-96., 176., 70.), S + V(-96., 128., 70.), S + V(96., 128., 70.), I::White, .9f);
}

// A small one with two hulls, pulled up on the sand.
void Boat(FPalmModel& M, int32 Seed, bool bDay)
{
    static constexpr double Along[] = {-232., -200., -60., 120., 214., 252.}, Half[] = {13., 17., 19., 17., 9., 1.}, Keel[] = {4., -4., -6., 0., 16., 40.}, Deck[] = {42., 43., 44., 46., 50., 54.};
    const I Hull = Dice(Seed, 71) < .5 ? I::White : I::Yellow;
    for (const double S : {-105., 105.})
        for (int32 K = 0; K < 5; ++K)
        {
            // Right, keel, left, and the deck over them.
            const auto At = [&](int32 N, double Side, bool bKeel) { return V(S + Side * Half[N], bKeel ? Keel[N] : Deck[N], Along[N]); };
            M.Quad(At(K, 1., false), At(K, -1., false), At(K + 1, -1., false), At(K + 1, 1., false), Hull, 1.1f);
            M.Quad(At(K + 1, 1., false), At(K, 1., false), At(K, 0., true), At(K + 1, 0., true), Hull);
            M.Quad(At(K, -1., false), At(K + 1, -1., false), At(K + 1, 0., true), At(K, 0., true), Hull);
        }
    for (const double O : {-150., 95.}) M.Pipe(V(-105., 50., O), V(105., 50., O), 5., I::Steel, 1.1f, 6);
    M.Quad(V(-96., 53., -150.), V(96., 53., -150.), V(96., 53., 95.), V(-96., 53., 95.), I::Slate, 1.2f);
    const V Foot(0., 54., 95.), Top(0., 790., 62.);
    M.Pipe(Foot, Top, 4.5, I::Steel, 1.1f, 6);
    for (const V& To : {V(-104., 50., -20.), V(104., 50., -20.), V(0., 52., 236.)}) M.Pipe(Top - V(0., 90., 0.), To, .9, I::Steel, 1.f, 3);
    for (const double S : {-105., 105.}) Block(M, V(S, 44., -243.), V(1.2, 20., 8.), I::Steel);
    if (!bDay || Dice(Seed, 72) < .3) { M.Pipe(V(0., 96., 86.), V(20., 100., -205.), 9., I::White, 1.05f, 6); return; }
    // The sail in the colours of the evening, full of a little wind.
    static constexpr I Rows[][7] = {{I::Yellow, I::Amber, I::Orange, I::Coral, I::Rose, I::Violet, I::Purple}, {I::White, I::Aqua, I::Sky, I::White, I::Blue, I::Navy, I::White}, {I::Red, I::White, I::Red, I::White, I::Yellow, I::Orange, I::Red}};
    const auto& Row = Rows[Seed % 3];
    M.Pipe(V(0., 112., 92.), V(48., 104., -212.), 3.4, I::Steel, 1.1f, 5);
    for (int32 K = 0; K < 7; ++K)
        for (int32 N = 0; N < 3; ++N)
        {
            const auto At = [&](int32 Up, int32 Aft)
            {
                const double T = Up / 7., A = Aft / 3., Deep = 300. * FMath::Pow(1. - T, .72) + 14.;
                return V(A * (48. * (1. - T) + 10.) + 34. * FMath::Sin(UE_DOUBLE_PI * A) * (1. - T * .6), FMath::Lerp(118., 770., T) - A * 10., FMath::Lerp(91., 63., T) - A * Deep);
            };
            M.Quad(At(K + 1, N + 1), At(K + 1, N), At(K, N), At(K, N + 1), Row[K], 1.12f);
        }
    M.Quad(V(2., 640., 72.), V(2., 640., 74.), V(6., 84., 224.), V(30., 92., 104.), Row[3], 1.12f);
}

void Net(FPalmModel& M, FPalmModel& Small)
{
    for (const double S : {-1., 1.})
    {
        M.Pipe(V(S * 480., -40., 0.), V(S * 480., 250., 0.), 4.5, I::White, 1.f, 7);
        Block(M, V(S * 480., 70., 0.), V(10., 60., 10.), I::Blue, 1.1f);
        M.Pipe(V(S * 480., 246., 0.), V(S * 620., 0., 0.), .8, I::Cream, 1.f, 3);
    }
    for (int32 K = 0; K < 10; ++K) Picture(M, V(-480. + K * 96., 240., 0.), V(-384. + K * 96., 240., 0.), V(-384. + K * 96., 144., 0.), V(-480. + K * 96., 144., 0.), ECell::Net, 0, FPalmModel::Cut);
    for (const double U : {240., 144.}) Block(M, V(0., U, 0.), V(480., 3., .8), I::White, 1.1f);
    { const FAside Here(Small, 190., 140., 30.); Ball(Small); }
}

void Bin(FPalmModel& M, int32 Seed)
{
    const I Ink = Dice(Seed, 81) < .5 ? I::Blue : I::Teal;
    M.Lathe(V(0., -6., 0.), {{29.f, 0.f}, {29.f, 32.f}, {30.5f, 33.f}, {30.5f, 35.f}, {29.f, 36.f}, {29.f, 64.f}, {30.5f, 65.f}, {30.5f, 67.f}, {29.f, 68.f}, {29.f, 92.f}, {31.f, 93.f}, {31.f, 95.f}, {27.f, 95.f}, {26.f, 70.f}, {0.f, 69.f}}, 12, Ink, 1.1f, .2f);
    M.Lathe(V(0., 40., 0.), {{29.6f, 0.f}, {29.6f, 12.f}}, 12, I::White, 1.1f);
}

// Laths on wire that keep the dune where it is.
void Fence(FPalmModel& M, int32 Seed)
{
    for (const double R : {-240., 0.}) M.Pipe(V(R, -30., 0.), V(R + 3., 126., 4.), 3.4, I::Wood, 1.f, 5);
    for (int32 K = 0; K < 30; ++K)
    {
        const double R = -236. + K * 16. + 3. * Dice(Seed, 90 + K), Lean = 14. * (Dice(Seed, 130 + K) - .5), Top = 96. + 18. * Dice(Seed, 170 + K), O = 3. * FMath::Sin(K * .7);
        if (Dice(Seed, 210 + K) < .06) continue;
        M.Quad(V(R + Lean - 2.6, Top, O), V(R + Lean + 2.6, Top, O), V(R + 2.6, -8., O), V(R - 2.6, -8., O), K % 3 ? I::Tan : I::Wood, .95f + .2f * float(Dice(Seed, 250 + K)));
    }
    for (const double U : {34., 78.}) M.Pipe(V(-240., U, 1.), V(240., U + 3., 1.), .7, I::Slate, 1.f, 3);
}
}

TArray<FPalmBeachThing> Plan(double From, double To, TConstArrayView<FVector> Keep)
{
    TArray<FPalmBeachThing> All;
    const auto Free = [&](double In, double Along, double Half)
    {
        for (const FVector& Each : Keep) if (FMath::Square(Each.X - In) + FMath::Square(Each.Y - Along) < FMath::Square(Each.Z + Half)) return false;
        for (const FPalmBeachThing& Each : All) if (Each.Half > 0. && FMath::Square(Each.In - In) + FMath::Square(Each.Along - Along) < FMath::Square(Each.Half + Half)) return false;
        return true;
    };
    const auto Add = [&](EPalmBeach Kind, double In, double Along, double Turn, double Half, int32 Seed)
    {
        if (Along < From || Along > To || (Half > 0. && !Free(In, Along, Half))) return false;
        FPalmBeachThing& One = All.AddDefaulted_GetRef();
        One.Kind = Kind; One.In = In; One.Along = Along; One.Turn = Turn; One.Half = Half; One.Seed = Seed;
        return true;
    };
    const int32 Many = FMath::Max(0, FMath::CeilToInt32((To - From) / Long));
    // First what there is but one of here and there; the shades go round it.
    for (int32 K = 0; K < Many; ++K)
    {
        const double Middle = From + (K + .5) * Long;
        if (K % 3 == 1)
        {
            const double Along = Middle + 900. * (Dice(K, 1) - .5);
            Add(EPalmBeach::Tower, 4650., Along, 0., 620., K / 3);
            for (const double S : {-1., 1.}) Add(EPalmBeach::Bin, 4950., Along + S * 700., 0., 60., K * 2 + (S > 0. ? 1 : 0));
        }
        if (K % 3 == 2) for (int32 N = 0; N < 6; ++N) Add(EPalmBeach::Cabana, 7300. + 60. * FMath::Sin(N * 1.3 + K), Middle - 1150. + N * 460., 3. * FMath::Sin(N * 2. + K), 180., N + K * 100);
        if (K % 3 == 0)
        {
            for (int32 N = 0; N < 3; ++N) Add(EPalmBeach::Boat, 2780. + 90. * N, Middle - 1500. + N * 480., -14. + 22. * Dice(K, 10 + N), 220., K + N);
            Add(EPalmBeach::Boards, 4400., Middle + 1500., 0., 330., K);
        }
        if (K % 4 == 2) Add(EPalmBeach::Net, 5900., Middle + 1700., 90., 720., K);
    }
    // Rows of shades: a few by the water, most behind the tracks of the car, and the last among the people under the dune.
    static constexpr double Rows[] = {2730., 4120., 5000., 5950., 7050., 8300., 9500., 10500.}, Often[] = {.30, .66, .50, .60, .46, .34, .46, .34};
    constexpr double Apart = 860.;
    for (int32 R = 0; R < int32(UE_ARRAY_COUNT(Rows)); ++R)
        for (int32 K = 0; K < FMath::FloorToInt32((To - From) / Apart); ++K)
        {
            const int32 Seed = R * 1000 + K;
            const double Along = From + (K + .5 + .62 * (Dice(Seed, 1) - .5)) * Apart, In = Rows[R] + 300. * (Dice(Seed, 2) - .5);
            // It is fuller here and emptier there.
            const double Full = .5 + .5 * FMath::Sin(Along / 2900. + 1.3 * FMath::Sin(Along / 7100.) + R * .4);
            if (Dice(Seed, 3) > Often[R] * (.45 + .95 * Full)) continue;
            Add(EPalmBeach::Shade, In, Along, -16. + 32. * Dice(Seed, 4), 235., Seed);
        }
    for (int32 K = 0; K < FMath::FloorToInt32((To - From) / 480.); ++K)
    {
        // There are ways through it, and none where people stand.
        const double In = 11250. + 70. * FMath::Sin(K * .45), Along = From + (K + .5) * 480.;
        if (K % 14 < 9 && Free(In, Along, 240.)) Add(EPalmBeach::Fence, In, Along, 7. * FMath::Cos(K * .45), 0., K);
    }
    // What lies flat takes no room. Feet go most where the things are.
    const int32 Things = All.Num();
    for (int32 K = 0, Laid = 0; K < Things && Laid < 26; ++K)
        if (All[K].Kind == EPalmBeach::Tower || All[K].Kind == EPalmBeach::Boards || All[K].Kind == EPalmBeach::Net || (All[K].Kind == EPalmBeach::Shade && K % 6 == 0))
        {
            const FPalmBeachThing Of = All[K];
            if (Add(EPalmBeach::Scuffs, Of.In - 120., Of.Along + 60., 360. * Dice(K, 5), 0., K)) ++Laid;
        }
    for (int32 K = 0; K < Many * 2; ++K)
    {
        const double Along = From + (K + .2 + .6 * Dice(K, 6)) * Long * .5;
        const bool bPale = K % 3 != 1;
        Add(bPale ? EPalmBeach::Pale : EPalmBeach::Dark, 5200. + 3000. * Dice(K, 7), Along, 360. * Dice(K, 8), 0., K);
    }
    // Small ones below the dune; and behind it, where people are, too.
    for (int32 K = 0; K < Many * 3; ++K) Add(K % 3 ? EPalmBeach::Pale : EPalmBeach::Dark, 9500. + 1300. * Dice(K, 26), From + (K + Dice(K, 27)) * Long / 3., 360. * Dice(K, 28), 0., SmallPatch + K);
    for (int32 K = 1, Laid = 0; K < Keep.Num() && Laid < 14; K += 12)
        if (Keep[K].X > 15500. && Keep[K].X < 23000.) { Add(Laid % 3 == 2 ? EPalmBeach::Dark : EPalmBeach::Pale, Keep[K].X + 500., Keep[K].Y + 700. * (Dice(K, 29) - .5), 360. * Dice(K, 30), 0., SmallPatch + K); ++Laid; }
    return All;
}

void Put(const FPalmBeachThing& Thing, bool bDay, FPalmModel& M, FPalmModel& Small)
{
    M.bInside = Small.bInside = false;
    switch (Thing.Kind)
    {
    case EPalmBeach::Shade: Shade(M, Small, Thing.Seed, bDay); break;
    case EPalmBeach::Cabana: Cabana(M, Small, Thing.Seed, bDay); break;
    case EPalmBeach::Tower: Tower(M, Thing.Seed); break;
    case EPalmBeach::Boat: Boat(M, Thing.Seed, bDay); break;
    case EPalmBeach::Boards: Boards(M, Thing.Seed); break;
    case EPalmBeach::Net: Net(M, Small); break;
    case EPalmBeach::Bin: Bin(Small, Thing.Seed); break;
    case EPalmBeach::Fence: Fence(M, Thing.Seed); break;
    default: break;
    }
}

TArray<FBox> Solids(const FPalmBeachThing& Thing)
{
    TArray<FBox> All;
    const auto Add = [&](double R0, double R1, double U0, double U1, double O0, double O1) { All.Add(FBox(V(R0, U0, O0), V(R1, U1, O1))); };
    if (Thing.Kind == EPalmBeach::Tower)
    {
        constexpr double D = TowerDeck, W = TowerWide;
        Add(-W, W, D - 14., D, -W, W);
        for (const double R : {-W + 22., W - 22.}) for (const double O : {-W + 22., W - 22.}) Add(R - 10., R + 10., -30., D - 14., O - 10., O + 10.);
        Add(-117., 117., D, D + 250., -149., 53.);
        // The rail; steps instead of the ramp, each low enough to walk up.
        Add(-W, W, D, D + 98., W - 9., W);
        for (const double S : {-1., 1.}) { Add(FMath::Min(S * W, S * (W - 9.)), FMath::Max(S * W, S * (W - 9.)), D, D + 98., -W, W); Add(FMath::Min(S * 50., S * W), FMath::Max(S * 50., S * W), D, D + 98., -W, -W + 9.); }
        constexpr int32 Steps = 14;
        for (int32 K = 0; K < Steps; ++K) Add(-50., 50., -20., D * (1. - (K + .5) / Steps), -W - TowerRamp * (K + 1) / Steps, -W - TowerRamp * K / Steps);
    }
    else if (Thing.Kind == EPalmBeach::Boat)
    {
        for (const double S : {-105., 105.}) Add(S - 17., S + 17., 0., 52., -235., 215.);
        Add(-6., 6., 50., 260., 88., 102.);
    }
    else if (Thing.Kind == EPalmBeach::Boards) Add(-215., 185., 0., 165., -24., 16.);
    else if (Thing.Kind == EPalmBeach::Net) for (const double S : {-480., 480.}) Add(S - 10., S + 10., 0., 250., -10., 10.);
    else if (Thing.Kind == EPalmBeach::Bin) Add(-28., 28., 0., 90., -28., 28.);
    return All;
}
}
