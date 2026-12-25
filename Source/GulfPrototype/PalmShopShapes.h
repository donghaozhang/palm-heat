#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"

// The small shops behind the hotels as shapes: what lies in the window of each trade, the front of the house by the quarter it stands in, and what is put out on the
// pavement. Six metres wide, the door at one end. Everything stays within Reach of the wall, so that there is room to walk.
namespace PalmShopShapes
{
constexpr double Half = 300., Glass = 78., Deep = 86., Ceiling = 286., Reach = 150.;

// Which quarter: by what hangs over the street there, see UPalmStreetStrings.
enum EQuarter : int32 { Lanterns, Marquees, Gardens, Harbour, Surf, Nights, Quarters };
/** Every quarter knows so many coats of paint, with cloth to match. */
constexpr int32 Coats = 4;

struct FShop
{
    int32 Trade = 0, Quarter = 0, Seed = 0;
    bool bDoorLeft = true, bShut = false;
    bool bFine = true;          // sewn awnings on iron frames, and what a hand finds on the door
};

/** Which coat a shop wears, by its number along the street: never that of the next one. */
inline int32 CoatOf(int32 Seed) { const int32 N = FMath::Abs(Seed); return (N + N / Coats) % Coats; }

/** How high above the pavement the goods stand. */
double Deck(int32 Trade);
/** For what shines by itself: solid, cut-out and lamps. */
void Goods(FPalmModel& Into, const FShop& Shop);
/** For the light of the street: solid and cut-out; what is a lamp by night is in the third. */
void Front(FPalmModel& Into, const FShop& Shop);
/** The edge that hangs from a sewn awning, which Front leaves out because the wind may lift it, and how high above the pavement and how long it is. False where a quarter has none. */
bool Hem(FPalmModel& Into, int32 Quarter, int32 Coat, double& Up, double& Long);
void Outside(FPalmModel& Into, const FShop& Shop);
/** On the bare wall between two shops, Wide from one to the other. */
void Gap(FPalmModel& Into, int32 Quarter, double Wide, int32 Seed, bool bFine = true);
/** The turning stripes of a barber's pole, standing on the origin. */
void Pole(FPalmModel& Into);
}
