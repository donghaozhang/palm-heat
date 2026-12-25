#include "PalmLampPlaces.h"

#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarLampPlaces(TEXT("palm.LampPlaces"), 1,
    TEXT("1: the glow of head lamps, tail lamps, brake lamps and indicators sits in the lenses of each body, and the lamps of a car with its driver in it stay on while it waits (BurnWaiting). ")
    TEXT("0: on the corners of the box round the body, and off after HoldSeconds, as before."));

// The middle of what shines, weighed by the pictures of the lit lamps on each body. A body with two head lamps a side has the outer one here: only that one burns.
const FPalmLampPlaces GLampPlaces[] = {
    {TEXT("pack:Sedan"), {214., 55., 71.5}, {-218., 63.5, 84.5}, {223., 62., 54.}, {-215., 81., 79.5}},
    {TEXT("pack:Muscle"), {209., 61., 62.}, {-225., 47., 77.5}, {230., 57., 50.}, {-225., 66.5, 77.5}},
    {TEXT("pack:Pickup"), {265., 62.5, 97.}, {-270., 89.5, 107.}, {259., 87., 96.5}, {-269., 90.5, 93.5}},
    {TEXT("pack:SUV"), {244., 62.5, 97.}, {-249., 89.5, 107.}, {238., 87., 96.5}, {-248., 90.5, 93.5}},
    {TEXT("pack:Hatchback"), {182., 68., 60.5}, {-189.5, 65.5, 71.}, {195., 67.5, 42.}, {-181.5, 81., 70.5}},
};
}

bool FPalmLampPlaces::On()
{
    return CVarLampPlaces.GetValueOnGameThread() != 0;
}

const FPalmLampPlaces* FPalmLampPlaces::Of(const FString& Body)
{
    for (const FPalmLampPlaces& Each : GLampPlaces)
        if (Body == Each.Body) return &Each;
    return nullptr;
}
