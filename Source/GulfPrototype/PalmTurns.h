#pragma once

// Who works in this frame and who may wait. Eighty cars drive about the city and nine of them are in the picture, but every one of them used to look for the
// ground under its wheels, sweep its box along the road and move its fourteen parts in every frame, twice when the frame was a long one.
//   in the picture     as before up to sixty metres; further off one long step instead of two short ones, and from 220 metres every other frame. A long lens brings all of it nearer.
//   out of it          one long step a frame up to forty metres, for the shadows and the lights that reach into the picture; every other frame up to ninety; then every fourth
//   never kept waiting who is driven, hit, boarded or after somebody, and whoever is within twenty-five metres of the player
// Nobody loses time: what he has waited comes with his next turn. While a film is made in equal steps everybody works in every frame.
//
// And four things that cost time in every frame and that nobody ever sees:
//   the engine's books of what stands where for finding a way on foot, which nothing in this game asks for: every part of every moving car was looked up in them
//   the wait for the physics, handed to another thread and waited for: the game thread does that little by itself in less time than it waited
//   the cloth of flags that are not in the picture
//   the cameras that came with the bought map and look at nothing
//
//   palm.Turns 0             as it was, all of it
//   palm.Turns.Cars 0        every car in every frame
//   palm.Turns.Budget 1000   microseconds a frame for all who take turns; whoever comes too late waits for the next frame, but never longer than an eighth of a second
//   palm.Turns.Nav 0, palm.Turns.Physics 0, palm.Turns.Cloth 0, palm.Turns.Idle 0      each of the four as the engine does it
//   palm.Turns.Report        a line in the log, PALM_TURNS; there is one every twenty seconds anyway
// Game thread only.
#include "CoreMinimal.h"

class AActor;
class UWorld;

namespace PalmTurns
{
    enum class EStep : uint8
    {
        Wait,           // not his turn: leave at once. His time is kept for him
        Coarse,         // his turn, and one long step will do. Dt now holds all the time since his last one
        Full            // as if nobody had asked. Dt holds what he may still have been owed
    };

    /** The longest single step a Coarse turn is made in, in seconds: up to here the cars stay steady on their springs and tyres. */
    constexpr float LongStep = .07f;

    /** First thing in the Tick of somebody who costs time in every frame. Reach: from his middle to his furthest corner, in centimetres.
     *  bWatched: he is driven, hit, or does something one would look at. */
    EStep Take(const AActor& Who, float Reach, bool bWatched, float& Dt);

    /** One on the stack for as long as his work lasts, so that the frame knows what it has already spent. */
    struct FWork
    {
        FWork();
        ~FWork();
        FWork(const FWork&) = delete;
        FWork& operator=(const FWork&) = delete;
    private:
        uint64 Began;
    };

    /** Whether something of that size can be in the picture. Margin: radians around it that still count. */
    bool Sees(const UWorld* World, const FVector& At, float Reach, float Margin = .1f);
}
