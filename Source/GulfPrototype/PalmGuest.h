#pragma once

#include "CoreMinimal.h"

class AActor;
class ACharacter;
class UPoseableMeshComponent;
class USceneComponent;

/**
 * Somebody beside the driver: a body of its own that gets in at the right door, sits there with the hands on the knees, and gets out again. The one it is made
 * from stays hidden meanwhile. The poses are the driver's own way in, on the other side (PalmVehicleBoarding.cpp).
 */
struct FPalmGuest
{
    /** Made from the looks and the pose of the one who stands at the door. False: this car has no seat beside the driver. */
    bool Make(AActor& Car, USceneComponent& Root, const FString& Model, ACharacter& Who);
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
};
