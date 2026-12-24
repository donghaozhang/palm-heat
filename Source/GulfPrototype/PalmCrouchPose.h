#pragma once

#include "CoreMinimal.h"

class ACharacter;
struct FBoneContainer;
struct FPoseContext;

// A crouch made out of whatever the body does on its feet: the hip comes down, one shoe goes back onto its ball with the knee just off
// the ground, the trunk leans over the front knee and empty hands come in front of it. A gun stays where the standing clip aims it.
// The clips there are for crouching show a wrestler: the back level, the legs apart, the arms hanging out to the sides.
struct FPalmCrouchPose
{
    static bool On();        // palm.CrouchPose

    void TakeInputs(const ACharacter* Owner, float Dt);      // game thread
    void Evaluate(FPoseContext& Output);                     // the thread of the pose

private:
    enum { Hip, Spine1, Spine2, Spine3, Spine4, Spine5, Neck1, Neck2, Head,
           ThighL, CalfL, FootL, BallL, ThighR, CalfR, FootR, BallR,
           ClavL, UpperL, LowerL, HandL, IndexL, MiddleL, PinkyL, ClavR, UpperR, LowerR, HandR, IndexR, MiddleR, PinkyR, BoneNum };

    void FindBones(const FBoneContainer& Bones);

    int32 Bone[BoneNum];
    FVector KneeFront[2] = {FVector::YAxisVector, FVector::YAxisVector};      // where the front of a thigh is, in its own space
    uint16 Serial = 0;
    bool bBones = false;

    bool bDown = false, bWalks = false, bHolds = false, bRaised = false;
    float Step = 0.f;
    float Low = 0.f, LowRate = 0.f;              // 0 on his feet, 1 down
    float Still = 1.f, StillRate = 0.f;          // 1 he stays where he is, 0 he creeps
    float Empty = 1.f, EmptyRate = 0.f;          // 1 nothing in his hands
    float Level = 0.f, LevelRate = 0.f;          // 1 a gun is up: the chest stays as the clip has it
};
