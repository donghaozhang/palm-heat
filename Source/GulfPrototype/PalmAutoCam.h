#pragma once

#include "CoreMinimal.h"

class AActor;
class ACameraActor;
class APlayerController;

// Now and then, while he plays by himself, a picture from the side of the road, from before the car or from above, and not always from behind him: a film of
// it looks like a film. palm.Auto.Camera 0 stays behind him. With palm.Shots, which is on, UPalmDirector does it, and the four pictures here rest.
class FPalmAutoCam
{
public:
    /** Him: himself on foot, or the car he drives. bMay: nothing goes on for which the game wants the view. */
    void Tick(APlayerController& PC, const AActor& Him, bool bDrives, bool bMay, float DeltaSeconds);
    /** Behind him again. */
    void Back(APlayerController& PC);

private:
    enum class EShot : uint8 { Own, Kerb, Nose, Wheel, Crane };
    EShot Shot = EShot::Own;
    TWeakObjectPtr<ACameraActor> Camera;
    double Clock = 0., Began = 0., Until = 4.;
    float Unseen = 0.f, Fov = 50.f;
    FVector Place = FVector::ZeroVector;    // a camera that stands: where; one that goes along: from him, as he is turned
    double Yaw = 0.;
    int32 Turn = 0;
    bool bHud = true;

    bool Begin(EShot Which, APlayerController& PC, const AActor& Him, bool bDrives);
    void Home(APlayerController& PC);
    /** False: this picture is over. */
    bool Goes(const AActor& Him, bool bDrives, float DeltaSeconds);
};
