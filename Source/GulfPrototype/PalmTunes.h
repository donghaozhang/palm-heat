#pragma once

#include "CoreMinimal.h"

// The music of the city: played in cafes, shops and hotels, by the man with the guitar and in a car that goes by. All of it is written by the program
// itself, from chords that belong to everybody and melodies thrown with dice that always fall the same way; there is no recording of a song in the game.
enum class EPalmTune : uint8 { Cafe, Latin, Neon, Lobby, Club, Guitar, Num };

// One piece, to be played round and round: its last sound rings on into its beginning.
struct FPalmReel
{
    static constexpr float Rate = 22050.f;
    TArray<int16> Pcm;
    float Seconds() const { return Pcm.Num() / Rate; }
};

namespace PalmTunes
{
    const TCHAR* Name(EPalmTune Tune);
    /** Takes a tenth of a second or so: not on the game thread. */
    // bLong: twice as long, with a part in the middle where the drums rest, and then another melody. Without it, the short pieces as before.
    void Write(EPalmTune Tune, FPalmReel& Out, bool bLong = true);
}
