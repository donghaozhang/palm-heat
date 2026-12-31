#pragma once

#include "CoreMinimal.h"

class AGulfHUD;
class APalmVehicle;
class APawn;
class UCanvas;

namespace PalmMapBeachMM
{

    // Borrowed for one HUD draw only, in world centimetres. The preview is a
    // sliding look-ahead. Its last sample is not necessarily the destination.
    struct FGuidance
    {
        TConstArrayView<FVector2D> Line;
        FVector Stop = FVector::ZeroVector;
        const TCHAR* Road = nullptr;
        // Custom routes expose the remaining road distance and the next
        // manoeuvre. The two labels and polyline all belong to the controller.
        const TCHAR* Instruction = nullptr;
        int32 Metres = -1;
        int32 Turn = 0; // -1 left, +1 right, 2 U-turn
        bool bStop = false;
        bool bArrived = false;
        bool bWalkOnly = false; // direct landmark cue, never a drivable polyline
    };
    FGuidance Guidance(const APawn* Pawn, bool bChinese);
    void CancelPilot(APalmVehicle& Vehicle);

    // Pointer in viewport pixels. Cursor is relative to the map square,
    // independent of the window scale and aspect ratio.
    FVector2D WorldToCursor(float W, float H, FVector2D World);
    FVector2D CursorToWorld(float W, float H, FVector2D Cursor);
    bool PointerToCursor(float W, float H, FVector2D Pointer, FVector2D& Cursor);

    namespace Style
    {
        constexpr uint32 Land=0xf5f3ef, Block=0xe1e5e9, Water=0xa6daf8, Sand=0xffedc9, Park=0xc6e9c6;
        constexpr uint32 Road=0xffffff, Casing=0xc5cfd9, Alley=0xfafcfd, Main=0xffedb3;
        constexpr uint32 Route=0x1a73e8, Outline=0x1454b9, Pin=0xe94235, Sign=0x087f70, Type=0x304357;
    }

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
