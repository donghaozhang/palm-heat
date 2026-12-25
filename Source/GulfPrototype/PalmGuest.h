#pragma once

#include "CoreMinimal.h"

class AActor;
class ACharacter;
class UPoseableMeshComponent;
class USceneComponent;

/**
 * Somebody else in a car: a body of its own that gets in, sits there, and gets out again. Beside the driver with the hands on the knees, or at the wheel. The one
 * it is made from is not to be seen meanwhile. The poses are his own way into the driver's seat (PalmVehicleBoarding.cpp).
 */
struct FPalmGuest
{
    /** Made from the looks and the pose of the one who stands at the door; sits. False: this car has no such seat. */
    bool Make(AActor& Car, USceneComponent& Root, const FString& Model, ACharacter& Who, bool bAtWheel = false);
    /** Where he gets in or out: the middle of his capsule, and which way he faces there. */
    void StandAt(const FVector& Capsule, double Yaw);
    /** 0: stands at the door. 1: sits. */
    void Pose(float In);
    void Gone();
    bool IsThere() const { return Body.IsValid(); }

private:
    TWeakObjectPtr<UPoseableMeshComponent> Body;
    TArray<FTransform> Stood, Sat;
    TArray<uint8> Limbs;                    // of each bone: 0 the trunk, 1 and 2 the legs, 3 and 4 the arms
    FTransform OnActor, Door, Seat;
    float Was = -1.f;                       // how far in he was last, below 0 before the first time
};
