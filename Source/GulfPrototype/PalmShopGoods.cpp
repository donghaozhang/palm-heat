#include "PalmShopShapes.h"

namespace PalmShopShapes
{
using I = EPalmInk;
using P = EPalmPic;
using V = FVector;

namespace
{
// A place in the window: R from its middle, two metres to either side; the door is on the other hand.
struct FWindow
{
    FPalmModel& M;
    FRandomStream Dice;
    double Side, Floor;
    V At(double R, double U, double O) const { return V(Side * 100. + R, Floor + U, O); }
};

// Local turns preserve the seam between the lathed product and its
// printed sleeve. Nothing outside the product inherits the transform.
struct FStockAngle
{
    FPalmModel& Model;
    const V Origin;
    const double Yaw;
    FStockAngle(FPalmModel& M, const V& Centre, double Degrees) : Model(M), Origin(M.Origin), Yaw(M.Yaw)
    {
        const double A = FMath::DegreesToRadians(Yaw), B = FMath::DegreesToRadians(Yaw + Degrees);
        const double C = FMath::Cos(A) - FMath::Cos(B), S = FMath::Sin(A) - FMath::Sin(B);
        M.Origin += V(Centre.X * C + Centre.Z * S, 0., Centre.Z * C - Centre.X * S);
        M.Yaw += Degrees;
    }
    ~FStockAngle() { Model.Origin = Origin; Model.Yaw = Yaw; }
};

void Can(FPalmModel& M, const V& Foot, double R, double High, I Ink, int32 Label)
{
    const float W = float(R), H = float(High);
    // The printed half shell starts at -90 degrees. Use a multiple
    // of four on the lathe so its ridges and the label coincide.
    constexpr int32 Sides = 20;
    M.Lathe(Foot, {{W + .25f, 0.f}, {W + .25f, .48f}, {W, .69f}, {W, H - .66f},
        {W + .26f, H - .44f}, {W + .26f, H}, {W - .77f, H}, {W - .83f, H - .4f}, {0.f, H - .4f}}, Sides, Ink, 1.f, .54f);
    M.Wrap(Foot, R + .085, .94, High - 1.16, Sides/2, P::Pack, Label);
    // A folded wire bail, pressed rib and the off-centre bung all
    // sit below the seam that carries the tray above.
    const V Lid = Foot + V(0., High - .4, 0.);
    M.Lathe(Lid, {{W * .66f, 0.f}, {W * .64f, .18f}, {W * .61f, 0.f}}, 16, I::Chrome, .98f, .7f);
    M.Lathe(Lid + V(.36 * R, 0., -.20 * R), {{1.61f, 0.f}, {1.51f, .25f}, {0.f, .25f}}, 10, I::Coal, .95f, .43f);
    for (const double Side : {-1., 1.})
    {
        const V Eye = Foot + V(.995 * R * Side, High - 2.4, 0.);
        M.Box(Eye, V(.34, .64, .6), I::Slate, .87f);
        M.Pipe(Eye, Eye + V(.74 * Side, 0., 0.), .25, I::Chrome, 1.15f, 6);
    }
    const auto Wire = [&](int32 K)
    {
        const double T = UE_DOUBLE_PI * K / 10.;
        return Foot + V((R + .69) * FMath::Cos(T), High - 2.4 - 5.6 * FMath::Sin(T), -(R + .69) * FMath::Sin(T));
    };
    for (int32 K = 0; K < 10; ++K)
        M.Pipe(Wire(K), Wire(K+1), .13, I::Chrome, 1.f, 4);
}

void Bottle(FPalmModel& M, const V& Foot, double High, I Glass, I Cap, int32 Label = INDEX_NONE)
{
    const float H = float(High), R = H * .135f;
    if (Label == INDEX_NONE)
    {
        M.Lathe(Foot, {{R, 0.f}, {R, H * .6f}, {R * .38f, H * .76f}, {R * .34f, H * .95f}}, 6, Glass, 1.f, .75f);
        M.Lathe(Foot + V(0., High * .93, 0.), {{R * .42f, 0.f}, {R * .42f, H * .07f}, {0.f, H * .072f}}, 5, Cap, 1.f, .3f);
        return;
    }
    constexpr int32 Sides = 16;
    M.Lathe(Foot, {{R * .88f, 0.f}, {R, .54f}, {R, H * .54f}, {R * .87f, H * .62f},
        {R * .44f, H * .716f}, {R * .35f, H * .77f}, {R * .35f, H * .955f}}, Sides, Glass, 1.03f, .81f);
    M.Lathe(Foot + V(0., H * .92, 0.), {{R * .42f, 0.f}, {R * .46f, H * .018f}, {R * .42f, H * .076f},
        {R * .34f, H * .08f}, {0.f, H * .08f}}, 8, Cap, 1.06f, .45f);
    M.Wrap(Foot, R + .065, H * .071, H * .52, Sides/2, P::Label, Label);
    // The short foil necks and long stamped collars are separate
    // pieces. Keep the tint of the glass visible between the bands.
    const bool bLong = Label == 1 || Label == 5 || Label == 7;
    M.Lathe(Foot, {{R * .381f, H * (bLong ? .778f : .866f)}, {R * .381f, H * .905f}},
        10, bLong ? I::Gold : Cap, .93f, .71f);
    M.Lathe(Foot, {{R * .40f, H * .896f}, {R * .40f, H * .916f}}, 10, I::Slate, .85f, .32f);
}

void Television(FPalmModel& M, const V& Middle, double Half, int32 Show, I Body, bool bEars)
{
    const V Size(Half, Half * .76, Half * .62);
    M.Box(Middle, Size, Body);
    const double Front = Middle.Z + Size.Z;
    M.Box(V(Middle.X - Half * .14, Middle.Y, Front + .6), V(Half * .78, Half * .64, .8), I::Coal);
    M.Picture(V(Middle.X - Half * .14, Middle.Y, Front + 1.8), Half * .7, Half * .55, P::Screen, Show, FPalmModel::Lamp);
    for (int32 K = 0; K < 2; ++K) M.Lathe(V(Middle.X + Half * .82, Middle.Y + Half * (.42 - K * .42), Front + .5), {{float(Half * .09), -1.f}, {float(Half * .09), 1.f}}, 6, I::Chrome, 1.f, .6f);
    if (!bEars) return;
    for (const double Way : {-1., 1.}) M.Pipe(Middle + V(0., Size.Y, 0.), Middle + V(Way * Half * .7, Size.Y + Half * 1.05, -4.), .45, I::Chrome, 1.1f, 3);
}

void Shelf(FPalmModel& M, const V& Middle, double HalfWide, double HalfDeep, I Ink) { M.Box(Middle, V(HalfWide, 1.3, HalfDeep), Ink); }

// Folded packets are closed at both ends. A side panel, folded top
// and small print keep a row from becoming empty cardboard in profile.
void Carton(FPalmModel& M, const V& Centre, const V& Half, P Type, int32 Label, I Ink, double Degrees)
{
    const FStockAngle Angle(M, Centre, Degrees);
    M.Pack(Centre, Half, Type, Label, Ink);
    const V Fold = Centre + V(0., Half.Y + .07, 0.);
    M.Box(Fold, V(Half.X, .08, .26), I::Bone, .78f);
    for (const double Side : {-1., 1.})
    {
        const auto Stripe = [&](double Y, double H, double O, double W, double Offset, I Colour)
        {
            const auto A = [&](double U, double D)
            {
                return Centre + V(Side * (Half.X + Offset), Half.Y * U, Side * Half.Z * D);
            };
            M.Quad(A(Y+H,O+W), A(Y+H,O-W), A(Y-H,O-W), A(Y-H,O+W), Colour);
        };
        Stripe(.72, .14, 0., .98, .028, I::Cream);
        Stripe(.72, .039, 0., .70, .065, Ink);
        Stripe(-.56, .24, 0., .69, .028, I::White);
        double D = -.54;
        for (int32 K = 0; K < 8; ++K)
        {
            const double Width = ((K + Label) % 3 == 0) ? .055 : .025;
            Stripe(-.56, .176, D, Width, .07, I::Coal);
            D += .144;
        }
        for (int32 K = 0; K < 4; ++K)
            Stripe(.38 - K * .13, .022, 0., K < 3 ? .61 : .36, .036, I::Bone);
    }
}

void Laundry(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 K = 0; K < 5; ++K)
    {
        const double R = -152. + K * 76.;
        M.Pack(W.At(R, 42., 28.), V(36., 42., 24.), P::Machine, 0, I::White);
        M.Box(W.At(R, 85.5, 24.), V(35.3, 1.5, 19.7), I::Slate, .76f);
        M.Pack(W.At(R, 125., 24.), V(36., 38., 20.), P::Machine, 1, I::Cream);
    }
    const I Edges[] = {I::Blue, I::Purple, I::Green, I::Orange, I::Lime, I::Sky};
    for (int32 K = 0; K < 12; ++K) if (K != 4 && K != 9)
    {
        const int32 Label = K * 5 % 6;
        Carton(M, W.At(-168. + K * 30. + W.Dice.FRandRange(-3., 3.), 177.5, 26. + (K % 3 - 1) * 1.6),
            V(9.5, 14.5, 5.), P::Pack, Label, Edges[Label], ((K * 7 + 2) % 13 - 6) * 2.5);
    }
    // Somebody's washing waits.
    M.Pack(W.At(118., 13., 64.), V(26., 13., 11.), P::Pattern, PalmShopArt::Weave, I::Wood);
    const I Cloth[] = {I::Aqua, I::White, I::Coral, I::Yellow, I::Sky};
    for (int32 K = 0; K < 5; ++K) M.Blob(W.At(98. + K * 10., 27., 64.), V(9., 5.5, 9.), 6, 4, Cloth[K]);
    for (int32 K = 0; K < 5; ++K) M.Box(W.At(-122., 4. + K * 6.5, 62.), V(19. - K % 2, 3., 12.), Cloth[(K + 2) % 5]);
}

void Diner(FWindow& W)
{
    FPalmModel& M = W.M;
    M.Box(W.At(0., 48., 30.), V(188., 48., 14.), I::Red);
    for (int32 K = 0; K < 3; ++K) M.Box(W.At(0., 20. + K * 26., 44.6), V(188., 1.6, .8), I::Chrome, 1.1f);
    M.Box(W.At(0., 98., 32.), V(192., 2.6, 20.), I::Cream);
    M.Box(W.At(0., 98., 52.6), V(192., 3.2, .8), I::Chrome, 1.15f);
    for (int32 K = 0; K < 5; ++K)
    {
        const V Foot = W.At(-150. + K * 75., 0., 64.);
        M.Lathe(Foot, {{12.f, 0.f}, {10.f, 3.f}, {2.6f, 5.f}, {2.6f, 60.f}, {11.f, 62.f}}, 9, I::Chrome, 1.f, .7f);
        M.Lathe(Foot + V(0., 62., 0.), {{12.5f, 0.f}, {13.5f, 4.f}, {12.f, 8.f}, {0.f, 9.f}}, 10, I::Red, 1.f, .4f);
    }
    for (int32 K = 0; K < 4; ++K)
    {
        const double R = -168. + K * 96.;
        Bottle(M, W.At(R, 100.6, 40.), 20., I::Red, I::White);
        Bottle(M, W.At(R + 8., 100.6, 41.), 19., I::Yellow, I::Yellow);
        M.Box(W.At(R + 21., 106., 40.), V(6., 6., 4.5), I::Chrome, 1.f);
    }
    // Pies under the lamps, a tower of doughnuts, and the coffee.
    for (int32 K = 0; K < 2; ++K) { const V Foot = W.At(-118. + K * 190., 100.6, 36.); M.Lathe(Foot, {{8.f, 0.f}, {2.f, 2.f}, {2.f, 11.f}, {15.f, 12.f}, {15.f, 13.f}, {0.f, 13.f}}, 10, I::Chrome, 1.f, .7f); M.Lathe(Foot + V(0., 13., 0.), {{13.f, 0.f}, {14.f, 5.f}, {11.f, 8.f}, {0.f, 9.f}}, 10, K ? I::Bread : I::Rose, 1.f, .3f); M.Blob(Foot + V(0., 23.5, 0.), V(2.2, 2.2, 2.2), 5, 4, I::Red, 1.1f, .5f); }
    for (int32 K = 0; K < 4; ++K) M.Picture(W.At(20. + K * 1.5, 104. + K * 6.2, 38. + K), 9., 6., P::Bake, 1);
    M.Box(W.At(150., 120., 28.), V(17., 19., 10.), I::Steel); M.Box(W.At(150., 124., 38.8), V(13., 6., .6), I::Coal); for (const double R : {142., 158.}) M.Lathe(W.At(R, 101., 41.), {{5.f, 0.f}, {6.f, 5.f}, {3.6f, 11.f}}, 7, I::Brown, 1.f, .6f);
    M.Picture(W.At(0., 176., 16.), 84., 31., P::Menu, 0);
    for (int32 K = 0; K < 4; ++K)
    {
        const V Top = W.At(-144. + K * 96., 0., 50.);
        const double High = Ceiling - W.Floor;
        M.Pipe(Top + V(0., High - 34., 0.), Top + V(0., High, 0.), .5, I::Coal, 1.f, 3);
        M.Lathe(Top + V(0., High - 50., 0.), {{15.f, 0.f}, {12.f, 7.f}, {4.f, 13.f}, {2.f, 17.f}}, 10, I::Red, 1.05f, .5f);
        M.Lathe(Top + V(0., High - 50.5, 0.), {{0.f, 0.f}, {13.f, .4f}}, 8, I::Warm, 1.f, 0.f, FPalmModel::Lamp);
    }
}

void Video(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 Row = 0; Row < 5; ++Row)
    {
        const double Up = Row * 37.;
        Shelf(M, W.At(0., Up, 18.), 188., 9., I::Slate);
        for (int32 K = 0; K < 25; ++K)
        {
            if (W.Dice.FRand() < .1f) continue;
            const int32 Of = W.Dice.RandRange(0, 23);
            M.Pack(W.At(-181. + K * 15.1, Up + 12.6, 19. + W.Dice.FRandRange(-1., 1.5)), V(6.4, 11.2, 1.6), P::Cover, Of, I::Coal, .2f, .8f);
        }
    }
    for (const double R : {-190., 0., 190.}) M.Box(W.At(R, 92., 14.), V(1.6, 92., 7.), I::Slate);
    Television(M, W.At(-122., 24., 58.), 31., 2, I::Walnut, false);
    Television(M, W.At(132., 24., 58.), 31., 6, I::Coal, true);
    // The new ones lie out in front, and one of them larger than a man's head.
    for (int32 K = 0; K < 8; ++K) M.Pack(W.At(-72. + K * 21., 10., 60. + (K & 1) * 5.), V(8., 12.5, 1.8), P::Cover, K * 5 + 1, I::Coal, .2f, .8f);
    M.Picture(W.At(20., 128., 62.), 24., 31., P::Poster, 3);
    M.Picture(W.At(-60., 132., 60.), 22., 29., P::Poster, 6);
}

void Pawn(FWindow& W)
{
    FPalmModel& M = W.M;
    M.Pipe(W.At(-190., 205., 44.), W.At(190., 205., 44.), 1.4, I::Chrome);
    for (int32 K = 0; K < 4; ++K) { const double R = -136. + K * 88.; M.Pipe(W.At(R, 205., 44.), W.At(R, 196., 44.), .5, I::Chrome, 1.f, 3); M.Picture(W.At(R, 142., 44.), 22., 55., P::Guitar, K, FPalmModel::Cut, 0., W.Dice.FRandRange(-16., 16.)); }
    for (int32 Row = 0; Row < 2; ++Row) Shelf(M, W.At(0., 34. + Row * 42., 22.), 188., 14., I::Walnut);
    Television(M, W.At(-150., 52., 22.), 21., 1, I::Walnut, true);
    Television(M, W.At(34., 52., 22.), 22., 3, I::Coal, false);
    for (int32 K = 0; K < 4; ++K) M.Pack(W.At(-94. + K * 74. + (K > 1 ? 24. : 0.), K & 1 ? 47. : 88., 24.), V(21., 11., 8.), P::Radio, K, I::Brown);
    for (int32 K = 0; K < 6; ++K) M.Picture(W.At(-170. + K * 62., 91., 30.), 10., 10., P::Small, K % 3);
    // Velvet with what somebody could not pay for.
    for (int32 K = 0; K < 5; ++K)
    {
        const V Middle = W.At(-150. + K * 75., 9., 58.);
        M.Quad(Middle + V(-31., 8., -14.), Middle + V(31., 8., -14.), Middle + V(31., -8., 14.), Middle + V(-31., -8., 14.), I::Wine, 1.1f);
        for (int32 N = 0; N < 6; ++N) M.Picture(Middle + V(-20. + (N % 3) * 20., 4.6 - (N / 3) * 8.2, -6. + (N / 3) * 14.), 6., 6., P::Small, (N * 5 + K * 3) % 2 ? 7 : N & 1 ? 1 : 3, FPalmModel::Cut, 7.);
    }
    M.Lathe(W.At(98., 78., 24.), {{9.f, 0.f}, {8.f, 2.f}, {1.6f, 4.f}, {1.6f, 12.f}, {7.f, 14.f}, {9.f, 22.f}, {8.f, 23.f}}, 9, I::Brass, 1.f, .9f);
    // Half of it is still behind the folding gate.
    M.Tiles(118., W.Floor, 192., W.Floor + 220., 72., PalmShopArt::Grille, 44., FPalmModel::Cut);
}

void Liquor(FWindow& W)
{
    FPalmModel& M = W.M;
    M.Quad(W.At(-192., 214., 7.), W.At(192., 214., 7.), W.At(192., 0., 7.), W.At(-192., 0., 7.), I::Amber, .62f);
    const I Glasses[] = {I::BottleGreen, I::BottleBrown, I::BottleClear, I::Amber, I::BottleBlue, I::BottleGreen, I::BottleBrown, I::Wine}, Caps[] = {I::Red, I::Gold, I::Coal, I::White};
    for (int32 Row = 0; Row < 5; ++Row)
    {
        const double Up = Row * 41.;
        Shelf(M, W.At(0., Up, 18.), 190., 10., I::Walnut);
        const int32 Kind = W.Dice.RandRange(0, 7);
        for (int32 K = 0; K < 25; ++K)
        {
            if (W.Dice.FRand() < .07f) continue;
            const int32 Of = (Kind + K / 5 * 3) % 8;
            const V Base = W.At(-180. + K * 15. + ((K * 3 + Row) % 5 - 2) * .52,
                Up + 1.3, 19. + ((Row * 5 + K * 11) % 7 - 3) * .73);
            const FStockAngle Angle(M, Base, ((K * 5 + Row * 7 + Of) % 13 - 6) * 2.6);
            Bottle(M, Base, 29. + (K / 5 * 7 % 4) * 1.6, Glasses[Of], Caps[(K / 5 + Row) % 4], Of);
        }
        if (Row > 0)
        {
            M.Box(W.At(0., Up, 28.15), V(190., .22, .15), I::Brass, .91f);
            for (int32 K = 0; K < 5; ++K)
            {
                const V Tab = W.At(-150. + K * 75., Up - 1.6, 28.63);
                M.Box(Tab, V(6.36, 2.98, .32), I::Slate, .87f);
                M.Picture(Tab + V(0., 0., .37), 6., 2.8, P::Door, 3 + (K * 2 + Row) % 4, FPalmModel::Cut);
            }
        }
    }
    // Casks and cases on the floor of the window.
    const V Cask = W.At(-138., 0., 56.);
    M.Lathe(Cask, {{17.f, 0.f}, {21.f, 14.f}, {22.f, 24.f}, {21.f, 34.f}, {17.f, 48.f}, {0.f, 48.f}}, 12, I::Wood, 1.05f, .12f);
    for (const double Up : {5., 15., 33., 43.}) M.Lathe(Cask + V(0., Up, 0.), {{float(21.6 - FMath::Abs(Up - 24.) * .17), 0.f}, {float(21.6 - FMath::Abs(Up - 24.) * .17), 2.6f}}, 12, I::Slate, 1.f, .4f);
    Bottle(M, Cask + V(-5., 48., 2.), 31., I::BottleGreen, I::Gold, 1); Bottle(M, Cask + V(7., 48., 4.), 29., I::Wine, I::Coal, 5);
    for (int32 K = 0; K < 5; ++K) M.Pack(W.At(66. + (K % 3) * 38. + (K / 3) * 19., 12.4 + (K / 3) * 24.8, 56.), V(17.5, 12.4, 14.), P::Label, (K * 3 + 1) % 8, I::Tan);
    for (int32 K = 0; K < 7; ++K) Bottle(M, W.At(-88. + K * 17., 0., 62. + (K & 1) * 5.), 30. + (K % 3) * 3., Glasses[(K * 3 + 1) % 8], Caps[K % 4], (K * 3 + 1) % 8);
    // A narrow shelf between the back row and the bottles on the sill.
    Shelf(M, W.At(-12., 53., 37.), 103., 7., I::Walnut);
    for (double R : {-87., 56.}) M.Box(W.At(R, 25.85, 36.), V(1., 25.85, 2.), I::Brass);
    const I Edges[] = {I::Sky, I::Red, I::Navy, I::Brown, I::Walnut, I::Blue, I::Olive, I::Cream};
    for (int32 K = 0; K < 8; ++K)
    {
        const V PackAt = W.At(-100. + K * 25., 65.3, 37. + (K % 3 - 1) * .8);
        Carton(M, PackAt, V(10.6, 11., 5.8), P::Label, 8 + K, Edges[K], ((K * 5 + 7) % 9 - 4) * 1.62);
    }
}

void Shoes(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 Row = 0; Row < 4; ++Row)
    {
        const double Up = 16. + Row * 38., Out = 62. - Row * 15.;
        M.Box(W.At(0., Up - 9., Out), V(186., 9., 8.), Row & 1 ? I::Pink : I::White);
        for (int32 K = 0; K < 8; ++K)
        {
            const int32 Of = (K + Row * 5) % 6;
            const V Middle = W.At(-162. + K * 46., Up + 9.5, Out);
            for (int32 Pair = 0; Pair < 2; ++Pair) M.Picture(Middle + V(Pair * 4.5, 0., -2.5 + Pair * 4.), 13.5, 10.2, P::Shoe, Of, FPalmModel::Cut, 0., -12.);
        }
    }
    // A ball of mirrors.
    const V Ball = W.At(6., 206., 46.);
    M.Pipe(Ball + V(0., 17., 0.), V(Ball.X, Ceiling, Ball.Z), .5, I::Chrome, 1.f, 3);
    for (int32 K = 0; K < 9; ++K)
        for (int32 S = 0; S < 14; ++S)
        {
            const auto At = [&](int32 Ring, int32 Turn) { const double A = UE_DOUBLE_TWO_PI * Turn / 14., B = UE_DOUBLE_PI * (Ring / 9. - .5); return Ball + V(FMath::Sin(A) * FMath::Cos(B), FMath::Sin(B), FMath::Cos(A) * FMath::Cos(B)) * 17.; };
            M.Quad(At(K + 1, S), At(K + 1, S + 1), At(K, S + 1), At(K, S), W.Dice.FRand() < .16f ? (S & 1 ? I::Magenta : I::Cyan) : I::Chrome, W.Dice.FRandRange(.35f, 1.6f));
        }
    for (int32 K = 0; K < 9; ++K) M.Box(W.At(-160. + (K % 3) * 30., 150. + (K / 3) * 12.5, 14.), V(14., 6., 9.), K % 3 == 0 ? I::Rose : K % 3 == 1 ? I::Navy : I::Yellow);
    M.Picture(W.At(134., 172., 18.), 40., 30., P::Pane, 5);
}

void Bait(FWindow& W)
{
    FPalmModel& M = W.M;
    M.Tiles(W.Side * 100. - 190., W.Floor + 60., W.Side * 100. + 190., W.Floor + 214., 8., PalmShopArt::Pegs, 64.);
    for (int32 K = 0; K < 30; ++K) M.Picture(W.At(-174. + (K % 10) * 38.5, 84. + (K / 10) * 21., 11.), 8., 8., P::Small, K % 4 == 3 ? 5 : 4);
    M.Picture(W.At(-92., 176., 15.), 62., 23., P::Fish, 0); M.Picture(W.At(96., 178., 15.), 56., 21., P::Fish, 1);
    for (int32 K = 0; K < 7; ++K)
    {
        const double R = -60. + K * 17.;
        M.Pipe(W.At(R, 0., 44.), W.At(R + 9., 202., 24.), .75, K & 1 ? I::Red : I::Navy, 1.f, 4);
        M.Pipe(W.At(R, 0., 44.), W.At(R + 1.6, 34., 40.), 1.6, I::Tan, 1.f, 5);
        M.Picture(W.At(R + 1.6, 40., 44.), 5.5, 5.5, P::Small, 5);
    }
    // Floats on a line, a net over the corner, the cold box and the pails.
    for (int32 K = 0; K < 6; ++K) { const V Foot = W.At(-184. + K * 25., 132. - FMath::Sin(K * 1.1) * 8., 58.); const I Ink = K % 3 == 0 ? I::Red : K % 3 == 1 ? I::Yellow : I::White; M.Lathe(Foot, {{0.f, 0.f}, {8.f, 6.f}, {9.f, 13.f}}, 9, Ink, 1.f, .3f); M.Lathe(Foot + V(0., 13., 0.), {{9.f, 0.f}, {8.f, 7.f}, {2.f, 12.f}}, 9, I::White, 1.f, .3f); M.Pipe(Foot + V(0., 25., 0.), V(Foot.X, Ceiling, Foot.Z), .4, I::Tan, 1.f, 3); }
    M.Tiles(W.Side * 100. + 96., W.Floor + 92., W.Side * 100. + 192., W.Floor + 188., 40., PalmShopArt::Net, 48., FPalmModel::Cut);
    M.Box(W.At(140., 15., 52.), V(34., 15., 18.), I::Blue); M.Box(W.At(140., 33., 52.), V(35., 3.4, 19.), I::White); M.Picture(W.At(140., 15., 70.6), 26., 10., P::Pane, 6);
    for (int32 K = 0; K < 3; ++K) { M.Lathe(W.At(-160. + K * 33., 0., 60.), {{9.f, 0.f}, {12.f, 24.f}, {11.f, 24.f}, {10.5f, 20.f}, {0.f, 20.f}}, 10, K == 1 ? I::Yellow : I::Steel, 1.f, .5f); }
}

void Bakery(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 Row = 0; Row < 4; ++Row)
    {
        const double Up = 56. + Row * 38.;
        Shelf(M, W.At(0., Up, 18.), 188., 12., I::Wood);
        for (int32 K = 0; K < 12; ++K)
        {
            if (W.Dice.FRand() < .1f) continue;
            const V Middle = W.At(-170. + K * 31., Up + 9., 19.);
            if (Row == 1) { for (int32 N = 0; N < 2; ++N) M.Pipe(Middle + V(N * 9. - 6., -6., 4.), Middle + V(N * 9. - 2., 25., -7.), 3.4, N ? I::Bread : I::Crust, 1.05f, 6); }
            else M.Blob(Middle, V(Row == 2 ? 10.5 : 14., Row == 2 ? 8.5 : 8., 9.), 8, 5, (K + Row) % 3 ? I::Bread : I::Crust, 1.08f, .1f);
        }
    }
    M.Box(W.At(0., 24., 24.), V(188., 1.4, 14.), I::Wood);
    for (int32 K = 0; K < 15; ++K) M.Picture(W.At(-174. + K * 25., 33., 26. + (K & 1) * 5.), 11., 7.4, P::Bake, K % 4 == 0 ? 2 : K % 3);
    // The cakes stand in front, the tallest in the middle.
    for (int32 K = 0; K < 5; ++K)
    {
        const V Foot = W.At(-152. + K * 76., 0., 58.);
        const double High = K == 2 ? 26. : K & 1 ? 15. : 9.;
        M.Lathe(Foot, {{9.f, 0.f}, {2.f, 2.f}, {2.f, float(High - 2.)}, {18.f, float(High - 1.)}, {18.f, float(High)}, {0.f, float(High)}}, 12, I::Chrome, 1.f, .5f);
        const I Icing[] = {I::White, I::Pink, I::White, I::Brown, I::Mint};
        for (int32 Tier = 0; Tier < (K == 2 ? 3 : 1); ++Tier)
        {
            const float R = K == 2 ? 15.f - Tier * 4.2f : 14.f, Tall = K == 2 ? 9.f : 11.f;
            const V On = Foot + V(0., High + Tier * 9., 0.);
            M.Lathe(On, {{R, 0.f}, {R, Tall - 1.f}, {R - 1.f, Tall}, {0.f, Tall}}, 14, Icing[K], 1.05f, .15f);
            for (int32 N = 0; N < 8; ++N) M.Blob(On + V(FMath::Sin(N * .785) * (R - 2.), Tall + .8, FMath::Cos(N * .785) * (R - 2.)), V(1.7, 1.7, 1.7), 5, 3, K == 1 || K == 4 ? I::Red : I::Cream, 1.1f, .3f);
        }
    }
    for (int32 K = 0; K < 2; ++K) { const double R = K ? 114. : -114.; M.Pack(W.At(R, 7., 64.), V(17., 8., 9.), P::Pattern, PalmShopArt::Weave, I::Tan); for (int32 N = 0; N < 5; ++N) M.Blob(W.At(R - 11. + N * 5.6, 17., 63. + (N & 1) * 3.), V(5., 4., 5.), 6, 4, N & 1 ? I::Bread : I::Crust, 1.1f); }
}

void Records(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 Row = 0; Row < 4; ++Row)
    {
        const double Up = 62. + Row * 36.;
        Shelf(M, W.At(0., Up - 17., 15.), 190., 6., I::Walnut);
        // The display is curated, with different sleeves side by side.
        // The stock below it can have several copies of a title.
        for (int32 K = 0; K < 11; ++K)
        {
            // Two runs of stock in a different order. A straight offset
            // between rows used to produce a repeating diagonal stripe.
            constexpr int32 Stock[4][11] = {
                {14,  4, 19,  7,  3, 12,  1,  9, 22, 17,  5},
                { 0, 23, 10, 15, 21, 16, 11,  6,  2,  8, 20},
                { 2, 13, 17,  5, 14,  4, 19, 23,  0, 12,  3},
                {16,  9, 22,  8, 11, 20, 18,  1, 15, 21,  7}};
            const int32 Title = (Stock[Row][K] + int(W.Side > 0.) * 5) % 24;
            const double Shift = double((Title*3+K+Row)%7-3);
            const V Sleeve = W.At(-172. + K * 34.4 + Shift*.26, Up - .30, 13. + .43 * ((Row + K) % 3));
            M.Pack(Sleeve, V(15.4, 15.4, .6), P::Cover, Title, I::Bone);
            M.Box(Sleeve + V(0., -15., .91), V(15.4, .4, .22), I::Ash, .91f);
            // A turned seam in the clear film and small handwritten price tabs.
            M.Box(Sleeve + V(15.26, 0., .68), V(.07, 15.24, .045), I::Steel);
            M.Box(Sleeve + V(0., 15.23, .67), V(15.12, .045, .04), I::Bone);
            if ((K*7+Row*5)%6==2)
            {
                const V Tag = Sleeve + V(11.5+Shift*.16, -10.75, .76);
                M.Picture(Tag,2.89,1.48,P::Door,6,FPalmModel::Solid);
                M.Box(Tag+V(0.,-1.52,.01),V(2.89,.055,.04),I::Slate);
            }
        }
    }
    // Bins to leaf through.
    for (int32 K = 0; K < 4; ++K)
    {
        const double R = -144. + K * 96.;
        M.Box(W.At(R, 9., 52.), V(41., 9., 18.), I::Wood);
        M.Box(W.At(R, 21., 69.4), V(41., 4., .8), I::Walnut);
        // Five CD cases in a clear-fronted ledge on each wooden crate.
        M.Box(W.At(R, 2.1, 71.1), V(40., .51, 2.4), I::Ash, 1.f);
        for (int32 Disc = 0; Disc < 5; ++Disc)
        {
            const V Jewel = W.At(R - 31. + Disc * 15.5, 8.91, 71.2);
            M.Box(Jewel, V(7.15, 6.3, .52), I::Slate, 1.f);
            M.Picture(Jewel + V(.69, 0., .595), 5.99, 5.99, P::Cover, K * 5 + Disc, FPalmModel::Solid);
            M.Box(Jewel + V(-6.21, 0., .6), V(.62, 6., .07), I::Coal);
            M.Box(Jewel + V(.2, 6.16, .59), V(6.6, .085, .08), I::Chrome, 1.12f);
        }
        M.Box(W.At(R, 3., 72.25), V(40., .43, .32), I::Brass, 1.f);
        for (int32 Half = 0; Half < 2; ++Half)
            for (int32 N = 0; N < 6; ++N) M.Pack(W.At(R - 20. + Half * 40., 25. + W.Dice.FRandRange(-1., 2.), 39. + N * 5.), V(15.4, 15.4, .5), P::Cover, W.Dice.RandRange(0, 23), I::Bone);
    }
    for (int32 K = 0; K < 3; ++K)
    {
        const V Middle = W.At(-118. + K * 118., 204., 20.);
        M.Box(Middle, V(19., 19., 1.2), I::Coal);
        for (int32 S = 0; S < 14; ++S) { const double A = UE_DOUBLE_TWO_PI * S / 14., B = UE_DOUBLE_TWO_PI * (S + 1) / 14.; M.Tri(Middle + V(0., 0., 1.6), Middle + V(FMath::Sin(A) * 15., FMath::Cos(A) * 15., 1.6), Middle + V(FMath::Sin(B) * 15., FMath::Cos(B) * 15., 1.6), I::Gold, .9f + .5f * FMath::Abs(float(FMath::Sin(A * 2. + .5)))); }
        M.Picture(Middle + V(0., 0., 2.), 4.1, 4.1, P::Cover, K * 7 + 2);
        M.Box(Middle + V(0., 0., 2.28), V(.45, .45, .18), I::Chrome);
    }
}

void Barber(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 K = 0; K < 2; ++K)
    {
        const V Middle = W.At(K ? 98. : -98., 0., 12.);
        M.Picture(Middle + V(0., 146., 0.), 72., 50., P::Mirror, 0);
        for (int32 N = 0; N < 6; ++N) for (const double Edge : {-75., 75.}) M.Blob(Middle + V(Edge, 102. + N * 18., 3.), V(3.4, 3.4, 3.4), 6, 4, I::Warm, 1.2f, 0.f, FPalmModel::Lamp);
        M.Box(Middle + V(0., 88., 5.), V(80., 2.4, 11.), I::White);
        const I Water[] = {I::Aqua, I::Red, I::BottleClear, I::BottleBlue, I::Amber};
        for (int32 N = 0; N < 9; ++N) Bottle(M, Middle + V(-66. + N * 16.5, 90.4, 7.), 17. + (N * 5 % 4) * 2.4, Water[(N + K) % 5], I::Chrome);
        // The chair looks into the street.
        const V Foot = W.At(K ? 98. : -98., 0., 50.);
        M.Lathe(Foot, {{23.f, 0.f}, {21.f, 4.f}, {5.f, 7.f}, {5.f, 30.f}, {11.f, 34.f}}, 14, I::Chrome, 1.f, .8f);
        M.Box(Foot + V(0., 41., 0.), V(24., 7., 21.), I::Lacquer, 1.1f);
        M.Quad(Foot + V(-22., 102., -24.), Foot + V(22., 102., -24.), Foot + V(23., 47., -12.), Foot + V(-23., 47., -12.), I::Lacquer, 1.2f);
        M.Box(Foot + V(0., 75., -22.), V(24., 29., 3.), I::Wine);
        M.Box(Foot + V(0., 113., -22.), V(12., 8., 4.), I::Lacquer, 1.1f);
        for (const double Arm : {-27., 27.}) { M.Box(Foot + V(Arm, 62., -1.), V(4., 2.6, 19.), I::White); M.Box(Foot + V(Arm, 52., -2.), V(1.6, 9., 14.), I::Chrome); }
        M.Box(Foot + V(0., 11., 27.), V(17., 1.8, 6.), I::Chrome, 1.1f);
    }
    for (int32 K = 0; K < 4; ++K) M.Box(W.At(0., 92. + K * 5., 18.), V(15., 2.3, 9.), K & 1 ? I::Mint : I::White);
}

void Hardware(FWindow& W)
{
    FPalmModel& M = W.M;
    M.Tiles(W.Side * 100. - 190., W.Floor + 40., W.Side * 100. + 190., W.Floor + 214., 8., PalmShopArt::Pegs, 64.);
    for (int32 K = 0; K < 24; ++K) M.Picture(W.At(-166. + (K % 8) * 47.5, 74. + (K / 8) * 50., 11.5), 20., 20., P::Tool, (K * 3 + K / 8) % 8);
    for (int32 Row = 0; Row < 4; ++Row)
    {
        if (Row) M.Box(W.At(-124., Row * 23.5 - .25, 52.), V(60. - 12. * Row, .25, 11.45), I::Tan, .83f);
        for (int32 K = 0; K < 5 - Row; ++K)
        {
            const V At = W.At(-172. + K * 24. + Row * 12., Row * 23.5, 52.);
            const FStockAngle Angle(M, At, ((7 * K + 5 * Row + 4) % 11 - 5) * 2.78);
            Can(M, At, 11., 23., I::Steel, 6 + ((K + Row) % 2));
        }
    }
    M.Box(W.At(12., 11., 56.), V(30., 11., 13.), I::Red); M.Box(W.At(12., 25., 56.), V(28., 3., 11.), I::Wine); M.Pipe(W.At(-10., 31., 56.), W.At(34., 31., 56.), 1.5, I::Chrome);
    for (int32 K = 0; K < 3; ++K) M.Lathe(W.At(84. + K * 5., K * 9., 58.), {{12.f, 0.f}, {15.f, 26.f}, {14.f, 26.f}, {13.5f, 20.f}, {0.f, 20.f}}, 11, K == 1 ? I::Orange : I::Steel, 1.f, .5f);
    for (const double R : {124., 158.}) M.Pipe(W.At(R, 0., 66.), W.At(R + 8., 200., 30.), 2.4, I::Yellow, 1.f, 4);
    for (int32 K = 1; K < 8; ++K) M.Pipe(W.At(124. + K, K * 25., 66. - K * 4.5), W.At(158. + K, K * 25., 66. - K * 4.5), 1.7, I::Chrome, 1.f, 4);
}

void Wok(FWindow& W)
{
    FPalmModel& M = W.M;
    const double Rail = 196.;
    M.Pipe(W.At(-184., Rail, 54.), W.At(96., Rail, 54.), 1.5, I::Chrome);
    for (int32 K = 0; K < 6; ++K) M.Picture(W.At(-160. + K * 45., Rail - 31., 54. + (K & 1) * 3.), 15., 31., P::Duck, 0, FPalmModel::Cut, 0., W.Dice.FRandRange(-22., 22.));
    M.Box(W.At(-44., Rail + 14., 54.), V(140., 3., 8.), I::Slate); M.Box(W.At(-44., Rail + 10., 54.), V(132., 1.2, 5.), I::Warm, 1.f, FPalmModel::Lamp);
    // Steamers in towers, bowls, and the table they stand on.
    M.Box(W.At(0., 24., 40.), V(188., 24., 26.), I::Lacquer); M.Box(W.At(0., 49.5, 40.), V(191., 2., 29.), I::Steel, 1.1f);
    for (int32 K = 0; K < 4; ++K)
    {
        const V Foot = W.At(-150. + K * 62., 51.5, 40.);
        const int32 Of = 2 + (K * 3 % 4);
        for (int32 N = 0; N < Of; ++N) { M.Lathe(Foot + V(0., N * 9.5, 0.), {{19.f, 0.f}, {19.f, 8.f}, {18.f, 9.f}}, 14, N & 1 ? I::Tan : I::Sand, 1.05f, .1f); }
        M.Lathe(Foot + V(0., Of * 9.5, 0.), {{20.f, 0.f}, {19.f, 3.f}, {3.f, 8.f}, {3.f, 10.f}, {0.f, 10.f}}, 14, I::Bread, 1.05f, .1f);
    }
    for (int32 K = 0; K < 6; ++K) M.Lathe(W.At(96. + (K % 3) * 28., 51.5 + (K / 3) * 6., 40. + (K / 3) * 3.), {{5.f, 0.f}, {11.f, 8.f}, {10.f, 8.f}, {0.f, 6.f}}, 10, K & 1 ? I::White : I::Blue, 1.05f, .5f);
    M.Picture(W.At(132., 144., 14.), 58., 29., P::Menu, 1);
    for (int32 K = 0; K < 2; ++K)
    {
        const V Foot = W.At(K ? 168. : 118., 186., 50.);
        M.Lathe(Foot, {{5.f, 0.f}, {13.f, 5.f}, {17.f, 14.f}, {13.f, 23.f}, {5.f, 28.f}}, 12, I::Lacquer, 1.15f, 0.f, FPalmModel::Lamp);
        for (const double Up : {-2., 28.}) M.Lathe(Foot + V(0., Up, 0.), {{6.f, 0.f}, {6.f, 3.f}}, 8, I::Gold, 1.1f, .5f);
        M.Pipe(Foot + V(0., -14., 0.), Foot, .9, I::Gold, 1.1f, 4);
        M.Pipe(Foot + V(0., 31., 0.), V(Foot.X, Ceiling, Foot.Z), .4, I::Coal, 1.f, 3);
    }
}

void Arcade(FWindow& W)
{
    FPalmModel& M = W.M;
    const V Was = M.Origin;
    for (int32 K = 0; K < 4; ++K)
    {
        const int32 Of = K % 3;
        M.Origin = Was + W.At(-140. + K * 93., 0., 36.);
        M.Yaw = K == 0 ? 14. : K == 3 ? -14. : K == 1 ? 5. : -5.;
        const auto Side = [&](double R, bool bRight)
        {
            const FIntRect Art = PalmShopArt::Cell(P::Flank, K);
            const FVector2f A((Art.Min.X + .5f) / PalmShopArt::Side, (Art.Min.Y + .5f) / PalmShopArt::Side), B((Art.Max.X - .5f) / PalmShopArt::Side, (Art.Max.Y - .5f) / PalmShopArt::Side);
            if (bRight) M.Quad(V(R, 180., 30.), V(R, 180., -28.), V(R, 0., -28.), V(R, 0., 30.), A, B, FPalmModel::Solid);
            else M.Quad(V(R, 180., -28.), V(R, 180., 30.), V(R, 0., 30.), V(R, 0., -28.), A, B, FPalmModel::Solid);
        };
        Side(-35., false); Side(35., true);
        M.Box(V(0., 178., 0.), V(35., 2., 29.), I::Coal);
        // The front leans back above the board with the sticks, and the name shines over it.
        M.Picture(V(0., 46., 31.), 33., 46., P::Cabinet, Of, FPalmModel::Solid, 0., 0., 0.f, 1.f, .64f, 1.f);
        const FIntRect Face = PalmShopArt::Cell(P::Cabinet, Of);
        const auto Uv = [&](float X, float Y) { return FVector2f((Face.Min.X + Face.Width() * X) / PalmShopArt::Side, (Face.Min.Y + Face.Height() * Y) / PalmShopArt::Side); };
        M.Quad(V(-33., 101., 14.), V(33., 101., 14.), V(33., 92., 38.), V(-33., 92., 38.), Uv(.01f, .5f), Uv(.99f, .63f), FPalmModel::Solid);
        M.Quad(V(-33., 156., 2.), V(33., 156., 2.), V(33., 101., 14.), V(-33., 101., 14.), I::Black, 1.f);
        const FIntRect Show = PalmShopArt::Cell(P::Screen, K == 0 ? 5 : K == 1 ? 6 : K == 2 ? 5 : 2);
        M.Quad(V(-26., 152., 4.6), V(26., 152., 4.6), V(26., 108., 14.2), V(-26., 108., 14.2), FVector2f((Show.Min.X + 1.f) / PalmShopArt::Side, (Show.Min.Y + 1.f) / PalmShopArt::Side), FVector2f((Show.Max.X - 1.f) / PalmShopArt::Side, (Show.Max.Y - 1.f) / PalmShopArt::Side), FPalmModel::Lamp);
        M.Quad(V(-34., 179., 26.), V(34., 179., 26.), V(34., 158., 22.), V(-34., 158., 22.), Uv(.04f, .015f), Uv(.96f, .135f), FPalmModel::Lamp);
    }
    M.Origin = Was;
    M.Yaw = 0.;
    // Sweets in a glass ball.
    const V Foot = W.At(182., 0., 60.);
    M.Lathe(Foot, {{12.f, 0.f}, {10.f, 3.f}, {3.f, 5.f}, {3.f, 56.f}, {10.f, 60.f}, {11.f, 76.f}, {8.f, 80.f}}, 10, I::Red, 1.05f, .5f);
    const I Sweet[] = {I::Yellow, I::Aqua, I::Red, I::White, I::Lime, I::Orange};
    for (int32 K = 0; K < 34; ++K) { const double A = K * 2.4, B = UE_DOUBLE_PI * ((K + .5) / 34. - .5); M.Blob(Foot + V(FMath::Sin(A) * FMath::Cos(B) * 10., 91. + FMath::Sin(B) * 10., FMath::Cos(A) * FMath::Cos(B) * 10.), V(2.3, 2.3, 2.3), 5, 3, Sweet[K % 6], 1.15f, .4f); }
    M.Lathe(Foot + V(0., 101., 0.), {{8.f, 0.f}, {8.f, 4.f}, {0.f, 6.f}}, 10, I::Red, 1.05f, .5f);
}

void Travel(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 K = 0; K < 4; ++K) { const double R = -138. + K * 92.; M.Box(W.At(R, 118., 12.), V(33., 48., 1.4), I::White); M.Picture(W.At(R, 118., 14.), 30.5, 45.5, P::Travel, K); }
    // The aeroplane they all want to sit in.
    const V Plane = W.At(6., 192., 52.);
    M.Blob(Plane, V(58., 7.2, 7.2), 10, 9, I::White, 1.1f, .4f);
    M.Box(Plane + V(0., 1.4, 7.), V(48., 1., .4), I::Red);
    M.Quad(Plane + V(-6., 0., 0.), Plane + V(10., 0., 0.), Plane + V(-12., -3., 25.), Plane + V(-24., -3., 25.), I::Chrome, 1.2f);
    M.Quad(Plane + V(-22., 2., -30.), Plane + V(-10., 2., -30.), Plane + V(12., 0., 0.), Plane + V(-6., 0., 0.), I::Chrome, 1.f);
    M.Quad(Plane + V(-60., 23., 0.), Plane + V(-49., 23., 0.), Plane + V(-36., 4., 0.), Plane + V(-56., 4., 0.), I::Red, 1.1f);
    M.Quad(Plane + V(-62., 3., -14.), Plane + V(-54., 3., -14.), Plane + V(-54., 3., 14.), Plane + V(-62., 3., 14.), I::Red, 1.1f);
    for (const double R : {-26., 26.}) M.Pipe(Plane + V(R, 6., 0.), V(Plane.X + R, Ceiling, Plane.Z), .3, I::Steel, 1.f, 3);
    // The globe.
    const V Foot = W.At(-128., 0., 54.);
    M.Lathe(Foot, {{15.f, 0.f}, {13.f, 3.f}, {2.f, 5.f}, {2.f, 14.f}}, 12, I::Walnut, 1.f, .4f);
    M.Blob(Foot + V(0., 34., 0.), V(20., 20., 20.), 16, 10, I::Blue, 1.1f, .5f);
    for (int32 K = 0; K < 7; ++K) { const double A = -1.1 + K * .37, B = (K * 5 % 7 - 3) * .22; const V N(FMath::Sin(A) * FMath::Cos(B), FMath::Sin(B), FMath::Cos(A) * FMath::Cos(B)); M.Blob(Foot + V(0., 34., 0.) + N * 18.6, V(5. + K % 3 * 2., 5., 3.), 7, 4, K & 1 ? I::Leaf : I::Sand, 1.1f, .2f); }
    const I Leather[] = {I::Crust, I::Navy, I::Red, I::Tan};
    for (int32 K = 0; K < 4; ++K)
    {
        const V Middle = W.At(94. + (K & 1) * 5., 12. + K * 23., 48.);
        const V Size(39. - K * 5., 11., 15.);
        M.Box(Middle, Size, Leather[K]);
        for (const double R : {-.6, .6}) M.Box(Middle + V(R * Size.X, 0., Size.Z), V(2., Size.Y + .3, .8), I::Brass, 1.f);
        M.Box(Middle + V(0., 3., Size.Z + 1.2), V(7., 1.4, 1.4), I::Brown);
        M.Picture(Middle + V(-Size.X * .2, -2., Size.Z + .5), 5.5, 5.5, P::Travel, K);
    }
    for (int32 K = 0; K < 3; ++K) M.Pack(W.At(-60. + K * 32., 11., 62.), V(12., 11., 1.), P::Travel, K + 1, I::White, 0.f, 1.f, 0.f, .62f);
}

void Bucket(FPalmModel& M, const V& Foot, double High, int32 Bunch, I Ink, double Turn)
{
    const float H = float(High);
    M.Lathe(Foot, {{H * .32f, 0.f}, {H * .46f, H}, {H * .42f, H}, {0.f, H * .84f}}, 10, Ink, 1.f, .5f);
    for (int32 K = 0; K < 3; ++K) M.Picture(Foot + V(FMath::Sin(Turn + K) * 2., High * 1.5, (K - 1) * High * .2), High * .92, High * .92, P::Flower, Bunch, FPalmModel::Cut, High * (.1 - K * .1), Turn * 20. + (K - 1) * 42.);
}

void Flowers(FWindow& W)
{
    FPalmModel& M = W.M;
    const I Tin[] = {I::Steel, I::Terra, I::Aqua, I::Yellow, I::White};
    for (int32 Row = 0; Row < 4; ++Row)
    {
        const double Up = Row * 32., Out = 62. - Row * 15.;
        M.Box(W.At(0., Up - 1.2, Out - 2.), V(188., 1.4, 9.), I::Wood); if (Row) M.Box(W.At(0., Up - 17., Out - 9.), V(188., 15., .8), I::Walnut, .8f);
        for (int32 K = 0; K < 8; ++K) Bucket(M, W.At(-163. + K * 46.5 + W.Dice.FRandRange(-4., 4.), Up, Out - 2.), 19. + W.Dice.FRandRange(0., 4.), (K * 3 + Row * 2) % 7, Tin[(K + Row) % 5], W.Dice.FRandRange(-1., 1.));
    }
    for (int32 K = 0; K < 3; ++K)
    {
        const V Foot = W.At(-128. + K * 128., 172., 54.);
        M.Lathe(Foot, {{0.f, 0.f}, {13.f, 4.f}, {19.f, 15.f}, {17.f, 15.f}, {0.f, 12.f}}, 11, I::Crust, 1.f, .1f);
        for (int32 N = 0; N < 3; ++N) M.Picture(Foot + V(0., 24., (N - 1) * 5.), 27., 22., P::Flower, N == 1 ? K * 2 + 3 : 7, FPalmModel::Cut, 0., (N - 1) * 50.);
        for (int32 N = 0; N < 3; ++N) M.Pipe(Foot + V(FMath::Sin(N * 2.1) * 18., 15., FMath::Cos(N * 2.1) * 18.), Foot + V(0., 62., 0.), .35, I::Tan, 1.f, 3);
    }
}

void Repair(FWindow& W)
{
    FPalmModel& M = W.M;
    for (int32 Row = 0; Row < 2; ++Row) Shelf(M, W.At(0., 56. + Row * 56., 28.), 188., 20., I::Slate);
    const I Body[] = {I::Walnut, I::Coal, I::Wood, I::Ash, I::Red};
    int32 Set = 0;
    for (int32 Row = 0; Row < 3; ++Row)
        for (int32 K = 0; K < 5 - Row; ++K, ++Set)
        {
            const double Half = 26. + W.Dice.FRandRange(-3., 4.), Room = 376. / (5 - Row);
            Television(M, W.At(-188. + Room * (K + .5) + W.Dice.FRandRange(-5., 5.), Row * 56. + 1.4 + Half * .76, 32. + W.Dice.FRandRange(-3., 6.)), Half, (Set * 5 + 1) % 8, Body[Set % 5], Row == 2 || Set % 4 == 1);
        }
    for (int32 K = 0; K < 4; ++K) M.Pack(W.At(-138. + K * 92., 9., 68.), V(18., 9., 6.), P::Radio, K, I::Brown);
}
}

double Deck(int32 Trade)
{
    // Where the floor of the shop is what one looks at, low; else as high as a table.
    const double High[] = {14., 14., 44., 48., 42., 48., 42., 50., 46., 14., 42., 34., 14., 48., 40., 46.};
    return High[(Trade % PalmShopArt::Trades + PalmShopArt::Trades) % PalmShopArt::Trades];
}

void Goods(FPalmModel& Into, const FShop& Shop)
{
    if (Shop.bShut) return;
    const int32 Trade = (Shop.Trade % PalmShopArt::Trades + PalmShopArt::Trades) % PalmShopArt::Trades;
    const double Side = Shop.bDoorLeft ? 1. : -1., Floor = Deck(Trade), Door = -Side * 200.;
    FWindow W{Into, FRandomStream(Shop.Seed * 31 + Trade), Side, Floor + 3.};
    // The board they stand on, the ceiling, and the tubes under it.
    const I Boards[] = {I::Ash, I::White, I::Slate, I::Wood, I::Walnut, I::White, I::Wood, I::Cream, I::Walnut, I::White, I::Wood, I::Steel, I::Black, I::Sky, I::Wood, I::Slate};
    Into.Box(V(Side * 100., Floor + 1.5, 41.), V(194., 1.5, 36.), Boards[Trade]);
    Into.Box(V(0., Ceiling + 1., 42.), V(286., 2., 38.), I::White, .8f);
    const I Tube = Trade == 1 || Trade == 7 || Trade == 8 || Trade == 14 || Trade == 4 || Trade == 11 ? I::Warm : Trade == 12 ? I::Magenta : I::Cold;
    for (int32 K = 0; K < 3; ++K) { Into.Box(V(-190. + K * 190., Ceiling - 3., 34.), V(66., 2., 7.), I::White, .9f); Into.Box(V(-190. + K * 190., Ceiling - 5.8, 34.), V(62., 1., 2.6), Tube, 1.f, FPalmModel::Lamp); }
    switch (Trade)
    {
    case 0: Laundry(W); break;
    case 1: Diner(W); break;
    case 2: Video(W); break;
    case 3: Pawn(W); break;
    case 4: Liquor(W); break;
    case 5: Shoes(W); break;
    case 6: Bait(W); break;
    case 7: Bakery(W); break;
    case 8: Records(W); break;
    case 9: Barber(W); break;
    case 10: Hardware(W); break;
    case 11: Wok(W); break;
    case 12: Arcade(W); break;
    case 13: Travel(W); break;
    case 14: Flowers(W); break;
    default: Repair(W); break;
    }
    // Its sign in the pane, on two wires, and the small one in the door.
    const double At = Side * (Trade == 2 || Trade == 5 || Trade == 13 || Trade == 1 ? 188. : 40.) + Side * (Shop.Seed % 3) * 14.;
    Into.Picture(V(At, 250., 72.), 62., 31., P::Neon, Trade, FPalmModel::Lamp);
    for (const double R : {-46., 46.}) Into.Pipe(V(At + R, 270., 72.), V(At + R, Ceiling, 72.), .3, I::Coal, 1.f, 3);
    Into.Picture(V(Door, 168., 51.), 21., 10.5, P::Door, 0, FPalmModel::Lamp);
}
}
