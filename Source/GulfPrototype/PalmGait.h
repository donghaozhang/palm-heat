#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;
struct FPalmLead;

// How the player's weight goes into the ground, over the clips and the running model. palm.Gait 0: nothing of it. Every part has a switch of its own besides.
namespace PalmGait
{
    /** palm.Gait. */
    bool On();

    /** palm.Gait.Blocked: whatever stands in his way, his feet stop within a few pictures, at any pace and from standing as well. One hand goes to the wall and stays there while he pushes,
     *  the shoes stay where they came down, and he walks off at once when the way is free. */
    bool Blocked();

    /** palm.Gait.Stop: he comes to a halt within two or three steps. The clips of a stop begin at the steps that brake, and go by a little faster. */
    bool Stop();
    /** The part of a clip that may begin a stop, in seconds of the clip, and how much faster than its table says it plays. */
    void Window(const FPalmLead& Clip, float& From, float& To);
    float Pace(const FPalmLead& Clip);

    /** palm.Gait.Weight, palm.Gait.Plant: the lean of his body and the grip of his shoes, PalmGaitPose. */
    bool Weight();
    bool Plant();
    /** From the worker: degrees back and forward, cm a shoe is held beside its clip, cm the hip gave. For the log. */
    void Told(float Back, float Fore, float Kept, float Gave);
    /** And which shoes it held to the ground in this picture: 1 the left one, 2 the right one. */
    void Held(int32 Shoes);
    /** Whether he sets off just now, out of a stand, a stroll or a turn, and how much of the push he gives it: 0 to 1. Pace that a kerb, a stair, a bend or somebody he ran into took from him
     *  he has back without one. The game thread says it, the worker asks. */
    void SetsOff(float Share);
    float SetsOff();

    /** What the shoes really do on the ground, whatever the switches say: a PALM_GAIT line after every walk. Game thread, once a frame, after his pose was asked for. */
    void Measure(const AGulfCharacter& Hero, float Dt);
}
