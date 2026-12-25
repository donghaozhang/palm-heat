#pragma once

#include "CoreMinimal.h"

class ACharacter;
class USkeletalMeshComponent;
struct FBoneContainer;
struct FPoseContext;

// Whoever stands with a gun up faces where he aims, and his shoes went round under him as if he stood on a plate. Here a shoe stays where it came down: hip and spine give
// first, and from a third of a right angle on, or once he has stopped turning, one shoe after the other takes a step to where the clip wants it. The chest and the gun
// stay where the clip has them. palm.TurnSteps 0: nothing of it.
struct FPalmTurnSteps
{
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bAims, float Dt);      // game thread. bAims: he plays a clip for standing with a gun up
    void Evaluate(FPoseContext& Output);                                                                     // the thread of the pose

    /** By how much it moved the ankles against the hip. The searches for the first stride want those of the clip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

private:
    struct FShoe
    {
        FVector At = FVector::ZeroVector, From = FVector::ZeroVector;      // the ball in the world: where it stands, and where its step began
        double Yaw = 0., FromYaw = 0., Clip = 0.;                          // degrees, without a leap at 180: where the toes point, did when the step began, and do in the clip
        FVector Aside = FVector::ZeroVector;                               // off the place the clip has it, in the space of the mesh
        float Turn = 0.f, Lift = 0.f, Heel = 0.f;                          // and turned from there, over the floor, on its toes
        bool bHeld = false;
    };
    struct FSums { float Seconds = 0.f, Turned = 0.f, Off = 0.f, Give = 0.f; int32 Steps = 0; };

    void FindBones(const FBoneContainer& Bones);

    FShoe Shoes[2];
    FTransform World = FTransform::Identity;
    float Step = 0.f, Rate = 0.f, Loose = 0.f, LookIn = 0.f;
    bool bOn = false, bSeen = false, bLow = false, bNear = false, bPlayer = false;

    bool bActive = false;
    float Blend = 0.f, Quiet = 0.f;
    int32 Goes = INDEX_NONE, Last = INDEX_NONE;      // the shoe in the air, and the one that was there before it
    float U = 0.f, Long = .28f, High = 4.f, Since = 0.f;
    float Hip = 0.f, HipRate = 0.f, Give = 0.f;
    FVector Sway = FVector::ZeroVector;
    FSums Sums;

    uint16 Serial = 0;
    bool bBones = false;
    int32 Pelvis = INDEX_NONE, Spine[5], Thigh[2], Calf[2], Foot[2], Ball[2];
    FVector ToeIn[2] = {FVector::YAxisVector, FVector::YAxisVector}, ThighFront[2] = {FVector::YAxisVector, FVector::YAxisVector};
};
