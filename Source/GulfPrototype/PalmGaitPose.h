#pragma once

#include "CoreMinimal.h"
#include "PalmFootPlan.h"

class ACharacter;
class UPrimitiveComponent;
class USkeletalMeshComponent;
struct FBoneContainer;
struct FPoseContext;

// The weight of the player's body and the grip of his shoes, on top of whatever clip or formula moves his legs. The body leans the way his pace changes: back when he brakes, with the knees giving
// way and the arms going out, a little forward when he sets off, into a bend when he runs one. A shoe that has come down stays where it is, ball and heading, until its heel takes it off the
// ground, however the capsule goes; what the leg cannot reach any more the hip gives. palm.Gait.Weight 0 and palm.Gait.Plant 0: nothing of it.
// With palm.Gait.Lock no shoe is dragged along either: past the hip the heel comes up round the ball, and then the other shoe takes him and this one goes after it with a step of its own.
struct FPalmGaitPose
{
    /** Game thread. bLegs: he walks, sets off, stops, turns or stands. Share: how much of the lean the clip does not have itself. bStands: nothing but the idle. */
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bLegs, bool bStands, bool bArmed, float Share, float Dt);

    /** Worker, after all that moves the feet along the ground, before the ground under each shoe. */
    void Evaluate(FPoseContext& Output);

    /** By how much it moved the ankles against the hip. The searches for the next stride want those of the clip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

    /** What palm.Gait.Lock has of his shoes in this picture, for the layers after it. */
    FPalmFootPlan Plan;

private:
    enum { AtBall, AtHeel, AtTip, Spots };
    /** A sole as the layers before this one have it: the three places in the world, how high each of them is, and which way it points. The ball is a bone, and that one is higher than its sole. */
    struct FSole
    {
        FVector At[Spots] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector};
        float Low[Spots] = {0.f, 0.f, 0.f};
        float Points = 0.f;
    };

    struct FShoe
    {
        FVector Was = FVector::ZeroVector;       // the ball in the world, as the layers before this one had it
        FVector Anchor = FVector::ZeroVector;    // where it came down
        FVector Keep = FVector::ZeroVector;      // so far beside the clip's place it is shown
        FVector From = FVector::ZeroVector;      // Keep when the small step began
        float Heading = 0.f, Turn = 0.f, TurnFrom = 0.f;        // degrees: which way it pointed when it came down, how far that is from the clip, and at the start of the small step
        float High = 0.f;
        float Step = -1.f;                       // seconds of the small step that brings it back under him, once he stands
        float Off = 0.f;                         // seconds the clip has been pulling it along the ground
        bool bDown = false, bSeen = false;
        // Of the lock alone.
        FVector Rate = FVector::ZeroVector;      // cm/s that Keep changes
        float Held = 0.f;                        // seconds since it came down
        float Lift = 0.f;                        // cm over the clip, on its way through the air
        float Sunk = 0.f;                        // cm the clip has it under the ground there
        float Loose = 1.f;                       // seconds since it was let go
        float Air = 1.f;                         // seconds since it left the ground
        FVector Left = FVector::ZeroVector;      // where the ball did
        float Hops = 0.f;                        // 1: it was so far off the clip then that this is no stride like the last
        float Top = 0.f;                         // cm/s, the fastest it has gone since
        float Peak = 0.f;                        // cm, the highest the clip has had it since
        float Peel = 0.f;                        // degrees the heel is off the ground, round the ball
        int32 Pivot = AtBall;                    // what it stands on and turns round: the heel while the toes are up, the tip when the rest has left the ground
        FVector Spot = FVector::ZeroVector;      // where that stands
        FVector SpotWas[Spots] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector}, SpotShown[Spots] = {FVector::ZeroVector, FVector::ZeroVector, FVector::ZeroVector};       // in the last picture: as the clip had them, and as they were shown
        float LowWas[Spots] = {0.f, 0.f, 0.f};
        float Out = 0.f;                         // cm, how long the leg would have to be with the heel up all the way
        bool bOut = false, bGone = false;        // it does not reach that far any more, or will not in a moment; and so it went, and the clip has not taken it up yet
    };

    void FindBones(const FBoneContainer& Bones);
    void Drag(const FVector (&Ground)[2], const float (&Points)[2], const float (&Low)[2], float (&Lift)[2], float Dt);
    void Hold(const FSole (&Soles)[2], float Dt);
    void Tell(const FVector (&Ground)[2], const float (&Points)[2], const FVector& Hip, float Dt);

    FShoe Shoes[2];
    FTransform World = FTransform::Identity;
    TWeakObjectPtr<const UPrimitiveComponent> Under;                                                      // what he stands on, and where that was
    FTransform UnderWas = FTransform::Identity;
    FVector Last = FVector::ZeroVector, Place = FVector::ZeroVector, Change = FVector::ZeroVector;        // cm/s, cm, cm/s2
    FVector2D Lean = FVector2D::ZeroVector, LeanRate = FVector2D::ZeroVector;                             // degrees and which way, in the world
    float Step = 0.f, Amount = 0.f, Grip = 0.f, Stood = 0.f, Reach = 0.f, Free = 0.f;
    float Swing = 0.f, Middle[2] = {0.f, 0.f};                                                            // how much further the arms swing than the clip has them, and the middle of each swing in degrees
    float Whirl = 0.f, Drives = 0.f, Pace = 0.f, YawWas = 0.f;                                                          // 1: he turns round at a run; the speed he came with; degrees
    float Calm = 0.f, Rough = 0.f;                                                                        // seconds he has gained no pace, and seconds left since the last kerb or stair
    bool bHas = false, bWeight = false, bPlant = false, bStill = false, bFree = false, bSets = false;     // the last: he sets off
    FVector Drift = FVector::ZeroVector, DriftLong = FVector::ZeroVector;                                 // cm/s that the clip takes a standing shoe along, now and over a step
    float Stance = .3f;                                                                                   // seconds a shoe stands for one step, of late
    FVector Settled = FVector::ZeroVector, SettleRate = FVector::ZeroVector;                              // cm and cm/s in the world: the hip of a man who stands goes over his shoes, wherever they came down
    float Landed = 10.f;                                                                                  // seconds since he was last in the air
    float Uneven = 0.f;                                                                                   // 1: he gains or loses pace, or comes round, or has just done so
    float Rested = 0.f;                                                                                   // seconds he has neither gone nor turned, whatever the clip does
    bool bLock = false, bStops = false, bTurns = false;

    uint16 Serial = 0;
    bool bBones = false;
    enum { Hip, Back1, Back2, Back3, Neck, Head, ArmL, ArmR, Count };
    int32 Body[Count] = {INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE};
    int32 Thigh[2] = {INDEX_NONE, INDEX_NONE}, Calf[2] = {INDEX_NONE, INDEX_NONE}, Foot[2] = {INDEX_NONE, INDEX_NONE}, Ball[2] = {INDEX_NONE, INDEX_NONE}, Elbow[2] = {INDEX_NONE, INDEX_NONE};
    FVector ThighFront[2] = {FVector::ZeroVector, FVector::ZeroVector}, HeelIn[2] = {FVector::ZeroVector, FVector::ZeroVector}, TipIn[2] = {FVector::ZeroVector, FVector::ZeroVector}, ToesFore[2] = {FVector::ZeroVector, FVector::ZeroVector}, HeelSide[2] = {FVector::ZeroVector, FVector::ZeroVector};        // then both ends of the sole, in the space of the foot and of the toes, and the way those point
};
