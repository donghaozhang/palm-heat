#pragma once

#include "CoreMinimal.h"

class ACharacter;
class USkeletalMeshComponent;
struct FBoneContainer;
struct FPoseContext;

// Every shoe stands on what is under it: on a slope, across a kerb, on a stair. The layers before this one keep a shoe from sliding, and know one plane, the one under the capsule. Here each
// shoe gets a height and a tilt of its own, the hip goes down as far as the lower leg needs, and the body keeps its height where the capsule jumps up or down a step from one frame to the next.
// palm.FootGround 0: nothing of it.
struct FPalmFootGround
{
    /** Game thread, before the pose is worked out: the ground under both shoes. Three lines a frame at most, and none while he stands. */
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, float Dt);

    /** Worker, after all that moves the feet along the ground. */
    void Evaluate(FPoseContext& Output);

    /** By how much it moved the ankles against the hip. The searches for the next stride want those of the clip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

private:
    struct FShoe
    {
        FVector Ball = FVector::ZeroVector, Ankle = FVector::ZeroVector;      // in the world, as last shown
        FVector Goes = FVector::ZeroVector;                                   // cm/s
        FVector Asked = FVector::ZeroVector, AskedNext = FVector::ZeroVector; // where the lines went down
        float Age = 0.f;                 // of the line under the ball, in seconds
        FVector Known[8];                // the last places a line went down, with the ground there: what the heel comes over, the toes have asked already
        int32 KnownNum = 0;
        bool bSeen = false, bAsked = false, bNext = false, bAhead = false;    // bNext: there is a second line, before a shoe that swings (bAhead) or under the heel of one that stands
        float Under = 0.f, Next = 0.f;   // the ground there, in the world
        FVector Normal = FVector::UpVector;
        float Soft = 0.f;                // the ground this shoe goes by now
        FVector Tilt = FVector::UpVector;
        float Load = 1.f;                // 1: it stands, 0: it swings
        float High = 0.f;                // how far the clip holds it off its floor
        bool bLands = false;             // it swings and comes down: what is under the heel counts now, not what is ahead
        void Learn(const FVector& At, float Z) { Known[KnownNum++ % 8] = FVector(At.X, At.Y, Z); }
        bool Knows(const FVector& At, double Within, float& OutZ) const;
    };
    struct FSums { float Seconds = 0.f, Hover = 0.f, HoverMost = 0.f, DigMost = 0.f, Slide = 0.f, SlideSeconds = 0.f, Low = 0.f, High = 0.f; int32 Count = 0, Lines = 0, Short = 0; };

    void FindBones(const FBoneContainer& Bones);
    void Report(const ACharacter& Owner, bool bShown);

    FShoe Shoes[2];
    FTransform World = FTransform::Identity;
    FVector Velocity = FVector::ZeroVector;
    float FloorZ = 0.f, LastPlane = 0.f;
    float Step = 0.f;
    float Blend = 0.f;
    float HipZ = 0.f, HipRate = 0.f, Reach = 0.f;
    float LookIn = 0.f;
    bool bNear = false, bOn = false, bShow = false, bHas = false, bPlayer = false;
    FSums Sums;

    uint16 Serial = 0;
    bool bBones = false;
    int32 Pelvis = INDEX_NONE, Thigh[2] = {INDEX_NONE, INDEX_NONE}, Calf[2] = {INDEX_NONE, INDEX_NONE}, Foot[2] = {INDEX_NONE, INDEX_NONE}, Ball[2] = {INDEX_NONE, INDEX_NONE};
    FVector HeelIn[2], TreadIn[2], TipIn[2];        // three places under the sole: the first two in the space of the foot, the tip in that of the toes
    FVector ThighFront[2] = {FVector::ZeroVector, FVector::ZeroVector};
};

// The eye over a kerb. The capsule is up the step, or down on its haunches, from one frame to the next, and the arm of the camera hangs on it without any give: the picture takes a fifth of a
// second over what the capsule does at once. palm.StepView 0: it jumps with the capsule.
struct FPalmStepView
{
    static void Apply(const ACharacter& Hero, float Dt, FVector& Eye);
};
