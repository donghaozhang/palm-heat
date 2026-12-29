#include "PalmWallArt.h"
#include "PalmPicture.h"

#include "Math/RandomStream.h"

namespace PalmWallArt
{
namespace
{
typedef FVector2f V;

constexpr int32 Bills = 24, Flyers = 8, Pieces = 6, Figures = 4, Tags = 8, Drips = 6, Patches = 4, Ghosts = 4, Feet = 3, Rags = 4, Coats = 8, Cracks = 4, Buffs = 4, Dusts = 2, Litters = 8;
constexpr int32 Slices = 4;        // a coat is so large that four threads take a part of it each

const TCHAR* const Said[] = {
    TEXT("THE TIDE KINGS"), TEXT("LIVE ON THE PIER"), TEXT("SAT JULY 19  8 PM"), TEXT("NEON COAST RADIO"),
    TEXT("FIGHT NIGHT"), TEXT("KID CORAL"), TEXT("VS"), TEXT("IRON MANGO"), TEXT("12 ROUNDS"), TEXT("BEACH ARENA  FRI 9 PM"),
    TEXT("PELICAN"), TEXT("MOTEL"), TEXT("ROOMS"), TEXT("$18"), TEXT("COLOR TV  POOL  ICE"),
    TEXT("LUCKY LOU"), TEXT("USED CARS"), TEXT("NO CASH?"), TEXT("NO PROBLEM!"), TEXT("OPEN SUNDAYS"),
    TEXT("KING CRAB"), TEXT("ALL YOU CAN EAT"), TEXT("$7.95"),
    TEXT("CLUB"), TEXT("MIRAGE"), TEXT("LADIES FREE TIL 10"), TEXT("DRESS SHARP"),
    TEXT("DELMAR"), TEXT("FOR MAYOR"), TEXT("CLEAN BEACHES"), TEXT("CLEAN HANDS"),
    TEXT("GRAND CIRCUS"), TEXT("ZANZARA"), TEXT("3 RINGS  40 CLOWNS  1 ELEPHANT"),
    TEXT("BAY 200"), TEXT("SPEEDBOAT RACE"), TEXT("SUNDAY NOON"),
    TEXT("CROC NIGHT"), TEXT("IT CAME UP THE DRAIN"), TEXT("DRIVE-IN ALL WEEK"),
    TEXT("MIDNIGHT"), TEXT("CAUSEWAY"), TEXT("HE HAS UNTIL DAWN"),
    TEXT("ROLLER"), TEXT("DISCO"), TEXT("SKATE TIL 2 AM"),
    TEXT("SURF CLASSIC"), TEXT("FIRST HEAT 7 AM"),
    TEXT("SOLAZO"), TEXT("TANNING OIL"), TEXT("GOLD IN A BOTTLE"),
    TEXT("MANGO"), TEXT("FIZZ"), TEXT("ICE COLD"),
    TEXT("SALSA"), TEXT("ON THE SAND"), TEXT("3 NIGHTS  12 BANDS"),
    TEXT("ISLA AIR"), TEXT("3 ISLANDS"), TEXT("1 TICKET"),
    TEXT("MASKED"), TEXT("MAYHEM"), TEXT("EL PULPO VS DR SUNBURN"),
    TEXT("MADAME ZOLA"), TEXT("SEES ALL"), TEXT("PALMS  CARDS  LOST KEYS"),
    TEXT("SUNSET GYM"), TEXT("FIRST WEEK FREE"),
    TEXT("GLASS"), TEXT("PALMS"), TEXT("LIVE AT THE LAGOON"),
    TEXT("DOG TRACK"), TEXT("RACES NIGHTLY 8 PM"), TEXT("4"),
    TEXT("HAVE YOU SEEN"), TEXT("THIS CAR?"), TEXT("REWARD"), TEXT("CALL 555-0142"),
    TEXT("HAPPY HOUR"), TEXT("2 FOR 1"), TEXT("THE LEAKY BOAT"),
    TEXT("LOST DOG"), TEXT("ANSWERS TO BISCUIT"), TEXT("LOST PARROT"), TEXT("SWEARS A LOT"), TEXT("ROOM TO RENT"), TEXT("NO DRUMMERS"),
    TEXT("GUITAR LESSONS"), TEXT("YARD SALE"), TEXT("SATURDAY"), TEXT("SAVE THE PIER"), TEXT("DRUMMER WANTED"), TEXT("MOVING?"), TEXT("555-0142")};

// ---- where everything is

constexpr int32 Spare = 16;     // the mud goes on for so much beyond either end of its strip, or what lies beside it on the sheet would show in the joint

FIntRect Grid(int32 X, int32 Y, int32 Wide, int32 High, int32 Across, int32 Index)
{
    const int32 X0 = X + Index % Across * Wide, Y0 = Y + Index / Across * High;
    return FIntRect(X0, Y0, X0 + Wide, Y0 + High);
}
FIntRect Whole(EPalmWall Kind, int32 I)
{
    switch (Kind)
    {
    case EPalmWall::Bill: return Grid(0, 0, 512, 704, 8, I);
    case EPalmWall::Flyer: return Grid(0, 2112, 256, 352, 8, I);
    case EPalmWall::Piece: return I >= Pieces ? Grid(3072, 1408, 1024, 352, 1, I - Pieces) : I < 2 ? Grid(2048, 2112, 1024, 352, 2, I) : Grid(0, 2464, 1024, 352, 2, I - 2);
    case EPalmWall::Figure: return I >= Figures ? Grid(1024, 1408, 512, 704, 4, I - Figures) : Grid(2048, 2464, 512, 704, 4, I);
    case EPalmWall::Tag: return Grid(0, 3168, 512, 192, 8, I);
    case EPalmWall::Drip: return Grid(0, 3360, 256, 736, 6, I);
    case EPalmWall::Patch: return Grid(1536, 3360, 512, 368, 2, I);
    case EPalmWall::Ghost: return Grid(2560, 3360, 256, 368, 2, I);
    case EPalmWall::Foot: return Grid(3072, 3360, 1024, 136, 1, I);
    case EPalmWall::Rag: return Grid(3072, 3768, 1024, 44, 1, I);
    case EPalmWall::Coat:
        {
            // Two that are much the same lie side by side: far down a wall the one shows through at the end of the other.
            static const uint8 Places[] = {0, 2, 4, 6, 1, 3, 7, 5};
            return Grid(0, 4096, 2048, 704, 2, Places[I & 7]);
        }
    case EPalmWall::Crack: return Grid(0, 6912, 1024, 320, 4, I);
    case EPalmWall::Buff: return Grid(0, 7232, 1024, 320, 4, I);
    case EPalmWall::Dust: return Grid(0, 7552, 2048, 256, 2, I);
    case EPalmWall::Litter: return Grid(0, 7808, 512, 384, 8, I);
    case EPalmWall::Bleach: return FIntRect(3072, 3944, 3328, 4096);
    case EPalmWall::Grime: return FIntRect(3328, 3944, 3584, 4096);
    case EPalmWall::Blank: return FIntRect(3584, 3944, 3712, 4096);
    case EPalmWall::Shade: return FIntRect(3712, 3944, 3840, 4096);
    default: return FIntRect(3840, 3944, 4096, 4096);
    }
}

// ---- how a bill is drawn: from 0 to 1 across and down

struct FBill
{
    FPalmPicture& On;
    const FIntRect Cell;
    FPalmBrush B;
    const FPalmLetters& L;
    const float A;      // how wide it is for its height

    FBill(FPalmPicture& InOn, const FIntRect& InCell, const FPalmLetters& InL) : On(InOn), Cell(InCell), B(InOn, InCell), L(InL), A(float(InCell.Width()) / InCell.Height()) { B.Crisp = 1.2f; }

    void Say(const TCHAR* Text, float X0, float Y0, float X1, float Y1, uint32 Ink, bool bStretch = true, float Turn = 0.f) { B.Word(L, Text, X0, Y0, X1, Y1, PalmRgb(Ink), bStretch, Turn); }
    /** With a hard shadow, down and to the right. */
    void Loud(const TCHAR* Text, float X0, float Y0, float X1, float Y1, uint32 Ink, uint32 Under, float Off = .008f, bool bStretch = true, float Turn = 0.f)
    {
        for (int32 K = 3; K > 0; --K) { const float D = Off * K / 3.f; B.Word(L, Text, X0 + D / A, Y0 + D, X1 + D / A, Y1 + D, PalmRgb(Under), bStretch, Turn); }
        Say(Text, X0, Y0, X1, Y1, Ink, bStretch, Turn);
    }
    void Ground(uint32 Top, uint32 Low) { B.Fill(PalmRgb(Top), PalmRgb(Low)); }
    void Band(float Y0, float Y1, uint32 Ink) { B.Box(-.01f, Y0, 1.01f, Y1, PalmRgb(Ink)); }

    /** A disc that goes from one colour into another and is cut into bars towards its foot. */
    void Sun(float X, float Y, float R, uint32 Top, uint32 Low, int32 Bars = 6)
    {
        const float W = B.Across(), H = B.Down(), Cx = X * W, Cy = Y * H, Rp = R * H;
        const FLinearColor T = PalmRgb(Top), D = PalmRgb(Low);
        B.Put(Cx - Rp, Cy - Rp, Cx + Rp, Cy + Rp, 1.f, [=](float Px, float Py) { return FMath::Sqrt((Px - Cx) * (Px - Cx) + (Py - Cy) * (Py - Cy)) - Rp; }, [=](float, float Py)
            {
                const float K = (Py - Cy + Rp) / (2.f * Rp), S = (K - .42f) / .58f;
                FLinearColor C = FMath::Lerp(T, D, FMath::Clamp(K, 0.f, 1.f));
                if (Bars > 0 && S > 0.f && FMath::Frac(S * Bars) < .16f + .4f * S) C.A = 0.f;
                return C;
            });
    }
    /** Beams from a point over the whole sheet. */
    void Rays(float X, float Y, int32 Many, uint32 Ink, float Alpha, float Turn = 0.f)
    {
        const float W = B.Across(), H = B.Down(), Cx = X * W, Cy = Y * H;
        const FLinearColor C = PalmRgb(Ink, Alpha);
        B.Put(0.f, 0.f, W, H, 1.f, [=](float Px, float Py)
            {
                const float Dx = Px - Cx, Dy = Py - Cy, R = FMath::Sqrt(Dx * Dx + Dy * Dy), T = FMath::Frac((FMath::Atan2(Dy, Dx) + Turn) / UE_TWO_PI * Many);
                return (FMath::Abs(T - .5f) - .25f) * R * UE_TWO_PI / Many;
            }, [=](float, float) { return C; });
    }
    void Burst(float X, float Y, float R0, float R1, int32 Many, uint32 Ink, float Turn = 0.f)
    {
        TArray<V> P;
        for (int32 I = 0; I < Many * 2; ++I) { const float T = Turn + UE_TWO_PI * I / (Many * 2), R = I & 1 ? R0 : R1; P.Add(V(FMath::Cos(T) * R, FMath::Sin(T) * R)); }
        B.Shape(P, X, Y, 1.f, PalmRgb(Ink), false);
    }
    void Star(float X, float Y, float R, uint32 Ink) { Burst(X, Y, R * .42f, R, 5, Ink, -UE_PI * .5f); }
    /** Printed dots that grow downwards. */
    void Dots(float X0, float Y0, float X1, float Y1, float Step, float R0, float R1, uint32 Ink, float Alpha = 1.f)
    {
        const float W = B.Across(), H = B.Down(), S = Step * H, C = .7071f;
        const FLinearColor Is = PalmRgb(Ink, Alpha);
        B.Put(X0 * W, Y0 * H, X1 * W, Y1 * H, 1.f, [=](float Px, float Py)
            {
                if (Px < X0 * W || Px > X1 * W || Py < Y0 * H || Py > Y1 * H) return 9.f;
                const float U = (Px + Py) * C / S, T = (Px - Py) * C / S, Du = (FMath::Frac(U) - .5f) * S, Dt = (FMath::Frac(T) - .5f) * S;
                return FMath::Sqrt(Du * Du + Dt * Dt) - FMath::Lerp(R0, R1, (Py / H - Y0) / (Y1 - Y0)) * S;
            }, [=](float, float) { return Is; });
    }
    /** A palm seen against the light; Y is its foot. */
    void Palm(float X, float Y, float Size, uint32 Ink, float Lean = .1f)
    {
        const FLinearColor C = PalmRgb(Ink);
        const V Top(Lean, -.72f);
        for (int32 K = 0; K < 6; ++K)
        {
            const float T0 = K / 6.f, T1 = (K + 1.2f) / 6.f;
            const V Bit[] = {V(Lean * T0 * T0, -.72f * T0), V(Lean * T1 * T1, -.72f * T1)};
            B.Path(Bit, X, Y, Size, Size * (.052f - .022f * T0), C, false);
        }
        static const V Leaf[] = {V(0.f, 0.f), V(.13f, -.085f), V(.27f, -.075f), V(.4f, .06f), V(.3f, .0f), V(.2f, -.015f), V(.1f, -.01f)};
        static const float Ways[] = {-.1f, .75f, -.95f, -1.75f, 3.35f, 2.55f, 4.0f, 1.35f};
        for (const float Way : Ways)
        {
            // Half of them hang to the left: turned, and the other way up.
            const bool bLeft = FMath::Cos(Way) < 0.f;
            TArray<V> P;
            for (const V& Q : Leaf)
            {
                const float Droop = Q.X * Q.X * (.5f + .5f * FMath::Abs(FMath::Cos(Way)));
                const V R(bLeft ? -Q.X : Q.X, Q.Y);
                const float T = bLeft ? Way - UE_PI : Way, Co = FMath::Cos(T), Si = FMath::Sin(T);
                P.Add(V(R.X * Co - R.Y * Si + Top.X, R.X * Si + R.Y * Co + Top.Y + Droop));
            }
            B.Shape(P, X, Y, Size, C, true);
        }
    }
    /** From the side, its nose to the left; one unit long. */
    void Car(float X, float Y, float Size, uint32 Body, uint32 Glass, uint32 Dark, uint32 Rim)
    {
        static const V Hull[] = {V(-.5f, .03f), V(-.495f, -.03f), V(-.43f, -.062f), V(-.2f, -.085f), V(-.05f, -.175f), V(.17f, -.18f), V(.31f, -.1f), V(.47f, -.092f), V(.5f, -.05f), V(.49f, .035f), V(.4f, .055f), V(-.42f, .055f)};
        static const V Pane[] = {V(-.155f, -.088f), V(-.04f, -.158f), V(.06f, -.162f), V(.06f, -.09f)};
        static const V Rear[] = {V(.08f, -.09f), V(.08f, -.162f), V(.165f, -.164f), V(.255f, -.098f)};
        B.Shape(Hull, X, Y, Size, PalmRgb(Body), false);
        B.Shape(Pane, X, Y, Size, PalmRgb(Glass), false);
        B.Shape(Rear, X, Y, Size, PalmRgb(Glass), false);
        const V Side[] = {V(-.48f, -.012f), V(.48f, -.012f)};
        B.Path(Side, X, Y, Size, Size * .008f, PalmRgb(Dark), false);
        for (const float At : {-.3f, .3f})
        {
            B.Disc(X + At * Size / A, Y + .05f * Size, .078f * Size, .078f * Size, PalmRgb(Dark));
            B.Disc(X + At * Size / A, Y + .05f * Size, .046f * Size, .046f * Size, PalmRgb(Rim));
            B.Disc(X + At * Size / A, Y + .05f * Size, .016f * Size, .016f * Size, PalmRgb(Dark));
        }
    }
    /** Cuts a piece out of the sheet. */
    void Cut(float X0, float Y0, float X1, float Y1)
    {
        for (int32 Y = FMath::FloorToInt32(Y0 * Cell.Height()); Y < FMath::Min(Cell.Height(), FMath::CeilToInt32(Y1 * Cell.Height())); ++Y)
            for (int32 X = FMath::FloorToInt32(X0 * Cell.Width()); X < FMath::Min(Cell.Width(), FMath::CeilToInt32(X1 * Cell.Width())); ++X) On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X].A = 0;
    }
    void Wave(float Y, float High, float Long, float At, uint32 Ink)
    {
        const float W = B.Across(), H = B.Down();
        const FLinearColor C = PalmRgb(Ink);
        B.Put(0.f, (Y - High) * H, W, H, 1.f, [=](float Px, float Py) { return ((Y - High * (.5f + .5f * FMath::Sin((Px / H / Long + At) * UE_TWO_PI))) * H - Py); }, [=](float, float) { return C; });
    }
};

#include "PalmWallArt.inl"
}

namespace
{
constexpr uint32 BillSeed = 100u, FlyerSeed = 200u;

EPalmWall PartOf(int32 Part, int32& I, int32& Slice)
{
    Slice = Part % Slices;
    I = Part / Slices;
    if (I < Coats) return EPalmWall::Coat;
    I = Part - Coats * Slices;
    for (const EPalmWall Kind : {EPalmWall::Bill, EPalmWall::Flyer, EPalmWall::Piece, EPalmWall::Figure, EPalmWall::Tag, EPalmWall::Drip, EPalmWall::Patch, EPalmWall::Ghost, EPalmWall::Foot, EPalmWall::Crack, EPalmWall::Buff, EPalmWall::Dust, EPalmWall::Litter})
    {
        if (I < Num(Kind)) return Kind;
        I -= Num(Kind);
    }
    I = 0;
    return EPalmWall::Rag;
}
constexpr int32 MoreFigures = 4, MorePieces = 2, Given = MoreFigures + MorePieces;

/** What is painted there instead of one of the last bills. */
EPalmWall Instead(EPalmWall Kind, int32& I)
{
    if (Kind != EPalmWall::Bill || I < Bills - Given) return Kind;
    I -= Bills - Given;
    if (I < MoreFigures) { I += Figures; return EPalmWall::Figure; }
    I += Pieces - MoreFigures;
    return EPalmWall::Piece;
}
}

int32 Num(EPalmWall Kind)
{
    switch (Kind)
    {
    case EPalmWall::Bill: return Bills;
    case EPalmWall::Flyer: return Flyers;
    case EPalmWall::Piece: return Pieces;
    case EPalmWall::Figure: return Figures;
    case EPalmWall::Tag: return Tags;
    case EPalmWall::Drip: return Drips;
    case EPalmWall::Patch: return Patches;
    case EPalmWall::Ghost: return Ghosts;
    case EPalmWall::Foot: return Feet;
    case EPalmWall::Rag: return Rags;
    case EPalmWall::Coat: return Coats;
    case EPalmWall::Crack: return Cracks;
    case EPalmWall::Buff: return Buffs;
    case EPalmWall::Dust: return Dusts;
    case EPalmWall::Litter: return Litters;
    default: return 1;
    }
}

int32 Num(EPalmWall Kind, bool bMurals)
{
    return Num(Kind) + (!bMurals ? 0 : Kind == EPalmWall::Bill ? -Given : Kind == EPalmWall::Figure ? MoreFigures : Kind == EPalmWall::Piece ? MorePieces : 0);
}

bool CanTurn(EPalmWall Kind, int32 Index) { return Kind == EPalmWall::Figure || (Kind == EPalmWall::Piece && (Index == 1 || Index == 2 || Index == 4 || Index == 7)); }

FIntRect At(EPalmWall Kind, int32 Index)
{
    const FIntRect Is = Whole(Kind, Index);
    // What runs on from one piece to the next has no free strip at its ends.
    const int32 X = Kind == EPalmWall::Foot ? Spare : Kind == EPalmWall::Rag || Kind == EPalmWall::Shade || Kind == EPalmWall::Coat || Kind == EPalmWall::Dust ? 0 : 3;
    return FIntRect(Is.Min.X + X, Is.Min.Y + 3, Is.Max.X - X, Is.Max.Y - 3);
}

FVector2f Size(EPalmWall Kind, int32 Index)
{
    switch (Kind)
    {
    case EPalmWall::Bill: return FVector2f(100.f, 138.f);
    case EPalmWall::Flyer: return FVector2f(38.f, 53.f);
    case EPalmWall::Piece: return FVector2f(330.f, 113.f);
    case EPalmWall::Figure: return FVector2f(Index == 0 || Index == 2 || Index == 6 ? 150.f : 112.f, 154.f);
    case EPalmWall::Tag: return FVector2f(120.f, 45.f);
    case EPalmWall::Drip: return FVector2f(70.f, 200.f);
    case EPalmWall::Patch: return FVector2f(150.f, 108.f);
    case EPalmWall::Ghost: return FVector2f(100.f, 143.f);
    case EPalmWall::Foot: return FVector2f(400.f, 53.f);
    case EPalmWall::Rag: return FVector2f(160.f, 7.f);
    case EPalmWall::Coat: return FVector2f(800.f, 250.f);
    case EPalmWall::Crack: return FVector2f(320.f, 100.f);
    case EPalmWall::Buff: return FVector2f(300.f, 94.f);
    case EPalmWall::Dust: return FVector2f(800.f, 100.f);
    case EPalmWall::Litter: return FVector2f(100.f, 75.f);
    default: return FVector2f(100.f, 100.f);
    }
}

TConstArrayView<const TCHAR*> Words() { return Said; }

// The coats first, for they take the longest, then the bills one by one and the rest, and last the small pieces together.
int32 Parts() { return Coats * Slices + Bills + Flyers + Pieces + Figures + Tags + Drips + Patches + Ghosts + Feet + Cracks + Buffs + Dusts + Litters + 1; }

FIntRect Beyond(const FIntRect& Cell) { return FIntRect(Cell.Min.X - Spare, Cell.Min.Y, Cell.Max.X + Spare, Cell.Max.Y); }

// Work on the same atlas as the old brush drawings, before relief, grime,
// lighting and the wall cache. Empty ink leaves the plaster visible.
static bool Spray86(FPalmPicture& On, const FIntRect& Cell, int32 Motif, bool Wide)
{
    struct FSheet
    {
        TArray<FColor> Px;
        int32 W = 0, H = 0;
        FSheet() { PalmPicture::Read(TEXT("Spray86"), Px, W, H); }
    };
    static const FSheet Art;
    if (Art.W < 8 || Art.H < 8 || Art.Px.Num() != Art.W * Art.H) return false;
    const int32 W = Art.W / 2, H = Art.H / 2;
    for (int32 Y = Cell.Min.Y; Y < Cell.Max.Y; ++Y)
    {
        const float V = (Y - Cell.Min.Y + .5f) / Cell.Height();
        const int32 SY = H * (Motif / 2) + 1 + int32(V * (H - 2));
        for (int32 X = Cell.Min.X; X < Cell.Max.X; ++X)
        {
            const float U = (X - Cell.Min.X + .5f) / Cell.Width();
            // Diagonal overlap of the portrait and the lettering on a long wall.
            const float Cut = .398f + (.5f - V) * .105f;
            const bool Words = Wide && U >= Cut;
            const float S = Wide ? (Words ? (U - Cut) / (1.f - Cut) : U / Cut) : U;
            const int32 SX = (Words ? W : 0) + 1 + int32(S * (W - 2));
            FColor Ink = Art.Px[SY * Art.W + SX];
            const float Grain = FPalmBrush::Noise(X * .065f, Y * .065f, 4981u);
            const float Edge = FMath::Min(FMath::Min(U, 1.f - U) * (Wide ? 2.f : 1.f), FMath::Min(V, 1.f - V));
            const float Mist = FMath::Clamp((Edge + Grain * .056f - .012f) * 14.f, 0.f, 1.f);
            const float Strength = FMath::Clamp((float(FMath::Max3(Ink.R, Ink.G, Ink.B)) - 25.f) / 100.f, .0f, 1.f);
            Ink.A = uint8(Mist * (.53f + .47f * Strength) * 244.f);
            On.Px[Y * On.Wide + X] = Ink;
        }
    }
    return true;
}

/** How high the plaster stands there, at half the size of the picture: what Relief bends is what the paint has missed. */
static float Pores(float X, float Y, uint32 Seed) { return FPalmBrush::Noise(.61f * X, .61f * Y, Seed + 9u); }
static float Trowel(float X, float Y, uint32 Seed) { return FPalmBrush::Noise(.18f * X, .23f * Y, Seed); }

/** The sixteen large paintings on their sheet: the long ones two and two, below them the tall ones four and four. */
static bool Mural17(FPalmPicture& On, const FIntRect& Cell, EPalmWall Kind, int32 I)
{
    struct FSheet
    {
        TArray<FColor> Px;
        int32 W = 0, H = 0;
        FSheet() { PalmPicture::Read(TEXT("Mural17"), Px, W, H); }
    };
    static const FSheet Art;
    const FIntRect First = Whole(Kind, I);
    const int32 X0 = Kind == EPalmWall::Piece ? I % 2 * 1024 : I % 4 * 512, Y0 = Kind == EPalmWall::Piece ? I / 2 * 352 : 4 * 352 + I / 4 * 704;
    if (Art.W != 2048 || Art.H != 4 * 352 + 2 * 704 || Art.Px.Num() != Art.W * Art.H) return false;
    for (int32 Y = Cell.Min.Y; Y < Cell.Max.Y; ++Y)
        FMemory::Memcpy(&On.Px[Y * On.Wide + Cell.Min.X], &Art.Px[(Y - First.Min.Y + Y0) * Art.W + Cell.Min.X - First.Min.X + X0], Cell.Width() * sizeof(FColor));
    return true;
}

/** Paint on rough plaster in the sun: a can does not reach the bottom of the pores, hands and shoulders rub the high places bare, damp comes up from below and leaves salt. */
static void Weather(FPalmPicture& On, const FIntRect& Cell, float Much, uint32 Seed, uint32 Plaster)
{
    const auto Ramp = [](float A, float B, float Is) { const float T = FMath::Clamp((Is - A) / (B - A), 0.f, 1.f); return T * T * (3.f - 2.f * T); };
    for (int32 Y = Cell.Min.Y; Y < Cell.Max.Y; ++Y) for (int32 X = Cell.Min.X; X < Cell.Max.X; ++X)
    {
        FColor& C = On.Px[Y * On.Wide + X];
        if (!C.A) continue;
        const float N = FPalmBrush::Clouds(X * .013f, Y * .017f, Seed), Fine = FPalmBrush::Noise(X * .55f, Y * .55f, Seed + 3u);
        // A little to the side here and there, or the paint would come off in small squares.
        const float U = X * .5f + 2.6f * (FPalmBrush::Noise(X * .21f, Y * .21f, Seed + 7u) - .5f), W = Y * .5f + 2.6f * (FPalmBrush::Noise(X * .21f, Y * .21f, Seed + 8u) - .5f);
        const float Pore = Pores(U, W, Plaster), High = Trowel(U, W, Plaster);
        const float Low = float(Y - Cell.Min.Y) / Cell.Height(), Damp = Ramp(.62f, 1.05f, Low + .32f * (N - .5f));
        const float Bare = FMath::Clamp(.6f * Ramp(.74f, .95f, Pore) + Ramp(.62f, .86f, High * .62f + N * .38f) * (.35f + .5f * Fine) + .34f * Damp * Ramp(.35f, .8f, Fine), 0.f, .92f);
        const float Grey = .3f * C.R + .59f * C.G + .11f * C.B, K = Much * (.08f + .34f * N + .26f * Damp), Salt = .3f * Much * Damp * Ramp(.5f, .85f, FPalmBrush::Noise(X * .09f, Y * .05f, Seed + 5u));
        const auto Mix = [&](uint8 Is, float White) { return uint8(FMath::Clamp(FMath::Lerp(FMath::Lerp(float(Is), Grey * .62f + 80.f, K), White, Salt), 0.f, 255.f)); };
        C = FColor(Mix(C.R, 226.f), Mix(C.G, 220.f), Mix(C.B, 206.f), uint8(C.A * (1.f - Bare * FMath::Min(1.f, Much * 2.f)) + .5f));
    }
}

void Paint(FPalmPicture& On, const FPalmLetters& Letters, int32 Part) { Paint(On, Letters, Part, false); }
void Paint(FPalmPicture& On, const FPalmLetters& Letters, int32 Part, bool bMurals)
{
    if (On.Wide != Side || On.High != Tall || On.Px.Num() != Side * Tall) return;
    int32 I = 0, Slice = 0;
    const EPalmWall Was = PartOf(Part, I, Slice), Kind = bMurals ? Instead(Was, I) : Was;
    const FIntRect Cell = At(Kind, I);
    if (bMurals && (Kind == EPalmWall::Piece || Kind == EPalmWall::Figure) && Mural17(On, Cell, Kind, I))
    {
        Weather(On, Cell, .5f, (Kind == EPalmWall::Piece ? 240u : 260u) + I, FlyerSeed + I);
        return;
    }
    if (Kind != Was) return;        // without the sheet there is nothing to be seen there
    switch (Kind)
    {
    case EPalmWall::Bill: { FBill P(On, Cell, Letters); PaintBill(P, I); Age(On, Cell, BillSeed + I, .55f + .5f * FPalmBrush::Noise(I * 3.3f, .5f, 2u), .55f + .5f * FPalmBrush::Noise(I * 5.7f, .5f, 3u)); break; }
    case EPalmWall::Flyer: { FBill P(On, Cell, Letters); PaintFlyer(P, I); Age(On, Cell, FlyerSeed + I, .6f, .3f); break; }
    case EPalmWall::Piece: { FBill P(On, Cell, Letters); if ((I != 0 && I != 3) || !Spray86(On, Cell, I == 0 ? 0 : 2, true)) PaintPiece(P, I);
        Worn(On, Cell, .42f, 240u + I); break; }
    case EPalmWall::Figure: { FBill P(On, Cell, Letters); if ((I != 0 && I != 2) || !Spray86(On, Cell, I, false)) PaintFigure(P, I);
        Worn(On, Cell, .38f, 260u + I); break; }
    case EPalmWall::Tag: { FBill P(On, Cell, Letters); PaintTag(P, I); if (bMurals) Weather(On, Cell, .36f, 280u + I, FlyerSeed + I); else Worn(On, Cell, .3f, 280u + I); break; }
    case EPalmWall::Drip: PaintDrip(On, Cell, I); break;
    case EPalmWall::Patch: PaintPatch(On, Cell, I); break;
    case EPalmWall::Ghost: PaintGhost(On, Cell, Letters, I, bMurals); break;
    case EPalmWall::Foot: PaintFoot(On, Beyond(Cell), I); break;
    case EPalmWall::Coat: PaintCoat(On, Cell, I, Slice, Slices); break;
    case EPalmWall::Crack: PaintCrack(On, Cell, I); break;
    case EPalmWall::Buff: { FBill P(On, Cell, Letters); PaintBuff(P, I); break; }
    case EPalmWall::Dust: PaintDust(On, Cell, I); break;
    case EPalmWall::Litter: PaintLitter(On, Cell, I); break;
    default:
        for (int32 K = 0; K < Rags; ++K) PaintRag(On, At(EPalmWall::Rag, K), K);
        for (const EPalmWall Each : {EPalmWall::Bleach, EPalmWall::Grime, EPalmWall::Blank, EPalmWall::Shade, EPalmWall::Tape}) PaintRest(On, Each);
        break;
    }
}

void Relief(const FPalmPicture& From, FPalmPicture& To, int32 Part) { Relief(From, To, Part, false); }
void Relief(const FPalmPicture& From, FPalmPicture& To, int32 Part, bool bMurals)
{
    if (To.Wide != Side / 2 || To.High != Tall / 2 || To.Px.Num() != To.Wide * To.High || From.Px.Num() != Side * Tall) return;
    int32 I = 0, Slice = 0;
    const EPalmWall Was = PartOf(Part, I, Slice), Kind = bMurals ? Instead(Was, I) : Was;
    if (Kind == EPalmWall::Rag) { FlatRelief(To, FIntRect(3072, 3768, 4096, 4096), .12f); return; }
    const FIntRect Cell = At(Kind, I);
    const uint32 Seed = Kind == EPalmWall::Bill ? BillSeed + I : FlyerSeed + I;
    if (Kind == EPalmWall::Coat)
    {
        // Its own part alone: the next one may still be wet.
        const int32 Wide = Cell.Width();
        CoatRelief(From, To, FIntRect(Cell.Min.X + Wide * Slice / Slices, Cell.Min.Y, Cell.Min.X + Wide * (Slice + 1) / Slices, Cell.Max.Y), CoatOf[I].Body);
        return;
    }
    if (Kind == EPalmWall::Bill || Kind == EPalmWall::Flyer) PaperRelief(To, Cell, Seed, Kind == EPalmWall::Bill ? .34f : .3f);
    else if (Kind == EPalmWall::Dust || (Kind == EPalmWall::Litter && I > 0)) RoughRelief(From, To, Cell, 2.f, I == 4 || I == 5 ? .5f : .1f);
    else if (Kind == EPalmWall::Patch || Kind == EPalmWall::Ghost) RoughRelief(From, To, Cell, Kind == EPalmWall::Patch ? 5.f : 2.5f, Kind == EPalmWall::Patch ? .1f : .2f);
    else if (Kind == EPalmWall::Piece || Kind == EPalmWall::Figure || Kind == EPalmWall::Tag)
    {
        // Aerosol is thin. It follows the pores in the plaster rather than
        // embossing the outlines of the illustration like raised lettering.
        const auto Plaster = [Seed](int32 X, int32 Y)
        {
            const float Pore = Pores(X, Y, Seed);
            return .074f * Pore + .085f * Trowel(X, Y, Seed)
                - .096f * FMath::SmoothStep(.56f, .88f, Pore);
        };
        for (int32 Y = Cell.Min.Y / 2; Y < (Cell.Max.Y + 1) / 2; ++Y)
            for (int32 X = Cell.Min.X / 2; X < (Cell.Max.X + 1) / 2; ++X)
            {
                const float Here = Plaster(X, Y);
                const float Film = From.Px[2 * Y * From.Wide + 2 * X].A / 255.f;
                const float Grain = FPalmBrush::Noise(X * .046f, Y * .032f, 723u);
                To.Px[Y * To.Wide + X] = Leaning(Plaster(X + 1, Y) - Here, Plaster(X, Y + 1) - Here,
                    .105f + Film * (.205f + .084f * Grain));
            }
    }
    else if (Kind == EPalmWall::Foot) FlatRelief(To, Beyond(Cell), .05f);
    else FlatRelief(To, Cell, Kind == EPalmWall::Drip || Kind == EPalmWall::Crack ? .1f : Kind == EPalmWall::Buff || Kind == EPalmWall::Litter ? .3f : .55f);
}
}
