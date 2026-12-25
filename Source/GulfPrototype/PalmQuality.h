#pragma once

// Three qualities of the picture, and how much of it is drawn so that the frames come in time.
//   Saver       30 frames a second, 40 to 50 percent of the picture, and what costs most is drawn more simply
//   Balanced    60 frames a second, 45 to 60 percent, everything else as the project's files say. This is what a new player gets.
//               With palm.Quality.Relief 1 to 3 it also takes values of the saver, once the picture cannot get any softer and frames are still late.
//   Sharp       30 frames a second, 60 to 100 percent, finer shadows
// To change what a quality does: the table of console variables at the top of PalmQuality.cpp, and RangeOf and RateOf below it.
//   palm.Quality -1             as chosen in the settings; 0 = as if this file were not there; 1 to 3 = that quality
//   palm.Quality.Auto 0         a fixed share of the picture (r.ScreenPercentage), as before
//   palm.Quality.Share 0.45     this share, for tests; it also works in films
//   palm.Quality.Relief 0       see above; 0 is what a player gets
//   palm.Quality.Groups 0       at the start: leave the engine's quality groups (sg.) as GameUserSettings.ini has them. 1: as the device profile has them.
//                               The engine writes them there at every orderly exit, also after a film at full quality, and later starts take them from there.
// Where people are shown a form coarser, the hero is not: he is always right in front of the camera.
// A scripted run (-PalmPlaytest=) and the profiles for stills stay as they are unless -PalmQuality=1..3 is given. Game thread only.
#include "CoreMinimal.h"

class APalmController;

namespace PalmQuality
{
    enum ETier : int32 { Off, Saver, Balanced, Sharp };

    /** KeptTier: what the player chose last time, 0 for never. bPlayer: somebody sits there and it is not a script. */
    void Begin(int32 KeptTier, bool bPlayer);
    /** Every frame, in the pause too. */
    void Tick(const APalmController& Controller);

    void Choose(int32 Tier);
    int32 Tier();                       // in force now
    int32 RateOf(int32 Tier);           // frames a second it is made for

    /** Somebody chose a number of lines: then the share is r.ScreenPercentage and not ours. */
    void HoldLines(bool bHold);
    bool CanDrive();                    // it could choose the share by itself
    bool MayFollow();                   // and nothing but a number of lines would keep it from doing so
    bool Drives();                      // it does, now
    float Share();                      // 0 to 1, while it does
}
