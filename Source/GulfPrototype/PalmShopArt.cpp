#include "PalmShopArt.h"
#include "PalmShopPrints.inl"
#include "PalmShopFinish.inl"
#include "PalmShopClose.inl"

namespace PalmShopArt
{
namespace
{
struct FGroup { int32 Many, Wide, High; };
// By EPalmPic, the tall ones first: they are laid out in rows.
constexpr FGroup Groups[] = {
    {1, 256, 448}, {2, 128, 320}, {3, 128, 256}, {2, 128, 256}, {2, 192, 192}, {4, 128, 192}, {8, 128, 192}, {1, 96, 192}, {1, 256, 192}, {6, 96, 144}, {24, 128, 128}, {4, 256, 128}, {8, 128, 128}, {8, 128, 128},
    {3, 256, 128}, {Trades, 256, 128}, {Patterns, 128, 128}, {Walls, 128, 128}, {3, 96, 128}, {8, 128, 96}, {6, 128, 96}, {2, 256, 96}, {8, 64, 96}, {Trades, 256, 96}, {6, 96, 64}, {4, 128, 64}, {8, 64, 64}, {16, 64, 64}, {7, 128, 64}};
constexpr int32 Kinds = UE_ARRAY_COUNT(Groups);
static_assert(Kinds == int32(EPalmPic::Kinds), "one row for each kind of picture");

const FIntRect FoilArea(1264,208,1488,432);

struct FPlan
{
    bool bClose = false;
    TArray<FIntRect> At;
    int32 First[Kinds] = {};
    int32 High = 0;
    FPlan()
    {
        int32 X = 0, Y = 0, Row = 0;
        for (int32 K = 0; K < Kinds; ++K)
        {
            First[K] = At.Num();
            for (int32 I = 0; I < Groups[K].Many; ++I)
            {
                if (X + Groups[K].Wide > Side) { X = 0; Y += Row; Row = 0; }
                At.Add(FIntRect(X, Y, X + Groups[K].Wide, Y + Groups[K].High));
                X += Groups[K].Wide;
                Row = FMath::Max(Row, Groups[K].High);
            }
        }
        High = Y + Row;
        bClose = PalmShopClose::Arrange(At,First,FoilArea);
    }
};
const FPlan& Plan()
{
    static const FPlan Is;
    return Is;
}

const uint32 Hexes[] = {
    0xF4F1EA, 0xEBDDBE, 0xD9CDB4, 0x9A9A96, 0x7C858C, 0x454C55, 0x22242A, 0x0E0F12, 0xC8201E, 0x6E1420, 0xF2644C, 0xEE7D1E, 0xF5A623, 0xD9A520, 0xF7D038, 0xA6CE39, 0x2F9E44, 0x1D5B34, 0x6B6B2A, 0x9FE0C4,
    0x12857F, 0x35C4CF, 0x74B9E8, 0x2460C0, 0x17285C, 0x6A3FB5, 0x43206E, 0xF27BA8, 0xD8366F, 0xC58B66, 0xC49A6C, 0x9A6236, 0x5B3620, 0x3E2415, 0xC9822F, 0x8E4E17, 0x9C4733, 0xC4623A, 0xD8C08E, 0xC9D2D8,
    0xC79A3B, 0x1F6B3A, 0x6A3510, 0xBFD9D6, 0x2A6FB0, 0xB3141A, 0x2E8B6B, 0x3E7D32, 0x234F22, 0xFFF3D6, 0xE6F2FF, 0xFF3FA0, 0x3FE8FF};
static_assert(UE_ARRAY_COUNT(Hexes) == int32(EPalmInk::Inks), "one colour for each ink");
constexpr int32 InkHigh = 8;

const TCHAR* const AllWords[] = {
    TEXT("OPEN"), TEXT("CLOSED"), TEXT("SALE"), TEXT("50% OFF"), TEXT("EAT"), TEXT("DINER"), TEXT("VIDEO"), TEXT("RENT 2 GET 1"), TEXT("PAWN"), TEXT("CASH"), TEXT("WE BUY GOLD"), TEXT("LIQUOR"), TEXT("ICE COLD BEER"),
    TEXT("WINE"), TEXT("SHOES"), TEXT("BAIT"), TEXT("LIVE BAIT"), TEXT("TACKLE"), TEXT("BAKERY"), TEXT("FRESH BREAD"), TEXT("RECORDS"), TEXT("LP  TAPES  45s"), TEXT("BARBER"), TEXT("HAIRCUTS $5"), TEXT("TOOLS"), TEXT("KEYS CUT"),
    TEXT("PAINT"), TEXT("NOODLES"), TEXT("TAKE OUT"), TEXT("WOK"), TEXT("ARCADE"), TEXT("25c"), TEXT("TRAVEL"), TEXT("FLY AWAY"), TEXT("ISLA SOL"), TEXT("FLOWERS"), TEXT("ROSES $3"), TEXT("TV"), TEXT("RADIO"), TEXT("REPAIRS"),
    TEXT("WASH"), TEXT("DRY"), TEXT("COIN LAUNDRY"), TEXT("OPEN 24 HRS"), TEXT("LIVE"), TEXT("BOXING"), TEXT("SALSA"), TEXT("JAZZ"), TEXT("LOST CAT"), TEXT("ROOMS"), TEXT("DISCO"), TEXT("NEW"), TEXT("HITS"), TEXT("FRIDAY"),
    TEXT("SOAP"), TEXT("SUDS"), TEXT("COLA"), TEXT("MENU"), TEXT("SOUP"), TEXT("COFFEE"), TEXT("SPECIAL"), TEXT("TODAY"), TEXT("SUNSET"), TEXT("NIGHT TIDE"), TEXT("EL SOL"), TEXT("LA LUNA"), TEXT("MAR AZUL"), TEXT("TONIGHT"),
    TEXT("SINCE 1962"), TEXT("9 TO 6"), TEXT("CORAL"), TEXT("HOT PIE"), TEXT("SURF"), TEXT("REEF"), TEXT("STAR RAID"), TEXT("TURBO"), TEXT("NEWS"), TEXT("CAFE"), TEXT("NO DUMPING"), TEXT("VIVA"), TEXT("OK!"),
    TEXT("99c"), TEXT("2 FOR $1"), TEXT("$2"), TEXT("$12")};

// ---- things that turn up in many pictures

void Skyline(FPalmBrush& B, float Foot, float High, const FLinearColor& Ink, uint32 Seed)
{
    FRandomStream Dice(int32(Seed) * 31 + 5);
    for (float X = -.02f; X < 1.f; )
    {
        const float Wide = Dice.FRandRange(.05f, .13f);
        B.Box(X, Foot - High * Dice.FRandRange(.35f, 1.f), X + Wide, Foot, Ink);
        X += Wide * .96f;
    }
}

void Car(FPalmBrush& B, float X, float Y, float Size, const FLinearColor& Ink)
{
    B.Shape({{-.95f, .1f}, {-.93f, -.06f}, {-.55f, -.14f}, {-.3f, -.36f}, {.22f, -.38f}, {.46f, -.16f}, {.9f, -.1f}, {.97f, .02f}, {.95f, .12f}, {0.f, .15f}}, X, Y, Size, Ink);
    for (const float Wheel : {-.58f, .6f})
    {
        B.Disc(X + Wheel * Size * B.Down() / B.Across(), Y + Size * .13f, Size * .15f, Size * .15f, PalmRgb(0x08080A));
        B.Disc(X + Wheel * Size * B.Down() / B.Across(), Y + Size * .13f, Size * .07f, Size * .07f, PalmRgb(0xC9D2D8));
    }
    B.Shape({{-.27f, -.31f}, {-.02f, -.32f}, {-.02f, -.16f}, {-.45f, -.15f}}, X, Y, Size, PalmRgb(0x9FD0E8), false);
    B.Shape({{.04f, -.32f}, {.2f, -.32f}, {.38f, -.16f}, {.04f, -.16f}}, X, Y, Size, PalmRgb(0x9FD0E8), false);
}

void Head(FPalmBrush& B, float X, float Y, float Size, const FLinearColor& Hair, const FLinearColor& Skin, const FLinearColor& Coat, bool bGlasses)
{
    B.Shape({{-.95f, 1.1f}, {-.8f, .72f}, {-.28f, .52f}, {.28f, .52f}, {.8f, .72f}, {.95f, 1.1f}}, X, Y, Size, Coat);
    B.Box(X - .14f * Size * B.Down() / B.Across(), Y + .2f * Size, X + .14f * Size * B.Down() / B.Across(), Y + .62f * Size, Skin * .86f + FLinearColor(0.f, 0.f, 0.f, .14f));
    B.Shape({{-.5f, .15f}, {-.52f, -.35f}, {-.2f, -.66f}, {.25f, -.66f}, {.55f, -.3f}, {.5f, .2f}, {.4f, .42f}, {-.42f, .42f}}, X, Y, Size, Hair);
    B.Shape({{-.3f, 0.f}, {-.28f, -.3f}, {0.f, -.4f}, {.28f, -.3f}, {.3f, 0.f}, {.17f, .32f}, {0.f, .4f}, {-.17f, .32f}}, X, Y, Size, Skin);
    const float Wide = Size * B.Down() / B.Across();
    if (bGlasses)
    {
        B.Box(X - .3f * Wide, Y - .14f * Size, X - .03f * Wide, Y + .04f * Size, PalmRgb(0x0C0C10), .05f * Size);
        B.Box(X + .03f * Wide, Y - .14f * Size, X + .3f * Wide, Y + .04f * Size, PalmRgb(0x0C0C10), .05f * Size);
        B.Line(X - .26f * Wide, Y - .1f * Size, X - .12f * Wide, Y - .1f * Size, .03f * Size, PalmRgb(0xFFFFFF, .5f));
    }
    else for (const float E : {-.13f, .13f}) B.Disc(X + E * Wide, Y - .06f * Size, .045f * Size, .03f * Size, PalmRgb(0x18100C));
    B.Line(X - .1f * Wide, Y + .2f * Size, X + .1f * Wide, Y + .2f * Size, .035f * Size, PalmRgb(0x8E2A30));
}

void Star(FPalmBrush& B, float X, float Y, float Size, const FLinearColor& Ink, float Turn = 0.f)
{
    TArray<FVector2f> At;
    for (int32 I = 0; I < 10; ++I)
    {
        const float A = I * UE_PI / 5.f - UE_PI * .5f, R = I & 1 ? .42f : 1.f;
        At.Add(FVector2f(FMath::Cos(A) * R, FMath::Sin(A) * R));
    }
    B.Shape(At, X, Y, Size, Ink, false, Turn);
}

void Rays(FPalmBrush& B, float X, float Y, const FLinearColor& Ink, int32 Of, float Turn)
{
    for (int32 I = 0; I < Of; ++I)
    {
        const float A = Turn + I * 2.f * UE_PI / Of, D = UE_PI / Of * .5f;
        B.Shape({{0.f, 0.f}, {FMath::Cos(A - D) * 3.f, FMath::Sin(A - D) * 3.f}, {FMath::Cos(A + D) * 3.f, FMath::Sin(A + D) * 3.f}}, X, Y, 1.f, Ink, false);
    }
}

const uint32 Schemes[][4] = {
    {0x2B1055, 0xFF5E8A, 0xFFC857, 0x12071F}, {0x0B3C5D, 0x35C4CF, 0xF7D038, 0x061B2B}, {0xF2644C, 0xF7E0B0, 0x17285C, 0x3E0F0A}, {0x12857F, 0xF4F1EA, 0xEE7D1E, 0x05302D},
    {0xC8201E, 0xF7D038, 0xF4F1EA, 0x2B0505}, {0x17285C, 0xFF3FA0, 0x3FE8FF, 0x05081A}, {0xF5A623, 0x6E1420, 0xF4F1EA, 0x3D1503}, {0x1D5B34, 0xF27BA8, 0xEBDDBE, 0x08200F}};
const TCHAR* const Titles[] = {TEXT("SUNSET"), TEXT("LA LUNA"), TEXT("DISCO"), TEXT("TURBO"), TEXT("NIGHT TIDE"), TEXT("HITS"), TEXT("SALSA"), TEXT("SURF"), TEXT("CORAL"), TEXT("EL SOL"), TEXT("VIVA"), TEXT("REEF"), TEXT("JAZZ"), TEXT("STAR RAID"), TEXT("MAR AZUL"), TEXT("FRIDAY")};

// A picture as on a record, a cassette or a bill: one of eight ideas in one of eight sets of colours. Low is where the picture ends and the print begins.
void Motif(FPalmBrush& B, int32 Kind, int32 Scheme, float Low, uint32 Seed)
{
    const uint32* const S = Schemes[Scheme & 7];
    const FLinearColor Ground = PalmRgb(S[0]), One = PalmRgb(S[1]), Two = PalmRgb(S[2]), Dark = PalmRgb(S[3]);
    const float Iso = B.Down() / B.Across();
    B.Fill(Ground, FMath::Lerp(Ground, Dark, .35f));
    switch (Kind & 7)
    {
    case 0:         // a striped sun over the sea
        B.Fill(Ground, One);
        B.Disc(.5f, Low * .55f, Low * .34f, Low * .34f, Two);
        for (int32 I = 0; I < 5; ++I) B.Box(0.f, Low * (.58f + I * .065f), 1.f, Low * (.585f + I * .073f), FMath::Lerp(Ground, One, .62f));
        B.Box(0.f, Low * .8f, 1.f, 1.f, Dark, Ground);
        for (int32 I = 0; I < 6; ++I) B.Line(.5f - .1f * Iso + I * .02f, Low * (.84f + I * .035f), .5f + .16f * Iso - I * .03f, Low * (.84f + I * .035f), .012f, Two);
        Palm(B, .16f, Low * .96f, Low * .72f, Dark, .5f);
        Palm(B, .3f, Low * .98f, Low * .5f, Dark, -.4f);
        break;
    case 1:         // a face with dark glasses
        Rays(B, .5f, Low * .5f, FMath::Lerp(Ground, One, .35f), 9, .3f);
        Head(B, .5f, Low * .52f, Low * .5f, Dark, PalmRgb(Seed & 1 ? 0xB77B55 : 0xE0A77C), One, true);
        break;
    case 2:         // shapes thrown on a grid
        for (int32 I = 1; I < 8; ++I) { B.Line(I / 8.f, 0.f, I / 8.f, Low, .006f, FMath::Lerp(Ground, Two, .4f)); B.Line(0.f, Low * I / 8.f, 1.f, Low * I / 8.f, .006f, FMath::Lerp(Ground, Two, .4f)); }
        B.Disc(.35f, Low * .4f, Low * .22f, Low * .22f, One);
        B.Shape({{0.f, -1.f}, {.9f, .6f}, {-.9f, .6f}}, .66f, Low * .5f, Low * .28f, Two, false);
        B.Path({{-1.f, 0.f}, {-.6f, -.3f}, {-.2f, .3f}, {.2f, -.3f}, {.6f, .3f}, {1.f, 0.f}}, .5f, Low * .82f, Low * .4f, .035f, One, false);
        break;
    case 3:         // a car before the town
        B.Fill(Ground, Two);
        Skyline(B, Low * .7f, Low * .5f, FMath::Lerp(Ground, Dark, .5f), Seed);
        B.Box(0.f, Low * .7f, 1.f, 1.f, Dark);
        Car(B, .5f, Low * .74f, Low * .4f * FMath::Min(1.f, 1.f / Iso), One);
        break;
    case 4:         // a moon and waves
        B.Disc(.62f, Low * .32f, Low * .2f, Low * .2f, Two);
        B.Disc(.62f + .07f * Iso, Low * .28f, Low * .17f, Low * .17f, Ground);
        for (int32 I = 0; I < 4; ++I)
        {
            TArray<FVector2f> Wave;
            for (int32 K = 0; K <= 16; ++K) Wave.Add(FVector2f(K / 16.f / Iso, FMath::Sin(K * 1.2f + I * 1.7f) * .025f));
            Wave.Add(FVector2f(1.f / Iso, 1.f)); Wave.Add(FVector2f(0.f, 1.f));
            B.Shape(Wave, 0.f, Low * (.56f + I * .12f), 1.f, FMath::Lerp(One, Dark, I * .27f), false);
        }
        break;
    case 5:         // a burst with a star
        B.Fill(Two, Two);
        Rays(B, .5f, Low * .5f, Ground, 12, 0.f);
        Star(B, .5f, Low * .5f, Low * .36f, One, .1f);
        Star(B, .5f, Low * .5f, Low * .2f, Dark, .1f);
        break;
    case 6:         // three of a band
        B.Fill(Ground, One);
        B.Disc(.5f, Low * .4f, Low * .42f, Low * .42f, FMath::Lerp(One, Two, .5f));
        for (int32 I = 0; I < 3; ++I) Head(B, .22f + I * .28f, Low * (.62f - (I == 1 ? .08f : 0.f)), Low * .26f, Dark, PalmRgb(I == 0 ? 0xC98B62 : I == 1 ? 0x8A5636 : 0xE5B58F), I == 1 ? Two : Ground, I != 2);
        break;
    default:        // stripes over the corner
        for (int32 I = 0; I < 7; ++I) B.Shape({{-.2f + I * .2f, -.1f}, {-.08f + I * .2f, -.1f}, {-.9f + I * .2f, 1.4f}, {-1.02f + I * .2f, 1.4f}}, .4f, 0.f, 1.f, I & 1 ? One : Two, false);
        B.Disc(.5f, Low * .5f, Low * .26f, Low * .26f, Dark);
        B.Ring(.5f, Low * .5f, Low * .2f, .02f, Two);
        break;
    }
}

void Lines(FPalmBrush& B, float X0, float X1, float Y0, float Y1, int32 Of, const FLinearColor& Ink, uint32 Seed)
{
    FRandomStream Dice(int32(Seed) + 77);
    const float Step = (Y1 - Y0) / FMath::Max(Of, 1);
    for (int32 I = 0; I < Of; ++I) B.Box(X0, Y0 + I * Step, X0 + (X1 - X0) * Dice.FRandRange(.55f, 1.f), Y0 + (I + .5f) * Step, Ink);
}

// ---- one kind of picture each

// A word that is read on whatever is behind it: dark ones have a pale shadow, light ones a dark one.
float Shine(uint32 Ink) { const FLinearColor Is = PalmRgb(Ink); return Is.R * .3f + Is.G * .59f + Is.B * .11f; }
void Title(FPalmBrush& B, const FPalmLetters& L, const TCHAR* Text, float X0, float Y0, float X1, float Y1, uint32 Ink)
{
    const FLinearColor Is = PalmRgb(Ink);
    const uint32 Behind = Shine(Ink) > .42f ? 0x101018 : 0xF4F1EA;
    for (const float Off : {.007f, .014f}) B.Word(L, Text, X0 + Off, Y0 + Off, X1 + Off, Y1 + Off, PalmRgb(Behind, .62f));
    B.Word(L, Text, X0, Y0, X1, Y1, Is);
}

void Cover(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const int32 Scheme = (I * 5 + I / 8) & 7;
    Motif(B, I, Scheme, .78f, uint32(I) + 3u);
    const uint32* const S = Schemes[Scheme];
    B.Box(0.f, .78f, 1.f, 1.f, PalmRgb(S[3]));
    // One of two inks, unless it is lost on the ground.
    const uint32 Ink = S[I & 1 ? 1 : 2], Other = S[I & 1 ? 2 : 1];
    Title(B, L, Titles[(I * 7 + 2) % UE_ARRAY_COUNT(Titles)], .05f, .81f, .95f, .95f, FMath::Abs(Shine(Ink) - Shine(S[3])) > .25f ? Ink : Other);
    B.Frame(0.f, 0.f, 1.f, 1.f, .02f, PalmRgb(0xFFFFFF, .3f));
}

void Poster(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const int32 Scheme = (I * 3 + 1) & 7;
    const uint32* const S = Schemes[Scheme];
    const TCHAR* const Heads[] = {TEXT("SALSA"), TEXT("BOXING"), TEXT("JAZZ"), TEXT("DISCO"), TEXT("LOST CAT"), TEXT("SURF"), TEXT("LIVE"), TEXT("ROOMS")};
    const TCHAR* const Feet[] = {TEXT("FRIDAY"), TEXT("TONIGHT"), TEXT("LA LUNA"), TEXT("TONIGHT"), TEXT("CASH"), TEXT("REEF"), TEXT("NIGHT TIDE"), TEXT("TODAY")};
    if (I == 4 || I == 7)
    {
        // Run off on plain paper, with strips to tear off below.
        B.Fill(PalmRgb(I == 4 ? 0xE9E4D2 : 0xE8D36A), PalmRgb(I == 4 ? 0xDAD3BC : 0xDFC858));
        B.Word(L, Heads[I], .1f, .075f, .9f, .215f, PalmRgb(0x1A1A1E));
        if (I == 4)
        {
            B.Shape({{-.5f, .45f}, {-.42f, -.05f}, {-.4f, -.5f}, {-.16f, -.3f}, {.16f, -.3f}, {.4f, -.5f}, {.42f, -.05f}, {.5f, .45f}}, .5f, .46f, .3f, PalmRgb(0x3A3A40));
            for (const float E : {-.1f, .1f}) B.Disc(.5f + E * 1.5f * .3f * 3.f, .44f, .022f, .028f, PalmRgb(0xE9E4D2));
        }
        else Lines(B, .1f, .9f, .26f, .66f, 6, PalmRgb(0x2A2A30), 5u);
        for (int32 K = 0; K < 8; ++K) if (K != 2 && K != 5) { B.Box(K / 8.f + .008f, .8f, (K + 1) / 8.f - .008f, 1.f, PalmRgb(0xF4EFDF)); B.Line((K + .5f) / 8.f, .83f, (K + .5f) / 8.f, .97f, .012f, PalmRgb(0x55555C)); }
    }
    else
    {
        Motif(B, I == 1 ? 1 : I == 5 ? 4 : I * 3 + 2, Scheme, .7f, uint32(I) + 11u);
        B.Box(0.f, .7f, 1.f, 1.f, PalmRgb(S[3]));
        Title(B, L, Heads[I], .09f, .065f, .91f, .205f, 0xF4F1EA);
        Title(B, L, Feet[I], .1f, .73f, .9f, .84f, FMath::Abs(Shine(S[2]) - Shine(S[3])) > .25f ? S[2] : 0xF4F1EA);
        Lines(B, .12f, .88f, .87f, .97f, 3, PalmRgb(0xD9CDB4), uint32(I));
    }
    B.Grain(.16f, .14f, uint32(I) + 40u);
    for (int32 K = 1; K < 4; ++K) B.Line(0.f, K * .25f + .01f, 1.f, K * .25f - .01f, .004f, PalmRgb(0xFFFFFF, .16f));        // it was folded
    B.Tear(I == 4 || I == 7 ? .3f : .9f, uint32(I) + 60u);
}

void Travel(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const TCHAR* const Heads[] = {TEXT("ISLA SOL"), TEXT("FLY AWAY"), TEXT("MAR AZUL"), TEXT("CORAL")};
    if (I == 0) { B.Fill(PalmRgb(0xF7B267), PalmRgb(0xF25C54)); B.Disc(.62f, .4f, .16f, .16f, PalmRgb(0xFFF1C9)); B.Box(0.f, .58f, 1.f, 1.f, PalmRgb(0x12857F), PalmRgb(0x0B3C5D)); B.Shape({{-.7f, .1f}, {-.3f, -.18f}, {.1f, -.08f}, {.5f, -.2f}, {.8f, .1f}}, .3f, .56f, .5f, PalmRgb(0x43206E)); Palm(B, .16f, .86f, .5f, PalmRgb(0x1A0E2B), .55f); }
    if (I == 1)
    {
        B.Fill(PalmRgb(0x2460C0), PalmRgb(0xBFE3F5));
        for (int32 K = 0; K < 5; ++K) { B.Disc(.12f + K * .2f, .66f + (K & 1) * .05f, .11f, .05f, PalmRgb(0xF4F9FF, .9f), .03f); }
        B.Shape({{-1.f, .06f}, {-.8f, -.04f}, {.6f, -.1f}, {1.f, 0.f}, {.6f, .1f}, {-.8f, .08f}}, .5f, .42f, .3f, PalmRgb(0xF4F1EA), true, -.35f);
        B.Shape({{.2f, 0.f}, {-.5f, .8f}, {-.7f, .8f}, {-.2f, 0.f}}, .5f, .42f, .3f, PalmRgb(0xC9D2D8), false, -.35f);
        B.Shape({{.15f, -.04f}, {-.25f, -.6f}, {-.4f, -.6f}, {-.15f, -.04f}}, .5f, .42f, .3f, PalmRgb(0xDDE5EA), false, -.35f);
        B.Shape({{-.8f, -.02f}, {-1.1f, -.42f}, {-.92f, -.42f}, {-.6f, -.03f}}, .5f, .42f, .3f, PalmRgb(0xC8201E), false, -.35f);
    }
    if (I == 2) { B.Fill(PalmRgb(0x9FE0F0), PalmRgb(0xE8F7F2)); B.Box(0.f, .5f, 1.f, 1.f, PalmRgb(0x35C4CF), PalmRgb(0x12857F)); B.Shape({{0.f, -1.f}, {.62f, .1f}, {0.f, .1f}}, .52f, .54f, .34f, PalmRgb(0xF4F1EA), false); B.Shape({{-.04f, -.8f}, {-.04f, .1f}, {-.5f, .1f}}, .52f, .54f, .34f, PalmRgb(0xEE7D1E), false); B.Shape({{-.6f, .14f}, {.72f, .14f}, {.5f, .32f}, {-.42f, .32f}}, .52f, .54f, .34f, PalmRgb(0x17285C), false); }
    if (I == 3) { B.Fill(PalmRgb(0x12857F), PalmRgb(0x061B2B)); for (int32 K = 0; K < 7; ++K) B.Path({{0.f, 0.f}, {(K % 3 - 1) * .1f, -.2f}, {(K % 2 ? .12f : -.12f), -.42f}}, .08f + K * .14f, .84f, .7f, .035f, PalmRgb(K & 1 ? 0xF2644C : 0xF27BA8)); for (int32 K = 0; K < 5; ++K) { const float X = .2f + .16f * K, Y = .3f + .09f * ((K * 3) % 4); B.Shape({{-1.f, 0.f}, {-.2f, -.5f}, {.6f, 0.f}, {1.1f, -.45f}, {1.1f, .45f}, {.6f, 0.f}, {-.2f, .5f}}, X, Y, .05f, PalmRgb(K & 1 ? 0xF7D038 : 0xF5A623), true); } }
    B.Box(0.f, .84f, 1.f, 1.f, PalmRgb(0xF4F1EA));
    B.Word(L, Heads[I], .08f, .87f, .92f, .965f, PalmRgb(I == 1 ? 0x2460C0 : 0xC8201E));
    B.Frame(0.f, 0.f, 1.f, 1.f, .02f, PalmRgb(0xF4F1EA));
}

void Machine(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    B.Fill(PalmRgb(I ? 0xEEE7D2 : 0xF2F4F3), PalmRgb(I ? 0xC9BE9F : 0xBCC5C9));
    B.Box(.04f, .03f, .96f, .2f, PalmRgb(I ? 0xB3582E : 0x1F5F7A), PalmRgb(I ? 0x8A3E1E : 0x174A60), .02f);
    B.Word(L, I ? TEXT("DRY") : TEXT("WASH"), .08f, .07f, .4f, .16f, PalmRgb(0xF4F1EA));
    B.Disc(.68f, .115f, .045f, .045f, PalmRgb(0xD9DEE0)); B.Line(.68f, .115f, .7f, .08f, .012f, PalmRgb(0x22242A));
    B.Box(.8f, .08f, .92f, .15f, PalmRgb(0x22242A), .01f); B.Disc(.86f, .115f, .012f, .012f, PalmRgb(0xFF5A3C));
    B.Disc(.5f, .6f, .335f, .335f, PalmRgb(0x7D878C)); B.Disc(.5f, .6f, .315f, .315f, PalmRgb(0xDDE3E5)); B.Disc(.5f, .6f, .265f, .265f, PalmRgb(0x2A343C));
    B.Disc(.5f, .6f, .235f, .235f, PalmRgb(I ? 0x1A1210 : 0x18303C));
    // What tumbles in it.
    const uint32 Cloth[] = {0xC8201E, 0xF4F1EA, 0x2460C0, 0xF7D038, 0x9FE0C4};
    for (int32 K = 0; K < 5; ++K) { const float A = .4f + K * .62f; B.Disc(.5f + FMath::Cos(A) * .13f, .62f + FMath::Sin(A) * .13f, .085f, .055f, PalmRgb(Cloth[(K + I) % 5], .92f), .02f); }
    if (!I) for (int32 K = 0; K < 12; ++K) B.Disc(.33f + (K * 37 % 34) * .01f, .5f + (K * 53 % 20) * .01f, .012f + (K % 3) * .006f, .012f + (K % 3) * .006f, PalmRgb(0xE8F6FF, .55f));
    B.Path({{-.17f, -.02f}, {-.13f, -.13f}, {-.02f, -.18f}}, .5f, .6f, 1.f, .022f, PalmRgb(0xFFFFFF, .5f));
    B.Box(.8f, .54f, .85f, .68f, PalmRgb(0x9AA4A8), .015f);
    B.Frame(.008f, .008f, .992f, .992f, .014f, PalmRgb(0x59636A));
}

void Screen(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    if (I == 0) { const uint32 Bars[] = {0xE8E8E0, 0xE0D030, 0x30C8D0, 0x38C050, 0xD040C0, 0xD03030, 0x3040D0}; for (int32 K = 0; K < 7; ++K) B.Box(K / 7.f, 0.f, (K + 1) / 7.f, .74f, PalmRgb(Bars[K])); B.Box(0.f, .74f, 1.f, 1.f, PalmRgb(0x14161C)); B.Box(.2f, .78f, .5f, .96f, PalmRgb(0xF0F0F0)); }
    if (I == 1) { B.Fill(PalmRgb(0x777B80), PalmRgb(0x5A5E64)); B.Grain(.95f, .03f, 9u); }
    if (I == 2) Motif(B, 0, 0, 1.f, 1u);
    if (I == 3) { B.Fill(PalmRgb(0x2A5A9A), PalmRgb(0x17305A)); Skyline(B, .8f, .4f, PalmRgb(0x4A7ABA), 4u); Head(B, .4f, .5f, .42f, PalmRgb(0x4A2C18), PalmRgb(0xE2AC84), PalmRgb(0x22242A), false); B.Box(0.f, .82f, 1.f, .96f, PalmRgb(0xC8201E)); B.Word(L, TEXT("NEWS"), .05f, .84f, .4f, .94f, PalmRgb(0xF4F1EA)); }
    if (I == 4) { B.Fill(PalmRgb(0x2F9E44), PalmRgb(0x1D6B30)); for (int32 K = 0; K < 6; ++K) B.Box(K / 6.f, 0.f, (K + .5f) / 6.f, 1.f, PalmRgb(0x38AE50, .6f)); B.Ring(.5f, .55f, .2f, .02f, PalmRgb(0xF4F1EA)); B.Line(.5f, 0.f, .5f, 1.f, .02f, PalmRgb(0xF4F1EA)); for (int32 K = 0; K < 7; ++K) { const float X = .12f + K * .13f, Y = .25f + ((K * 5) % 7) * .09f; B.Box(X, Y, X + .03f, Y + .1f, PalmRgb(K & 1 ? 0xC8201E : 0xF4F1EA)); B.Disc(X + .015f, Y - .02f, .025f, .025f, PalmRgb(0x7A4A2A)); } }
    if (I == 5) { B.Fill(PalmRgb(0x050510), PalmRgb(0x10082A)); for (int32 K = 0; K < 26; ++K) B.Disc((K * 37 % 100) * .01f, (K * 61 % 90) * .01f, .008f, .008f, PalmRgb(0xE0E8FF)); for (int32 K = 0; K < 8; ++K) B.Shape({{-1.f, .5f}, {-.6f, -.4f}, {0.f, -.7f}, {.6f, -.4f}, {1.f, .5f}, {.3f, .2f}, {-.3f, .2f}}, .16f + (K % 4) * .22f, .22f + (K / 4) * .2f, .06f, PalmRgb(K / 4 ? 0x3FE8FF : 0xFF3FA0), false); B.Shape({{0.f, -1.f}, {.8f, .7f}, {-.8f, .7f}}, .45f, .86f, .07f, PalmRgb(0xA6CE39), false); B.Line(.45f, .74f, .45f, .55f, .015f, PalmRgb(0xF7D038)); }
    if (I == 6) { B.Fill(PalmRgb(0x43206E), PalmRgb(0xFF5E8A)); for (int32 K = -6; K <= 6; ++K) B.Line(.5f + K * .03f, .5f, .5f + K * .3f, 1.f, .012f, PalmRgb(0x3FE8FF)); for (int32 K = 0; K < 5; ++K) B.Line(0.f, .52f + K * K * .024f, 1.f, .52f + K * K * .024f, .01f, PalmRgb(0x3FE8FF)); Car(B, .5f, .8f, .26f, PalmRgb(0xC8201E)); }
    if (I == 7) { Motif(B, 6, 5, 1.f, 3u); }
    for (float Y = 0.f; Y < 1.f; Y += .042f) B.Box(0.f, Y, 1.f, Y + .014f, PalmRgb(0x000000, .2f));
    B.Corners(.5f);
}

void Cabinet(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const uint32 Body[] = {0x17285C, 0x6E1420, 0x1D5B34}, Trim[] = {0xFF3FA0, 0xF7D038, 0x3FE8FF};
    const TCHAR* const Name[] = {TEXT("STAR RAID"), TEXT("TURBO"), TEXT("REEF")};
    B.Fill(PalmRgb(Body[I]), PalmRgb(0x0B0B10));
    B.Box(.06f, .02f, .94f, .13f, PalmRgb(Trim[I]), PalmRgb(Schemes[I][1]), .01f);
    B.Word(L, Name[I], .1f, .035f, .9f, .115f, PalmRgb(0x101018));
    B.Box(.08f, .16f, .92f, .46f, PalmRgb(0x050508), .02f);
    B.Box(.02f, .5f, .98f, .63f, PalmRgb(0x2A2A32), PalmRgb(0x16161C));
    B.Disc(.22f, .56f, .012f, .02f, PalmRgb(0x0A0A0A)); B.Disc(.22f, .535f, .022f, .022f, PalmRgb(0xC8201E));
    for (int32 K = 0; K < 4; ++K) B.Disc(.5f + K * .12f, .57f - (K & 1) * .02f, .019f, .015f, PalmRgb(K & 1 ? 0xF7D038 : Trim[I]));
    for (const float X : {.36f, .64f}) { B.Box(X - .09f, .72f, X + .09f, .86f, PalmRgb(0x3A3C44), .01f); B.Box(X - .012f, .745f, X + .012f, .775f, PalmRgb(0xFF4A2A)); B.Frame(X - .09f, .72f, X + .09f, .86f, .006f, PalmRgb(0x7C858C), .01f); }
    B.Word(L, TEXT("25c"), .4f, .9f, .6f, .94f, PalmRgb(0xF7D038));
    for (const float X : {.02f, .98f}) B.Line(X, 0.f, X, 1.f, .012f, PalmRgb(Trim[I]));
}

void Flank(FPalmBrush& B, int32 I)
{
    const uint32* const S = Schemes[I ? 4 : 5];
    B.Fill(PalmRgb(S[0]), PalmRgb(S[3]));
    for (int32 K = 0; K < 5; ++K) B.Path({{-.6f, .5f}, {0.f, .1f}, {.2f, -.3f}, {.6f, -.6f}}, .5f, .5f + K * .09f, 1.f, .035f, PalmRgb(K & 1 ? S[1] : S[2]));
    Star(B, .5f, .2f, .13f, PalmRgb(0xF4F1EA), .3f);
}

void Guitar(FPalmBrush& B, int32 I)
{
    const FLinearColor Body = PalmRgb(I ? 0xC8201E : 0xB8652A), Edge = PalmRgb(I ? 0x3A0608 : 0x3A1A08);
    const auto Hips = [&](float Size, const FLinearColor& Ink)
    {
        if (I) B.Shape({{-.3f, -.62f}, {-.12f, -.28f}, {.12f, -.28f}, {.34f, -.56f}, {.42f, -.3f}, {.3f, .1f}, {.5f, .5f}, {.2f, .82f}, {-.2f, .82f}, {-.5f, .5f}, {-.3f, .1f}, {-.42f, -.36f}}, .5f, .76f, Size, Ink);
        else B.Shape({{0.f, -.6f}, {.34f, -.5f}, {.4f, -.2f}, {.3f, .04f}, {.52f, .4f}, {.36f, .76f}, {0.f, .84f}, {-.36f, .76f}, {-.52f, .4f}, {-.3f, .04f}, {-.4f, -.2f}, {-.34f, -.5f}}, .5f, .76f, Size, Ink);
    };
    B.Box(.44f, .1f, .56f, .7f, PalmRgb(0x4A2C18), PalmRgb(0x2E1A0E));
    B.Shape({{-.5f, -.5f}, {.5f, -.62f}, {.42f, .5f}, {-.42f, .5f}}, .5f, .055f, .09f, PalmRgb(0x2A1609), false);
    Hips(.265f, Edge);
    Hips(.25f, Body);
    if (I) { B.Shape({{-.5f, -.2f}, {.2f, -.3f}, {.5f, .5f}, {-.2f, .7f}}, .5f, .78f, .13f, PalmRgb(0xF4F1EA)); for (const float Y : {.72f, .79f}) B.Box(.36f, Y, .64f, Y + .022f, PalmRgb(0x18181C)); }
    else { B.Disc(.5f, .73f, .056f, .056f, PalmRgb(0x140A05)); B.Ring(.5f, .73f, .066f, .008f, PalmRgb(0xE8C98A)); B.Box(.34f, .87f, .66f, .888f, PalmRgb(0x22120A)); }
    for (int32 K = 0; K < 6; ++K) B.Line(.46f + K * .016f, .06f, .455f + K * .018f, I ? .85f : .875f, .0022f, PalmRgb(0xF0EAD8, .8f));
    for (int32 K = 0; K < 9; ++K) B.Line(.44f, .15f + K * .058f - K * K * .002f, .56f, .15f + K * .058f - K * K * .002f, .003f, PalmRgb(0xC9D2D8, .8f));
    B.Path({{-.09f, -.02f}, {-.13f, .06f}, {-.1f, .12f}}, .36f, .82f, .7f, .01f, PalmRgb(0xFFFFFF, .35f));
}

void Duck(FPalmBrush& B)
{
    B.Path({{0.f, 0.f}, {.03f, .05f}, {-.02f, .09f}}, .5f, 0.f, 1.f, .014f, PalmRgb(0x9AA4A8));
    B.Shape({{0.f, -.42f}, {.1f, -.34f}, {.1f, -.16f}, {.22f, 0.f}, {.25f, .2f}, {.12f, .36f}, {-.12f, .36f}, {-.25f, .2f}, {-.22f, 0.f}, {-.1f, -.16f}, {-.1f, -.34f}}, .5f, .52f, 1.f, PalmRgb(0x6E2A0C));
    B.Shape({{0.f, -.4f}, {.075f, -.33f}, {.075f, -.16f}, {.18f, 0.f}, {.2f, .18f}, {.09f, .32f}, {-.09f, .32f}, {-.2f, .18f}, {-.18f, 0.f}, {-.075f, -.16f}, {-.075f, -.33f}}, .49f, .52f, .96f, PalmRgb(0xB9541A));
    B.Shape({{0.f, -.3f}, {.05f, -.1f}, {.1f, .1f}, {.02f, .22f}, {-.08f, .1f}, {-.04f, -.1f}}, .46f, .54f, .8f, PalmRgb(0xE58A35, .75f));
    for (const float X : {.36f, .64f}) B.Line(X, .84f, X + (X < .5f ? -.03f : .03f), .95f, .03f, PalmRgb(0x6E2A0C));
    B.Path({{0.f, 0.f}, {.02f, .1f}, {-.01f, .2f}}, .4f, .5f, .8f, .016f, PalmRgb(0xFFE2B0, .65f));
}

void Mirror(FPalmBrush& B)
{
    B.Fill(PalmRgb(0x7A4A26), PalmRgb(0x4A2A14));
    B.Box(.06f, .08f, .94f, .92f, PalmRgb(0xB9CDD2), PalmRgb(0x5D7680), .02f);
    B.Shape({{-.7f, .9f}, {-.2f, -.9f}, {.05f, -.9f}, {-.45f, .9f}}, .5f, .5f, .46f, PalmRgb(0xFFFFFF, .22f), false);
    B.Shape({{.0f, .9f}, {.5f, -.9f}, {.58f, -.9f}, {.08f, .9f}}, .5f, .5f, .46f, PalmRgb(0xFFFFFF, .16f), false);
    B.Box(.62f, .5f, .9f, .92f, PalmRgb(0x33414A, .6f)); B.Disc(.72f, .52f, .09f, .11f, PalmRgb(0x2A353D, .7f), .02f);
    B.Frame(.06f, .08f, .94f, .92f, .02f, PalmRgb(0xD9A520), .02f);
}

void Board(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    // Boards that stand before a door: chalk on black, or painted.
    const TCHAR* const Heads[] = {TEXT("TODAY"), TEXT("SALE"), TEXT("HOT PIE"), TEXT("LIVE"), TEXT("NOODLES"), TEXT("SURF")};
    const TCHAR* const Feet[] = {TEXT("COFFEE"), TEXT("50% OFF"), TEXT("SOUP"), TEXT("TONIGHT"), TEXT("TAKE OUT"), TEXT("OK!")};
    const uint32 Ground[] = {0x1C2622, 0xC8201E, 0x1C2622, 0x17285C, 0xB3141A, 0x12857F}, Ink[] = {0xF4F1EA, 0xF7D038, 0xF27BA8, 0x3FE8FF, 0xF7D038, 0xF4F1EA};
    B.Fill(PalmRgb(0x9A6236), PalmRgb(0x6A4020));
    B.Box(.07f, .05f, .93f, .95f, PalmRgb(Ground[I]));
    B.Grain(.12f, .1f, uint32(I) + 3u);
    B.Word(L, Heads[I], .14f, .1f, .86f, .3f, PalmRgb(Ink[I]));
    if (I == 0 || I == 2) { B.Shape({{-.6f, -.3f}, {.5f, -.3f}, {.42f, .5f}, {-.5f, .5f}}, .45f, .52f, .15f, PalmRgb(0xF4F1EA)); B.Ring(.66f, .54f, .045f, .016f, PalmRgb(0xF4F1EA)); for (int32 K = 0; K < 3; ++K) B.Path({{0.f, 0.f}, {.03f, -.05f}, {-.02f, -.09f}}, .36f + K * .09f, .46f, 1.f, .01f, PalmRgb(0xF4F1EA, .8f)); }
    else if (I == 5) B.Shape({{0.f, -1.f}, {.24f, -.3f}, {.2f, .7f}, {0.f, 1.f}, {-.2f, .7f}, {-.24f, -.3f}}, .5f, .5f, .17f, PalmRgb(0xF7D038), true, .4f);
    else { Star(B, .5f, .5f, .14f, PalmRgb(Ink[I])); Star(B, .5f, .5f, .07f, PalmRgb(Ground[I])); }
    B.Word(L, Feet[I], .14f, .7f, .86f, .84f, PalmRgb(I & 1 ? 0xF4F1EA : Ink[I]));
}

void Tag(FPalmBrush& B, int32 I)
{
    // Sprayed on a wall: fat letters nobody can read, a wave, a crown, a flamingo.
    const uint32 One[] = {0xFF3FA0, 0x3FE8FF, 0xF7D038, 0xF27BA8}, Two[] = {0x17285C, 0x43206E, 0xC8201E, 0x12857F};
    if (I < 2)
    {
        const FVector2f Words[2][5][4] = {
            {{{-.3f, .5f}, {-.35f, -.45f}, {.1f, -.5f}, {.3f, .4f}}, {{-.25f, .45f}, {-.1f, -.55f}, {.3f, -.4f}, {.2f, .5f}}, {{-.35f, .3f}, {-.2f, -.5f}, {.35f, -.3f}, {.1f, .55f}}, {{-.2f, .5f}, {-.3f, -.35f}, {.25f, -.55f}, {.35f, .35f}}, {{-.3f, .4f}, {-.15f, -.5f}, {.3f, -.45f}, {.25f, .5f}}},
            {{{-.35f, .45f}, {-.2f, -.55f}, {.2f, -.35f}, {.35f, .5f}}, {{-.2f, .55f}, {-.35f, -.3f}, {.3f, -.55f}, {.25f, .35f}}, {{-.3f, .35f}, {-.25f, -.5f}, {.3f, -.5f}, {.3f, .5f}}, {{-.25f, .5f}, {-.1f, -.45f}, {.35f, -.35f}, {.15f, .55f}}, {{-.35f, .4f}, {-.3f, -.55f}, {.25f, -.4f}, {.3f, .45f}}}};
        for (int32 Pass = 0; Pass < 3; ++Pass)
            for (int32 K = 0; K < 5; ++K)
                B.Shape(Words[I][K], .16f + K * .17f + (Pass == 0 ? .015f : 0.f), .52f + (K & 1) * .05f + (Pass == 0 ? .03f : 0.f), Pass == 0 ? .86f : Pass == 1 ? .8f : .64f, PalmRgb(Pass == 0 ? 0x08080C : Pass == 1 ? Two[I] : One[I]));
        for (int32 K = 0; K < 5; ++K) { B.Disc(.16f + K * .17f, .5f, .05f, .09f, PalmRgb(Two[I])); B.Line(.1f + K * .17f, .28f, .15f + K * .17f, .26f, .03f, PalmRgb(0xFFFFFF, .8f)); }
        for (int32 K = 0; K < 4; ++K) B.Line(.2f + K * .19f, .78f, .2f + K * .19f, .9f + (K % 3) * .03f, .012f, PalmRgb(One[I]));
    }
    else if (I == 2)
    {
        B.Path({{-.7f, .3f}, {-.6f, -.35f}, {-.3f, .1f}, {0.f, -.45f}, {.3f, .1f}, {.6f, -.35f}, {.7f, .3f}}, .5f, .5f, .9f, .07f, PalmRgb(One[2]), false, true);
        B.Path({{-1.f, 0.f}, {-.4f, .06f}, {.3f, -.03f}, {1.f, .05f}}, .5f, .86f, .8f, .05f, PalmRgb(Two[2]));
    }
    else
    {
        B.Shape({{-.32f, .05f}, {-.1f, -.16f}, {.22f, -.12f}, {.4f, .06f}, {.12f, .2f}, {-.18f, .2f}}, .52f, .5f, .9f, PalmRgb(One[3]));
        B.Path({{-.26f, .02f}, {-.42f, -.16f}, {-.26f, -.3f}, {-.36f, -.46f}, {-.46f, -.38f}}, .52f, .5f, .9f, .07f, PalmRgb(One[3]));
        B.Shape({{-.44f, -.42f}, {-.56f, -.3f}, {-.5f, -.44f}}, .52f, .5f, .9f, PalmRgb(0x18181C));
        B.Line(.5f, .66f, .5f, .97f, .025f, PalmRgb(Two[3])); B.Line(.55f, .66f, .6f, .8f, .025f, PalmRgb(Two[3])); B.Line(.6f, .8f, .53f, .84f, .025f, PalmRgb(Two[3]));
    }
    // Paint does not lie evenly on a wall.
    B.Grain(.25f, .05f, uint32(I) + 90u);
}

void Tool(FPalmBrush& B, int32 I)
{
    const FLinearColor Iron = PalmRgb(0xAEB8BE), Dark = PalmRgb(0x4A5258), Wood = PalmRgb(0xC08A4A), Red = PalmRgb(0xC8201E), Yellow = PalmRgb(0xF7C020);
    switch (I)
    {
    case 0: B.Line(.5f, .3f, .5f, .95f, .07f, Wood); B.Shape({{-.5f, -.2f}, {.2f, -.24f}, {.5f, -.34f}, {.44f, -.06f}, {.2f, .1f}, {-.5f, .1f}}, .5f, .24f, .6f, Dark, false); B.Line(.24f, .13f, .7f, .1f, .02f, Iron); break;
    case 1: B.Line(.5f, .25f, .5f, .85f, .1f, Iron); for (const float Y : {.17f, .87f}) { B.Disc(.5f, Y, .13f, .12f, Iron); B.Hole(.5f, Y + (Y < .5f ? -.07f : .07f), .06f, .09f); } B.Line(.48f, .3f, .48f, .8f, .02f, PalmRgb(0xE8EEF0)); break;
    case 2: B.Shape({{-.46f, -.12f}, {.46f, -.03f}, {.46f, .05f}, {-.46f, .2f}}, .54f, .45f, .9f, Iron, false); for (int32 K = 0; K < 16; ++K) B.Shape({{0.f, 0.f}, {.03f, .05f}, {.055f, 0.f}}, .16f + K * .05f, .62f - K * .0085f, 1.f, Iron, false); B.Shape({{-.16f, -.2f}, {.1f, -.12f}, {.12f, .16f}, {-.12f, .26f}, {-.22f, .05f}}, .16f, .48f, .8f, Wood); break;
    case 3: B.Path({{-.12f, -.4f}, {-.02f, -.12f}, {.02f, .1f}, {.12f, .42f}}, .5f, .5f, 1.f, .08f, Red); B.Path({{.12f, -.4f}, {.02f, -.12f}, {-.02f, .1f}, {-.12f, .42f}}, .5f, .5f, 1.f, .08f, Red); B.Shape({{-.13f, -.44f}, {0.f, -.5f}, {.13f, -.44f}, {.06f, -.1f}, {-.06f, -.1f}}, .5f, .52f, 1.f, Iron, false); B.Disc(.5f, .42f, .03f, .03f, Dark); break;
    case 4: for (int32 K = 0; K < 3; ++K) { const float X = .24f + K * .26f; B.Box(X - .045f, .08f, X + .045f, .42f, K == 0 ? Red : K == 1 ? Yellow : PalmRgb(0x2460C0), .03f); B.Line(X, .42f, X, .9f, .035f, Iron); } break;
    case 5: B.Shape({{-.42f, -.16f}, {.2f, -.2f}, {.3f, -.06f}, {.12f, .04f}, {.1f, .4f}, {-.12f, .42f}, {-.14f, .06f}, {-.42f, .04f}}, .56f, .4f, .9f, Yellow, false); B.Line(.02f, .35f, .2f, .35f, .035f, Iron); B.Box(.52f, .5f, .66f, .74f, PalmRgb(0x22242A), .02f); break;
    case 6: B.Box(.12f, .08f, .8f, .3f, PalmRgb(0xF2F0E4), PalmRgb(0xC8C2AE), .08f); B.Path({{.36f, -.3f}, {.42f, -.2f}, {.42f, -.08f}, {0.f, -.02f}, {0.f, .12f}}, .5f, .5f, 1.f, .03f, Dark, false); B.Box(.45f, .6f, .55f, .95f, Red, .03f); break;
    default: for (int32 K = 0; K < 4; ++K) B.Ring(.5f, .5f, .22f + K * .055f, .045f, PalmRgb(K & 1 ? 0x2F9E44 : 0x247A36)); B.Line(.5f, .06f, .62f, .1f, .05f, PalmRgb(0xC79A3B)); break;
    }
}

void Fish(FPalmBrush& B, int32 I)
{
    const FLinearColor Back = PalmRgb(I ? 0x1F5F7A : 0x2A6FB0), Belly = PalmRgb(I ? 0xF7D038 : 0xE8EEF0);
    B.Shape({{-.95f, .02f}, {-.6f, -.26f}, {0.f, -.34f}, {.55f, -.16f}, {.8f, -.04f}, {.8f, .06f}, {.5f, .16f}, {0.f, .28f}, {-.6f, .22f}}, .46f, .52f, 1.05f, Back);
    B.Shape({{-.9f, .06f}, {-.5f, .02f}, {.1f, .04f}, {.7f, .02f}, {.45f, .14f}, {0.f, .25f}, {-.55f, .2f}}, .46f, .52f, 1.05f, Belly);
    B.Shape({{.74f, 0.f}, {1.05f, -.4f}, {.98f, 0.f}, {1.05f, .4f}}, .46f, .52f, 1.05f, Back, false);
    B.Shape({{-.35f, -.28f}, {I ? .1f : 0.f, -.52f}, {.45f, -.2f}}, .46f, .52f, 1.05f, PalmRgb(I ? 0x35C4CF : 0x17285C), false);
    B.Disc(.46f - .72f * 1.05f * B.Down() / B.Across(), .5f, .045f, .045f, PalmRgb(0xF7F3E0)); B.Disc(.46f - .72f * 1.05f * B.Down() / B.Across(), .5f, .024f, .024f, PalmRgb(0x0A0A0A));
    if (!I) B.Shape({{-.93f, -.02f}, {-1.28f, -.04f}, {-.93f, .05f}}, .46f, .52f, 1.05f, Back, false);
    for (int32 K = 0; K < 7; ++K) B.Line(.3f + K * .055f, .42f, .29f + K * .055f, .56f, .012f, PalmRgb(0xFFFFFF, .22f));
}

void Flower(FPalmBrush& B, int32 I)
{
    // A bunch as it stands in a bucket: stems and leaves below, heads above.
    const uint32 Heads[] = {0xD0142C, 0xF4F1EA, 0xF7C020, 0xF27BA8, 0xEE7D1E, 0x8A4FD0, 0xF2644C, 0x3E7D32}, Hearts[] = {0x6E0A18, 0xF7D038, 0x5B3620, 0xD8366F, 0x8E2A0A, 0xF7E27A, 0xFFE2C0, 0x6FAE4A};
    FRandomStream Dice(I * 17 + 3);
    for (int32 K = 0; K < 16; ++K) { const float X = Dice.FRandRange(.18f, .82f), Y = Dice.FRandRange(.12f, .5f); B.Path({{0.f, 0.f}, {(X - .5f) * .35f, (Y - 1.f) * .5f}, {X - .5f, Y - 1.f}}, .5f, 1.f, 1.f, .016f, PalmRgb(K & 1 ? 0x2E6B2A : 0x3E8A38)); }
    for (int32 K = 0; K < 22; ++K) { const float X = Dice.FRandRange(.1f, .9f), Y = Dice.FRandRange(.3f, .85f), A = Dice.FRandRange(-1.f, 1.f); B.Shape({{0.f, -1.f}, {.3f, 0.f}, {0.f, 1.f}, {-.3f, 0.f}}, X * .7f + .15f, Y, Dice.FRandRange(.07f, .12f), PalmRgb(K % 3 ? 0x2E6B2A : 0x5B9A40), true, A); }
    const int32 Of = I == 7 ? 0 : 17;
    for (int32 K = 0; K < Of; ++K)
    {
        const float A = K * 2.4f, R = .085f * FMath::Sqrt(float(K)), X = .5f + FMath::Cos(A) * R * 1.12f, Y = .36f + FMath::Sin(A) * R * .82f, Big = Dice.FRandRange(.075f, .1f);
        B.Disc(X + .01f, Y + .018f, Big, Big, PalmRgb(0x0C1A0C, .5f));
        if (I == 1 || I == 2) { for (int32 P = 0; P < 9; ++P) { const float C = P * .698f + K; B.Disc(X + FMath::Cos(C) * Big * .62f, Y + FMath::Sin(C) * Big * .62f, Big * .34f, Big * .34f, PalmRgb(Heads[I])); } B.Disc(X, Y, Big * .4f, Big * .4f, PalmRgb(Hearts[I])); }
        else { B.Disc(X, Y, Big, Big * .92f, PalmRgb(Heads[I])); B.Disc(X - Big * .1f, Y - Big * .15f, Big * .62f, Big * .55f, FMath::Lerp(PalmRgb(Heads[I]), FLinearColor::White, .16f)); B.Path({{-.3f, .1f}, {0.f, -.3f}, {.3f, 0.f}, {.05f, .25f}, {-.1f, 0.f}}, X, Y, Big * 1.3f, .011f, PalmRgb(Hearts[I])); }
    }
    if (I == 7) for (int32 K = 0; K < 11; ++K) { const float A = -2.9f + K * .265f; B.Path({{0.f, 0.f}, {FMath::Cos(A) * .3f, FMath::Sin(A) * .42f}, {FMath::Cos(A) * .5f, FMath::Sin(A) * .42f + .14f}}, .5f, .72f, 1.f, .035f, PalmRgb(K & 1 ? 0x3E8A38 : 0x5BAE4A)); }
}

void Menu(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const uint32 Ground[] = {0x14161A, 0xB3141A, 0x1C2622}, Ink[] = {0xF4F1EA, 0xF7D038, 0xF4F1EA};
    B.Fill(PalmRgb(Ground[I]), FMath::Lerp(PalmRgb(Ground[I]), FLinearColor::Black, .25f));
    B.Word(L, I == 1 ? TEXT("NOODLES") : TEXT("MENU"), .3f, .05f, .7f, .22f, PalmRgb(I == 0 ? 0xFF5A3C : Ink[I]));
    for (int32 C = 0; C < (I == 1 ? 4 : 3); ++C)
    {
        const float X0 = .03f + C * (I == 1 ? .24f : .325f), X1 = X0 + (I == 1 ? .21f : .29f);
        if (I == 1)
        {
            const uint32 Dish[] = {0xD9822B, 0x7BA05B, 0xC8442E, 0xE6C27A};
            B.Box(X0, .28f, X1, .74f, PalmRgb(0xF4E9D0), .02f); B.Disc((X0 + X1) * .5f, .52f, .19f, .16f, PalmRgb(0xF4F1EA)); B.Disc((X0 + X1) * .5f, .52f, .15f, .12f, PalmRgb(Dish[C]));
            for (int32 K = 0; K < 6; ++K) B.Disc((X0 + X1) * .5f + (K % 3 - 1) * .035f, .49f + (K / 3) * .06f, .03f, .022f, PalmRgb(K & 1 ? 0x3E7D32 : 0x8E2A0A));
            Lines(B, X0, X1, .8f, .94f, 2, PalmRgb(0xF7D038), uint32(C));
        }
        else { Lines(B, X0, X1 - .06f, .3f, .92f, 7, PalmRgb(Ink[I], .85f), uint32(C + I * 5)); for (int32 K = 0; K < 7; ++K) B.Box(X1 - .045f, .3f + K * .0886f, X1, .344f + K * .0886f, PalmRgb(0xF5A623)); }
    }
    B.Frame(.008f, .016f, .992f, .984f, .03f, PalmRgb(I == 1 ? 0xD9A520 : 0x9AA4A8));
}

void Neon(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const FLinearColor Pink = PalmRgb(0xFF3FA0), Blue = PalmRgb(0x3FD8FF), Red = PalmRgb(0xFF3A28), Gold = PalmRgb(0xFFB52E), Green = PalmRgb(0x46FF7A), White = PalmRgb(0xFFF0D8);
    const TCHAR* const Text[] = {TEXT("WASH"), TEXT("EAT"), TEXT("VIDEO"), TEXT("CASH"), TEXT("LIQUOR"), TEXT("SHOES"), TEXT("BAIT"), TEXT("BAKERY"), TEXT("RECORDS"), TEXT("BARBER"), TEXT("TOOLS"), TEXT("WOK"), TEXT("ARCADE"), TEXT("TRAVEL"), TEXT("FLOWERS"), TEXT("TV")};
    const FLinearColor Of[] = {Blue, Red, Pink, Gold, Green, Pink, Gold, Gold, Red, Blue, Gold, Red, Blue, White, Pink, Green};
    B.Word(L, Text[I], .3f, .2f, .97f, .8f, Of[I]);
    const FLinearColor Other = I % 3 == 0 ? Pink : I % 3 == 1 ? Blue : Gold;
    constexpr float Pen = .045f;
    switch (I)
    {
    case 0: for (int32 K = 0; K < 5; ++K) B.Ring(.07f + (K * 7 % 5) * .035f, .22f + K * .14f, .06f + (K % 3) * .025f, Pen * .7f, Pink); break;
    case 1: B.Tube({{-.35f, -.2f}, {.1f, -.2f}, {.1f, -.4f}, {.42f, 0.f}, {.1f, .4f}, {.1f, .2f}, {-.35f, .2f}}, .14f, .5f, .7f, Pen, Gold, false, true); break;
    case 2: B.Tube({{-.4f, -.3f}, {.4f, -.3f}, {.4f, .3f}, {-.4f, .3f}}, .14f, .5f, .62f, Pen, Blue, false, true); B.Shape({{-.35f, -.5f}, {.5f, 0.f}, {-.35f, .5f}}, .14f, .5f, .24f, Pink, false); break;
    case 3: B.Ring(.14f, .5f, .3f, Pen, Green); B.Tube({{.3f, -.3f}, {0.f, -.45f}, {-.3f, -.25f}, {.3f, .25f}, {0.f, .45f}, {-.3f, .3f}}, .14f, .5f, .4f, Pen * .8f, Green); break;
    case 4: B.Tube({{-.4f, -.42f}, {.4f, -.42f}, {0.f, .05f}}, .14f, .5f, .8f, Pen, Pink, false, true); B.Line(.14f, .54f, .14f, .86f, Pen, Pink); B.Line(.07f, .87f, .21f, .87f, Pen, Pink); B.Disc(.155f, .27f, .04f, .04f, Red); break;
    case 5: B.Tube({{-.5f, .3f}, {-.45f, -.2f}, {-.2f, .05f}, {.3f, .15f}, {.5f, .3f}}, .14f, .5f, .52f, Pen, Blue, true, true); B.Line(.045f, .62f, .045f, .8f, Pen, Blue); break;
    case 6: B.Tube({{-.5f, 0.f}, {-.1f, -.28f}, {.25f, 0.f}, {.5f, -.25f}, {.5f, .25f}, {.25f, 0.f}, {-.1f, .28f}}, .14f, .5f, .52f, Pen, Blue, true, true); break;
    case 7: B.Tube({{-.5f, .25f}, {-.45f, -.15f}, {0.f, -.35f}, {.45f, -.15f}, {.5f, .25f}}, .14f, .52f, .52f, Pen, Red, true, true); for (int32 K = -1; K < 2; ++K) B.Line(.14f + K * .06f, .4f, .16f + K * .06f, .56f, Pen * .8f, Gold); break;
    case 8: B.Ring(.14f, .5f, .33f, Pen, Blue); B.Ring(.14f, .5f, .2f, Pen * .6f, Blue); B.Disc(.14f, .5f, .07f, .07f, Gold); break;
    case 9: for (int32 K = 0; K < 4; ++K) B.Line(.09f, .36f + K * .14f, .19f, .26f + K * .14f, .06f, K & 1 ? Red : White); B.Tube({{-.18f, -.42f}, {.18f, -.42f}, {.18f, .42f}, {-.18f, .42f}}, .14f, .5f, .8f, Pen * .8f, Blue, false, true); break;
    case 10: B.Tube({{-.08f, .45f}, {-.08f, -.1f}, {-.38f, -.1f}, {-.38f, -.4f}, {.3f, -.4f}, {.42f, -.22f}, {.08f, -.1f}, {.08f, .45f}}, .14f, .5f, .76f, Pen, Red, false, true); break;
    case 11: B.Tube({{-.45f, 0.f}, {.45f, 0.f}, {.25f, .36f}, {-.25f, .36f}}, .14f, .5f, .56f, Pen, Gold, false, true); for (int32 K = -1; K < 2; ++K) B.Tube({{0.f, 0.f}, {.06f, -.12f}, {-.06f, -.24f}, {0.f, -.36f}}, .14f + K * .055f, .46f, .8f, Pen * .7f, White); break;
    case 12: { TArray<FVector2f> At; for (int32 K = 0; K < 10; ++K) { const float A = K * UE_PI / 5.f - UE_PI * .5f, R = K & 1 ? .45f : 1.f; At.Add(FVector2f(FMath::Cos(A) * R, FMath::Sin(A) * R)); } B.Tube(At, .14f, .52f, .36f, Pen, Pink, false, true); break; }
    case 13: B.Tube({{-.5f, .16f}, {.3f, -.1f}, {.5f, -.22f}, {.42f, -.08f}, {-.44f, .26f}}, .14f, .5f, .56f, Pen, Blue, false, true); B.Tube({{.05f, -.02f}, {-.2f, -.42f}, {-.02f, -.4f}, {.22f, -.06f}}, .14f, .5f, .56f, Pen * .8f, Blue, false); break;
    case 14: B.Tube({{0.f, 0.f}, {-.22f, -.12f}, {-.16f, -.38f}, {.1f, -.42f}, {.24f, -.2f}, {.06f, -.12f}, {-.02f, -.26f}}, .14f, .56f, .7f, Pen, Red); B.Tube({{0.f, 0.f}, {.02f, .2f}, {-.03f, .42f}}, .14f, .56f, .7f, Pen, Green); B.Tube({{0.f, .22f}, {.2f, .1f}, {.24f, .22f}, {.02f, .3f}}, .14f, .56f, .7f, Pen * .8f, Green); break;
    default: B.Tube({{-.42f, -.28f}, {.42f, -.28f}, {.42f, .34f}, {-.42f, .34f}}, .14f, .55f, .6f, Pen, Blue, false, true); B.Line(.13f, .36f, .06f, .12f, Pen * .8f, Blue); B.Line(.15f, .36f, .22f, .12f, Pen * .8f, Blue); break;
    }
    B.Line(.33f, .92f, .94f, .92f, Pen * .8f, Other);
}

void Pane(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    // Painted on the glass by hand, gold or white.
    const TCHAR* const Text[] = {TEXT("COIN LAUNDRY"), TEXT("HOT PIE"), TEXT("RENT 2 GET 1"), TEXT("WE BUY GOLD"), TEXT("ICE COLD BEER"), TEXT("50% OFF"), TEXT("LIVE BAIT"), TEXT("FRESH BREAD"), TEXT("LP  TAPES  45s"), TEXT("HAIRCUTS $5"), TEXT("KEYS CUT"), TEXT("TAKE OUT"), TEXT("25c"), TEXT("FLY AWAY"), TEXT("ROSES $3"), TEXT("REPAIRS")};
    const TCHAR* const Small[] = {TEXT("OPEN 24 HRS"), TEXT("COFFEE"), TEXT("NEW"), TEXT("CASH"), TEXT("WINE"), TEXT("SALE"), TEXT("TACKLE"), TEXT("TODAY"), TEXT("HITS"), TEXT("SINCE 1962"), TEXT("PAINT"), TEXT("SOUP"), TEXT("OK!"), TEXT("ISLA SOL"), TEXT("TODAY"), TEXT("RADIO")};
    const FLinearColor Ink = PalmRgb(I % 3 == 0 ? 0xF4F1EA : I % 3 == 1 ? 0xE9C45A : 0xF27B5A), Edge = PalmRgb(0x140C08);
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        const float Off = Pass ? 0.f : .025f;
        B.Word(L, Text[I], .03f + Off * .4f, .1f + Off, .97f + Off * .4f, .58f + Off, Pass ? Ink : Edge);
        B.Word(L, Small[I], .25f + Off * .4f, .68f + Off, .75f + Off * .4f, .9f + Off, Pass ? PalmRgb(0xF4F1EA) : Edge);
    }
    for (const float X : {.02f, .8f}) B.Line(X, .79f, X + .18f, .79f, .03f, Ink);
}

void Small(FPalmBrush& B, int32 I)
{
    const FLinearColor Iron = PalmRgb(0xC9D2D8), Dark = PalmRgb(0x22242A), Gold = PalmRgb(0xE5B53A);
    switch (I)
    {
    case 0: B.Box(.06f, .3f, .94f, .86f, Dark, .06f); B.Box(.06f, .3f, .94f, .44f, Iron); B.Box(.34f, .16f, .66f, .34f, Iron, .04f); B.Disc(.5f, .6f, .24f, .24f, PalmRgb(0x5A6066)); B.Disc(.5f, .6f, .18f, .18f, PalmRgb(0x10202C)); B.Disc(.44f, .54f, .05f, .05f, PalmRgb(0x9FC8E8)); break;
    case 1: B.Box(.38f, .02f, .62f, .98f, PalmRgb(0x4A2A16)); B.Disc(.5f, .5f, .27f, .27f, Gold); B.Disc(.5f, .5f, .21f, .21f, PalmRgb(0xF4F1EA)); B.Line(.5f, .5f, .5f, .36f, .03f, Dark); B.Line(.5f, .5f, .6f, .54f, .03f, Dark); break;
    case 2: B.Disc(.5f, .5f, .46f, .46f, PalmRgb(0x5B3620)); B.Disc(.5f, .5f, .39f, .39f, PalmRgb(0xF4EFDF)); for (int32 K = 0; K < 12; ++K) B.Disc(.5f + FMath::Cos(K * .5236f) * .32f, .5f + FMath::Sin(K * .5236f) * .32f, .022f, .022f, Dark); B.Line(.5f, .5f, .5f, .24f, .035f, Dark); B.Line(.5f, .5f, .68f, .6f, .045f, Dark); break;
    case 3: B.Fill(PalmRgb(0x3A0A2A), PalmRgb(0x22041A)); B.Path({{-.36f, -.4f}, {-.26f, 0.f}, {0.f, .2f}, {.26f, 0.f}, {.36f, -.4f}}, .5f, .5f, 1.f, .045f, Gold); B.Shape({{0.f, -1.f}, {.7f, 0.f}, {0.f, 1.f}, {-.7f, 0.f}}, .5f, .76f, .12f, PalmRgb(0x9FE8FF), false); break;
    case 4: B.Shape({{-.8f, 0.f}, {-.2f, -.5f}, {.6f, -.2f}, {.8f, 0.f}, {.6f, .2f}, {-.2f, .5f}}, .5f, .42f, .42f, PalmRgb(0xEE7D1E)); B.Disc(.3f, .4f, .05f, .05f, Dark); B.Path({{0.f, 0.f}, {.02f, .2f}, {.14f, .24f}, {.16f, .12f}}, .5f, .6f, 1.f, .03f, Iron); break;
    case 5: B.Disc(.42f, .5f, .32f, .32f, Dark); B.Disc(.42f, .5f, .2f, .2f, Iron); B.Disc(.42f, .5f, .08f, .08f, Gold); B.Line(.42f, .5f, .86f, .62f, .06f, Iron); B.Disc(.88f, .64f, .08f, .08f, PalmRgb(0xC8201E)); break;
    case 6: B.Box(.04f, .2f, .96f, .82f, PalmRgb(0x2A2C34), .05f); B.Box(.12f, .28f, .88f, .56f, PalmRgb(0xF7D038)); for (const float X : {.34f, .66f}) { B.Disc(X, .5f, .09f, .09f, PalmRgb(0xF4F1EA)); B.Disc(X, .5f, .035f, .035f, Dark); } break;
    default: for (int32 K = 0; K < 9; ++K) { const float X = .22f + (K % 3) * .27f, Y = .24f + (K / 3) * .26f; B.Disc(X, Y + .02f, .12f, .12f, PalmRgb(0x6A4A10)); B.Disc(X, Y, .12f, .12f, Gold); B.Ring(X, Y, .08f, .015f, PalmRgb(0x9A7420)); } break;
    }
}

void Shoe(FPalmBrush& B, int32 I)
{
    const uint32 Upper[] = {0xD8366F, 0x3E2415, 0xF4F1EA, 0xF4F1EA, 0x12121A, 0xD9A520}, Sole[] = {0x22242A, 0x18100C, 0x2460C0, 0xC8201E, 0x2A1A12, 0x8E4E17};
    const FLinearColor U = PalmRgb(Upper[I]), S = PalmRgb(Sole[I]);
    if (I == 0 || I == 5) { B.Shape({{-.55f, -.38f}, {-.3f, -.1f}, {.1f, .1f}, {.56f, .16f}, {.62f, .28f}, {.1f, .3f}, {-.3f, .12f}, {-.52f, -.05f}}, .5f, .5f, .9f, U); B.Shape({{-.53f, -.05f}, {-.4f, .02f}, {-.47f, .42f}, {-.53f, .42f}}, .5f, .5f, .9f, S, false); B.Line(.45f, .79f, .92f, .79f, .035f, S); }
    else if (I == 4) { B.Shape({{-.5f, -.5f}, {-.14f, -.5f}, {-.1f, 0.f}, {.4f, .12f}, {.56f, .3f}, {-.5f, .3f}}, .5f, .5f, .92f, U); B.Box(.12f, .76f, .9f, .85f, S); B.Box(.12f, .76f, .3f, .94f, S); for (int32 K = 0; K < 4; ++K) B.Line(.38f, .16f + K * .12f, .46f, .13f + K * .12f, .02f, PalmRgb(0xC9D2D8)); }
    else
    {
        B.Shape({{-.55f, -.22f}, {-.3f, -.3f}, {-.1f, -.2f}, {.2f, .06f}, {.55f, .14f}, {.62f, .32f}, {-.55f, .32f}}, .5f, .48f, .92f, U);
        B.Box(.1f, .74f, .93f, .84f, S, .04f);
        B.Path({{-.4f, .12f}, {-.1f, .16f}, {.2f, .1f}}, .5f, .48f, .92f, .045f, S);
        for (int32 K = 0; K < 3; ++K) B.Line(.44f + K * .07f, .34f + K * .08f, .53f + K * .06f, .29f + K * .09f, .022f, S);
        if (I == 3) for (const float X : {.25f, .42f, .66f, .82f}) { B.Disc(X, .91f, .075f, .075f, PalmRgb(0xF5A623)); B.Disc(X, .91f, .025f, .025f, PalmRgb(0x22242A)); }
    }
    B.Path({{-.4f, -.14f}, {-.2f, -.16f}, {0.f, -.04f}}, .5f, .46f, .8f, .02f, PalmRgb(0xFFFFFF, .4f));
}

void Bake(FPalmBrush& B, int32 I)
{
    const FLinearColor Crust = PalmRgb(0x9A5418), Gold = PalmRgb(0xD9923A), Light = PalmRgb(0xF2C878);
    switch (I)
    {
    case 0: B.Shape({{-.7f, .3f}, {-.5f, -.2f}, {0.f, -.42f}, {.5f, -.2f}, {.7f, .3f}, {.42f, .1f}, {0.f, .0f}, {-.42f, .1f}}, .5f, .6f, .95f, Crust); B.Shape({{-.6f, .16f}, {-.42f, -.16f}, {0.f, -.34f}, {.42f, -.16f}, {.6f, .16f}, {.36f, 0.f}, {0.f, -.1f}, {-.36f, 0.f}}, .5f, .58f, .95f, Gold); for (int32 K = -2; K <= 2; ++K) B.Line(.5f + K * .13f, .28f + FMath::Abs(K) * .06f, .5f + K * .11f, .52f + FMath::Abs(K) * .04f, .035f, Crust); break;
    case 1: B.Ring(.5f, .52f, .3f, .24f, Crust); B.Ring(.5f, .5f, .3f, .2f, PalmRgb(0xF27BA8)); for (int32 K = 0; K < 12; ++K) B.Line(.5f + FMath::Cos(K * .55f) * .19f, .5f + FMath::Sin(K * .55f) * .29f, .53f + FMath::Cos(K * .55f) * .19f, .53f + FMath::Sin(K * .55f) * .29f, .035f, PalmRgb(K % 3 == 0 ? 0xF4F1EA : K % 3 == 1 ? 0xF7D038 : 0x35C4CF)); break;
    case 2: B.Path({{0.f, .4f}, {-.34f, -.1f}, {-.2f, -.42f}, {.02f, -.1f}, {.24f, -.42f}, {.36f, -.1f}, {0.f, .4f}}, .5f, .52f, .9f, .15f, Crust); B.Path({{0.f, .4f}, {-.34f, -.1f}, {-.2f, -.42f}, {.02f, -.1f}, {.24f, -.42f}, {.36f, -.1f}, {0.f, .4f}}, .5f, .5f, .9f, .08f, Gold); break;
    case 3: B.Disc(.5f, .62f, .42f, .3f, Crust); B.Disc(.5f, .54f, .4f, .27f, Gold); B.Disc(.42f, .44f, .2f, .1f, Light, .1f); B.Line(.38f, .46f, .62f, .5f, .04f, Crust); break;
    case 4: B.Box(.04f, .35f, .96f, .9f, Gold, Crust, .26f); for (int32 K = 0; K < 5; ++K) B.Line(.18f + K * .15f, .62f, .26f + K * .15f, .44f, .06f, Light); break;
    default: B.Shape({{-.5f, .4f}, {.6f, .4f}, {.6f, -.1f}, {-.5f, .1f}}, .46f, .5f, .9f, PalmRgb(0x5B2A14), false); B.Shape({{-.5f, .1f}, {.6f, -.1f}, {.6f, -.24f}, {-.5f, -.02f}}, .46f, .5f, .9f, PalmRgb(0xF4EDE0), false); B.Shape({{-.5f, .27f}, {.6f, .16f}, {.6f, .1f}, {-.5f, .22f}}, .46f, .5f, .9f, PalmRgb(0xF4EDE0), false); B.Disc(.72f, .2f, .09f, .09f, PalmRgb(0xC8201E)); break;
    }
}

void Radio(FPalmBrush& B, int32 I)
{
    const uint32 Body[] = {0x8E4E17, 0x9AA4A8, 0xC8201E, 0x2A2C34};
    B.Fill(FMath::Lerp(PalmRgb(Body[I]), FLinearColor::White, .12f), PalmRgb(Body[I]));
    if (I & 1) for (const float X : {.2f, .8f}) { B.Disc(X, .56f, .34f, .34f, PalmRgb(0x14161A)); B.Ring(X, .56f, .32f, .04f, PalmRgb(0xC9D2D8)); B.Disc(X, .56f, .12f, .12f, PalmRgb(0x5A6066)); }
    else for (int32 K = 0; K < 9; ++K) B.Line(.07f + K * .045f, .18f, .07f + K * .045f, .84f, .03f, PalmRgb(0x140C08, .7f));
    B.Box(I & 1 ? .38f : .52f, .14f, I & 1 ? .62f : .94f, .42f, PalmRgb(0xF7E9B8), .03f);
    for (int32 K = 0; K < 7; ++K) B.Line((I & 1 ? .4f : .55f) + K * (I & 1 ? .033f : .06f), .2f, (I & 1 ? .4f : .55f) + K * (I & 1 ? .033f : .06f), .3f, .02f, PalmRgb(0x22242A));
    B.Line(I & 1 ? .47f : .7f, .16f, I & 1 ? .47f : .7f, .4f, .035f, PalmRgb(0xC8201E));
    for (int32 K = 0; K < 3; ++K) B.Disc((I & 1 ? .42f : .6f) + K * (I & 1 ? .08f : .13f), .7f, .075f, .075f, PalmRgb(0xD9CDB4));
    B.Frame(.01f, .02f, .99f, .98f, .05f, FMath::Lerp(PalmRgb(Body[I]), FLinearColor::Black, .45f), .06f);
}

void Label(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const uint32 Ground[] = {0xF4EDD8, 0x17285C, 0xC8201E, 0xF7D038, 0x1D5B34, 0xF4F1EA, 0x6E1420, 0xEE7D1E}, Ink[] = {0x6E1420, 0xD9A520, 0xF4F1EA, 0x17285C, 0xF7E9B8, 0x2460C0, 0xD9A520, 0xF4F1EA};
    const TCHAR* const Text[] = {TEXT("WINE"), TEXT("REEF"), TEXT("COLA"), TEXT("EL SOL"), TEXT("CORAL"), TEXT("SOAP"), TEXT("VIVA"), TEXT("PAINT")};
    B.Fill(PalmRgb(Ground[I]), FMath::Lerp(PalmRgb(Ground[I]), FLinearColor::Black, .15f));
    B.Word(L, Text[I], .08f, .4f, .92f, .68f, PalmRgb(Ink[I]));
    if (I % 3 == 0) Star(B, .5f, .22f, .14f, PalmRgb(Ink[I])); else if (I % 3 == 1) B.Disc(.5f, .22f, .13f, .13f, PalmRgb(Ink[I])); else B.Path({{-.4f, 0.f}, {-.2f, -.12f}, {0.f, .05f}, {.2f, -.12f}, {.4f, 0.f}}, .5f, .24f, 1.f, .06f, PalmRgb(Ink[I]));
    for (const float Y : {.04f, .94f}) B.Line(0.f, Y, 1.f, Y, .05f, PalmRgb(Ink[I]));
    B.Line(.2f, .8f, .8f, .8f, .04f, PalmRgb(Ink[I], .7f));
}

void Pack(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    const uint32 One[] = {0xEE7D1E, 0x2460C0, 0xF27BA8, 0x2F9E44, 0xF7D038, 0xC8201E}, Two[] = {0xF7D038, 0xF4F1EA, 0xF4F1EA, 0xF7D038, 0xC8201E, 0xF4F1EA};
    const TCHAR* const Text[] = {TEXT("SUDS"), TEXT("SOAP"), TEXT("NEW"), TEXT("OK!"), TEXT("SUDS"), TEXT("HITS")};
    B.Fill(PalmRgb(One[I]), FMath::Lerp(PalmRgb(One[I]), FLinearColor::Black, .2f));
    if (I & 1) Rays(B, .5f, .45f, PalmRgb(Two[I], .6f), 9, .2f); else { B.Disc(.5f, .45f, .3f, .24f, PalmRgb(Two[I])); B.Ring(.5f, .45f, .33f, .02f, PalmRgb(0xF4F1EA)); }
    B.Shape({{-.5f, -.17f}, {.5f, -.25f}, {.5f, .17f}, {-.5f, .25f}}, .5f, .45f, .62f, PalmRgb(0x17285C), false);
    B.Word(L, Text[I], .1f, .36f, .9f, .54f, PalmRgb(0xF4F1EA), false, -.12f);
    Lines(B, .15f, .85f, .82f, .94f, 2, PalmRgb(0xF4F1EA, .8f), uint32(I));
}

void Door(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    if (I == 0)
    {
        B.Fill(PalmRgb(0x08080C), PalmRgb(0x08080C));
        B.Disc(.5f, .5f, .8f, .36f, PalmRgb(0x40101C, .8f), .3f);
        B.Word(L, TEXT("OPEN"), .14f, .24f, .86f, .76f, PalmRgb(0xFF3A48));
        B.Frame(.05f, .1f, .95f, .9f, .055f, PalmRgb(0x3FA8FF), .3f);
        B.Frame(.05f, .1f, .95f, .9f, .02f, PalmRgb(0xE8F6FF), .3f);
        return;
    }
    if (I > 2)
    {
        // What it costs, by hand on a bright card.
        const TCHAR* const Prices[] = {TEXT("99c"), TEXT("2 FOR $1"), TEXT("$2"), TEXT("$12")};
        B.Fill(PalmRgb(I & 1 ? 0xF7D038 : 0xF4F1EA), PalmRgb(I & 1 ? 0xE9BC2A : 0xDDD6C4));
        B.Word(L, Prices[I - 3], .08f, .14f, .92f, .86f, PalmRgb(I == 4 ? 0x17285C : 0xB3141A), false, I & 1 ? -.05f : .04f);
        return;
    }
    B.Fill(PalmRgb(I == 1 ? 0xC8201E : 0xF4F1EA), PalmRgb(I == 1 ? 0xA01816 : 0xDDD6C4));
    B.Word(L, I == 1 ? TEXT("CLOSED") : TEXT("9 TO 6"), .1f, .26f, .9f, .74f, PalmRgb(I == 1 ? 0xF4F1EA : 0x17285C));
    B.Frame(.02f, .04f, .98f, .96f, .05f, PalmRgb(I == 1 ? 0xF4F1EA : 0x17285C));
}

void Pattern(FPalmBrush& B, int32 I)
{
    switch (I)
    {
    case Checker: B.Fill(PalmRgb(0xEDE6D6), PalmRgb(0xEDE6D6)); for (int32 K = 0; K < 16; ++K) if ((K + K / 4) & 1) B.Box((K % 4) * .25f, (K / 4) * .25f, (K % 4 + 1) * .25f, (K / 4 + 1) * .25f, PalmRgb(0x1C1E24)); B.Grain(.1f, .2f, 1u); break;
    case Subway:
        B.Fill(PalmRgb(0x8E8A80), PalmRgb(0x8E8A80));
        for (int32 Y = 0; Y < 8; ++Y) for (int32 X = -1; X < 4; ++X) { const float X0 = X * .25f + (Y & 1 ? .125f : 0.f); const float K = .92f + FPalmBrush::Noise(X * 3.7f, Y * 5.3f, 4u) * .1f; B.Box(X0 + .006f, Y * .125f + .008f, X0 + .244f, Y * .125f + .117f, PalmRgb(0xF1EEE4) * K + FLinearColor(0.f, 0.f, 0.f, 1.f - K), PalmRgb(0xD5D0C2) * K + FLinearColor(0.f, 0.f, 0.f, 1.f - K), .012f); }
        break;
    case Terrazzo: { B.Fill(PalmRgb(0xD9D0BE), PalmRgb(0xD0C6B2)); const uint32 Chip[] = {0x9C4733, 0x4A5A52, 0xF4F1EA, 0xB08A4A, 0x3A3A40}; FRandomStream Dice(5); for (int32 K = 0; K < 170; ++K) B.Shape({{-1.f, -.3f}, {.2f, -.9f}, {1.f, .1f}, {-.1f, .8f}}, Dice.FRand(), Dice.FRand(), Dice.FRandRange(.009f, .026f), PalmRgb(Chip[K % 5]), false, Dice.FRandRange(0.f, 6.f)); break; }
    case Planks: for (int32 K = 0; K < 5; ++K) { const float Shade = .86f + FPalmBrush::Noise(K * 7.3f, 1.5f, 8u) * .26f; FLinearColor Wood = PalmRgb(0x9A6236) * Shade; Wood.A = 1.f; B.Box(K * .2f, 0.f, (K + 1) * .2f, 1.f, Wood); for (int32 G = 0; G < 5; ++G) { const float X = K * .2f + .03f + G * .035f; B.Path({{0.f, 0.f}, {.008f, .3f}, {-.008f, .7f}, {0.f, 1.f}}, X, 0.f, 1.f, .006f, PalmRgb(0x4A2A14, .5f)); } B.Line(K * .2f, 0.f, K * .2f, 1.f, .014f, PalmRgb(0x24140A)); } B.Grain(.14f, .08f, 3u); break;
    case Pegs: B.Fill(PalmRgb(0xB58A58), PalmRgb(0xA67C4C)); for (int32 K = 0; K < 64; ++K) B.Disc((K % 8 + .5f) / 8.f, (K / 8 + .5f) / 8.f, .014f, .014f, PalmRgb(0x3E2415)); break;
    case Bricks: B.Fill(PalmRgb(0x8E8478), PalmRgb(0x8E8478)); for (int32 Y = 0; Y < 8; ++Y) for (int32 X = -1; X < 4; ++X) { const float X0 = X * .25f + (Y & 1 ? .125f : 0.f), K = .74f + FPalmBrush::Noise(X * 5.1f, Y * 3.3f, 14u) * .42f; FLinearColor Ink = PalmRgb(0xA04A34) * K; Ink.A = 1.f; B.Box(X0 + .006f, Y * .125f + .009f, X0 + .244f, Y * .125f + .116f, Ink); } B.Grain(.2f, .05f, 5u); break;
    case Grille: for (int32 K = -4; K < 8; ++K) { B.Line(K * .25f, 0.f, K * .25f + 1.f, 1.f, .035f, PalmRgb(0x8A9298)); B.Line(K * .25f + 1.f, 0.f, K * .25f, 1.f, .035f, PalmRgb(0x6A7278)); } break;
    case Net: for (int32 K = -8; K < 16; ++K) { B.Path({{0.f, 0.f}, {.5f, .52f}, {1.f, 1.f}}, K * .125f, 0.f, 1.f, .02f, PalmRgb(0x7A8A6A)); B.Path({{1.f, 0.f}, {.5f, .52f}, {0.f, 1.f}}, K * .125f, 0.f, 1.f, .02f, PalmRgb(0x7A8A6A)); } break;
    case Weave: B.Fill(PalmRgb(0x5A3416), PalmRgb(0x5A3416)); for (int32 Y = 0; Y < 8; ++Y) for (int32 X = 0; X < 8; ++X) { const bool bOver = (X + Y) & 1; B.Box(X * .125f + (bOver ? 0.f : .02f), Y * .125f + (bOver ? .02f : 0.f), (X + 1) * .125f - (bOver ? 0.f : .02f), (Y + 1) * .125f - (bOver ? .02f : 0.f), PalmRgb(bOver ? 0xC89A5A : 0xB08246), PalmRgb(bOver ? 0xA87A40 : 0x946A34), .02f); } break;
    default: for (int32 K = 0; K < 8; ++K) { B.Box(K * .125f + .004f, 0.f, (K + 1) * .125f - .004f, 1.f, PalmRgb(K % 3 ? 0xC9A24E : 0xB48E3E)); B.Box(K * .125f + .02f, 0.f, K * .125f + .045f, 1.f, PalmRgb(0xE8CB7E, .7f)); for (int32 N = 0; N < 3; ++N) B.Box(K * .125f, N * .37f + (K * 5 % 7) * .04f, (K + 1) * .125f, N * .37f + (K * 5 % 7) * .04f + .018f, PalmRgb(0x7A5A20)); } break;
    }
}

void Worn(FPalmBrush& B, int32 I)
{
    // 0 upright boards, 1 lying ones, 2 small tiles, 3 plaster, 4 concrete.
    struct FRow { uint32 Ink, Under; int32 Laid; };
    const FRow Rows[Walls] = {{0x8E1B1C, 0x4A1210, 0}, {0x1F4A32, 0x8A7A4A, 0}, {0x202228, 0x5A5E66, 2}, {0x3E2F7E, 0x211A48, 2}, {0x24523A, 0xB8AA88, 0}, {0xDCCFB0, 0xA89878, 3},
        {0xE2E0D6, 0x9A9486, 1}, {0x1E2E5C, 0x8A8E98, 1}, {0x1C7A74, 0xC8BC9C, 0}, {0xD2674A, 0xE6D8C0, 3}, {0x5C6066, 0x3A3C40, 4}, {0x8A4634, 0xB8AE9E, 3}};
    const FRow& R = Rows[I % Walls];
    const FLinearColor Ink = PalmRgb(R.Ink), Under = PalmRgb(R.Under), Dark = FMath::Lerp(Ink, FLinearColor::Black, .55f);
    FRandomStream Dice(I * 7 + 2);
    const auto Tone = [&](float Spread) { const float K = 1.f + Dice.FRandRange(-Spread, Spread); return FLinearColor(FMath::Min(Ink.R * K, 1.f), FMath::Min(Ink.G * K, 1.f), FMath::Min(Ink.B * K, 1.f), 1.f); };
    B.Fill(Ink, Ink);
    if (R.Laid < 2)
        for (int32 K = 0; K < 6; ++K)
        {
            const float A = K / 6.f, C = (K + 1) / 6.f;
            if (R.Laid) { B.Box(0.f, A, 1.f, C, Tone(.09f)); B.Box(0.f, C - .016f, 1.f, C, Dark); B.Box(0.f, A, 1.f, A + .012f, FMath::Lerp(Ink, FLinearColor::White, .2f)); }
            else { B.Box(A, 0.f, C, 1.f, Tone(.09f)); B.Box(C - .016f, 0.f, C, 1.f, Dark); B.Box(A, 0.f, A + .01f, 1.f, FMath::Lerp(Ink, FLinearColor::White, .16f)); }
        }
    else if (R.Laid == 2)
        for (int32 K = 0; K < 64; ++K) { const float X = (K % 8) / 8.f, Y = (K / 8) / 8.f; const FLinearColor Is = Tone(.16f); B.Box(X + .006f, Y + .006f, X + .119f, Y + .119f, FMath::Lerp(Is, FLinearColor::White, .14f), Is, .014f); }
    else
    {
        for (int32 K = 0; K < 3; ++K)
        {
            TArray<FVector2f> Crack;
            FVector2f At(Dice.FRand(), Dice.FRand());
            for (int32 N = 0; N < 7; ++N) { Crack.Add(At); At = At + FVector2f(Dice.FRandRange(-.09f, .09f), Dice.FRandRange(.03f, .12f)); }
            B.Path(Crack, 0.f, 0.f, 1.f, .007f, FLinearColor(Dark.R, Dark.G, Dark.B, .6f), false);
        }
    }
    // Where the paint has come off, along the grain of the wood, and what the rain has drawn down.
    for (int32 K = 0; K < (R.Laid == 2 ? 0 : 16); ++K)
    {
        const float X = Dice.FRand(), Y = Dice.FRand(), Thin = Dice.FRandRange(.003f, .009f), Long = R.Laid < 2 ? Dice.FRandRange(.02f, .09f) : Dice.FRandRange(.008f, .02f), Rx = R.Laid == 1 ? Long : Thin, Ry = R.Laid == 1 ? Thin : Long;
        B.Shape({{-Rx, -Ry * .7f}, {Rx * .4f, -Ry}, {Rx, -Ry * .1f}, {Rx * .5f, Ry * .8f}, {-Rx * .3f, Ry}, {-Rx * .8f, Ry * .2f}}, X, Y, 1.f, FLinearColor(Under.R, Under.G, Under.B, .55f), false);
    }
    for (int32 K = 0; K < 11; ++K) { const float X = Dice.FRand(), Y = Dice.FRand() * .7f, Long = Dice.FRandRange(.12f, .5f); B.Box(X, Y, X + Dice.FRandRange(.008f, .03f), Y + Long, FLinearColor(Dark.R, Dark.G, Dark.B, .30f), FLinearColor(Dark.R, Dark.G, Dark.B, 0.f)); }
    B.Grain(.09f, .11f, uint32(I) + 70u);
    B.Grain(.10f, .02f, uint32(I) + 90u);
}

void Paper(FPalmBrush& B, const FPalmLetters& L, int32 I)
{
    B.Fill(PalmRgb(I == 0 ? 0xDDD8C8 : I == 1 ? 0xF2C6D4 : 0xBFE3E0), PalmRgb(I == 0 ? 0xCFC9B6 : I == 1 ? 0xE9B0C4 : 0xA9D3CF));
    B.Word(L, I == 0 ? TEXT("NEWS") : I == 1 ? TEXT("DISCO") : TEXT("SALE"), .08f, .04f, .92f, .19f, PalmRgb(0x16161A));
    if (I == 0) { B.Box(.08f, .24f, .55f, .56f, PalmRgb(0x6A6A6E)); Skyline(B, .56f, .2f, PalmRgb(0x3A3A40), 9u); B.Box(0.f, .56f, 1.f, 1.f, PalmRgb(0xD6D0BE)); B.Box(.56f, .2f, 1.f, .56f, PalmRgb(0xD8D2C0)); Lines(B, .6f, .92f, .24f, .56f, 8, PalmRgb(0x3A3A40, .75f), 1u); for (int32 C = 0; C < 3; ++C) Lines(B, .08f + C * .29f, .33f + C * .29f, .6f, .96f, 10, PalmRgb(0x3A3A40, .7f), uint32(C + 2)); }
    else { Star(B, .5f, .45f, .16f, PalmRgb(I == 1 ? 0xD8366F : 0x12857F)); Lines(B, .12f, .88f, .7f, .94f, 5, PalmRgb(0x2A2A30, .8f), uint32(I + 8)); }
    B.Grain(.12f, .1f, uint32(I) + 21u);
}
}

FIntRect Cell(EPalmPic Kind, int32 Index)
{
    const int32 K = FMath::Clamp(int32(Kind), 0, Kinds - 1), Of = Groups[K].Many;
    const int32 I = (Index % Of + Of) % Of;
    const FIntRect& R = Plan().At[Plan().First[K] + I];
    PalmShopClose::FCrop Detail;
    if (Plan().bClose && PalmShopClose::Crop(EPalmPic(K), I, Detail))
    {
        // Keep UVs inside a two-pixel border, also at grazing angles.
        return FIntRect(R.Min.X+2,R.Min.Y+2,R.Max.X-2,R.Max.Y-2);
    }
    return R;
}

int32 Many(EPalmPic Kind) { return Groups[FMath::Clamp(int32(Kind), 0, Kinds - 1)].Many; }

FLinearColor Colour(EPalmInk Which) { return PalmRgb(Hexes[int32(Which)]); }

FVector2f Ink(EPalmInk Which, float Light)
{
    const FIntRect Is = Cell(EPalmPic::Inks);
    return FVector2f((Is.Min.X + 2.f + (Is.Width() - 4.f) * FMath::Clamp(Light / 1.3f, 0.f, 1.f)) / Side, (Is.Min.Y + (int32(Which) + .5f) * InkHigh) / Side);
}

TConstArrayView<const TCHAR*> Words() { return AllWords; }

void Palm(FPalmBrush& B, float X, float Y, float Size, const FLinearColor& Ink, float Lean)
{
    B.Path({{0.f, 0.f}, {Lean * .05f, -.35f}, {Lean * .17f, -.72f}, {Lean * .32f, -1.f}}, X, Y, Size, Size * .045f, Ink);
    const float Tx = X + Lean * .32f * Size * B.Down() / B.Across(), Ty = Y - Size;
    for (int32 K = 0; K < 9; ++K)
    {
        const float A = -UE_PI * 1.12f + K * UE_PI * .155f, Cx = FMath::Cos(A), Cy = FMath::Sin(A);
        B.Shape({{0.f, 0.f}, {Cx * .26f - Cy * .035f, Cy * .26f + Cx * .035f - .02f}, {Cx * .5f, Cy * .36f + .13f}, {Cx * .26f + Cy * .035f, Cy * .26f - Cx * .035f - .02f}}, Tx, Ty, Size, Ink);
    }
}

void Inks(FPalmPicture& Into)
{
    const FIntRect Ramps = Cell(EPalmPic::Inks);
    for (int32 I = 0; I < int32(EPalmInk::Inks); ++I)
        for (int32 X = 0; X < Ramps.Width(); ++X)
        {
            const float Light = FMath::Clamp((X - 2.f) / (Ramps.Width() - 4.f), 0.f, 1.f) * 1.3f;
            // Paint that has been in the sun for some years.
            const FLinearColor New = PalmRgb(Hexes[I]);
            const float Grey = New.R * .3f + New.G * .59f + New.B * .11f;
            const FLinearColor Full = FMath::Lerp(New, FLinearColor(Grey, Grey, Grey), .16f), Is = Light <= 1.f ? Full * Light : FMath::Lerp(Full, FLinearColor::White, (Light - 1.f) * 1.6f);
            const FColor Px(uint8(Is.R * 255.f), uint8(Is.G * 255.f), uint8(Is.B * 255.f), 255);
            for (int32 Y = 0; Y < InkHigh; ++Y) Into.Px[(Ramps.Min.Y + I * InkHigh + Y) * Into.Wide + Ramps.Min.X + X] = Px;
        }
}

FIntRect DiscFace()
{
    // Use the gap under the short pictures of the first row. Do not
    // displace a single shop UV or make the atlas a pixel larger.
    static const FIntRect Patch = []()
    {
        const FIntRect& R = FoilArea;
        const FIntRect None(0, 0, 0, 0);
        if (R.Max.X > Side || R.Max.Y > Side) return None;
        for (const FIntRect& Other : Plan().At)
            if (R.Min.X < Other.Max.X && R.Max.X > Other.Min.X &&
                R.Min.Y < Other.Max.Y && R.Max.Y > Other.Min.Y) return None;
        return R;
    }();
    return Patch;
}

static void Pressing(FPalmPicture& Into)
{
    const FIntRect R = DiscFace();
    if (!R.Width()) return;
    // The groove direction is tangential. Change the angular spread with
    // radius to give the two fans a soft curved edge. The face is baked
    // once with the rest of the shop and filtered through the same mips.
    const auto Byte = [](float V)
    {
        return uint8(FMath::Clamp(FMath::RoundToInt(V * 255.f), 0, 255));
    };
    for (int32 J=0; J<R.Height(); ++J)
    {
        for (int32 I=0; I<R.Width(); ++I)
        {
            const float X = (I + .5f) * (2.f/R.Width()) - 1.f;
            const float Y = (J + .5f) * (2.f/R.Height()) - 1.f;
            const float D = FMath::Sqrt(X*X + Y*Y);
            const float Angle = FMath::Atan2(Y,X);
            const float Tilt = Angle + .85f - .175f*D;
            const float U = FMath::Sin(Tilt), V = FMath::Cos(Tilt);
            const float Hue = 17.f*U*V + (D-.6f)*2.3f;
            const float Fan = .33f*FMath::Exp(-8.f*U*U) + .21f*FMath::Exp(-17.f*V*V);
            const float Arc = FMath::Sin(Angle*2.f + .38f);
            const float Flash = .35f*FMath::Exp(-135.f*Arc*Arc);
            float Value = .486f + .16f*FMath::Cos(4.f*Tilt) + .085f*FMath::Sin(6.f*Angle+.6f)
                + .072f*Y + .016f*FMath::Sin(360.f*D) + Flash;
            if (D>.88f) Value *= FMath::Clamp(1.08f - 2.5f*(D-.88f),.65f,1.f);
            if (D<.417f || (D>.921f && D<.933f)) Value *= .76f;
            Into.Px[(R.Min.Y+J)*Into.Wide+R.Min.X+I] = FColor(
                Byte(Value*.96f+Fan*FMath::Sin(Hue)),
                Byte(Value+Fan*FMath::Sin(Hue+2.095f)),
                Byte(Value*1.045f+Fan*FMath::Sin(Hue+4.189f)),255);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_DISC size=%d"), R.Width());
}

void Paint(FPalmPicture& Into, const FPalmLetters& Letters)
{
    Into.Start(Side, Side);
    Inks(Into);
    PalmShopPrints::FSheet Sheet;
    const bool bReady = Sheet.Open();
    PalmShopClose::FPage ClosePage;
    if (bReady && Plan().bClose) ClosePage.Open();
    int32 Detailed = 0;
    PalmShopFinish::FFacing Finish;
    const bool bFinish = Finish.Read();
    int32 Coated=0;
    int32 Copies = 0;
    const auto Printed = [&](EPalmPic Kind, int32 I, const FIntRect& To)
    {
        const auto Tile = [&](int32 X, int32 Y, int32 W, int32 H, int32 Count)
        {
            return I < Count && To.Width() == W && To.Height() == H &&
                Sheet.Put(Into.Px, Into.Wide, To, X + (I % 8) * W, Y + (I / 8) * H);
        };
        switch (Kind)
        {
        case EPalmPic::Cover:  return Tile(0, 0, 128, 128, 24);
        case EPalmPic::Poster: return Tile(0, 384, 128, 192, 8);
        case EPalmPic::Travel: return Tile(0, 576, 128, 192, 4);
        case EPalmPic::Label:  return Sheet.Label(Into.Px, Into.Wide, To, I);
        case EPalmPic::Pack:   return Tile(512, 704, 64, 96, 8);
        case EPalmPic::Board:  return Tile(0, 800, 96, 144, 6);
        case EPalmPic::Paper:  return Tile(576, 800, 96, 128, 3);
        default: return false;
        }
    };
    for (int32 K = 1; K < Kinds; ++K)
        for (int32 I = 0; I < Groups[K].Many; ++I)
        {
            const FIntRect& Slot = Plan().At[Plan().First[K]+I];
            PalmShopClose::FCrop Detail;
            if (bReady && Plan().bClose && PalmShopClose::Crop(EPalmPic(K),I,Detail))
            {
                ClosePage.Copy(Into,Sheet,Detail);
                if (ClosePage.bLoaded) ++Detailed;
                ++Copies;
                continue;
            }
            if (bReady && Printed(EPalmPic(K), I, Slot)) { ++Copies; continue; }
            FPalmBrush B(Into, Slot);
            switch (EPalmPic(K))
            {
            case EPalmPic::Guitar: Guitar(B, I); break;
            case EPalmPic::Cabinet: Cabinet(B, Letters, I); break;
            case EPalmPic::Flank: Flank(B, I); break;
            case EPalmPic::Machine: Machine(B, Letters, I); break;
            case EPalmPic::Travel: Travel(B, Letters, I); break;
            case EPalmPic::Poster: Poster(B, Letters, I); break;
            case EPalmPic::Duck: Duck(B); break;
            case EPalmPic::Mirror: Mirror(B); break;
            case EPalmPic::Board: Board(B, Letters, I); break;
            case EPalmPic::Cover: Cover(B, Letters, I); break;
            case EPalmPic::Tag: Tag(B, I); break;
            case EPalmPic::Tool: Tool(B, I); break;
            case EPalmPic::Flower: Flower(B, I); break;
            case EPalmPic::Menu: Menu(B, Letters, I); break;
            case EPalmPic::Neon: Neon(B, Letters, I); break;
            case EPalmPic::Pattern: Pattern(B, I); break;
            case EPalmPic::Paper: Paper(B, Letters, I); break;
            case EPalmPic::Screen: Screen(B, Letters, I); break;
            case EPalmPic::Shoe: Shoe(B, I); break;
            case EPalmPic::Fish: Fish(B, I); break;
            case EPalmPic::Pack: Pack(B, Letters, I % 6); break;
            case EPalmPic::Pane: Pane(B, Letters, I); break;
            case EPalmPic::Bake: Bake(B, I); break;
            case EPalmPic::Radio: Radio(B, I); break;
            case EPalmPic::Small: Small(B, I); break;
            case EPalmPic::Label: Label(B, Letters, I % 8); break;
            case EPalmPic::Door: Door(B, Letters, I); break;
            case EPalmPic::Worn: Worn(B, I); break;
            default: break;
            }
            if (bFinish && Finish.Finish(Into,Slot,EPalmPic(K),I)) ++Coated;
        }
    Pressing(Into);
    UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_CLOSE placed=%d expected=26 layout=%d"),Detailed,int32(Plan().bClose));
    UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_FINISH coated=%d expected=%d"),Coated,Walls+1);
    UE_LOG(LogTemp, Display, TEXT("PALM_SHOP_PRINT street=%d height=%d/%d"), Copies, Plan().High, Side);
}

namespace
{
// What a room is made of: walls, their lower part, the floor and its other colour, how it is laid (0 squares, 1 boards, 2 large tiles), the colours of the goods on the shelves, how many
// shelves there are, the lamps (0 long tubes, 1 round ones that hang, 2 coloured), whether there is a counter with somebody behind it, and his shirt.
struct FRoomRow { uint32 Wall, Low, Floor, Other; int32 Laid; uint32 Goods[4]; int32 Shelves, Lamps; bool bCounter; uint32 Shirt; };
const FRoomRow Rooms[Trades] = {
    {0xCFE3E4, 0x5E9AA6, 0xD8DCDC, 0x8FA9B0, 0, {0xF2F4F3, 0xE8EEF0, 0xBCC5C9, 0xF2F4F3}, 0, 0, false, 0x2460C0},
    {0xF2D9A8, 0xC8302A, 0xF1EEE4, 0x1C1E24, 0, {0xC8201E, 0xF7D038, 0xC9D2D8, 0xF4F1EA}, 2, 1, true, 0xF4F1EA},
    {0x4A3A7A, 0x2A1E4E, 0x3A3444, 0x2C2836, 2, {0xFF3FA0, 0x3FE8FF, 0xF7D038, 0xF4F1EA}, 6, 0, true, 0xF7D038},
    {0xB8A27A, 0x6A4A2A, 0x7A5A3A, 0x5B4028, 1, {0xD9A520, 0x8E4E17, 0xC9D2D8, 0x2A2C34}, 5, 0, true, 0x3E2415},
    {0xC9A66A, 0x5B3620, 0x6A4628, 0x4A2E1A, 1, {0x1F6B3A, 0x6A3510, 0xBFD9D6, 0xF5A623}, 6, 0, true, 0x1D5B34},
    {0xF2C6D4, 0xD8366F, 0xE8DDE0, 0xC9B4BC, 2, {0xF4F1EA, 0xD8366F, 0x3E2415, 0xF7D038}, 4, 0, true, 0x43206E},
    {0x9CC3C4, 0x2A5E66, 0x8A6A42, 0x6A4E2E, 1, {0xEE7D1E, 0x2A6FB0, 0xF7D038, 0xC8201E}, 5, 0, true, 0x2A5E66},
    {0xF4E2BE, 0xB8753A, 0xC98A5A, 0xA86E42, 2, {0xC9822F, 0x8E4E17, 0xE8B45A, 0xD9A05A}, 5, 1, true, 0xF4F1EA},
    {0x8A3A2A, 0x3A1A18, 0x4A3428, 0x36241A, 1, {0xF2644C, 0x35C4CF, 0xF7D038, 0xF4F1EA}, 5, 1, true, 0x12857F},
    {0xDCE9EE, 0x2460C0, 0xF1EEE4, 0x1C1E24, 0, {0x35C4CF, 0xC8201E, 0xF4F1EA, 0xBFD9D6}, 2, 0, false, 0xF4F1EA},
    {0xD8CDB2, 0x8A6A42, 0x8A8478, 0x757064, 2, {0xEE7D1E, 0x7C858C, 0xC8201E, 0x2460C0}, 6, 0, true, 0xEE7D1E},
    {0xC23A22, 0x6E1420, 0xD8C8A8, 0xB8A684, 0, {0xF7D038, 0xD9A520, 0xF4F1EA, 0x2E8B6B}, 3, 1, true, 0xF4F1EA},
    {0x1C1440, 0x0E0A24, 0x241A44, 0x3A1E5E, 0, {0xFF3FA0, 0x3FE8FF, 0xA6CE39, 0xF7D038}, 0, 2, false, 0x3FE8FF},
    {0xE4EEF2, 0x2A6FB0, 0x4A6A8A, 0x3E5C7A, 2, {0xF4F1EA, 0x74B9E8, 0xF5A623, 0xC8201E}, 3, 0, true, 0x17285C},
    {0xDCE8CE, 0x5B8A4A, 0xB8A88A, 0xA09070, 2, {0xD0142C, 0xF27BA8, 0xF7C020, 0x3E7D32}, 4, 1, true, 0x3E7D32},
    {0xC8C4A4, 0x6A6B42, 0x5A5248, 0x4C453C, 2, {0x2A2C34, 0x8E4E17, 0x7C858C, 0xC9D2D8}, 5, 0, true, 0x7C858C}};

// Goods in a row on a board; Of is how many fit.
void ShelfRow(FPalmBrush& B, const FRoomRow& R, int32 Trade, float X0, float X1, float Y, float High, int32 Of, uint32 Seed)
{
    FRandomStream Dice(int32(Seed) * 13 + Trade * 101 + 1);
    B.Box(X0, Y - High, X1, Y, PalmRgb(0x000000, .32f));
    const float Step = (X1 - X0) / Of;
    for (int32 K = 0; K < Of; ++K)
    {
        const float X = X0 + (K + .5f) * Step, Tall = High * Dice.FRandRange(.55f, .92f);
        const FLinearColor Ink = FMath::Lerp(PalmRgb(R.Goods[Dice.RandRange(0, 3)]), FLinearColor::Black, Dice.FRandRange(0.f, .3f));
        if (Trade == 4 || Trade == 9) { B.Box(X - Step * .3f, Y - Tall * .66f, X + Step * .3f, Y, Ink, .008f); B.Box(X - Step * .11f, Y - Tall, X + Step * .11f, Y - Tall * .6f, Ink); }
        else if (Trade == 7 || Trade == 14) B.Disc(X, Y - Tall * .4f, Step * .52f * B.Across() / B.Down(), Tall * .42f, Ink);
        else B.Box(X - Step * .44f, Y - Tall, X + Step * .44f, Y, Ink, FMath::Lerp(Ink, FLinearColor::Black, .3f));
    }
    B.Box(X0, Y, X1, Y + .012f, PalmRgb(0xD9CDB4)); B.Box(X0, Y + .012f, X1, Y + .024f, PalmRgb(0x000000, .4f));
}
}

void Room(int32 Trade, int32 Wide, TArray<FPalmPicture>& Faces)
{
    const FRoomRow& R = Rooms[(Trade % Trades + Trades) % Trades];
    const FIntRect All(0, 0, Wide, Wide);
    // Painted as one sees them from the street; the side walls run from the window to the far end.
    FPalmPicture Far, SideWall[2], Ceiling, Floor;
    for (FPalmPicture* Each : {&Far, &SideWall[0], &SideWall[1], &Ceiling, &Floor}) Each->Start(Wide, Wide, FColor(0, 0, 0, 255));
    constexpr float Rail = .66f;
    {
        FPalmBrush B(Far, All);
        B.Box(0.f, 0.f, 1.f, Rail, PalmRgb(R.Wall));
        B.Box(0.f, Rail, 1.f, 1.f, PalmRgb(R.Low));
        B.Box(0.f, Rail - .01f, 1.f, Rail + .012f, PalmRgb(0xF4F1EA, .7f));
        B.Box(0.f, .955f, 1.f, 1.f, PalmRgb(0x1A1412, .7f));
        if (Trade == 0) for (int32 K = 0; K < 10; ++K) { const float X = .02f + (K % 5) * .195f, Y = K / 5 ? .22f : .55f; B.Box(X, Y, X + .18f, Y + .3f, PalmRgb(0xE8EDEE), PalmRgb(0xB9C3C8), .01f); B.Disc(X + .09f, Y + .17f, .066f, .066f, PalmRgb(0x7D878C)); B.Disc(X + .09f, Y + .17f, .048f, .048f, PalmRgb(0x1C2C36)); B.Box(X + .015f, Y + .015f, X + .165f, Y + .05f, PalmRgb(0x1F5F7A)); }
        if (Trade == 9) for (int32 K = 0; K < 3; ++K) { const float X = .06f + K * .31f; B.Box(X, .2f, X + .26f, .58f, PalmRgb(0xC2D6DC), PalmRgb(0x6A828C), .01f); B.Frame(X, .2f, X + .26f, .58f, .014f, PalmRgb(0xD9A520)); for (int32 D = 0; D < 5; ++D) for (const float E : {0.f, .26f}) B.Disc(X + E, .22f + D * .085f, .013f, .013f, PalmRgb(0xFFF6DA)); B.Shape({{-.35f, .5f}, {-.3f, -.5f}, {.1f, -.6f}, {.2f, .1f}, {.6f, .15f}, {.6f, .5f}}, X + .13f, .78f, .2f, PalmRgb(0x8E1A1E)); B.Box(X + .115f, .86f, X + .145f, .95f, PalmRgb(0xC9D2D8)); }
        if (Trade == 12) for (int32 K = 0; K < 6; ++K) { const float X = .03f + K * .16f; B.Box(X, .34f, X + .14f, .95f, PalmRgb(K & 1 ? 0x2A1460 : 0x401030), PalmRgb(0x08060F)); B.Box(X + .01f, .36f, X + .13f, .42f, PalmRgb(R.Goods[K % 4])); B.Box(X + .015f, .46f, X + .125f, .62f, FMath::Lerp(PalmRgb(R.Goods[(K + 1) % 4]), FLinearColor::White, .25f), PalmRgb(0x141040)); }
        if (R.Shelves > 0)
        {
            const float X0 = Trade == 9 ? .06f : .08f, High = R.Shelves > 3 ? .1f : .13f;
            for (int32 K = 0; K < FMath::Min(R.Shelves, 4) && Trade != 9; ++K) ShelfRow(B, R, Trade, X0, K < 3 && Trade != 11 ? .7f : .92f, .2f + K * (High + .035f), High, Trade == 4 ? 26 : 17, uint32(K));
        }
        if (Trade != 0 && Trade != 9 && Trade != 12) { B.Box(.77f, .22f, .94f, .95f, PalmRgb(0x3A2A1E), PalmRgb(0x241810)); B.Box(.79f, .25f, .92f, .93f, FMath::Lerp(PalmRgb(R.Low), FLinearColor::Black, .3f)); B.Disc(.81f, .6f, .012f, .012f, PalmRgb(0xD9A520)); }
        if (R.bCounter)
        {
            // Whoever keeps the shop, seen against its light.
            const FLinearColor Shade = PalmRgb(0x1C1714);
            const auto Dim = [&](uint32 Hex) { return FMath::Lerp(PalmRgb(Hex), Shade, .45f); };
            B.Shape({{-1.f, 1.6f}, {-.95f, .82f}, {-.42f, .5f}, {.42f, .5f}, {.95f, .82f}, {1.f, 1.6f}}, .42f, .575f, .085f, Dim(R.Shirt));
            B.Disc(.42f, .585f, .026f, .04f, Dim(Trade & 1 ? 0xA06A48 : 0xC79370), .008f);
            B.Shape({{-.36f, .1f}, {-.4f, -.3f}, {0.f, -.6f}, {.4f, -.3f}, {.36f, .1f}, {.22f, -.16f}, {-.22f, -.16f}}, .42f, .575f, .085f, Dim(Trade % 3 == 0 ? 0x1A120C : Trade % 3 == 1 ? 0x5B3620 : 0x9A8A74));
            B.Box(.1f, .7f, .74f, .73f, PalmRgb(0xE4D8C0)); B.Box(.12f, .73f, .72f, .96f, FMath::Lerp(PalmRgb(R.Low), FLinearColor::White, .12f), FMath::Lerp(PalmRgb(R.Low), FLinearColor::Black, .45f));
            for (int32 K = 1; K < 5; ++K) B.Line(.12f + K * .12f, .74f, .12f + K * .12f, .95f, .006f, PalmRgb(0x000000, .35f));
            B.Box(.56f, .61f, .67f, .7f, PalmRgb(0x4A5258), PalmRgb(0x2A3036), .01f); B.Box(.575f, .57f, .655f, .62f, PalmRgb(0x9FE0C4));
        }
        B.Shade(1.08f, .72f);
        B.Corners(.55f);
    }
    for (int32 S = 0; S < 2; ++S)
    {
        FPalmBrush B(SideWall[S], All);
        B.Box(0.f, 0.f, 1.f, Rail, PalmRgb(R.Wall));
        B.Box(0.f, Rail, 1.f, 1.f, PalmRgb(R.Low));
        B.Box(0.f, .955f, 1.f, 1.f, PalmRgb(0x1A1412, .7f));
        if (Trade == 0 || Trade == 12) for (int32 K = 0; K < 5; ++K) { const float X = .04f + K * .19f; B.Box(X, Trade ? .34f : .5f, X + .17f, .95f, PalmRgb(Trade ? 0x1A1040 : 0xE4EAEB), PalmRgb(Trade ? 0x06040C : 0xAEB8BD)); if (Trade) B.Box(X + .02f, .42f, X + .15f, .6f, PalmRgb(R.Goods[(K + S) % 4]), PalmRgb(0x141040)); else { B.Disc(X + .085f, .74f, .062f, .062f, PalmRgb(0x1C2C36)); } }
        else for (int32 K = 0; K < FMath::Max(R.Shelves, 2); ++K) ShelfRow(B, R, Trade, .06f, .95f, .24f + K * .128f, .1f, Trade == 4 ? 30 : 19, uint32(20 + K + S * 7));
        B.Shade(1.05f, .62f);
        B.Corners(.5f);
    }
    {
        FPalmBrush B(Ceiling, All);
        const FLinearColor Ground = FMath::Lerp(PalmRgb(R.Wall), R.Lamps == 2 ? FLinearColor::Black : FLinearColor::White, .3f);
        B.Fill(Ground, FMath::Lerp(Ground, FLinearColor::Black, .3f));
        for (int32 K = 1; K < 6; ++K) { B.Line(K / 6.f, 0.f, K / 6.f, 1.f, .006f, PalmRgb(0x000000, .25f)); B.Line(0.f, K / 6.f, 1.f, K / 6.f, .006f, PalmRgb(0x000000, .25f)); }
        for (int32 K = 0; K < 6; ++K)
        {
            const float X = K & 1 ? .7f : .3f, Y = .16f + (K / 2) * .33f;
            if (R.Lamps == 1) { B.Disc(X, Y, .13f, .13f, PalmRgb(0xFFE2A8, .5f), .16f); B.Disc(X, Y, .045f, .045f, PalmRgb(0xFFF8E8)); }
            else { const FLinearColor Lamp = R.Lamps == 2 ? PalmRgb(K % 3 == 0 ? 0xFF3FA0 : K % 3 == 1 ? 0x3FE8FF : 0x8A5AFF) : PalmRgb(0xF8FDFF); B.Box(X - .14f, Y - .06f, X + .14f, Y + .06f, FLinearColor(Lamp.R, Lamp.G, Lamp.B, .35f), .05f); B.Box(X - .12f, Y - .035f, X + .12f, Y + .035f, Lamp, .012f); }
        }
    }
    {
        FPalmBrush B(Floor, All);
        B.Fill(PalmRgb(R.Floor), FMath::Lerp(PalmRgb(R.Floor), FLinearColor::Black, .25f));
        const int32 Of = R.Laid == 0 ? 10 : R.Laid == 1 ? 14 : 5;
        for (int32 Y = 0; Y < Of; ++Y)
            for (int32 X = 0; X < Of; ++X)
            {
                if (R.Laid == 0 && ((X + Y) & 1)) B.Box(float(X) / Of, float(Y) / Of, float(X + 1) / Of, float(Y + 1) / Of, PalmRgb(R.Other));
                if (R.Laid == 2) B.Frame(float(X) / Of, float(Y) / Of, float(X + 1) / Of, float(Y + 1) / Of, .008f, PalmRgb(R.Other));
                if (R.Laid == 1 && Y == 0) B.Line(float(X) / Of, 0.f, float(X) / Of, 1.f, .01f, PalmRgb(R.Other));
            }
        // The lamps in the polish.
        for (int32 K = 0; K < 6; ++K) B.Disc(K & 1 ? .7f : .3f, .16f + (K / 2) * .33f, .1f, .13f, PalmRgb(R.Lamps == 2 ? 0x8A5AFF : 0xFFFFFF, .28f), .16f);
        B.Corners(.6f);
    }
    // A cube of the graphics card is seen from its middle, and this one through a pane in its +Y side: so are its faces turned.
    Faces.SetNum(6);
    for (FPalmPicture& Each : Faces) Each.Start(Wide, Wide, FColor(0, 0, 0, 255));
    for (int32 Y = 0; Y < Wide; ++Y)
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 To = Y * Wide + X, Mirrored = Wide - 1 - X;
            Faces[0].Px[To] = SideWall[0].Px[X * Wide + Y];
            Faces[1].Px[To] = SideWall[1].Px[Mirrored * Wide + Y];
            Faces[3].Px[To] = Far.Px[Y * Wide + Mirrored];
            Faces[4].Px[To] = Ceiling.Px[Y * Wide + Mirrored];
            Faces[5].Px[To] = Floor.Px[Y * Wide + X];
        }
}
}
