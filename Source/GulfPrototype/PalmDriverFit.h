#pragma once

#include "CoreMinimal.h"

class UPoseableMeshComponent;

// How somebody sits at the wheel of the bodies of the pack: the back against the seat, the head under the roof, the elbows inside the doors and the fingers round the rim. By the measures of
// each body, for him and for whoever drives in the traffic. palm.DriverFit 0: the arms are stretched to the middle of the rim, as before.
struct FPalmDriverFit
{
    static bool On();
    /** He has just been sat down on his place, in the space of the car. False: this body has no measures here, and he stays as he is. Knees: how far they go apart there, between the door and the
        rim of the wheel, for whoever places the legs next. */
    static bool Seat(UPoseableMeshComponent& Rider, const FString& Body, double& Knees);
    /** The wheel stands at this angle, radians to the right: the hands go along as far as hands can, and then it slips through them. */
    static void Steer(UPoseableMeshComponent& Rider, const FString& Body, float Angle);
};
