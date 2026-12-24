#pragma once

#include "CoreMinimal.h"

class AGulfHUD;
class APalmVehicle;
class UCanvas;

namespace PalmMapBeachMM
{

    GULFPROTOTYPE_API bool On(const UObject* WorldContext);

    void DrawMini(AGulfHUD& Hud, UCanvas* Canvas, float W, float H, float S);

    /** The whole city, with what one looks for on it and a legend. Own: the car he drove last. */
    void DrawBig(AGulfHUD& Hud, UCanvas* Canvas, float W, float H, float S, const APalmVehicle* Own);

    GULFPROTOTYPE_API FString District(const FVector& World);

    GULFPROTOTYPE_API FString Street(const FVector& World);

    GULFPROTOTYPE_API FString PlaceName(const FVector& World);

    /** PlaceName for something that asks for every picture: looked up again only after he has moved, and every change is logged. */
    FString PlaceNameHere(const UWorld* World, const FVector& At);

    GULFPROTOTYPE_API FString SoundDistrict(const FVector& World);
}
