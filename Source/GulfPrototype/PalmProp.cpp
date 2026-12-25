#include "PalmProp.h"
#include "PalmPaper.h"
#include "PalmPicture.h"
#include "PalmPose.h"
#include "PalmPrint.h"
#include "PalmTiny.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"

namespace
{
TAutoConsoleVariable<int32> CVarDrops(TEXT("palm.Life.Drops"), 1, TEXT("1 = who takes fright drops what he holds, and it lies there; who has read his newspaper folds it and walks on with it in his hand. 0 = it is gone from his hands at once, as before."));
TAutoConsoleVariable<int32> CVarStrap(TEXT("palm.Life.Strap"), 1, TEXT("1 = the guitar hangs on a strap over his left shoulder, so he can wave with either hand. 0 = nothing holds it, as before."));
TAutoConsoleVariable<int32> CVarCanopy(TEXT("palm.Life.Canopy"), 1, TEXT("1 = an umbrella has eight panels of wet cloth over ribs, a crook for the hand and one of ten patterns, and is seen from seventy metres on. 0 = a flat cone on a stick from forty-five metres on, as before."));
TAutoConsoleVariable<int32> CVarPrint(TEXT("palm.Life.Print"), 1, TEXT("1 = what they read is a newspaper or a map of the town, printed on both sides, on paper that bows. 0 = two white boards with three grey bars on the outside, as before."));
constexpr int32 StrapPieces = 7;

enum EShape : uint8 { Cube, Cylinder, Cone, Sphere, ShapeCount };
enum EPaint : uint8 { White, Dark, Wafer, Newsprint, Ink, Grey, Black, Silver, Wood, Spruce, Pink, Mint, Vanilla, Red, Blue, Yellow, Green, PaintCount, Flavour = 100, Cloth };

const TCHAR* const ShapeNames[ShapeCount] = {TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"), TEXT("/Engine/BasicShapes/Cone.Cone"), TEXT("/Engine/BasicShapes/Sphere.Sphere")};
constexpr uint32 Colours[PaintCount] = {0xEFEAE0, 0x3B2A20, 0xC28A48, 0xCFC9B8, 0x26241F, 0x8C887E, 0x141414, 0xA9ABAE, 0x7C3A17, 0xC98A45, 0xE89AAB, 0x9FD6B6, 0xF0E2B4, 0xB3262A, 0x24507E, 0xD9A02B, 0x2E6B4A};

// Centimetres, in the space of the thing: X to where he looks, Y to his right, Z up. A cylinder and a cone stand along their Z.
struct FPart { EPalmProp Of; uint8 Shape, Paint; FVector3f At; FRotator3f Turn; FVector3f Size; };
const FPart AllParts[] = {
    {EPalmProp::Cup,      Cylinder, White,     {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Cup,      Cylinder, Dark,      {0.f, 0.f, 4.9f},    {0.f, 0.f, 0.f},    {6.4f, 6.4f, .4f}},
    {EPalmProp::IceCream, Cone,     Wafer,     {0.f, 0.f, 0.f},     {0.f, 0.f, 180.f},  {5.6f, 5.6f, 12.f}},
    {EPalmProp::IceCream, Sphere,   Flavour,   {0.f, 0.f, 7.6f},    {0.f, 0.f, 0.f},    {6.8f, 6.8f, 7.4f}},
    {EPalmProp::Paper,    Cube,     Newsprint, {0.f, -13.2f, 0.f},  {0.f, -12.f, 0.f},  {.4f, 27.f, 37.f}},
    {EPalmProp::Paper,    Cube,     Newsprint, {0.f, 13.2f, 0.f},   {0.f, 12.f, 0.f},   {.4f, 27.f, 37.f}},
    {EPalmProp::Paper,    Cube,     Ink,       {.4f, 13.2f, 13.f},  {0.f, 12.f, 0.f},   {.3f, 22.f, 4.5f}},
    {EPalmProp::Paper,    Cube,     Grey,      {.4f, 13.2f, -1.f},  {0.f, 12.f, 0.f},   {.3f, 20.f, 14.f}},
    {EPalmProp::Paper,    Cube,     Grey,      {.4f, -13.2f, 2.f},  {0.f, -12.f, 0.f},  {.3f, 8.f, 28.f}},
    {EPalmProp::Camera,   Cube,     Black,     {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {4.2f, 13.5f, 8.f}},
    {EPalmProp::Camera,   Cylinder, Black,     {4.4f, 0.f, -.5f},   {90.f, 0.f, 0.f},   {6.4f, 6.4f, 5.f}},
    {EPalmProp::Camera,   Cube,     Silver,    {0.f, 0.f, 4.8f},    {0.f, 0.f, 0.f},    {4.f, 6.f, 2.2f}},
    {EPalmProp::Tray,     Cylinder, Silver,    {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {36.f, 36.f, 1.2f}},
    {EPalmProp::Tray,     Cylinder, White,     {7.f, -6.f, 5.4f},   {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Tray,     Cylinder, White,     {-6.f, 6.f, 5.4f},   {0.f, 0.f, 0.f},    {7.4f, 7.4f, 9.5f}},
    {EPalmProp::Guitar,   Cylinder, Spruce,    {0.f, 11.f, 0.f},    {90.f, 0.f, 0.f},   {39.f, 39.f, 9.f}},
    {EPalmProp::Guitar,   Cylinder, Spruce,    {0.f, -12.f, 0.f},   {90.f, 0.f, 0.f},   {29.f, 29.f, 9.f}},
    {EPalmProp::Guitar,   Cylinder, Black,     {4.6f, -3.f, 0.f},   {90.f, 0.f, 0.f},   {9.f, 9.f, .6f}},
    {EPalmProp::Guitar,   Cube,     Wood,      {4.f, -46.f, 0.f},   {0.f, 0.f, 0.f},    {3.f, 60.f, 5.f}},
    {EPalmProp::Guitar,   Cube,     Wood,      {3.f, -82.f, 0.f},   {0.f, 0.f, 0.f},    {2.f, 15.f, 8.f}},
    {EPalmProp::Umbrella, Cylinder, Black,     {0.f, 0.f, 28.f},    {0.f, 0.f, 0.f},    {1.8f, 1.8f, 82.f}},
    {EPalmProp::Umbrella, Cone,     Cloth,     {0.f, 0.f, 72.f},    {0.f, 0.f, 0.f},    {114.f, 114.f, 25.f}},
    {EPalmProp::Case,     Cube,     Black,     {0.f, 0.f, 4.f},     {0.f, 0.f, 0.f},    {40.f, 106.f, 8.f}},
    {EPalmProp::Case,     Cube,     Red,       {0.f, 0.f, 8.2f},    {0.f, 0.f, 0.f},    {34.f, 100.f, .6f}},
    {EPalmProp::Case,     Cube,     Black,     {-26.f, 0.f, 22.f},  {-28.f, 0.f, 0.f},  {5.f, 106.f, 40.f}},
    {EPalmProp::Case,     Cube,     Newsprint, {5.f, 14.f, 8.8f},   {0.f, 24.f, 0.f},   {7.f, 15.f, .4f}},
    {EPalmProp::Case,     Cube,     Newsprint, {-4.f, -9.f, 8.8f},  {0.f, -37.f, 0.f},  {7.f, 15.f, .4f}},
    {EPalmProp::Case,     Cylinder, Silver,    {8.f, -24.f, 8.9f},  {0.f, 0.f, 0.f},    {4.f, 4.f, .6f}},
    {EPalmProp::Bag,      Cube,     Newsprint, {0.f, 0.f, -34.f},   {0.f, 0.f, 0.f},    {26.f, 10.f, 33.f}},
    {EPalmProp::Phone,    Cube,     Black,     {0.f, 0.f, 0.f},     {0.f, 0.f, 0.f},    {5.4f, 2.6f, 16.f}},
    {EPalmProp::Phone,    Cube,     Grey,      {0.f, -1.4f, -3.f},  {0.f, 0.f, 0.f},    {4.f, .4f, 6.f}},
    {EPalmProp::Phone,    Cylinder, Black,     {-1.8f, .3f, 11.f},  {0.f, 0.f, 0.f},    {1.1f, 1.1f, 7.f}},      // the aerial
};

// ---- The models. The same space as above.

enum EModel : int32 { Mug, ToGo, TallGlass, GuitarModel, StickModel, CanopyModel, TwoToneModel, ShopBagModel, BeachBagModel, RadioModel, ModelCount };

struct FTurned { double Z, R; };

// Turned about the upright axis, as on a potter's wheel.
void OnWheel(FPalmTiny& Out, TConstArrayView<FTurned> Line, int32 Sides, int32 Slot)
{
    const auto At = [&](int32 I, int32 S) { const double Angle = 2. * UE_DOUBLE_PI * (S % Sides) / Sides; return FVector(FMath::Cos(Angle) * Line[I].R, FMath::Sin(Angle) * Line[I].R, Line[I].Z); };
    for (int32 I = 0; I + 1 < Line.Num(); ++I)
        for (int32 S = 0; S < Sides; ++S)
        {
            if (Line[I].R <= 0.) Out.Tri(At(I, S), At(I + 1, S + 1), At(I + 1, S), Slot);
            else if (Line[I + 1].R <= 0.) Out.Tri(At(I, S), At(I, S + 1), At(I + 1, S), Slot);
            else Out.Quad(At(I, S), At(I, S + 1), At(I + 1, S + 1), At(I + 1, S), Slot);
        }
}

// A bar from A to B with a square section.
void PropBar(FPalmTiny& Out, const FVector& A, const FVector& B, double Half, int32 Slot)
{
    const FVector Way = (B - A).GetSafeNormal(), One = FVector::CrossProduct(Way, FMath::Abs(Way.Z) > .8 ? FVector::XAxisVector : FVector::ZAxisVector).GetSafeNormal() * Half, Two = FVector::CrossProduct(Way, One);
    const FVector Round[4] = {One + Two, One - Two, -One - Two, Two - One};
    for (int32 I = 0; I < 4; ++I) Out.Quad(A + Round[I], A + Round[(I + 1) % 4], B + Round[(I + 1) % 4], B + Round[I], Slot);
    Out.Quad(A + Round[0], A + Round[1], A + Round[2], A + Round[3], Slot);
    Out.Quad(B + Round[3], B + Round[2], B + Round[1], B + Round[0], Slot);
}

FPalmTiny MugShape()       // the glaze, the coffee
{
    FPalmTiny Out;
    OnWheel(Out, TArray<FTurned>{{-4., 0.}, {-4., 2.6}, {-3.5, 3.}, {4., 3.1}, {4., 2.75}, {2.7, 2.7}}, 22, 0);
    OnWheel(Out, TArray<FTurned>{{2.7, 2.7}, {2.7, 0.}}, 22, 1);
    FVector Last = FVector::ZeroVector;
    for (int32 I = 0; I <= 7; ++I)
    {
        const double Angle = FMath::DegreesToRadians(-85. + 170. * I / 7.);
        const FVector P(2.9 + 2.1 * FMath::Cos(Angle), 0., .1 + 2.4 * FMath::Sin(Angle));
        if (I) PropBar(Out, Last, P, .38, 0);
        Last = P;
    }
    return Out;
}

FPalmTiny ToGoShape()      // the cup, the lid, the sleeve
{
    FPalmTiny Out;
    OnWheel(Out, TArray<FTurned>{{-5., 0.}, {-5., 2.35}, {4.6, 3.1}}, 22, 0);
    OnWheel(Out, TArray<FTurned>{{4.5, 3.1}, {4.5, 3.32}, {5.1, 3.32}, {5.3, 2.8}, {5.8, 2.7}, {5.8, 0.}}, 22, 1);
    OnWheel(Out, TArray<FTurned>{{-2.4, 2.5}, {-2.4, 2.68}, {2.2, 3.04}, {2.2, 2.85}}, 22, 2);
    return Out;
}

// What hangs from a hand. The middle of the handle is the origin, X the way he walks.

// A round plate on one of the two broad sides, which is Off from the middle.
void PropPlate(FPalmTiny& Out, double X, double Z, double Radius, double Off, int32 Sides, int32 Slot)
{
    const auto At = [&](int32 S) { const double Angle = 2. * UE_DOUBLE_PI * S / Sides; return FVector(X + FMath::Cos(Angle) * Radius, Off, Z + FMath::Sin(Angle) * Radius); };
    for (int32 S = 0; S < Sides; ++S) Out.Tri(FVector(X, Off, Z), At(S), At(S + 1), Slot);
}

FPalmTiny ShopBagShape()    // the paper, what is printed on it, the cords and the lower stripe, the tissue paper
{
    FPalmTiny Out;
    constexpr double Top = -17., Foot = -51.;
    // The narrow sides are folded inwards towards the top.
    const auto Round = [](double Z, int32 I)
    {
        const double U = (Z - Foot) / (Top - Foot), A = 12.6 + .9 * U, B = 4.8 + .7 * U, In = 2.6 * U;
        const FVector Line[6] = {{A, B, Z}, {A - In, 0., Z}, {A, -B, Z}, {-A, -B, Z}, {-A + In, 0., Z}, {-A, B, Z}};
        return Line[I % 6];
    };
    for (int32 I = 0; I < 6; ++I) Out.Quad(Round(Foot, I), Round(Foot, I + 1), Round(Top, I + 1), Round(Top, I), 0);
    Out.Quad(Round(Foot, 0), Round(Foot, 2), Round(Foot, 3), Round(Foot, 5), 0);
    for (const double Side : {-1., 1.})
    {
        const auto Skin = [Side](double X, double Z) { return FVector(X, Side * (4.8 + .7 * (Z - Foot) / (Top - Foot) + .14), Z); };
        // A low sun and its two stripes on the water.
        for (int32 S = 0; S < 12; ++S)
        {
            const auto Sun = [&Skin](int32 K) { const double Angle = UE_DOUBLE_PI * K / 12.; return Skin(FMath::Cos(Angle) * 6.4, -34. + FMath::Sin(Angle) * 6.4); };
            Out.Tri(Skin(0., -34.), Sun(S), Sun(S + 1), 1);
        }
        for (const FVector2D& Bar : {FVector2D(-35.2, 7.4), FVector2D(-37.6, 5.2)}) Out.Quad(Skin(-Bar.Y, Bar.X - 1.3), Skin(Bar.Y, Bar.X - 1.3), Skin(Bar.Y, Bar.X), Skin(-Bar.Y, Bar.X), 1);
        Out.Quad(Skin(-12.6, -50.8), Skin(12.6, -50.8), Skin(12.7, -45.5), Skin(-12.7, -45.5), 2);
        for (const double End : {-1., 1.})
        {
            PropBar(Out, FVector(End * 6.6, Side * 5.3, Top - 1.5), FVector(End * 5.6, Side * 3., -7.), .3, 2);
            PropBar(Out, FVector(End * 5.6, Side * 3., -7.), FVector(End * 2.6, Side * .5, 0.), .3, 2);
        }
        PropBar(Out, FVector(-2.6, Side * .5, 0.), FVector(2.6, Side * .5, 0.), .3, 2);
    }
    static constexpr double Peaks[5][3] = {{-9., -1.5, 5.}, {-4.5, 1.8, 7.5}, {.5, -1.2, 6.}, {5., 1.6, 8.}, {9.5, -.6, 4.5}};
    for (const double (&Peak)[3] : Peaks) for (const double Lean : {-1., 1.}) Out.Tri(FVector(Peak[0] - 3.6, Lean * 3.8, Top - 2.), FVector(Peak[0] + 3.6, Lean * 3.2, Top - 2.), FVector(Peak[0] + Lean, Peak[1], Top + Peak[2]), 3);
    return Out;
}

FPalmTiny BeachBagShape()   // the cloth, its stripes and straps, the towel, the stripes of the towel
{
    FPalmTiny Out;
    struct FBand { double Z, A, B; };
    static constexpr FBand Bands[] = {{-22., 18.5, 4.2}, {-27., 18.8, 6.4}, {-33., 18.6, 7.3}, {-38., 18.2, 7.6}, {-44., 17.4, 7.4}, {-49., 15.6, 6.2}, {-52., 12.4, 3.8}};
    constexpr int32 Sides = 18, Count = UE_ARRAY_COUNT(Bands);
    const auto At = [](int32 I, int32 S)
    {
        const double Angle = 2. * UE_DOUBLE_PI * (S % Sides) / Sides, C = FMath::Cos(Angle), N = FMath::Sin(Angle);
        return FVector(FMath::Sign(C) * FMath::Pow(FMath::Abs(C), .62) * Bands[I].A, FMath::Sign(N) * FMath::Pow(FMath::Abs(N), .8) * Bands[I].B, Bands[I].Z);
    };
    for (int32 I = 0; I + 1 < Count; ++I)
        for (int32 S = 0; S < Sides; ++S) Out.Quad(At(I + 1, S), At(I + 1, S + 1), At(I, S + 1), At(I, S), I == 1 || I == 3 ? 1 : 0);
    for (int32 S = 0; S < Sides; ++S) Out.Tri(FVector(0., 0., Bands[Count - 1].Z), At(Count - 1, S), At(Count - 1, S + 1), 0);
    for (const double Side : {-1., 1.})
    {
        for (const double End : {-1., 1.})
        {
            PropBar(Out, FVector(End * 9.5, Side * 5.4, -26.), FVector(End * 8.2, Side * 3.6, -13.), .75, 1);
            PropBar(Out, FVector(End * 8.2, Side * 3.6, -13.), FVector(End * 3.4, Side * .8, -.4), .7, 1);
        }
        PropBar(Out, FVector(-3.4, Side * .8, -.4), FVector(3.4, Side * .8, -.4), .7, 1);
    }
    // The towel, rolled up, looks out of it.
    constexpr int32 Rolls = 10, Rings = 6;
    const auto Roll = [](int32 R, int32 S) { const double Angle = 2. * UE_DOUBLE_PI * (S % Rolls) / Rolls; return FVector(-14. + 28. * R / Rings, 3.7 * FMath::Cos(Angle), -21. + 4.4 * FMath::Sin(Angle)); };
    for (int32 R = 0; R < Rings; ++R) for (int32 S = 0; S < Rolls; ++S) Out.Quad(Roll(R, S), Roll(R + 1, S), Roll(R + 1, S + 1), Roll(R, S + 1), R % 2 ? 3 : 2);
    for (const int32 R : {0, Rings}) for (int32 S = 0; S < Rolls; ++S) Out.Tri(FVector(-14. + 28. * R / Rings, 0., -21.), Roll(R, S), Roll(R, S + 1), 2);
    return Out;
}

FPalmTiny RadioShape()      // the body, the bright metal, the cloth before the loudspeakers, the scale
{
    FPalmTiny Out;
    Out.Box(FVector(0., 0., -18.5), FVector(22., 5.2, 11.5), 0);
    PropBar(Out, FVector(-15., 0., 0.), FVector(15., 0., 0.), .95, 0);
    for (const double End : {-1., 1.}) PropBar(Out, FVector(End * 15., 0., .9), FVector(End * 15., 0., -7.5), .8, 1);
    for (const double Side : {-1., 1.})
    {
        const double Skin = Side * 5.2;
        Out.Box(FVector(0., Skin, -29.2), FVector(21., .25, .5), 1);
        Out.Box(FVector(0., Skin, -12.9), FVector(21., .25, .35), 1);
        for (const double End : {-1., 1.})
        {
            PropPlate(Out, End * 13.2, -20.8, 7.7, Skin + Side * .25, 20, 1);
            PropPlate(Out, End * 13.2, -20.8, 6.9, Skin + Side * .4, 20, 2);
            PropPlate(Out, End * 13.2, -20.8, 2.3, Skin + Side * .55, 12, 1);
        }
        // The window of the cassette, the keys under it, the scale and the two knobs.
        Out.Box(FVector(0., Skin, -18.6), FVector(4.9, .5, 3.2), 1);
        Out.Box(FVector(0., Skin, -18.6), FVector(4.2, .75, 2.5), 2);
        for (int32 Key = 0; Key < 5; ++Key) Out.Box(FVector(-4. + 2. * Key, Skin + Side * .3, -24.3), FVector(.75, .7, .9), 1);
        Out.Box(FVector(-3., Skin, -10.), FVector(12., .35, 1.35), 3);
        for (const double X : {12.4, 17.}) PropPlate(Out, X, -10., 1.6, Skin + Side * .8, 10, 1);
    }
    PropBar(Out, FVector(19., -3.6, -6.6), FVector(-13., -3.6, -6.2), .28, 1);        // the aerial, pushed in and folded down
    return Out;
}

FPalmTiny GlassShape()     // the juice, the glass above and below it, the straw
{
    FPalmTiny Out;
    OnWheel(Out, TArray<FTurned>{{-4.6, 2.35}, {3.8, 2.8}, {3.8, 0.}}, 22, 0);
    OnWheel(Out, TArray<FTurned>{{-5.4, 0.}, {-5.4, 2.45}, {-4.6, 2.5}, {-4.6, 2.35}}, 22, 1);
    OnWheel(Out, TArray<FTurned>{{3.8, 2.8}, {5.2, 2.95}, {5.2, 2.8}, {3.8, 2.65}}, 22, 1);
    PropBar(Out, FVector(-.6, .3, 3.), FVector(2.9, -.8, 9.6), .28, 2);
    return Out;
}

FPalmTiny GuitarShape()    // the top, the sides and the neck, the fingerboard, the hole, the metal, the nut
{
    FPalmTiny Out;
    struct FWaist { double Y, W; };
    static constexpr FWaist Line[] = {{31., 0.}, {30.3, 6.}, {28.5, 10.8}, {25., 15.2}, {20., 18.2}, {13., 19.5}, {7., 18.6}, {2., 15.6}, {-2., 13.2}, {-6., 12.3}, {-10., 12.9}, {-15., 14.3}, {-20., 14.1}, {-24., 11.6}, {-26.6, 7.}, {-27.4, 3.2}, {-27.5, 0.}};
    constexpr double Front = 4.5, Rim = 4.1, Behind = -4.6;
    for (int32 I = 0; I + 1 < int32(UE_ARRAY_COUNT(Line)); ++I)
    {
        const FWaist &A = Line[I], &B = Line[I + 1];
        Out.Quad(FVector(Front, A.Y, -A.W), FVector(Front, A.Y, A.W), FVector(Front, B.Y, B.W), FVector(Front, B.Y, -B.W), 0);
        Out.Quad(FVector(Behind, A.Y, -A.W), FVector(Behind, A.Y, A.W), FVector(Behind, B.Y, B.W), FVector(Behind, B.Y, -B.W), 1);
        for (const double Side : {-1., 1.})
        {
            Out.Quad(FVector(Front, A.Y, A.W * Side), FVector(Front, B.Y, B.W * Side), FVector(Rim, B.Y, B.W * Side), FVector(Rim, A.Y, A.W * Side), 5);     // the pale edge
            Out.Quad(FVector(Rim, A.Y, A.W * Side), FVector(Rim, B.Y, B.W * Side), FVector(Behind, B.Y, B.W * Side), FVector(Behind, A.Y, A.W * Side), 1);
        }
    }
    const auto Disc = [&Out](double X, double Y, double R, int32 Slot)
    {
        for (int32 S = 0; S < 20; ++S)
        {
            const double A = UE_DOUBLE_PI * S / 10., B = UE_DOUBLE_PI * (S + 1) / 10.;
            Out.Tri(FVector(X, Y, 0.), FVector(X, Y + R * FMath::Cos(A), R * FMath::Sin(A)), FVector(X, Y + R * FMath::Cos(B), R * FMath::Sin(B)), Slot);
        }
    };
    constexpr double Nut = -76., Saddle = 17.;
    Disc(Front + .06, -4.5, 5.6, 2);
    Disc(Front + .12, -4.5, 4.7, 3);
    Out.Box(FVector(Front + .5, Saddle, 0.), FVector(.5, 1.5, 7.5), 2);
    Out.Box(FVector(Front + 1.1, Saddle, 0.), FVector(.25, .25, 3.4), 5);
    Out.Box(FVector(Front + .5, (Nut - 10.) * .5, 0.), FVector(.5, (-10. - Nut) * .5, 2.7), 2);
    Out.Box(FVector(3., (Nut - 25.) * .5, 0.), FVector(1.1, (-25. - Nut) * .5, 2.3), 1);
    Out.Box(FVector(Front + .8, Nut, 0.), FVector(.5, .3, 2.6), 5);
    Out.Quad(FVector(4.6, Nut, -2.8), FVector(4.6, Nut, 2.8), FVector(2., Nut - 18., 3.9), FVector(2., Nut - 18., -3.9), 2);      // the head leans back
    Out.Quad(FVector(3., Nut, -2.8), FVector(3., Nut, 2.8), FVector(.4, Nut - 18., 3.9), FVector(.4, Nut - 18., -3.9), 1);
    for (const double Side : {-1., 1.}) Out.Quad(FVector(4.6, Nut, 2.8 * Side), FVector(2., Nut - 18., 3.9 * Side), FVector(.4, Nut - 18., 3.9 * Side), FVector(3., Nut, 2.8 * Side), 1);
    Out.Quad(FVector(2., Nut - 18., -3.9), FVector(2., Nut - 18., 3.9), FVector(.4, Nut - 18., 3.9), FVector(.4, Nut - 18., -3.9), 1);
    for (int32 Fret = 1; Fret <= 14; ++Fret) Out.Box(FVector(Front + 1.03, Nut + (Saddle - Nut) * (1. - FMath::Pow(2., -Fret / 12.)), 0.), FVector(.06, .1, 2.6), 4);
    for (int32 I = 0; I < 6; ++I)
    {
        const double Z = (I - 2.5) * .82, Thick = .05 + .012 * I;
        PropBar(Out, FVector(Front + 1.35, Nut, Z), FVector(Front + 1.45, Saddle, Z), Thick, 4);
        const double Peg = Nut - 4. - 5. * (I % 3), Side = I < 3 ? -1. : 1., Up = 4.6 - 2.6 * (Nut - Peg) / 18.;
        PropBar(Out, FVector(Front + 1.35, Nut, Z), FVector(Up + .4, Peg, Side * 1.7), Thick, 4);
        PropBar(Out, FVector(Up - .8, Peg, Side * 3.), FVector(Up - .8, Peg, Side * 5.4), .3, 4);
        Out.Box(FVector(Up - .8, Peg, Side * 6.), FVector(.45, .9, .6), 5);
    }
    return Out;
}

// The two parts of an umbrella have their middles where the plain cylinder and the plain cone have theirs, so that it opens and falls like those.
constexpr double StickMiddle = 28., CanopyWide = 57., CanopyHigh = 28.;

// A point of the cloth. U: 0 at the top, 1 at the rim. Part: 0 to 8 round it, a rib at every whole number; between them it is drawn tight, and its edge curves in. Under: so far below it.
FVector OnCanopy(double U, double Part, double Under)
{
    constexpr double Bends = 1.08;
    const double Angle = U * Bends, Across = 2. * FMath::Frac(Part) - 1., Round = UE_DOUBLE_PI * Part / 4., Loose = U * U * U * (1. - Across * Across);
    const double Tight = FMath::Lerp(1., FMath::Cos(UE_DOUBLE_PI / 8.) / FMath::Cos(UE_DOUBLE_PI / 8. * Across), FMath::Min(1., U * 1.7));
    const double Wide = CanopyWide * FMath::Sin(Angle) / FMath::Sin(Bends) * Tight * (1. - .055 * Loose) - Under;
    return FVector(FMath::Cos(Round) * Wide, FMath::Sin(Round) * Wide, CanopyHigh * ((FMath::Cos(Angle) - FMath::Cos(Bends)) / (1. - FMath::Cos(Bends)) - .5) + 1.7 * Loose - Under);
}

// Which way the cloth looks there, from a small cross on it that does not reach over a rib: there it has an edge.
FVector3f ClothUp(double U, double Part, int32 Panel)
{
    if (U < .01) return FVector3f::UpVector;
    constexpr double Step = .004;
    const FVector Down = OnCanopy(U + Step, Part, 0.) - OnCanopy(U - Step, Part, 0.);
    const FVector Round = OnCanopy(U, FMath::Min(Part + Step, Panel + .99998), 0.) - OnCanopy(U, FMath::Max(Part - Step, Panel + .00001), 0.);
    const FVector Up = FVector::CrossProduct(Down, Round).GetSafeNormal();
    return FVector3f(Up.Z < 0. ? -Up : Up);
}

FPalmTiny CanopyShape(bool bTwoTone, TArray<FVector3f>& Soft)       // the cloth, the ribs, the cloth of every second panel. Soft: which way the cloth looks at the corners of the triangles
{
    FPalmTiny Out;
    constexpr int32 Rings = 9, Strips = 4;
    for (int32 Panel = 0; Panel < 8; ++Panel)
    {
        const int32 Slot = bTwoTone && Panel % 2 ? 2 : 0;
        for (int32 R = 0; R < Rings; ++R)
            for (int32 S = 0; S < Strips; ++S)
            {
                // Just short of the next rib: there the point belongs to the next panel already.
                const double U = double(R) / Rings, V = double(R + 1) / Rings, A = Panel + S * .99999 / Strips, B = Panel + (S + 1) * .99999 / Strips;
                const int32 From = Out.Tris.Num() * 3;
                if (R == 0) Out.Tri(OnCanopy(0., A, 0.), OnCanopy(V, A, 0.), OnCanopy(V, B, 0.), Slot);
                else Out.Quad(OnCanopy(U, A, 0.), OnCanopy(V, A, 0.), OnCanopy(V, B, 0.), OnCanopy(U, B, 0.), Slot);
                const FVector3f Ups[] = {ClothUp(U, A, Panel), ClothUp(V, A, Panel), ClothUp(V, B, Panel), ClothUp(U, B, Panel)};
                static constexpr int32 Corners[] = {0, 1, 2, 0, 2, 3};
                Soft.SetNumZeroed(Out.Tris.Num() * 3);
                for (int32 K = From; K < Soft.Num(); ++K) Soft[K] = Ups[Corners[K - From]];
            }
        for (int32 R = 0; R < 5; ++R) PropBar(Out, OnCanopy(.03 + .97 * R / 5., Panel, .45), OnCanopy(.03 + .97 * (R + 1) / 5., Panel, .45), .2, 1);
        const double Round = UE_DOUBLE_PI * Panel / 4.;
        PropBar(Out, FVector(1.1 * FMath::Cos(Round), 1.1 * FMath::Sin(Round), -5.), OnCanopy(.52, Panel, .9), .15, 1);
    }
    OnWheel(Out, TArray<FTurned>{{-6.4, .75}, {-6.4, 1.3}, {-4.2, 1.3}, {-4.2, .75}}, 10, 1);
    OnWheel(Out, TArray<FTurned>{{13.6, 1.5}, {14.6, .9}, {20., .4}, {20.4, 0.}}, 10, 1);
    return Out;
}

// As FPalmTiny::Make does it, but the cloth is not flat from corner to corner: on flat triangles the light of a street lamp lay in hard squares.
UStaticMesh* CanopyMesh(UObject* Outer, bool bTwoTone, TConstArrayView<UMaterialInterface*> Slots)
{
    TArray<FVector3f> Soft;
    const FPalmTiny Flat = CanopyShape(bTwoTone, Soft);
    FMeshDescription Shape;
    FStaticMeshAttributes Parts(Shape);
    Parts.Register();
    Parts.GetVertexInstanceUVs().SetNumChannels(1);
    auto Ps = Parts.GetVertexPositions();
    auto Nor = Parts.GetVertexInstanceNormals(); auto Tan = Parts.GetVertexInstanceTangents(); auto Sign = Parts.GetVertexInstanceBinormalSigns();
    auto Uvs = Parts.GetVertexInstanceUVs(); auto Whites = Parts.GetVertexInstanceColors();

    UStaticMesh* const Mesh = NewObject<UStaticMesh>(Outer, NAME_None, RF_Transient);
    Mesh->bSupportRayTracing = false;
    TArray<FPolygonGroupID> Groups;
    for (int32 S = 0; S < Slots.Num(); ++S)
    {
        const FName Name(*FString::Printf(TEXT("S%d"), S));
        Mesh->GetStaticMaterials().Add_GetRef(FStaticMaterial(Slots[S], Name)).UVChannelData = FMeshUVChannelInfo(100.f);
        Groups.Add(Shape.CreatePolygonGroup());
        Parts.GetPolygonGroupMaterialSlotNames()[Groups[S]] = Name;
    }
    for (int32 I = 0; I < Flat.Tris.Num(); ++I)
    {
        const FPalmTiny::FTri& T = Flat.Tris[I];
        const FVector3f N = FVector3f::CrossProduct(T.P[2] - T.P[0], T.P[1] - T.P[0]).GetSafeNormal(), Along = (T.P[1] - T.P[0]).GetSafeNormal();
        if (N.IsNearlyZero() || !Groups.IsValidIndex(T.Slot)) continue;
        for (int32 Face = 0; Face < 2; ++Face)
        {
            FVertexInstanceID V[3];
            for (int32 K = 0; K < 3; ++K)
            {
                const int32 From = Face ? 2 - K : K, Which = I * 3 + From;
                FVector3f Up = Soft.IsValidIndex(Which) && !Soft[Which].IsNearlyZero() ? Soft[Which] : N;
                if (FVector3f::DotProduct(Up, N) < 0.f) Up = -Up;
                const FVertexID Point = Shape.CreateVertex();
                Ps[Point] = T.P[From];
                V[K] = Shape.CreateVertexInstance(Point);
                Nor[V[K]] = Face ? -Up : Up;
                Tan[V[K]] = (Along - Up * FVector3f::DotProduct(Along, Up)).GetSafeNormal();
                Sign[V[K]] = 1.f;
                Whites[V[K]] = FVector4f(1.f, 1.f, 1.f, 1.f);
                Uvs.Set(V[K], 0, T.Uv[From]);
            }
            Shape.CreateTriangle(Groups[T.Slot], TArrayView<const FVertexInstanceID>(V, 3));
        }
    }
    UStaticMesh::FBuildMeshDescriptionsParams Build;
    Build.bMarkPackageDirty = false; Build.bCommitMeshDescription = false; Build.bFastBuild = true; Build.bBuildSimpleCollision = false;
    UStaticMesh::FBuildMeshDescriptionsLODParams Lod;
    Lod.bUseFullPrecisionUVs = true;
    Build.PerLODOverrides.Add(Lod);
    return Mesh->BuildFromMeshDescriptions({&Shape}, Build) ? Mesh : nullptr;
}

FPalmTiny StickShape()     // all of one paint
{
    FPalmTiny Out;
    OnWheel(Out, TArray<FTurned>{{7. - StickMiddle, .55}, {85. - StickMiddle, .55}}, 8, 0);
    OnWheel(Out, TArray<FTurned>{{-13. - StickMiddle, 1.15}, {6. - StickMiddle, 1.25}, {7. - StickMiddle, .55}}, 12, 0);
    FVector Last(0., 0., -12.6 - StickMiddle);
    for (int32 I = 1; I <= 9; ++I)
    {
        const double Angle = UE_DOUBLE_PI * I / 8.;
        const FVector P(3.6 - 3.6 * FMath::Cos(FMath::Min(Angle, UE_DOUBLE_PI)), 0., -13. - StickMiddle - 3.6 * FMath::Sin(FMath::Min(Angle, UE_DOUBLE_PI)) + (I == 9 ? 2.4 : 0.));
        PropBar(Out, Last, P, .98, 0);
        Last = P;
    }
    return Out;
}

// Half of an open paper, of the newspaper (Sheet 0) or the map, about its own middle: Side -1 is the half on his left. It bows out between the fold and his hand, and the corner above leans away from him.
FPalmTiny PageShape(int32 Sheet, double Side)
{
    FPalmTiny Out;
    constexpr int32 Columns = 6, Rows = 5;
    const double Thick = Sheet == 0 ? .16 : .05;
    const auto At = [&](int32 C, int32 R, double X)
    {
        const double S = double(C) / Columns, T = double(R) / Rows;
        return FVector(X + 1.4 * FMath::Sin(UE_DOUBLE_PI * S) * (.6 + .4 * T) + 2.4 * S * S * (1. - T) * (1. - T) + .35 * FMath::Sin(7. * S + 5. * T + 2. * Sheet), Side * 27. * (S - .5), 37. * (.5 - T));
    };
    const auto Uv = [&](int32 C, int32 R, bool bOutside) { return FVector2f(float(.5 + (bOutside ? -.5 : .5) * Side * C / Columns), (Sheet * 2 + (bOutside ? 0 : 1) + float(R) / Rows) / PalmPrint::Sides); };
    const auto Put = [&Out](const FVector& A, const FVector& B, const FVector& C, const FVector2f& UvA, const FVector2f& UvB, const FVector2f& UvC)
    {
        FPalmTiny::FTri& T = Out.Tris.AddDefaulted_GetRef();
        T.P[0] = FVector3f(A); T.P[1] = FVector3f(B); T.P[2] = FVector3f(C);
        T.Uv[0] = UvA; T.Uv[1] = UvB; T.Uv[2] = UvC;
    };
    for (const bool bOutside : {true, false})
        for (int32 C = 0; C < Columns; ++C)
            for (int32 R = 0; R < Rows; ++R)
            {
                // Its face to the front on the outside, to him on the inside.
                const bool bTurn = (Side > 0.) != bOutside;
                const int32 C0 = bTurn ? C + 1 : C, C1 = bTurn ? C : C + 1;
                const double X = bOutside ? Thick : -Thick;
                Put(At(C0, R, X), At(C1, R, X), At(C1, R + 1, X), Uv(C0, R, bOutside), Uv(C1, R, bOutside), Uv(C1, R + 1, bOutside));
                Put(At(C0, R, X), At(C1, R + 1, X), At(C0, R + 1, X), Uv(C0, R, bOutside), Uv(C1, R + 1, bOutside), Uv(C0, R + 1, bOutside));
            }
    // The edge all round, seen from either side of it, of the bare paper in the margin.
    const FVector2f Bare(.5f - float(Side) * .02f, (Sheet * 2 + .006f) / PalmPrint::Sides);
    const auto Rim = [&](int32 C0, int32 R0, int32 C1, int32 R1)
    {
        const FVector A = At(C0, R0, Thick), B = At(C1, R1, Thick), C = At(C1, R1, -Thick), D = At(C0, R0, -Thick);
        Put(A, B, C, Bare, Bare, Bare); Put(A, C, D, Bare, Bare, Bare); Put(C, B, A, Bare, Bare, Bare); Put(D, C, A, Bare, Bare, Bare);
    };
    for (int32 C = 0; C < Columns; ++C) for (const int32 R : {0, Rows}) Rim(C, R, C + 1, R);
    for (int32 R = 0; R < Rows; ++R) Rim(Columns, R, Columns, R + 1);
    return Out;
}

// Which paints of the shop it has; the second one is that of every other panel, or none. Most people have a dark one.
struct FPattern { int8 Cloth, Other; };
constexpr FPattern Patterns[] = {{15, -1}, {18, 19}, {16, -1}, {15, -1}, {17, -1}, {20, 19}, {15, -1}, {22, -1}, {16, 19}, {21, -1}};
constexpr int32 RibPaint = 23, StickPaint = 24;
}

bool FPalmPropShop::Open(UObject& Owner, TArray<TObjectPtr<UObject>>& Kept)
{
    if (IsOpen()) return true;
    UMaterialInterface* const Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    TArray<UStaticMesh*> Found;
    for (const TCHAR* const Name : ShapeNames) if (UStaticMesh* const Mesh = LoadObject<UStaticMesh>(nullptr, Name)) Found.Add(Mesh);
    if (!Plain || Found.Num() != ShapeCount) return false;
    for (const uint32 Hex : Colours)
    {
        UMaterialInstanceDynamic* const Paint = UMaterialInstanceDynamic::Create(Plain, &Owner);
        Paint->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor(uint8(Hex >> 16), uint8(Hex >> 8), uint8(Hex))));
        Paints.Add(Paint);
        Kept.Add(Paint);
    }
    for (UStaticMesh* const Mesh : Found) Kept.Add(Mesh);
    Shapes = MoveTemp(Found);
    if (CVarPrint.GetValueOnGameThread() != 0)
    {
        Drawn = MakeShared<TArray<TArray<FColor>>, ESPMode::ThreadSafe>();
        Drawing = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Drawn] { PalmPrint::Draw(*Into); }, LowLevelTasks::ETaskPriority::BackgroundNormal);
    }

    // The models. Without the paint for them the plain shapes do.
    struct FGlaze { uint32 Hex; float Rough; };
    static constexpr FGlaze Tints[] = {{0xE9E2D3, .35f}, {0xB4573A, .35f}, {0x2F6E73, .35f}, {0xE8E4DA, .8f}, {0x2A2320, .3f}, {0xB98A55, .9f}, {0xE08A2A, .2f}, {0xC9D6D6, .1f}, {0xC94B5B, .5f},
        {0xD39A52, .3f}, {0x6B3418, .3f}, {0x2B1C14, .5f}, {0x0B0908, .9f}, {0xB9B6AC, .25f}, {0xE4DCC6, .5f},
        {0x1A1B1F, .3f}, {0x1D2E52, .3f}, {0x8F2027, .3f}, {0x1F8E95, .32f}, {0xE4DFD2, .36f}, {0xD6553C, .32f}, {0xC78E27, .32f}, {0x20503A, .3f}, {0x7B7E83, .28f}, {0x24170F, .3f},      // from the fifteenth on for umbrellas, wet
        {0xA9835A, .85f}, {0xE6E2D8, .55f}, {0xE07A6A, .55f}, {0x2E8F90, .6f}, {0xD3C5A8, .95f}, {0x25355A, .9f}, {0x17181B, .38f}, {0xA7AAAD, .28f}, {0x0D0D0E, .95f}, {0xE9C9BF, .7f}, {0xD9A441, .5f}};      // and from the twenty-fifth on for bags
    for (const FGlaze& Each : Tints)
    {
        UMaterialInstanceDynamic* const Paint = PalmTinyPaint(&Owner, FLinearColor::FromSRGBColor(FColor(uint8(Each.Hex >> 16), uint8(Each.Hex >> 8), uint8(Each.Hex))), Each.Rough);
        if (!Paint) { Glazes.Reset(); return true; }
        Glazes.Add(Paint);
        Kept.Add(Paint);
    }
    UMaterialInterface* const OfMug[] = {Glazes[0], Glazes[4]}, *const OfToGo[] = {Glazes[3], Glazes[4], Glazes[5]}, *const OfGlass[] = {Glazes[6], Glazes[7], Glazes[8]};
    UMaterialInterface* const OfGuitar[] = {Glazes[9], Glazes[10], Glazes[11], Glazes[12], Glazes[13], Glazes[14]};
    UMaterialInterface* const OfStick[] = {Glazes[StickPaint]}, *const OfCanopy[] = {Glazes[15], Glazes[RibPaint], Glazes[19]};
    UMaterialInterface* const OfShopBag[] = {Glazes[26], Glazes[27], Glazes[28], Glazes[34]}, *const OfBeachBag[] = {Glazes[29], Glazes[30], Glazes[27], Glazes[26]}, *const OfRadio[] = {Glazes[31], Glazes[32], Glazes[33], Glazes[35]};
    Models = {MugShape().Make(&Owner, OfMug), ToGoShape().Make(&Owner, OfToGo), GlassShape().Make(&Owner, OfGlass), GuitarShape().Make(&Owner, OfGuitar),
        StickShape().Make(&Owner, OfStick), CanopyMesh(&Owner, false, MakeArrayView(OfCanopy, 2)), CanopyMesh(&Owner, true, OfCanopy),
        ShopBagShape().Make(&Owner, OfShopBag), BeachBagShape().Make(&Owner, OfBeachBag), RadioShape().Make(&Owner, OfRadio)};
    if (Models.Contains(nullptr)) Models.Reset();
    for (UStaticMesh* const Mesh : Models) Kept.Add(Mesh);
    return true;
}

bool FPalmPropShop::Finish(UObject& Owner, TArray<TObjectPtr<UObject>>& Kept)
{
    if (!Drawn) return true;
    if (!Drawing.IsCompleted()) return false;
    if (!Print)
    {
        // The picture in one frame, the pages in the next.
        UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CasualRoster/PrototypeMaterials/M_Preset_Solid.M_Preset_Solid"));
        UTexture2D* const Picture = Base ? FPalmPaper::Texture(FIntPoint(PalmPrint::Wide, PalmPrint::High * PalmPrint::Sides), *Drawn, true) : nullptr;
        TArray<FColor> Even;
        Even.Init(FColor(128, 128, 255, 255), 16);
        PalmPicture::FSizes Sizes;
        PalmPicture::Shrink(MoveTemp(Even), 4, 4, PalmPicture::EUse::Data, Sizes);
        UTexture2D* const Flat = Picture ? PalmPicture::Make(Sizes) : nullptr;
        Print = Flat ? UMaterialInstanceDynamic::Create(Base, &Owner) : nullptr;
        if (!Print) { Drawn.Reset(); return true; }
        Print->SetTextureParameterValue(TEXT("ColorMap"), Picture);
        Print->SetTextureParameterValue(TEXT("NormalMap"), Flat);
        Print->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.86f, .86f, .86f, 1.f));       // in the sun white paper would be brighter than the sky
        Print->SetScalarParameterValue(TEXT("Roughness"), .82f);
        Print->SetScalarParameterValue(TEXT("Metallic"), 0.f);
        Kept.Add(Print);
        return false;
    }
    Drawn.Reset();
    UMaterialInterface* const Slots[] = {Print};
    for (int32 I = 0; I < 4; ++I) Pages.Add(PageShape(I / 2, I % 2 ? 1. : -1.).Make(&Owner, Slots, false));
    if (Pages.Contains(nullptr)) Pages.Reset();
    for (UStaticMesh* const Mesh : Pages) Kept.Add(Mesh);
    UE_LOG(LogTemp, Display, TEXT("PALM_PRINT a newspaper and a map are printed: pages=%d"), Pages.Num());
    return true;
}

// Where in his hand a thing belongs: from the rest pose of his body, once.
void FPalmHeld::FindGrip(const ACharacter& Body)
{
    bGrip = false;
    const USkeletalMesh* const Mesh = Body.GetMesh()->GetSkeletalMeshAsset();
    if (!Mesh || !PalmPose::Grips()) return;
    const FReferenceSkeleton& Bones = Mesh->GetRefSkeleton();
    const int32 Hand = Bones.FindBoneIndex(TEXT("hand_r"));
    FVector Roots[3];
    static const FName Names[3] = {TEXT("index_01_r"), TEXT("middle_01_r"), TEXT("pinky_01_r")};
    for (int32 I = 0; I < 3; ++I)
    {
        FTransform In = FTransform::Identity;
        int32 Bone = Bones.FindBoneIndex(Names[I]);
        if (Bone == INDEX_NONE || Hand == INDEX_NONE) return;
        for (; Bone != INDEX_NONE && Bone != Hand; Bone = Bones.GetParentIndex(Bone)) In *= Bones.GetRefBonePose()[Bone];
        Roots[I] = In.GetLocation();
    }
    PalmPose::FHandShape Its;
    if (!PalmPose::Shape(Roots[0], Roots[1], Roots[2], Its)) return;
    if (Prop == EPalmProp::Phone)
    {
        // As EPalmPose::Phone holds it: flat in the palm, one end up at the ear and the other one before his mouth.
        if (!PalmPose::Hands()) return;
        Grip = Its.Fingers * 9.1 + Its.Thumb + Its.Palm() * 2.7;
        GripUp = (Its.Fingers * .79 + Its.Thumb * .57 - Its.Palm() * .24).GetSafeNormal();
        bGrip = true;
        return;
    }
    // The palm lies some way before the bones, and then comes half of the thing itself.
    const double Thick = Prop == EPalmProp::Umbrella || Prop == EPalmProp::Bag ? .9 : Prop == EPalmProp::IceCream ? 1.9 : 2.9;
    Grip = Its.Root * (Prop == EPalmProp::Umbrella ? .84 : Prop == EPalmProp::Bag ? 1.12 : .95) + Its.Palm() * (1.4 + Thick);
    GripUp = Its.Thumb;
    bGrip = true;
}

void FPalmHeld::Give(const FPalmPropShop& Shop, ACharacter& Body, EPalmProp Want, int32 Which)
{
    const bool bGrips = PalmPose::Grips(), bCanopies = CVarCanopy.GetValueOnGameThread() != 0 && Shop.Models.Num() == ModelCount, bPrints = CVarPrint.GetValueOnGameThread() != 0 && Shop.Pages.Num() == 4;
    if ((Want == Prop && bGrips == bFitted && (Want != EPalmProp::Umbrella || bCanopies == bCanopy) && (Want != EPalmProp::Paper || bPrints == bPrinted)) || !Shop.IsOpen()) return;       // the switches count for what he holds already, too
    bFitted = bGrips;
    bCanopy = bCanopies;
    bPrinted = bPrints;
    bDropped = false;
    Follow(Body, false);
    Prop = Want;
    InUse = 0;
    bModel = false;
    if (Want == EPalmProp::None) return;
    FindGrip(Body);
    static constexpr int32 Cups[] = {Mug, ToGo, Mug, TallGlass, ToGo};
    bModel = Shop.Models.Num() == ModelCount && PalmPose::Grips() && (Want == EPalmProp::Cup || Want == EPalmProp::Guitar || Want == EPalmProp::Bag);
    static constexpr EPaint Flavours[] = {Pink, Mint, Vanilla, Dark}, Cloths[] = {Red, Blue, Yellow, Green, Black};
    const auto Next = [&]
    {
        UStaticMeshComponent* Part = Parts.IsValidIndex(InUse) ? Parts[InUse].Get() : nullptr;
        if (!Part)
        {
            // Everything of it is absolute: it follows the hands and not the capsule.
            Part = NewObject<UStaticMeshComponent>(&Body, NAME_None, RF_Transient);
            Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Part->SetGenerateOverlapEvents(false);
            Part->SetCanEverAffectNavigation(false);
            Part->SetReceivesDecals(false);
            Part->SetVisibleInRayTracing(false);
            Part->bAffectDistanceFieldLighting = false;
            Part->SetCullDistance(5000.f);
            Part->SetVisibility(false);
            Part->SetupAttachment(Body.GetRootComponent());
            Part->SetUsingAbsoluteLocation(true);
            Part->SetUsingAbsoluteRotation(true);
            Part->SetUsingAbsoluteScale(true);
            Part->RegisterComponent();
            if (Parts.IsValidIndex(InUse)) Parts[InUse] = Part; else Parts.Add(Part);
        }
        ++InUse;
        return Part;
    };
    const bool bPages = Want == EPalmProp::Paper && bPrinted;
    for (const FPart& Its : AllParts)
    {
        if (Its.Of != Want || (bModel && InUse > 0) || (bPages && InUse > 1)) continue;       // a model is one piece, a printed paper two
        UStaticMeshComponent* const Part = Next();
        const int32 Paint = Its.Paint == Flavour ? Flavours[Which % UE_ARRAY_COUNT(Flavours)] : Its.Paint == Cloth ? Cloths[Which % UE_ARRAY_COUNT(Cloths)] : Its.Paint;
        const bool bOpens = Want == EPalmProp::Umbrella && bCanopy, bCloth = Its.Shape == Cone;
        Part->SetCastShadow(Want == EPalmProp::Guitar || Want == EPalmProp::Bag || (Want == EPalmProp::Umbrella && (bCloth || !bCanopy)));
        Part->SetCullDistance(bOpens ? 0.f : 5000.f);       // how far off it is shown UPalmLife knows, by the lens
        if (bPages)
        {
            Part->EmptyOverrideMaterials();
            Part->SetStaticMesh(Shop.Pages[(Which % 10 < 4 ? 0 : 2) + InUse - 1]);
            Part->SetWorldScale3D(FVector::OneVector);
        }
        else if (bOpens)
        {
            const FPattern& Wears = Patterns[Which % UE_ARRAY_COUNT(Patterns)];
            Part->EmptyOverrideMaterials();
            Part->SetStaticMesh(Shop.Models[!bCloth ? StickModel : Wears.Other < 0 ? CanopyModel : TwoToneModel]);
            if (bCloth) Part->SetMaterial(0, Shop.Glazes[Wears.Cloth]);
            Part->SetWorldScale3D(FVector::OneVector);
        }
        else if (bModel)
        {
            static constexpr int32 Bags[] = {ShopBagModel, BeachBagModel, ShopBagModel, BeachBagModel, RadioModel, ShopBagModel, BeachBagModel, ShopBagModel};
            struct FWears { int32 First, Second; };
            static constexpr FWears Papers[] = {{25, 28}, {26, 27}, {27, 26}, {26, 28}, {28, 26}}, Linens[] = {{29, 30}, {29, 27}, {28, 26}, {26, 30}};
            const int32 Model = Want == EPalmProp::Guitar ? int32(GuitarModel) : Want == EPalmProp::Bag ? Bags[Which % UE_ARRAY_COUNT(Bags)] : Cups[Which % UE_ARRAY_COUNT(Cups)];
            Part->EmptyOverrideMaterials();
            Part->SetStaticMesh(Shop.Models[Model]);
            if (Model == ShopBagModel || Model == BeachBagModel)
            {
                const FWears& Wears = Model == ShopBagModel ? Papers[(Which / 8) % UE_ARRAY_COUNT(Papers)] : Linens[(Which / 8) % UE_ARRAY_COUNT(Linens)];
                Part->SetMaterial(0, Shop.Glazes[Wears.First]);
                Part->SetMaterial(1, Shop.Glazes[Wears.Second]);
            }
            if (Model == Mug) Part->SetMaterial(0, Shop.Glazes[(Which / 5) % 3]);
            Part->SetWorldScale3D(FVector::OneVector);
        }
        else
        {
            Part->EmptyOverrideMaterials();
            Part->SetStaticMesh(Shop.Shapes[Its.Shape]);
            Part->SetMaterial(0, Shop.Paints[Paint]);
            Part->SetWorldScale3D(FVector(Its.Size) * .01);
        }
    }
    for (int32 I = 0; I < StrapPieces && Want == EPalmProp::Guitar; ++I)
    {
        UStaticMeshComponent* const Part = Next();
        Part->SetCastShadow(false);
        Part->EmptyOverrideMaterials();
        Part->SetStaticMesh(Shop.Shapes[Cube]);
        Part->SetMaterial(0, Shop.Paints[Wood]);
    }
    At = FTransform(FVector(0., 0., -1.e6));
}

bool FPalmHeld::Keeps() { return CVarDrops.GetValueOnGameThread() != 0; }
bool FPalmHeld::HasCanopy() { return CVarCanopy.GetValueOnGameThread() != 0; }

void FPalmHeld::Follow(const ACharacter& Body, bool bShow, bool bPutBy)
{
    const bool bKeeps = Keeps();
    const double Now = Body.GetWorld()->GetTimeSeconds();
    bShow = bShow && Prop != EPalmProp::None;
    if (bDropped)
    {
        if (!bShow && bKeeps) { Fall(Now); return; }
        bDropped = false;       // he picks it up
        RaisedAt = Now;
    }
    const bool bHangs = Prop == EPalmProp::Guitar && CVarStrap.GetValueOnGameThread() != 0;
    if (bShow != bShown)
    {
        bShown = bShow;
        for (int32 I = 0; I < InUse; ++I) if (UStaticMeshComponent* const Part = Parts[I].Get()) Part->SetVisibility(bShow);
        Away = bKeeps && (CanPutBy(Prop) || Prop == EPalmProp::Umbrella) ? 1.f : 0.f;       // he has it with him, and takes it up; the umbrella opens
        RaisedAt = -1.e6;
    }
    if (!bShow) return;
    const float Was = Away, Step = Body.GetWorld()->GetDeltaSeconds() / .42f;
    Away = bKeeps ? FMath::Clamp(Away + (bPutBy ? Step : -Step), 0.f, 1.f) : 0.f;

    static const FName HandL(TEXT("hand_l")), HandR(TEXT("hand_r")), ForeL(TEXT("lowerarm_l")), ForeR(TEXT("lowerarm_r")), Waist(TEXT("spine_03"));
    const USkeletalMeshComponent* const Mesh = Body.GetMesh();
    const auto Palm = [Mesh](FName Hand, FName Fore) { const FVector P = Mesh->GetSocketLocation(Hand); return P + (P - Mesh->GetSocketLocation(Fore)).GetSafeNormal() * 9.; };
    const double Yaw = Body.GetActorRotation().Yaw;
    FTransform Goal(FRotator(0., Yaw, 0.));
    switch (Prop)
    {
    case EPalmProp::Paper:
        Goal = FTransform(FRotator(-17., Yaw, 0.), (Palm(HandL, ForeL) + Palm(HandR, ForeR)) * .5 + FVector(0., 0., 9.));
        break;
    case EPalmProp::Camera:
        Goal.SetLocation((Palm(HandL, ForeL) + Palm(HandR, ForeR)) * .5);
        break;
    case EPalmProp::Guitar:
    {
        const FRotator Way(0., Yaw, 0.);
        Goal = FTransform(FRotator(0., Yaw, 28.), Mesh->GetSocketLocation(Waist) + Way.RotateVector(FVector(15., 5., -8.)));
        break;
    }
    case EPalmProp::Case:
        Goal.SetLocation(Body.GetActorLocation() + FRotator(0., Yaw, 0.).RotateVector(FVector(92., 0., -93.)));
        break;
    case EPalmProp::Bag:         // it hangs from his fingers and comes a little after the hand
    {
        const FVector Held = bGrip ? Mesh->GetSocketTransform(HandR).TransformPosition(Grip) : Palm(HandR, ForeR);
        const double Before = FVector::DotProduct(Held - Body.GetActorLocation(), FRotator(0., Yaw, 0.).Vector());
        Goal = FTransform(FRotator(FMath::Clamp(-.45 * Before, -10., 10.), Yaw, 0.), Held);
        break;
    }
    case EPalmProp::Phone:       // between the palm and the ear, the lower end before his mouth
        if (bGrip)
        {
            const FTransform Hand = Mesh->GetSocketTransform(HandR);
            Goal = FTransform(FRotationMatrix::MakeFromZX(Hand.TransformVectorNoScale(GripUp), FRotator(0., Yaw, 0.).Vector()).ToQuat(), Hand.TransformPosition(Grip));
            break;
        }
        Goal = FTransform(FRotator(18., Yaw, 0.), Palm(HandR, ForeR) + FRotator(0., Yaw, 0.).RotateVector(FVector(1.5, -2.6, -1.)));
        break;
    case EPalmProp::Cup:
    case EPalmProp::IceCream:
    case EPalmProp::Umbrella:
        if (bGrip)
        {
            // In the closed hand, upright; when he drinks it leans with the hand.
            const FTransform Hand = Mesh->GetSocketTransform(HandR);
            const FVector Leans = FVector(0., 0., Prop == EPalmProp::Umbrella ? 1.6 : .75) + Hand.TransformVectorNoScale(GripUp) * .6;
            Goal = FTransform(FRotationMatrix::MakeFromZX(Leans, FRotator(0., Yaw, 0.).Vector()).ToQuat(), Hand.TransformPosition(Grip));
            break;
        }
        [[fallthrough]];
    default:
        Goal.SetLocation(Palm(HandR, ForeR) + FVector(0., 0., Prop == EPalmProp::Tray ? 4. : 1.));
        break;
    }
    if (Away > 0.f && CanPutBy(Prop))
    {
        const FRotator Way(0., Yaw, 0.);
        FTransform By;
        if (Prop == EPalmProp::Paper)       // along his leg, the long side with the arm
        {
            const FVector Hangs = (Mesh->GetSocketLocation(HandR) - Mesh->GetSocketLocation(ForeR)).GetSafeNormal();
            const FQuat Turn = FRotationMatrix::MakeFromZX(-Hangs, Way.Vector()).ToQuat();
            By = FTransform(Turn, Palm(HandR, ForeR) + Hangs * 5. + Turn.GetAxisX() * 10.7);
        }
        else By = FTransform(FRotator(-10., Yaw, 0.), Mesh->GetSocketLocation(Waist) + Way.RotateVector(FVector(19., 0., -15.)));
        const FTransform Uses = Goal;
        Goal.Blend(Uses, By, FMath::SmoothStep(0.f, 1.f, Away));
    }
    if (Now < RaisedAt + .45 && Falls.Num() && FVector::DistSquared(Falls[0].To.GetLocation(), Goal.GetLocation()) < FMath::Square(260.))       // else nobody looks, and it is simply his again
    {
        const FTransform There = Goal;
        Goal.Blend(Falls[0].To, There, float(FMath::SmoothStep(0., 1., (Now - RaisedAt) / .45)));
    }
    if (Prop == EPalmProp::Guitar) Sling(Body, Goal, bHangs && Now >= RaisedAt + .45);
    if (Away == Was && Goal.GetLocation().Equals(At.GetLocation(), .12) && Goal.GetRotation().AngularDistance(At.GetRotation()) < .012) return;
    Place(Goal);
}

// The strap of the guitar: from its neck up over his left shoulder, across the back and round under the right arm to its end. A flat piece from each point to the next, to where his bones are now.
void FPalmHeld::Sling(const ACharacter& Body, const FTransform& Guitar, bool bShow)
{
    static const FName Chest(TEXT("spine_03")), Collar(TEXT("clavicle_l")), Joint(TEXT("upperarm_l"));
    const USkeletalMeshComponent* const Mesh = Body.GetMesh();
    const FVector Ahead = Body.GetActorForwardVector().GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.), Up = FVector::UpVector, Middle = Mesh->GetSocketLocation(Chest);
    const FVector Shoulder = FMath::Lerp(Mesh->GetSocketLocation(Collar), Mesh->GetSocketLocation(Joint), .5);
    const FVector Points[StrapPieces + 1] = {Guitar.TransformPositionNoScale(FVector(-4., -25., 3.)), Shoulder + Ahead * 8. - Up * 3., Shoulder + Ahead * 4.5 + Up * 5., Shoulder - Ahead * 3. + Up * 6.5, Shoulder - Ahead * 9. + Up,
        Middle - Ahead * 14.5 + Right * 5. - Up * 2., Middle - Ahead * 5. + Right * 19. - Up * 16., Guitar.TransformPositionNoScale(FVector(-1., 30.5, 0.))};
    const FVector Faces[StrapPieces] = {Ahead, Ahead + Up, Up, Up - Ahead, -Ahead, Right - Ahead, Right};
    for (int32 I = 0; I < StrapPieces; ++I)
    {
        const int32 Which = InUse - StrapPieces + I;
        UStaticMeshComponent* const Part = Parts.IsValidIndex(Which) ? Parts[Which].Get() : nullptr;
        if (!Part) continue;
        if (Part->GetVisibleFlag() != bShow) Part->SetVisibility(bShow);
        if (!bShow) continue;
        const FVector Way = Points[I + 1] - Points[I];
        Part->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXZ(Way, Faces[I]).ToQuat(), (Points[I] + Points[I + 1]) * .5, FVector(Way.Size() + 1.4, 4.6, .35) * .01));
    }
}

// All its parts, to where the thing is. The newspaper closes like a book: each half turns about the fold. The cloth of the umbrella is a thin roll before it opens.
void FPalmHeld::Place(const FTransform& Goal)
{
    At = Goal;
    const double Closed = FMath::SmoothStep(0.f, 1.f, Away);
    const FVector Back(2.8, 0., 0.);
    int32 I = 0;
    for (const FPart& Its : AllParts)
    {
        if (Its.Of != Prop) continue;
        if (UStaticMeshComponent* const Part = I < InUse && Parts.IsValidIndex(I) ? Parts[I].Get() : nullptr)
        {
            if (bModel) { Part->SetWorldLocationAndRotationNoPhysics(Goal.GetLocation(), Goal.GetRotation().Rotator()); break; }
            FVector Off(Its.At);
            FRotator Turn(Its.Turn);
            if (Away > 0.f && Prop == EPalmProp::Paper)
            {
                const double Closes = 75. * Closed * (Its.At.Y < 0.f ? -1. : 1.);
                Off = Back + (Off - Back).RotateAngleAxis(Closes, FVector::UpVector);
                Turn.Yaw += Closes;
            }
            if (Prop == EPalmProp::Umbrella && Its.Shape == Cone && (Away > 0.f || bRolled))
            {
                Off.Z -= 14. * Closed;
                Part->SetWorldScale3D((bCanopy ? FVector::OneVector : FVector(Its.Size) * .01) * FVector(1. - .9 * Closed, 1. - .9 * Closed, 1. + 1.3 * Closed));
                bRolled = Away > 0.f;
            }
            Part->SetWorldLocationAndRotationNoPhysics(Goal.TransformPositionNoScale(Off), (Goal.GetRotation() * FQuat(Turn)).Rotator());
        }
        ++I;
    }
}

bool FPalmHeld::Drop(const ACharacter& Body)
{
    if (!bShown || bDropped || !Keeps() || Prop == EPalmProp::Phone || Prop == EPalmProp::Case || InUse == 0) return false;
    bDropped = true;
    bLies = false;
    if (Prop == EPalmProp::Guitar) Sling(Body, At, false);
    FellAt = Body.GetWorld()->GetTimeSeconds();
    Falls.Reset();
    const FVector Ahead = Body.GetActorForwardVector().GetSafeNormal2D(), Right(-Ahead.Y, Ahead.X, 0.);
    const double Ground = Body.GetActorLocation().Z - Body.GetSimpleCollisionHalfHeight();
    const bool bEach = Prop == EPalmProp::Tray;
    for (int32 I = 0; I < (bEach ? InUse : 1); ++I)
    {
        const UStaticMeshComponent* const Part = bEach ? Parts[I].Get() : nullptr;
        const EPalmProp What = bEach && I > 0 ? EPalmProp::Cup : Prop;
        FFall& New = Falls.AddDefaulted_GetRef();
        New.From = Part ? FTransform(Part->GetComponentQuat(), Part->GetComponentLocation()) : At;
        const FVector P = New.From.GetLocation();
        FVector To = What == EPalmProp::Guitar ? P + Ahead * 40. + Right * 35. : P + Ahead * FMath::FRandRange(12., bEach ? 70. : 38.) + Right * FMath::FRandRange(-34., 34.);       // the neck is long: it lies across before his knees, not under them
        FHitResult Hit;
        const FVector Top(To.X, To.Y, P.Z + 4.);
        if (Body.GetWorld()->LineTraceSingleByObjectType(Hit, Top, Top - FVector(0., 0., 330.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmPropDrop), false, &Body)) && !Hit.bStartPenetrating) To.Z = Hit.ImpactPoint.Z;
        else To = FVector(P.X, P.Y, Ground);
        // How each of them comes to lie: the paper with the first page up, a cup on its side, the ice cream upside down, the umbrella on its rim.
        FRotator Rest(0., FMath::FRandRange(0., 360.), 0.);
        double Over = 1.;
        switch (What)
        {
        case EPalmProp::Paper:    (Away > .5f ? Rest.Roll : Rest.Pitch) = 90.; Over = 2.; break;
        case EPalmProp::Cup:      Rest.Pitch = 90.; Over = 3.8; break;
        case EPalmProp::Guitar:   Rest = FRotator(90., Body.GetActorRotation().Yaw + FMath::FRandRange(-6., 6.), 0.); Over = 5.; break;
        case EPalmProp::IceCream: Rest.Roll = 180.; Over = 10.; break;
        case EPalmProp::Umbrella: Rest.Pitch = 52.; Over = 8.; break;
        case EPalmProp::Camera:   Over = 4.; break;
        case EPalmProp::Bag:      Rest = FRotator(0., Rest.Yaw, 88.); Over = 6.; break;        // on its broad side
        default: break;
        }
        To.Z += Over;
        New.To = FTransform(Rest, To);
        const double High = FMath::Max(4., P.Z - To.Z);
        New.Took = What == EPalmProp::Paper ? FMath::Max(.3, High / 105.) : FMath::Sqrt(High / 450.);
    }
    return true;
}

// The paper sails down, everything else falls as things do and jumps once.
void FPalmHeld::Fall(double Now)
{
    if (bLies) return;
    const double T = Now - FellAt;
    bLies = true;
    for (int32 I = 0; I < Falls.Num(); ++I)
    {
        const FFall& Its = Falls[I];
        const bool bSails = Prop == EPalmProp::Paper;
        const double U = FMath::Clamp(T / Its.Took, 0., 1.), Hops = (T - Its.Took) / .22;
        const FVector From = Its.From.GetLocation(), To = Its.To.GetLocation();
        FVector P = FMath::Lerp(From, To, U);
        P.Z = FMath::Lerp(From.Z, To.Z, bSails ? U : U * U);
        FQuat Turn = FQuat::Slerp(Its.From.GetRotation(), Its.To.GetRotation(), bSails ? FMath::SmoothStep(0., 1., U * 1.6) : U);
        if (bSails)
        {
            const double Sways = FMath::Sin(T * 7.5) * (1. - U);
            P += Its.To.GetUnitAxis(EAxis::Y) * (11. * Sways);
            Turn = Turn * FQuat(FRotator(16. * Sways, 0., 24. * Sways));
        }
        else if (Hops > 0. && Hops < 1.) P.Z += (Prop == EPalmProp::Umbrella || Prop == EPalmProp::Guitar ? 6. : 14.) * Hops * (1. - Hops);
        bLies &= U >= 1. && Hops >= 1.;
        if (Falls.Num() == 1) Place(FTransform(Turn, P));
        else if (UStaticMeshComponent* const Part = Parts.IsValidIndex(I) ? Parts[I].Get() : nullptr) Part->SetWorldLocationAndRotationNoPhysics(P, Turn.Rotator());
    }
}

void FPalmHeld::Stand(const FPalmPropShop& Shop, ACharacter& Body, const FVector& Floor, float Yaw)
{
    constexpr int32 Radio = 4;      // of the bags in Give
    Give(Shop, Body, EPalmProp::Bag, Radio);
    if (Prop != EPalmProp::Bag || !bModel || InUse == 0 || bShown) return;
    bShown = true;
    if (UStaticMeshComponent* const Part = Parts[0].Get()) Part->SetVisibility(true);
    Place(FTransform(FRotator(0., Yaw, 0.), Floor + FVector(0., 0., 30.2)));
}

void FPalmHeld::Destroy()
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : Parts) if (UStaticMeshComponent* const Part = Each.Get()) Part->DestroyComponent();
    Parts.Reset();
    Falls.Reset();
    Prop = EPalmProp::None;
    InUse = 0;
    bShown = bDropped = false;
}
