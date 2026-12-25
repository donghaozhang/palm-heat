#pragma once

#include "CoreMinimal.h"
#include "PalmBrush.h"

// What rain and feet have left on a wall that has stood by the sea for fifty years: runs below its ledge, splashes above the pavement, a grey moustache under either end of a
// sill, rust under iron, cracks, and the rings where it is damp. All of it is on one picture that only darkens what is behind it; where it is white there is nothing.
enum class EPalmStain : uint8 { Runs, Splash, Drip, Rust, Crack, Damp };

namespace PalmFrontStains
{
constexpr int32 Side = 1024;                // points, each way
constexpr double Wide = 400.;               // cm, after which runs and splashes begin anew
/** How high the piece of wall is that one of them is painted for, in cm. */
double High(EPalmStain Kind);
/** Its upper left and its lower right corner on the picture, from 0 to 1. Of runs and of splashes there is only one, as wide as the picture; of the others Which says which. */
void Where(EPalmStain Kind, int32 Which, FVector2f& A, FVector2f& B);
/** For the background. */
void Paint(FPalmPicture& Into);
}
