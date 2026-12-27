#include "PalmFrontArt.h"

#include "PalmShopArt.h"
#include "PalmCoastSurface.h"
#include "Async/ParallelFor.h"

namespace PalmFrontArt
{
namespace
{
const TCHAR* const AllWords[] = {
    TEXT("HOTEL CORALINA"), TEXT("HERON ROOMS"), TEXT("SOL Y SOMBRA CAFE"), TEXT("TIDEWATER APTS"), TEXT("MARISOL TRAVEL"), TEXT("CORAL ROSE BOUTIQUE"), TEXT("STARFALL DANCE"),
    TEXT("SEAGRAPE REALTY"), TEXT("TRADEWIND CLINIC"), TEXT("COQUINA HARDWARE"), TEXT("NEPTUNE DRY CLEAN"), TEXT("CASA MARLENA"), TEXT("SUNDIAL GALLERY"), TEXT("PALOMA TAILOR"),
    TEXT("EGRET BOOKS"), TEXT("SEVEN PALMS LAUNDRY"), TEXT("MANGO LANE DINER"), TEXT("FLAMENCO SHOES"), TEXT("VELVET KEY LOUNGE"), TEXT("ORCHID HAIR SALON"), TEXT("CORMORANT MARINE"),
    TEXT("BAYFRONT LAW OFFICE"), TEXT("HOTEL MAREA"), TEXT("GARDENIA ROOMS"), TEXT("PIER NINE SEAFOOD"), TEXT("SANDPIPER TICKETS"), TEXT("LUMINA LAMPS"), TEXT("INDIGO PRINTS"),
    TEXT("OPEN"), TEXT("VACANCY"), TEXT("ROOMS"), TEXT("BY THE WEEK"), TEXT("NO"), TEXT("PARKING"), TEXT("MENU"), TEXT("DANGER"), TEXT("1407"), TEXT("218"), TEXT("1532"), TEXT("960"), TEXT("LOST CAT"),
    TEXT("CAFE"), TEXT("SALE"), TEXT("WALK IN")};
static_assert(UE_ARRAY_COUNT(AllWords) >= Names);

// A point of a surface: its colour, how far it stands out in cm, how smooth and how much of a metal it is, how much of the sky gets there, and whether there is anything at all.
struct FDot { FLinearColor Ink = FLinearColor::White; float Up = 0.f, Gloss = .15f, Metal = 0.f, Sky = 1.f, Open = 1.f; };

float Chance(int32 X, int32 Y, uint32 Seed)
{
    uint32 N = uint32(X) * 374761393u + uint32(Y) * 668265263u + Seed * 2246822519u;
    N = (N ^ (N >> 13)) * 1274126177u;
    return float((N ^ (N >> 16)) & 0xffffu) / 65535.f;
}
int32 Round(int32 I, int32 Of) { return (I % Of + Of) % Of; }
// Soft spots, so many of them to the metre each way, that go on where the metre begins anew.
float Spots(float X, float Y, int32 Wide, int32 High, uint32 Seed)
{
    X *= Wide; Y *= High;
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const float Fx = X - Ix, Fy = Y - Iy, Sx = Fx * Fx * (3.f - 2.f * Fx), Sy = Fy * Fy * (3.f - 2.f * Fy);
    const auto At = [&](int32 Px, int32 Py) { return Chance(Round(Px, Wide), Round(Py, High), Seed); };
    return FMath::Lerp(FMath::Lerp(At(Ix, Iy), At(Ix + 1, Iy), Sx), FMath::Lerp(At(Ix, Iy + 1), At(Ix + 1, Iy + 1), Sx), Sy);
}
float Clouds(float X, float Y, int32 Of, uint32 Seed) { return Spots(X, Y, Of, Of, Seed) * .5f + Spots(X, Y, Of * 2, Of * 2, Seed + 3u) * .3f + Spots(X, Y, Of * 4, Of * 4, Seed + 5u) * .2f; }
float Whole(float Is, int32& Which) { Which = FMath::FloorToInt32(Is); return Is - Which; }
FLinearColor Times(const FLinearColor& Ink, float By) { return FLinearColor(Ink.R * By, Ink.G * By, Ink.B * By, 1.f); }

FDot Plaster(uint32 Hex, float X, float Y, uint32 Seed)
{
    FDot Is;
    const float Trowel = Spots(X + .05f * Spots(X, Y, 4, 4, Seed), Y, 5, 18, Seed + 1u), Grit = Spots(X, Y, 90, 90, Seed + 2u), Crack = FMath::Abs(Clouds(X, Y, 3, Seed + 9u) - .5f);
    Is.Up = .16f * Trowel + .07f * Grit + .05f * Spots(X, Y, 44, 44, Seed + 6u);
    Is.Ink = Times(PalmRgb(Hex), .90f + .09f * Clouds(X, Y, 2, Seed + 4u) + .035f * Trowel + .03f * (Grit - .5f));
    if (Crack < .0035f && Spots(X, Y, 3, 3, Seed + 11u) > .66f) { Is.Ink = Times(Is.Ink, .88f); Is.Up -= .04f; }
    Is.Gloss = .10f + .10f * Trowel;
    return Is;
}

FDot Glazed(uint32 Hex, float X, float Y, uint32 Seed)
{
    FDot Is;
    int32 Kx, Ky;
    const float Fx = Whole(X * 10.f, Kx), Fy = Whole(Y * 10.f, Ky), Edge = FMath::Min(FMath::Min(Fx, 1.f - Fx), FMath::Min(Fy, 1.f - Fy)) * 10.f;
    Kx = Round(Kx, 10); Ky = Round(Ky, 10);
    if (Edge < .28f)
    {
        Is.Ink = Times(PalmRgb(0xB4AE9E), .62f + .2f * Spots(X, Y, 60, 60, Seed));
        Is.Gloss = .08f;
        Is.Sky = .75f;
        return Is;
    }
    const float In = FMath::Clamp((Edge - .28f) / .7f, 0.f, 1.f), Own = Chance(Kx, Ky, Seed);
    // No two lie quite flat, and that is what one sees when the light runs over them.
    Is.Up = .05f + .24f * FMath::Sin(In * UE_HALF_PI) + (Fx - .5f) * (Chance(Kx, Ky, Seed + 1u) - .5f) * .16f + (Fy - .5f) * (Chance(Kx, Ky, Seed + 2u) - .5f) * .16f;
    Is.Ink = Times(PalmRgb(Hex), (.88f + .20f * Own) * FMath::Lerp(.80f, 1.f, In) + .05f * (Spots(X, Y, 30, 30, Seed + 3u) - .5f));
    Is.Gloss = Own > .965f ? .5f : .88f;
    return Is;
}

FDot Blocks(uint32 Hex, float X, float Y, float Across, float Down, float Joint, bool bShell, uint32 Seed)
{
    FDot Is;
    int32 Kx, Ky;
    const float Fy = Whole(Y * Down, Ky), Fx = Whole(X * Across + (Ky & 1 ? .5f : 0.f), Kx);
    Kx = Round(Kx, FMath::RoundToInt32(Across)); Ky = Round(Ky, FMath::RoundToInt32(Down));
    const float Edge = FMath::Min(FMath::Min(Fx, 1.f - Fx) * 100.f / Across, FMath::Min(Fy, 1.f - Fy) * 100.f / Down) + .25f * Spots(X, Y, 40, 40, Seed + 8u), Own = Chance(Kx, Ky, Seed);
    if (Edge < Joint)
    {
        Is.Ink = Times(PalmRgb(bShell ? 0xA79A82 : 0x9A948A), .72f + .2f * Spots(X, Y, 50, 50, Seed));
        Is.Gloss = .06f;
        Is.Sky = .6f;
        return Is;
    }
    const float In = FMath::Clamp((Edge - Joint) / .8f, 0.f, 1.f), Rough = Clouds(X, Y, bShell ? 14 : 24, Seed + 1u);
    Is.Up = (bShell ? .55f : .5f) * In + (bShell ? .5f : .22f) * Rough;
    Is.Ink = Times(PalmRgb(Hex), .80f + .20f * Own + .22f * (Rough - .5f));
    if (bShell)
    {
        // Holes where shells were.
        const float Hole = Spots(X, Y, 30, 30, Seed + 2u) * .7f + Spots(X, Y, 62, 62, Seed + 4u) * .3f;
        if (Hole < .28f) { const float Deep = FMath::Min((.28f - Hole) * 7.f, 1.f); Is.Up -= .4f * Deep; Is.Ink = Times(Is.Ink, 1.f - .22f * Deep); Is.Sky = 1.f - .35f * Deep; }
    }
    Is.Gloss = bShell ? .08f : .12f;
    return Is;
}

// Chips no larger than a finger nail in the colours of sand and pebbles; now and then one is of brick.
FDot Terrazzo(uint32 Hex, TConstArrayView<uint32> Chips, float X, float Y, uint32 Seed)
{
    FDot Is;
    constexpr int32 Of = 74;
    const int32 Ix = FMath::FloorToInt32(X * Of), Iy = FMath::FloorToInt32(Y * Of);
    float First = 9.f, Second = 9.f;
    int32 Who = 0;
    for (int32 K = 0; K < 9; ++K)
    {
        const int32 Px = Ix + K % 3 - 1, Py = Iy + K / 3 - 1, Rx = Round(Px, Of), Ry = Round(Py, Of);
        const float Dx = Px + Chance(Rx, Ry, Seed) - X * Of, Dy = Py + Chance(Rx, Ry, Seed + 1u) - Y * Of, D = FMath::Sqrt(Dx * Dx + Dy * Dy);
        if (D < First) { Second = First; First = D; Who = Ry * Of + Rx; } else Second = FMath::Min(Second, D);
    }
    const bool bChip = Second - First > .16f && Chance(Who, 7, Seed) > .3f;
    const float Luck = Chance(Who, 3, Seed);
    const FLinearColor Ground = PalmRgb(Hex);
    Is.Ink = Times(bChip ? FMath::Lerp(Ground, PalmRgb(Luck < .07f ? Chips[0] : Chips[1 + int32(Luck * 255.f) % (Chips.Num() - 1)]), .62f) : Ground, .90f + .07f * Spots(X, Y, 9, 9, Seed) + .06f * Clouds(X, Y, 2, Seed + 5u));
    Is.Up = bChip ? .006f : 0.f;
    Is.Gloss = .74f + (bChip ? .08f : 0.f);
    return Is;
}

FDot Planks(uint32 Hex, bool bPainted, float X, float Y, uint32 Seed)
{
    FDot Is;
    int32 K;
    const float F = Whole(X * 8.f, K), Edge = FMath::Min(F, 1.f - F) * 12.5f;
    K = Round(K, 8);
    const float Way = Spots(X, Y + Chance(K, 1, Seed), 8, 3, Seed + 4u) * .06f, Grain = Spots(X + Way, Y + Chance(K, 2, Seed), 96, 3, Seed) * .6f + Spots(X + Way, Y, 200, 7, Seed + 1u) * .4f;
    const float Groove = FMath::Clamp((Edge - .15f) / .55f, 0.f, 1.f);
    Is.Up = .55f * Groove + (bPainted ? .05f : .10f) * Grain;
    Is.Ink = Times(PalmRgb(Hex), (.82f + .22f * Chance(K, 5, Seed) + (bPainted ? .06f : .42f) * (Grain - .5f)) * FMath::Lerp(.35f, 1.f, Groove));
    if (bPainted && Spots(X, Y, 14, 5, Seed + 6u) * .6f + Grain * .4f > .80f) { Is.Ink = Times(PalmRgb(0x8C7B62), .8f + .3f * Grain); Is.Up -= .05f; }
    Is.Gloss = bPainted ? .42f : .34f + .2f * Grain;
    Is.Sky = FMath::Lerp(.4f, 1.f, Groove);
    return Is;
}

FDot Cast(uint32 Hex, float X, float Y, uint32 Seed)
{
    FDot Is;
    const float Cloud = Clouds(X, Y, 3, Seed), Pin = Spots(X, Y, 34, 34, Seed + 3u) * .5f + Spots(X, Y, 80, 80, Seed + 4u) * .5f;
    Is.Up = .10f * Clouds(X, Y, 18, Seed + 1u);
    Is.Ink = Times(PalmRgb(Hex), .80f + .32f * Cloud + .05f * (Spots(X, Y, 110, 110, Seed + 2u) - .5f));
    if (Pin < .20f) { Is.Up -= .22f; Is.Ink = Times(Is.Ink, .66f); Is.Sky = .6f; }
    const float Board = FMath::Abs(FMath::Frac(Y * 4.f + .5f) - .5f) * 25.f;
    if (Board < .3f) { Is.Up += .08f; Is.Ink = Times(Is.Ink, .90f); }
    Is.Gloss = .10f + .16f * Cloud;
    return Is;
}

FDot Rolled(uint32 Hex, float X, float Y, uint32 Seed)
{
    FDot Is;
    int32 K;
    const float F = Whole(Y * 10.f, K), Dirt = Spots(X, Y, 26, 4, Seed) * .6f + Clouds(X, Y, 5, Seed + 1u) * .4f;
    Is.Up = 1.15f * FMath::Pow(FMath::Sin(F * UE_PI), .6f);
    const float Joint = FMath::Clamp(FMath::Min(F, 1.f - F) * 9.f, 0.f, 1.f);
    Is.Ink = Times(PalmRgb(Hex), (.78f + .28f * Dirt) * FMath::Lerp(.38f, 1.f, Joint));
    // Rust, but no more than a breath of it: this metre comes again and again on a wide door.
    Is.Ink = FMath::Lerp(Is.Ink, Times(PalmRgb(0x7A4A2C), .9f), .3f * FMath::Clamp((Clouds(X, Y, 9, Seed + 7u) - .62f) * 5.f, 0.f, 1.f));
    Is.Gloss = .30f + .22f * Dirt;
    Is.Sky = FMath::Lerp(.45f, 1.f, Joint);
    return Is;
}

FDot Canvas(uint32 One, uint32 Other, float X, float Y, uint32 Seed)
{
    FDot Is;
    const bool bOne = (Round(FMath::FloorToInt32(X * 8.f), 8) & 1) == 0;
    const float Seam = FMath::Abs(FMath::Frac(X * 8.f + .5f) - .5f) * 12.5f, Wet = Spots(X, Y, 7, 2, Seed) * .6f + Clouds(X, Y, 6, Seed + 1u) * .4f;
    const int32 Tx = FMath::FloorToInt32(X * 120.f), Ty = FMath::FloorToInt32(Y * 120.f);
    Is.Up = (((Tx + Ty) & 1) ? .02f : 0.f) + (Seam < .5f ? .05f : 0.f) + .12f * Spots(X, Y, 6, 3, Seed + 4u);
    Is.Ink = Times(PalmRgb(bOne ? One : Other), .84f + .18f * Wet + (((Tx + Ty) & 1) ? .025f : 0.f));
    Is.Gloss = .07f;
    return Is;
}

FDot Blades(uint32 Hex, float Pitch, float Out, float Metal, float X, float Y, uint32 Seed)
{
    FDot Is;
    int32 K;
    const float F = Whole(Y * Pitch, K), Dirt = Clouds(X, Y, 4, Seed);
    // Each leans over the one below, and it is dark in between.
    Is.Up = Out * (F < .78f ? 1.f - F * .7f : 0.f);
    Is.Sky = F < .78f ? 1.f - F * .35f : .25f;
    Is.Ink = Times(PalmRgb(Hex), (F < .78f ? 1.f - F * .22f : .22f) * (.84f + .2f * Dirt));
    Is.Gloss = F < .78f ? .45f : .05f;
    Is.Metal = F < .78f ? Metal : 0.f;
    return Is;
}

FDot Fluted(uint32 Hex, float X, float Y, uint32 Seed)
{
    FDot Is = Plaster(Hex, X, Y, Seed);
    const float F = FMath::Frac(X * 10.f) * 2.f - 1.f, Round = FMath::Sqrt(FMath::Max(1.f - F * F * .96f, 0.f));
    Is.Up += 3.2f * Round;
    Is.Sky = FMath::Lerp(.42f, 1.f, Round);
    Is.Ink = Times(Is.Ink, FMath::Lerp(.74f, 1.f, Round));
    return Is;
}

// Blocks of cast stone with a ring and four leaves in each, as walls that the wind may pass.
FDot Pierced(float X, float Y, uint32 Seed)
{
    FDot Is = Cast(0xDCD6C6, X, Y, Seed);
    const float U = FMath::Frac(X * 4.f) * 2.f - 1.f, V = FMath::Frac(Y * 4.f) * 2.f - 1.f, R = FMath::Sqrt(U * U + V * V), Edge = 1.f - FMath::Max(FMath::Abs(U), FMath::Abs(V));
    const float Cross = FMath::Min(FMath::Abs(U - V), FMath::Abs(U + V)) * .707f;
    const float Solid = FMath::Max(FMath::Max(.16f - Edge, .11f - FMath::Abs(R - .62f)), R < .7f ? .085f - Cross : -1.f);
    Is.Open = Solid > 0.f ? 1.f : 0.f;
    Is.Up += 1.4f * FMath::Clamp(Solid * 14.f, 0.f, 1.f);
    Is.Gloss = .12f;
    return Is;
}

FDot Dot(EPalmSkin Skin, float X, float Y)
{
    const uint32 Seed = uint32(Skin) * 131u + 17u;
    static const uint32 Pale[] = {0xA8705A, 0xE9E3D4, 0xA79F90, 0xD9CCB2, 0x8C867A}, Deep[] = {0x9A6552, 0xA39C8C, 0x5E5B56, 0x857D70, 0x4A4A4C};
    switch (Skin)
    {
    case EPalmSkin::Cream: return Plaster(0xEBDDBF, X, Y, Seed);
    case EPalmSkin::Pink: return Plaster(0xEBA9A6, X, Y, Seed);
    case EPalmSkin::Mint: return Plaster(0xA5D6C0, X, Y, Seed);
    case EPalmSkin::Sky: return Plaster(0x9CC8DA, X, Y, Seed);
    case EPalmSkin::Butter: return Plaster(0xF0CF7C, X, Y, Seed);
    case EPalmSkin::Peach: return Plaster(0xF0B486, X, Y, Seed);
    case EPalmSkin::White: return Plaster(0xECE8DE, X, Y, Seed);
    case EPalmSkin::Grey: return Plaster(0x8E9496, X, Y, Seed);
    case EPalmSkin::TealTile: return Glazed(0x17807F, X, Y, Seed);
    case EPalmSkin::MilkTile: return Glazed(0xE9E4D3, X, Y, Seed);
    case EPalmSkin::CoralTile: return Glazed(0xD9604A, X, Y, Seed);
    case EPalmSkin::NavyTile: return Glazed(0x1D3566, X, Y, Seed);
    case EPalmSkin::GoldTile: return Glazed(0xD9A13A, X, Y, Seed);
    case EPalmSkin::JetTile: return Glazed(0x1D1E24, X, Y, Seed);
    case EPalmSkin::ShellStone: return Blocks(0xD9C9A4, X, Y, 2.f, 4.f, .55f, true, Seed);
    case EPalmSkin::RoseStone: return Blocks(0xD3A58C, X, Y, 2.f, 4.f, .55f, true, Seed);
    case EPalmSkin::Chips: return Terrazzo(0xCFC6B4, Pale, X, Y, Seed);
    case EPalmSkin::DarkChips: return Terrazzo(0x57575A, Deep, X, Y, Seed);
    case EPalmSkin::Walnut: return Planks(0x6B4226, false, X, Y, Seed);
    case EPalmSkin::Teak: return Planks(0xA9713C, false, X, Y, Seed);
    case EPalmSkin::BluePlank: return Planks(0x2F7C93, true, X, Y, Seed);
    case EPalmSkin::Cast: return Cast(0xA9A598, X, Y, Seed);
    case EPalmSkin::DarkCast: return Cast(0x6F6C66, X, Y, Seed);
    case EPalmSkin::Brick: return Blocks(0xA4523A, X, Y, 5.f, 14.f, .45f, false, Seed);
    case EPalmSkin::PaleBrick: return Blocks(0xDAD2C2, X, Y, 5.f, 14.f, .45f, false, Seed);
    case EPalmSkin::Shutter: return Rolled(0x9BA3A6, X, Y, Seed);
    case EPalmSkin::GreenShutter: return Rolled(0x3E7F6E, X, Y, Seed);
    case EPalmSkin::CoralShutter: return Rolled(0xC96450, X, Y, Seed);
    case EPalmSkin::RedCloth: return Canvas(0xC23A30, 0xF1E9D8, X, Y, Seed);
    case EPalmSkin::GreenCloth: return Canvas(0x2B7352, 0xEDE4CC, X, Y, Seed);
    case EPalmSkin::NavyCloth: return Canvas(0x24407A, 0xF0EDE4, X, Y, Seed);
    case EPalmSkin::GoldCloth: return Canvas(0xE3A62E, 0xF5EFDD, X, Y, Seed);
    case EPalmSkin::TealCloth: return Canvas(0x1C8E92, 0xF0E3CB, X, Y, Seed);
    case EPalmSkin::WineCloth: return Canvas(0x7A2436, 0x7A2436, X, Y, Seed);
    case EPalmSkin::Louvre: return Blades(0xA9AFB0, 20.f, 1.6f, .85f, X, Y, Seed);
    case EPalmSkin::Slats: return Blades(0xE6E2D6, 18.f, 1.4f, 0.f, X, Y, Seed);
    case EPalmSkin::Blind: return Blades(0xE9DDC2, 26.f, .9f, 0.f, X, Y, Seed);
    case EPalmSkin::Flutes: return Fluted(0xEDE4CF, X, Y, Seed);
    case EPalmSkin::PinkFlutes: return Fluted(0xE79C9A, X, Y, Seed);
    default: return Pierced(X, Y, Seed);
    }
}

FIntRect Place(EPalmPlate Plate)
{
    const int32 K = int32(Plate);
    if (K < 6) return FIntRect((K + 1) * Unit, 0, (K + 2) * Unit, Unit * 2);
    const auto Quarter = [](int32 X, int32 Y, int32 Q) { return FIntRect(X + (Q & 1) * Unit / 2, Y + (Q >> 1) * Unit / 2, X + (Q & 1) * Unit / 2 + Unit / 2, Y + (Q >> 1) * Unit / 2 + Unit / 2); };
    if (K < int32(EPalmPlate::Leaves)) { const int32 Q = K - 6; return Q < 8 ? Quarter(7 * Unit, (Q / 4) * Unit, Q % 4) : Quarter(4 * Unit, 7 * Unit, Q - 8); }
    if (Plate == EPalmPlate::Hazard) return Quarter(4 * Unit, 7 * Unit, 1);
    if (Plate == EPalmPlate::Dial) return Quarter(4 * Unit, 7 * Unit, 2);
    if (Plate == EPalmPlate::Cat) return Quarter(4 * Unit, 7 * Unit, 3);
    const int32 Col = Plate == EPalmPlate::Number ? 3 : K - int32(EPalmPlate::Leaves);
    return FIntRect(Col * Unit, 7 * Unit, (Col + 1) * Unit, 8 * Unit);
}

// How far everything on the picture stands out, for the light on it.
struct FRelief
{
    TArray<float>& Up;
    FPalmPicture& Shine;
    FIntRect Cell;

    // A field that stands out, or lies back where High is below 0, with an edge that slopes over so many points. Places as FPalmBrush has them, from 0 to 1.
    void Raise(float X0, float Y0, float X1, float Y1, float High, float Slope = 3.f)
    {
        const float W = float(Cell.Width()), H = float(Cell.Height());
        for (int32 Y = FMath::FloorToInt32(Y0 * H); Y < FMath::Min(FMath::CeilToInt32(Y1 * H), Cell.Height()); ++Y)
            for (int32 X = FMath::FloorToInt32(X0 * W); X < FMath::Min(FMath::CeilToInt32(X1 * W), Cell.Width()); ++X)
            {
                const float Edge = FMath::Min(FMath::Min(X + .5f - X0 * W, X1 * W - X - .5f), FMath::Min(Y + .5f - Y0 * H, Y1 * H - Y - .5f));
                if (X >= 0 && Y >= 0 && Edge > 0.f) Up[(Cell.Min.Y + Y) * Side + Cell.Min.X + X] += High * FMath::Min(Edge / Slope, 1.f);
            }
    }
    void Polish(float X0, float Y0, float X1, float Y1, float Gloss, float Metal = 0.f)
    {
        for (int32 Y = FMath::FloorToInt32(Y0 * Cell.Height()); Y < FMath::Min(FMath::CeilToInt32(Y1 * Cell.Height()), Cell.Height()); ++Y)
            for (int32 X = FMath::FloorToInt32(X0 * Cell.Width()); X < FMath::Min(FMath::CeilToInt32(X1 * Cell.Width()), Cell.Width()); ++X)
                if (X >= 0 && Y >= 0) Shine.Px[(Cell.Min.Y + Y) * Side + Cell.Min.X + X] = FColor(uint8(Metal * 255.f), 255, 0, uint8(Gloss * 255.f));
    }
};

// Doors, a leaf each, with what weather and hands do to them.
void Door(FPalmBrush& B, FRelief& R, int32 Which)
{
    const auto Field = [&](float X0, float Y0, float X1, float Y1, const FLinearColor& Ink, float High)
    {
        B.Box(X0, Y0, X1, Y1, Times(Ink, .55f));
        B.Box(X0 + .02f, Y0 + .01f, X1 - .02f, Y1 - .006f, Ink, Times(Ink, .92f));
        R.Raise(X0, Y0, X1, Y1, High, 4.f);
    };
    const auto Pane = [&](float X0, float Y0, float X1, float Y1)
    {
        B.Box(X0, Y0, X1, Y1, PalmRgb(0x2A3438), PalmRgb(0x11171B));
        B.Line(X0 + (X1 - X0) * .15f, Y1 - .02f, X1 - (X1 - X0) * .25f, Y0 + .02f, .012f, PalmRgb(0x8FA6AE, .30f));
        R.Raise(X0, Y0, X1, Y1, -.8f, 2.f);
        R.Polish(X0, Y0, X1, Y1, .95f);
    };
    const FLinearColor Inks[] = {PalmRgb(0x1C7F86), PalmRgb(0x5A331C), PalmRgb(0x7C8688), PalmRgb(0xE4DFD1), PalmRgb(0x17181C), PalmRgb(0x2F4A3E)};
    const FLinearColor Ink = Inks[Which % 6], Brass = PalmRgb(0xC99A3E);
    B.Fill(Ink, Times(Ink, .86f));
    R.Polish(0.f, 0.f, 1.f, 1.f, Which == 4 ? .82f : Which == 1 ? .55f : .42f);
    if (Which == 0)
    {
        // Round window, three bars below it.
        for (int32 K = 0; K < 3; ++K) Field(.16f, .56f + K * .115f, .84f, .64f + K * .115f, Times(Ink, 1.12f), .5f);
        B.Disc(.5f, .29f, .205f, .205f, Times(Brass, .8f));
        B.Ring(.5f, .29f, .19f, .03f, Brass);
        B.Disc(.5f, .29f, .165f, .165f, PalmRgb(0x18242A));
        B.Line(.34f, .37f, .60f, .19f, .02f, PalmRgb(0x9CC0C8, .35f));
        R.Raise(.12f, .09f, .88f, .49f, .3f, 30.f);
    }
    else if (Which == 1)
    {
        for (int32 K = 0; K < 3; ++K) Pane(.2f + K * .22f, .09f, .36f + K * .22f, .58f);
        Field(.16f, .64f, .84f, .9f, Times(Ink, 1.1f), .6f);
    }
    else if (Which == 2)
    {
        Pane(.36f, .12f, .64f, .34f);
        for (int32 K = 1; K < 5; ++K) B.Line(.36f, .12f + K * .044f, .64f, .12f + K * .044f, .003f, PalmRgb(0xB8C0C0, .7f));
        for (int32 K = 0; K < 8; ++K) { B.Box(.22f, .72f + K * .02f, .78f, .728f + K * .02f, Times(Ink, .35f)); R.Raise(.22f, .72f + K * .02f, .78f, .732f + K * .02f, .5f, 2.f); }
        for (int32 K = 0; K < 2; ++K) B.Box(.0f, .16f + K * .56f, .05f, .23f + K * .56f, Times(Ink, .6f));
    }
    else if (Which == 3)
    {
        for (int32 Half = 0; Half < 2; ++Half)
            for (int32 K = 0; K < 17; ++K)
            {
                const float Y = .06f + Half * .47f + K * .0235f;
                B.Box(.14f, Y, .86f, Y + .017f, Times(Ink, 1.02f), Times(Ink, .72f));
                B.Box(.14f, Y + .017f, .86f, Y + .0235f, Times(Ink, .28f));
                R.Raise(.14f, Y, .86f, Y + .018f, .8f, 5.f);
            }
    }
    else if (Which == 4)
    {
        // Black glass, with the rays of a brass sun rising from its lower corner.
        Pane(.1f, .05f, .9f, .82f);
        for (int32 K = 0; K < 6; ++K) { const float A = UE_HALF_PI * (K + .4f) / 6.2f; B.Line(.12f, .8f, .12f + FMath::Cos(A) * 1.3f, .8f - FMath::Sin(A) * .74f, .008f, Brass); }
        B.Ring(.12f, .8f, .13f, .012f, Brass);
        B.Box(.9f, 0.f, 1.f, 1.f, Ink); B.Box(0.f, 0.f, 1.f, .05f, Ink); B.Box(0.f, .82f, 1.f, 1.f, Ink);
        B.Box(.08f, .86f, .92f, .95f, Times(Brass, .8f), Times(Brass, .6f)); R.Polish(.08f, .86f, .92f, .95f, .7f, .9f);
    }
    else
    {
        Pane(.1f, .05f, .9f, .62f);
        for (int32 K = 0; K < 7; ++K) { const float X = .15f + K * .117f; B.Box(X, .05f, X + .028f, .62f, Times(Ink, 1.5f)); R.Raise(X, .05f, X + .028f, .62f, 1.2f, 3.f); R.Polish(X, .05f, X + .028f, .62f, .4f); }
        for (int32 K = 0; K < 3; ++K) { B.Box(.1f, .05f + K * .27f, .9f, .064f + K * .27f, Times(Ink, 1.5f)); R.Raise(.1f, .05f + K * .27f, .9f, .064f + K * .27f, 1.2f, 3.f); }
        Field(.12f, .69f, .88f, .92f, Times(Ink, 1.15f), .5f);
    }
    if (Which != 4) { B.Box(.04f, .945f, .96f, .985f, PalmRgb(0x9A9484), PalmRgb(0x6F6A5E)); R.Raise(.04f, .945f, .96f, .985f, .15f, 1.f); R.Polish(.04f, .945f, .96f, .985f, .5f, .8f); }
    B.Grain(.07f, .05f, uint32(Which) + 3u);
    B.Shade(1.04f, .84f);
    R.Raise(0.f, 0.f, 1.f, 1.f, .8f, 3.f);
}

void Small(FPalmBrush& B, FRelief& R, const FPalmLetters& L, EPalmPlate Plate)
{
    const FLinearColor Steel = PalmRgb(0x9AA09E), Dark = PalmRgb(0x22262A), Paper = PalmRgb(0xE9E2CE);
    R.Polish(0.f, 0.f, 1.f, 1.f, .35f);
    switch (Plate)
    {
    case EPalmPlate::Meter:
        B.Fill(PalmRgb(0x8B9294), PalmRgb(0x6E7476));
        B.Disc(.5f, .42f, .34f, .34f, PalmRgb(0x4A4F52)); B.Disc(.5f, .42f, .29f, .29f, PalmRgb(0xE4E1D4));
        for (int32 K = 0; K < 4; ++K) { B.Ring(.29f + K * .14f, .36f, .055f, .012f, Dark); B.Line(.29f + K * .14f, .36f, .29f + K * .14f + .04f * FMath::Cos(K * 2.1f), .36f + .04f * FMath::Sin(K * 2.1f), .012f, PalmRgb(0xB02A20)); }
        B.Box(.32f, .47f, .68f, .56f, Dark, .01f); B.Box(.2f, .82f, .8f, .92f, PalmRgb(0xD8C24A), .02f);
        R.Raise(.14f, .06f, .86f, .78f, 1.6f, 14.f); R.Polish(.2f, .1f, .8f, .72f, .9f);
        break;
    case EPalmPlate::Bell:
        B.Fill(PalmRgb(0xBFA668), PalmRgb(0x947C46)); R.Polish(0.f, 0.f, 1.f, 1.f, .62f, .9f);
        for (int32 K = 0; K < 5; ++K) { B.Box(.12f, .30f + K * .125f, .62f, .39f + K * .125f, Paper, .01f); B.Line(.16f, .345f + K * .125f, .3f + .06f * (K % 4), .345f + K * .125f, .02f, Dark); B.Disc(.78f, .345f + K * .125f, .05f, .05f, PalmRgb(0xF4F1EA)); }
        for (int32 K = 0; K < 5; ++K) { B.Line(.22f, .07f + K * .035f, .78f, .07f + K * .035f, .012f, Dark); R.Raise(.7f, .29f + K * .125f, .86f, .4f + K * .125f, .4f, 5.f); }
        break;
    case EPalmPlate::Boxes:
        B.Fill(PalmRgb(0x8E6F34), PalmRgb(0x6B5226)); R.Polish(0.f, 0.f, 1.f, 1.f, .6f, .9f);
        for (int32 K = 0; K < 12; ++K)
        {
            const float X = .04f + (K % 4) * .235f, Y = .04f + (K / 4) * .31f;
            B.Box(X, Y, X + .215f, Y + .285f, PalmRgb(0xC9A85A), PalmRgb(0xA08038), .01f); B.Box(X + .04f, Y + .05f, X + .175f, Y + .085f, Dark); B.Disc(X + .108f, Y + .2f, .022f, .022f, Dark);
            R.Raise(X, Y, X + .215f, Y + .285f, .5f, 3.f);
        }
        break;
    case EPalmPlate::Vent:
        B.Fill(Steel, Times(Steel, .8f)); R.Polish(0.f, 0.f, 1.f, 1.f, .5f, .7f);
        for (int32 K = 0; K < 9; ++K) { B.Box(.08f, .08f + K * .096f, .92f, .13f + K * .096f, PalmRgb(0x14171A)); R.Raise(.08f, .125f + K * .096f, .92f, .18f + K * .096f, .7f, 5.f); }
        break;
    case EPalmPlate::Notice:
        B.Fill(PalmRgb(0xF4F1EA), PalmRgb(0xE2DCCB)); B.Frame(.05f, .05f, .95f, .95f, .035f, PalmRgb(0xC2281E));
        B.Word(L, TEXT("NO"), .3f, .12f, .7f, .42f, PalmRgb(0xC2281E)); B.Word(L, TEXT("PARKING"), .12f, .48f, .88f, .72f, PalmRgb(0xC2281E)); B.Line(.2f, .82f, .8f, .82f, .03f, PalmRgb(0x2A2A2E));
        B.Grain(.2f, .1f, 5u); R.Raise(0.f, 0.f, 1.f, 1.f, .3f, 4.f);
        break;
    case EPalmPlate::Breaker:
        B.Fill(PalmRgb(0x7F8A84), PalmRgb(0x66706A)); B.Frame(.06f, .05f, .94f, .95f, .02f, PalmRgb(0x4A524E)); B.Box(.8f, .42f, .88f, .58f, Dark, .01f);
        B.Box(.24f, .16f, .62f, .5f, PalmRgb(0xE9C22E)); B.Path({{.1f, -.5f}, {-.22f, .08f}, {.02f, .08f}, {-.1f, .5f}, {.24f, -.08f}, {0.f, -.08f}}, .43f, .33f, .26f, .02f, Dark, false, true); B.Word(L, TEXT("DANGER"), .2f, .56f, .68f, .68f, PalmRgb(0xC2281E));
        B.Grain(.14f, .08f, 9u); R.Raise(.05f, .04f, .95f, .96f, 1.f, 6.f);
        break;
    case EPalmPlate::Open:
        B.Fill(PalmRgb(0x0E0F16), PalmRgb(0x0E0F16)); B.Frame(.06f, .22f, .94f, .78f, .035f, PalmRgb(0x35D0E8), .2f); B.Word(L, TEXT("OPEN"), .14f, .32f, .86f, .68f, PalmRgb(0xFF5A48));
        break;
    case EPalmPlate::Vacancy:
        B.Fill(PalmRgb(0x101420), PalmRgb(0x101420)); B.Word(L, TEXT("ROOMS"), .1f, .10f, .9f, .4f, PalmRgb(0xFFC24A)); B.Word(L, TEXT("VACANCY"), .06f, .5f, .94f, .72f, PalmRgb(0xFF5F8E)); B.Line(.1f, .86f, .9f, .86f, .03f, PalmRgb(0x35D0E8));
        break;
    case EPalmPlate::Menu:
        B.Fill(PalmRgb(0x23302A), PalmRgb(0x1A2420)); B.Word(L, TEXT("MENU"), .2f, .06f, .8f, .22f, PalmRgb(0xF2E6C4));
        for (int32 K = 0; K < 8; ++K) { B.Line(.12f, .32f + K * .08f, .3f + .08f * (K * 5 % 4), .32f + K * .08f, .018f, PalmRgb(0xE6DCC0)); B.Line(.78f, .32f + K * .08f, .88f, .32f + K * .08f, .018f, PalmRgb(0xE8A23A)); }
        break;
    case EPalmPlate::Hazard:
        B.Fill(PalmRgb(0xE2B51E), PalmRgb(0xC79C16));
        for (int32 K = -1; K < 6; ++K) B.Line(-.1f + K * .24f, 1.f, .4f + K * .24f, 0.f, .16f, PalmRgb(0x1A1A1C));
        B.Grain(.25f, .08f, 4u);
        break;
    case EPalmPlate::Dial:
        B.Fill(PalmRgb(0xE8DFC8), PalmRgb(0xCDBF9E)); B.Word(L, TEXT("ROOMS"), .12f, .08f, .88f, .34f, PalmRgb(0x1D3566)); B.Word(L, TEXT("BY THE WEEK"), .1f, .42f, .9f, .56f, PalmRgb(0xB23A2A)); B.Word(L, TEXT("218"), .25f, .64f, .75f, .9f, PalmRgb(0x1D3566));
        B.Grain(.18f, .1f, 8u);
        break;
    default:
        B.Fill(PalmRgb(0xF1ECDD), PalmRgb(0xE4DDC8)); B.Word(L, TEXT("LOST CAT"), .08f, .06f, .92f, .24f, PalmRgb(0xB23A2A));
        B.Shape({{-.7f, .5f}, {-.62f, -.1f}, {-.66f, -.62f}, {-.34f, -.34f}, {.3f, -.34f}, {.62f, -.62f}, {.6f, -.1f}, {.68f, .5f}}, .5f, .56f, .3f, PalmRgb(0x3A3430)); B.Disc(.41f, .52f, .03f, .03f, PalmRgb(0xC9D65A)); B.Disc(.59f, .52f, .03f, .03f, PalmRgb(0xC9D65A));
        for (int32 K = 0; K < 3; ++K) B.Line(.16f, .82f + K * .05f, .84f - K * .14f, .82f + K * .05f, .016f, PalmRgb(0x4A4640));
        break;
    }
}

void Plant(FPalmBrush& B, EPalmPlate Plate)
{
    FRandomStream Dice(int32(Plate) * 77 + 5);
    const uint32 Greens[] = {0x2F5F34, 0x3F7A3E, 0x5B9448, 0x274E30};
    if (Plate == EPalmPlate::Fronds)
        for (int32 K = 0; K < 13; ++K)
        {
            const float A = -UE_PI * (.08f + .84f * K / 12.f), Long = Dice.FRandRange(.55f, .82f), Cx = FMath::Cos(A), Cy = FMath::Sin(A);
            const FLinearColor Ink = PalmRgb(Greens[K % 4]);
            B.Path({{0.f, 0.f}, {Cx * .5f, Cy * .62f}, {Cx * .98f, Cy * .72f + .16f}}, .5f, 1.f, Long, .012f, Ink);
            for (int32 N = 2; N < 12; ++N)
            {
                const float T = N / 12.f, Px = .5f + Cx * T * Long * .98f, Py = 1.f + (Cy * (T * 1.38f - T * T * .66f) + .16f * T * T) * Long, Wide = .13f * FMath::Sin(T * 2.6f + .4f);
                B.Line(Px, Py, Px + Wide * .7f + Cx * .06f, Py + Wide * .55f, .014f, Ink); B.Line(Px, Py, Px - Wide * .7f + Cx * .06f, Py + Wide * .55f, .014f, Times(Ink, .8f));
            }
        }
    else
        for (int32 K = 0; K < 150; ++K)
        {
            // Leaf upon leaf, the lowest first and darkest.
            const float Row = K / 150.f, X = Dice.FRandRange(.06f, .94f), Y = FMath::Lerp(.94f, .22f + .5f * FMath::Square(FMath::Abs(X - .5f) * 2.f), Row * Dice.FRandRange(.55f, 1.f)), Size = Dice.FRandRange(.05f, .085f);
            B.Shape({{0.f, -1.f}, {.5f, -.2f}, {.28f, .7f}, {0.f, 1.f}, {-.28f, .7f}, {-.5f, -.2f}}, X, Y, Size, Times(PalmRgb(Greens[K % 4]), .62f + .55f * Row), true, Dice.FRandRange(-1.4f, 1.4f));
            if (Plate == EPalmPlate::Bloom && K > 70 && K % 3 == 0) { const FLinearColor Petal = PalmRgb(K % 2 ? 0xE0408C : 0xF2769E); for (int32 P = 0; P < 4; ++P) B.Disc(X + .02f * FMath::Cos(P * 1.57f), Y + .02f * FMath::Sin(P * 1.57f), .02f, .02f, Petal); B.Disc(X, Y, .008f, .008f, PalmRgb(0xF7E08A)); }
        }
}

constexpr int32 BoardRows = Names / 2, BoardRow = 128;
static_assert(BoardRows * BoardRow + 256 == BoardHigh);
FIntRect BoardCell(int32 Name) { const FIntPoint At(Name / BoardRows * (BoardWide / 2), Name % BoardRows * BoardRow); return FIntRect(At.X, At.Y, At.X + BoardWide / 2, At.Y + BoardRow); }
FIntRect SquareCell(int32 Which) { return FIntRect(512 + Which * 256, BoardHigh - 256, 768 + Which * 256, BoardHigh); }

// What stands at both ends of a name.
void Mark(FPalmBrush& B, int32 Kind, float X, const FLinearColor& Ink)
{
    switch (Kind)
    {
    case 0: B.Disc(X, .5f, .07f, .07f, Ink); break;
    case 1:
    {
        TArray<FVector2f> Star;
        for (int32 K = 0; K < 10; ++K) { const float A = UE_PI * K / 5.f - UE_HALF_PI, R = K & 1 ? .42f : 1.f; Star.Add(FVector2f(FMath::Cos(A) * R, FMath::Sin(A) * R)); }
        B.Shape(Star, X, .52f, .15f, Ink, false);
        break;
    }
    case 2:
        // The sun over two waves.
        B.Disc(X, .44f, .10f, .10f, Ink);
        for (int32 K = 0; K < 2; ++K) B.Path({{-1.f, 0.f}, {-.5f, -.35f}, {0.f, 0.f}, {.5f, .35f}, {1.f, 0.f}}, X, .64f + K * .1f, .13f, .035f, Ink);
        break;
    default: PalmShopArt::Palm(B, X, .80f, .46f, Ink, X < .5f ? .4f : -.4f); break;
    }
}

void Boards(FPalmPicture& Into, const FPalmLetters& L)
{
    Into.Start(BoardWide, BoardHigh, FColor(0, 0, 0, 255));
    struct FRow { uint32 Ground, Ink, Edge; int32 Mark; };
    static const FRow Rows[Names] = {{0x101828, 0xFF6FA0, 0x35D0E8, 1}, {0x0F3B3E, 0xF6E3B0, 0xF6E3B0, 0}, {0xB8432C, 0xFFF0CC, 0xF2B23A, 2}, {0x1D3566, 0xF4F1EA, 0x9CC8DA, 2}, {0xF2EAD2, 0x17707A, 0xE0604A, 3}, {0x2A1420, 0xFF9AB4, 0xC99A3E, 0},
        {0x141028, 0xB48CFF, 0x35D0E8, 1}, {0xEFE6CE, 0x2B5A3C, 0x2B5A3C, 3}, {0xE9F2F2, 0x1F6FB0, 0x1F6FB0, 0}, {0xC8641E, 0xFFF3D6, 0x3A1A0A, 0}, {0x0E5A66, 0xE8FBF6, 0x7FE3D2, 2}, {0x6E2438, 0xFFE7C0, 0xE7B65A, 1}, {0x1A1B20, 0xF7C54A, 0xF7C54A, 2}, {0x3C2A4E, 0xF7D7E6, 0xE58CB8, 0},
        {0x23412D, 0xF3E7C4, 0xC9A85A, 0}, {0xDDF0F0, 0x1C5F8C, 0xE0604A, 3}, {0xE9902A, 0x3A1608, 0xFFF0CC, 2}, {0x8E1F2E, 0xFFE2C8, 0xF2B23A, 1}, {0x160E1E, 0xFF5FA2, 0x9A6CFF, 1}, {0xF4E3E6, 0xB0386A, 0x4A8E84, 0}, {0x12304A, 0xF6E7B4, 0xE0604A, 2},
        {0x20262C, 0xE8D9AE, 0xB99A54, 0}, {0x0E2A3C, 0x7FE8F2, 0xFF7E9E, 3}, {0x5C7A4C, 0xFBF4DC, 0xF2C8CE, 0}, {0x0F4C62, 0xFFD98A, 0xF4F1EA, 2}, {0xF1E6C8, 0xB23A2A, 0x1D3566, 1}, {0x241808, 0xFFC860, 0xFF9A3A, 1}, {0x232A5C, 0xE4ECFF, 0x7FA4F2, 0}};
    for (int32 I = 0; I < Names; ++I)
    {
        FPalmBrush B(Into, BoardCell(I));
        const FRow& Row = Rows[I];
        B.Fill(PalmRgb(Row.Ground), Times(PalmRgb(Row.Ground), .74f));
        B.Frame(.008f, .06f, .992f, .94f, .035f, PalmRgb(Row.Edge), .12f);
        const float From = Row.Mark == 3 ? .106f : .085f;
        B.Word(L, AllWords[I], From + .004f, .2f + .04f, 1.004f - From, .82f + .04f, PalmRgb(0x000000, .45f));
        B.Word(L, AllWords[I], From, .2f, 1.f - From, .82f, PalmRgb(Row.Ink));
        for (const float X : {.046f, .954f}) Mark(B, Row.Mark, X, PalmRgb(Row.Edge));
        // Some summers of salt and sun.
        B.Grain(.10f, .5f, uint32(I) + 40u);
    }
    const uint32 Lamps[Glows] = {0xFFD9A0, 0xE4F2FF, 0xFF5FA2, 0x45D8F0, 0xFFA63A, 0x8CF070, 0xFF4A3A, 0xBFD0FF};
    for (int32 K = 0; K < Glows; ++K) { FPalmBrush B(Into, FIntRect(K * 64, BoardHigh - 256, K * 64 + 64, BoardHigh)); B.Fill(PalmRgb(Lamps[K]), PalmRgb(Lamps[K])); }
    for (int32 K = 0; K < Squares; ++K)
    {
        FPalmBrush B(Into, SquareCell(K));
        B.Fill(PalmRgb(0x0E0F16), PalmRgb(0x16121E));
        switch (K)
        {
        case 0:
            B.Frame(.05f, .05f, .95f, .95f, .025f, PalmRgb(0x35D0E8), .12f);
            B.Word(L, TEXT("ROOMS"), .14f, .16f, .86f, .44f, PalmRgb(0xFFC24A)); B.Word(L, TEXT("VACANCY"), .12f, .54f, .88f, .74f, PalmRgb(0xFF5F8E)); B.Line(.16f, .85f, .84f, .85f, .02f, PalmRgb(0x35D0E8));
            break;
        case 1:
            B.Frame(.07f, .26f, .93f, .74f, .035f, PalmRgb(0x35D0E8), .2f); B.Word(L, TEXT("OPEN"), .17f, .36f, .83f, .64f, PalmRgb(0xFF5A48));
            PalmShopArt::Palm(B, .3f, .96f, .2f, PalmRgb(0x8CF070), .5f); B.Disc(.7f, .15f, .07f, .07f, PalmRgb(0xFFC24A));
            break;
        case 2:
            // A cup with steam over it.
            B.Word(L, TEXT("CAFE"), .14f, .66f, .86f, .92f, PalmRgb(0xFFC24A));
            B.Tube({{-1.f, -.5f}, {-.8f, .4f}, {-.35f, .62f}, {.35f, .62f}, {.8f, .4f}, {1.f, -.5f}}, .46f, .43f, .26f, .035f, PalmRgb(0xF4F1EA), true, true); B.Tube({{.95f, -.35f}, {1.4f, -.3f}, {1.35f, .15f}, {.86f, .25f}}, .46f, .43f, .26f, .03f, PalmRgb(0xF4F1EA));
            for (int32 N = 0; N < 3; ++N) B.Tube({{0.f, 0.f}, {.3f, -.3f}, {-.1f, -.6f}, {.2f, -.9f}}, .34f + N * .11f, .26f, .2f, .022f, PalmRgb(0x45D8F0));
            break;
        case 3:
            B.Fill(PalmRgb(0xC2281E), PalmRgb(0x9E1C16)); B.Word(L, TEXT("SALE"), .1f, .26f, .9f, .74f, PalmRgb(0xFFF3D6)); for (const float Y : {.13f, .87f}) B.Line(.12f, Y, .88f, Y, .03f, PalmRgb(0xF2B23A));
            break;
        case 4:
            B.Ring(.5f, .5f, .43f, .03f, PalmRgb(0xFF5FA2)); B.Word(L, TEXT("WALK IN"), .16f, .28f, .84f, .48f, PalmRgb(0xFFF3D6)); B.Word(L, TEXT("OPEN"), .22f, .53f, .78f, .74f, PalmRgb(0x45D8F0));
            break;
        default:
            // The sun goes down behind three waves.
            B.Word(L, TEXT("OPEN"), .14f, .66f, .86f, .92f, PalmRgb(0xFF8A3A)); B.Tube({{-1.f, 0.f}, {-.87f, -.5f}, {-.5f, -.87f}, {0.f, -1.f}, {.5f, -.87f}, {.87f, -.5f}, {1.f, 0.f}}, .5f, .44f, .26f, .035f, PalmRgb(0xFFC24A));
            for (int32 N = 0; N < 2; ++N) B.Tube({{-1.2f, 0.f}, {-.8f, -.16f}, {-.4f, 0.f}, {0.f, .16f}, {.4f, 0.f}, {.8f, -.16f}, {1.2f, 0.f}}, .5f, .48f + N * .08f, .3f, .026f, PalmRgb(0x45D8F0));
            break;
        }
    }
}
}

FIntRect Cell(EPalmSkin Skin)
{
    const int32 K = int32(Skin), X = (K % 8) * Unit + Rim, Y = (2 + K / 8) * Unit + Rim;
    return FIntRect(X, Y, X + Unit - 2 * Rim, Y + Unit - 2 * Rim);
}

FIntRect Cell(EPalmPlate Plate) { return Place(Plate); }

FVector2f Glow(EGlow Which) { return FVector2f((int32(Which) * 64 + 32.f) / BoardWide, (BoardHigh - 128.f) / BoardHigh); }

namespace
{
void Corners(const FIntRect& Is, FVector2f& A, FVector2f& B)
{
    A = FVector2f((Is.Min.X + 1.5f) / BoardWide, (Is.Min.Y + 1.5f) / BoardHigh);
    B = FVector2f((Is.Max.X - 1.5f) / BoardWide, (Is.Max.Y - 1.5f) / BoardHigh);
}
}

void Board(int32 Name, FVector2f& A, FVector2f& B) { Corners(BoardCell(Round(Name, Names)), A, B); }
void Square(int32 Which, FVector2f& A, FVector2f& B) { Corners(SquareCell(Round(Which, Squares)), A, B); }

int32 RoomOf(int32 Name)
{
    static const int32 Its[Names] = {1, 1, 6, 0, 8, 7, 9, 8, 8, 11, 12, 6, 10, 7, 13, 12, 6, 7, 6, 14, 11, 8, 1, 0, 6, 8, 15, 10};
    return Its[Round(Name, Names)];
}

TConstArrayView<const TCHAR*> Words() { return AllWords; }

#include "PalmShopCoats.inl"

void Paint(FSheets& Into, const FPalmLetters& Letters)
{
    constexpr EParallelForFlags Quietly = EParallelForFlags::BackgroundPriority | EParallelForFlags::Unbalanced;
    Into.Colour.Start(Side, Side, FColor(0, 0, 0, 0));
    Into.Shine.Start(Side, Side, FColor(0, 255, 0, 90));
    Into.Bumps.Start(Side, Side, FColor(128, 128, 255, 255));
    TArray<float> Up;
    Up.SetNumZeroed(Side * Side);
    PalmShopArt::Inks(Into.Colour);
    // Each has a place of its own on the picture, so that they need not wait for one another. The last one is what is written on.
    constexpr int32 Skins = int32(EPalmSkin::Skins), Plates = int32(EPalmPlate::Plates);
    ParallelFor(Skins + Plates + 1, [&Into, &Letters, &Up](int32 Job)
    {
        if (Job == Skins + Plates) { Boards(Into.Boards, Letters); return; }
        if (Job < Skins)
        {
            const FIntRect Is = Cell(EPalmSkin(Job));
            for (int32 Y = -Rim; Y < Unit - Rim; ++Y)
                for (int32 X = -Rim; X < Unit - Rim; ++X)
                {
                    const FDot D = Dot(EPalmSkin(Job), (X + .5f) / Is.Width(), (Y + .5f) / Is.Height());
                    const int32 At = (Is.Min.Y + Y) * Side + Is.Min.X + X;
                    Into.Colour.Px[At] = FLinearColor(D.Ink.R, D.Ink.G, D.Ink.B, D.Open).GetClamped().QuantizeRound();
                    Into.Shine.Px[At] = FLinearColor(D.Metal, D.Sky, 0.f, D.Gloss).GetClamped().QuantizeRound();
                    Up[At] = D.Up;
                }
            return;
        }
        const EPalmPlate Plate = EPalmPlate(Job - Skins);
        FPalmBrush B(Into.Colour, Place(Plate));
        FRelief Relief{Up, Into.Shine, Place(Plate)};
        if (Job - Skins < 6) Door(B, Relief, Job - Skins);
        else if (Plate == EPalmPlate::Leaves || Plate == EPalmPlate::Fronds || Plate == EPalmPlate::Bloom) Plant(B, Plate);
        else if (Plate == EPalmPlate::Number)
        {
            const TCHAR* const Of[] = {TEXT("1407"), TEXT("218"), TEXT("1532"), TEXT("960")};
            B.Fill(PalmRgb(0x1D3566), PalmRgb(0x1D3566));
            for (int32 N = 0; N < 4; ++N) { B.Box(0.f, N * .25f, 1.f, N * .25f + .25f, PalmRgb(N & 1 ? 0xE9E2CE : 0x1D3566)); B.Frame(.02f, N * .25f + .015f, .98f, N * .25f + .235f, .012f, PalmRgb(0xC99A3E), .02f); B.Word(Letters, Of[N], .15f, N * .25f + .045f, .85f, N * .25f + .205f, PalmRgb(N & 1 ? 0x1D3566 : 0xF4F1EA)); }
            Relief.Polish(0.f, 0.f, 1.f, 1.f, .8f);
        }
        else Small(B, Relief, Letters, Plate);
    }, Quietly);
    // Metal among the plain colours shines as metal does.
    const FIntRect Ramps = PalmShopArt::Cell(EPalmPic::Inks);
    const int32 High = Ramps.Height() / int32(EPalmInk::Inks);
    for (const EPalmInk Ink : {EPalmInk::Chrome, EPalmInk::Brass, EPalmInk::Steel})
        for (int32 Y = 0; Y < High; ++Y)
            for (int32 X = Ramps.Min.X; X < Ramps.Max.X; ++X) Into.Shine.Px[(Ramps.Min.Y + int32(Ink) * High + Y) * Side + X] = FColor(Ink == EPalmInk::Steel ? 120 : 220, 255, 0, 170);

    constexpr int32 Band = 32;
    ParallelFor(Side / Band, [&Into, &Up](int32 Job)
    {
        for (int32 Y = Job * Band; Y < (Job + 1) * Band; ++Y)
            for (int32 X = 0; X < Side; ++X)
            {
                // Not over the border of a place.
                const int32 Cx = X / (Unit / 2), Cy = Y / (Unit / 2), At = Y * Side + X;
                const auto High = [&](int32 Px, int32 Py) { return Px < 0 || Py < 0 || Px >= Side || Py >= Side || (X / Unit != Px / Unit && Cx != Px / (Unit / 2)) || (Y / Unit != Py / Unit && Cy != Py / (Unit / 2)) ? Up[At] : Up[Py * Side + Px]; };
                constexpr float Dot = 100.f / (Unit - 2 * Rim);
                const float Nx = -(High(X + 1, Y) - High(X - 1, Y)) / (2.f * Dot), Ny = -(High(X, Y + 1) - High(X, Y - 1)) / (2.f * Dot), Long = FMath::InvSqrt(Nx * Nx + Ny * Ny + 1.f);
                if (Nx != 0.f || Ny != 0.f) Into.Bumps.Px[At] = FColor(uint8(128.f + 127.f * Nx * Long), uint8(128.f + 127.f * Ny * Long), uint8(128.f + 127.f * Long), 255);
            }
    }, Quietly);
    ScannedFronts(Into);
}

namespace
{
void Picture(FPalmBrush& B, float X0, float Y0, float X1, float Y1, uint32 Sky, uint32 Land)
{
    B.Box(X0, Y0, X1, Y1, PalmRgb(0x7A5A34)); B.Box(X0 + .012f, Y0 + .012f, X1 - .012f, Y1 - .012f, PalmRgb(Sky), PalmRgb(Land)); B.Disc((X0 + X1) * .5f, Y0 + (Y1 - Y0) * .55f, .03f, .03f, PalmRgb(0xFFE9B0));
}
void Lamp(FPalmBrush& B, float X, float Foot, float Tall, uint32 Shade)
{
    B.Disc(X, Foot - Tall, .2f, .2f, PalmRgb(0xFFD79A, .38f), .2f); B.Line(X, Foot, X, Foot - Tall, .008f, PalmRgb(0x2A221A)); B.Shape({{-.55f, 0.f}, {-.32f, -.75f}, {.32f, -.75f}, {.55f, 0.f}}, X, Foot - Tall + .03f, .1f, PalmRgb(Shade), false);
}

struct FHome { uint32 Wall, Low, Floor, Other, Ceiling; float Bright; };
const FHome Homes[6] = {
    {0xE9D3A8, 0xB9785A, 0xB99B72, 0x9A7C54, 0xF4E6C6, 1.f},        // a hall with stairs and the letter boxes
    {0xB8D6CF, 0x2F7F80, 0xD9D2C2, 0x2F3036, 0xEAF2EC, 1.f},        // a desk where one signs in
    {0xE0B27A, 0xC98F58, 0x7A5030, 0x5E3C22, 0xEBCB98, .95f},       // a sofa, a lamp, books
    {0x31476E, 0x263652, 0x2A2C38, 0x20222C, 0x2C3E60, .62f},       // the television is on
    {0xF0E3B8, 0xE7D6A6, 0xC8B48C, 0xA9966E, 0xFFF6DC, 1.05f},      // a kitchen
    {0x4A3A34, 0x3A2C28, 0x2A201C, 0x221A16, 0x3A302C, .45f}};      // nobody; the light of the hall falls in

void Home(int32 Kind, TArray<FPalmPicture>& Walls)
{
    const FHome& H = Homes[Kind];
    const FIntRect All(0, 0, RoomWide, RoomWide);
    for (int32 W = 0; W < 5; ++W)
    {
        FPalmBrush B(Walls[W], All);
        if (W == 3) { B.Fill(PalmRgb(H.Ceiling), Times(PalmRgb(H.Ceiling), .7f)); B.Disc(.5f, .45f, .34f, .34f, PalmRgb(0xFFF0CC, .5f), .4f); B.Disc(.5f, .45f, .07f, .07f, PalmRgb(Kind == 3 || Kind == 5 ? 0x55504A : 0xFFFBEE)); B.Corners(.5f); continue; }
        if (W == 4)
        {
            B.Fill(PalmRgb(H.Floor), Times(PalmRgb(H.Floor), .7f));
            const int32 Of = Kind == 0 || Kind == 1 || Kind == 4 ? 6 : 12;
            for (int32 K = 0; K < Of * Of; ++K) if (Of == 6 ? (K / Of + K % Of) & 1 : K / Of == 0) B.Box(float(K % Of) / Of, Of == 6 ? float(K / Of) / Of : 0.f, (K % Of + (Of == 6 ? 1.f : .12f)) / Of, Of == 6 ? float(K / Of + 1) / Of : 1.f, PalmRgb(H.Other, Of == 6 ? .8f : 1.f));
            if (Kind == 2 || Kind == 3) { B.Box(.2f, .25f, .8f, .8f, PalmRgb(Kind == 2 ? 0x8E2F2A : 0x2F3A5E), .03f); B.Frame(.24f, .29f, .76f, .76f, .02f, PalmRgb(0xE0C48A, .8f), .02f); }
            B.Disc(.5f, .45f, .24f, .24f, PalmRgb(0xFFF4DC, .22f), .3f); B.Corners(.55f);
            continue;
        }
        B.Box(0.f, 0.f, 1.f, .7f, PalmRgb(H.Wall)); B.Box(0.f, .7f, 1.f, 1.f, PalmRgb(H.Low)); B.Box(0.f, .69f, 1.f, .705f, PalmRgb(0xF4F1EA, .6f)); B.Box(0.f, .95f, 1.f, 1.f, PalmRgb(0x1A1412, .6f));
        const bool bFar = W == 0;
        if (Kind == 0)
        {
            if (bFar)
            {
                // The stairs go up to the right.
                for (int32 K = 0; K < 11; ++K) { const float X = .42f + K * .053f, Y = .95f - K * .068f; B.Box(X, Y - .068f, 1.f, Y, PalmRgb(K & 1 ? 0xCDBB98 : 0xDCCBA8)); B.Box(X, Y - .07f, X + .06f, Y - .06f, PalmRgb(0x6E4A2C)); B.Line(X + .02f, Y - .07f, X + .02f, Y - .25f, .008f, PalmRgb(0x2A2622)); }
                B.Line(.42f, .70f, .98f, -.02f, .022f, PalmRgb(0x6E3A1E)); B.Box(.06f, .3f, .34f, .95f, PalmRgb(0x4A2E1C)); B.Box(.09f, .34f, .195f, .93f, PalmRgb(0x7A4C2C)); B.Box(.205f, .34f, .31f, .93f, PalmRgb(0x7A4C2C)); B.Disc(.19f, .22f, .06f, .06f, PalmRgb(0xF6EFD8)); B.Ring(.19f, .22f, .06f, .012f, PalmRgb(0x2A2622));
               
            }
            else if (W == 1) for (int32 K = 0; K < 20; ++K) { const float X = .28f + (K % 5) * .085f, Y = .36f + (K / 5) * .075f; B.Box(X, Y, X + .078f, Y + .068f, PalmRgb(0xC9A85A), PalmRgb(0x94753A)); B.Box(X + .018f, Y + .014f, X + .06f, Y + .024f, PalmRgb(0x2A2016)); }
            else { Picture(B, .2f, .26f, .46f, .54f, 0x7FC4D8, 0xE9B27A); Picture(B, .58f, .26f, .84f, .54f, 0xF2A48C, 0x2F6F78); }
        }
        else if (Kind == 1)
        {
            if (bFar)
            {
                for (int32 K = 0; K < 24; ++K) { const float X = .3f + (K % 8) * .055f, Y = .2f + (K / 8) * .085f; B.Box(X, Y, X + .048f, Y + .075f, PalmRgb(0x5A3A22)); if (K % 3 != 1) B.Disc(X + .024f, Y + .045f, .012f, .018f, PalmRgb(0xE7B65A)); }
               
                B.Box(.16f, .64f, .86f, .68f, PalmRgb(0xE4D8C0)); B.Box(.18f, .68f, .84f, .96f, PalmRgb(0x7A4C2C), PalmRgb(0x4A2C18)); for (int32 K = 1; K < 6; ++K) B.Line(.18f + K * .11f, .69f, .18f + K * .11f, .95f, .01f, PalmRgb(0xC99A3E)); B.Disc(.26f, .62f, .03f, .025f, PalmRgb(0xC99A3E)); Lamp(B, .77f, .64f, .12f, 0x2B7352);
            }
            else { B.Box(.18f, .62f, .74f, .78f, PalmRgb(0xD9604A), PalmRgb(0xA8402E), .04f); B.Box(.14f, .74f, .78f, .9f, PalmRgb(0xC8503C), PalmRgb(0x8E3426), .03f); Picture(B, .3f, .22f, .62f, .5f, 0xF2C6A0, 0x2F7F80); PalmShopArt::Palm(B, .88f, .92f, .42f, PalmRgb(0x2B5A34), W == 1 ? .5f : -.5f); }
        }
        else if (Kind == 2 || Kind == 3)
        {
            if (bFar)
            {
                Picture(B, .34f, .2f, .64f, .42f, Kind == 2 ? 0xF2B48C : 0x4A6A9A, Kind == 2 ? 0x2F6F78 : 0x22304A);
                B.Box(.22f, .56f, .76f, .74f, PalmRgb(Kind == 2 ? 0x2F7F80 : 0x3A4A72), PalmRgb(Kind == 2 ? 0x1F5A5E : 0x26324E), .05f); B.Box(.18f, .7f, .8f, .9f, PalmRgb(Kind == 2 ? 0x2A7274 : 0x324166), PalmRgb(Kind == 2 ? 0x174648 : 0x1E2840), .04f);
               
                if (Kind == 2) Lamp(B, .88f, .92f, .5f, 0xF6D79A); else B.Disc(.5f, .7f, .5f, .4f, PalmRgb(0x7FB4FF, .22f), .5f);
            }
            else if (W == 1)
            {
                B.Box(.2f, .16f, .74f, .92f, PalmRgb(0x4A2E1A));
                for (int32 K = 0; K < 5; ++K) { const float Y = .2f + K * .145f; B.Box(.22f, Y, .72f, Y + .125f, PalmRgb(0x24160C)); for (int32 N = 0; N < 13; ++N) { const uint32 Backs[] = {0xB23A2A, 0x2F6F78, 0xD8A84A, 0xE9E2CE, 0x3C5A3A}; const float High = .07f + .04f * Chance(N, K, 5u); B.Box(.23f + N * .037f, Y + .125f - High, .26f + N * .037f, Y + .125f, Times(PalmRgb(Backs[(N * 3 + K) % 5]), Kind == 3 ? .5f : 1.f)); } }
            }
            else if (Kind == 3) { B.Disc(.45f, .6f, .5f, .42f, PalmRgb(0x7FB4FF, .45f), .5f); B.Box(.28f, .46f, .66f, .72f, PalmRgb(0x0E1016), .02f); B.Box(.31f, .49f, .60f, .69f, PalmRgb(0xD6ECFF), PalmRgb(0x86B8F2), .03f); B.Box(.24f, .72f, .7f, .92f, PalmRgb(0x3A2A20)); }
            else { Picture(B, .24f, .24f, .48f, .52f, 0xF0D9A0, 0xC23A30); B.Box(.2f, .7f, .8f, .92f, PalmRgb(0x5E3C22), PalmRgb(0x43290F)); Lamp(B, .64f, .7f, .16f, 0xF6D79A); }
        }
        else if (Kind == 4)
        {
            if (bFar)
            {
                for (int32 K = 0; K < 5; ++K) { B.Box(.06f + K * .15f, .14f, .2f + K * .15f, .4f, PalmRgb(0x7FC4B8), PalmRgb(0x66AA9E), .01f); B.Disc(.18f + K * .15f, .36f, .01f, .01f, PalmRgb(0xF4F1EA)); }
                B.Box(.06f, .6f, .8f, .64f, PalmRgb(0xF4F1EA)); B.Box(.06f, .64f, .8f, .94f, PalmRgb(0x7FC4B8), PalmRgb(0x5A9A8E)); for (int32 K = 1; K < 5; ++K) B.Line(.06f + K * .148f, .65f, .06f + K * .148f, .93f, .008f, PalmRgb(0x2F5A54)); B.Box(.84f, .28f, .99f, .95f, PalmRgb(0xF2EFE6), PalmRgb(0xD2CEC2), .02f); B.Line(.87f, .4f, .87f, .54f, .012f, PalmRgb(0x8A9296));
               
            }
            else for (int32 K = 0; K < 4; ++K) { const float X = .16f + K * .17f; B.Box(X, .3f, X + .15f, .52f, PalmRgb(0x7FC4B8), PalmRgb(0x66AA9E), .01f); if (K % 2) B.Disc(X + .07f, .64f, .05f, .06f, PalmRgb(0xD9A13A)); }
        }
        else if (bFar) { B.Box(.58f, .22f, .84f, .95f, PalmRgb(0xF6D9A0), PalmRgb(0xD9A860)); B.Frame(.565f, .205f, .855f, .97f, .025f, PalmRgb(0x6A5648)); B.Disc(.71f, .6f, .5f, .55f, PalmRgb(0xF6D9A0, .16f), .6f); B.Box(.12f, .66f, .44f, .9f, PalmRgb(0x241A16), .03f); }
        B.Shade(1.06f * H.Bright, .78f * H.Bright);
        B.Corners(.5f);
    }
}

struct FTrade { uint32 Wall, Low, Floor, Other, Goods[4]; };
const FTrade TradeRows[6] = {
    {0xE8B06A, 0x7A3A22, 0xC98A5A, 0x9A5E38, {0xC23A30, 0xF2B23A, 0xF4F1EA, 0x2B7352}},     // tables, and a bar behind them
    {0xF4D6DC, 0xE79CB0, 0xEDE4DA, 0xD2C2B4, {0xE0408C, 0x45B8C8, 0xF2B23A, 0xF4F1EA}},     // clothes
    {0xE6E0CC, 0x5A7F8E, 0x8A9AA0, 0x74858C, {0x2F6F78, 0xD9604A, 0xE9C22E, 0x1D3566}},     // desks and a map
    {0x6A5AA8, 0x2E2250, 0xB07A44, 0x8E5E32, {0xFF6FA0, 0x45D8F0, 0xF7C54A, 0xF4F1EA}},     // mirrors and a bar to hold on to
    {0xF2EFE6, 0xE4DECF, 0xCFC6B4, 0xB4AA96, {0xC23A30, 0x1D3566, 0xE3A62E, 0x2B7352}},     // pictures on white walls
    {0xC8B48A, 0x6A5236, 0x7A6E5C, 0x665B4A, {0xD9604A, 0x7C858C, 0xE2A62A, 0x2F6F78}}};    // tools up to the ceiling

void Trade(int32 Kind, TArray<FPalmPicture>& Walls)
{
    const FTrade& T = TradeRows[Kind];
    const FIntRect All(0, 0, RoomWide, RoomWide);
    for (int32 W = 0; W < 5; ++W)
    {
        FPalmBrush B(Walls[W], All);
        if (W == 3)
        {
            const FLinearColor Ground = FMath::Lerp(PalmRgb(T.Wall), Kind == 3 ? FLinearColor::Black : FLinearColor::White, .35f);
            B.Fill(Ground, Times(Ground, .72f));
            for (int32 K = 0; K < 9; ++K) { const float X = .2f + (K % 3) * .3f, Y = .15f + (K / 3) * .33f; if (Kind == 0 || Kind == 1 || Kind == 4) { B.Disc(X, Y, .1f, .1f, PalmRgb(0xFFE2A8, .5f), .14f); B.Disc(X, Y, .03f, .03f, PalmRgb(0xFFFBEE)); } else if (K % 3 != 1) { B.Box(X - .13f, Y - .05f, X + .13f, Y + .05f, PalmRgb(0xF4FBFF)); B.Frame(X - .13f, Y - .05f, X + .13f, Y + .05f, .012f, PalmRgb(0x8A9296)); } }
            B.Corners(.45f);
            continue;
        }
        if (W == 4)
        {
            B.Fill(PalmRgb(T.Floor), Times(PalmRgb(T.Floor), .7f));
            const int32 Of = Kind == 3 ? 14 : 7;
            for (int32 K = 0; K < Of; ++K) { B.Line(float(K) / Of, 0.f, float(K) / Of, 1.f, .008f, PalmRgb(T.Other)); if (Of == 7) B.Line(0.f, float(K) / Of, 1.f, float(K) / Of, .008f, PalmRgb(T.Other)); }
            for (int32 K = 0; K < 4; ++K) B.Disc(.3f + (K & 1) * .4f, .3f + (K >> 1) * .4f, .13f, .13f, PalmRgb(0xFFF4DC, .26f), .18f);
            B.Corners(.5f);
            continue;
        }
        const bool bFar = W == 0;
        B.Box(0.f, 0.f, 1.f, .72f, PalmRgb(T.Wall)); B.Box(0.f, .72f, 1.f, 1.f, PalmRgb(T.Low)); B.Box(0.f, .955f, 1.f, 1.f, PalmRgb(0x1A1412, .6f));
        if (Kind == 0)
        {
            if (bFar)
            {
                B.Box(.1f, .16f, .9f, .5f, PalmRgb(0x4A2414)); for (int32 K = 0; K < 3; ++K) for (int32 N = 0; N < 17; ++N) { const float X = .125f + N * .045f, Y = .26f + K * .105f; B.Box(X, Y - .06f - .02f * Chance(N, K, 3u), X + .024f, Y, PalmRgb(T.Goods[(N * 5 + K) % 4])); B.Box(.11f, Y, .89f, Y + .008f, PalmRgb(0xE7B65A)); }
               
                B.Box(.06f, .66f, .94f, .7f, PalmRgb(0xE7B65A)); B.Box(.08f, .7f, .92f, .96f, PalmRgb(0x7A3A22), PalmRgb(0x4A2010));
            }
            else for (int32 K = 0; K < 3; ++K) { const float X = .18f + K * .3f; B.Box(X - .1f, .5f, X + .1f, .84f, PalmRgb(0xB23A2A), PalmRgb(0x7A2418), .04f); B.Box(X - .07f, .72f, X + .07f, .745f, PalmRgb(0xF4EAD2)); Picture(B, X - .07f, .2f, X + .07f, .38f, 0x7FC4D8, 0xE9B27A); }
        }
        else if (Kind == 1)
        {
            for (int32 R = 0; R < (bFar ? 1 : 2); ++R)
            {
                const float Y = R ? .58f : .24f;
                B.Line(.08f, Y, .92f, Y, .014f, PalmRgb(0xC99A3E));
                for (int32 N = 0; N < 13; ++N) { const float X = .1f + N * .063f; if (bFar && N > 3 && N < 9) continue; B.Shape({{-.32f, 0.f}, {.32f, 0.f}, {.5f, 1.f}, {-.5f, 1.f}}, X, Y + .02f, .09f + .17f * (R ? .9f : 1.f) * .7f, Times(PalmRgb(T.Goods[(N * 3 + R) % 4]), .82f + .2f * Chance(N, R, 9u)), false); }
            }
            if (bFar) { B.Box(.36f, .16f, .64f, .82f, PalmRgb(0xC99A3E), .14f); B.Box(.375f, .18f, .625f, .805f, PalmRgb(0xDCEBEE), PalmRgb(0x9ABAC2), .13f); }
        }
        else if (Kind == 2)
        {
            if (bFar)
            {
                B.Box(.14f, .16f, .72f, .52f, PalmRgb(0x7FC4D8)); B.Shape({{-1.f, -.3f}, {-.5f, -.7f}, {-.1f, -.2f}, {-.3f, .5f}, {-.8f, .3f}}, .36f, .34f, .15f, PalmRgb(0xE9D7A0)); B.Shape({{-.6f, -.6f}, {.5f, -.7f}, {.9f, 0.f}, {.2f, .7f}, {-.4f, .2f}}, .56f, .34f, .15f, PalmRgb(0xC8D79A)); B.Path({{-1.2f, .3f}, {-.2f, -.7f}, {1.2f, .1f}}, .46f, .34f, .14f, .008f, PalmRgb(0xC23A30)); B.Frame(.14f, .16f, .72f, .52f, .02f, PalmRgb(0x5A3A22));
                B.Box(.12f, .68f, .6f, .72f, PalmRgb(0xD8B27A)); B.Box(.14f, .72f, .58f, .95f, PalmRgb(0x8A5A32), PalmRgb(0x5E3A1E)); B.Box(.42f, .58f, .54f, .68f, PalmRgb(0xDAD6C6), .01f); B.Box(.435f, .595f, .525f, .66f, PalmRgb(0x2F6F58)); PalmShopArt::Palm(B, .88f, .94f, .5f, PalmRgb(0x2B5A34), -.4f);
            }
            else for (int32 K = 0; K < 3; ++K) { Picture(B, .1f + K * .29f, .2f, .32f + K * .29f, .52f, T.Goods[K], T.Goods[(K + 2) % 4]); B.Box(.12f + K * .29f, .7f, .3f + K * .29f, .92f, PalmRgb(0x8A949A), PalmRgb(0x66707A), .01f); }
        }
        else if (Kind == 3)
        {
            B.Box(.04f, .14f, .96f, .86f, PalmRgb(0xA49AD6), PalmRgb(0x5A4C92)); for (int32 K = 1; K < 4; ++K) B.Line(.04f + K * .23f, .14f, .04f + K * .23f, .86f, .008f, PalmRgb(0x2E2250)); B.Line(.04f, .62f, .96f, .62f, .016f, PalmRgb(0xE0B070));
        }
        else if (Kind == 4)
        {
            if (bFar) { Picture(B, .1f, .2f, .42f, .56f, T.Goods[0], T.Goods[2]); Picture(B, .54f, .16f, .9f, .6f, T.Goods[1], T.Goods[0]); }
            else for (int32 K = 0; K < 2; ++K) { Picture(B, .12f + K * .42f, .2f + .04f * K, .42f + K * .42f, .58f, T.Goods[(K + W) % 4], T.Goods[(K * 2 + 3) % 4]); B.Disc(.27f + K * .42f, .14f, .09f, .05f, PalmRgb(0xFFF4DC, .5f), .06f); }
            B.Box(.44f, .8f, .56f, .95f, PalmRgb(0xF8F6EE), PalmRgb(0xD8D2C4)); B.Disc(.5f, .74f, .05f, .07f, PalmRgb(0x2F6F78));
        }
        else
        {
            for (int32 R = 0; R < 5; ++R) { const float Y = .22f + R * .15f; B.Box(.05f, Y - .125f, .95f, Y, PalmRgb(0x2A2016, .55f)); for (int32 N = 0; N < 20; ++N) { const float X = .06f + N * .044f, High = .05f + .06f * Chance(N, R + W * 7, 2u); B.Box(X, Y - High, X + .036f, Y, Times(PalmRgb(T.Goods[(N * 7 + R * 3 + W) % 4]), .7f + .4f * Chance(R, N, 4u))); } B.Box(.05f, Y, .95f, Y + .014f, PalmRgb(0xB8925A)); }
            if (bFar) { B.Box(.2f, .7f, .78f, .73f, PalmRgb(0xD8B27A)); B.Box(.22f, .73f, .76f, .96f, PalmRgb(0x6A4A2A), PalmRgb(0x43290F)); }
        }
        B.Shade(1.07f, .76f);
        B.Corners(.48f);
    }
}
}

void Room(int32 Kind, TArray<FPalmPicture>& Walls)
{
    Kind = Round(Kind, Rooms);
    Walls.SetNum(5);
    for (FPalmPicture& Each : Walls) Each.Start(RoomWide, RoomWide, FColor(0, 0, 0, 255));
    if (Kind < 6) Home(Kind, Walls); else Trade(Kind - 6, Walls);
    // What was painted is plain colour. The lamp hangs from the ceiling: it is dark below and in the corners, and nothing in there is as bright as what lies in the street.
    for (int32 W = 0; W < Walls.Num(); ++W)
        for (int32 Y = 0; Y < RoomWide; ++Y)
            for (int32 X = 0; X < RoomWide; ++X)
            {
                const float U = (X + .5f) / RoomWide, V = (Y + .5f) / RoomWide, In = W == 0 ? 1.f : W < 3 ? U : V, Across = W == 0 || W > 2 ? 2.f * U - 1.f : 0.f;
                const float Falls = W == 3 ? 1.f : W == 4 ? .62f : FMath::Lerp(1.02f, .50f, FMath::Pow(V, 1.3f)), Away = 1.f - .34f * FMath::Square(W == 0 ? Across : 2.f * In - 1.f) - (W > 2 ? .22f * Across * Across : 0.f);
                FColor& C = Walls[W].Px[Y * RoomWide + X];
                const float Grey = .30f * C.R + .59f * C.G + .11f * C.B, Light = Falls * Away * .94f;
                const auto Part = [Grey, Light](uint8 Is, float Warm) { return uint8(FMath::Clamp(FMath::Lerp(Grey, float(Is), .68f) * Light * Warm, 0.f, 255.f)); };
                C = FColor(Part(C.R, 1.04f), Part(C.G, 1.f), Part(C.B, .92f), 255);
            }
}

void Cube(const TArray<FPalmPicture>& Walls, TArray<FPalmPicture>& Faces)
{
    // Turned as PalmShopArt::Room turns them: a cube is seen from its middle, and this one through a pane in its +Y side.
    Faces.SetNum(6);
    for (FPalmPicture& Each : Faces) Each.Start(RoomWide, RoomWide, FColor(0, 0, 0, 255));
    for (int32 Y = 0; Y < RoomWide; ++Y)
        for (int32 X = 0; X < RoomWide; ++X)
        {
            const int32 To = Y * RoomWide + X, Mirrored = RoomWide - 1 - X;
            Faces[0].Px[To] = Walls[1].Px[X * RoomWide + Y];
            Faces[1].Px[To] = Walls[2].Px[Mirrored * RoomWide + Y];
            Faces[3].Px[To] = Walls[0].Px[Y * RoomWide + Mirrored];
            Faces[4].Px[To] = Walls[3].Px[Y * RoomWide + Mirrored];
            Faces[5].Px[To] = Walls[4].Px[Y * RoomWide + X];
        }
}
}
