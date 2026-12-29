#include "PalmFrontShapes.h"

#include "PalmFrontStains.h"
#include "PalmBoardwalk.h"

namespace PalmFrontShapes
{
namespace
{
using PalmFrontArt::EGlow;

constexpr double Proud = 3.5;           // how far the frames of the windows stand out from the new wall
constexpr double Trim = 11.;            // and how wide they are
constexpr double Elbows = 69.;          // half a person, and how far he strays from the middle of his way
enum ESide : int32 { ToLeft = 1, ToRight = 2, Above = 4, Below = 8, Round = 15 };

struct FScheme { EPalmSkin Wall, Frame, Riser, Base, Cloth; EPalmInk Sash, Iron; EPalmPlate Door; EGlow Neon; uint32 Seen; };        // Seen: about the colour of Wall
const FScheme Schemes[Looks] = {
    {EPalmSkin::Pink, EPalmSkin::White, EPalmSkin::TealTile, EPalmSkin::DarkCast, EPalmSkin::TealCloth, EPalmInk::White, EPalmInk::Steel, EPalmPlate::TealDoor, EGlow::Aqua, 0xEBA9A6},
    {EPalmSkin::ShellStone, EPalmSkin::Cream, EPalmSkin::JetTile, EPalmSkin::DarkCast, EPalmSkin::GreenCloth, EPalmInk::Coal, EPalmInk::Coal, EPalmPlate::WalnutDoor, EGlow::Amber, 0xD9C9A4},
    {EPalmSkin::Mint, EPalmSkin::White, EPalmSkin::CoralTile, EPalmSkin::Cast, EPalmSkin::RedCloth, EPalmInk::Cream, EPalmInk::Steel, EPalmPlate::SlatDoor, EGlow::Rose, 0xA5D6C0},
    {EPalmSkin::MilkTile, EPalmSkin::Cast, EPalmSkin::NavyTile, EPalmSkin::DarkCast, EPalmSkin::NavyCloth, EPalmInk::Navy, EPalmInk::Chrome, EPalmPlate::JetDoor, EGlow::Aqua, 0xE9E4D3},
    {EPalmSkin::Butter, EPalmSkin::White, EPalmSkin::TealTile, EPalmSkin::Cast, EPalmSkin::GoldCloth, EPalmInk::Teal, EPalmInk::Steel, EPalmPlate::TealDoor, EGlow::Ruby, 0xF0CF7C},
    {EPalmSkin::PaleBrick, EPalmSkin::Cast, EPalmSkin::DarkCast, EPalmSkin::DarkCast, EPalmSkin::WineCloth, EPalmInk::Black, EPalmInk::Black, EPalmPlate::GateDoor, EGlow::Warm, 0xDAD2C2},
    {EPalmSkin::Sky, EPalmSkin::White, EPalmSkin::GoldTile, EPalmSkin::Cast, EPalmSkin::NavyCloth, EPalmInk::White, EPalmInk::Steel, EPalmPlate::SlatDoor, EGlow::Rose, 0x9CC8DA},
    {EPalmSkin::RoseStone, EPalmSkin::Cream, EPalmSkin::JetTile, EPalmSkin::DarkCast, EPalmSkin::WineCloth, EPalmInk::Walnut, EPalmInk::Slate, EPalmPlate::WalnutDoor, EGlow::Amber, 0xD3A58C},
    {EPalmSkin::Peach, EPalmSkin::Cream, EPalmSkin::TealTile, EPalmSkin::Cast, EPalmSkin::GreenCloth, EPalmInk::Forest, EPalmInk::Coal, EPalmPlate::GateDoor, EGlow::Aqua, 0xF0B486},
    {EPalmSkin::Brick, EPalmSkin::ShellStone, EPalmSkin::DarkCast, EPalmSkin::DarkCast, EPalmSkin::RedCloth, EPalmInk::Bone, EPalmInk::Black, EPalmPlate::GateDoor, EGlow::Warm, 0xA4523A}};

const FVector Right(1., 0., 0.), Down(0., -1., 0.), Out(0., 0., 1.);

// Lays surfaces metre by metre, and builds boxes whose edges are broken.
struct FMason
{
    FPalmModel& M;

    void Face(const FVector& A, const FVector& Along, const FVector& Low, double Wide, double High, EPalmSkin Skin, double U0, double V0, int32 Slot = FPalmModel::Solid) const
    {
        const FIntRect Is = PalmFrontArt::Cell(Skin);
        const auto Uv = [&Is](double U, double V) { return FVector2f(float((Is.Min.X + U * Is.Width()) / PalmFrontArt::Side), float((Is.Min.Y + V * Is.Height()) / PalmFrontArt::Side)); };
        for (double V = 0.; V < High - .05;)
        {
            const double Fv = FMath::Frac((V0 + V) / 100.), Hv = FMath::Max(FMath::Min((1. - Fv) * 100., High - V), .05);
            for (double U = 0.; U < Wide - .05;)
            {
                const double Fu = FMath::Frac((U0 + U) / 100.), Wu = FMath::Max(FMath::Min((1. - Fu) * 100., Wide - U), .05);
                const FVector P = A + Along * U + Low * V;
                M.Quad(P, P + Along * Wu, P + Along * Wu + Low * Hv, P + Low * Hv, Uv(Fu, Fv), Uv(FMath::Min(Fu + Wu / 100., 1.), FMath::Min(Fv + Hv / 100., 1.)), Slot);
                U += Wu;
            }
            V += Hv;
        }
    }

    // A box before the wall, without its back. Edge: how much is taken off along the sides of its front that are named, which are also the ones it shows.
    template <typename FLay, typename FCut> static void Shell(double R0, double R1, double U0, double U1, double O0, double O1, double Edge, int32 Sides, FLay&& Lay, FCut&& Cut)
    {
        const double L = Sides & ToLeft ? Edge : 0., R = Sides & ToRight ? Edge : 0., T = Sides & Above ? Edge : 0., B = Sides & Below ? Edge : 0.;
        const FVector A(R0 + L, U1 - T, O1), C(R1 - R, U0 + B, O1);
        Lay(A, Right, Down, C.X - A.X, A.Y - C.Y, A.X, -A.Y);
        if (Sides & ToLeft) { Lay(FVector(R0, U1, O0), Out, Down, O1 - L - O0, U1 - U0, O0, -U1); if (Edge > 0.) Cut(FVector(R0, U1, O1 - L), A, FVector(A.X, C.Y, O1), FVector(R0, U0, O1 - L)); }
        if (Sides & ToRight) { Lay(FVector(R1, U1, O1 - R), -Out, Down, O1 - R - O0, U1 - U0, -O1, -U1); if (Edge > 0.) Cut(FVector(C.X, A.Y, O1), FVector(R1, U1, O1 - R), FVector(R1, U0, O1 - R), C); }
        if (Sides & Above) { Lay(FVector(R0, U1, O0), Right, Out, R1 - R0, O1 - T - O0, R0, O0); if (Edge > 0.) Cut(FVector(R0, U1, O1 - T), FVector(R1, U1, O1 - T), FVector(C.X, A.Y, O1), A); }
        if (Sides & Below) { Lay(FVector(R0, U0, O1 - B), Right, -Out, R1 - R0, O1 - B - O0, R0, -O1); if (Edge > 0.) Cut(FVector(A.X, C.Y, O1), C, FVector(R1, U0, O1 - B), FVector(R0, U0, O1 - B)); }
    }
    void Slab(double R0, double R1, double U0, double U1, double O0, double O1, EPalmSkin Skin, double Edge = 1.5, int32 Sides = Round) const
    {
        if (R1 - R0 < .5 || U1 - U0 < .5) return;
        const FIntRect Is = PalmFrontArt::Cell(Skin);
        // Along the broken edge the surface is drawn out: two fingers wide, nobody sees that.
        const FVector2f Ua((Is.Min.X + 2.f) / PalmFrontArt::Side, (Is.Min.Y + 2.f) / PalmFrontArt::Side), Ub((Is.Max.X - 2.f) / PalmFrontArt::Side, (Is.Max.Y - 2.f) / PalmFrontArt::Side);
        Shell(R0, R1, U0, U1, O0, O1, Edge, Sides, [&](const FVector& A, const FVector& Along, const FVector& Low, double W, double H, double U, double V) { Face(A, Along, Low, W, H, Skin, U, V); },
            [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D) { M.Quad(A, B, C, D, Ua, Ub, FPalmModel::Solid); });
    }
    void Bar(double R0, double R1, double U0, double U1, double O0, double O1, EPalmInk Ink, double Edge = .8, int32 Sides = Round, float Light = 1.f) const
    {
        if (R1 - R0 < .2 || U1 - U0 < .2) return;
        Shell(R0, R1, U0, U1, O0, O1, Edge, Sides, [&](const FVector& A, const FVector& Along, const FVector& Low, double W, double H, double, double) { M.Quad(A, A + Along * W, A + Along * W + Low * H, A + Low * H, Ink, Light); },
            [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D) { M.Quad(A, B, C, D, Ink, Light * 1.12f); });
    }
    void Plate(double At, double Up, double O, double HalfWide, double HalfHigh, EPalmPlate Which, int32 Slot = FPalmModel::Solid, float Top = 0.f, float Low = 1.f, bool bTurned = false) const
    {
        const FIntRect Is = PalmFrontArt::Cell(Which);
        FVector2f A((Is.Min.X + .5f) / PalmFrontArt::Side, (Is.Min.Y + .5f + (Is.Height() - 1.f) * Top) / PalmFrontArt::Side), B((Is.Max.X - .5f) / PalmFrontArt::Side, (Is.Min.Y + .5f + (Is.Height() - 1.f) * Low) / PalmFrontArt::Side);
        if (bTurned) Swap(A.X, B.X);
        M.Quad(FVector(At - HalfWide, Up + HalfHigh, O), FVector(At + HalfWide, Up + HalfHigh, O), FVector(At + HalfWide, Up - HalfHigh, O), FVector(At - HalfWide, Up - HalfHigh, O), A, B, Slot);
    }
    // A plate on a box of its own.
    void Case(double At, double Up, double O0, double O1, double HalfWide, double HalfHigh, EPalmPlate Which, EPalmInk Ink) const
    {
        Bar(At - HalfWide, At + HalfWide, Up - HalfHigh, Up + HalfHigh, O0, O1, Ink, 1.2);
        Plate(At, Up, O1 + .15, HalfWide - 1.4, HalfHigh - 1.4, Which);
    }
    // What shines wears the picture of the boards.
    void Shine(double R0, double R1, double U0, double U1, double O0, double O1, EGlow Glow) const
    {
        const FVector2f Uv = PalmFrontArt::Glow(Glow);
        const auto Lay = [&](const FVector& A, const FVector& B, const FVector& C, const FVector& D) { M.Quad(A, B, C, D, Uv, Uv, FPalmModel::Lamp); };
        Shell(R0, R1, U0, U1, O0, O1, FMath::Min(1.2, (O1 - O0) * .4), Round, [&](const FVector& A, const FVector& Along, const FVector& Low, double W, double H, double, double) { Lay(A, A + Along * W, A + Along * W + Low * H, A + Low * H); }, Lay);
    }
    void Board(double At, double Up, double HalfWide, double HalfHigh, double O0, double O1, int32 Name, EPalmInk Ink, bool bBack) const
    {
        FVector2f A, B;
        PalmFrontArt::Board(Name, A, B);
        Bar(At - HalfWide - 2.5, At + HalfWide + 2.5, Up - HalfHigh - 2.5, Up + HalfHigh + 2.5, O0, O1, Ink, 1.6);
        const double Front = O1 + .2, Back = O0 - .2;
        M.Quad(FVector(At - HalfWide, Up + HalfHigh, Front), FVector(At + HalfWide, Up + HalfHigh, Front), FVector(At + HalfWide, Up - HalfHigh, Front), FVector(At - HalfWide, Up - HalfHigh, Front), A, B, FPalmModel::Lamp);
        if (bBack) M.Quad(FVector(At + HalfWide, Up + HalfHigh, Back), FVector(At - HalfWide, Up + HalfHigh, Back), FVector(At - HalfWide, Up - HalfHigh, Back), FVector(At + HalfWide, Up - HalfHigh, Back), A, B, FPalmModel::Lamp);
    }
    // A square light box that is read by whoever comes along the wall.
    void Blade(double At, double Up, double O0, double O1, double HalfHigh, int32 Which, EPalmInk Ink) const
    {
        FVector2f A, B;
        PalmFrontArt::Square(Which, A, B);
        constexpr double Half = 5.;
        const double U0 = Up - HalfHigh, U1 = Up + HalfHigh;
        M.Quad(FVector(At - Half, U1, O0), FVector(At - Half, U1, O1), FVector(At - Half, U0, O1), FVector(At - Half, U0, O0), A, B, FPalmModel::Lamp);
        M.Quad(FVector(At + Half, U1, O1), FVector(At + Half, U1, O0), FVector(At + Half, U0, O0), FVector(At + Half, U0, O1), A, B, FPalmModel::Lamp);
        for (const double U : {U0 - 2., U1}) Bar(At - Half - .8, At + Half + .8, U, U + 2., O0 - 2., O1 + 2., Ink, .5);
        Bar(At - Half - .8, At + Half + .8, U0, U1, O1, O1 + 2., Ink, .5);
    }
    // Under a roof: a round pane of light in a ring.
    void Spot(double At, double Up, double O, EGlow Glow) const
    {
        const FVector2f Uv = PalmFrontArt::Glow(Glow);
        const auto P = [&](int32 K, double R, double U) { const double A = UE_DOUBLE_TWO_PI * (K % 8) / 8. + .3927; return FVector(At + FMath::Cos(A) * R, U, O + FMath::Sin(A) * R); };
        for (int32 K = 0; K < 8; K += 2) M.Quad(P(K, 10., Up - 1.2), P(K + 1, 10., Up - 1.2), P(K + 2, 10., Up - 1.2), FVector(At, Up - 1.2, O), Uv, Uv, FPalmModel::Lamp);
        for (int32 K = 0; K < 8; ++K) M.Quad(P(K, 14., Up), P(K + 1, 14., Up), P(K + 1, 10.5, Up - 2.4), P(K, 10.5, Up - 2.4), EPalmInk::Chrome, .9f);
    }
    // A lamp on the wall that shines up and down.
    void Sconce(double At, double Up, double O, EGlow Glow) const
    {
        Bar(At - 7., At + 7., Up - 17., Up + 17., O, O + 2.2, EPalmInk::Brass, .8);
        Shine(At - 4.6, At + 4.6, Up - 11., Up + 11., O + 2.2, O + 10., Glow);
        for (const double U : {-13., 0., 11.}) Bar(At - 6., At + 6., Up + U, Up + U + 2., O + 2.2, O + 12., EPalmInk::Brass, .6);
    }
};

// Curtains in folds or a blind, see FPane::Veil, for a glass that has none behind it.
void Drape(const FMason& Is, double R0, double R1, double U0, double U1, float Veil)
{
    const int32 Kind = FMath::FloorToInt32(Veil);
    const double Share = Veil - Kind, O = 5.4;
    if (Kind < 1) return;
    if (Kind > 6)
    {
        const double High = (U1 - U0) * Share;
        Is.Face(FVector(R0, U1, O + 1.), Right, Down, R1 - R0, High, EPalmSkin::Blind, 0., 0.);
        Is.Bar(R0, R1, U1 - High - 2.5, U1 - High, O - .4, O + 2.2, EPalmInk::Bone, .5);
        return;
    }
    const EPalmInk Cloths[] = {EPalmInk::Cream, EPalmInk::Coral, EPalmInk::Mint, EPalmInk::Gold, EPalmInk::Rose, EPalmInk::Sky};
    const double Wide = (R1 - R0) * Share;
    const int32 Many = FMath::Max(FMath::RoundToInt32(Wide / 6.), 2);
    for (const double From : {R0, R1 - Wide})
        for (int32 K = 0; K < Many; ++K)
        {
            const double A = From + Wide * K / Many, B = From + Wide * (K + 1) / Many, Oa = O + (K & 1 ? 3.2 : 0.), Ob = O + (K & 1 ? 0. : 3.2);
            Is.M.Quad(FVector(A, U1, Oa), FVector(B, U1, Ob), FVector(B, U0, Ob), FVector(A, U0, Oa), Cloths[Kind - 1], K & 1 ? .72f : 1.02f);
        }
}

// Close before what has grown old, a piece of that picture. A: its upper left corner; from there it goes to the right and down along Low. Past: where along the picture it begins,
// V0 and V1: from which part of its height to which.
void Soil(FPalmModel& On, const FVector& A, const FVector& Low, double Long, double Tall, EPalmStain Kind, double Past, double V0, double V1)
{
    if (Long < 2. || Tall < 2.) return;
    FVector2f P, Q;
    PalmFrontStains::Where(Kind, 0, P, Q);
    const float Y0 = FMath::Lerp(P.Y, Q.Y, float(V0)), Y1 = FMath::Lerp(P.Y, Q.Y, float(V1));
    for (double R = 0.; R < Long - .5;)
    {
        const double F = FMath::Frac((Past + R) / PalmFrontStains::Wide), W = FMath::Max(FMath::Min((1. - F) * PalmFrontStains::Wide, Long - R), .5);
        const FVector L = A + Right * R, M = L + Right * W;
        On.Quad(L, M, M + Low * Tall, L + Low * Tall, FVector2f(FMath::Lerp(P.X, Q.X, float(F)), Y0), FVector2f(FMath::Lerp(P.X, Q.X, float(FMath::Min(F + W / PalmFrontStains::Wide, 1.))), Y1), FPalmModel::Solid);
        R += W;
    }
}
// What ran down from one place. Long: no farther than that.
void Spill(FPalmModel& On, double At, double Up, double O, double Half, double Long, EPalmStain Kind, int32 Which)
{
    const double Tall = PalmFrontStains::High(Kind), Is = FMath::Min(Long, Tall);
    if (Is < 6.) return;
    FVector2f P, Q;
    PalmFrontStains::Where(Kind, Which, P, Q);
    Q.Y = FMath::Lerp(P.Y, Q.Y, float(Is / Tall));
    On.Quad(FVector(At - Half, Up, O), FVector(At + Half, Up, O), FVector(At + Half, Up - Is, O), FVector(At - Half, Up - Is, O), P, Q, FPalmModel::Solid);
}

// Canvas on an iron frame: it hangs through a little, is as thick as cloth is, and has a hem of tongues, one to a stripe.
void Awning(const FMason& Is, FMade& Made, double R0, double R1, double Top, double From, double Reach, double Drop, EPalmSkin Cloth, EPalmInk Iron)
{
    constexpr int32 Steps = 3;
    FVector2D At[Steps + 1];
    for (int32 K = 0; K <= Steps; ++K) { const double T = double(K) / Steps; At[K] = FVector2D(From + Reach * T, Top - Drop * T - 7. * T * (1. - T)); }
    double Laid = 0.;
    for (int32 K = 0; K < Steps; ++K)
    {
        const FVector Way = FVector(0., At[K + 1].Y - At[K].Y, At[K + 1].X - At[K].X), Low = Way.GetSafeNormal();
        const double Long = Way.Size();
        Is.Face(FVector(R0, At[K].Y, At[K].X), Right, Low, R1 - R0, Long, Cloth, 0., Laid);
        Is.Face(FVector(R1, At[K].Y - 1.2, At[K].X), -Right, Low, R1 - R0, Long, Cloth, 0., Laid);
        const double Tall = PalmFrontStains::High(EPalmStain::Runs);
        Soil(Made.Dirt, FVector(R0, At[K].Y, At[K].X) + FVector(0., Low.Z, -Low.Y) * .6, Low, R1 - R0, Long, EPalmStain::Runs, FMath::Abs(R0) * 1.7, Laid / Tall, (Laid + Long) / Tall);
        Laid += Long;
    }
    const double Edge = At[Steps].X, Up = At[Steps].Y;
    const FIntRect Skin = PalmFrontArt::Cell(Cloth);
    for (double R = R0; R < R1 - 2.; R += 12.5)
    {
        const double Wide = FMath::Min(12.5, R1 - R), U = FMath::Frac((R - R0) / 100.), X = (Skin.Min.X + (U + .01) * Skin.Width()) / PalmFrontArt::Side, Xb = (Skin.Min.X + FMath::Min(U + Wide / 100. - .01, 1.) * Skin.Width()) / PalmFrontArt::Side;
        // M_PalmAwning goes by the place in the picture to know how far below the tube a point hangs: from a tenth of it at the top to .32 at the foot.
        const auto Y = [&Skin](double Down) { return float((Skin.Min.Y + (.1 + .22 * Down / 18.) * Skin.Height()) / PalmFrontArt::Side); };
        constexpr double Downs[] = {0., 6., 12., 18.}, In[] = {0., 0., 0., .22};
        for (int32 K = 0; K < 3; ++K)
            Made.Flaps.Quad(FVector(R + Wide * In[K], Up - Downs[K], Edge), FVector(R + Wide * (1. - In[K]), Up - Downs[K], Edge), FVector(R + Wide * (1. - In[K + 1]), Up - Downs[K + 1], Edge), FVector(R + Wide * In[K + 1], Up - Downs[K + 1], Edge),
                FVector2f(float(X), Y(Downs[K])), FVector2f(float(Xb), Y(Downs[K + 1])), FPalmModel::Solid);
    }
    // The frame: a tube along the hem, arms back to the wall, and the roller it winds up on.
    Is.M.Pipe(FVector(R0 + 1., Up - 2., Edge - 2.5), FVector(R1 - 1., Up - 2., Edge - 2.5), 1.6, Iron, .9f, 6);
    const int32 Arms = FMath::Max(2, FMath::RoundToInt32((R1 - R0) / 190.) + 1);
    for (int32 K = 0; K < Arms; ++K)
    {
        const double R = FMath::Lerp(R0 + 6., R1 - 6., double(K) / (Arms - 1));
        Is.M.Pipe(FVector(R, Up - 3., Edge - 3.), FVector(R, Up - 10., From + 1.), 1.3, Iron, .85f, 5);
        Is.M.Pipe(FVector(R, Up - 5., Edge * .5 + From * .5), FVector(R, Top - 5., From + 1.), 1.1, Iron, .8f, 5);
        Is.Bar(R - 3., R + 3., Up - 16., Up - 4., From, From + 2., Iron, .5);
    }
    Is.Bar(R0 - 1., R1 + 1., Top - 6., Top + 3., From, From + 9., Iron, 2.);
}

struct FBare { double A = 0., B = 0.; bool bDoor = false; };        // a stretch of wall with nothing on it

// What people screw to a wall, one beside the other as far as there is room.
void Furnish(const FMason& Is, FMade& Made, const FBare& Bare, double O, double Low, double Top, const FScheme& Look, bool bStreet, double Path, FRandomStream& Dice)
{
    enum EItem : int32 { Pipe, Meters, Breaker, Bell, Letters, Notice, Bill, Cooler, Conduit, Menu, Items };
    constexpr double Halves[Items] = {6., 36., 21., 8., 24., 19., 14., 35., 3., 23.};
    TArray<int32> Order;
    if (Bare.bDoor) Order.Add(Dice.FRand() < .5f ? Bell : Letters);
    if (Dice.FRand() < .8f) Order.Add(Pipe);
    const int32 Others[] = {Meters, Notice, Cooler, Breaker, Bill, Conduit, Menu, Meters};
    for (int32 K = Dice.RandRange(0, 7), N = 0; N < 8; ++N, ++K) if (Dice.FRand() < (bStreet ? .55f : .75f)) Order.Add(Others[K % 8]);
    double X = Bare.A + 9.;
    int32 Hung = 0;
    for (const int32 Item : Order)
    {
        const double Half = Halves[Item];
        if (Item == Menu && !bStreet) continue;
        if (X + Half * 2. > Bare.B - 9. || Hung >= (bStreet ? 3 : 4)) continue;
        const double At = X + Half;
        X = At + Half + Dice.FRandRange(14.f, 46.f);
        ++Hung;
        // Half of its width, and from and up to where above the ground it hangs; 0 is up to the top. A thin line hides nothing.
        constexpr double Hides[Items][3] = {{7.5, 0., 0.}, {36., 118., 0.}, {21., 0., 0.}, {8., 134., 162.}, {25., 108., 149.}, {18., 158., 194.}, {13., 138., 170.}, {35., 200., 0.}, {0., 0., 0.}, {22., 118., 190.}};
        if (const double* const Its = Hides[Item]; Its[0] > 0.) Made.Screwed.Emplace(FVector(O, -At - Its[0], Low + Its[1]), FVector(O + 16., -At + Its[0], Its[2] > 0. ? Low + Its[2] : Top));
        switch (Item)
        {
        case Pipe:
        {
            const double R = O + 7.;
            Is.M.Pipe(FVector(At, Low + 16., R), FVector(At, Top - 3., R), 4.4, Look.Iron, .92f, 8);
            Is.M.Pipe(FVector(At, Low + 7., R + 12.), FVector(At, Low + 17., R), 4.4, Look.Iron, .85f, 8);
            for (double U = Low + 58.; U < Top - 20.; U += 118.) { Spill(Made.Dirt, At + (int32(At) & 1 ? 8. : -8.), U, O + .6, 9., 26. + FMath::Frac(At * .37 + U * .013) * 40., EPalmStain::Rust, int32(At + U)); Is.Bar(At - 7.5, At + 7.5, U, U + 3.5, O, O + 3., EPalmInk::Slate, .6); Is.M.Pipe(FVector(At, U - .6, R), FVector(At, U + 4., R), 5.4, EPalmInk::Slate, .8f, 8); }
            break;
        }
        case Meters:
            for (int32 K = 0; K < 2; ++K)
            {
                const double R = At - 18. + K * 36.;
                Is.Case(R, Low + 142., O, O + 13., 15., 20., EPalmPlate::Meter, EPalmInk::Steel);
                Spill(Made.Dirt, R + 3., Low + 122., O + .6, 15., 44. + K * 22., EPalmStain::Rust, int32(At) + K);
                Is.M.Pipe(FVector(R, Low + 162., O + 6.), FVector(R, Low + 196. + K * 9., O + 6.), 1.7, EPalmInk::Steel, .9f, 6);
                Is.M.Pipe(FVector(R, Low + 196. + K * 9., O + 6.), FVector(At + 34., Low + 196. + K * 9., O + 6.), 1.7, EPalmInk::Steel, .95f, 6);
                Is.M.Pipe(FVector(At + 34. - K * 5., Low + 196. + K * 9., O + 6.), FVector(At + 34. - K * 5., Top - 4., O + 6.), 1.7, EPalmInk::Steel, .9f, 6);
            }
            break;
        case Breaker:
            Is.Case(At, Low + 122., O, O + 17., 20., 30., EPalmPlate::Breaker, EPalmInk::Slate);
            Spill(Made.Dirt, At + 4., Low + 92., O + .6, 20., 62., EPalmStain::Rust, int32(At));
            Is.M.Pipe(FVector(At - 9., Low, O + 8.), FVector(At - 9., Low + 93., O + 8.), 2.4, EPalmInk::Steel, .85f, 6);
            Is.M.Pipe(FVector(At + 8., Low + 151., O + 8.), FVector(At + 8., Top - 4., O + 8.), 1.7, EPalmInk::Steel, .9f, 6);
            break;
        case Bell: Is.Case(At, Low + 148., O, O + 3., 7.5, 13., EPalmPlate::Bell, EPalmInk::Brass); break;
        case Letters:
            Is.Case(At, Low + 128., O, O + 13., 23., 18., EPalmPlate::Boxes, EPalmInk::Brass);
            Is.Bar(At - 25., At + 25., Low + 146., Low + 148., O, O + 18., EPalmInk::Brass, .6);
            break;
        case Notice: Is.Case(At, Low + 176., O, O + 1.4, 17., 17., EPalmPlate::Notice, EPalmInk::Steel); break;
        case Bill: Is.Plate(At, Low + 154., O + .5, 12., 15., Dice.FRand() < .5f ? EPalmPlate::Cat : EPalmPlate::Dial); break;
        case Cooler:
        {
            // Out of the reach of heads.
            const double U = FMath::Min(Low + 248., Top - 26.);
            Is.Bar(At - 33., At + 33., U - 21., U + 21., O, O + 34., EPalmInk::Bone, 2.);
            Is.Face(FVector(At - 29., U + 17., O + 34.3), Right, Down, 58., 34., EPalmSkin::Louvre, 0., 0.);
            for (const double R : {At - 26., At + 26.}) { Is.M.Pipe(FVector(R, U - 44., O + 1.), FVector(R, U - 21., O + 30.), 1.5, EPalmInk::Slate, .8f, 5); Spill(Made.Dirt, R, U - 43., O + .6, 11., 74., EPalmStain::Rust, int32(R)); }
            Spill(Made.Dirt, At + 4., U - 20., O + .6, 30., 84., EPalmStain::Drip, int32(At));
            Is.M.Pipe(FVector(At + 28., U - 21., O + 5.), FVector(At + 28., Low + 26., O + 3.), 1.1, EPalmInk::Bone, .8f, 5);
            break;
        }
        case Conduit: Is.M.Pipe(FVector(At, Low, O + 2.), FVector(At, Top - 4., O + 2.), 1.7, EPalmInk::Steel, .88f, 6); break;
        case Menu:
            Is.Case(At, Low + 150., O, O + 6., 20., 29., EPalmPlate::Menu, Look.Sash);
            Is.Bar(At - 15., At + 15., Low + 184., Low + 187., O + 6., O + 13., EPalmInk::Brass, .8);
            Is.Shine(At - 12., At + 12., Low + 182.4, Low + 183.8, O + 7., O + 12., EGlow::Warm);
            break;
        default: break;
        }
    }
    // Low down: a grille for the cellar, or a pot with something green.
    const double Middle = (Bare.A + Bare.B) * .5;
    if (Bare.B - Bare.A > 74. && Dice.FRand() < .5f)
    {
        if (!bStreet || Dice.FRand() < .45f || O + 50. + Elbows > Path)
        {
            Is.Case(Middle, Low + 44., O, O + 2., 22., 12., EPalmPlate::Vent, EPalmInk::Steel);
            Made.Screwed.Emplace(FVector(O, -Middle - 23., Low + 31.), FVector(O + 4., -Middle + 23., Low + 57.));
        }
        else
        {
            const FVector Foot(Middle, Low, O + 27.);
            Is.M.Lathe(Foot, {{15.f, 0.f}, {17.f, 3.f}, {21.f, 30.f}, {24.f, 34.f}, {24.f, 40.f}, {21.f, 40.f}, {20.f, 36.f}, {0.f, 36.f}}, 12, Look.Iron == EPalmInk::Steel ? EPalmInk::Terra : EPalmInk::Bone, 1.f, .1f);
            const EPalmPlate Green = Dice.FRand() < .5f ? EPalmPlate::Fronds : Dice.FRand() < .5f ? EPalmPlate::Bloom : EPalmPlate::Leaves;
            const FVector Was = Is.M.Origin;
            for (int32 K = 0; K < 3; ++K) { Is.M.Origin = FVector(Foot.X, Low, Foot.Z); Is.M.Yaw = K * 60. - 60.; Is.Plate(0., 72., 0., 38., 38., Green, FPalmModel::Cut, 0.f, 1.f, K == 1); }
            Is.M.Origin = Was;
            Is.M.Yaw = 0.;
            Made.Bodies.Emplace(FVector(O, -Middle - 22., Low), FVector(O + 50., -Middle + 22., Low + 60.));
        }
    }
}
}

FLinearColor WallSeen(int32 Look)
{
    const uint32 Hex = Schemes[(Look % Looks + Looks) % Looks].Seen;
    return FLinearColor((Hex >> 16 & 255) / 255.f, (Hex >> 8 & 255) / 255.f, (Hex & 255) / 255.f);
}

#include "PalmBoardwalk.inl"

void Storey(const FWall& Wall, FMade& Made)
{
    if (Wall.Boardwalk >= 0 && Wall.Boardwalk < PalmBoardwalk::Count) { WalkShop(Wall, Made); return; }
    FRandomStream Dice(int32(Wall.Seed & 0x7fffffffu));
    for (int32 K = 0; K < 3; ++K) Dice.FRand();     // its first numbers are alike for seeds that are
    const FScheme& Look = Schemes[Wall.Look % Looks];
    Made.Far.bInside = Made.Near.bInside = false;
    const FMason Far{Made.Far}, Near{Made.Near};
    const double Front = Wall.bStreet ? Depth : 0., Face = Wall.bStreet ? Front + Proud : 15., Low = Wall.Ground, Top = Wall.Eave > 0. ? FMath::Min(Wall.Eave - 4., 386.) : 386.;
    const double Cornice = Wall.Eave > 0. ? 11. : 15.;
    struct FOpen { FHole Is; double X0, X1, Y0, Y1; };
    TArray<FOpen> Opens;
    for (const FHole& Hole : Wall.Holes)
    {
        const double Half = Hole.Wide * .5 + (Hole.Kind == EHole::Taken ? 0. : 3.);
        Opens.Add({Hole, Hole.At - Half, Hole.At + Half, Hole.Low - 3., Hole.High + 3.});
    }
    Opens.Sort([](const FOpen& A, const FOpen& B) { return A.X0 < B.X0; });
    const auto Body = [&Made](double R0, double R1, double U0, double U1, double O) { if (R1 - R0 > 2. && U1 - U0 > 2.) Made.Bodies.Emplace(FVector(0., -R1, U0), FVector(O, -R0, U1)); };

    // The bare stretches between what is there, and the piers that fill them.
    TArray<FBare> Bares;
    double X = Wall.Left;
    bool bAfterDoor = false, bAfterTaken = false;
    for (int32 I = 0; I <= Opens.Num(); ++I)
    {
        const bool bLast = I == Opens.Num(), bTaken = !bLast && Opens[I].Is.Kind == EHole::Taken, bDoor = !bLast && Opens[I].Is.Kind == EHole::Door;
        const double To = bLast ? Wall.Right : Opens[I].X0 - (bTaken ? 0. : Trim);
        if (To - X > 1.)
        {
            Bares.Add({X, To, bDoor || bAfterDoor});
            if (Wall.bStreet && To - X > (bTaken || bAfterTaken ? 12. : 1.))
            {
                Far.Slab(X, To, Low - 6., Top, 0., Front, Look.Wall, 1.5, (I == 0 || bAfterTaken ? ToLeft : 0) | (bLast || bTaken ? ToRight : 0));
                Far.Slab(X, To, Low - 6., Low + 24., Front - 2., Front + Proud, Look.Base, 1.5, Above | (bAfterDoor || bAfterTaken || I == 0 ? ToLeft : 0) | (bDoor || bTaken || bLast ? ToRight : 0));
                Body(X, To, Low - 6., Top, Front);
            }
        }
        if (bLast) break;
        const FOpen& Open = Opens[I];
        if (!bTaken && Wall.bStreet)
        {
            const double A = Open.X0 - Trim, B = Open.X1 + Trim;
            Far.Slab(A, B, Open.Y1 + Trim, Top, 0., Front, Look.Wall, 0., 0);
            Body(A, B, Open.Y1, Top, Front);
            if (!bDoor)
            {
                Far.Slab(A, B, Low - 6., Open.Y0 - 9., 0., Front, Open.Is.Kind == EHole::Shop ? Look.Riser : Look.Wall, 0., 0);
                Far.Slab(A, B, Low - 6., Low + 24., Front - 2., Front + Proud, Look.Base, 1.5, Above);
                Body(A, B, Low - 6., Open.Y0, Front);
            }
        }
        X = Open.X1 + (bTaken ? 0. : Trim);
        bAfterDoor = bDoor;
        bAfterTaken = bTaken;
    }
    const TArray<FBare> Whole = Bares;          // before anything hangs there
    // One band over the whole, but not over what is another's.
    if (Wall.bStreet)
        for (int32 I = 0; I <= Opens.Num(); ++I)
        {
            // From one thing that stands there to the next.
            int32 First = I - 1;
            if (I > 0 && Opens[I - 1].Is.Kind != EHole::Taken) continue;
            int32 Next = I;
            while (Next < Opens.Num() && Opens[Next].Is.Kind != EHole::Taken) ++Next;
            const double A = First < 0 ? Wall.Left : Opens[First].X1, B = Next < Opens.Num() ? Opens[Next].X0 : Wall.Right;
            if (B - A < 12.) continue;
            Far.Slab(A - (First < 0 ? 3. : 0.), B + (Next < Opens.Num() ? 0. : 3.), Top - Cornice, Top, 0., Front + 8., Look.Frame, 2.5);
            Far.Slab(A, B, Top - Cornice - 6., Top - Cornice, 0., Front + 4., Look.Frame, 1.5, Below | ToLeft | ToRight);
        }

    const int32 Mood = int32(Wall.Seed / 11u % 100u);
    int32 Signs = 0, Before = INDEX_NONE;       // Before: the room behind the last window of a flat
    for (const FOpen& Open : Opens)
    {
        const EHole Kind = Open.Is.Kind;
        if (Kind == EHole::Taken) continue;
        const double X0 = Open.X0, X1 = Open.X1, Y0 = Open.Y0, Y1 = Open.Y1, Mid = (X0 + X1) * .5, Wide = X1 - X0;
        const EPalmSkin Frame = Look.Frame;
        const bool bDoor = Kind == EHole::Door, bShop = Kind == EHole::Shop;
        const double Foot = bDoor ? Low - 2. : Y0;
        // The frame, whose inner sides are how deep the wall is.
        Far.Slab(X0 - Trim, X0, Foot, Y1 + Trim, 0., Face, Frame, 1.5, ToLeft | ToRight | Above);
        Far.Slab(X1, X1 + Trim, Foot, Y1 + Trim, 0., Face, Frame, 1.5, ToLeft | ToRight | Above);
        Far.Slab(X0, X1, Y1, Y1 + Trim, 0., Face, Frame, 1.5, Above | Below);
        if (!Wall.bStreet) { Body(X0 - Trim, X0, Foot, Y1 + Trim, Face); Body(X1, X1 + Trim, Foot, Y1 + Trim, Face); }
        if (!bDoor)
        {
            Far.Slab(X0 - Trim - 5., X1 + Trim + 5., Y0 - 9., Y0, 0., Face + 7., Frame, 2.);
            if (!Wall.bStreet) Body(X0 - Trim - 5., X1 + Trim + 5., Y0 - 9., Y0, Face + 7.);
        }
        // The frame is narrower than the rays are apart, and the ledge reaches past it: no paper is to hang under either. A door leaf no ray finds at all.
        const double Past = bDoor ? 0. : 5.;
        Made.Screwed.Emplace(FVector(Front, -(X1 + Trim + Past), bDoor ? Foot : Y0 - 9.), FVector(Face, -(X0 - Trim - Past), Y1 + Trim));
        const EPalmInk Sash = Look.Sash;
        const auto Casement = [&](double A, double B, double U0, double U1, int32 Uprights, double Rail, double W)
        {
            Far.Bar(A, A + W, U0, U1, 4., 11., Sash, .8, ToRight); Far.Bar(B - W, B, U0, U1, 4., 11., Sash, .8, ToLeft);
            Far.Bar(A + W, B - W, U1 - W, U1, 4., 11., Sash, .8, Below); Far.Bar(A + W, B - W, U0, U0 + W, 4., 11., Sash, .8, Above);
            for (int32 K = 1; K <= Uprights; ++K) { const double R = FMath::Lerp(A, B, double(K) / (Uprights + 1)); Far.Bar(R - W * .4, R + W * .4, U0 + W, U1 - W, 4., 10., Sash, .6, ToLeft | ToRight); }
            if (Rail > 0.) Far.Bar(A + W, B - W, Rail - W * .4, Rail + W * .4, 4., 10.5, Sash, .6, Above | Below);
        };
        const float Roll = Dice.FRand();
        if (bShop)
        {
            ++Made.Windows;
            const bool bTrade = Wall.bBusy ? Roll < .74f : Roll < .42f, bShut = Roll > .90f, bPierced = !bTrade && !bShut && Roll > .80f;
            const int32 Name = Open.Is.Name;
            if (bShut)
            {
                const EPalmSkin Steel = Dice.FRand() < .5f ? EPalmSkin::Shutter : Dice.FRand() < .5f ? EPalmSkin::GreenShutter : EPalmSkin::CoralShutter;
                Far.Slab(X0, X1, Y0 + 5., Y1 - 26., 3., 7., Steel, 0., 0);
                Far.Bar(X0, X1, Y0, Y0 + 6., 3., 9., EPalmInk::Steel, 1., Above);
                Far.Bar(X0, X1, Y1 - 27., Y1, 3., 19., Sash, 3., Below);
                for (const double R : {X0, X1 - 5.}) Far.Bar(R, R + 5., Y0, Y1 - 27., 3., 11., EPalmInk::Steel, .8, ToLeft | ToRight);
                Near.Bar(Mid - 9., Mid + 9., Y0 + 9., Y0 + 13., 7., 11., EPalmInk::Slate, .8);
            }
            else
            {
                Casement(X0, X1, Y0, Y1, Roll < .3f ? 2 : 1, Y0 + (Y1 - Y0) * .77, 6.);
                const int32 Room = bPierced ? Mood % 2 : bTrade ? PalmFrontArt::RoomOf(Name) : Dice.RandRange(0, 5);
                const float Veil = bPierced || bTrade ? 0.f : Roll < .62f ? Dice.RandRange(1, 6) + Dice.FRandRange(.14f, .30f) : Dice.RandRange(7, 8) + Dice.FRandRange(.3f, .8f);
                Made.Panes.Add({Mid, (Y0 + Y1) * .5, Wide, Y1 - Y0, Room, bTrade || Room != 5, Room != 5 && Dice.FRand() < .55f ? Dice.FRandRange(1.f, 60.f) : 0.f, Veil,
                    float(FMath::Clamp(Y0 - Low - 20., 4., 60.))});
                if (bPierced) Far.Face(FVector(X0, Y1, 16.), Right, Down, Wide, Y1 - Y0, EPalmSkin::Screen, 0., 0., FPalmModel::Cut);
                else if (!bTrade) { if (Wall.bVeils) Drape(Far, X0 + 5., X1 - 5., Y0 + 4., Y1 - 5., Veil); }
                else if (Dice.FRand() < .7f)
                {
                    // The word every shop has in its window.
                    const double R = Dice.FRand() < .5f ? X0 + 40. : X1 - 40.;
                    FVector2f A, B;
                    PalmFrontArt::Square(Room == 6 && Name % 2 == 0 ? 2 : Room == 7 && Name % 2 ? 3 : Name % 3 == 0 ? 1 : Name % 3 == 1 ? 4 : 5, A, B);
                    const double U = Y0 + 118.;
                    Near.Bar(R - 23., R + 23., U - 23., U + 23., 7., 11.6, EPalmInk::Black, .8);
                    Near.M.Quad(FVector(R - 22., U + 22., 11.8), FVector(R + 22., U + 22., 11.8), FVector(R + 22., U - 22., 11.8), FVector(R - 22., U - 22., 11.8), A, B, FPalmModel::Lamp);
                }
            }
            if (Wall.bStreet && (bTrade || bShut || (bPierced && Signs == 0)))
            {
                ++Signs;
                ++Made.Signs;
                if (Wall.Eave > 0.)
                {
                    // It hangs under the slab, and is read from both sides.
                    const double U = Wall.Eave - 27.;
                    Far.Board(Mid, U, 148., 18., 104., 111., Name, Look.Iron, true);
                    for (const double R : {Mid - 118., Mid + 118.}) Far.M.Pipe(FVector(R, U + 19., 107.5), FVector(R, Wall.Eave + 1., 107.5), 1.2, EPalmInk::Slate, .9f, 5);
                }
                else
                {
                    const double U = Top - 24.;
                    Far.Board(Mid, U, 164., 20.5, Front + 10., Front + 17., Name, Look.Iron, false);
                    for (const double R : {Mid - 120., Mid, Mid + 120.}) Far.Bar(R - 2., R + 2., U - 12., U + 12., Front, Front + 10., EPalmInk::Slate, .4);
                    for (const double R : {Mid - 96., Mid + 96.})
                    {
                        // Lamps that bend over it from above.
                        Near.M.Pipe(FVector(R, Top + 1., Front + 6.), FVector(R, Top + 20., Front + 24.), 1.2, EPalmInk::Slate, .9f, 5);
                        Near.M.Pipe(FVector(R, Top + 20., Front + 24.), FVector(R, Top + 17., Front + 40.), 1.2, EPalmInk::Slate, .9f, 5);
                        Near.M.Lathe(FVector(R, Top + 6., Front + 42.), {{8.f, 0.f}, {7.f, 4.f}, {3.f, 9.f}, {1.5f, 12.f}}, 8, Look.Iron, .9f, .3f);
                        Near.Shine(R - 3.5, R + 3.5, Top + 4.5, Top + 7., Front + 38.5, Front + 45.5, EGlow::Warm);
                    }
                    if (!bShut && Roll < .5f)
                    {
                        // Below the sign, and well above every head.
                        const double Head = Y1 + Trim + 1.;
                        Awning(Far, Made, X0 - 8., X1 + 8., FMath::Min(Head + 6., U - 24.), Front, 104., 34., Look.Cloth, EPalmInk::Slate);
                        Made.Hems.Add({FVector(Mid, FMath::Min(Head + 6., U - 24.) - 52., Front + 104.), Wide + 16.});
                        ++Made.Awnings;
                    }
                }
                Made.Lamps.Add({FVector(Mid, FMath::Min(Top - 40., 330.), Front + 70.), int32(EGlow::Warm), true});
            }
        }
        else if (bDoor)
        {
            ++Made.Doors;
            const double Sill = FMath::Max(Open.Is.Low, Low), Head = FMath::Min(Sill + 218., Y1 - 30.);
            // As many steps as it takes, none higher than one climbs without thinking.
            const int32 Steps = Sill - Low < 3. ? 0 : FMath::Max(1, FMath::CeilToInt32((Sill - Low) / 14.));
            for (int32 K = 0; K < Steps; ++K)
            {
                const double U0 = FMath::Lerp(Low, Sill, double(K) / Steps), U1 = FMath::Lerp(Low, Sill, double(K + 1) / Steps), Reach = Face + 4. + (Steps - 1 - K) * 31.;
                const double Side = K == Steps - 1 ? 0. : Trim + 2.;
                Far.Slab(X0 - Side, X1 + Side, K ? U0 : Low - 6., U1, 0., Reach, Mood % 2 ? EPalmSkin::Chips : EPalmSkin::DarkChips, 1.8);
                Body(X0 - Side, X1 + Side, Low - 6., U1, Reach);
            }
            if (Steps == 0) Far.Slab(X0, X1, Low - 6., Sill + 1., 0., Face, EPalmSkin::Chips, 1.);
            const bool bGlass = Roll < .45f;
            Casement(X0, X1, Sill, Y1, bGlass ? 1 : 0, Head + 3., 7.);
            const int32 Hall = Mood % 2;
            if (bGlass)
            {
                Made.Panes.Add({Mid, (Sill + Y1) * .5, Wide, Y1 - Sill, Hall, true, Dice.FRand() < .4f ? Dice.FRandRange(1.f, 60.f) : 0.f, 0.f, 3.f});
                Far.Bar(X0 + 7., X1 - 7., Sill, Sill + 24., 4., 9., Sash, .8, Above);
                Far.Bar(X0 + 7., X1 - 7., Sill + 94., Sill + 99., 4., 9., Sash, .6, Above | Below);
            }
            else
            {
                Made.Panes.Add({Mid, (Head + Y1) * .5, Wide, Y1 - Head, Hall, true, 0.f, 0.f, float(Head - Sill)});
                const EPalmPlate Leaf = Dice.FRand() < .7f ? Look.Door : EPalmPlate(Dice.RandRange(0, 5));
                const double Half = (Wide - 14.) * .25;
                Far.Plate(X0 + 7. + Half, (Sill + Head) * .5, 7.6, Half - .6, (Head - Sill) * .5, Leaf, FPalmModel::Solid, 0.f, 1.f, true);
                Far.Plate(X1 - 7. - Half, (Sill + Head) * .5, 7.6, Half - .6, (Head - Sill) * .5, Leaf);
                Far.Bar(Mid - 2., Mid + 2., Sill, Head, 3., 9.2, Sash, .7, ToLeft | ToRight);
                Far.Bar(X0 + 7., X1 - 7., Sill, Sill + 1.5, 3., 10., EPalmInk::Brass, .5, Above);
            }
            for (const double R : {Mid - 10., Mid + 10.})
            {
                Near.M.Pipe(FVector(R, Sill + 84., 14.), FVector(R, Sill + 128., 14.), 1.5, EPalmInk::Brass, 1.f, 8);
                for (const double U : {Sill + 89., Sill + 123.}) Near.M.Pipe(FVector(R, U, 8.), FVector(R, U, 14.), 1.1, EPalmInk::Brass, .9f, 6);
            }
            Near.Plate(Mid, FMath::Min(Head + 30., Y1 - 14.), 11.4, 19., 6.6, EPalmPlate::Number, FPalmModel::Solid, Mood % 4 * .25f + .004f, Mood % 4 * .25f + .246f);
            // A lamp on either side, and a roof where the house has none.
            for (const double R : {X0 - Trim - 18., X1 + Trim + 18.})
                if (Bares.ContainsByPredicate([R](const FBare& Each) { return R - 9. > Each.A && R + 9. < Each.B; }))
                {
                    Far.Sconce(R, Low + 226., Front, EGlow::Warm);
                    Made.Lamps.Add({FVector(R, Low + 226., Front + 26.), int32(EGlow::Warm), false});
                }
            if (Wall.Eave <= 0. && Wall.bStreet)
            {
                const double U = Y1 + Trim + 5., A = X0 - Trim - 16., B = X1 + Trim + 16., Reach = 92.;
                Far.Slab(A, B, U, U + 13., 0., Reach, Look.Frame, 3.);
                Far.Slab(A + 3., B - 3., U + 13., U + 17., 0., Reach - 6., Look.Riser, 1.);
                Far.Shine(A + 4., B - 4., U + 4.8, U + 7.4, Reach - .4, Reach + 1.8, Look.Neon);
                for (const double R : {Mid - 52., Mid + 52.}) Far.Spot(R, U, 56., EGlow::Warm);
                Made.Lamps.Add({FVector(Mid, U - 12., 60.), int32(EGlow::Warm), true});
                Made.Hems.Add({FVector(Mid, U, Reach), B - A});
            }
            else if (Wall.Eave > 0. && Roll < .55f)
            {
                // Under the slab, for whoever comes along the wall.
                const double U = Wall.Eave - 38., R = X1 + Trim + 34.;
                Far.Blade(R, U, 52., 100., 24., Mood % 2, Look.Iron);
                for (const double O : {58., 94.}) Far.M.Pipe(FVector(R, U + 25., O), FVector(R, Wall.Eave + 1., O), 1.1, EPalmInk::Slate, .9f, 5);
            }
        }
        else
        {
            // A window of those who live there.
            ++Made.Windows;
            const bool bSlit = Kind == EHole::Slit;
            Casement(X0, X1, Y0, Y1, bSlit ? 0 : Roll < .5f ? 1 : 2, Y0 + (Y1 - Y0) * (bSlit ? .5 : .58), 4.6);
            int32 Room = bSlit ? (Roll < .5f ? 4 : 5) : Roll < .30f ? 2 : Roll < .48f ? 3 : Roll < .70f ? 4 : 5;
            if (Room == Before && Room != 5) Room = Room == 4 ? 2 : Room + 1;
            Before = Room;
            const float What = Dice.FRand(), Veil = !bSlit && What < .45f ? Dice.RandRange(1, 6) + Dice.FRandRange(.16f, .34f) : What < .85f ? Dice.RandRange(7, 8) + Dice.FRandRange(.25f, .85f) : 0.f;
            Made.Panes.Add({Mid, (Y0 + Y1) * .5, Wide, Y1 - Y0, Room, Room != 5, !bSlit && Room != 5 && Dice.FRand() < .35f ? Dice.FRandRange(1.f, 60.f) : 0.f, Veil,
                float(FMath::Min(bSlit ? 150. : 95., 290. - (Y1 - Y0)))});
            if (Wall.bVeils) Drape(Far, X0 + 4., X1 - 4., Y0 + 4., Y1 - 4., Veil);
            const float Extra = Dice.FRand();
            const bool bBeside = Face + 22. + Elbows <= Wall.Path;
            if (bSlit) continue;
            if (Extra < .30f)
            {
                // Iron before it, as on a ground floor.
                const double O = Face - 3.;
                for (double R = X0 + 6.; R < X1 - 3.; R += 13.) Near.M.Pipe(FVector(R, Y0, O), FVector(R, Y1, O), .8, EPalmInk::Black, .95f, 5);
                for (const double U : {Y0 + 12., (Y0 + Y1) * .5, Y1 - 12.}) Near.Bar(X0, X1, U - 1.2, U + 1.2, O - .4, O + .6, EPalmInk::Black, 0., Above | Below);
            }
            else if (Extra < .52f && bBeside)
            {
                // A box in the window that cools the room and drips.
                const double U0 = Y0 + 1., U1 = Y0 + 41.;
                Far.Bar(Mid - 32., Mid + 32., U0, U1, 5., Face + 22., EPalmInk::Bone, 2.);
                Near.Face(FVector(Mid - 28., U1 - 4., Face + 22.3), Right, Down, 56., 32., EPalmSkin::Louvre, 0., 0.);
                Body(Mid - 32., Mid + 32., U0, U1, Face + 22.);
            }
            else if (Extra < .74f && bBeside)
            {
                const double U = Y0 - 10.;
                Far.Slab(X0 + 6., X1 - 6., U - 17., U + 2., 0., Face + 22., Mood % 2 ? EPalmSkin::Teak : EPalmSkin::Cast, 1.5);
                for (int32 K = 0; K < 2; ++K) for (double R = X0 + 40.; R < X1 - 20.; R += 62.) Near.Plate(R + K * 18., U + 24., Face + 7. + K * 9., 40., 26., EPalmPlate::Bloom, FPalmModel::Cut, .1f, 1.f, K == 1);
                Body(X0 + 6., X1 - 6., U - 17., U + 2., Face + 22.);
            }
            else if (Bares.ContainsByPredicate([&](const FBare& Each) { return Each.B > X0 - Trim - 1. && Each.A < X0 - Trim - 52.; }) && Bares.ContainsByPredicate([&](const FBare& Each) { return Each.A < X1 + Trim + 1. && Each.B > X1 + Trim + 52.; }))
                for (const double R : {X0 - Trim - 47., X1 + Trim + 3.})
                {
                    // Shutters that stand open.
                    Far.Slab(R, R + 44., Y0, Y1, 0., Front + 4.5, EPalmSkin::Slats, 1.2);
                    Far.Bar(R, R + 5., Y0, Y1, 0., Front + 5.4, Sash, .6); Far.Bar(R + 39., R + 44., Y0, Y1, 0., Front + 5.4, Sash, .6);
                    for (const double U : {Y0, (Y0 + Y1) * .5 - 3., Y1 - 6.}) Far.Bar(R + 5., R + 39., U, U + 6., 0., Front + 5.2, Sash, .6, Above | Below);
                    Made.Screwed.Emplace(FVector(Front, -(R + 44.), Y0), FVector(Front + 5.4, -R, Y1));      // no ray finds them, and nothing is to be stuck across them
                    for (FBare& Each : Bares) { if (Each.A < R + 44. && Each.B > R + 44.) Each.A = R + 46.; else if (Each.A < R && Each.B > R) Each.B = R - 2.; }
                }
        }
    }
    if (Wall.Eave > 0. && Wall.bStreet)
        for (double R = Wall.Left + 110.; R < Wall.Right - 60.; R += 245.)
        {
            if (Opens.ContainsByPredicate([R](const FOpen& Each) { return Each.Is.Kind == EHole::Taken && R > Each.X0 - 20. && R < Each.X1 + 20.; })) continue;
            Far.Spot(R, Wall.Eave, 72., EGlow::Warm);
            Made.Lamps.Add({FVector(R, Wall.Eave - 14., 72.), int32(EGlow::Warm), true});
        }
    // On the piers: three lines that run round the house, or grooves, or a sheet of tiles.
    for (const FBare& Each : Bares)
    {
        if (Wall.bStreet && Each.B - Each.A > 26. && Mood % 3 != 2)
        {
            const double Mid = (Each.A + Each.B) * .5, W = FMath::Min((Each.B - Each.A) * .5 - 6., 46.);
            if (Mood % 3 == 0) for (int32 K = 0; K < 3; ++K) Far.Slab(Each.A + 1.5, Each.B - 1.5, Low + 262. + K * 11., Low + 266. + K * 11., Front - 1., Front + 2.6, Look.Frame, 1., Above | Below);
            else if (W > 12.) Far.Slab(Mid - W, Mid + W, Low + 268., Top - Cornice - 12., Front - 1., Front + 2., Look.Wall == EPalmSkin::Pink ? EPalmSkin::PinkFlutes : EPalmSkin::Flutes, 1.);
        }
        Furnish(Near, Made, Each, Front, Low, Wall.bStreet ? Top - Cornice - 6. : FMath::Min(Top, 372.), Look, Wall.bStreet, Wall.Path, Dice);
    }

    // And what fifty years by the sea have made of it. The dice are others, so that all else stays where it is.
    FRandomStream Luck(int32((Wall.Seed * 2654435761u) >> 1));
    for (int32 K = 0; K < 3; ++K) Luck.FRand();
    const bool bKept = Luck.FRand() < .28f;     // somebody paints this one every spring
    const double Plane = Wall.bStreet ? Front + .5 : 1.2, Hem = Top - Cornice - 6., Past = Luck.FRandRange(0.f, 400.f), Drop = PalmFrontStains::High(EPalmStain::Runs), Thrown = PalmFrontStains::High(EPalmStain::Splash);
    const auto Hung = [&](double A, double B, double To)
    {
        const double Tall = FMath::Min(Drop, Hem - To);
        // No rain gets there under a slab.
        if (Wall.bStreet && Wall.Eave <= 0. && !bKept) Soil(Made.Dirt, FVector(A, Hem, Plane), Down, B - A, Tall, EPalmStain::Runs, Past + A - Wall.Left, 0., Tall / Drop);
    };
    const auto Splashed = [&](double A, double B, double To)
    {
        // First on the wall, then on the base that stands before it.
        constexpr double Base = 22.5;
        const double Tall = FMath::Min(Thrown, To - Low);
        if (!Wall.bStreet || Tall < Base) return;
        Soil(Made.Dirt, FVector(A, Low + Tall, Plane), Down, B - A, Tall - Base, EPalmStain::Splash, Past + A - Wall.Left, 1. - Tall / Thrown, 1. - Base / Thrown);
        Soil(Made.Dirt, FVector(A, Low + Base, Front + Proud + .5), Down, B - A, Base, EPalmStain::Splash, Past + A - Wall.Left, 1. - Base / Thrown, 1.);
        // No broom gets into the corner.
        Soil(Made.Dirt, FVector(A, Low + 1.2, Front + Proud), Out, B - A, Thrown * .8, EPalmStain::Splash, Past + A - Wall.Left + 170., 1., 0.);
    };
    for (const FBare& Each : Whole)
    {
        if (Each.B - Each.A < 12.) continue;
        Hung(Each.A, Each.B, Low + 24.);
        Splashed(Each.A, Each.B, 1.e4);
        if (!Wall.bStreet || bKept || Each.B - Each.A < 120. || Luck.FRand() > .55f) continue;
        const bool bCrack = Luck.FRand() < .55f;
        const double Half = bCrack ? 58. : 72., Tall = Half * 1.25, Up = bCrack ? Low + Luck.FRandRange(120.f, 250.f) : Hem - Luck.FRandRange(10.f, 40.f);
        FVector2f P, Q;
        PalmFrontStains::Where(bCrack ? EPalmStain::Crack : EPalmStain::Damp, Luck.RandRange(0, 1), P, Q);
        if (Luck.FRand() < .5f) Swap(P.X, Q.X);
        const double At = Luck.FRandRange(float(Each.A + Half), float(Each.B - Half));
        Made.Dirt.Quad(FVector(At - Half, Up, Plane + .1), FVector(At + Half, Up, Plane + .1), FVector(At + Half, Up - Tall, Plane + .1), FVector(At - Half, Up - Tall, Plane + .1), P, Q, FPalmModel::Solid);
    }
    for (const FOpen& Open : Opens)
    {
        if (Open.Is.Kind == EHole::Taken) continue;
        Hung(Open.X0 - Trim, Open.X1 + Trim, Open.Y1 + Trim);
        if (Open.Is.Kind == EHole::Door) continue;
        Splashed(Open.X0 - Trim, Open.X1 + Trim, Open.Y0 - 9.);
        // Below either end of the sill.
        for (const double R : {Open.X0 - Trim + 2., Open.X1 + Trim - 2.})
            if (Luck.FRand() < (bKept ? .3f : .85f)) Spill(Made.Dirt, R, Open.Y0 - 9., Plane + .1, Luck.FRandRange(13.f, 19.f), FMath::Min(Luck.FRandRange(48.f, 84.f), Open.Y0 - 9. - Low - 24.), EPalmStain::Drip, Luck.RandRange(0, 3));
    }
}

void Bed(const FBed& Bed, FMade& Made, TArray<FGreen>& Greens)
{
    const FMason Is{Made.Far};
    FPalmModel& M = Made.Far;
    FRandomStream Dice(int32(Bed.Seed));
    const double W = Bed.Wide * .5, D = Bed.Deep * .5, Bend = FMath::Min(W, D) * (Bed.bRound ? 1. : .36);
    const int32 Steps = Bed.bRound ? 9 : 6, Stops = 4 * (Steps + 1);
    constexpr double Foot = 7., Seat = 45., Sill = 17., Soil = 36.;
    // Once round it, to the right along the side one stands before. In: so far within the line round it.
    const auto Look = [&](int32 I) { const double A = UE_DOUBLE_HALF_PI * (1. - (I % Stops) / (Steps + 1) - double(I % Stops % (Steps + 1)) / Steps); return FVector(FMath::Cos(A), 0., FMath::Sin(A)); };
    const auto At = [&](int32 I, double In, double Up)
    {
        const int32 Corner = (I % Stops) / (Steps + 1);
        return FVector(Corner < 2 ? W - Bend : Bend - W, Up, Corner == 0 || Corner == 3 ? D - Bend : Bend - D) + Look(I) * (Bend - In);
    };
    const FIntRect Cap = PalmFrontArt::Cell(EPalmSkin::Cream);
    const FVector2f CapA((Cap.Min.X + 2.f) / PalmFrontArt::Side, (Cap.Min.Y + 2.f) / PalmFrontArt::Side), CapB((Cap.Max.X - 2.f) / PalmFrontArt::Side, (Cap.Max.Y - 2.f) / PalmFrontArt::Side), Warm = PalmFrontArt::Glow(EGlow::Warm);
    double Gone = 0.;
    for (int32 I = 0; I < Stops; ++I)
    {
        const auto Band = [&](double In, double Top, double Low, EPalmSkin Skin)
        {
            const FVector A = At(I, In, Top), B = At(I + 1, In, Top);
            if (const double Long = FVector::Dist(A, B); Long > .05) Is.Face(A, (B - A) / Long, Down, Long, Top - Low, Skin, Gone, -Top);
        };
        // It seems to float: its foot stands back in the dark, and a line of light goes round there.
        Band(7., Foot, -3., EPalmSkin::DarkCast);
        M.Quad(At(I, 6.2, 5.6), At(I + 1, 6.2, 5.6), At(I + 1, 6.2, 3.), At(I, 6.2, 3.), Warm, Warm, FPalmModel::Lamp);
        Band(0., 17., Foot, EPalmSkin::White);
        Band(-.4, 28., 17., Bed.Look % 2 ? EPalmSkin::TealTile : EPalmSkin::CoralTile);
        Band(0., 39., 28., EPalmSkin::White);
        // The seat, with a broken edge.
        Band(-3.5, Seat - 1.6, 39., EPalmSkin::Cream);
        M.Quad(At(I, -3.5, 39.), At(I + 1, -3.5, 39.), At(I + 1, 0., 39.), At(I, 0., 39.), CapA, CapB, FPalmModel::Solid);
        M.Quad(At(I, -1.9, Seat), At(I + 1, -1.9, Seat), At(I + 1, -3.5, Seat - 1.6), At(I, -3.5, Seat - 1.6), CapA, CapB, FPalmModel::Solid);
        const FVector A = At(I, Sill, Seat), B = At(I + 1, Sill, Seat), Straight = B - A;
        if (I % (Steps + 1) == Steps && Straight.Size() > 1.) Is.Face(A, Straight.GetSafeNormal(), Look(I), Straight.Size(), Sill + 1.9, EPalmSkin::Cream, Gone, 0.);
        else M.Quad(A, B, At(I + 1, -1.9, Seat), At(I, -1.9, Seat), CapA, CapB, FPalmModel::Solid);
        // Down to the soil, as one sees it from the other side.
        M.Quad(B, A, At(I, Sill, Soil), At(I + 1, Sill, Soil), CapA, CapB, FPalmModel::Solid);
        M.Tri(FVector(0., Soil, 0.), At(I + 1, Sill, Soil), At(I, Sill, Soil), EPalmInk::Walnut, .55f);
        Gone += FVector::Dist(At(I, 0., 0.), At(I + 1, 0., 0.));
    }
    Made.Bodies.Emplace(FVector(-D, -W, -5.), FVector(D, W, Seat));

    TArray<FVector2D, TInlineAllocator<2>> Trunks;
    for (int32 K = 0; K < Bed.Palms; ++K)
    {
        const double R = Bed.Palms > 1 ? (K - .5) * W * 1.1 + Dice.FRandRange(-14., 14.) : Dice.FRandRange(-8., 8.);
        Trunks.Add(FVector2D(R, Dice.FRandRange(-10., 10.)));
        Greens.Add({FVector(R, Soil - 4., Trunks.Last().Y), Dice.FRandRange(.78, 1.), Dice.FRandRange(0.f, 360.f), true});
        Made.Bodies.Emplace(FVector(Trunks.Last().Y - 15., -R - 15., Seat), FVector(Trunks.Last().Y + 15., -R + 15., 420.));
    }
    // Shrubs shoulder to shoulder; a small bed takes three.
    const double Within = Sill + 30., Rw = W - Within, Rd = D - Within;
    const int32 Many = FMath::Max(FMath::RoundToInt32(2. * Rw / 92.) + 1, 1), Deep = FMath::Max(FMath::RoundToInt32(2. * Rd / 100.), 1);
    const bool bSmall = Bed.bRound || Many < 3;
    for (int32 K = 0; K < (bSmall ? 3 : Many * Deep); ++K)
    {
        const double Turn = UE_DOUBLE_TWO_PI * K / 3. + Bed.Seed % 7;
        const double R = bSmall ? FMath::Cos(Turn) * Rw * .72 : FMath::Lerp(-Rw, Rw, double(K % Many) / (Many - 1)) + Dice.FRandRange(-12., 12.), O = bSmall ? FMath::Sin(Turn) * Rd * .72 : Deep > 1 ? FMath::Lerp(-Rd, Rd, double(K / Many) / (Deep - 1)) + Dice.FRandRange(-10., 10.) : Dice.FRandRange(-12., 12.);
        if (Trunks.ContainsByPredicate([R, O](const FVector2D& Each) { return FVector2D::DistSquared(Each, FVector2D(R, O)) < FMath::Square(30.); })) continue;
        Greens.Add({FVector(R, Soil - 3., O), bSmall ? Dice.FRandRange(.62, .80) : Dice.FRandRange(.78, .98), Dice.FRandRange(0.f, 360.f), false});
    }
}
}
