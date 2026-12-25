// What tells cars of one body apart from afar: their outline. Seven models are made of the same body of a sports car; these parts make seven cars of it, and give some of the
// others a wing or a bar, too. Only sums, like PalmCarBodyShapes.inl, which has to come first. In the space of the car: ahead +X, right +Y, up +Z, in centimetres.

namespace PalmCarShapes
{
enum EKit : uint32 { Flares = 1, Wing = 2, Whale = 4, Louvres = 8, Chin = 16, Skirts = 32, Scoop = 64, Panes = 128, Vinyl = 256, Lip = 512, Bar = 1024, Rack = 2048 };

const FStuff Glazed = { FLinearColor(.007f, .008f, .009f, 1.f), .05f, 0.f }, Leather = { FLinearColor(.019f, .018f, .017f, 1.f), .74f, 0.f }, Lens = { FLinearColor(.62f, .60f, .52f, 1.f), .08f, 0.f },
    Grain = { FLinearColor(.010f, .010f, .011f, 1.f), .84f, 0.f };        // black plastic for whatever is flat: a smooth one throws the whole sun into the lens, and is white

/** How high the roof is: a crown along the middle that falls off to the sides, both measured every ten centimetres. */
struct FRoof { int32 Car; double Front; double Crown[14], Fall[8]; };
const FRoof Roofs[] = {
    { Muscle, 0., { 128.4, 129.3, 129.6, 129.7, 129.6, 129.6, 129.5, 129.3, 129.2, 128.9, 128., 125.1, 121.5, 118. }, { 0., .05, .2, .42, 1.1, 2.03, 4.6, 19. } },
    { Sedan, 10., { 151., 151.5, 151.9, 152.2, 152.5, 152.5, 152.5, 152.5, 152.2, 151.9, 151.4, 150.7, 149.5, 142. }, { 0., .1, .22, .46, .9, 1.62, 6.7, 32. } },
};

inline double RoofAt(const FRoof& Roof, double X, double Y)
{
    const auto Read = [](const double* From, int32 Count, double At) { const double A = FMath::Clamp(At, 0., Count - 1.001); const int32 I = int32(A); return FMath::Lerp(From[I], From[I + 1], A - I); };
    return Read(Roof.Crown, 14, (Roof.Front - X) * .1) - Read(Roof.Fall, 8, FMath::Max(Y, -Y) * .1);
}

/** Something thin that lies on the roof, with a rounded edge all round. */
inline void AddOnRoof(FPart& Part, const FRoof& Roof, double Front, double Rear, double Left, double Right, double Tall, const FStuff& Stuff)
{
    constexpr int32 Steps = 8;
    const double Edge[] = { 0., .35, .9 }, High[] = { -.35, .72, 1. };         // in from the rim, share of the height
    TArray<double> Along, Over;
    const auto Fill = [&Edge](TArray<double>& Into, double From, double To)
    {
        const double Way = To > From ? 1. : -1.;
        for (int32 I = 0; I < 3; ++I) Into.Add(From + Way * Edge[I]);
        for (int32 I = 1; I < Steps; ++I) Into.Add(FMath::Lerp(From + Way * Edge[2], To - Way * Edge[2], double(I) / Steps));
        for (int32 I = 2; I >= 0; --I) Into.Add(To - Way * Edge[I]);
    };
    Fill(Along, Front, Rear); Fill(Over, Left, Right);
    const int32 Count = Along.Num();
    const auto Lift = [&](int32 I) { const int32 K = FMath::Min(I, Count - 1 - I); return K < 3 ? High[K] : 1.; };
    TArray<FVector> Points;
    for (int32 R = 0; R < Count; ++R) for (int32 C = 0; C < Count; ++C) Points.Add(FVector(Along[R], Over[C], RoofAt(Roof, Along[R], Over[C]) + Tall * FMath::Min(Lift(R), Lift(C))));
    Part.Sheet(Points, Count, (Rear < Front) == (Right > Left) ? -1. : 1., Stuff);
}

/** A wide wheel arch: one that swells out of the body in its colour, or a band of black plastic with an edge and two ends of its own. */
inline void AddFlare(FPart& Part, const FArch& Arch, const int16* Foot, const FVector& Wheel, double Side, bool bBand)
{
    constexpr int32 Columns = 10;                   // further from the wheel, further out
    static const FVector2D Swell[Columns] = { {.6, -2.4}, {-.2, -.4}, {-.3, 1.9}, {.1, 2.7}, {.9, 3.1}, {2.4, 3.2}, {4.6, 2.75}, {6.6, 1.8}, {8.2, .7}, {9., -.5} };
    static const FVector2D Band[Columns] = { {.6, -2.4}, {-.2, -.4}, {-.3, 1.3}, {.1, 2.}, {.9, 2.35}, {3.2, 2.45}, {6., 2.25}, {7.4, 1.9}, {8.1, 1.3}, {8.2, -1.4} };
    const int32 Last = Arch.Count - 1;
    TArray<FVector> Points;
    for (int32 Step = bBand ? -1 : 0; Step <= (bBand ? Last + 1 : Last); ++Step)
    {
        const int32 I = FMath::Clamp(Step, 0, Last);
        const double Turn = FMath::DegreesToRadians(Arch.From + 7.5 * I), Raised = bBand ? 1. : FMath::Min(-.06 + .3 * FMath::Min(I, Last - I), 1.);      // both ends of a swelling dip into the body: it is open there
        for (int32 C = 0; C < Columns; ++C)
        {
            const FVector2D Each = (bBand ? Band : Swell)[C];
            const double R = Arch.Edge[I][0] * .1 + Each.X, Skin = FMath::Lerp(Arch.Edge[I][1] * .1, Foot[I] * .1, FMath::Clamp(Each.X / 9., 0., 1.));
            const double Above = I != Step ? -2.4 : Each.Y > 0. ? Each.Y * Raised : Each.Y;      // the first and the last row of a band are the walls that close it
            Points.Add(FVector(Wheel.X + R * FMath::Cos(Turn), Side * (Skin + Above), Wheel.Z + R * FMath::Sin(Turn)));
        }
    }
    Part.Sheet(Points, Columns, -Side, bBand ? Rubber : Coat, bBand ? 0 : 1);
}

/** A dam under the front bumper: round both corners of it and back to the wheels, where it runs out. */
inline void AddChin(FPart& Part)
{
    struct FAt { double X, Y, Foot, Full; };        // the lower edge of the bumper from the middle to a wheel, and how much there is of the dam
    static const FAt Path[] = {
        { 237.7, 0., 24.6, 1. }, { 237.6, 9., 24.6, 1. }, { 236.8, 20., 24.5, 1. }, { 235.5, 31., 24.4, 1. }, { 233.7, 42., 24.4, 1. }, { 231.6, 52., 24.3, 1. },
        { 229.2, 60.6, 24.2, 1. }, { 227.1, 67.2, 24.1, 1. }, { 225.4, 71.8, 24.1, 1. }, { 223.3, 74.9, 23.9, .97 }, { 221.2, 76.95, 23.8, .92 }, { 217.9, 78.3, 23.7, .85 },
        { 212.6, 79.4, 23.4, .76 }, { 206., 80.2, 23.1, .68 }, { 197., 81., 22.95, .6 }, { 186., 81.9, 22.7, .52 }, { 178., 82.55, 22.6, .42 }, { 172.2, 83., 22.5, .24 },
    };
    constexpr int32 Half = UE_ARRAY_COUNT(Path) - 1;
    Part.Carry(2 * Half + 1, { {-6., 1.2}, {-1.2, .9}, {.6, .3}, {1.3, -1.}, {3.1, -6.2}, {3.1, -7.1}, {2.4, -7.6}, {-6., -7.}, {-6., 1.2} }, Grain, 0, [](int32 I, const FVector2D& Q)
    {
        const int32 K = I < Half ? Half - I : I - Half;
        const FAt& At = Path[K];
        const FAt& Before = Path[FMath::Max(K - 1, 0)];
        const FAt& After = Path[FMath::Min(K + 1, Half)];
        const FVector Out = K == 0 ? FVector(1., 0., 0.) : FVector(After.Y - Before.Y, Before.X - After.X, 0.).GetSafeNormal();
        const double Far = Q.X > 0. ? Q.X * At.Full : Q.X;
        return FVector(At.X + Out.X * Far, (I < Half ? -1. : 1.) * (At.Y + Out.Y * Far), At.Foot + (Q.Y < 0. ? Q.Y * At.Full : Q.Y));
    });
}

/** Between the wheels, below the doors. */
inline void AddSkirt(FPart& Part, double Side)
{
    static const double At[] = { 90., 89.2, 86.8, 82.5, 75., 3., -69., -76.5, -80.8, -83.2, -84. }, Full[] = { 0., .4, .7, .92, 1., 1., 1., .92, .7, .4, 0. };       // both ends run out into the body
    Part.Carry(UE_ARRAY_COUNT(At), { {-3., 27.1}, {.5, 26.9}, {2.3, 26.2}, {4., 24.7}, {4.6, 23.5}, {4.5, 22.4}, {3.6, 18.4}, {3., 16.9}, {2.2, 16.2}, {-6., 16.4}, {-3., 27.1} }, Coat, 1, [Side](int32 I, const FVector2D& Q)
    {
        return FVector(At[I], Side * (85. + Q.X * (Q.X > 0. ? Full[I] : 1.)), 27.1 + (Q.Y - 27.1) * (.6 + .4 * Full[I]));
    });
}

/** On two posts over the boot. */
inline void AddWing(FPart& Part)
{
    const TArray<FVector2D> Blade = { {0., 0.}, {-1.4, 1.3}, {-6., 2.5}, {-13., 2.7}, {-21., 3.1}, {-27., 4.6}, {-27.6, 4.3}, {-27., 3.7}, {-20., 1.6}, {-12., .5}, {-4., -.4}, {-1., -.6}, {0., 0.} };
    Part.Carry(15, Blade, Coat, 1, [](int32 I, const FVector2D& Q) { const double Y = -71. + 142. * I / 14., Bow = Y * Y / 5041.; return FVector(-205. - 1.5 * Bow + Q.X, Y, 114. - 1.6 * Bow + Q.Y); });
    const TArray<FVector2D> Plate = { {3., -1.}, {2.2, 3.}, {-4., 6.6}, {-30., 9.4}, {-31.4, 8.6}, {-31.4, -4.}, {-30., -5.4}, {-4., -4.6}, {1.6, -3.4}, {3., -1.} };
    const TArray<FVector2D> Post = { {0., 0.}, {-2.5, .85}, {-7., 1.}, {-13., .5}, {-15., 0.}, {-13., -.5}, {-7., -1.}, {-2.5, -.85}, {0., 0.} };
    for (const double Side : { -1., 1. })
    {
        Part.Carry(4, Plate, Coat, 1, [Side](int32 I, const FVector2D& Q)
        {
            const double Out[] = { 70.8, 71.05, 72.35, 72.6 }, Full = I == 0 || I == 3 ? .975 : 1.;
            return FVector(-219. + (Q.X + 14.) * Full, Side * Out[I], 114.2 + Q.Y * Full);
        });
        Part.Carry(5, Post, Satin, 0, [Side](int32 I, const FVector2D& Q) { const double A = I / 4.; return FVector(-199. - 8. * A + Q.X * (1. + .25 * (1. - A)), Side * (48. + Q.Y * (1.2 - .4 * A)), FMath::Lerp(93., 114.6, A)); });
    }
}

/** A broad tail with a rubber edge, risen from the lid of the boot. */
inline void AddWhale(FPart& Part)
{
    const auto Place = [](int32 I, const FVector2D& Q)
    {
        const double Y = -66. + 132. * I / 16., A = FMath::Max(Y, -Y) / 66., Round = A * A * A;
        return FVector(-203. + Q.X * (1. - .16 * Round), Y, 95. - .4 * Round + (Q.Y - .5) * (1. - .32 * Round));
    };
    Part.Carry(17, { {3., -1.6}, {0., .7}, {-8., 2.6}, {-20., 5.6}, {-34., 9.8}, {-35., 9.3}, {-34., 6.4}, {-24., 1.4}, {-22., -2.}, {3., -1.6} }, Coat, 1, Place);
    Part.Carry(17, { {-33.2, 9.4}, {-34.4, 10.7}, {-37.8, 12.2}, {-39.6, 12.}, {-40., 10.8}, {-38.6, 8.6}, {-34.4, 6.6}, {-33.2, 9.4} }, Rubber, 0, Place);
}

/** Slats over the sloping pane of the tail. */
inline void AddLouvres(FPart& Part)
{
    const auto Pane = [](double X) { return 125.4 + (X + 110.) * .389; };
    for (int32 I = 0; I < 8; ++I)
    {
        const double X = -112.5 - 9.4 * I, Z = Pane(X) + 1.3, Half = 57. + .5 * I;
        Part.Carry(9, { {0., 0.}, {-.4, .55}, {-9.6, -1.35}, {-10.9, -1.75}, {-11.2, -2.4}, {-10.8, -2.5}, {-9.7, -1.95}, {0., 0.} }, Grain, 0,
            [=](int32 K, const FVector2D& Q) { const double A = -1. + K / 4.; return FVector(X + Q.X, Half * A, Z + Q.Y - 1.3 * A * A * A * A); });
    }
    for (const double Y : { -58.5, 0., 58.5 })
        Part.Carry(2, { {1.1, -.6}, {1.1, 1.}, {.7, 1.5}, {-.7, 1.5}, {-1.1, 1.}, {-1.1, -.6}, {1.1, -.6} }, Grain, 0,
            [=](int32 K, const FVector2D& Q) { const double X = K ? -190.4 : -110.6; return FVector(X, Y + Q.X, Pane(X) + Q.Y - (Y == 0. ? 0. : 1.5)); });
}

/** Breathes through the bonnet. */
inline void AddScoop(FPart& Part)
{
    const auto Lid = [](double X) { return 92.95 - .000665 * (95. - X) * (95. - X); };        // the bonnet along its middle
    static const double Over[] = { -1.12, -1.06, -1., -.9, -.6, -.2, .2, .6, .9, 1., 1.06, 1.12 }, High[] = { -.08, .06, .55, .88, .99, 1., 1., .99, .88, .55, .06, -.08 };
    constexpr int32 Across = 12;
    TArray<FVector> Shell, Mouth;
    for (int32 R = 0; R <= 10; ++R)
    {
        const double A = R / 10., X = 150. - 58. * A, Tall = 6.6 * (1. - A * A * (1.6 - .6 * A)) + .25, Half = 19. + 5. * A;
        for (int32 C = 0; C < Across; ++C) Shell.Add(FVector(X, Half * Over[C], Lid(X) - .35 + Tall * High[C]));
    }
    Part.Sheet(Shell, Across, -1., Coat, 1);
    for (const FVector2D& Each : { FVector2D(150., 1.), FVector2D(149.4, .93), FVector2D(146., .86), FVector2D(132., .8) })       // the edge rolled in, and the dark behind it
        for (int32 C = 0; C < Across; ++C) Mouth.Add(FVector(Each.X, 19. * Over[C] * Each.Y, Lid(150.) - .35 + 6.85 * High[C] * Each.Y));
    Part.Sheet(Mouth, Across, -1., Grain);
    TArray<FVector> Back;
    for (int32 C = 0; C < Across; ++C) Back.Add(FVector(134., 19. * Over[C] * .82, Lid(150.) - .35 + 6.85 * High[C] * .82));
    Part.Lid(Back, FVector(1., 0., 0.), Soot);
}

/** Aside: a direction that the tube never takes. */
inline void AddTube(FPart& Part, const TArray<FVector>& Way, double R, const FStuff& Stuff, const FVector& Aside)
{
    TArray<FVector2D> Round;
    for (int32 I = 0; I <= 10; ++I) Round.Add(FVector2D(R * FMath::Cos(2. * UE_DOUBLE_PI * I / 10.), R * FMath::Sin(2. * UE_DOUBLE_PI * I / 10.)));
    Part.Carry(Way.Num(), Round, Stuff, 0, [&Way, &Aside](int32 I, const FVector2D& Q)
    {
        const FVector On = (Way[FMath::Min(I + 1, Way.Num() - 1)] - Way[FMath::Max(I - 1, 0)]).GetSafeNormal(), A = FVector::CrossProduct(On, Aside).GetSafeNormal(), B = FVector::CrossProduct(On, A);
        return Way[I] + A * Q.X + B * Q.Y;
    });
}

/** Two rails along the roof and slats across: black on the tall one, bright on the saloon. */
inline void AddRack(FPart& Part, bool bTall)
{
    const double Front = bTall ? 6. : -8., Rear = bTall ? -206. : -90., Half = bTall ? 63. : 49., Foot = bTall ? 193.2 : 149.9, High = bTall ? 202.4 : 158.2, R = bTall ? 1.5 : 1.15;
    const FStuff& Stuff = bTall ? Satin : Bright;
    for (const double Side : { -1., 1. })
    {
        const double Y = Side * Half;
        AddTube(Part, { FVector(Front + 9., Y, Foot), FVector(Front + 4.6, Y, High - 3.4), FVector(Front + 2.4, Y, High - .9), FVector(Front - 1., Y, High), FVector(Rear + 1., Y, High), FVector(Rear - 2.4, Y, High - .9), FVector(Rear - 4.6, Y, High - 3.4), FVector(Rear - 9., Y, Foot) }, R, Stuff, FVector(0., 1., 0.));
        for (int32 I = 1; I < (bTall ? 4 : 2); ++I) { const double X = FMath::Lerp(Front, Rear, I / (bTall ? 4. : 2.)); AddTube(Part, { FVector(X, Y, Foot), FVector(X, Y, High) }, R * .85, Stuff, FVector(1., 0., 0.)); }
    }
    const int32 Slats = bTall ? 8 : 4;
    for (int32 I = 0; I < Slats; ++I)
    {
        const double X = FMath::Lerp(Front - 3., Rear + 3., I / double(Slats - 1));
        Part.Carry(2, { {-2.2, .1}, {-1.9, .6}, {1.9, .6}, {2.2, .1}, {1.9, -.5}, {-1.9, -.5}, {-2.2, .1} }, Stuff, 0, [=](int32 K, const FVector2D& Q) { return FVector(X + Q.X, K ? Half : -Half, High + Q.Y); });
    }
}

/** A bar with lamps behind the cab of a pickup. */
inline void AddBar(FPart& Part)
{
    const auto Tube = [&Part](const TArray<FVector>& Way, double R) { AddTube(Part, Way, R, Satin, FVector(.8, .1, .05)); };
    TArray<FVector> Hoop;
    for (const double Side : { -1., 1. })
    {
        TArray<FVector> Half;
        Half.Add(FVector(-47., Side * 78., 88.)); Half.Add(FVector(-47., Side * 76., 140.));
        for (int32 I = 0; I <= 6; ++I) { const double Turn = UE_DOUBLE_PI * .5 * I / 6.; Half.Add(FVector(-47., Side * (59. + 15. * FMath::Cos(Turn)), 188. + 15. * FMath::Sin(Turn))); }
        for (int32 I = 0; I < Half.Num(); ++I) Hoop.Add(Side < 0. ? Half[I] : Half[Half.Num() - 1 - I]);
        Tube({ FVector(-46., Side * 72., 180.), FVector(-54., Side * 72.6, 172.), FVector(-124., Side * 75., 98.) }, 2.5);
    }
    Tube(Hoop, 3.2);
    const FVector2D Can[] = { {-42., .1}, {-42., 5.}, {-39.5, 7.6}, {-34.5, 8.3}, {-34.1, 8.1}, {-34.1, 7.5}, {-34.6, 7.3} }, Face[] = { {-34.6, 7.3}, {-33.9, 5.}, {-33.7, .1} };
    for (const double Y : { -44., -16., 16., 44. })
    {
        TArray<FVector> Shell, Front;
        for (int32 I = 0; I <= 16; ++I)
        {
            const double Turn = 2. * UE_DOUBLE_PI * I / 16.;
            for (const FVector2D& Each : Can) Shell.Add(FVector(Each.X, Y + Each.Y * FMath::Cos(Turn), 213.5 + Each.Y * FMath::Sin(Turn)));
            for (const FVector2D& Each : Face) Front.Add(FVector(Each.X, Y + Each.Y * FMath::Cos(Turn), 213.5 + Each.Y * FMath::Sin(Turn)));
        }
        Part.Sheet(Shell, UE_ARRAY_COUNT(Can), 1., Satin);
        Part.Sheet(Front, UE_ARRAY_COUNT(Face), 1., Lens);
    }
}

/** An edge of black rubber: on the lid of the boot of the saloon, or over the pane of the small one's tailgate. */
inline void AddLip(FPart& Part, int32 Car)
{
    const bool bRoof = Car == Hatchback;
    const double X = bRoof ? -146. : -196., Z = bRoof ? 147.1 : 102.4, Half = bRoof ? 57. : 69.;
    const TArray<FVector2D> Outline = bRoof ? TArray<FVector2D>{ {2., -.7}, {0., .5}, {-9., 1.2}, {-20., 1.}, {-26., 1.7}, {-26.8, 1.2}, {-26.2, .2}, {-20., -1.4}, {-10., -2.6}, {2., -.7} }
                                            : TArray<FVector2D>{ {1., -.8}, {0., .3}, {-6., 1.8}, {-14., 5.4}, {-19., 8.8}, {-20.4, 8.8}, {-20.6, 7.8}, {-17.6, 2.}, {-17., -2.4}, {1., -.8} };
    Part.Carry(15, Outline, Grain, 0, [=](int32 I, const FVector2D& Q)
    {
        const double A = -1. + I / 7., Round = A * A * A * A;
        return FVector(X + (bRoof ? 3. : 2.) * A * A + Q.X * (1. - .2 * Round), Half * A, Z - (bRoof ? 3.6 : .9) * A * A - (bRoof ? 1.4 : 0.) * Round + Q.Y * (1. - (bRoof ? .3 : .45) * Round));
    });
}

/** Everything of a kit in one piece, for the body of the car. */
inline void FillKit(const FBody& Body, uint32 Kit, FPart& Part)
{
    for (const double Side : { -1., 1. })
    {
        if (Kit & Flares)
            for (const FArch& Arch : Arches)
                if (Arch.Car == Body.Car)
                    for (const FFoot& Foot : Feet) if (Foot.Car == Arch.Car && Foot.Rear == Arch.Rear) AddFlare(Part, Arch, Foot.Out, Arch.Rear ? Body.Rear : Body.Front, Side, Body.Car != Muscle);
        if (Kit & Skirts) AddSkirt(Part, Side);
        if (Kit & Panes) AddOnRoof(Part, Roofs[0], 1., -62., Side * 7.5, Side * 57., .9, Glazed);
    }
    if (Kit & Chin) AddChin(Part);
    if (Kit & Wing) AddWing(Part);
    if (Kit & Whale) AddWhale(Part);
    if (Kit & Louvres) AddLouvres(Part);
    if (Kit & Scoop) AddScoop(Part);
    if ((Kit & Vinyl) && Body.Car == Muscle)
    {
        AddOnRoof(Part, Roofs[0], -46., -106., -60.5, 60.5, .5, Leather);
        AddOnRoof(Part, Roofs[0], -43.6, -46.2, -60.5, 60.5, .8, Bright);
    }
    if ((Kit & Vinyl) && Body.Car == Sedan) AddOnRoof(Part, Roofs[1], 9., -103., -51., 51., .5, Leather);
    if (Kit & Rack) AddRack(Part, Body.Car == SUV);
    if (Kit & Lip) AddLip(Part, Body.Car);
    if ((Kit & Lip) && Body.Car == Sedan) AddOnRoof(Part, Roofs[1], 2., -46., -37., 37., .8, Glazed);
    if (Kit & Bar) AddBar(Part);
}
}
