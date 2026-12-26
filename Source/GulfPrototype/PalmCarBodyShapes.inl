// What PalmCarBody puts on the cars: the picture of their seams, the picture of the dust, and the small parts. Only sums, so that it can run beside the game.
// In the space of the car: ahead +X, right +Y, up +Z, in centimetres.

namespace PalmCarShapes
{
#include "PalmCarBodyData.inl"

enum ECar : int32 { Sedan, Muscle, Hatchback, Pickup, SUV, CarCount };

struct FBody
{
    int32 Car = Sedan;
    FVector Front = FVector::ZeroVector, Rear = FVector::ZeroVector, Hinge = FVector::ZeroVector;     // the middle of the wheels and the hinge of the door, on the right
};

using FLevels = TArray<TArray<FColor>>;     // a picture and all its smaller ones, the largest first

/** Adds the smaller ones. */
inline void Halve(FLevels& Levels, int32 Wide, int32 High)
{
    while (Wide > 1 || High > 1)
    {
        const int32 W = FMath::Max(1, Wide / 2), H = FMath::Max(1, High / 2);
        TArray<FColor> Less;
        Less.SetNumUninitialized(W * H);
        const TArray<FColor>& From = Levels[Levels.Num() - 1];
        for (int32 Y = 0; Y < H; ++Y)
            for (int32 X = 0; X < W; ++X)
            {
                const int32 X0 = FMath::Min(X * 2, Wide - 1), X1 = FMath::Min(X0 + 1, Wide - 1), Y0 = FMath::Min(Y * 2, High - 1) * Wide, Y1 = FMath::Min(Y * 2 + 1, High - 1) * Wide;
                const FColor A = From[Y0 + X0], B = From[Y0 + X1], C = From[Y1 + X0], D = From[Y1 + X1];
                Less[Y * W + X] = FColor(uint8((A.R + B.R + C.R + D.R + 2) / 4), uint8((A.G + B.G + C.G + D.G + 2) / 4), uint8((A.B + B.B + C.B + D.B + 2) / 4), uint8((A.A + B.A + C.A + D.A + 2) / 4));
            }
        Levels.Add(MoveTemp(Less));
        Wide = W; High = H;
    }
}

constexpr int32 SeamsWide = 1024, SeamsHigh = 512, NoiseSize = 256;

/**
 * How near the next seam is: 255 on it, 0 at five centimetres, so that the material draws a sharp line whatever the distance. Red the car from the left, green from above,
 * blue its front and its tail beside each other, alpha from the right. The material looks up the place of the paint in it.
 */
inline void DrawSeamPaths(TConstArrayView<int16> Paths, FLevels& Levels)
{
    constexpr float Reach = 5.f;
    TArray<FColor>& Dots = Levels.AddDefaulted_GetRef();
    Dots.Init(FColor(0, 0, 0, 0), SeamsWide * SeamsHigh);
    int32 Points = 0;
    for (int32 At = 0; At < Paths.Num(); At += 2 + 2 * Points)
    {
        if (Paths.Num() - At < 2) break;
        const int32 Kind = Paths[At];
        Points = Paths[At + 1];
        if (Points < 2 || Points > (Paths.Num() - At - 2) / 2) break;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            if ((Kind == 1 && Side == 1) || (Kind == 2 && Side == 0)) continue;
            const float Flip = Side ? -1.f : 1.f, StepX = (Kind <= 3 ? 560.f : 400.f) / SeamsWide, StepY = 200.f / SeamsHigh;
            const auto Place = [&](int32 I)
            {
                const float A = Paths[At + 2 + 2 * I] * .1f, B = Paths[At + 3 + 2 * I] * .1f;
                return Kind <= 2 ? FVector2f(A + 280.f, 200.f - B) : Kind == 3 ? FVector2f(A + 280.f, B * Flip + 100.f) : FVector2f(A * Flip + (Kind == 5 ? 300.f : 100.f), 200.f - B);
            };
            for (int32 I = 0; I + 1 < Points; ++I)
            {
                const FVector2f From = Place(I), To = Place(I + 1), Way = To - From;
                const float Length = Way.X * Way.X + Way.Y * Way.Y + 1.e-6f;
                const int32 X0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(From.X, To.X) - Reach) / StepX)), X1 = FMath::Min(SeamsWide - 1, FMath::CeilToInt32((FMath::Max(From.X, To.X) + Reach) / StepX));
                const int32 Y0 = FMath::Max(0, FMath::FloorToInt32((FMath::Min(From.Y, To.Y) - Reach) / StepY)), Y1 = FMath::Min(SeamsHigh - 1, FMath::CeilToInt32((FMath::Max(From.Y, To.Y) + Reach) / StepY));
                for (int32 Y = Y0; Y <= Y1; ++Y)
                    for (int32 X = X0; X <= X1; ++X)
                    {
                        const float DX = (X + .5f) * StepX - From.X, DY = (Y + .5f) * StepY - From.Y, Along = FMath::Clamp((DX * Way.X + DY * Way.Y) / Length, 0.f, 1.f);
                        const float Off = FMath::Sqrt(FMath::Square(DX - Along * Way.X) + FMath::Square(DY - Along * Way.Y));
                        if (Off >= Reach) continue;
                        FColor& Dot = Dots[Y * SeamsWide + X];
                        uint8& Mine = Kind == 3 ? Dot.G : Kind > 3 ? Dot.B : Side ? Dot.A : Dot.R;
                        Mine = FMath::Max(Mine, uint8(255.f * (1.f - Off / Reach) + .5f));
                    }
            }
        }
    }
    Halve(Levels, SeamsWide, SeamsHigh);
}

inline void DrawSeams(int32 Car, FLevels& Levels)
{
    DrawSeamPaths(MakeArrayView(SeamLines + SeamsFrom[Car], SeamsFrom[Car + 1] - SeamsFrom[Car]), Levels);
}

inline float Speck(int32 X, int32 Y, int32 Seed)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u + uint32(Seed) * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffffffu) / 16777216.f;
}

/** Clouds from large to small, 0 to 1. It goes on where it began on both sides. */
inline float Cloud(float U, float V, int32 Seed)
{
    float Sum = 0.f, All = 0.f, Share = .5f;
    for (int32 Octave = 0, Cells = 4; Octave < 5; ++Octave, Cells *= 2, Share *= .55f)
    {
        const float X = U * Cells, Y = V * Cells;
        const int32 A = FMath::FloorToInt32(X), B = FMath::FloorToInt32(Y);
        const float P = FMath::SmoothStep(0.f, 1.f, X - A), Q = FMath::SmoothStep(0.f, 1.f, Y - B);
        const auto At = [=](int32 I, int32 J) { return Speck(I % Cells, J % Cells, Seed + Octave); };
        Sum += Share * FMath::Lerp(FMath::Lerp(At(A, B), At(A + 1, B), P), FMath::Lerp(At(A, B + 1), At(A + 1, B + 1), P), Q);
        All += Share;
    }
    return FMath::Clamp((Sum / All - .5f) * 1.9f + .5f, 0.f, 1.f);
}

/** Dust and sun in red and blue, specks for the scratches in green. */
inline void DrawNoise(FLevels& Levels)
{
    TArray<FColor>& Dots = Levels.AddDefaulted_GetRef();
    Dots.SetNumUninitialized(NoiseSize * NoiseSize);
    for (int32 Y = 0; Y < NoiseSize; ++Y)
        for (int32 X = 0; X < NoiseSize; ++X)
        {
            const float U = (X + .5f) / NoiseSize, V = (Y + .5f) / NoiseSize;
            Dots[Y * NoiseSize + X] = FColor(uint8(255.f * Cloud(U, V, 1)), uint8(255.f * Speck(X, Y, 77)), uint8(255.f * Cloud(U, V, 31)), 255);
        }
    Halve(Levels, NoiseSize, NoiseSize);
}

struct FStuff { FLinearColor Ink; float Rough, Metal; };        // Ink.A 0: the colour of the car
const FStuff Coat = { FLinearColor(0.f, 0.f, 0.f, 0.f), .3f, 0.f }, Liner = { FLinearColor(.021f, .020f, .019f, 1.f), .82f, 0.f }, Rubber = { FLinearColor(.016f, .016f, .017f, 1.f), .52f, 0.f },
    Satin = { FLinearColor(.011f, .011f, .012f, 1.f), .34f, 0.f }, Bright = { FLinearColor(.80f, .79f, .78f, 1.f), .09f, 1.f }, Soot = { FLinearColor(.008f, .0075f, .007f, 1.f), .9f, 0.f }, Iron = { FLinearColor(.17f, .15f, .13f, 1.f), .58f, 1.f };

struct FPart
{
    struct FCorner { FVector P, N; FLinearColor Ink; float Rough, Metal; };
    TArray<FCorner> Corners;
    TArray<uint32> Tris[2];         // 0 small stuff, 1 the paint of the car

    void Tri(int32 Slot, uint32 A, uint32 B, uint32 C)
    {
        const FVector Face = FVector::CrossProduct(Corners[C].P - Corners[A].P, Corners[B].P - Corners[A].P);
        if (Face.SizeSquared() < 1.e-7) return;
        const bool bTurn = FVector::DotProduct(Face, Corners[A].N + Corners[B].N + Corners[C].N) < 0.;
        Tris[Slot].Add(A); Tris[Slot].Add(bTurn ? C : B); Tris[Slot].Add(bTurn ? B : C);
    }

    /** Points in rows of so many columns. Its outside is where the cross product of the way down the rows and the way along the columns points, times Out. */
    void Sheet(const TArray<FVector>& Points, int32 Columns, double Out, const FStuff& Stuff, int32 Slot = 0)
    {
        const int32 Rows = Points.Num() / Columns;
        const uint32 From = uint32(Corners.Num());
        for (int32 R = 0; R < Rows; ++R)
            for (int32 C = 0; C < Columns; ++C)
            {
                const FVector Down = Points[FMath::Min(R + 1, Rows - 1) * Columns + C] - Points[FMath::Max(R - 1, 0) * Columns + C];
                const FVector Over = Points[R * Columns + FMath::Min(C + 1, Columns - 1)] - Points[R * Columns + FMath::Max(C - 1, 0)];
                Corners.Add({ Points[R * Columns + C], (FVector::CrossProduct(Down, Over) * Out).GetSafeNormal(), Stuff.Ink, Stuff.Rough, Stuff.Metal });
            }
        for (int32 R = 0; R + 1 < Rows; ++R)
            for (int32 C = 0; C + 1 < Columns; ++C)
            {
                const uint32 A = From + R * Columns + C, B = A + 1, D = A + Columns;
                Tri(Slot, A, B, D);
                Tri(Slot, B, D + 1, D);
            }
    }

    /** A flat end. */
    void Lid(const TArray<FVector>& Rim, const FVector& N, const FStuff& Stuff, int32 Slot = 0)
    {
        const uint32 From = uint32(Corners.Num());
        for (const FVector& P : Rim) Corners.Add({ P, N, Stuff.Ink, Stuff.Rough, Stuff.Metal });
        for (int32 I = 1; I + 1 < Rim.Num(); ++I) Tri(Slot, From, From + I, From + I + 1);
    }

    /** An outline that ends where it begins, carried from place to place, with a lid on both ends. Place says where a point of it is at one of them. */
    template <typename FPlace> void Carry(int32 Places, const TArray<FVector2D>& Outline, const FStuff& Stuff, int32 Slot, FPlace&& Place)
    {
        const int32 Columns = Outline.Num();
        TArray<FVector> Points;
        double Out = 0.;
        for (int32 R = 0; R < Places; ++R) for (const FVector2D& Each : Outline) Points.Add(Place(R, Each));
        for (int32 C = 0; C + 1 < Columns; ++C)         // which way is out: the turn of the outline in the middle of its way
        {
            const int32 At = Places / 2 * Columns, Last = Places / 2 > 0 ? At - Columns : At + Columns;
            const FVector Way = (Points[At] - Points[Last]) * (Last < At ? 1. : -1.);
            Out += FVector::DotProduct(Way, FVector::CrossProduct(Points[At + C] - Points[At], Points[At + C + 1] - Points[At]));
        }
        Sheet(Points, Columns, Out < 0. ? 1. : -1., Stuff, Slot);
        for (int32 End = 0; End < 2; ++End)
        {
            const int32 From = End ? Points.Num() - Columns : 0, Next = End ? From - Columns : Columns;
            TArray<FVector> Rim;
            FVector Way(0., 0., 0.);
            for (int32 C = 0; C + 1 < Columns; ++C) { Rim.Add(Points[From + C]); Way = Way + Points[From + C] - Points[Next + C]; }
            Lid(Rim, Way.GetSafeNormal(), Stuff, Slot);
        }
    }

    /** Something long on a flank: at every place along the car the same outline, given as how far out and how high. The first and the last place are bevelled. */
    template <typename FOut> void Rail(const TArray<double>& Along, const TArray<FVector2D>& Outline, double Side, const FStuff& Stuff, FOut&& Out, bool bLids)
    {
        FVector2D Middle(0., 0.);
        for (const FVector2D& Each : Outline) Middle += Each / double(Outline.Num());
        TArray<FVector> Points;
        for (int32 R = 0; R < Along.Num(); ++R)
        {
            const double Full = R == 0 || R == Along.Num() - 1 ? .72 : 1.;
            for (const FVector2D& Each : Outline)
                Points.Add(FVector(Along[R], Side * (Out(Along[R]) + Middle.X + (Each.X - Middle.X) * Full), Middle.Y + (Each.Y - Middle.Y) * Full));
        }
        Sheet(Points, Outline.Num(), -Side, Stuff);
        if (!bLids) return;
        TArray<FVector> Rim[2];
        for (int32 I = 0; I < Outline.Num(); ++I) { Rim[0].Add(Points[I]); Rim[1].Add(Points[Points.Num() - Outline.Num() + I]); }
        Lid(Rim[0], FVector(Along[0] > Along[Along.Num() - 1] ? 1. : -1., 0., 0.), Stuff);
        Lid(Rim[1], FVector(Along[0] > Along[Along.Num() - 1] ? -1. : 1., 0., 0.), Stuff);
    }
};

/** The housing of a wheel, dark and ribbed, so that one does not look through the car above a tyre, and the edge of the wing rolled over it. */
inline void AddArch(FPart& Part, const FArch& Arch, const FVector& Wheel, double Side)
{
    const auto Ring = [&](int32 I, double Further, double Out)
    {
        const double Turn = FMath::DegreesToRadians(Arch.From + 7.5 * I), R = Arch.Edge[I][0] * .1 + Further;
        return FVector(Wheel.X + R * FMath::Cos(Turn), Side * Out, Wheel.Z + R * FMath::Sin(Turn));
    };
    static const FVector2D Rolled[] = { {2.4, -.06}, {1.8, .22}, {1.1, .44}, {.4, .44}, {-.05, .20}, {-.18, -.5}, {-.05, -1.8}, {.4, -3.2} };       // further from the wheel, further out
    static const FVector2D House[] = { {.4, .02}, {1.8, .07}, {3.4, .15}, {4.6, .38}, {4.8, .70}, {3.4, 1.} };                                       // further from the wheel, share of the way in
    double Widest = 0.;
    for (int32 I = 0; I < Arch.Count; ++I) Widest = FMath::Max(Widest, Arch.Edge[I][1] * .1);
    const double Inside = FMath::Max(49., Widest - 39.);
    TArray<FVector> Lip, Cave, Wall;
    for (int32 I = 0; I < Arch.Count; ++I)
    {
        const double Edge = Arch.Edge[I][1] * .1, Next = Arch.Edge[I][2] * .1, Raised = FMath::Min(1., FMath::Min(I, Arch.Count - 1 - I) / 2.);
        for (const FVector2D& Each : Rolled) Lip.Add(Ring(I, Each.X, FMath::Lerp(Edge, Next, FMath::Clamp(Each.X / 2.5, 0., 1.)) + (Each.Y > 0. ? Each.Y * Raised : Each.Y)));
        const double Rib = I % 2 ? 1. : 0.;
        for (const FVector2D& Each : House) Cave.Add(Ring(I, Each.X - (Each.Y > .1 && Each.Y < 1. ? Rib : 0.), FMath::Lerp(Edge, Inside, Each.Y)));
        for (const double Further : { 3.4, -6., -16., -27. }) Wall.Add(Ring(I, FMath::Max(Further, 12. - Arch.Edge[I][0] * .1), Inside));
    }
    Part.Sheet(Lip, UE_ARRAY_COUNT(Rolled), -Side, Coat, 1);
    Part.Sheet(Cave, UE_ARRAY_COUNT(House), -Side, Liner);
    Part.Sheet(Wall, 4, -Side, Liner);
}

/** Handles as the cars have them, only that those are painted on or flat: what is there is covered. Style 0 a black flap, 1 a bright one, 2 a bright bar. */
struct FGrip { int32 Car; bool bDoor; double Front, Rear, Low, High, Out; int32 Style; };
const FGrip Grips[] = {
    { Muscle, true, -46.6, -62.9, 77.4, 80.6, 90.8, 0 }, { Hatchback, true, -6.5, -23.5, 77.8, 82.6, 88., 0 }, { Hatchback, false, -114.2, -131.2, 82.8, 87.6, 87.1, 0 },
    { Sedan, true, 10.9, -5.9, 87.7, 91.9, 86.2, 1 }, { Sedan, false, -82.1, -98.9, 89.7, 93.8, 86., 1 },
    { Pickup, true, 30., 10., 108.2, 111.4, 101.6, 2 }, { SUV, true, 8.2, -11.8, 108.2, 111.4, 101.6, 2 }, { SUV, false, -90.4, -110.4, 108.9, 112.1, 101.1, 2 },
};

/** The hollow for the fingers behind each of them, in the same order: the flank there at the lower edge of the handle, how much it widens downwards and forwards, from where to where the dark goes, how deep. */
struct FCup { double Skin, Down, Ahead, Low, High, Deep; };
const FCup Cups[] = {
    { 90.28, .175, .05, 74.7, 77.9, 1.7 }, { 87.85, .085, -.1, 75.7, 78.3, 1.3 }, { 86.55, .08, .2, 81.3, 83.3, 1. },
    { 85.58, .157, -.05, 84.1, 88.2, .75 }, { 85.55, .17, .02, 86., 90.2, 1.1 },
    { 98.9, 0., 0., 106., 112.4, .25 }, { 98.9, 0., 0., 106., 112.4, .25 }, { 99.17, 0., 0., 106.6, 113., .3 },
};
static_assert(UE_ARRAY_COUNT(Cups) == UE_ARRAY_COUNT(Grips), "one hollow to a handle");

inline void AddGrip(FPart& Part, const FGrip& Grip, double Side)
{
    const double L = Grip.Low, H = Grip.High, Out = Grip.Out;
    TArray<FVector2D> Outline;
    if (Grip.Style == 2) for (const FVector2D& Each : { FVector2D(-2.6, H + .3), FVector2D(-.3, H + .35), FVector2D(.4, H), FVector2D(.7, H - .8), FVector2D(.7, L + .8), FVector2D(.4, L), FVector2D(-.3, L - .35), FVector2D(-2.6, L - .3) }) Outline.Add(Each);
    else for (const FVector2D& Each : { FVector2D(-.7, H + .3), FVector2D(.8, H + .25), FVector2D(1.45, H - .2), FVector2D(1.8, H - 1.1), FVector2D(1.8, L + .7), FVector2D(1.45, L), FVector2D(.7, L - .3), FVector2D(-.4, L - .2) }) Outline.Add(Each);
    const TArray<double> Along = { Grip.Front + .35, Grip.Front - .15, Grip.Rear + .15, Grip.Rear - .35 };
    // The car has the hollow, but so small a thing gets no shade of its own and is as pale as the door. A dark ground in it: where the door is further out, it hides it, so the edge is the car's own.
    const FCup& Cup = Cups[&Grip - Grips];
    TArray<FVector> Dark;
    for (int32 R = 0; R <= 4; ++R)
        for (int32 C = 0; C <= 8; ++C)
        {
            const double T = R * .25, U = C * .25 - 1., Round = U * U * U * U, Z = FMath::Lerp(Cup.High, Cup.Low, T * (Grip.Style == 0 ? 1. - .35 * Round : 1.));
            const double Bed = Grip.Style == 2 ? 1. : (1. - Round) * (Grip.Style == 1 ? 1. - T * T * T : 1.);
            Dark.Add(FVector(FMath::Lerp(Grip.Front - .8, Grip.Rear + .8, C * .125), Side * (Cup.Skin + Cup.Down * (L - Z) - Cup.Ahead * U - .3 - Cup.Deep * Bed), Z));
        }
    Part.Sheet(Dark, 9, Side, Soot);
    const auto Level = [Out](double) { return Out; };
    Part.Rail(Along, Outline, Side, Grip.Style == 0 ? Satin : Bright, Level, true);
    if (Grip.Style == 0)    // a bright line let into it
    {
        const double M = .5 * (L + H);
        Part.Rail({ Grip.Front - .9, Grip.Front - 1.2, Grip.Rear + 1.2, Grip.Rear + .9 }, { FVector2D(1.78, M + .34), FVector2D(1.93, M + .22), FVector2D(1.93, M - .22), FVector2D(1.78, M - .34) }, Side, Bright, Level, false);
    }
}

/** A strip of rubber along the flank between the wheels, in one piece from seam to seam. Out: the flank at some places, from ahead backwards. */
struct FStrip { int32 Car; double Middle, Half, Front, Rear; FVector2D Out[7]; };
const FStrip Strips[] = {
    { Muscle, 60., 1.6, 85.5, -83.5, { {86., 91.33}, {70., 91.6}, {38., 91.76}, {0., 91.83}, {-34., 91.77}, {-66., 91.64}, {-84., 91.57} } },
    { Hatchback, 48.5, 2., 79., -97., { {80., 86.5}, {50., 87.1}, {10., 87.6}, {-30., 88.}, {-60., 87.8}, {-90., 87.5}, {-98., 87.3} } },
    { SUV, 84., 1.7, 113., -74., { {116., 97.5}, {88., 97.1}, {74., 97.37}, {32., 98.09}, {4., 98.42}, {-24., 98.67}, {-74., 98.95} } },
    { Pickup, 84., 1.7, 119., -22., { {122., 96.4}, {106., 97.2}, {74., 97.77}, {42., 98.24}, {10., 98.57}, {-6., 98.69}, {-22., 98.6} } },
};

inline void AddStrip(FPart& Part, const FStrip& Strip, double Side, bool bDoor)
{
    // Where the seams of the doors cross it, from ahead backwards.
    TArray<double> Cuts;
    int32 Points = 0;
    for (int32 At = SeamsFrom[Strip.Car]; At < SeamsFrom[Strip.Car + 1]; At += 2 + 2 * Points)
    {
        Points = SeamLines[At + 1];
        if (SeamLines[At] != 0) continue;
        for (int32 I = 0; I + 1 < Points; ++I)
        {
            const int16* const P = &SeamLines[At + 2 + 2 * I];
            const double A = P[1] * .1 - Strip.Middle, B = P[3] * .1 - Strip.Middle, X = FMath::Lerp(P[0] * .1, P[2] * .1, A == B ? 0. : A / (A - B));
            if ((A < 0.) != (B < 0.) && X < Strip.Front - 2. && X > Strip.Rear + 2.) Cuts.Add(X);
        }
    }
    Cuts.Add(Strip.Front + .5); Cuts.Add(Strip.Rear - .5);
    for (int32 I = 0; I < Cuts.Num(); ++I) for (int32 J = I + 1; J < Cuts.Num(); ++J) if (Cuts[J] > Cuts[I]) { const double Was = Cuts[I]; Cuts[I] = Cuts[J]; Cuts[J] = Was; }
    const auto Out = [&Strip](double X)
    {
        int32 I = 0;
        while (I < 5 && X < Strip.Out[I + 1].X) ++I;
        return FMath::Lerp(Strip.Out[I].Y, Strip.Out[I + 1].Y, FMath::Clamp((Strip.Out[I].X - X) / (Strip.Out[I].X - Strip.Out[I + 1].X), 0., 1.));
    };
    const double M = Strip.Middle, H = Strip.Half;
    for (int32 I = 0; I + 1 < Cuts.Num(); ++I)
    {
        if ((I == 1) != bDoor || Cuts[I] - Cuts[I + 1] < 4.) continue;      // the front door is what comes after the first seam
        const double Front = Cuts[I] - .55, Rear = Cuts[I + 1] + .55;
        TArray<double> Along = { Front, Front - .5 }, Within = { Front - 1.2, Front - 1.4 };
        for (double X = Front - 14.; X > Rear + 6.; X -= 14.) { Along.Add(X); Within.Add(X); }
        Along.Add(Rear + .5); Along.Add(Rear); Within.Add(Rear + 1.4); Within.Add(Rear + 1.2);
        Part.Rail(Along, { FVector2D(-.3, M + H), FVector2D(.45, M + H - .05), FVector2D(.95, M + H - .5), FVector2D(1.1, M + H - 1.1), FVector2D(1.1, M - H + 1.1), FVector2D(.95, M - H + .5), FVector2D(.45, M - H + .05), FVector2D(-.3, M - H) }, Side, Rubber, Out, true);
        Part.Rail(Within, { FVector2D(1.08, M + .38), FVector2D(1.24, M + .24), FVector2D(1.24, M - .24), FVector2D(1.08, M - .38) }, Side, Bright, Out, false);
    }
}

/** The end of an exhaust pipe that one can look into. Rise: how far the pipe comes down from the floor before it, for a car that has none of its own there. */
inline void AddPipe(FPart& Part, double Y, double Z, double Front, double Tail, double R, double Rise = 0.)
{
    const FVector2D Turned[] = { {Front, R - .1}, {Tail + .5, R}, {Tail + .1, R - .08}, {Tail, R - .22}, {Tail + .12, R - .42} }, Hollow[] = { {Tail + .12, R - .42}, {Tail + 2., R - .5}, {Tail + 9., R - .5}, {Tail + 9., .02} };
    TArray<FVector> Outer, Inner, Before;
    for (int32 I = 0; I <= 20; ++I)
    {
        const double Turn = 2. * UE_DOUBLE_PI * I / 20.;
        for (const FVector2D& Each : Turned) Outer.Add(FVector(Each.X, Y + Each.Y * FMath::Cos(Turn), Z + Each.Y * FMath::Sin(Turn)));
        for (const FVector2D& Each : Hollow) Inner.Add(FVector(Each.X, Y + Each.Y * FMath::Cos(Turn), Z + Each.Y * FMath::Sin(Turn)));
    }
    Part.Sheet(Outer, UE_ARRAY_COUNT(Turned), -1., Bright);
    Part.Sheet(Inner, UE_ARRAY_COUNT(Hollow), -1., Soot);
    if (Rise <= 0.) return;
    const double Long = FMath::Max(16., Rise * 1.1), Thin = R - .45;
    for (int32 I = 0; I <= 10; ++I)
        for (int32 K = 5; K >= 0; --K)
        {
            const double Turn = 2. * UE_DOUBLE_PI * I / 10., T = K / 5., Lean = FMath::Atan2(Rise * 6. * T * (1. - T), Long), Up = Thin * FMath::Sin(Turn);
            Before.Add(FVector(Front - .6 + Long * T - Up * FMath::Sin(Lean), Y + Thin * FMath::Cos(Turn), Z + Rise * T * T * (3. - 2. * T) + Up * FMath::Cos(Lean)));
        }
    Part.Sheet(Before, 6, -1., Iron);
}

/** A low sun cut into bars, on the front wing: the badge of the fast model. Each bar is a small cushion: its upper half mirrors the sky and its lower one the road. A flat one mirrors the wall over the way and nothing else. */
inline void AddBadge(FPart& Part, double Side)
{
    static const double Bars[][2] = { { 0., .8 }, { 1.35, 2.3 }, { 2.85, 4.3 } }, Radius = 4.38;
    static const double Up[] = { 1.07, 1., .76, .42, 0., -.42, -.76, -1., -1.07 }, Over[] = { -1.02, -1., -.5, .5, 1., 1.02 };      // the first and the last of them lie in the skin
    for (const auto& Bar : Bars)
    {
        const double Half = (Bar[1] - Bar[0]) * .5;
        TArray<FVector> Points;
        for (const double V : Up)
            for (const double U : Over)
            {
                const bool bFoot = FMath::Abs(U) > 1. || FMath::Abs(V) > 1.;
                const double High = Bar[0] + Half * (1. + V), Along = -U * FMath::Sqrt(FMath::Max(0., Radius * Radius - High * High));
                const double Skin = 91.39 - .0225 * Along - .042 * High;       // the wing leans in towards the top and the nose
                Points.Add(FVector(79.6 + Along, Side * (Skin + (bFoot ? -.3 : .12 + .7 * Half * (1. - V * V) + .1 * (1. - U * U))), 65.1 + High));
            }
        Part.Sheet(Points, UE_ARRAY_COUNT(Over), Side, Bright);
    }
}

/** Everything on one piece of a car. Side 0: the body with all that does not open; -1 the left front door, 1 the right one. */
inline void Fill(const FBody& Body, int32 Side, FPart& Part, bool bRubStrip = true)
{
    for (const double Each : { -1., 1. })
    {
        if (Side != 0 && Each != double(Side)) continue;
        for (const FGrip& Grip : Grips) if (Grip.Car == Body.Car && Grip.bDoor == (Side != 0)) AddGrip(Part, Grip, Each);
        if (bRubStrip) for (const FStrip& Strip : Strips) if (Strip.Car == Body.Car) AddStrip(Part, Strip, Each, Side != 0);
        if (Side != 0) continue;
        for (const FArch& Arch : Arches) if (Arch.Car == Body.Car) AddArch(Part, Arch, Arch.Rear ? Body.Rear : Body.Front, Each);
        if (Body.Car == Muscle)
        {
            AddBadge(Part, Each);
            for (const double Out : { 47., 54.4 }) AddPipe(Part, Each * Out, 32.2, -221., -237.4, 3.2, 10.);      // close under the edge of the bumper
        }
        // A bright end over the pipe that the small ones have; the high ones have none, theirs comes down behind the wheel.
        static const struct { int32 Car; double Y, Z, Front, Tail, R, Rise; } Pipes[] = { { Sedan, -28.5, 35.6, -205.5, -215.6, 3.45, 0. }, { Hatchback, -28.5, 28.7, -185.4, -194.7, 3.45, 0. }, { Pickup, -47., 45.4, -259., -274., 3.6, 26. }, { SUV, -47., 45.4, -237., -252., 3.6, 26. } };
        if (Each < 0.) for (const auto& Pipe : Pipes) if (Pipe.Car == Body.Car) AddPipe(Part, Pipe.Y, Pipe.Z, Pipe.Front, Pipe.Tail, Pipe.R, Pipe.Rise);
    }
}
}
