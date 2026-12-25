#include "PalmCourtPlan.h"

#include "Async/ParallelFor.h"

namespace PalmCourtPlan
{
namespace
{
constexpr double Tile = 400., Room = 30.;           // what the picture shows; how much more than their way people need
constexpr int32 Together = 3;                       // so many beds are one shape
constexpr double FloorUp = .45, SquareUp = .85, LineUp = 1.2, CardUp = 2.6;
constexpr double PostHigh = 285., PostsApart = 1350.;      // of a lamp, up to its globe; and how far it stands at least from the next one

struct FLine { double At = 0., From = 0., To = 0., Half = 0.; };        // a way along one of the axes

/** Flat on the ground, with the picture of the slabs. Fine: how many times smaller they are there. */
void Flat(FPalmModel& Into, const FVector& Middle, const FBox2D& Is, double Up, double Fine, int32 Slot, double Aside = 0.)
{
    const double R0 = Middle.Y - Is.Max.Y, R1 = Middle.Y - Is.Min.Y, O0 = Is.Min.X - Middle.X, O1 = Is.Max.X - Middle.X, By = Fine / Tile;
    Into.Quad(FVector(R0, Up, O0), FVector(R1, Up, O0), FVector(R1, Up, O1), FVector(R0, Up, O1), FVector2f(float(R0 * By + Aside), float(O0 * By)), FVector2f(float(R1 * By + Aside), float(O1 * By)), Slot);
}

float Chance(int32 X, int32 Y, uint32 Seed)
{
    uint32 N = uint32(X) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    N = (N ^ (N >> 13)) * 1274126177u;
    return float((N ^ (N >> 16)) & 0xffffu) / 65535.f;
}
/** Soft spots, so many of them each way in the picture, that go on where it begins anew. */
float Spots(float X, float Y, int32 Many, uint32 Seed)
{
    X *= Many; Y *= Many;
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const float Fx = X - Ix, Fy = Y - Iy, Sx = Fx * Fx * (3.f - 2.f * Fx), Sy = Fy * Fy * (3.f - 2.f * Fy);
    const auto At = [Many, Seed](int32 Px, int32 Py) { return Chance((Px % Many + Many) % Many, (Py % Many + Many) % Many, Seed); };
    return FMath::Lerp(FMath::Lerp(At(Ix, Iy), At(Ix + 1, Iy), Sx), FMath::Lerp(At(Ix, Iy + 1), At(Ix + 1, Iy + 1), Sx), Sy);
}
float Clouds(float X, float Y, int32 Many, uint32 Seed) { return Spots(X, Y, Many, Seed) * .5f + Spots(X, Y, Many * 2, Seed + 3u) * .3f + Spots(X, Y, Many * 4, Seed + 5u) * .2f; }

/** The small holes that shells have left in the stone: a round one or a long one, somewhere in every fourth centimetre, or none. Often: from 0 to 1. */
float Holes(float X, float Y, int32 Many, uint32 Seed, float Often)
{
    X *= Many; Y *= Many;
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    float Deep = 0.f;
    for (int32 Oy = -1; Oy <= 1; ++Oy)
        for (int32 Ox = -1; Ox <= 1; ++Ox)
        {
            const int32 Px = (Ix + Ox + Many) % Many, Py = (Iy + Oy + Many) % Many;
            if (Chance(Px, Py, Seed) > Often) continue;
            const float Turn = Chance(Px, Py, Seed + 1u) * UE_PI, Size = FMath::Lerp(.09f, .26f, FMath::Square(Chance(Px, Py, Seed + 2u))), Long = FMath::Lerp(1.f, 2.3f, Chance(Px, Py, Seed + 3u));
            const float Dx = X - (Ix + Ox + Chance(Px, Py, Seed + 4u)), Dy = Y - (Iy + Oy + Chance(Px, Py, Seed + 5u)), C = FMath::Cos(Turn), S = FMath::Sin(Turn);
            const float Off = FMath::Sqrt(FMath::Square((Dx * C + Dy * S) / Long) + FMath::Square(Dy * C - Dx * S)) / Size;
            Deep = FMath::Max(Deep, 1.f - FMath::SmoothStep(.55f, 1.1f, Off));
        }
    return Deep;
}

/** The floor: every step of the net where the asphalt shows, and a step further where something stands on it, so that nowhere a gap is left at the foot of a wall. */
void Slabs(const FCourt& Court, FPalmModel& Into)
{
    TArray<uint8> Open;
    Open.SetNumZeroed(Court.Size.X * Court.Size.Y);
    for (int32 Y = 0; Y + 1 < Court.Size.Y; ++Y)
        for (int32 X = 0; X + 1 < Court.Size.X; ++X)
        {
            int32 Shows = 0, Ends = 0;
            for (const FIntPoint D : {FIntPoint(0, 0), FIntPoint(1, 0), FIntPoint(0, 1), FIntPoint(1, 1)})
            {
                const uint8 Is = Court.Ground[(Y + D.Y) * Court.Size.X + X + D.X];
                Shows += Is == Bare || Is == Roofed ? 1 : 0;
                Ends += Is == Below || Is == Unasked ? 1 : 0;
            }
            Open[Y * Court.Size.X + X] = Shows > 0 && Ends == 0 ? 1 : 0;
        }
    // As few sheets as there can be: along the row, and down while the rows below are as wide.
    constexpr int32 Most = 24;
    for (int32 Y = 0; Y < Court.Size.Y; ++Y)
        for (int32 X = 0; X < Court.Size.X; ++X)
        {
            if (!Open[Y * Court.Size.X + X]) continue;
            int32 Wide = 1, High = 1;
            while (Wide < Most && X + Wide < Court.Size.X && Open[Y * Court.Size.X + X + Wide]) ++Wide;
            for (; High < Most && Y + High < Court.Size.Y; ++High)
            {
                bool bAll = true;
                for (int32 K = 0; K < Wide && bAll; ++K) bAll = Open[(Y + High) * Court.Size.X + X + K] != 0;
                if (!bAll) break;
            }
            for (int32 V = 0; V < High; ++V) for (int32 U = 0; U < Wide; ++U) Open[(Y + V) * Court.Size.X + X + U] = 0;
            const FVector2D From((Court.Low.X + X) * Step, (Court.Low.Y + Y) * Step);
            Flat(Into, Court.Middle, FBox2D(From, From + FVector2D(Wide, High) * Step), FloorUp, 1., FPalmModel::Solid);
        }
}

/** A lamp on a post of cast iron, with a globe of milky glass. */
void Post(FPalmModel& Into, const FVector& Foot)
{
    constexpr float Top = float(PostHigh);
    Into.Lathe(Foot, {{17.f, 0.f}, {17.f, 5.f}, {12.5f, 8.f}, {10.5f, 24.f}, {6.6f, 30.f}, {5.2f, 58.f}, {3.9f, Top - 24.f}, {6.2f, Top - 20.f}, {3.9f, Top - 14.f}, {8.5f, Top - 3.f}, {9.5f, Top}}, 8, EPalmInk::Forest, .9f);
    // What shines wears the picture of the boards, which knows no inks.
    const int32 From = Into.Faces.Num();
    Into.Blob(Foot + FVector(0., PostHigh + 15., 0.), FVector(17., 17., 17.), 10, 6, EPalmInk::Warm, 1.f, 0.f, FPalmModel::Lamp);
    for (int32 I = From; I < Into.Faces.Num(); ++I) for (FVector2f& Uv : Into.Faces[I].Uv) Uv = PalmFrontArt::Glow(PalmFrontArt::EGlow::Warm);
    Into.Lathe(Foot + FVector(0., PostHigh + 29.5, 0.), {{7.f, 0.f}, {4.f, 3.f}, {1.3f, 5.f}, {.3f, 11.f}}, 6, EPalmInk::Forest, .9f);
}

/** A line of glazed tiles round a square. */
void Rim(const FCourt& Court, FPalmModel& Into, const FBox2D& Is, EPalmSkin Skin)
{
    constexpr double Wide = 9.;
    const FIntRect Cell = PalmFrontArt::Cell(Skin);
    const auto Uv = [&Cell](double U, double V) { return FVector2f(float((Cell.Min.X + U * Cell.Width()) / PalmFrontArt::Side), float((Cell.Min.Y + V * Cell.Height()) / PalmFrontArt::Side)); };
    const double R0 = Court.Middle.Y - Is.Max.Y, R1 = Court.Middle.Y - Is.Min.Y, O0 = Is.Min.X - Court.Middle.X, O1 = Is.Max.X - Court.Middle.X;
    for (const double O : {O0, O1 - Wide})
        for (double R = R0; R < R1 - .05; R += 100.)
        {
            const double Next = FMath::Min(R + 100., R1);
            Into.Quad(FVector(R, LineUp, O), FVector(Next, LineUp, O), FVector(Next, LineUp, O + Wide), FVector(R, LineUp, O + Wide), Uv(0., 0.), Uv((Next - R) / 100., Wide / 100.), FPalmModel::Solid);
        }
    for (const double R : {R0, R1 - Wide})
        for (double O = O0 + Wide; O < O1 - Wide - .05; O += 100.)
        {
            const double Next = FMath::Min(O + 100., O1 - Wide);
            Into.Quad(FVector(R, LineUp, O), FVector(R + Wide, LineUp, O), FVector(R + Wide, LineUp, Next), FVector(R, LineUp, Next), Uv(0., 0.), Uv(Wide / 100., (Next - O) / 100.), FPalmModel::Solid);
        }
}
}

void Lay(const FCourt& Court, FLaid& Into)
{
    Slabs(Court, Into.Floor);
    TArray<FLine> Ups, Across;          // Ups go along Y
    for (const FWay& Each : Court.Ways)
    {
        const FVector2D Goes = Each.To - Each.From;
        if (FMath::Abs(Goes.X) < 1.) Ups.Add({Each.From.X, FMath::Min(Each.From.Y, Each.To.Y), FMath::Max(Each.From.Y, Each.To.Y), Each.Half});
        else if (FMath::Abs(Goes.Y) < 1.) Across.Add({Each.From.Y, FMath::Min(Each.From.X, Each.To.X), FMath::Max(Each.From.X, Each.To.X), Each.Half});
    }
    const auto ByPlace = [](const FLine& A, const FLine& B) { return A.At < B.At; };
    Ups.Sort(ByPlace);
    Across.Sort(ByPlace);

    // Between two ways next to each other, and two that cross them, lies a square.
    struct FSquare { FBox2D Is; int32 Row = 0; double Wide = 0.; bool bSky = true; };
    TArray<FSquare> Squares;
    const auto Meet = [](const FLine& Up, const FLine& Over) { return Over.From <= Up.At + 1. && Over.To >= Up.At - 1. && Up.From <= Over.At + 1. && Up.To >= Over.At - 1.; };
    for (const FLine& Left : Ups)
        for (int32 C = 0; C < Across.Num(); ++C)
        {
            const FLine& Top = Across[C];
            if (!Meet(Left, Top)) continue;
            const FLine* const Right = Ups.FindByPredicate([&](const FLine& Each) { return Each.At > Left.At + 60. && Meet(Each, Top); });
            const FLine* const Low = Across.FindByPredicate([&](const FLine& Each) { return Each.At > Top.At + 60. && Meet(Left, Each); });
            if (!Right || !Low) continue;
            const FBox2D Is(FVector2D(Left.At + Left.Half + Room, Top.At + Top.Half + Room), FVector2D(Right->At - Right->Half - Room, Low->At - Low->Half - Room));
            const FVector2D Size = Is.Max - Is.Min;
            if (Size.X < 150. || Size.Y < 150. || Size.X > 900. || Size.Y > 900.) continue;
            // Nothing may stand there, and no other way go through.
            bool bBare = true, bSky = true;
            for (int32 Y = FMath::FloorToInt32((Is.Min.Y - 10.) / Step); bBare && Y <= FMath::CeilToInt32((Is.Max.Y + 10.) / Step); ++Y)
                for (int32 X = FMath::FloorToInt32((Is.Min.X - 10.) / Step); bBare && X <= FMath::CeilToInt32((Is.Max.X + 10.) / Step); ++X)
                {
                    const uint8 Ground = Court.At(X, Y);
                    bBare = Ground == Bare || Ground == Roofed;
                    bSky &= Ground == Bare;
                }
            for (const FWay& Way : Court.Ways)
                for (int32 K = 0; bBare && K <= 40; ++K) bBare = !Is.ExpandBy(Way.Half + Room - 4.).IsInside(FMath::Lerp(Way.From, Way.To, K / 40.));
            if (bBare) Squares.Add({Is, C, Right->At - Left.At, bSky});
        }
    // Rows are counted along the court; ways that hardly lie apart are one.
    TArray<int32> RowOf;
    for (int32 C = 0; C < Across.Num(); ++C) RowOf.Add(C == 0 ? 0 : RowOf.Last() + (Across[C].At - Across[C - 1].At > 150. ? 1 : 0));

    // The widest gap between two ways is its axis: long beds lie there. Left and right of it, square by square, palms in round ones and shrubs, and enough of it stays empty.
    double Widest = 0., Axis = 0.;
    for (const FSquare& Each : Squares) if (Each.Wide > Widest + 1.) { Widest = Each.Wide; Axis = Each.Is.GetCenter().X; }
    struct FFree { FVector2D At; int32 Off = 0; };
    TArray<FFree> Free;
    for (const FSquare& Each : Squares)
    {
        const FVector2D Mid = Each.Is.GetCenter(), Size = Each.Is.Max - Each.Is.Min;
        const int32 Row = RowOf[Each.Row], Off = FMath::FloorToInt32(FMath::Abs(Mid.X - Axis) / 425. + .06);
        const bool bStreet = Mid.X < Axis;
        Flat(Into.Floor, Court.Middle, Each.Is, SquareUp, 2., FPalmModel::Cut);
        Rim(Court, Into.Rims, Each.Is, Off % 2 ? EPalmSkin::TealTile : EPalmSkin::CoralTile);
        ++Into.Squares;

        PalmFrontShapes::FBed Bed;
        Bed.Wide = Size.Y - 24.;                // it is looked at from the street: along Y is to the right
        Bed.Deep = Size.X - 24.;
        Bed.Look = Off / 2;
        Bed.Seed = HashCombine(uint32(FMath::RoundToInt32(Mid.X) + 90000), uint32(FMath::RoundToInt32(Mid.Y) + 90000));
        bool bBed = false;
        if (Off == 0) { bBed = Row % 2 == 0; Bed.Palms = Row % 4 == 0 ? 2 : 0; }
        else if (Off % 4 == 2)
        {
            bBed = bStreet || Row % 2 == 1;
            Bed.bRound = Row % 2 == 1;
            Bed.Palms = Row % 2 == 1 && (bStreet || Row % 4 == 1) ? 1 : 0;
        }
        else if (Off % 4 == 0) bBed = Row % 2 == 0;
        if (!bBed)
        {
            if (Each.bSky && Off % 2 == 0) Free.Add({Mid, Off});
            continue;
        }
        if (!Each.bSky) Bed.Palms = 0;
        if (Bed.bRound) Bed.Wide = Bed.Deep = FMath::Min(Bed.Wide, Bed.Deep);
        PalmFrontShapes::FMade Made;
        TArray<PalmFrontShapes::FGreen> Greens;
        // The long side lies along whichever way there is more room; what is long is made lying to the right.
        const bool bTurned = Bed.Deep > Bed.Wide + 1.;
        if (bTurned) Swap(Bed.Wide, Bed.Deep);
        PalmFrontShapes::Bed(Bed, Made, Greens);
        const FTransform To(FRotator(0., bTurned ? 90. : 0., 0.), FVector(Mid.X, Mid.Y, 0.) - Court.Middle);
        for (FPalmFace& Face : Made.Far.Faces) for (FVector3f& P : Face.P) P = FVector3f(To.TransformPosition(FVector(P)));
        if (Into.Beds++ % Together == 0) Into.Parts.AddDefaulted();
        Into.Parts.Last().Model.Faces.Append(Made.Far.Faces);
        for (const FBox& Body : Made.Bodies) Into.Parts.Last().Bodies.Add(Body.TransformBy(To));
        for (PalmFrontShapes::FGreen Green : Greens)
        {
            Green.At = To.TransformPosition(FVector(Green.At.Z, -Green.At.X, Green.At.Y)) + Court.Middle;
            Into.Greens.Add(Green);
        }
        const FVector2D Glow = FVector2D(bTurned ? Bed.Wide : Bed.Deep, bTurned ? Bed.Deep : Bed.Wide) * .5 + FVector2D(130., 130.);
        const double R = Court.Middle.Y - Mid.Y, O = Mid.X - Court.Middle.X;
        Into.Cards.Quad(FVector(R - Glow.Y, CardUp, O - Glow.X), FVector(R + Glow.Y, CardUp, O - Glow.X), FVector(R + Glow.Y, CardUp, O + Glow.X), FVector(R - Glow.Y, CardUp, O + Glow.X), FVector2f(0.f, 0.f), FVector2f(1.f, 1.f), FPalmModel::Solid);
    }

    // Lamps in squares that stayed empty, along the axis first, and so far apart that between them it gets dark.
    Free.StableSort([](const FFree& A, const FFree& B) { return A.Off < B.Off; });
    for (const FFree& Each : Free)
    {
        if (Into.Lamps.ContainsByPredicate([&Each](const FVector& Other) { return FVector2D::DistSquared(FVector2D(Other), Each.At) < PostsApart * PostsApart; })) continue;
        if (Into.Lamps.Num() % (Together * 2) == 0) Into.Parts.AddDefaulted();
        constexpr double Pool = 310., Thick = 11.;
        const double R = Court.Middle.Y - Each.At.Y, O = Each.At.X - Court.Middle.X;
        Post(Into.Parts.Last().Model, FVector(R, 0., O));
        Into.Parts.Last().Bodies.Emplace(FVector(O - Thick, -R - Thick, 0.), FVector(O + Thick, -R + Thick, PostHigh));
        Into.Cards.Quad(FVector(R - Pool, CardUp, O - Pool), FVector(R + Pool, CardUp, O - Pool), FVector(R + Pool, CardUp, O + Pool), FVector(R - Pool, CardUp, O + Pool), FVector2f(0.f, 0.f), FVector2f(1.f, 1.f), FPalmModel::Solid);
        Into.Lamps.Emplace(Each.At, PostHigh + 15.);
    }
}

void Pave(FPalmPicture& Colour, FPalmPicture& Bumps, FPalmPicture& Shine)
{
    constexpr float Cm = float(Tile) / Side;
    constexpr int32 Band = 32;
    Colour.Start(Side, Side);
    Bumps.Start(Side, Side, FColor(128, 128, 255, 255));
    Shine.Start(Side, Side);
    TArray<float> Up;
    TArray<FVector2f> Lean;         // of the slab: none lies quite level, and in a low sun one sees that
    Up.SetNumUninitialized(Side * Side);
    Lean.SetNumUninitialized(Side * Side);
    ParallelFor(Side / Band, [&](int32 Job)
    {
        const FLinearColor Cream = PalmRgb(0xD6C9AE), Rosy = PalmRgb(0xCDAE96), Grey = PalmRgb(0xC2C0B6), Dirt = PalmRgb(0x6E6252);
        for (int32 Y = Job * Band; Y < (Job + 1) * Band; ++Y)
            for (int32 X = 0; X < Side; ++X)
            {
                const float U = (X + .5f) / Side, V = (Y + .5f) / Side, Px = U * float(Tile), Py = V * float(Tile);
                const int32 Row = FMath::FloorToInt32(Py / 50.f), Col = FMath::FloorToInt32((Px + (Row & 1) * 50.f) / 100.f) % 4, At = Y * Side + X;
                const float Lx = FMath::Fmod(Px + (Row & 1) * 50.f, 100.f), Ly = Py - Row * 50.f, Edge = FMath::Min(FMath::Min(Lx, 100.f - Lx), FMath::Min(Ly, 50.f - Ly));
                const float Luck = Chance(Col, Row, 11u), Tone = Chance(Col, Row, 12u), Cloud = Clouds(U, V, 5, 21u), Fine = Clouds(U, V, 46, 22u), Grit = Spots(U, V, 420, 23u);
                // Shell stone is full of small holes, in some places more than in others.
                const float Pits = Holes(U, V, 104, 24u, .06f + .50f * FMath::SmoothStep(.40f, .68f, Clouds(U, V, 11, 31u + uint32(Col + Row * 4) % 5u)));
                const float Slab = FMath::SmoothStep(.25f, .75f, Edge), Near = FMath::Exp(-Edge / 2.6f), Worn = FMath::SmoothStep(.40f, .70f, Clouds(U, V, 7, 26u));
                FLinearColor Ink = FMath::Lerp(Cream, Luck < .5f ? Rosy : Grey, FMath::Abs(Luck - .5f) * 1.1f) * ((.86f + .15f * Tone) * (.90f + .16f * Cloud) * (.94f + .10f * Fine) * (.97f + .06f * Grit) * (1.f - .30f * Pits));
                Ink = FMath::Lerp(Ink, Dirt, FMath::Clamp(.34f * Near * (.5f + Cloud) + .22f * FMath::SmoothStep(.62f, .80f, Clouds(U, V, 9, 27u)), 0.f, 1.f));
                Ink = FMath::Lerp(Dirt * .62f, Ink, Slab);
                Ink.A = 1.f;
                Colour.Px[At] = Ink.GetClamped().QuantizeRound();
                Shine.Px[At] = FLinearColor(0.f, FMath::Lerp(.5f, 1.f - .35f * Pits, Slab), 0.f, FMath::Lerp(.06f, .30f + .16f * Worn + .05f * Tone - .20f * Pits - .10f * Near, Slab)).GetClamped().QuantizeRound();
                Up[At] = FMath::Lerp(-.34f, 0.f, Slab) - .10f * Pits + .02f * Fine;
                Lean[At] = FVector2f(Chance(Col, Row, 13u) - .5f, Chance(Col, Row, 14u) - .5f) * (.018f * Slab);
            }
    }, EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced);
    ParallelFor(Side / Band, [&](int32 Job)
    {
        const auto High = [&Up](int32 X, int32 Y) { return Up[((Y + Side) % Side) * Side + (X + Side) % Side]; };
        for (int32 Y = Job * Band; Y < (Job + 1) * Band; ++Y)
            for (int32 X = 0; X < Side; ++X)
            {
                const FVector2f& Off = Lean[Y * Side + X];
                const float Nx = (High(X - 1, Y) - High(X + 1, Y)) / (2.f * Cm) + Off.X, Ny = (High(X, Y - 1) - High(X, Y + 1)) / (2.f * Cm) + Off.Y, Long = FMath::InvSqrt(Nx * Nx + Ny * Ny + 1.f);
                Bumps.Px[Y * Side + X] = FColor(uint8(128.f + 127.f * Nx * Long), uint8(128.f + 127.f * Ny * Long), uint8(128.f + 127.f * Long), 255);
            }
    }, EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced);
}
}
