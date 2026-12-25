#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * From four stars on a helicopter of the police comes. It comes in from behind whoever looks, over his head and over the roofs, and stays before him, where nothing stands between it and the man
 * they are after. In the dark he has its light on him; when they have lost him the light goes in wider and wider rounds over the place where he was seen last.
 *
 * The two in it have eyes of their own, and what they see all the others hear over the radio. They see from above: a roof, an awning, a gateway hides him, and in the dark whatever
 * the light does not touch. It has fuel for two minutes, and flies home sooner when it has looked for him in vain. A rocket that goes off beside it brings
 * it down, and it burns where it falls.
 *
 * palm.Police.Heli 0: none comes (as before).
 */
struct FPalmPoliceHeli
{
    /** Each frame. bLaw: the police of this city go by what they know of him, else none comes. */
    static void Tick(UWorld& World, bool bLaw);
    /** Where its wind meets the street, and how hard: up to 1 when it comes over as low as it ever does. False: nothing of it is felt down there. */
    static bool Blows(const UWorld& World, FVector& Under, float& Hard);
};
