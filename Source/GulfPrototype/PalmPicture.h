#pragma once

#include "CoreMinimal.h"

class UTexture2D;

// Pictures of ours that lie beside the game as files, in Resources/PalmDetail, with all their smaller sizes. The engine's own way to read a file makes the full
// size only, and such a picture glitters as soon as it is some metres away or moves.
namespace PalmPicture
{
    enum class EUse : uint8
    {
        Colour,         // as the eye sees it
        Data,           // plain numbers: a normal, a roughness
        Cover           // one channel, the red one: what is there and what is not, for a material that cuts. Every smaller size keeps the share of the full one, or hair would get thin with the distance
    };
    struct FSizes
    {
        int32 W = 0, H = 0;
        EUse Use = EUse::Colour;
        TArray<TArray<uint8>> Mips;         // the full size first; four bytes a dot, blue first, or one for Cover
    };

    /** On any thread. Name: without folder and ending. False when there is no such file. */
    bool Read(const FString& Name, TArray<FColor>& Dots, int32& W, int32& H);
    /** On any thread. Cut: where the material cuts, for Cover. */
    void Shrink(TArray<FColor> Dots, int32 W, int32 H, EUse Use, FSizes& Out, float Cut = .32f);
    /** On the game's thread. Whoever calls keeps it in a UPROPERTY. */
    UTexture2D* Make(const FSizes& From, bool bRepeat = true);
}
