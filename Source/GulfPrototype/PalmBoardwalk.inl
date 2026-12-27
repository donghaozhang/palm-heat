// Included inside PalmFrontShapes, beside Storey. All attachments are
// built once on the existing shaping task. The units share the city's glass,
// weather, shadow/culling distances, wetness, sun clock and lamp budget.
namespace
{
// Keep jackets in the recessed display. A few books turn to face the
// pavement, a pile breaks the rows, and the fascia hides the shelf edge.
void WalkBookcase(const FMason& F, const FMason& Detail, double A, double B, double Sill, int32 Index)
{
    using I = EPalmInk;
    using K = EPalmSkin;
    constexpr I Cloth[] = {I::Navy, I::Walnut, I::Wine, I::Slate, I::BottleGreen, I::Tan,
        I::Brick, I::Forest, I::Brown, I::Teal, I::Sand, I::Olive, I::Terra, I::Bone};
    FPalmModel& Ink = Detail.M;
    // All foil and paper marks are just the visible face, on the same
    // material as the spine. No component, instance or decal per volume.
    auto Stamp = [&Ink](double X, double U, double O, double W, double H, I Tone, float Value = .66f)
    {
        Ink.Quad({X - W*.5, U + H*.5, O}, {X + W*.5, U + H*.5, O},
            {X + W*.5, U - H*.5, O}, {X - W*.5, U - H*.5, O}, Tone, Value);
    };
    FRandomStream Books(11942 + 175 * Index);
    for (int32 Row = 0; Row < 3; ++Row)
    {
        const double U = Sill + 7. + 38. * Row;
        F.Slab(A + 5., B - 5., U - 4., U, 6., 25., K::Walnut, .55);
        Stamp((A+B)*.5, U-1.1, 25.17, B-A-11., .34, I::Brass, .74f);
        const double Focus = FMath::Lerp(A, B, (Index+Row)%2 == 0 ? .32 : .69);
        const bool Pile = (Index + Row) % 3 == 1;
        bool Window = false;
        for (double X = A + 6.; X < B - 10.;)
        {
            if (!Window && X > Focus - 10. && X + 27. < B - 6.)
            {
                Window = true;
                if (Pile)
                {
                    double Top = U;
                    const int32 Count = 4 + Row;
                    for (int32 N = 0; N < Count; ++N)
                    {
                        const double Span = 20. - N * .7 + Books.FRandRange(0.f, 3.f);
                        const double H = Books.FRandRange(2.3f, 4.1f);
                        const double Mid = X + 12.6 + Books.FRandRange(-1.f, 1.f);
                        const double O = Books.FRandRange(19.f, 23.f);
                        Ink.Box({Mid, Top + H*.5, O-7.}, {Span*.5, H*.5, 7.}, Cloth[Books.RandRange(0, 13)], .64f);
                        Stamp(Mid, Top + H*.5, O+.11, Span-1.2, H-1., N%2 ? I::Tan : I::Bone, .51f);
                        Top += H;
                    }
                    X += 25.3;
                }
                else
                {
                    const double Mid = X+9.6;
                    const bool Cool = (Index+Row)%3 == 0;
                    Ink.Box({Mid,U+13.,14.}, {8.9,13.,2.2}, Cool ? I::Navy : I::Wine, .7f);
                    Stamp(Mid,U+19.,16.34,13.4,1.6,I::Bone);
                    Stamp(Mid,U+22.,16.34,8.5,.9,I::Brass);
                    Stamp(Mid,U+10.,16.34,13.4,11.,Cool ? I::Teal : I::Brick);
                    Stamp(Mid,U+2.3,16.34,5.3,.68,I::Cream);
                    const double X0=Mid+(Cool?-2.:2.);
                    for (int32 J=-2; J<=2; ++J)
                        Stamp(X0,U+11.2+J,16.47, FMath::Sqrt(6.25 - J*J)*2.,1.,I::Gold);
                    Stamp(Mid,U+6.1,16.47,13.4,3.2,Cool ? I::Navy : I::Brown);
                    X += 19.5;
                }
                const double Card = X - (Pile ? 10.5 : 9.8);
                Stamp(Card,U-2.,25.43,9.8,2.65,I::Bone,.86f);
                Stamp(Card,U-2.,25.57,5.6,.72,I::Coal);
                continue;
            }
            const int32 Shade = Books.RandRange(0, 13);
            const I Foil = Shade==5 || Shade==10 || Shade==13 ? I::Walnut : (Shade%2 ? I::Brass : I::Bone);
            const double Width = Books.FRandRange(2.6f, 5.5f);
            const double H = Books.FRandRange(17.f, 30.f);
            const double Peak = Books.FRandRange(17.6f, 22.4f);
            const double Mid = X + Width*.5;
            Ink.Box({Mid, U + H*.5, Peak-6.2}, {Width*.48, H*.5, 6.2},
                Cloth[Shade], Books.FRandRange(.42f, .82f));
            Stamp(Mid, U+H-3.7, Peak+.09, Width*.72, .83, Foil, .55f);
            if (Books.FRand() < .74f)
                Stamp(Mid, U+H-5.45, Peak+.09, Width*.62, .57, Foil, .53f);
            if (Width > 4.3)
                Stamp(Mid, U+H*.41, Peak+.09, .77, H*.28, Foil, .53f);
            Stamp(Mid, U+1.9, Peak+.09, Width*.89, .72, Foil);
            X += Width + Books.FRandRange(.05f,.42f);
        }
    }
}

void WalkPanes(FMade& Made, const PalmBoardwalk::FLease& Lot, double A, double B,
    double Sill, double Head, bool bDoor, int32 Index)
{
    using K = EPalmSkin;
    using I = EPalmInk;
    const FMason F{Made.Far}, Detail{Made.Near};
    const double Centre = (A + B) * .5;
    const FScheme& Finish = Schemes[Lot.Look];
    const I Edge = Lot.Look == 7 ? I::Walnut : Lot.Look == 5 ? I::Black : Finish.Sash;
    constexpr double Lip = 27.;
    const int32 Room = PalmFrontArt::RoomOf(Lot.Name);
    const bool bBook = Lot.Name == 14;
    const float Curtain = bDoor || bBook ? 0.f : (Index == 1 && Lot.Look == 1 ? 8.16f : 0.f);
    Made.Panes.Add({Centre, (Sill + Head) * .5, B - A + 1., Head - Sill + 1., Room,
        true, !bDoor && Index == 0 ? float(1 + Lot.Name * 2) : 0.f, Curtain, float(Sill)});
    ++Made.Windows;
    for (double X : {A, B})
    {
        F.Bar(X - 3.6, X + 3.6, Sill - 4., Head + 3., 0., Lip, Edge);
        Detail.Bar(X - 1., X + 1., Sill, Head, Lip, Lip + .8, I::Brass, .23);
    }
    F.Bar(A, B, Head - 3., Head + 4., 0., 26., Edge);
    F.Bar(A, B, Sill - 4., Sill + 3., 0., 26., Edge);
    if (bDoor)
    {
        ++Made.Doors;
        F.Bar(A + 3., B - 3., Sill + 2., Sill + 27., 2., 15., I::Brass, .8);
        F.Bar(A + 3., B - 3., Head - 31., Head - 27., 3., 15., Edge);
        F.Plate(Centre, Head - 12., 11., 24., 8., EPalmPlate::Open);
        const double X = Lot.DoorRight ? A + 19. : B - 19.;
        Detail.Bar(X - 3.6, X + 3.6, 87., 141., 3., 8., I::Steel);
        Detail.M.Pipe({X, 91., 17.}, {X, 137., 17.}, 1.62, I::Brass, 1.f, 8);
        for (double Height : {91., 137.})
            Detail.M.Pipe({X, Height, 8.}, {X, Height, 17.}, 1.85, I::Brass, 1.f, 8);
        F.Slab(A - 5., B + 5., -3., Sill, -2., 34., K::Chips, 1.);
        Detail.Bar(A + 3., B - 3., 1., 2.5, 31., 36., I::Brass, .4);
        return;
    }

    // Narrow operable lights sit above the uninterrupted view into the shop.
    const double Transom = Head - (Lot.Name == 2 ? 39. : 25.);
    F.Bar(A + 2., B - 2., Transom - 2., Transom + 2., 3., 16., Edge, .8);
    for (double X = A + 43.; X < B - 26.; X += 43.)
        F.Bar(X - 1.1, X + 1.1, Transom + 2., Head - 3., 4., 13., Edge, .5);
    F.Slab(A - 5., B + 5., Sill - 10., Sill - 3., 2., 32., K::ShellStone, 1.3);
    Detail.Bar(A - 3., B + 3., Sill - 10., Sill - 8.5, 31., 33., I::Brass, .35);
    // Water catches on the sill corners. A little salt scale dries on the
    // surround while runoff continues down the narrower tiled plinth.
    for (double X : {A+7., B-7.})
    {
        const int32 Seed = 11*Lot.Name + 7*Index + int32(X>A+8.);
        Spill(Made.Dirt, X, Sill-10., 25.81, 10., Sill-23., EPalmStain::Drip, Seed);
    }
    // Open shelving in front of the pane has a different parallax from
    // the room behind it. The pieces stay within the reveal of the sill.
    if (bBook) WalkBookcase(F, Detail, A, B, Sill, Index);
    else if (Lot.Name == 2 || Lot.Name == 5)
    {
        F.Bar(A + 4., B - 4., Sill, Sill + 5., 3., 24., I::Wood);
        const bool bCafe = Lot.Name == 2;
        for (double X : {A + 22., A + 42., B - 24.})
        {
            const double U = Sill + 5.;
            const I Colour = X > Centre ? I::BottleGreen : bCafe ? I::BottleBrown : I::Gold;
            Detail.M.Pipe({X,U,15.}, {X,U+13.,15.}, 5., Colour, .87f, 8);
            Detail.M.Pipe({X,U+13.,15.}, {X,U+19.,15.}, 2., Colour, 1.f, 7);
            Detail.M.Pipe({X,U+4.,15.}, {X,U+10.,15.}, 5.35, I::Cream, .96f, 8);
        }
        if (!Index)
        {
            Detail.Bar(Centre-17., Centre+17., Sill+6., Sill+49., 9., 14., I::Brass);
            Detail.Plate(Centre, Sill+27.5, 14.5, 15., 20., bCafe ? EPalmPlate::Menu : EPalmPlate::Notice);
        }
    }
}

void WalkPorch(FMade& Made, const PalmBoardwalk::FLease& Lot, double Half)
{
    using I = EPalmInk;
    using K = EPalmSkin;
    const FMason F{Made.Far}, Near{Made.Near};
    const bool bWide = Lot.Fit == PalmBoardwalk::EFit::Arcade;
    const double W = bWide ? 179. : 148.;
    // No solid panel across the void below. The original vestibule,
    // ceiling, side returns and recessed doors remain open down to the step.
    Made.Bodies.Emplace(FVector(-19., -Half, 330.), FVector(18., Half, 395.));
    F.Slab(-Half, Half, 331., 392., -20., 11., bWide ? K::RoseStone : K::ShellStone, 2.);
    F.Bar(-Half, Half, 330., 336., 8., 17., I::Brass);
    F.Bar(-Half, Half, 389., 395., 8., 17., I::Brass);
    F.Board(0., 362., W, W / 8., 10., 22., Lot.Name, I::Walnut, false);
    ++Made.Signs;
    for (double Sign : {-1., 1.})
    {
        const double X = Sign * (Half - (bWide ? 16. : 28.));
        for (int32 J = 0; J < 3; ++J)
        {
            const double Span = (Half - W - 9.) * (.5 + J * .2);
            const double Mid = Sign * (W + 6. + Span * .5);
            const double U = 352. + J * 9.;
            F.Bar(Mid - Span * .5, Mid + Span * .5, U, U + 3., 10., 17., I::Brass);
        }
        if (bWide) continue;
        F.Slab(X - 14., X + 14., -3., 332., -26., 7., K::Flutes, 1.4);
        F.Slab(X - 15., X + 15., -3., 37., -15., 11., K::DarkChips);
        F.Sconce(X, 208., 7., EGlow::Warm);
        Made.Lamps.Add({FVector(X, 208., 23.), int32(EGlow::Warm), false});
        Near.Bar(X - 12., X + 12., 142., 172., 7., 10., I::Brass);
        Near.Plate(X, 157., 10.35, 10.5, 13., Sign < 0. ? EPalmPlate::Vacancy : EPalmPlate::Bell);
        Spill(Made.Dirt, X, 191., 7.4, 12., 47., EPalmStain::Rust, Sign < 0. ? 1 : 0);
        Made.Bodies.Emplace(FVector(-18., -X-14., 0.), FVector(10., -X+14., 330.));
    }
    if (bWide)
    {
        for (double X : {-210., 210.})
        {
            F.Spot(X, 330., -59., EGlow::Warm);
            Made.Lamps.Add({FVector(X, 317., -59.), int32(EGlow::Warm), true});
        }
    }
    else
    {
        // A narrow brass-lined runner stops inside the recess.
        F.Slab(-118., 118., .2, 1.8, -266., -8., K::WineCloth, .2);
        for (double X : {-113., 113.}) Near.Bar(X - 1.4, X + 1.4, .7, 2.2, -264., -11., I::Brass, .2);
    }
}

// Small steps follow the slope. A solid box to ground level would
// prevent walking under the fabric and would stop rays in empty air.
void CanvasBounds(FMade& Made, double Half, double Low, double Front, double Reach, double Drop)
{
    for (int32 I = 0; I < 6; ++I)
    {
        const double A = I / 6., B = (I+1.) / 6.;
        Made.Bodies.Emplace(FVector(Front + A*Reach, -Half, Low - B*Drop - 2.6),
            FVector(Front + B*Reach, Half, Low - A*Drop + .65));
    }
}

void WalkFascia(FMade& Made, const PalmBoardwalk::FLease& Lot, double Half, const FScheme& Finish)
{
    const FMason F{Made.Far};
    const bool bShade = Lot.Fit == PalmBoardwalk::EFit::Patio;
    Made.Bodies.Emplace(FVector(-19., -Half, 323.), FVector(21., Half, 382.));
    F.Slab(-Half, Half, 325., 382., -20., 13., Finish.Frame, 2.2);
    F.Board(0., 355., 174., 21.75, 12., 22., Lot.Name, Finish.Iron, false);
    F.Bar(-Half, Half, 323., 327., 6., 25., EPalmInk::Brass, .8);
    for (double Sign : {-1.,1.})
    {
        const double X = Sign * (Half - 36.);
        F.Sconce(X, 354., 13., EGlow::Warm);
        Made.Lamps.Add({FVector(X,354.,32.), int32(EGlow::Warm),false});
    }
    if (bShade)
    {
        CanvasBounds(Made, Half - 16., 317., -8., 116., 41.);
        Awning(F, Made, -Half + 16., Half - 16., 317., -8., 116., 41., Finish.Cloth, Finish.Iron);
        ++Made.Awnings;
    }
    ++Made.Signs;
}

#include "PalmBoardwalkUpper.inl"

void WalkShop(const FWall& Wall, FMade& Made)
{
    using I = EPalmInk;
    using K = EPalmSkin;
    using PalmBoardwalk::EFit;
    const auto& Lot = PalmBoardwalk::Row[Wall.Boardwalk];
    const auto& Finish = Schemes[Lot.Look];
    const double W = Lot.Width * .5;
    Made.Far.bInside = Made.Near.bInside = false;
    GuestFloors(Wall.Boardwalk,Made);
    if (Lot.Fit == EFit::Lobby || Lot.Fit == EFit::Arcade) { WalkPorch(Made, Lot, W); return; }
    if (Lot.Fit == EFit::Band || Lot.Fit == EFit::Patio) { WalkFascia(Made, Lot, W, Finish); return; }

    const FMason F{Made.Far}, Near{Made.Near};
    const bool bGarden = Lot.Fit == EFit::Returns;
    const bool bBook = Lot.Name == 14, bKiosk = W < 220.;
    const bool bAwning = Lot.Name == 2 || bBook || Lot.Name == 4;
    const bool bDoor = !bGarden && !bKiosk;
    const double Hand = Lot.DoorRight ? 1. : -1.;
    const double Sill = bGarden ? 61. : bBook ? 35. : bKiosk ? 56. : 39.;
    constexpr double Head = 243., Jamb = 39., Pier = 13.;
    const double Left = -W + Jamb + (bDoor && Hand < 0. ? 140. : 0.);
    const double End = W - Jamb - (bDoor && Hand > 0. ? 140. : 0.);
    const int32 Panels = FMath::Clamp(int32(FMath::RoundToInt((End - Left) / 177.)), 2, 5);
    const double PlinthA = bDoor && Hand < 0. ? Left - 5. : -W;
    const double PlinthB = bDoor && Hand > 0. ? End + 5. : W;
    F.Slab(PlinthA, PlinthB, -5., Sill - 5., -26., 25., Finish.Riser, 1.2);
    F.Slab(PlinthA, PlinthB, -5., 13., -18., 29., Finish.Base, 1.);
    F.Slab(-W, W, Head, 329., -26., 24., bBook ? K::Walnut : Finish.Wall, 1.);
    F.Slab(-W, W, 313., 322., 20., 39., Finish.Frame, 1.8);
    F.Bar(-W, W, Head + 1., Head + 8., 22., 34., Finish.Iron);
    // A level fascia is interrupted by a projecting transom and rain lip;
    // every piece visible from the carriageway has an actual underside.
    const double Plate = FMath::Min(W - 34., bBook ? 155. : 183.);
    F.Board(0., 287., Plate, Plate / 8., 23., 32., Lot.Name, Finish.Iron, false);
    ++Made.Signs;
    if (bAwning)
    {
        CanvasBounds(Made, W - 14., 261., 28., bGarden ? 84. : 119., 29.);
        Awning(F, Made, -W + 14., W - 14., 261., 28., bGarden ? 84. : 119., 29., Finish.Cloth, Finish.Iron);
        ++Made.Awnings;
    }
    else
    {
        const double Edge = bKiosk ? 77. : 106.;
        Made.Bodies.Emplace(FVector(28., -W + 5., 252.), FVector(Edge, W - 5., 261.));
        F.Slab(-W + 5., W - 5., 252., 261., 25., Edge, bKiosk ? K::Walnut : K::Flutes, 1.);
        F.Shine(-W + 9., W - 9., 254., 256., Edge, Edge + 1.4, Finish.Neon);
        for (double X : {-W + 65., W - 65.})
        {
            F.M.Pipe({X, 265., Edge - 4.}, {X, 309., 24.}, 1.35, I::Steel, .88f, 6);
            F.Spot(X, 252., Edge - 17., EGlow::Warm);
            Made.Lamps.Add({FVector(X, 241., Edge - 17.), int32(EGlow::Warm), true});
        }
    }
    const double Bay = (End - Left) / Panels;
    for (int32 Index = 0; Index < Panels; ++Index)
    {
        const double A = Left + Bay * Index, B = A + Bay;
        WalkPanes(Made, Lot, A + 5., B - 5., Sill, Head, false, Index);
        if (Index) F.Bar(A - 3., A + 3., Sill - 1., Head, -5., 28., Finish.Iron);
    }
    if (bDoor)
    {
        const double X = Hand * (W - Jamb - 56.);
        WalkPanes(Made, Lot, X - 53., X + 53., 5., Head, true, Panels);
        const double Divider = Hand * (W - Jamb - 126.);
        F.Slab(Divider - 16., Divider + 16., -2., Head + 2., -20., 30., Finish.Frame, 1.4);
        Near.Plate(Divider, 154., 30.28, 11., 17., bBook ? EPalmPlate::Notice : EPalmPlate::Menu);
        F.Bar(X - 57., X + 57., 0., 3., 31., 45., I::Slate, 1.2);
    }
    for (double Sign : {-1., 1.})
    {
        const double X = Sign * (W - 20.);
        F.Slab(X - 19., X + 19., -3., Head + 6., -25., 29., bBook ? K::PaleBrick : Finish.Frame, 1.4);
        F.Slab(X - 19., X + 19., -3., 27., 26., 33., Finish.Base, .85);
        const bool bPipe = Sign * Hand < 0. && Lot.Name % 2 == 0;
        Soil(Made.Dirt, {X-17., 27., 33.47}, Down, 34., 27., EPalmStain::Splash,
            50.*Lot.Name+(Sign>0. ? 198. : 0.), .59, 1.);
        if (bPipe)
        {
            Spill(Made.Dirt, X, 103., 29.52, 16., 75., EPalmStain::Damp, Lot.Name + 17);
            Spill(Made.Dirt, X-5., 46., 29.67, 11., 18., EPalmStain::Crack, Lot.Name + 8);
        }
        if (bPipe)
        {
            F.M.Pipe({X, 23., 34.}, {X, 235., 34.}, 4.25, I::Steel, .84f, 8);
            F.M.Pipe({X, 235., 34.}, {X, 248., 27.}, 4.25, I::Steel, .84f, 8);
            for (double U : {55., 171., 231.})
            {
                Near.Bar(X-6., X+6., U-1.3, U+1.3, 29., 39., I::Slate, .5);
                Spill(Made.Dirt, X + 1., U, 29.4, 11., FMath::Min(U - 30., 57.), EPalmStain::Rust, int32(U));
            }
        }
        else
        {
            F.Sconce(X, 193., 29., EGlow::Warm);
            Made.Lamps.Add({FVector(X, 193., 44.), int32(EGlow::Warm), false});
            Near.Plate(X, 144., 29.35, 11., 8., EPalmPlate::Number);
            Spill(Made.Dirt, X, 175., 29.5, Pier, 95., EPalmStain::Drip, int32(Lot.Name + Sign));
        }
    }
    const double Span = PalmFrontStains::High(EPalmStain::Splash);
    const double DirtHeight = FMath::Min(Sill - 9., Span);
    Soil(Made.Dirt, {PlinthA, DirtHeight, 25.5}, Down, PlinthB - PlinthA, DirtHeight - 13., EPalmStain::Splash, double(Lot.Name * 27), 1. - DirtHeight / Span, 1. - 13. / Span);
    Soil(Made.Dirt, {PlinthA, 13., 29.5}, Down, PlinthB - PlinthA, 13., EPalmStain::Splash, double(Lot.Name * 27), 1. - 13. / Span, 1.);
    Soil(Made.Dirt, {-W, 313., 24.6}, Down, 2. * W, 56., EPalmStain::Runs, double(Lot.Name * 51), 0., .42);
    // Includes the closed glazing, not the adjoining arcade or the awning.
    Made.Bodies.Emplace(FVector(-22., -W, -4.), FVector(31., W, 329.));
    if (bDoor)
    {
        const double X = Hand * (W - Jamb - 56.);
        Made.Bodies.Emplace(FVector(29., -X-57., 0.), FVector(45., -X+57., 3.));
    }
}
}
