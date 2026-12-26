#pragma once

#include "CoreMinimal.h"

class ACharacter;
class USkeletalMeshComponent;
struct FBoneContainer;
struct FPalmFootGround;
struct FPalmFootPlan;
struct FPoseContext;

// The knees, after all that moves the feet. A shoe that is held behind him pulls its leg straight, and the picture in which it is let go bends the knee by forty degrees. Here a leg gets no
// straighter than the clip has it or a little, and a knee bends and turns only so much faster than it does in the clip. What that costs, the hip gives where a leg carries him, up and down
// and nowhere else, and the shoe where it is in the air: it trails for a few pictures. A shoe that is held or stands is not moved at all. palm.LegEase 0: nothing of it.
struct FPalmLegEase
{
    /** Game thread. bLegs: he stands or walks, as FPalmGaitPose has it. */
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bLegs, float Dt);

    /** Worker, before the layers that hold the shoes: how the clip has the knees. */
    void Watch(FPoseContext& Output);

    /** Worker, after FPalmFootGround. Plan: which shoes are held, if anybody knows. Ground: how far a shoe may come down. */
    void Evaluate(FPoseContext& Output, const FPalmFootPlan* Plan, const FPalmFootGround* Ground = nullptr);

    /** By how much it moved the ankles against the hip. The searches for the next stride want those of the clip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

private:
    struct FKnee
    {
        double Bend = 0.;                       // degrees, 0: straight
        FVector Limb = FVector::DownVector;     // from the hip to the ankle
        FVector Side = FVector::YAxisVector;    // where the knee points, across that
        bool bSide = false;                     // it is bent enough to point anywhere
    };
    struct FSums
    {
        float Seconds = 0.f, Step = 0.f, StepIn = 0.f, Turn = 0.f, TurnIn = 0.f, Hip = 0.f, HipMost = 0.f, Trail = 0.f;
        int32 Snaps = 0, SnapsIn = 0;
    };

    void FindBones(const FBoneContainer& Bones);
    static FKnee Read(const FVector& Hip, const FVector& Knee, const FVector& Ankle);
    static double Turned(const FKnee& From, const FKnee& To);

    FTransform World = FTransform::Identity;
    float Step = 0.f, Blend = 0.f, Fell = 0.f;
    float Give = 0.f, GiveRate = 0.f;           // cm the hip is down so that no leg that carries is quite straight
    float HipNow = 0.f, HipRate = 0.f;          // cm it is up or down all in all
    FVector Trails[2] = {FVector::ZeroVector, FVector::ZeroVector};        // cm a shoe in the air was off its way
    bool bMine = false, bOn = false, bAir = false, bHas = false, bWatched = false, bWasWatched = false;
    FKnee Clip[2], ClipWas[2], Shown[2], CameIn[2];
    double ClipLong[2] = {1., 1.};              // of the whole leg, how long it is in the clip
    bool bHeld[2] = {false, false};             // the layer before holds the shoe there
    float HeldWas[2] = {0.f, 0.f};
    FVector AnkleWas[2] = {FVector::ZeroVector, FVector::ZeroVector};      // in the world
    FSums Sums;

    uint16 Serial = 0;
    bool bBones = false;
    int32 Pelvis = INDEX_NONE, Thigh[2] = {INDEX_NONE, INDEX_NONE}, Calf[2] = {INDEX_NONE, INDEX_NONE}, Foot[2] = {INDEX_NONE, INDEX_NONE};
};
