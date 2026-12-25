#pragma once

#include "CoreMinimal.h"
#include "PalmFrontShapes.h"

// A court laid out by the ways on which people cross it anyway: slabs of shell stone, light where they walk and dark in the squares between, and in some of the squares beds with a wall
// to sit on, shrubs and palms, in others lamps. Only arithmetic, for the background. Everything is in cm and in the world, but for the shapes, which are reckoned from Middle.
namespace PalmCourtPlan
{
constexpr double Step = 100.;               // of the net at whose knots the ground was felt
constexpr int32 Side = 1024;                // points of the picture of the slabs, which shows four metres by four
enum EGround : uint8 { Unasked, Bare, Roofed, Above, Below };       // nothing but the asphalt, under the sky or under something; something stands there; the asphalt ends

struct FWay { FVector2D From, To; double Half = 80.; };
struct FCourt
{
    FIntPoint Low = FIntPoint::ZeroValue, Size = FIntPoint::ZeroValue;     // of the net, in steps
    TArray<uint8> Ground;                   // by row and then by column
    TArray<FWay> Ways;
    FVector Middle = FVector::ZeroVector;

    uint8 At(int32 X, int32 Y) const { X -= Low.X; Y -= Low.Y; return X < 0 || Y < 0 || X >= Size.X || Y >= Size.Y ? uint8(Unasked) : Ground[Y * Size.X + X]; }
};
/** What is put up at once: a few beds next to each other, and what one bumps into there. */
struct FPart { FPalmModel Model; TArray<FBox> Bodies; };
struct FLaid
{
    FPalmModel Floor;                       // Solid: the light slabs, Cut: the dark ones
    FPalmModel Rims;                        // the lines round the squares, from the sheet of the fronts
    FPalmModel Cards;                       // what shines on the ground round the beds by night
    TArray<FPart> Parts;
    TArray<PalmFrontShapes::FGreen> Greens; // in the world
    TArray<FVector> Lamps;                  // the globes on their posts, in the world
    int32 Squares = 0, Beds = 0;
};

void Lay(const FCourt& Court, FLaid& Into);
/** The slabs: their colour, their relief, and how they shine, as in PalmFrontArt::FSheets. It goes on beyond its edges. */
void Pave(FPalmPicture& Colour, FPalmPicture& Bumps, FPalmPicture& Shine);
}
