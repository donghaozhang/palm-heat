#pragma once

// The frame meter: how long the last frames took and where the time went. It writes a line to the log when a frame is long, with the names of what
// had just been done (PalmCity::Did), and a summary every twenty seconds. Game thread only.
//   palm.Fps 0            nothing is measured, and FPalmCityState::Late stays 0
//   palm.Fps.Show 1       frames a second, milliseconds and how much of the picture is drawn, in the corner
//   palm.Fps.Long 45      from how many milliseconds on a frame is long
#include "CoreMinimal.h"

namespace PalmFps
{
    struct FSpan
    {
        int32 Frames = 0;           // how many there were, which may be fewer than asked for
        float Ms = 0.f;             // mean
        float Steady = 0.f;         // mean without the slowest tenth, so that a single hitch does not count
        float Gpu = 0.f;            // median of the graphics chip, in milliseconds
        float Late = 0.f;           // 0 to 1: how many came later than the limit allows
        float Busy = 0.f;           // median of the busiest processor thread of the three that make a frame, without its waiting, in milliseconds
    };

    /** The newest frames, at most this many. Pauses, the black curtain and frames longer than a tenth of a second are left out of it. */
    FSpan Last(int32 Frames);

    /** Counts the frames that Last knows. The difference to an earlier value is how many are new since then. */
    uint64 Counted();

    /** Milliseconds a frame may take: by the limit in the settings, and as for 60 where there is none. */
    float Budget();
}
