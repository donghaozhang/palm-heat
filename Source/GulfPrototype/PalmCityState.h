#pragma once

#include "CoreMinimal.h"

class AActor;

// What the parts of the city tell each other. One of them writes a thing and the others read it, so none has to include another:
//   the sky      written by the weather while it runs. Without a weather the sky is dry, and dark when the look of the night is on.
//   the camera   written by whoever takes the picture away from the player's own camera, or slows the time down for it.
//   the frames   written by the frame meter.
//   events       whoever makes something happen calls Happened; whoever minds asks Since, a few times a second.
// Game thread only. The sky, the camera and the events begin anew with every world.

enum class EPalmEvent : uint8 { Shot, Blast, Crash, Down, Collapse, Thrown, Lightning };

struct FPalmEvent
{
    uint32 Serial = 0;              // counts up from 1; 0 is an empty place
    EPalmEvent Kind = EPalmEvent::Shot;
    FVector Where = FVector::ZeroVector;
    double At = 0.;                 // by the clock of the world, which stands in the pause
    float Power = 1.f;              // 1: as such a thing usually is
    TWeakObjectPtr<AActor> Who;     // who fired, or the grenade that flies; often nobody
};

struct FPalmCityState
{
    // The sky.
    bool bWeather = false;          // somebody writes these; ask PalmCity::Dark and IsNight, which also know what to say without
    float Hour = 18.5f;             // 0 to 24
    const TCHAR* HourName = nullptr;        // as the settings page calls it, a literal: Sunset, Dusk, Night
    float Darkness = 0.f;           // 0 daylight, 1 night, smooth between them
    float Rain = 0.f;               // 0 to 1, how hard it rains now
    float Wet = 0.f;                // 0 to 1, how wet the ground is; it dries slowly
    float Cloud = 0.f;              // 0 to 1
    bool bRoof = false;             // there is a roof over the camera

    // The camera.
    bool bFilmed = false;           // the picture comes from a camera beside him, not from his own
    bool bSlow = false;             // the time runs slowly for the picture

    // The frames.
    float Late = 0.f;               // 0 to 1: how many of the last second's frames came later than the limit allows
    int32 Tier = 0;                 // of the picture: 0 as the project has it, 1 saver, 2 balanced, 3 sharp

    // The last thing everybody heard: a shot, a blast, a house that came down.
    FVector BangWhere = FVector::ZeroVector;
    double BangAt = -1.e6;

    static constexpr uint32 Kept = 32;
    FPalmEvent Events[Kept];        // by Serial % Kept
    uint32 Last = 0;                // the serial of the newest
};

namespace PalmCity
{
    /** To read. Any object of the world will do; without a world it is the dry evening on which nothing happens. */
    const FPalmCityState& Now(const UObject* Context);
    /** To write, for the one part that owns the field. */
    FPalmCityState& Write(const UObject* Context);

    float Dark(const UObject* Context);             // 0 daylight, 1 night
    bool IsNight(const UObject* Context);           // the sun is down. UPalmMapStage::NightShown is another thing: it is true in the evening, too
    double Clock(const UObject* Context);           // seconds, as in FPalmEvent::At
    double QuietFor(const UObject* Context);        // seconds since the last bang, a very large number before the first

    void Happened(const UObject* Context, EPalmEvent Kind, const FVector& Where, float Power = 1.f, AActor* Who = nullptr);

    /** Calls Each(const FPalmEvent&) for what happened after the last call with the same Seen, oldest first. Begin with 0. What is older than two seconds is left out. */
    template <typename FEach>
    void Since(const UObject* Context, uint32& Seen, FEach&& Each)
    {
        const FPalmCityState& State = Now(Context);
        const uint32 Newest = State.Last, Lost = Newest > FPalmCityState::Kept ? Newest - FPalmCityState::Kept : 0;
        const double Time = Clock(Context);
        for (uint32 Serial = FMath::Max(Seen, Lost) + 1; Serial <= Newest; ++Serial)
        {
            const FPalmEvent Event = State.Events[Serial % FPalmCityState::Kept];      // a copy: Each may make something else happen
            if (Event.Serial == Serial && Time - Event.At < 2.) Each(Event);
        }
        Seen = Newest;
    }

    /** Something that may cost a frame has just been done: cars moved, a mesh built, lights changed. The frame meter names it when a frame is long. Name: a literal. */
    void Did(const TCHAR* Name, int32 Count = 1);
    struct FCost { const TCHAR* Name = nullptr; int32 Count = 0; uint64 Frame = 0; };
    TConstArrayView<FCost> Costs();                 // the last sixteen, in no order; Frame is GFrameCounter
}
