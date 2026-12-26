#pragma once

#include "CoreMinimal.h"

class ACharacter;
class USkeletalMeshComponent;
class USkinnedAsset;
struct FBoneContainer;
struct FPalmFootPlan;
struct FPoseContext;

// Every shoe stands on what is under it: on a slope, across a kerb, on a stair. The layers before this one keep a shoe from sliding, and know one plane, the one under the capsule. Here each
// shoe gets a height and a tilt of its own, the hip goes down as far as the lower leg needs, and the body keeps its height where the capsule jumps up or down a step from one frame to the next.
// palm.FootGround 0: nothing of it. palm.FootGround.Rests: a shoe that stands rests on what is under its heel, its ball and its tip, neither over it nor in it.
struct FPalmFootGround
{
    /** Game thread, before the pose is worked out: the ground under both shoes. Three or four lines a frame, and none while he stands. */
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, float Dt);

    /** Worker, after all that moves the feet along the ground. Plan: which shoes are held there, if the layer before this one knows. It moves none of them across the ground. */
    void Evaluate(FPoseContext& Output, const FPalmFootPlan* Plan = nullptr);

    /** By how much it moved the ankles against the hip. The searches for the next stride want those of the clip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};
    /** How far the lowest place of each sole is over the ground in this picture, in cm: so far the next layer may let a shoe down. */
    float Clear[2] = {0.f, 0.f};
    /** The ground under each of them, which way it faces, in the space of the mesh. */
    FVector Lies[2] = {FVector::UpVector, FVector::UpVector};
    /** Game thread, before TakeInputs: something else has just put him down, a car as he got out. His shoes are on the ground already, so there is no fading in: all of it from the first picture on. */
    bool bPutDown = false;

private:
    enum { Heel, Middle, Tread, Tip, Places };        // under a sole, from behind
    struct FShoe
    {
        FVector Ball = FVector::ZeroVector, Ankle = FVector::ZeroVector;      // in the world, as last shown
        FVector Goes = FVector::ZeroVector;                                   // cm/s
        FVector Asked = FVector::ZeroVector, AskedNext = FVector::ZeroVector; // where the lines went down
        float Age = 0.f;                 // of the line under the ball, in seconds
        FVector Known[16];               // the last places a line went down, with the ground there: what the heel comes over, the toes have asked already
        int32 KnownNum = 0, KnownMost = 8;        // how many of them it keeps: 16 with palm.FootGround.Rests
        bool bSeen = false, bAsked = false, bNext = false, bAhead = false;    // bNext: there is a second line, before a shoe that swings (bAhead) or under the heel of one that stands
        float Under = 0.f, Next = 0.f;   // the ground there, in the world
        FVector Normal = FVector::UpVector;
        float Soft = 0.f;                // the ground this shoe goes by now
        FVector Tilt = FVector::UpVector;
        float Load = 1.f;                // 1: it stands, 0: it swings
        float High = 0.f;                // how far the clip holds it off its floor
        bool bLands = false;             // it swings and comes down: what is under the heel counts now, not what is ahead
        void Learn(const FVector& At, float Z) { Known[KnownNum++ % KnownMost] = FVector(At.X, At.Y, Z); }
        bool Knows(const FVector& At, double Within, float& OutZ) const;

        FVector Flat[Places], Felt[Places];                     // in the world: where those places are if the shoe does not tilt, and where the lines for them went down, with the ground there
        bool bFelt[Places] = {false, false, false, false};
        bool bHeld = false;              // the layer before this one holds it there
        float Lies = 0.f;                // 1: he stands about, and the whole sole is flat on the ground
        float Freed = 0.f;               // seconds left for which it is off the ground, since that layer let it go
        float HeldWas = 0.f;
        bool bTouches = false;           // the leg has reached the ground since the shoe came down
        int32 EdgeEnd = INDEX_NONE;      // the last place, from the end that is there, on the higher side of an edge
        float EdgeIn = 0.f, EdgeOut = 1.f;                      // between that place and the next one the edge is somewhere from here to there
        FVector EdgeFor = FVector::ZeroVector;
        float Rests = 0.f;               // 1: it touches the ground with its lowest place, 0: it is as high over it as in the clip
        float Leaves = 0.f;              // 1: it has gone over the edge it stood on, and carries nobody any more
        bool bLeaves = false;
        float Put = 0.f;                 // the height in the world to which the floor of the clip is brought for it
        float Comes = 0.f;               // the ground in the world on which it will stand once it is down
        float Still = 0.f;               // seconds it has not moved, for the log
        double Climbs(const FVector& Way) const { return -(Way.X * Normal.X + Way.Y * Normal.Y) / FMath::Max(.3, Normal.Z); }        // the slope under the ball, on that way
        float GroundAt(const FVector& At, int32 Place) const;
    };
    struct FSole
    {
        FVector Heel = FVector::ZeroVector, Tread = FVector::ZeroVector, Tip = FVector::ZeroVector;        // three places under it: the first two in the space of the foot, the tip in that of the toes
        FVector Up = FVector::UpVector, TipUp = FVector::UpVector;                                         // what is up there when it is flat on the ground
        void Find(const FTransform& InFoot, const FTransform& InToes);
    };
    struct FSums
    {
        float Seconds = 0.f, Hover = 0.f, HoverMost = 0.f, DigMost = 0.f, Slide = 0.f, SlideSeconds = 0.f, Low = 0.f, High = 0.f;
        float RestGap = 0.f, RestDig = 0.f;
        int32 Count = 0, Lines = 0, Short = 0, Rest = 0, RestOff = 0;
    };

    void FindBones(const FBoneContainer& Bones);
    void FindWorn(const USkeletalMeshComponent& Mesh);
    void Report(const ACharacter& Owner, bool bShown);
    void Settle(int32 Side, const FVector* Sole, const FTransform& InFoot, const FTransform& InToes, double Plane, double Scale, float Dt, FQuat& Turn, FQuat& Curl);

    FShoe Shoes[2];
    FTransform World = FTransform::Identity;
    FVector Velocity = FVector::ZeroVector;
    float FloorZ = 0.f, LastPlane = 0.f;
    float Step = 0.f;
    float Blend = 0.f, Drops = 0.f, Fresh = 0.f, Stood = 0.f;
    float HipZ = 0.f, HipRate = 0.f, Reach = 0.f, ReachRate = 0.f;
    double HipAt = 0., HipGoes = 0.;            // the height in the world to which the floor of the clip is brought for the hip, and how fast that goes up or down
    double HipTop = 0.;                         // how high the legs let it
    bool bHipTop = false;
    float LookIn = 0.f;
    bool bTold = false;         // the layer before says which shoes stand: one it does not name is still on its way, however low and slow the clip has it
    bool bNear = false, bOn = false, bShow = false, bHas = false, bPlayer = false, bRests = false;
    FSums Sums;

    uint16 Serial = 0;
    bool bBones = false;
    int32 Pelvis = INDEX_NONE, Thigh[2] = {INDEX_NONE, INDEX_NONE}, Calf[2] = {INDEX_NONE, INDEX_NONE}, Foot[2] = {INDEX_NONE, INDEX_NONE}, Ball[2] = {INDEX_NONE, INDEX_NONE};
    FSole Soles[2], Worn[2];                    // Worn: those of what he is seen in. That hangs on a mesh nobody sees, and its feet are longer
    TWeakObjectPtr<const USkinnedAsset> Wears;
    bool bWorn = false;
    FVector ThighFront[2] = {FVector::ZeroVector, FVector::ZeroVector};
};

// The eye over a kerb. The capsule is up the step, or down on its haunches, from one frame to the next, and the arm of the camera hangs on it without any give: the picture takes a fifth of a
// second over what the capsule does at once. palm.StepView 0: it jumps with the capsule.
struct FPalmStepView
{
    static void Apply(const ACharacter& Hero, float Dt, FVector& Eye);
};
