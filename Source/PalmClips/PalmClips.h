#pragma once

// Little films of the play. While the game runs its last seconds are always in memory, already compressed; when something happens they
// go into a file together with the seconds that follow. The files lie in Saved/Clips, or beside the app once the game is packaged; the
// oldest make room for new ones. palm.Clips 0 turns it off, -PalmClips=0|1 decides for one run, -PalmClipsOut= says where.
#include "CoreMinimal.h"

namespace PalmClips
{
    /** The city stands and somebody plays: from here on there is something to film. A run by a script films only what the script asks for. */
    PALMCLIPS_API void Begin();

    /** Something happened. What led up to it is kept as well; if a film of something else is still running, it only goes on for longer. */
    PALMCLIPS_API void Mark(const TCHAR* What, float After = 5.f);

    /** The player asks for the last seconds. These films are never thrown away to make room. */
    PALMCLIPS_API void Keep();

    /** One film into this file, from now until Stop: for the scripts that test the game. The file has its name once it is finished. */
    PALMCLIPS_API bool Start(const FString& Path);
    PALMCLIPS_API void Stop();

    /** The script is through: nothing new is filmed. Says whether everything that was filmed is written, or lost; until then the game has to go on ticking. */
    PALMCLIPS_API bool Rests();
    /** How many films were asked for since the start and did not get whole. */
    PALMCLIPS_API int32 Lost();
    /** Something is being filmed, or is still on its way to the disk. */
    PALMCLIPS_API bool IsBusy();

    /** The program is about to end: what is being written is finished first. */
    PALMCLIPS_API void Finish();

    PALMCLIPS_API bool IsOn();
    PALMCLIPS_API void Set(bool bOn);

    /** What the player asked for is on its way to the disk. */
    PALMCLIPS_API bool IsKeeping();
    /** Seconds since a film was last finished, or a very long time. */
    PALMCLIPS_API double SinceLast();
    PALMCLIPS_API FString Folder();
}
