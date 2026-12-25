#include "PalmYardPlan.h"

namespace
{
typedef EPalmStuff E;

// The colours of the street, as one sees them.
constexpr uint32 Rose = 0xF3A6B8, Mint = 0x9ADBCB, Cream = 0xFBEAC8, Peach = 0xF8BC8E, Sky = 0x8FCBE8, Coral = 0xEE6F63, Teal = 0x23A6A5, Lemon = 0xF6D968, Chalk = 0xF5F1E8;
constexpr uint32 Stone = 0xCDC6B8, Timber = 0xA9774A, Bamboo = 0xD0AC6C, Steel = 0xBFC4C8, Soot = 0x26282C, Rust = 0x8A4B2E, Moss = 0x5F8B3C;

constexpr double Ground = -2., Deck = 12., Water = 3.;         // the pavement of the street lies at nought

FPalmYardInk Of(E Stuff, uint32 Hex, float Dirt = 0.f) { return {Stuff, Hex, 1.f, Dirt}; }
FPalmYardInk Laid(E Stuff, uint32 Hex = 0xFFFFFF, float Thick = 0.f, float Dirt = 0.f) { return {Stuff, Hex, Thick, Dirt}; }

struct FSite
{
    FPalmYardPlan& Plan;
    const FPalmYardLot& Lot;
    FPalmYardShape& L;          // large
    FPalmYardShape& F;          // fine
    FRandomStream Luck;
    FVector Origin = FVector::ZeroVector;
    double Yaw = 0.;

    double Deep(double S) const { return Lot.Deep(S); }
    void Move(const FVector& To, double Turn = 0.) { Origin = To; Yaw = Turn; L.Move(To, Turn); F.Move(To, Turn); }
    void Home() { Move(FVector::ZeroVector); }
    FVector Place(const FVector& P) const
    {
        const double A = Yaw * UE_DOUBLE_PI / 180., C = FMath::Cos(A), S = FMath::Sin(A);
        return Origin + FVector(P.X * C - P.Y * S, P.X * S + P.Y * C, P.Z);
    }
    // The next thing stops a body: in its own ways, as it stands now.
    void Solid(const FVector& Middle, const FVector& Half, double Turn = 0.) { Plan.Solids.Add({Place(Middle), Half, Yaw + Turn}); }
    void Plant(double X, double Y, double Z, double High, bool bPalm = false) { Plan.Plants.Add({FVector(X, Y, Z), Luck.FRandRange(0.f, 360.f), High, bPalm}); }

    void Word(const char* Text, const FVector& Middle, const FVector& U, const FVector& V, double Wide, double High, double R, const FPalmYardInk& Ink);
    void Kerb(double S0, double S1, double D = 0., uint32 Hex = Stone);
    void LowWall(double S0, double S1, double D, double High, uint32 Hex, uint32 Top = Chalk);
    void Breeze(double S0, double S1, double D, uint32 Hex);
    void Lounger(double X, double Y, double Turn, uint32 Hex);
    void Parasol(double X, double Y, uint32 Hex, uint32 Other = Chalk);
    void Table(double X, double Y);
    void Tent(double X, double Y, double Turn, uint32 Hex);
    void Bar(double X, double Y, double Turn);
    void Star(double X, double Y);
    void Bollard(double X, double Y);
    void Planter(double X, double Y, double Turn, double HalfLong, double HalfWide, uint32 Hex);
    void Basin(double X, double Y);
    void Ring(const FVector& Middle, const FVector& U, const FVector& V, double Wide, double R, int32 Parts, uint32 Hex);
    void Mast(double X, double Y, double Turn, double High, int32 Heads, bool bLit = true);
    void Flags(const FVector& From, const FVector& To, double Sag);
    void Wire(const FVector2D& From, const FVector2D& To, double High);
    void Goal(double X, double Y, double Turn);
    void Bench(double X, double Y, double Turn);
    void Bin(double X, double Y, uint32 Hex);
    void Steps(double X, double Y, double Turn);
    void Skip(double X, double Y, double Turn);
    void Booth(double X, double Y);
    void Stand(double X, double Y);
    void Crate(double X, double Y, double Z, double Turn, double Half);
    void Pickets(double S0, double S1, double D);
    void Bed(double X, double Y, double Turn, int32 Kind);
    void Washing(double X0, double X1, double Y);
    void Shed(double X, double Y, double Turn);
    void Chair(double X, double Y, double Turn, uint32 Hex);
    void Weeds(double S0, double S1, double D0, double D1, int32 Many);
};

// A word of bent tube, U to the right of who reads it and V up. The strokes of a letter go from point to point, across and up in tenths of it (: is ten), with a bar between two strokes.
void FSite::Word(const char* Text, const FVector& Middle, const FVector& U, const FVector& V, double Wide, double High, double R, const FPalmYardInk& Ink)
{
    const auto Strokes = [](char Letter) -> const char*
    {
        switch (Letter)
        {
        case 'A': return "00 5: :0|24 84";
        case 'C': return ":8 8: 3: 08 02 30 80 :2";
        case 'E': return ":: 0: 00 :0|05 85";
        case 'G': return ":8 8: 3: 08 02 30 80 :2 :5 65";
        case 'I': return "50 5:";
        case 'K': return "00 0:|:: 04|37 :0";
        case 'L': return "0: 00 :0";
        case 'M': return "00 0: 54 :: :0";
        case 'N': return "00 0: :0 ::";
        case 'O': return "30 11 03 07 19 3: 7: 99 :7 :3 91 70 30";
        case 'P': return "00 0: 7: 99 :8 :6 95 74 04";
        case 'R': return "00 0: 7: 99 :8 :6 95 74 04|54 :0";
        case 'T': return "0: ::|5: 50";
        case 'V': return "0: 50 ::";
        case 'Y': return "0: 55 ::|55 50";
        default: return "";
        }
    };
    const double Gap = Wide * .38;
    int32 Many = 0;
    while (Text[Many]) ++Many;
    double At = -.5 * (Many * Wide + (Many - 1) * Gap);
    for (; *Text; ++Text, At += Wide + Gap)
    {
        TArray<FVector> Way;
        for (const char* P = Strokes(*Text);; ++P)
        {
            if (*P >= '0' && *P <= ':') { Way.Add(Middle + U * (At + Wide * .1 * (P[0] - '0')) + V * (High * (.1 * (P[1] - '0') - .5))); ++P; continue; }
            if (*P == ' ') continue;
            if (Way.Num() > 1)
            {
                L.Tube(Way, R, 5, Ink);
                for (const FVector& End : {Way[0], Way.Last()}) F.Ball(End, FVector(R, R, R), 5, 3, Ink);
            }
            Way.Reset();
            if (!*P) break;
        }
    }
}

// A row of kerb stones where the yard meets the pavement.
void FSite::Kerb(double S0, double S1, double D, uint32 Hex)
{
    const int32 Many = FMath::Max(1, FMath::RoundToInt32((S1 - S0) / 200.));
    for (int32 I = 0; I < Many; ++I)
    {
        const double A = FMath::Lerp(S0, S1, double(I) / Many), B = FMath::Lerp(S0, S1, double(I + 1) / Many);
        L.Box(FVector((A + B) * .5, D, Ground + 4.), FVector((B - A) * .5 - .4, 8.5, 9.), Of(E::Plaster, Hex, .7f), 2.);
    }
    Solid(FVector((S0 + S1) * .5, D, Ground), FVector((S1 - S0) * .5, 8.5, 13.));
}

void FSite::LowWall(double S0, double S1, double D, double High, uint32 Hex, uint32 Top)
{
    L.Box(FVector((S0 + S1) * .5, D, (High + Ground) * .5 - 10.), FVector((S1 - S0) * .5, 9., (High - Ground) * .5 + 10.), Of(E::Plaster, Hex, .9f), 1.5);
    L.Box(FVector((S0 + S1) * .5, D, High + 3.), FVector((S1 - S0) * .5 + 2., 12.5, 4.), Of(E::Plaster, Top), 2.);
    Solid(FVector((S0 + S1) * .5, D, High * .5), FVector((S1 - S0) * .5, 10., High * .5 + 7.));
}

// Blocks one can look through, between a foot and a cap, as every other motel here has them.
void FSite::Breeze(double S0, double S1, double D, uint32 Hex)
{
    constexpr double Foot = 16., Cell = 44., Top = Foot + Cell;
    const FPalmYardInk Wall = Of(E::Plaster, Hex, .9f), Grille = Of(E::Plaster, Chalk, .5f);
    L.Box(FVector((S0 + S1) * .5, D, (Foot + Ground) * .5 - 8.), FVector((S1 - S0) * .5, 9., (Foot - Ground) * .5 + 8.), Wall, 1.5);
    L.Box(FVector((S0 + S1) * .5, D, Top + 4.), FVector((S1 - S0) * .5 + 2., 12., 4.5), Of(E::Plaster, Hex), 2.);
    const int32 Posts = FMath::Max(1, FMath::RoundToInt32((S1 - S0) / 240.));
    for (int32 I = 0; I <= Posts; ++I) L.Box(FVector(FMath::Lerp(S0, S1, double(I) / Posts), D, Foot + 22.), FVector(10., 10.5, 30.), Of(E::Plaster, Hex, .3f), 1.5);
    const int32 Cells = FMath::Max(1, FMath::RoundToInt32((S1 - S0) / Cell));
    const double Wide = (S1 - S0) / Cells;
    for (int32 I = 0; I < Cells; ++I)
    {
        const double X = S0 + Wide * (I + .5), H = Wide * .5, M = Foot + Cell * .5, V = Cell * .5;
        const FVector P[4] = {FVector(X, D, M + V), FVector(X + H, D, M), FVector(X, D, M - V), FVector(X - H, D, M)};
        for (int32 K = 0; K < 4; ++K) L.Beam(P[K], P[(K + 1) % 4], 6., 2.4, Grille, 0., FVector(0., 1., 0.));
        L.Box(FVector(X + H, D, M), FVector(1.6, 6.5, V), Grille, 0.);
    }
    Solid(FVector((S0 + S1) * .5, D, Top * .5), FVector((S1 - S0) * .5, 10., Top * .5 + 8.));
}

// Its head is at the far end.
void FSite::Lounger(double X, double Y, double Turn, uint32 Hex)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Deck), Turn);
    const FPalmYardInk Frame = Of(E::Plastic, Chalk), Cloth[2] = {Of(E::Cloth, Hex), Of(E::Cloth, Chalk)};
    constexpr double Rise = 37. * UE_DOUBLE_PI / 180.;
    const FVector Hinge(0., 42., 27.), Back(0., FMath::Cos(Rise), FMath::Sin(Rise)), Face(0., -FMath::Sin(Rise), FMath::Cos(Rise));
    for (const double Side : {-1., 1.})
    {
        L.Beam(FVector(31. * Side, -96., 25.), FVector(31. * Side, 60., 25.), 1.7, 2.3, Frame, .7);
        L.Beam(Hinge + FVector(31. * Side, 0., 0.), Hinge + FVector(31. * Side, 0., 0.) + Back * 70., 1.7, 2.3, Frame, .7);
        for (const double At : {-84., 30.}) L.Beam(FVector(31. * Side, At, 24.), FVector(33. * Side, At + 5., 0.), 1.7, 1.7, Frame, .5);
        F.Beam(FVector(31. * Side, 60., 25.), Hinge + FVector(31. * Side, 0., 0.) + Back * 44., 1.1, 1.1, Frame, .3);
    }
    F.Beam(FVector(-31., -95., 25.), FVector(31., -95., 25.), 1.7, 2.3, Frame, .5);
    for (int32 I = 0; I < 6; ++I) L.Box(FVector(0., -83. + 22. * I, 30.5), FVector(29.5, 11.2, 4.), Cloth[I % 2], 2.4);
    for (int32 I = 0; I < 3; ++I) L.Block(Hinge + Back * (12. + 22. * I) + Face * 4.5, FVector(1., 0., 0.), Back, Face, FVector(29.5, 11.2, 4.), Cloth[I % 2], 2.4);
    L.Block(Hinge + Back * 57. + Face * 11., FVector(1., 0., 0.), Back, Face, FVector(20., 9., 4.5), Cloth[1], 3.8);
    Solid(FVector(0., -10., 18.), FVector(33., 85., 18.));
    Move(Was);
}

void FSite::Parasol(double X, double Y, uint32 Hex, uint32 Other)
{
    const FVector Foot(X, Y, Deck);
    constexpr int32 Ribs = 8;
    constexpr double Wide = 152., Top = 252.;
    const FVector2D Base[] = {{27., 0.}, {27., 5.}, {24., 8.}, {4., 10.}, {4., 22.}, {0., 22.}};
    L.Lathe(Foot, Base, 16, Of(E::Plaster, Stone));
    L.Pipe(Foot + FVector(0., 0., 8.), Foot + FVector(0., 0., Top - 3.), 2.1, 2.1, 8, Of(E::Wood, 0xC99B66), false);
    const double Out[] = {3., Wide * .5, Wide}, Up[] = {Top, Top - 15., Top - 42.};
    for (int32 I = 0; I < Ribs; ++I)
    {
        const double A0 = UE_DOUBLE_TWO_PI * I / Ribs, A1 = UE_DOUBLE_TWO_PI * (I + 1) / Ribs, Am = (A0 + A1) * .5;
        const auto At = [&Foot](double A, double R, double Z) { return Foot + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, Z); };
        const FPalmYardInk Its = Of(E::Cloth, I % 2 ? Hex : Other);
        for (int32 K = 0; K < 2; ++K)
        {
            // It hangs a little between its ribs.
            const double Sag0 = K ? 3. : 0., Sag1 = K ? 7. : 3.;
            L.Sheet(At(A0, Out[K], Up[K]), At(Am, Out[K] * .955, Up[K] - Sag0), At(Am, Out[K + 1] * .955, Up[K + 1] - Sag1), At(A0, Out[K + 1], Up[K + 1]), Its);
            L.Sheet(At(Am, Out[K] * .955, Up[K] - Sag0), At(A1, Out[K], Up[K]), At(A1, Out[K + 1], Up[K + 1]), At(Am, Out[K + 1] * .955, Up[K + 1] - Sag1), Its);
        }
        L.Sheet(At(A0, Wide, Up[2]), At(Am, Wide * .955, Up[2] - 7.), At(Am, Wide * .96, Up[2] - 25.), At(A0, Wide * 1.005, Up[2] - 13.), Its);
        L.Sheet(At(Am, Wide * .955, Up[2] - 7.), At(A1, Wide, Up[2]), At(A1, Wide * 1.005, Up[2] - 13.), At(Am, Wide * .96, Up[2] - 25.), Its);
        F.Pipe(At(A0, 3., Top - 3.), At(A0, Wide * .99, Up[2] - 2.), .7, .7, 4, Of(E::Metal, Steel), false);
        F.Pipe(At(A0, 3., Top - 62.), At(A0, Wide * .52, Up[1] - 4.), .6, .6, 4, Of(E::Metal, Steel), false);
    }
    L.Ball(Foot + FVector(0., 0., Top + 4.), FVector(4., 4., 5.), 8, 6, Of(E::Enamel, Hex));
    Solid(Foot + FVector(0., 0., 110.), FVector(6., 6., 110.));
}

void FSite::Table(double X, double Y)
{
    const FVector Foot(X, Y, Deck);
    const FVector2D Outline[] = {{16., 0.}, {15., 2.}, {3., 4.}, {2.4, 38.}, {6., 41.}, {23., 42.}, {24., 43.5}, {23., 45.}, {0., 45.}};
    L.Lathe(Foot, Outline, 16, Of(E::Enamel, Chalk));
    // Two drinks and a book.
    const FVector2D Glass[] = {{2.6, 0.}, {3.6, 11.}, {3.3, 11.}, {0., 9.5}};
    F.Lathe(Foot + FVector(-9., 4., 45.), Glass, 10, Of(E::Plastic, 0xF2803C));
    F.Lathe(Foot + FVector(4., -11., 45.), Glass, 10, Of(E::Plastic, 0xE8546E));
    F.Pipe(Foot + FVector(-9., 4., 52.), Foot + FVector(-4., 7., 63.), .35, .35, 5, Of(E::Plastic, Lemon));
    F.Pipe(Foot + FVector(4., -11., 52.), Foot + FVector(1., -7., 63.), .35, .35, 5, Of(E::Plastic, Teal));
    F.Block(Foot + FVector(9., 8., 46.4), FVector(.8, .6, 0.), FVector(-.6, .8, 0.), FVector(0., 0., 1.), FVector(9., 6.5, 1.3), Of(E::Plastic, Sky), .4);
}

// A bathing tent in stripes; its open side looks towards the street.
void FSite::Tent(double X, double Y, double Turn, uint32 Hex)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    constexpr double W = 112., D = 100., High = 214., Peak = 300.;
    const FPalmYardInk Cloth[2] = {Of(E::Cloth, Hex, .5f), Of(E::Cloth, Chalk, .5f)}, Pole = Of(E::Enamel, Chalk);
    L.Box(FVector(0., 0., 3.), FVector(W + 6., D + 6., 6.), Of(E::Wood, Timber, .4f), 1.5);
    for (const double Sx : {-1., 1.}) for (const double Sy : {-1., 1.}) L.Pipe(FVector(W * Sx, D * Sy, 0.), FVector(W * Sx, D * Sy, High), 3., 3., 8, Pole);
    constexpr int32 Bars = 8;
    const auto Side = [&](const FVector& From, const FVector& To, bool bInside)
    {
        for (int32 I = 0; I < Bars; ++I)
        {
            // Every stripe is a fold of its own.
            const FVector A = FMath::Lerp(From, To, double(I) / Bars), B = FMath::Lerp(From, To, double(I + 1) / Bars), In = bInside && I % 2 ? FVector(0., -3., 0.) : FVector::ZeroVector;
            L.Sheet(A + FVector(0., 0., High) + In, B + FVector(0., 0., High), B + FVector(0., 0., 9.), A + FVector(0., 0., 9.) + In, Cloth[I % 2]);
        }
    };
    Side(FVector(-W, D, 0.), FVector(W, D, 0.), true);
    Side(FVector(-W, D, 0.), FVector(-W, -D, 0.), false);
    Side(FVector(W, D, 0.), FVector(W, -D, 0.), false);
    const FVector Round[4] = {FVector(-W - 8., -D - 8., High), FVector(W + 8., -D - 8., High), FVector(W + 8., D + 8., High), FVector(-W - 8., D + 8., High)}, Tip(0., 0., Peak);
    for (int32 K = 0; K < 4; ++K)
        for (int32 I = 0; I < Bars; ++I)
        {
            const FVector A = FMath::Lerp(Round[K], Round[(K + 1) % 4], double(I) / Bars), B = FMath::Lerp(Round[K], Round[(K + 1) % 4], double(I + 1) / Bars), Low(0., 0., -20.);
            L.Leaf(Tip, B, A, Cloth[I % 2]);
            L.Sheet(A, B, B + FMath::Lerp(Low, FVector::ZeroVector, .35), A + FMath::Lerp(Low, FVector::ZeroVector, .35), Cloth[I % 2]);
            L.Leaf(A + Low * .65, B + Low * .65, (A + B) * .5 + Low * 1.25, Cloth[I % 2]);
        }
    L.Ball(Tip + FVector(0., 0., 3.), FVector(5., 5., 6.), 8, 6, Of(E::Enamel, Lemon));
    // The curtains are tied up at the front, and there is a bench inside.
    for (const double Sx : {-1., 1.})
        for (int32 I = 0; I < 3; ++I)
        {
            const double A = W - 4. - 9. * I, B = A - 9.;
            L.Sheet(FVector(A * Sx, -D, High), FVector(B * Sx, -D - 4., High), FVector((W - 6. - 4. * I) * Sx, -D - 5., 110.), FVector((W - 2. - 4. * I) * Sx, -D, 110.), Cloth[I % 2]);
            L.Sheet(FVector((W - 2. - 4. * I) * Sx, -D, 110.), FVector((W - 6. - 4. * I) * Sx, -D - 5., 110.), FVector((W - 12. - 8. * I) * Sx, -D - 6., 14.), FVector((W - 4. - 8. * I) * Sx, -D, 14.), Cloth[I % 2]);
        }
    L.Box(FVector(0., 52., 27.), FVector(86., 34., 18.), Of(E::Wood, Bamboo), 1.5);
    L.Box(FVector(0., 50., 51.), FVector(84., 33., 6.), Of(E::Cloth, Chalk), 3.);
    for (const double Sx : {-52., 0., 52.}) L.Block(FVector(Sx, 82., 76.), FVector(1., 0., 0.), FVector(0., .94, .34), FVector(0., -.34, .94), FVector(24., 6., 21.), Of(E::Cloth, Sx == 0. ? Chalk : Hex), 4.);
    Solid(FVector(0., D, 105.), FVector(W, 5., 105.));
    Solid(FVector(W, 0., 105.), FVector(5., D, 105.));
    Solid(FVector(-W, 0., 105.), FVector(5., D, 105.));
    Solid(FVector(0., 52., 24.), FVector(86., 34., 24.));
    Move(Was);
}

// Drinks under a roof of palm straw.
void FSite::Bar(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Deck), Turn);
    constexpr double W = 160., D = 95.;
    for (const double Sx : {-1., 1.}) for (const double Sy : {-1., 1.}) L.Pipe(FVector(W * Sx, D * Sy, 0.), FVector(W * Sx, D * Sy, 232.), 6.5, 5.5, 9, Of(E::Wood, 0x7A5433, .4f));
    for (int32 I = 0; I < 21; ++I) L.Pipe(FVector(-W + 16. * I, -56., 2.), FVector(-W + 16. * I, -56., 102.), 7.4, 7.4, 8, Of(E::Wood, I % 2 ? Bamboo : 0xBE9554, .4f), false);
    L.Box(FVector(0., -56., 106.), FVector(W + 14., 30., 4.), Of(E::Wood, 0x8E5B34), 2.);
    L.Box(FVector(0., 84., 60.), FVector(W - 10., 14., 60.), Of(E::Wood, Timber, .4f), 1.5);
    L.Box(FVector(0., 84., 158.), FVector(W - 10., 12., 2.), Of(E::Wood, Timber), .8);
    const uint32 Bottles[] = {0x2F7D4F, 0xB5522B, 0xE9C46A, 0x2A6F97, 0xD9D4C8, 0x8C2F39, 0xF2803C};
    for (int32 I = 0; I < 18; ++I)
    {
        const double H = Luck.FRandRange(20.f, 30.f), R = Luck.FRandRange(3.f, 4.2f);
        const FVector2D Outline[] = {{R, 0.}, {R, H * .58}, {R * .38, H * .74}, {R * .38, H}, {0., H}};
        F.Lathe(FVector(-138. + 16.2 * I + Luck.FRandRange(-2.f, 2.f), 84., I % 2 ? 120. : 160.), Outline, 8, Of(E::Plastic, Bottles[Luck.RandHelper(7)]));
    }
    // Four coats of straw over each other, and none is cut straight.
    const uint32 Straw[] = {0xB39B74, 0x9F8760, 0xC4AE8A, 0x8C744E};      // grey with age; in the sun a yellow one is plastic
    for (int32 Coat = 0; Coat < 5; ++Coat)
    {
        const double K0 = 1. - Coat * .2, K1 = FMath::Max(0., K0 - .34), Low = 212. + Coat * 24., High = Low + 42.;
        const auto Round = [&](double At, double K, double Z)
        {
            // Once round the roof: At from 0 to 4, a side for each.
            const int32 Which = FMath::FloorToInt32(At) % 4;
            const double T = At - FMath::FloorToInt32(At), Hw = (W + 46.) * K + 6., Hd = (D + 46.) * K;
            const FVector C[5] = {FVector(-Hw, -Hd, Z), FVector(Hw, -Hd, Z), FVector(Hw, Hd, Z), FVector(-Hw, Hd, Z), FVector(-Hw, -Hd, Z)};
            return FMath::Lerp(C[Which], C[Which + 1], T);
        };
        constexpr int32 Many = 60;
        double Drop = 0., Reach = 1.;
        for (int32 I = 0; I < Many; ++I)
        {
            const double A = 4. * I / Many, B = 4. * (I + 1) / Many, Drop1 = Luck.FRandRange(-3.f, 11.f), Reach1 = Luck.FRandRange(.98f, 1.05f);
            L.Sheet(Round(A, K1, High), Round(B - 1.e-6, K1, High), Round(B - 1.e-6, K0 * Reach1, Low - Drop1), Round(A, K0 * Reach, Low - Drop), Of(E::Leaf, Straw[Luck.RandHelper(4)]));
            Drop = Luck.FRandRange(-3.f, 11.f);
            Reach = Luck.FRandRange(.98f, 1.05f);
        }
    }
    const FVector2D Stool[] = {{17., 0.}, {16., 2.}, {2.6, 4.}, {2.6, 66.}, {15., 69.}, {17.5, 73.}, {15., 77.}, {0., 78.}};
    for (const double At : {-110., -37., 37., 110.}) L.Lathe(FVector(At, -116., 0.), Stool, 14, Of(E::Enamel, At < -80. || At > 80. ? Coral : Teal));
    for (const double At : {-90., 0., 90.}) F.Ball(FVector(At, -60., 196.), FVector(8., 8., 9.), 10, 7, Of(E::Lamp, 0xFFD9A0));
    Solid(FVector(0., -56., 55.), FVector(W + 14., 30., 55.));
    Solid(FVector(0., 84., 80.), FVector(W, 14., 80.));
    Plan.Lights.Add({Place(FVector(0., -10., 186.)), Place(FVector(0., -10., 186.)), 0xFFBE78, 20., 640.});
    Move(Was);
}

// The sign of the motel: three bright boards on a mast, their words in lit tubes, and a star that shines at night.
void FSite::Star(double X, double Y)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground));
    const FPalmYardInk Mast = Of(E::Enamel, Chalk, .4f);
    L.Box(FVector(0., 0., 14.), FVector(70., 34., 16.), Of(E::Plaster, Rose, .8f), 2.5);
    L.Beam(FVector(-34., 0., 20.), FVector(-34., 0., 470.), 6., 6., Mast, 1.4, FVector(0., 1., 0.));
    L.Beam(FVector(30., 0., 20.), FVector(30., 0., 400.), 6., 6., Mast, 1.4, FVector(0., 1., 0.));
    const struct { double X, Z, Turn, HalfWide, HalfHigh; uint32 Hex; const char* Text; double Wide, High, R; uint32 Tube; } Boards[] = {
        {6., 345., -7., 104., 38., Teal, "MOTEL", 24., 38., 2.1, 0xE5304E}, {-22., 262., 5., 82., 30., Coral, "POOL", 21., 27., 1.7, 0x1397AE}, {16., 200., -3., 62., 20., Lemon, "VACANCY", 9., 11., .75, 0xE5304E}};
    for (const auto& B : Boards)
    {
        const double A = B.Turn * UE_DOUBLE_PI / 180.;
        const FVector U(FMath::Cos(A), 0., FMath::Sin(A)), V(-FMath::Sin(A), 0., FMath::Cos(A)), Mid(B.X, 0., B.Z);
        L.Block(Mid, U, FVector(0., 1., 0.), V, FVector(B.HalfWide, 11., B.HalfHigh), Of(E::Enamel, B.Hex), 3.);
        // A rim of lamps, and tubes on a cream field; both sides are read from left to right.
        for (const double Side : {-1., 1.})
        {
            L.Block(Mid + FVector(0., 12. * Side, 0.), U, FVector(0., 1., 0.), V, FVector(B.HalfWide - 13., 1.2, B.HalfHigh - 11.), Of(E::Plastic, Cream), .5);
            const double Right = Lot.Hand * Side;
            Word(B.Text, Mid + FVector(0., (14.6 + B.R) * Side, 0.), U * Right, V, B.Wide, B.High, B.R, Of(E::Lamp, B.Tube));
            const int32 Many = FMath::RoundToInt32(B.HalfWide * 2. / 15.);
            for (int32 I = 0; I < Many; ++I)
                for (const double Up : {-1., 1.}) L.Ball(Mid + U * (B.HalfWide * (2. * (I + .5) / Many - 1.)) + V * ((B.HalfHigh - 5.5) * Up) + FVector(0., 12. * Side, 0.), FVector(2.4, 2.4, 2.4), 6, 3, Of(E::Lamp, 0xFFE2A8));
        }
    }
    // A star on top, of deep colours: a pale one is a white blot at night.
    const FVector Mid(-34., 0., 486.);
    L.Ball(Mid, FVector(15., 15., 15.), 12, 8, Of(E::Lamp, 0xDB8E1C));
    for (int32 I = 0; I < 14; ++I)
    {
        const double A = UE_DOUBLE_TWO_PI * I / 14., R = I % 2 ? 44. : 66.;
        const FVector Way(FMath::Cos(A), 0., FMath::Sin(A));
        L.Pipe(Mid + Way * 10., Mid + Way * R, 4., .3, 6, Of(E::Lamp, I % 2 ? 0xE0506A : 0xDB8E1C), false);
    }
    Solid(FVector(0., 0., 16.), FVector(70., 34., 18.));
    Solid(FVector(0., 0., 210.), FVector(40., 7., 210.));
    Move(Was);
}

void FSite::Bollard(double X, double Y)
{
    const FVector2D Post[] = {{6., 0.}, {6., 38.}, {4.6, 39.}}, Glass[] = {{4.4, 39.}, {4.8, 41.}, {4.8, 49.}, {4.4, 51.}}, Cap[] = {{7., 51.}, {7.4, 53.}, {5., 56.}, {0., 57.}};
    L.Lathe(FVector(X, Y, Deck), Post, 10, Of(E::Enamel, Chalk, .4f));
    L.Lathe(FVector(X, Y, Deck), Glass, 10, Of(E::Lamp, 0xFFDDA6));
    L.Lathe(FVector(X, Y, Deck), Cap, 10, Of(E::Enamel, Chalk));
}

// A low box of plaster with something green in it.
void FSite::Planter(double X, double Y, double Turn, double HalfLong, double HalfWide, uint32 Hex)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    constexpr double High = 44.;
    const FPalmYardInk Wall = Of(E::Plaster, Hex, .9f), Cap = Of(E::Plaster, Chalk);
    for (const double Side : {-1., 1.})
    {
        L.Box(FVector(0., HalfWide * Side, High * .5 - 4.), FVector(HalfLong + 7., 7., High * .5 + 4.), Wall, 1.5);
        L.Box(FVector(HalfLong * Side, 0., High * .5 - 4.), FVector(7., HalfWide - 6., High * .5 + 4.), Wall, 1.5);
        L.Box(FVector(0., HalfWide * Side, High + 2.5), FVector(HalfLong + 10., 10., 3.), Cap, 1.8);
        L.Box(FVector(HalfLong * Side, 0., High + 2.5), FVector(10., HalfWide - 9., 3.), Cap, 1.8);
    }
    const FVector2D Bed[] = {{-HalfLong, -HalfWide}, {HalfLong, -HalfWide}, {HalfLong, HalfWide}, {-HalfLong, HalfWide}};
    L.Patch(Bed, High - 7., Laid(E::Soil));
    const double A = Turn * UE_DOUBLE_PI / 180.;
    const int32 Many = FMath::Max(2, FMath::RoundToInt32(HalfLong / 46.));
    for (int32 I = 0; I < Many; ++I)
    {
        const double Px = FMath::Lerp(-HalfLong, HalfLong, (I + .5) / Many) + Luck.FRandRange(-8.f, 8.f), Py = Luck.FRandRange(-.3f, .3f) * HalfWide;
        Plant(X + Px * FMath::Cos(A) - Py * FMath::Sin(A), Y + Px * FMath::Sin(A) + Py * FMath::Cos(A), Ground + High - 8., Luck.FRandRange(58.f, 92.f));
    }
    const uint32 Petals[] = {0xF0567F, 0xF6D968, 0xF58B45, 0xF7F2EA, 0xB765C9};
    const uint32 Bloom = Petals[Luck.RandHelper(5)];
    for (int32 I = 0; I < Many * 7; ++I)
    {
        const FVector At(Luck.FRandRange(-.94f, .94f) * HalfLong, Luck.FRandRange(-.8f, .8f) * HalfWide, High + Luck.FRandRange(-1.f, 13.f));
        const double R = Luck.FRandRange(2.6f, 4.6f);
        F.Ball(At, FVector(R, R, R * .7), 6, 4, Of(E::Leaf, I % 4 ? Bloom : Petals[Luck.RandHelper(5)]));
        F.Leaf(At + FVector(0., 0., -1.), At + FVector(-4., 3., -12.), At + FVector(4., -3., -12.), Of(E::Leaf, Moss));
    }
    Solid(FVector(0., 0., High * .5), FVector(HalfLong + 8., HalfWide + 8., High * .5 + 3.));
    Move(Was);
}

// A ring of soft stuff, every other part of it white.
void FSite::Ring(const FVector& Middle, const FVector& U, const FVector& V, double Wide, double R, int32 Parts, uint32 Hex)
{
    for (int32 I = 0; I < Parts; ++I)
    {
        TArray<FVector> Way;
        for (int32 K = 0; K <= 3; ++K) { const double A = UE_DOUBLE_TWO_PI * (I + K / 3.) / Parts; Way.Add(Middle + U * (FMath::Cos(A) * Wide) + V * (FMath::Sin(A) * Wide)); }
        L.Tube(Way, R, R > 10. ? 12 : 8, Of(E::Plastic, I % 2 ? Hex : Chalk));
    }
}

// The deck with its hole, the rim, and what stands by the water. The water itself is a mesh of its own.
void FSite::Basin(double X, double Y)
{
    Plan.Pool = FVector(X, Y, Water);
    Plan.bPool = true;
    constexpr int32 Round = 72;
    constexpr double HalfLong = 1370., HalfWide = 1080., Corner = 260.;
    const auto Put = [X, Y](TArray<FVector2D> Way) { for (FVector2D& P : Way) P = P + FVector2D(X, Y); return Way; };
    const TArray<FVector2D> Edge = Put(Plan.Basin.Rim(0., Round)), Out = Put(Plan.Basin.Rim(32., Round));
    TArray<FVector2D> Far;
    for (const FVector2D& P : Edge)
    {
        // Where a ray from the middle leaves the deck, a rectangle with round corners.
        const FVector2D Way = (P - FVector2D(X, Y)).GetSafeNormal();
        double Low = 0., High = 4000.;
        for (int32 I = 0; I < 30; ++I)
        {
            const double M = (Low + High) * .5, Qx = FMath::Max(FMath::Abs(Way.X * M) - HalfLong + Corner, 0.), Qy = FMath::Max(FMath::Abs(Way.Y * M) - HalfWide + Corner, 0.);
            const bool bIn = FMath::Abs(Way.X * M) < HalfLong && FMath::Abs(Way.Y * M) < HalfWide && Qx * Qx + Qy * Qy < Corner * Corner;
            (bIn ? Low : High) = M;
        }
        Far.Add(FVector2D(X, Y) + Way * Low);
    }
    // Of the colour of sand: a white one is a blot in the sun, and what stands on it is speckled with its light.
    L.Band(Out, Far, Deck, Laid(E::Slabs, 0xDCB18D, .62f));
    L.Skirt(Far, Ground - 6., Deck, Of(E::Plaster, Rose, .8f), true);
    // Two stripes round the pool, so that its shape is seen from far above.
    L.Band(Put(Plan.Basin.Rim(64., Round)), Put(Plan.Basin.Rim(112., Round)), Deck + .3, Laid(E::Slabs, Coral, .82f));
    L.Band(Put(Plan.Basin.Rim(126., Round)), Put(Plan.Basin.Rim(142., Round)), Deck + .3, Laid(E::Slabs, Teal, .85f));
    // The rim is rounded; under it runs the row of tiles down to the water.
    const FPalmYardInk Coping = Of(E::Plaster, Chalk);
    L.Band(Put(Plan.Basin.Rim(3., Round)), Put(Plan.Basin.Rim(29., Round)), Deck + 3., Coping);
    TArray<FVector2D> In3 = Put(Plan.Basin.Rim(3., Round)), Out29 = Put(Plan.Basin.Rim(29., Round)), Edge0 = Edge;
    L.Skirt(Out29, Deck + 1.2, Deck + 3., Coping, true);
    L.Skirt(Out, Deck - 1., Deck + 1.4, Coping, true);
    L.Band(Out29, Out, Deck + 1.3, Coping);
    const auto Turn = [](TArray<FVector2D> Way) { TArray<FVector2D> Back; for (int32 I = Way.Num() - 1; I >= 0; --I) Back.Add(Way[I]); return Back; };
    L.Skirt(Turn(In3), Deck + 1.2, Deck + 3., Coping, true);
    L.Band(Edge0, In3, Deck + 1.3, Coping);
    L.Skirt(Turn(Edge0), Deck - 1.5, Deck + 1.4, Coping, true);
    L.Skirt(Turn(Put(Plan.Basin.Rim(1.5, Round))), Water - 6., Deck - 1., Of(E::Enamel, 0x2B8FB5), true);

    // Rails down into the water, on the side towards the street.
    const auto Wall = [this, X, Y](double Degrees, double Wider)
    {
        const double A = Degrees * UE_DOUBLE_PI / 180.;
        double Low = 0., High = 1200.;
        for (int32 I = 0; I < 30; ++I) { const double M = (Low + High) * .5; (Plan.Basin.Out(FMath::Cos(A) * M, 60. + FMath::Sin(A) * M) < Wider ? Low : High) = M; }
        return FVector2D(X + FMath::Cos(A) * Low, Y + 60. + FMath::Sin(A) * Low);
    };
    for (const double At : {-128., -121.})
    {
        const FVector2D Rim0 = Wall(At, 0.), Out0 = Wall(At, 10.), Way2 = (Rim0 - Out0).GetSafeNormal();
        TArray<FVector> Bent;
        const FVector2D Reach[] = {{-44., 0.}, {-44., 52.}, {-38., 70.}, {-24., 80.}, {-6., 80.}, {8., 72.}, {14., 56.}, {14., -12.}};
        for (const FVector2D& R : Reach) Bent.Add(FVector(Rim0.X + Way2.X * R.X, Rim0.Y + Way2.Y * R.X, Deck + R.Y));
        L.Tube(Bent, 2.1, 9, Of(E::Metal, 0xDDE2E6));
    }
    // A springboard over the deep end.
    const FVector2D Deep = Wall(-4., 0.);
    L.Box(FVector(Deep.X + 92., Deep.Y, Deck + 17.), FVector(34., 24., 17.), Of(E::Plaster, Chalk, .4f), 2.);
    L.Beam(FVector(Deep.X + 176., Deep.Y, Deck + 40.), FVector(Deep.X - 92., Deep.Y, Deck + 46.), 23., 2.6, Of(E::Enamel, Sky), 1.2);
    for (const double Side : {-1., 1.})
    {
        const FVector Rail[] = {FVector(Deep.X + 168., Deep.Y + 27. * Side, Deck), FVector(Deep.X + 168., Deep.Y + 27. * Side, Deck + 112.), FVector(Deep.X + 158., Deep.Y + 27. * Side, Deck + 122.),
            FVector(Deep.X + 42., Deep.Y + 27. * Side, Deck + 122.), FVector(Deep.X + 32., Deep.Y + 27. * Side, Deck + 112.), FVector(Deep.X + 32., Deep.Y + 27. * Side, Deck)};
        L.Tube(Rail, 1.9, 8, Of(E::Metal, 0xDDE2E6));
    }
    // A ring to throw, on its post; another one and an airbed drift on the water, and that is how one knows from far off what the blue shape is.
    const FVector Post(X - 760., Y + 380., Deck);
    L.Pipe(Post, Post + FVector(0., 0., 150.), 3.4, 3.4, 8, Of(E::Enamel, Chalk, .3f));
    Ring(Post + FVector(0., -9., 118.), FVector(1., 0., 0.), FVector(0., 0., 1.), 31., 6.5, 8, 0xE5483F);
    Ring(FVector(X - 285., Y - 70., Water + 6.), FVector(1., 0., .03), FVector(0., 1., -.02), 45., 14., 10, 0xF27CA6);
    const FVector Bed(X + 265., Y + 125., Water + 5.), Along = FVector(.86, .51, .012).GetSafeNormal(), Across = FVector(-.51, .86, 0.).GetSafeNormal(), Up = FVector::CrossProduct(Along, Across);
    for (int32 I = 0; I < 5; ++I) L.Block(Bed + Across * (17.5 * (I - 2)), Along, Across, Up, FVector(76., 8.6, 6.5), Of(E::Plastic, I % 2 ? Chalk : 0xF9CF45), 5.);
    L.Block(Bed + Along * 88., Across, Along, Up, FVector(43., 15., 10.), Of(E::Plastic, 0xF9CF45), 7.);

    // What one stands on: strips along the street, narrow ones by the water and at the round corners, each up to the edge, and the bottom of the pool. That lies as far under the
    // water as in the other pools of the city (PalmMapBeachEdges.cpp): whoever has got in is out again with one jump.
    constexpr double Shore = 680., Bow = HalfLong - Corner, Knee = 60.;
    for (double S = -HalfLong, Strip = 0.; S < HalfLong - 1.; S += Strip)
    {
        const double At = FMath::Abs(S + 1.);
        Strip = At < Shore ? Shore / 17. : At < Bow ? (Bow - Shore) / 4. : Corner / 6.;
        const double M = S + Strip * .5, Qx = FMath::Max(FMath::Abs(M) - HalfLong + Corner, 0.), Wide = HalfWide - Corner + FMath::Sqrt(FMath::Max(0., Corner * Corner - Qx * Qx));
        double Near = 0., Beyond = 0.;
        bool bWet = false;
        for (double D = -600.; D < 700.; D += 10.) if (Plan.Basin.Out(M, D) < 0.) { if (!bWet) Near = D; bWet = true; Beyond = D + 10.; }
        const auto Slab = [&](double D0, double D1, double Top) { Plan.Solids.Add({FVector(X + M, Y + (D0 + D1) * .5, Top - 30.), FVector(Strip * .5, (D1 - D0) * .5, 30.)}); };
        if (!bWet) { Slab(-Wide, Wide, Deck); continue; }
        Slab(-Wide, Near, Deck);
        Slab(Beyond, Wide, Deck);
        Slab(Near, Beyond, Water - Knee);
    }
}

// A lamp on a mast; its heads look along its own first way.
void FSite::Mast(double X, double Y, double Turn, double High, int32 Heads, bool bLit)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    const FPalmYardInk Paint = Of(E::Enamel, 0x8E9799, .5f);
    L.Box(FVector(0., 0., 16.), FVector(22., 22., 20.), Of(E::Plaster, Stone, .7f), 2.5);
    L.Pipe(FVector(0., 0., 34.), FVector(0., 0., High), 8.5, 5.2, 10, Paint);
    for (int32 I = 0; I < 4; ++I) F.Pipe(FVector(I & 1 ? 11. : -11., I & 2 ? 11. : -11., 35.), FVector(I & 1 ? 11. : -11., I & 2 ? 11. : -11., 40.), 1.7, 1.7, 6, Of(E::Metal, Steel));
    for (int32 I = 0; I < Heads; ++I)
    {
        const double Side = Heads == 1 ? 0. : I ? 62. : -62.;
        if (Heads == 1) L.Pipe(FVector(0., 0., High - 12.), FVector(92., 0., High + 6.), 3.4, 3., 8, Paint);
        else if (I == 0) L.Pipe(FVector(0., -80., High - 6.), FVector(0., 80., High - 6.), 3.4, 3.4, 8, Paint);
        const FVector Head(Heads == 1 ? 118. : 14., Side, Heads == 1 ? High + 8. : High + 6.);
        const FVector U = Heads == 1 ? FVector(1., 0., .05).GetSafeNormal() : FVector(.8, 0., -.6), V = FVector(0., 1., 0.), N = FVector::CrossProduct(U, V);
        L.Block(Head, U, V, N, FVector(34., 17., 6.), Paint, 2.5);
        const FVector Low = Head - N * 6.4;
        L.Quad(Low - U * 28. + V * 13., Low + U * 28. + V * 13., Low + U * 28. - V * 13., Low - U * 28. - V * 13., Of(E::Lamp, 0xFFE9C4));
    }
    Solid(FVector(0., 0., 150.), FVector(12., 12., 150.));
    if (bLit) Plan.Lights.Add({Place(FVector(Heads == 1 ? 118. : 20., 0., High - 10.)), Place(FVector(Heads == 1 ? 130. : 640., 0., 0.)), 0xFFE9C4, Heads == 1 ? 260. : 480., 2200.});
    Move(Was);
}

// Pennants on a cord that hangs between two places; large, for a whole row that comes out of nothing is seen from far.
void FSite::Flags(const FVector& From, const FVector& To, double Sag)
{
    const uint32 Hues[] = {Coral, Chalk, Lemon, Teal, Rose, Chalk, Sky};
    const auto Cord = [&](double T) { return FMath::Lerp(From, To, T) - FVector(0., 0., Sag * 4. * T * (1. - T)); };
    const double Long = (To - From).Size();
    TArray<FVector> Way;
    for (int32 I = 0; I <= 14; ++I) Way.Add(Cord(I / 14.));
    L.Tube(Way, .55, 4, Of(E::Plastic, Chalk));
    const int32 Many = FMath::FloorToInt32(Long / 44.);
    for (int32 I = 1; I < Many; ++I)
    {
        const FVector A = Cord((I - .29) / Many), B = Cord((I + .29) / Many), Side = FVector(From.Y - To.Y, To.X - From.X, 0.).GetSafeNormal();
        L.Leaf(A, B, (A + B) * .5 + Side * Luck.FRandRange(-9.f, 9.f) - FVector(0., 0., 33.), Of(E::Cloth, Hues[I % 7]));
    }
}

// Posts, rails and the wire between them.
void FSite::Wire(const FVector2D& From, const FVector2D& To, double High)
{
    const double Long = (To - From).Size();
    const int32 Many = FMath::Max(1, FMath::RoundToInt32(Long / 290.));
    const FPalmYardInk Iron = Of(E::Metal, 0xA9B0B3, .6f);
    const auto At = [](const FVector2D& P, double Z) { return FVector(P.X, P.Y, Z); };
    for (int32 I = 0; I <= Many; ++I)
    {
        const FVector2D P = From + (To - From) * (double(I) / Many);
        L.Pipe(At(P, Ground - 4.), At(P, High + 5.), 3.2, 3.2, 8, Iron, false);
        L.Ball(At(P, High + 6.), FVector(4., 4., 3.2), 8, 4, Iron);
    }
    L.Pipe(At(From, High), At(To, High), 2.2, 2.2, 7, Iron, false);
    L.Pipe(At(From, High * .5), At(To, High * .5), 1.7, 1.7, 6, Iron, false);
    F.Pipe(At(From, 6.), At(To, 6.), .5, .5, 4, Iron, false);
    Plan.Nets.Add({From, To, 2., High});
    const FVector2D Way = To - From;
    Plan.Solids.Add({FVector((From.X + To.X) * .5, (From.Y + To.Y) * .5, High * .5), FVector(Long * .5, 4., High * .5), FMath::Atan2(Way.Y, Way.X) * 180. / UE_DOUBLE_PI});
}

// The board hangs over the end line and looks along the first way.
void FSite::Goal(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    const FPalmYardInk Post = Of(E::Enamel, 0x2D4B73, .6f), White = Of(E::Enamel, Chalk), Red = Of(E::Enamel, 0xE4572E);
    constexpr double Board = 112., Middle = 352., Rim = 305.;
    L.Beam(FVector(0., 0., -4.), FVector(0., 0., 372.), 8., 8., Post, 1.6, FVector(0., 1., 0.));
    L.Beam(FVector(0., 0., 366.), FVector(Board - 6., 0., 378.), 5.5, 6.5, Post, 1.4);
    L.Beam(FVector(0., 0., 262.), FVector(Board - 6., 0., 324.), 4.5, 4.5, Post, 1.2);
    // What one runs into is wrapped up.
    L.Box(FVector(0., 0., 96.), FVector(15., 15., 92.), Of(E::Plastic, Coral, .5f), 5.);
    L.Box(FVector(Board, 0., Middle), FVector(2.6, 91., 53.), White, 1.4);
    const auto Bar = [&](double Y0, double Z0, double Y1, double Z1, double H) { L.Box(FVector(Board + 2.8, (Y0 + Y1) * .5, (Z0 + Z1) * .5), FVector(.5, FMath::Abs(Y1 - Y0) * .5 + H, FMath::Abs(Z1 - Z0) * .5 + H), Red, 0.); };
    Bar(-87., Middle - 49., 87., Middle - 49., 2.4);
    Bar(-87., Middle + 49., 87., Middle + 49., 2.4);
    Bar(-87., Middle - 49., -87., Middle + 49., 2.4);
    Bar(87., Middle - 49., 87., Middle + 49., 2.4);
    Bar(-29.5, Rim + 7., -29.5, Rim + 52., 2.4);
    Bar(29.5, Rim + 7., 29.5, Rim + 52., 2.4);
    Bar(-29.5, Rim + 52., 29.5, Rim + 52., 2.4);
    Bar(-29.5, Rim + 7., 29.5, Rim + 7., 2.4);
    const FVector Eye(Board + 38., 0., Rim);
    L.Hoop(Eye, FVector(0., 0., 1.), 23., 1.2, 24, 6, Red);
    L.Box(FVector(Board + 8., 0., Rim - 3.), FVector(8., 9., 5.), Red, 1.);
    // The net, a dozen strings that cross.
    constexpr int32 Strings = 12;
    const double Zs[] = {0., -10., -20., -30., -42.}, Rs[] = {23., 19.5, 16.2, 13.6, 12.};
    for (int32 K = 0; K < 4; ++K)
        for (int32 I = 0; I < Strings; ++I)
            for (const double Way : {-.5, .5})
            {
                const double A = UE_DOUBLE_TWO_PI * (I + (K % 2) * .5) / Strings, B = A + UE_DOUBLE_TWO_PI * Way / Strings;
                const FVector P = Eye + FVector(FMath::Cos(A) * Rs[K], FMath::Sin(A) * Rs[K], Zs[K]), Q = Eye + FVector(FMath::Cos(B) * Rs[K + 1], FMath::Sin(B) * Rs[K + 1], Zs[K + 1]);
                L.Pipe(P, Q, .45, .45, 3, Of(E::Cloth, Chalk), false);
            }
    Solid(FVector(0., 0., 190.), FVector(15., 15., 190.));
    Solid(FVector(Board, 0., Middle), FVector(4., 91., 53.));
    Move(Was);
}

void FSite::Bench(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    for (const double At : {-72., 72.})
    {
        L.Box(FVector(At, 4., 20.), FVector(5., 21., 21.), Of(E::Plaster, Stone, .8f), 1.8);
        L.Beam(FVector(At, 24., 34.), FVector(At, 33., 84.), 4., 3., Of(E::Plaster, Stone), 1.2, FVector(1., 0., 0.));
    }
    for (int32 I = 0; I < 4; ++I) L.Box(FVector(0., -13. + 10.6 * I, 43.), FVector(96., 4.6, 2.), Of(E::Wood, Teal), .8);
    for (int32 I = 0; I < 2; ++I) L.Block(FVector(0., 26. + 3. * I, 60. + 15. * I), FVector(1., 0., 0.), FVector(0., .98, -.18), FVector(0., .18, .98), FVector(96., 2., 5.), Of(E::Wood, Teal), .8);
    Solid(FVector(0., 6., 22.), FVector(96., 20., 23.));
    Move(Was);
}

void FSite::Bin(double X, double Y, uint32 Hex)
{
    const FVector2D Outline[] = {{25., 0.}, {27., 3.}, {27., 26.}, {28.4, 27.}, {28.4, 30.}, {27., 31.}, {27., 57.}, {28.4, 58.}, {28.4, 61.}, {27., 62.}, {27., 86.}, {28.6, 88.}, {25., 88.}, {24.5, 70.}, {0., 68.}};
    L.Lathe(FVector(X, Y, Ground), Outline, 16, Of(E::Enamel, Hex, .7f));
    Solid(FVector(X, Y, 42.), FVector(24., 24., 44.));
}

// Three steps to sit on and look.
void FSite::Steps(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    for (int32 I = 0; I < 3; ++I)
    {
        const double Z = 42. + 34. * I, D = 62. * I;
        L.Box(FVector(0., D, Z), FVector(300., 15., 2.2), Of(E::Metal, 0xC9CED1), .8);
        L.Box(FVector(0., D + 31., Z - 30.), FVector(300., 13., 2.), Of(E::Metal, 0xB9BFC2), .8);
        for (const double At : {-286., -95., 95., 286.}) L.Beam(FVector(At, D, Z - 2.), FVector(At, D, 0.), 2.2, 2.2, Of(E::Enamel, Coral, .5f), .5, FVector(0., 1., 0.));
    }
    for (const double At : {-286., -95., 95., 286.}) L.Beam(FVector(At, -4., 6.), FVector(At, 136., 100.), 2.2, 2.2, Of(E::Enamel, Coral), .5);
    Solid(FVector(0., 62., 38.), FVector(300., 78., 38.));
    Move(Was);
}

// For the rubbish of the whole block; one lid is up.
void FSite::Skip(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    // The lid that is up looks over the wall of the street, with its back to the evening sun: a dark one was a black hole above the posters.
    const FPalmYardInk Paint = Of(E::Enamel, 0x2E7A5C, .9f), Dark = Of(E::Plastic, 0x23272A), Lid = Of(E::Plastic, 0x5FA98C, .7f);
    constexpr double W = 98., D = 62., High = 122.;
    const FVector Low[4] = {FVector(-W + 7., -D + 12., 14.), FVector(W - 7., -D + 12., 14.), FVector(W - 7., D - 4., 14.), FVector(-W + 7., D - 4., 14.)}, Top[4] = {FVector(-W, -D, High), FVector(W, -D, High), FVector(W, D, High + 12.), FVector(-W, D, High + 12.)};
    for (int32 I = 0; I < 4; ++I)
    {
        const int32 J = (I + 1) % 4;
        L.Quad(Top[I], Top[J], Low[J], Low[I], Paint);
        const FVector In0 = (Top[I] * .9 + FVector(0., 0., High) * .1), In1 = (Top[J] * .9 + FVector(0., 0., High) * .1);
        L.Quad(In1, In0, FVector(In0.X, In0.Y, 60.), FVector(In1.X, In1.Y, 60.), Dark);
        L.Beam(Top[I], Top[J], 4., 4., Paint, 1.2);
    }
    L.Quad(FVector(-W + 6., D - 5., 62.), FVector(W - 6., D - 5., 62.), FVector(W - 6., -D + 9., 62.), FVector(-W + 6., -D + 9., 62.), Of(E::Plastic, 0x3A3632));
    for (const double At : {-62., -22., 22., 62.}) L.Beam(FVector(At, -D + 9., 18.), FVector(At * 1.05, -D - 2., High - 6.), 4., 3.4, Paint, .8, FVector(0., 1., 0.));
    for (const double Side : {-1., 1.})
    {
        L.Box(FVector((W + 5.) * Side, -6., 84.), FVector(6., 34., 7.), Paint, 1.5);
        F.Pipe(FVector((W - 18.) * Side - 5., -D + 26., 7.), FVector((W - 18.) * Side + 5., -D + 26., 7.), 7., 7., 10, Dark);
    }
    L.Block(FVector(-W * .5, 0., High + 9.5), FVector(1., 0., 0.), FVector(0., .995, .097), FVector(0., -.097, .995), FVector(W * .5 - 2., D + 1., 2.4), Lid, 1.);
    const FVector Up(0., .2, .98), Out(0., -.98, .2), Mid(W * .5, D + 13., High + 66.);
    L.Block(Mid, FVector(1., 0., 0.), Up, Out, FVector(W * .5 - 2., D - 2., 2.4), Lid, 1.);
    for (const double At : {-30., 0., 30.}) for (const double Side : {-1., 1.}) L.Beam(Mid + FVector(At, 0., 0.) + Out * (3. * Side) - Up * 50., Mid + FVector(At, 0., 0.) + Out * (3. * Side) + Up * 50., 6., 2.4, Lid, .6, Out);
    // Bags in it and beside it.
    const double Bags[][4] = {{34., -8., 104., 34.}, {70., 22., 112., 26.}, {134., -30., 24., 30.}, {158., 22., 20., 25.}, {-132., -16., 22., 28.}};
    for (const auto& B : Bags) L.Ball(FVector(B[0], B[1], B[2]), FVector(B[3], B[3] * .85, B[3] * .8), 9, 6, Of(E::Plastic, B[0] > 100. ? 0x1C1E22 : 0x2B2E3A, .5f));
    Solid(FVector(0., 0., 62.), FVector(W + 4., D + 2., 64.));
    Move(Was);
}

void FSite::Booth(double X, double Y)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground));
    constexpr double H = 62.;
    L.Box(FVector(0., 0., 4.), FVector(H + 16., H + 16., 8.), Of(E::Plaster, Stone, .7f), 2.);
    L.Box(FVector(0., 0., 58.), FVector(H, H, 48.), Of(E::Plaster, Peach, .7f), 2.);
    // Panes with the sky in them, blinds half down, and along the sill the light that somebody left on.
    L.Box(FVector(0., 0., 156.), FVector(H - 5., H - 5., 52.), Of(E::Plastic, 0x4C6C78), .5);
    L.Box(FVector(0., 0., 114.), FVector(H - 4.6, H - 4.6, 3.), Of(E::Lamp, 0x4A2E12), .3);
    for (int32 I = 0; I < 7; ++I) L.Box(FVector(0., 0., 204. - 6.5 * I), FVector(H - 4.2, H - 4.2, 2.1), Of(E::Plastic, 0xEDE3CC, .82f), .3);
    for (const double Sx : {-1., 1.}) for (const double Sy : {-1., 1.}) L.Box(FVector((H - 4.) * Sx, (H - 4.) * Sy, 156.), FVector(5., 5., 52.), Of(E::Enamel, Chalk), 1.2);
    L.Box(FVector(0., 0., 108.), FVector(H + 3., H + 3., 3.), Of(E::Enamel, Chalk), 1.2);
    L.Box(FVector(0., 0., 216.), FVector(H + 26., H + 26., 9.), Of(E::Enamel, Teal), 2.5);
    Word("PARKING", FVector(0., -H - 26.4, 216.), FVector(-Lot.Hand, 0., 0.), FVector(0., 0., 1.), 13., 12., 1.1, Of(E::Plastic, Chalk));
    Word("PARKING", FVector(H + 26.4, 0., 216.), FVector(0., -Lot.Hand, 0.), FVector(0., 0., 1.), 13., 12., 1.1, Of(E::Plastic, Chalk));
    L.Box(FVector(0., 0., 229.), FVector(H - 8., H - 8., 5.), Of(E::Enamel, Chalk), 3.);
    F.Box(FVector(0., 0., 205.), FVector(20., 20., 1.5), Of(E::Lamp, 0xFFE9C4), .4);
    F.Box(FVector(0., -H - 6., 112.), FVector(26., 9., 1.6), Of(E::Metal, Steel), .5);
    Solid(FVector(0., 0., 105.), FVector(H + 2., H + 2., 105.));
    Move(Was);
}

// Somebody sells ice cream; what he sells stands on the roof, as tall as a man.
void FSite::Stand(double X, double Y)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground));
    constexpr double W = 135., D = 80., Roof = 219.;
    const FPalmYardInk White = Of(E::Plastic, Chalk, .5f), Pink = Of(E::Plastic, Rose), Iron = Of(E::Metal, Steel);
    L.Box(FVector(0., 0., 4.), FVector(W + 8., D + 8., 8.), Of(E::Plaster, Stone, .7f), 1.5);
    L.Box(FVector(0., 0., 58.), FVector(W, D, 47.), Of(E::Enamel, Rose, .7f), 3.);
    for (int32 I = 0; I < 7; ++I) L.Box(FVector(-114. + 38. * I, -D - .6, 57.), FVector(8., 1.4, 41.), White, .4);
    L.Box(FVector(0., -12., 108.), FVector(W + 9., D + 20., 3.), White, 1.2);
    L.Box(FVector(0., D - 4., 160.), FVector(W, 4., 50.), Pink, 1.);
    for (const double Sx : {-1., 1.})
    {
        L.Box(FVector((W - 4.) * Sx, 26., 160.), FVector(4., D - 28., 50.), Pink, 1.);
        L.Box(FVector((W - 4.) * Sx, -D + 4., 160.), FVector(4., 4., 50.), White, 1.);
    }
    L.Box(FVector(0., 0., Roof - 5.), FVector(W + 9., D + 9., 5.), White, 1.5);
    F.Box(FVector(0., 0., Roof - 11.), FVector(70., 5., 1.5), Of(E::Lamp, 0xFFE9C4), .4);
    // The machine, its two taps, and what goes on top.
    L.Box(FVector(48., 22., 137.), FVector(34., 25., 26.), Iron, 2.);
    for (const double At : {34., 62.}) { F.Pipe(FVector(At, -4., 134.), FVector(At, -4., 121.), 3., 2., 8, Of(E::Plastic, Soot)); F.Box(FVector(At, -8., 142.), FVector(2., 6., 2.), Of(E::Plastic, Coral), .6); }
    const uint32 Jars[] = {0xD8435A, 0xF0A23C, 0x6B4028, 0x8CC95F, 0xF5E3B0};
    for (int32 I = 0; I < 5; ++I)
    {
        const FVector2D Jar[] = {{6.5, 0.}, {7., 1.}, {7., 15.}, {5.5, 17.}, {5.5, 19.}, {0., 19.}};
        F.Lathe(FVector(-104. + 21. * I, -34., 111.), Jar, 12, Of(E::Plastic, Jars[I]));
    }
    // The awning in stripes, its hem cut in tongues.
    constexpr int32 Stripes = 13;
    for (int32 I = 0; I < Stripes; ++I)
    {
        const auto Edge = [](double T, double Down) { return FVector(FMath::Lerp(-W - 9., W + 9., T / Stripes), -D - 9. - 78. * Down, Roof - 5. - 38. * Down - 5. * Down * (1. - Down)); };
        const FPalmYardInk Its = Of(E::Cloth, I % 2 ? Chalk : Coral);
        for (int32 K = 0; K < 3; ++K) L.Sheet(Edge(I, K / 3.), Edge(I + 1, K / 3.), Edge(I + 1, (K + 1) / 3.), Edge(I, (K + 1) / 3.), Its);
        const FVector A = Edge(I, 1.), B = Edge(I + 1, 1.), Low(0., 0., -9.), Tip(0., -1., -15.);
        L.Sheet(A, B, B + Low, A + Low, Its);
        L.Sheet(A + Low, B + Low, FMath::Lerp(A, B, .72) + Tip, FMath::Lerp(A, B, .28) + Tip, Its);
    }
    for (const double Sx : {-1., 1.}) L.Pipe(FVector(W * Sx, -D - 86., Roof - 43.), FVector(W * Sx, -D - 1., 150.), 1.3, 1.3, 6, Iron, false);
    L.Box(FVector(0., -D - 4., Roof + 19.), FVector(112., 3., 19.), Of(E::Enamel, Teal), 1.5);
    L.Box(FVector(0., -D - 7.4, Roof + 19.), FVector(107., .8, 14.5), Of(E::Plastic, Cream), .3);
    Word("ICE CREAM", FVector(0., -D - 10., Roof + 19.), FVector(-Lot.Hand, 0., 0.), FVector(0., 0., 1.), 16., 18., 1.4, Of(E::Lamp, 0xE5304E));
    // The cone, a lattice baked into it, three scoops and a cherry.
    const FVector Foot(0., 14., Roof);
    const FVector2D Cone[] = {{17., 0.}, {17., 4.}, {7., 5.}, {8., 14.}, {33., 96.}, {37., 98.}, {38., 108.}, {35., 110.}, {0., 110.}};
    L.Lathe(Foot, Cone, 22, Of(E::Plaster, 0xDDA35C));
    for (int32 I = 0; I < 16; ++I)
    {
        TArray<FVector> Rib;
        for (int32 K = 0; K <= 7; ++K) { const double T = K / 7., A = UE_DOUBLE_TWO_PI * (I / 2) / 8. + (I % 2 ? 1.5 : -1.5) * T, R = FMath::Lerp(8.2, 33., T); Rib.Add(Foot + FVector(FMath::Cos(A) * R, FMath::Sin(A) * R, 14. + 82. * T)); }
        F.Tube(Rib, 1.1, 4, Of(E::Plaster, 0xB97A3A));
    }
    L.Ball(Foot + FVector(-19., -4., 127.), FVector(31., 31., 29.), 18, 11, Of(E::Plastic, 0xF48FB1));
    L.Ball(Foot + FVector(19., 4., 128.), FVector(31., 31., 29.), 18, 11, Of(E::Plastic, 0x9FE0C8));
    L.Ball(Foot + FVector(0., -2., 164.), FVector(29., 29., 27.), 18, 11, Of(E::Plastic, 0xFFF0C9));
    L.Ball(Foot + FVector(2., -4., 194.), FVector(7.5, 7.5, 7.5), 12, 8, Of(E::Plastic, 0xCF1F35));
    const FVector Stem[] = {Foot + FVector(2., -4., 200.), Foot + FVector(4., -4., 208.), Foot + FVector(10., -4., 214.)};
    L.Tube(Stem, .9, 5, Of(E::Wood, 0x5B7A35));
    for (const double At : {-70., 5.})
    {
        const FVector2D Stool[] = {{17., 0.}, {17., 2.}, {3., 4.}, {2.6, 62.}, {16., 64.}, {18., 67.}, {17., 71.}, {0., 72.}};
        L.Lathe(FVector(At, -D - 58., 0.), Stool, 16, Of(E::Plastic, Coral, .3f));
        Solid(FVector(At, -D - 58., 36.), FVector(14., 14., 36.));
    }
    Solid(FVector(0., 0., 112.), FVector(W + 8., D + 9., 112.));
    Move(Was);
}

void FSite::Crate(double X, double Y, double Z, double Turn, double Half)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Z), Turn);
    const FPalmYardInk Plank = Of(E::Wood, Luck.FRand() < .5f ? 0xC39A66 : 0xB08652, .6f);
    L.Box(FVector(0., 0., Half), FVector(Half - 2.6), Of(E::Wood, 0x4B3521), 0.);
    for (int32 K = 0; K < 4; ++K)
    {
        const double Up = 5. + (2. * Half - 10.) * K / 3.;
        for (const double Side : {-1., 1.})
        {
            L.Box(FVector(0., (Half - 1.2) * Side, Up), FVector(Half, 1.2, Half * .2), Plank, .4);
            L.Box(FVector((Half - 1.2) * Side, 0., Up), FVector(1.2, Half - 2.4, Half * .2), Plank, .4);
        }
        L.Box(FVector(0., (Half * .78) * (K / 1.5 - 1.), 2. * Half - 1.), FVector(Half, Half * .2, 1.2), Plank, .4);
    }
    Solid(FVector(0., 0., Half), FVector(Half));
    Move(Was);
}

void FSite::Pickets(double S0, double S1, double D)
{
    const FPalmYardInk Paint = Of(E::Wood, Chalk, .9f);
    const int32 Many = FMath::RoundToInt32((S1 - S0) / 13.5);
    for (int32 I = 0; I < Many; ++I)
    {
        const double X = FMath::Lerp(S0, S1, (I + .5) / Many), High = 84. + Luck.FRandRange(-1.5f, 1.5f), H = 4.3;
        const FVector A(X - H, D, 4.), B(X + H, D, 4.), C(X + H, D, High - 8.), T(X, D, High), Dd(X - H, D, High - 8.);
        for (const double Side : {-1., 1.})
        {
            const FVector O(0., 1.1 * Side, 0.);
            if (Side < 0.) { L.Quad(Dd + O, C + O, B + O, A + O, Paint); L.Quad(T + O, T + O, C + O, Dd + O, Paint); }
            else { L.Quad(C + O, Dd + O, A + O, B + O, Paint); L.Quad(T + O, T + O, Dd + O, C + O, Paint); }
        }
        const FVector O(0., 1.1, 0.);
        L.Quad(C - O, C + O, B + O, B - O, Paint);
        L.Quad(Dd + O, Dd - O, A - O, A + O, Paint);
        L.Quad(T - O, T + O, C + O, C - O, Paint);
        L.Quad(T + O, T - O, Dd - O, Dd + O, Paint);
    }
    for (const double Z : {24., 62.}) L.Beam(FVector(S0, D + 3., Z), FVector(S1, D + 3., Z), 1.8, 3.6, Paint, .5);
    const int32 Posts = FMath::Max(1, FMath::RoundToInt32((S1 - S0) / 230.));
    for (int32 I = 0; I <= Posts; ++I) L.Box(FVector(FMath::Lerp(S0, S1, double(I) / Posts), D + 7., 42.), FVector(4.5, 4.5, 46.), Paint, 1.);
    Solid(FVector((S0 + S1) * .5, D + 2., 42.), FVector((S1 - S0) * .5, 5., 44.));
}

// Boards round good soil. 0 lettuce, 1 tomatoes on canes, 2 flowers.
void FSite::Bed(double X, double Y, double Turn, int32 Kind)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    constexpr double W = 125., D = 52., High = 36.;
    const FPalmYardInk Plank = Of(E::Wood, 0xA8764A, .8f);
    for (const double Side : {-1., 1.})
    {
        for (int32 K = 0; K < 2; ++K)
        {
            L.Box(FVector(0., D * Side, 9. + 18. * K), FVector(W, 2.2, 8.6), Plank, .7);
            L.Box(FVector(W * Side, 0., 9. + 18. * K), FVector(2.2, D - 2., 8.6), Plank, .7);
        }
        for (const double Sx : {-1., 1.}) L.Box(FVector((W - 3.) * Sx, (D - 3.) * Side, 20.), FVector(4., 4., 21.), Of(E::Wood, 0x7E5633, .8f), 1.);
    }
    const FVector2D Soil[] = {{-W, -D}, {W, -D}, {W, D}, {-W, D}};
    L.Patch(Soil, High - 5., Laid(E::Soil));
    for (int32 I = 0; I < 14; ++I)
    {
        const FVector Foot(-W + 22. + (I % 7) * 34.3, I < 7 ? -23. : 23., High - 6.);
        const uint32 Greens[] = {0x6FA03F, 0x4F8636, 0x8DB64A, 0x5B9450};
        const double Tall = Kind == 1 ? Luck.FRandRange(70.f, 105.f) : 0.;
        const int32 Many = Kind == 0 ? 8 : 11;
        for (int32 K = 0; K < Many; ++K)
        {
            const double A = 2.4 * K + I, Up = Kind == 1 ? 10. + Tall * K / Many : 2., Reach = Kind == 1 ? 17. - 6. * K / Many : Kind == 0 ? 15. : 13., Rise = Kind == 0 ? 11. : Kind == 1 ? 3. : 20.;
            const FVector Way(FMath::Cos(A), FMath::Sin(A), 0.), Side(-Way.Y, Way.X, 0.), P = Foot + FVector(0., 0., Up);
            const double Half = Kind == 0 ? 6.5 : 4.4;
            L.Sheet(P, P + Way * (Reach * .55) + Side * Half + FVector(0., 0., Rise * .8), P + Way * Reach + FVector(0., 0., Rise), P + Way * (Reach * .55) - Side * Half + FVector(0., 0., Rise * .8), Of(E::Leaf, Greens[Luck.RandHelper(4)]));
        }
        if (Kind == 1)
        {
            L.Pipe(Foot, Foot + FVector(0., 0., Tall + 24.), 1., .8, 5, Of(E::Wood, Bamboo), false);
            for (int32 K = 0; K < 4; ++K) F.Ball(Foot + FVector(Luck.FRandRange(-9.f, 9.f), Luck.FRandRange(-9.f, 9.f), 16. + Tall * K / 4.), FVector(3.1), 7, 5, Of(E::Plastic, K == 2 ? 0xF0A23C : 0xD93A2B));
        }
        if (Kind == 2)
        {
            const uint32 Petals[] = {0xF0567F, 0xF6D968, 0xF58B45, 0xB765C9};
            for (int32 K = 0; K < 4; ++K) L.Ball(Foot + FVector(Luck.FRandRange(-13.f, 13.f), Luck.FRandRange(-13.f, 13.f), Luck.FRandRange(20.f, 34.f)), FVector(4.4, 4.4, 3.), 7, 4, Of(E::Leaf, Petals[(I / 2 + K / 3) % 4]));
        }
    }
    Solid(FVector(0., 0., High * .5), FVector(W + 2., D + 2., High * .5));
    Move(Was);
}

// Linen in the wind between two posts.
void FSite::Washing(double X0, double X1, double Y)
{
    const FPalmYardInk Pole = Of(E::Enamel, 0xDDE1DE, .6f);
    for (const double X : {X0, X1})
    {
        L.Pipe(FVector(X, Y, Ground), FVector(X, Y, 206.), 3.6, 3.6, 8, Pole);
        L.Pipe(FVector(X, Y - 62., 200.), FVector(X, Y + 62., 200.), 2.8, 2.8, 8, Pole);
        Solid(FVector(X, Y, 100.), FVector(5., 5., 100.));
    }
    const uint32 Hues[] = {Chalk, Coral, Sky, Lemon, Chalk, Mint, Rose, 0x5C7FB8, Chalk, Peach};
    int32 Hue = 0;
    for (const double Line : {-48., 48.})
    {
        const auto Rope = [&](double X) { const double T = (X - X0) / (X1 - X0); return 200. - 11. * 4. * T * (1. - T); };
        for (int32 I = 0; I < 10; ++I)
        {
            const double A = FMath::Lerp(X0, X1, I / 10.), B = FMath::Lerp(X0, X1, (I + 1) / 10.);
            F.Pipe(FVector(A, Y + Line, Rope(A)), FVector(B, Y + Line, Rope(B)), .45, .45, 4, Of(E::Plastic, Chalk), false);
        }
        double X = X0 + 26. + Luck.FRandRange(0.f, 16.f);
        while (X < X1 - 90.)
        {
            const double Wide = Luck.FRandRange(46.f, 118.f), Tall = Wide > 85. ? Luck.FRandRange(105.f, 132.f) : Luck.FRandRange(60.f, 88.f), Blown = Luck.FRandRange(8.f, 20.f);
            constexpr int32 Nx = 6, Nz = 4;
            const auto At = [&](int32 I, int32 K)
            {
                const double U = double(I) / Nx, V = double(K) / Nz, Px = X + Wide * U;
                return FVector(Px, Y + Line + V * V * Blown + V * 3.6 * FMath::Sin(U * 9.4 + X), Rope(Px) - .5 - Tall * V + V * V * 5. - (K == Nz ? 2.5 * FMath::Cos(U * 9.4 + X) : 0.));
            };
            const FPalmYardInk Its = Of(E::Cloth, Hues[Hue++ % 10]);
            for (int32 I = 0; I < Nx; ++I) for (int32 K = 0; K < Nz; ++K) L.Sheet(At(I, K), At(I + 1, K), At(I + 1, K + 1), At(I, K + 1), Its);
            for (const double Peg : {.06, .94}) F.Box(FVector(X + Wide * Peg, Y + Line, Rope(X + Wide * Peg) - 1.), FVector(.9, 1.3, 4.), Of(E::Wood, Bamboo), 0.);
            X += Wide + Luck.FRandRange(10.f, 34.f);
        }
    }
}

void FSite::Shed(double X, double Y, double Turn)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    constexpr double W = 118., D = 88., Front = 222., Back = 190.;
    const FPalmYardInk Plank[2] = {Of(E::Wood, Mint, .9f), Of(E::Wood, 0x8DD0BF, .9f)}, Trim = Of(E::Wood, Chalk, .7f);
    L.Box(FVector(0., 0., 3.), FVector(W + 5., D + 5., 7.), Of(E::Plaster, Stone, .7f), 1.5);
    const auto Side = [&](const FVector& From, const FVector& To, double High0, double High1)
    {
        const int32 Many = FMath::RoundToInt32((To - From).Size() / 19.);
        const FVector Way = (To - From).GetSafeNormal(), Out(Way.Y, -Way.X, 0.);
        for (int32 I = 0; I < Many; ++I)
        {
            const double T = (I + .5) / Many, High = FMath::Lerp(High0, High1, T);
            const FVector Mid = FMath::Lerp(From, To, T) + Out * (I % 2 ? 1.4 : 0.);
            L.Block(Mid + FVector(0., 0., (High + 8.) * .5), Way, Out, FVector(0., 0., 1.), FVector((To - From).Size() * .5 / Many, 1.6, (High - 8.) * .5), Plank[I % 2], .5);
        }
    };
    Side(FVector(-W, -D, 0.), FVector(W, -D, 0.), Front, Front);
    Side(FVector(W, -D, 0.), FVector(W, D, 0.), Front, Back);
    Side(FVector(W, D, 0.), FVector(-W, D, 0.), Back, Back);
    Side(FVector(-W, D, 0.), FVector(-W, -D, 0.), Back, Front);
    for (const double Sx : {-1., 1.}) for (const double Sy : {-1., 1.}) L.Box(FVector(W * Sx, D * Sy, Sy < 0. ? Front * .5 : Back * .5), FVector(4.5, 4.5, Sy < 0. ? Front * .5 : Back * .5), Trim, 1.);
    // Corrugated iron, rusty where the rain stands.
    constexpr int32 Waves = 44;
    for (int32 I = 0; I < Waves; ++I)
    {
        const auto At = [&](int32 K, bool bFront) { return FVector(FMath::Lerp(-W - 16., W + 16., double(K) / Waves), bFront ? -D - 24. : D + 14., (bFront ? Front + 12. : Back + 3.) + (K % 2 ? 2.6 : 0.)); };
        L.Sheet(At(I, false), At(I + 1, false), At(I + 1, true), At(I, true), Of(E::Metal, I % 11 == 3 || I % 13 == 7 ? Rust : 0xB7A79A));
    }
    // The door, its frame, a cross and a lock.
    L.Box(FVector(-24., -D - 3., 98.), FVector(42., 2., 92.), Of(E::Wood, Coral, .9f), .8);
    for (const double Sx : {-1., 1.}) L.Box(FVector(-24. + 45. * Sx, -D - 3.5, 99.), FVector(4., 3., 95.), Trim, .9);
    L.Box(FVector(-24., -D - 3.5, 196.), FVector(49., 3., 4.), Trim, .9);
    L.Beam(FVector(-60., -D - 5.8, 18.), FVector(12., -D - 5.8, 178.), 1.2, 4., Trim, .4, FVector(-.9, 0., .4));
    F.Box(FVector(10., -D - 7., 100.), FVector(2., 2., 7.), Of(E::Metal, Steel), .6);
    // Tools lean against it.
    F.Pipe(FVector(58., -D - 26., 6.), FVector(66., -D - 5., 150.), 1.5, 1.5, 6, Of(E::Wood, 0xC99B66));
    F.Box(FVector(57., -D - 27., 12.), FVector(11., 1.2, 13.), Of(E::Metal, 0x6D7375, .5f), .5);
    F.Pipe(FVector(84., -D - 24., 4.), FVector(88., -D - 5., 158.), 1.4, 1.4, 6, Of(E::Wood, 0xC99B66));
    for (int32 I = 0; I < 9; ++I) F.Pipe(FVector(72. + 3. * I, -D - 25., 8.), FVector(72. + 3. * I, -D - 31., 0.), .5, .5, 4, Of(E::Metal, 0x6D7375));
    Solid(FVector(0., 0., Back * .5), FVector(W + 3., D + 3., Back * .5));
    Move(Was);
}

void FSite::Chair(double X, double Y, double Turn, uint32 Hex)
{
    const FVector Was = Origin;
    Move(FVector(X, Y, Ground), Turn);
    const FPalmYardInk Paint = Of(E::Plastic, Hex, .4f);
    L.Box(FVector(0., 0., 43.), FVector(22., 22., 1.8), Paint, 1.4);
    for (int32 I = 0; I < 5; ++I) L.Block(FVector(-16. + 8. * I, 23.5 + (I == 0 || I == 4 ? -2. : 0.), 64.), FVector(1., 0., 0.), FVector(0., .97, -.24), FVector(0., .24, .97), FVector(3.2, 1.2, 20.), Paint, .9);
    L.Block(FVector(0., 28.5, 84.), FVector(1., 0., 0.), FVector(0., .97, -.24), FVector(0., .24, .97), FVector(21., 1.6, 4.), Paint, 1.2);
    for (const double Sx : {-1., 1.})
    {
        L.Beam(FVector(20. * Sx, -19., 42.), FVector(23. * Sx, -22., 0.), 2.4, 2.4, Paint, .8, FVector(1., 0., 0.));
        L.Beam(FVector(20. * Sx, 20., 42.), FVector(23. * Sx, 26., 0.), 2.4, 2.4, Paint, .8, FVector(1., 0., 0.));
        L.Beam(FVector(23. * Sx, -20., 64.), FVector(22. * Sx, 27., 67.), 2.8, 1.3, Paint, .9);
        L.Beam(FVector(23. * Sx, -19., 64.), FVector(21. * Sx, -18., 43.), 2., 1.6, Paint, .6, FVector(1., 0., 0.));
    }
    Solid(FVector(0., 0., 22.), FVector(22., 22., 22.));
    Move(Was);
}

// Long grass where nobody mows, some blades to a tuft.
void FSite::Weeds(double S0, double S1, double D0, double D1, int32 Many)
{
    const uint32 Hues[] = {0x6E8F3C, 0x8BA04A, 0x5A7D34, 0xA7A55A};
    for (int32 I = 0; I < Many; ++I)
    {
        const FVector Foot(Luck.FRandRange(float(S0), float(S1)), Luck.FRandRange(float(D0), float(D1)), Ground);
        const double Tall = Luck.FRandRange(14.f, 38.f);
        for (int32 K = 0; K < 7; ++K)
        {
            const double A = Luck.FRandRange(0.f, 6.28f), Lean = Luck.FRandRange(.15f, .6f) * Tall, H = Tall * Luck.FRandRange(.6f, 1.f);
            const FVector Way(FMath::Cos(A), FMath::Sin(A), 0.), Side(-Way.Y * 1.1, Way.X * 1.1, 0.), Mid = Foot + Way * (Lean * .35) + FVector(0., 0., H * .62), Tip = Foot + Way * Lean + FVector(0., 0., H);
            const FPalmYardInk Its = Of(E::Leaf, Hues[Luck.RandHelper(4)]);
            F.Sheet(Mid - Side, Mid + Side, Foot + Way * 1.5 + Side, Foot + Way * 1.5 - Side, Its);
            F.Leaf(Mid - Side, Tip, Mid + Side, Its);
        }
    }
}
}

double FPalmYardPool::Out(double X, double Y) const
{
    const auto Melt = [](double P, double Q) { const double H = FMath::Clamp(.5 + .5 * (Q - P) / 160., 0., 1.); return FMath::Lerp(Q, P, H) - 160. * H * (1. - H); };
    const auto Off = [X, Y](const FVector& O) { return FMath::Sqrt(FMath::Square(X - O.X) + FMath::Square(Y - O.Y)) - O.Z; };
    return Melt(Melt(Off(A), Off(B)), Off(C));
}

TArray<FVector2D> FPalmYardPool::Rim(double Wider, int32 Many) const
{
    TArray<FVector2D> Way;
    for (int32 I = 0; I <= Many; ++I)
    {
        const double A2 = UE_DOUBLE_TWO_PI * (I % Many) / Many, Cx = FMath::Cos(A2), Sx = FMath::Sin(A2);
        double Low = 0., High = 1500.;
        for (int32 K = 0; K < 34; ++K) { const double M = (Low + High) * .5; (Out(Cx * M, 60. + Sx * M) < Wider ? Low : High) = M; }
        Way.Add(FVector2D(Cx * Low, 60. + Sx * Low));
    }
    return Way;
}

void FPalmYardPlan::Make(const FPalmYardLot& Lot)
{
    // Where one yard ends and the next begins, for a lot of a hundred and fifty metres; a shorter one loses the last ones.
    const double Cuts[] = {0., 3300., 6300., 9500., 12300., Lot.Long};
    Parts.SetNum(5);
    for (int32 Y = 0; Y < 5; ++Y)
    {
        const double S0 = Cuts[Y], S1 = Y == 4 ? Lot.Long : FMath::Min(Cuts[Y + 1], Lot.Long);
        if (S1 - S0 < (Y == 4 ? 300. : 2000.)) continue;
        Parts[Y].Large.Hand = Parts[Y].Fine.Hand = Lot.Hand;
        FSite Site{*this, Lot, Parts[Y].Large, Parts[Y].Fine, FRandomStream(Lot.Seed * 7919 + Y * 131)};
        FPalmYardShape& L = Site.L;
        const auto Near = [](double) { return -34.; };
        const auto Wall = [&Lot](double S) { return Lot.Deep(S) + 26.; };
        const double Wide = S1 - S0;
        ++Yards;
        // The floor of it, to stand on, in strips from the pavement, or from so far in, to the wall, or up to so far in.
        const auto Floor = [&](double From, double To, double Front = -40., double Back = 0.)
        {
            for (int32 I = 0, Many = FMath::Max(1, FMath::CeilToInt32((To - From) / 400.)); I < Many; ++I)
            {
                const double A = From + (To - From) * I / Many, B = From + (To - From) * (I + 1) / Many, D = Back > 0. ? Back : Lot.Deep((A + B) * .5) + 40.;
                Solids.Add({FVector((A + B) * .5, (Front + D) * .5, Ground - 20.), FVector((B - A) * .5, (D - Front) * .5, 20.)});
            }
        };
        if (Y != 0) Floor(S0, S1);

        if (Y == 0)
        {
            // The pool of a motel.
            const double X = S0 + 1650., D = 1500.;
            L.Field(S0 - 30., S1, Near, Wall, Ground, Laid(E::Lawn, 0xFFFFFF, 0.f, .8f));
            // All of it but the pool, which has a bottom of its own; the deck lies on top.
            Floor(S0, X - 720.);
            Floor(X - 720., X + 720., -40., D - 560.);
            Floor(X - 720., X + 720., D + 660.);
            Floor(X + 720., S1);
            Site.Basin(X, D);
            // The parasols stand clear of the water for whoever looks over the wall from above.
            const uint32 Hues[] = {Coral, Teal, Lemon};
            const double Ats[] = {-1120., 330., 760.};
            for (int32 I = 0; I < 3; ++I)
            {
                const double At = X + Ats[I];
                Site.Lounger(At - 72., D + 830., -4., Hues[I]);
                Site.Lounger(At + 72., D + 830., 5., Hues[I]);
                Site.Parasol(At, D + 760., Hues[I]);
                if (I != 1) Site.Table(At + 2., D + 880.);
            }
            for (int32 I = 0; I < 3; ++I) Site.Lounger(X - 640. + 210. * I, D + 800. - 14. * (I % 2), Site.Luck.FRandRange(-9.f, 9.f), I % 2 ? Chalk : Coral);
            Site.Lounger(X - 250., D - 700., 172., Teal);
            Site.Lounger(X - 105., D - 690., 184., Coral);
            Site.Parasol(X - 178., D - 640., Coral);
            Site.Table(X - 178., D - 770.);
            Site.Lounger(X + 640., D - 660., 160., Lemon);
            Site.Bar(X + 1080., D + 830., -62.);
            for (int32 I = 0; I < 3; ++I) Site.Tent(X - 900. + 420. * I, Lot.Deep(X - 900. + 420. * I) - 330., -15., I == 1 ? Teal : I ? Lemon : Rose);
            for (const double Sx : {-1290., -420., 420., 1290.}) for (const double Sy : {-990., 990.}) if (Sx < 1000. || Sy < 0.) Site.Bollard(X + Sx, D + Sy);
            Site.Planter(X - 430., 196., 0., 330., 40., Rose);
            Site.Planter(X + 560., 196., 0., 330., 40., Mint);
            Site.Planter(S0 + 150., 1500., 90., 300., 40., Peach);
            Site.Star(S1 - 170., 190.);
            Site.Breeze(S0 + 470., S1 - 20., 6., Rose);
            Site.Breeze(S0 + 10., S0 + 130., 6., Rose);
            for (const double At : {S0 + 150., S0 + 450.})
            {
                L.Box(FVector(At, 6., 56.), FVector(17., 17., 66.), Of(E::Plaster, Rose, .8f), 2.);
                L.Box(FVector(At, 6., 125.), FVector(21., 21., 4.), Of(E::Plaster, Chalk), 2.);
                L.Ball(FVector(At, 6., 143.), FVector(14., 14., 14.), 14, 9, Of(E::Lamp, 0xF0BE7C));
                Solids.Add({FVector(At, 6., 64.), FVector(18., 18., 66.)});
            }
            const FVector2D Path[] = {{S0 + 190., -10.}, {S0 + 410., -10.}, {S0 + 410., 470.}, {S0 + 190., 470.}};
            L.Patch(Path, Ground + 1.2, Laid(E::Slabs, 0xDCB18D, .5f, .2f));
            Site.Plant(S0 + 190., 2900., Ground, 640., true);
            Site.Plant(X + 150., 2960., Ground, 520., true);
            Site.Plant(X + 1240., 3000., Ground, 700., true);
            Site.Plant(S1 - 190., 1300., Ground, 480., true);
            Site.Plant(S1 - 230., 2150., Ground, 420., true);
            Site.Plant(S0 + 160., 960., Ground, 450., true);
            for (int32 I = 0; I < 16; ++I) { const double At = FMath::Lerp(S0 + 80., S1 - 60., (I + .5) / 16.); Site.Plant(At, Lot.Deep(At) - 58., Ground, Site.Luck.FRandRange(90.f, 150.f)); }
            Lights.Add({FVector(X, D + 40., 150.), FVector(X, D + 40., 150.), 0x40E4DC, 90., 1500.});
        }
        else if (Y == 1)
        {
            // Half the block has painted this court: bands of colour that run across it, a sun in the corner.
            const double X = (S0 + S1) * .5, D = 1060., Hl = 1280., Hw = 700., Z = Ground;
            const auto On = [](uint32 Hex) { return Laid(E::Court, Hex, .96f); };
            L.Field(S0, S1, Near, Wall, Z, Laid(E::Court, 0xF0877A, .96f, .9f));
            const FVector2D Field[] = {{X - Hl, D - Hw}, {X + Hl, D - Hw}, {X + Hl, D + Hw}, {X - Hl, D + Hw}};
            L.Patch(Field, Z + .25, On(0x27A7A6));
            // The bands swing through the whole yard.
            const auto Swing = [&](double Low, double High, uint32 Hex, double Up)
            {
                TArray<FVector2D> A, B;
                for (int32 I = 0; I <= 48; ++I)
                {
                    const double S = FMath::Lerp(S0 + 60., S1 - 60., I / 48.), W = 330. * FMath::Sin((S - S0) / Wide * UE_DOUBLE_TWO_PI * .92 + .5);
                    A.Add(FVector2D(S, FMath::Clamp(D + W + Low, 60., Lot.Deep(S) - 60.)));
                    B.Add(FVector2D(S, FMath::Clamp(D + W + High, 60., Lot.Deep(S) - 60.)));
                }
                L.Band(A, B, Z + Up, On(Hex));
            };
            Swing(-330., -150., 0xF6C667, .5);
            Swing(-150., 40., 0xF7E3BE, .5);
            Swing(40., 200., 0xF28BA8, .5);
            for (const double Side : {-1., 1.})
            {
                const FVector2D Under(X + Side * (Hl - 158.), D);
                const double From = Side > 0. ? 90. : -90.;
                L.Arc(Under, 0., 676., From, From + 180., Z + .75, On(Side > 0. ? 0xF49A55 : 0x7A62B8), 40);
                const FVector2D Behind[] = {{X + Side * Hl, D - 676.}, {Under.X, D - 676.}, {Under.X, D + 676.}, {X + Side * Hl, D + 676.}};
                L.Patch(Behind, Z + .75, On(Side > 0. ? 0xF49A55 : 0x7A62B8));
                const FVector2D Key[] = {{X + Side * Hl, D - 245.}, {X + Side * (Hl - 580.), D - 245.}, {X + Side * (Hl - 580.), D + 245.}, {X + Side * Hl, D + 245.}};
                L.Patch(Key, Z + 1., On(Side > 0. ? 0xEF5F7E : 0x2FC0C2));
                L.Arc(FVector2D(X + Side * (Hl - 580.), D), 0., 180., From, From + 180., Z + 1., On(0xF7E3BE), 24);
            }
            L.Arc(FVector2D(X, D), 0., 182., -90., 90., Z + .75, On(0xF6D560), 24);
            L.Arc(FVector2D(X, D), 0., 182., 90., 270., Z + .75, On(0xEF5F7E), 24);
            L.Arc(FVector2D(X, D), 0., 74., 0., 360., Z + 1., On(0x1F4E79), 24);
            // A sun in the corner by the wall.
            const FVector2D Corner(S1 - 60., Lot.Deep(S1) - 40.);
            const uint32 Rays[] = {0xF6D560, 0xF49A55, 0xEF5F7E, 0x7A62B8, 0x27A7A6};
            for (int32 I = 0; I < 5; ++I) L.Arc(Corner, I ? 150. + 90. * I : 0., 230. + 90. * I, 180., 285., Z + 1.2, On(Rays[I]), 28);
            const FPalmYardInk White = Laid(E::Court, 0xF7F5EE, 1.f);
            const auto Line = [&](double Ax, double Ay, double Bx, double By) { L.Line(FVector2D(X + Ax, D + Ay), FVector2D(X + Bx, D + By), 8., Z + 1.5, White); };       // a thinner one is broken into dashes from afar
            Line(-Hl - 4., -Hw, Hl + 4., -Hw);
            Line(-Hl - 4., Hw, Hl + 4., Hw);
            Line(-Hl, -Hw, -Hl, Hw);
            Line(Hl, -Hw, Hl, Hw);
            Line(0., -Hw, 0., Hw);
            L.Arc(FVector2D(X, D), 178., 186., 0., 360., Z + 1.6, White, 56);
            for (const double Side : {-1., 1.})
            {
                Line(Side * Hl, -245., Side * (Hl - 580.), -245.);
                Line(Side * Hl, 245., Side * (Hl - 580.), 245.);
                Line(Side * (Hl - 580.), -245., Side * (Hl - 580.), 245.);
                Line(Side * Hl, -676., Side * (Hl - 158.), -676.);
                Line(Side * Hl, 676., Side * (Hl - 158.), 676.);
                const double From = Side > 0. ? 90. : -90.;
                L.Arc(FVector2D(X + Side * (Hl - 158.), D), 672., 680., From, From + 180., Z + 1.6, White, 56);
                L.Arc(FVector2D(X + Side * (Hl - 580.), D), 176., 184., From, From + 180., Z + 1.6, White, 32);
                Site.Goal(X + Side * (Hl + 34.), D, Side > 0. ? 180. : 0.);
            }
            Site.Wire(FVector2D(S0 + 40., 90.), FVector2D(X - 110., 90.), 330.);
            Site.Wire(FVector2D(X + 110., 90.), FVector2D(S1 - 40., 90.), 330.);
            Site.Wire(FVector2D(S0 + 40., 90.), FVector2D(S0 + 40., Lot.Deep(S0 + 40.) - 30.), 330.);
            Site.Wire(FVector2D(S1 - 40., 90.), FVector2D(S1 - 40., Lot.Deep(S1 - 40.) - 30.), 330.);
            Site.Kerb(S0, X - 110., 0.);
            Site.Kerb(X + 110., S1, 0.);
            Site.Steps(X - 420., D + Hw + 330., 0.);
            Site.Bench(X + 420., D + Hw + 150., 0.);
            Site.Bench(X - 700., 190., 180.);
            Site.Bench(X + 760., 190., 180.);
            Site.Bin(X + 560., D + Hw + 150., 0x2E7A5C);
            Site.Mast(S0 + 120., D + Hw + 210., -48., 760., 2);
            Site.Mast(S1 - 130., D + Hw + 90., -132., 760., 2, false);
            L.Ball(FVector(X + 330., D - 260., Z + 13.5), FVector(12.2, 12.2, 12.2), 14, 10, Of(E::Plastic, 0xE07A33));
            for (int32 I = 0; I < 7; ++I) { const double At = FMath::Lerp(S0 + 300., S1 - 900., (I + .5) / 7.); Site.Plant(At, Lot.Deep(At) - 62., Ground, Site.Luck.FRandRange(110.f, 170.f)); }
            Site.Plant(S0 + 230., Lot.Deep(S0 + 230.) - 330., Ground, 620., true);
            Site.Plant(X + 40., Lot.Deep(X + 40.) - 250., Ground, 560., true);
        }
        else if (Y == 2)
        {
            // Where the guests and half the neighbours leave their cars.
            const double First = S0 + 200., Bay = 280., Low = 880., High = 1400.;
            const int32 Bays = FMath::Min(10, FMath::FloorToInt32((S1 - First - 60.) / Bay));
            L.Field(S0, S1, Near, Wall, Ground, Laid(E::Asphalt, 0xFFFFFF, 0.f, .9f), 60., 320.);
            const FPalmYardInk Paint = Laid(E::Asphalt, 0xEFEBDD, .82f), Yellow = Laid(E::Asphalt, 0xF0C84A, .85f);
            for (int32 I = 0; I <= Bays; ++I) L.Line(FVector2D(First + Bay * I, Low), FVector2D(First + Bay * I, High), 10., Ground + .4, Paint);
            L.Line(FVector2D(First - 5., High), FVector2D(First + Bay * Bays + 5., High), 10., Ground + .4, Paint);
            const uint32 Oil = 0x15130F;
            for (int32 I = 0; I < Bays; ++I)
            {
                const double At = First + Bay * (I + .5);
                L.Box(FVector(At, High - 52., Ground + 7.), FVector(86., 8., 7.), Of(E::Plaster, 0xD8D2C4, .5f), 3.);
                Solids.Add({FVector(At, High - 52., Ground + 6.), FVector(86., 8., 7.)});
                const double Sx = Site.Luck.FRandRange(-20.f, 20.f), Sy = Site.Luck.FRandRange(-60.f, 40.f), R = Site.Luck.FRandRange(26.f, 62.f);
                L.Arc(FVector2D(At + Sx, Low + 330. + Sy), 0., R, 0., 360., Ground + .25, Laid(E::Asphalt, Oil, .34f), 18);
                L.Arc(FVector2D(At + Sx + 12., Low + 320. + Sy), 0., R * .55, 0., 360., Ground + .3, Laid(E::Asphalt, Oil, .5f), 14);
            }
            // One bay is kept free, and an arrow says where to drive.
            const double Free = First + Bay * 2.;
            for (int32 K = 0; K < 5; ++K) L.Line(FVector2D(Free + 14., Low + 40. + 96. * K), FVector2D(Free + Bay - 14., Low + 110. + 96. * K), 14., Ground + .45, Yellow);
            for (const double At : {S0 + 760., S0 + 2150.})
            {
                L.Line(FVector2D(At - 130., 470.), FVector2D(At + 60., 470.), 16., Ground + .4, Paint);
                const FVector2D Head[] = {{At + 56., 425.}, {At + 140., 470.}, {At + 56., 515.}};
                L.Patch(Head, Ground + .4, Paint);
            }
            const int32 Kinds[][3] = {{0, 0, 0}, {1, 1, 0}, {3, 2, 1}, {4, 3, 0}, {6, 4, 0}, {7, 5, 1}};
            for (const auto& K : Kinds)
            {
                if (K[0] >= Bays) continue;
                Cars.Add({FVector(First + Bay * (K[0] + .5) + Site.Luck.FRandRange(-14.f, 14.f), (Low + High) * .5 + 4., Ground), (K[2] ? -90. : 90.) + Site.Luck.FRandRange(-2.5f, 2.5f), K[1]});
                Solids.Add({Cars.Last().At + FVector(0., 0., 72.), FVector(232., 90., 68.), Cars.Last().Yaw});
            }
            // In from the street between two posts; the rest has a kerb.
            const double In0 = S0 + 420., In1 = S0 + 1080., Out0 = S0 + 2050., Out1 = S0 + 2650.;
            Site.Kerb(S0, In0);
            Site.Kerb(In1, Out0);
            Site.Kerb(Out1, S1);
            for (const double At : {In0 - 24., In1 + 24., Out0 - 24., Out1 + 24.})
            {
                const FVector2D Post[] = {{9., 0.}, {9., 88.}, {7., 95.}, {0., 98.}};
                L.Lathe(FVector(At, 30., Ground), Post, 14, Of(E::Enamel, 0xF0C84A, .6f));
                const FVector2D Belt[] = {{9.3, 60.}, {9.3, 74.}};
                L.Lathe(FVector(At, 30., Ground), Belt, 14, Of(E::Enamel, Soot));
                Solids.Add({FVector(At, 30., 48.), FVector(8., 8., 50.)});
            }
            // A bed with palms between the two gates.
            Site.Planter((In1 + Out0) * .5, 150., 0., 400., 62., Mint);
            Site.Plant((In1 + Out0) * .5 - 210., 150., Ground + 34., 430., true);
            Site.Plant((In1 + Out0) * .5 + 230., 150., Ground + 34., 520., true);
            Site.Booth(S0 + 190., 330.);
            Site.Stand(S1 - 235., 330.);
            Site.Bin(S1 - 440., 300., Coral);
            Site.Skip(S0 + 200., Lot.Deep(S0 + 200.) - 130., -15.);
            Site.Crate(S0 + 470., Lot.Deep(S0 + 470.) - 70., Ground, 20., 27.);
            Site.Crate(S0 + 535., Lot.Deep(S0 + 535.) - 76., Ground, -8., 24.);
            Site.Mast(S0 + 1610., High + 62., -90., 700., 1);
            // Pennants from the mast to the booth and to a post at either gate.
            const FVector Top(S0 + 1610., High + 62., 540.);
            Site.Flags(Top, FVector(S0 + 260., 400., 228.), 90.);
            for (const double At : {In1 + 90., Out1 + 90.})
            {
                L.Pipe(FVector(At, 66., Ground), FVector(At, 66., 342.), 3.4, 2.6, 8, Of(E::Enamel, Chalk, .5f));
                L.Ball(FVector(At, 66., 345.), FVector(5., 5., 5.), 10, 6, Of(E::Enamel, Lemon));
                Solids.Add({FVector(At, 66., 170.), FVector(5., 5., 172.)});
                Site.Flags(Top, FVector(At, 66., 336.), 70.);
            }
            Site.LowWall(S1 - 9., S1 + 9., 40., 30., Sky);
            Site.Weeds(S0 + 700., S1 - 400., High + 20., High + 170., 90);
            Site.Weeds(S0 + 100., S1 - 100., 24., 60., 30);
            for (int32 I = 0; I < 9; ++I)
            {
                const double At = FMath::Lerp(S0 + 760., S1 - 700., (I + .5) / 9.);
                Site.Plant(At, Lot.Deep(At) - 60., Ground, Site.Luck.FRandRange(110.f, 180.f));
            }
        }
        else if (Y == 3)
        {
            // The garden behind the corner shop.
            L.Field(S0, S1, Near, Wall, Ground, Laid(E::Lawn, 0xFFFFFF, 0.f, .8f));
            TArray<FVector2D> A, B;
            for (int32 I = 0; I <= 40; ++I)
            {
                const double T = I / 40., S = FMath::Lerp(S0 + 175., S1 - 260., T), D = 170. + 210. * FMath::SmoothStep(0., .22, T) + 46. * FMath::Sin(T * 9.);
                A.Add(FVector2D(S, I == 0 ? -30. : D - 62.));
                B.Add(FVector2D(S, D + 62.));
            }
            L.Band(A, B, Ground + .7, Laid(E::Gravel));
            const FVector2D Way[] = {{S0 + 110., -30.}, {S0 + 250., -30.}, {S0 + 250., 240.}, {S0 + 110., 240.}};
            L.Patch(Way, Ground + .7, Laid(E::Gravel));
            const double Ds[] = {-330., -330., -330., -330.};
            for (int32 I = 0; I < 4; ++I) { const double At = S0 + 230. + 330. * I; Site.Bed(At, Lot.Deep(At) + Ds[I], -15., I % 3); }
            Site.Bed(S0 + 520., 640., 0., 2);
            Site.Bed(S0 + 850., 640., 0., 0);
            Site.Washing(S0 + 1520., S0 + 2120., 610.);
            Site.Shed(S1 - 300., Lot.Deep(S1 - 300.) - 210., -15.);
            Site.Crate(S1 - 560., Lot.Deep(S1 - 560.) - 120., Ground, 12., 28.);
            Site.Crate(S1 - 626., Lot.Deep(S1 - 626.) - 110., Ground, -9., 28.);
            Site.Crate(S1 - 592., Lot.Deep(S1 - 592.) - 116., Ground + 56., 24., 25.);
            Site.Chair(S0 + 1180., 520., 25., Chalk);
            Site.Chair(S0 + 1330., 590., -70., Coral);
            const FVector2D Table2[] = {{26., 0.}, {24., 2.}, {4., 4.}, {3.2, 66.}, {10., 70.}, {41., 71.}, {42., 73.}, {41., 75.}, {0., 75.}};
            L.Lathe(FVector(S0 + 1240., 640., Ground), Table2, 20, Of(E::Plastic, Chalk, .3f));
            const FVector2D Pail[] = {{11., 0.}, {14., 28.}, {15., 29.}, {13.4, 28.}, {10.6, 5.}, {0., 5.}};
            L.Lathe(FVector(S0 + 700., 470., Ground), Pail, 14, Of(E::Plastic, Sky, .5f));
            L.Lathe(FVector(S1 - 470., Lot.Deep(S1 - 470.) - 330., Ground), Pail, 14, Of(E::Metal, Steel, .5f));
            Site.Kerb(S0 + 10., S0 + 110., 0.);
            Site.Kerb(S0 + 250., S1, 0.);
            Site.Pickets(S0 + 260., S1 - 10., 26.);
            Site.Pickets(S0 + 14., S0 + 100., 26.);
            Site.LowWall(S1 - 9., S1 + 9., 40., 30., Sky);
            Site.Weeds(S0 + 300., S1 - 60., 44., 90., 46);
            Site.Plant(S0 + 1440., Lot.Deep(S0 + 1440.) - 190., Ground, 560., true);
            Site.Plant(S1 - 90., 230., Ground, 480., true);
            for (int32 I = 0; I < 8; ++I) { const double At = FMath::Lerp(S0 + 1350., S1 - 470., (I + .5) / 8.); Site.Plant(At, Lot.Deep(At) - 56., Ground, Site.Luck.FRandRange(80.f, 140.f)); }
        }
        else
        {
            // What is left at the narrow end belongs to nobody.
            const double End = FMath::Min(S1, (Lot.Deep0 - 40.) / FMath::Max(1.e-6, -Lot.Slope));
            L.Field(S0, FMath::Max(S0 + 100., Lot.Slope < 0. ? End : S1), Near, Wall, Ground, Laid(E::Wild, 0xFFFFFF, 0.f, .3f), 50.);
            const double Stop = FMath::Max(S0 + 100., End - 420.);
            Site.LowWall(S0 + 40., Stop, 4., 42., Peach);
            Site.Weeds(S0 + 60., Stop, 40., FMath::Max(80., Lot.Deep(Stop) - 20.), 90);
            for (int32 I = 0; I < 3; ++I) { const double At = FMath::Lerp(S0 + 260., Stop - 200., I / 2.); Site.Plant(At, Lot.Deep(At) * .5, Ground, 480. + 90. * I, true); }
            for (int32 I = 0; I < 9; ++I) { const double At = FMath::Lerp(S0 + 80., Stop, (I + .5) / 9.); Site.Plant(At, Lot.Deep(At) * Site.Luck.FRandRange(.3f, .75f), Ground, Site.Luck.FRandRange(60.f, 130.f)); }
        }
        Parts[Y].Solids = MoveTemp(Solids);
        Solids.Reset();
    }
}
