#pragma once

#include "CoreMinimal.h"

/** Which bones of a mesh are his limbs, by their place in its list. Found once for a mesh. In the space of a mesh he looks along +Y and his left is +X. */
struct FPalmLimbs
{
    enum EBone : uint8
    {
        Hip, Spine1, Spine2, Spine3, Spine4, Spine5, Neck1, Neck2, Head, ClavL, ClavR, UpperL, UpperR, LowerL, LowerR, HandL, HandR,
        ThighL, ThighR, CalfL, CalfR, FootL, FootR, Count
    };
    TArray<int32> Parent;
    TArray<uint8> Is;               // what a bone is to us; Count: nothing
    int32 At[Count];
    FVector Front[2];               // where the knee points, in the axes of the thigh
    FVector Fingers[2], Palm[2];    // where the fingers point and the palm looks, in the axes of the hand
    double Leg = 85.5;              // hip to ankle, stretched
    bool bGood = false;

    void Find(TConstArrayView<FName> Names, TConstArrayView<int32> Parents, TConstArrayView<FTransform> Stands);
};

/** What is done to a finished pose: bones turned about the axes of the mesh, the hips moved, arms sent some way, ankles and hands put somewhere. */
struct FPalmPoseChange
{
    struct FEnd
    {
        FVector To = FVector::ZeroVector, Pole = FVector::ZeroVector;       // no pole: the knee keeps its side
        FQuat Spin = FQuat::Identity;
        float Much = 0.f, SpinMuch = 0.f;
        double Above = -1.e6;                                               // knee and elbow stay over this height
    };
    FQuat Turn[FPalmLimbs::Count];
    FVector Shift = FVector::ZeroVector;
    FVector Way[4];                 // upper arm left and right, forearm left and right
    float WayMuch[4] = {0.f, 0.f, 0.f, 0.f};
    FEnd Leg[2], Arm[2];

    FPalmPoseChange();
    void Apply(const FPalmLimbs& Limbs, TArray<FTransform>& Space) const;
};

/** From one pose to another by the bones' own turns, so that no limb grows short on the way. Much 0: From, 1: To. */
void PalmBlendPose(const FPalmLimbs& Limbs, const TArray<FTransform>& From, TArray<FTransform>& To, float Much);

/** One blow as the body feels it, in the space of the mesh. */
struct FPalmStaggerBlow
{
    enum EPart : uint8 { Head, Chest, Belly, Leg };
    FVector Way = FVector::ZeroVector;      // where it pushes, flat, one long
    FVector Point = FVector::ZeroVector;    // from the middle of the body, cm
    EPart Part = Chest;
    float Power = 1.f;                      // 1 = a good punch
    float Slide = 40.f;                     // how far it takes him, cm
    bool bWound = false;                    // a hand goes there afterwards
};

/** Somebody who was hit and keeps his feet: the back gives, the arms fly out, the shoes stay where they stand until he has to step. */
struct FPalmStaggerReel
{
    void Blow(const FPalmStaggerBlow& B, const FVector& SlideWay);
    /** Once a frame, on the pose the clips made. Component: where the mesh is. Carry: what the capsule is moved by after this, in the world. Free: his legs are his own, he walks. */
    void Pose(const FPalmLimbs& Limbs, const FTransform& Component, float Dt, bool bFree, float HoldsGun, TArray<FTransform>& Space, FVector& Carry);
    bool IsCalm() const { return bCalm; }
    bool Stands() const { return Feet[0].U < 0.f && Feet[1].U < 0.f && Left.SizeSquared() < 4.; }
    void Rest();                            // at once, for one who falls or drives off
    float Shaky = 0.f;                      // how badly he stands, 0 to 1
    int32 Steps = 0;

private:
    struct FSpring
    {
        FVector2D Goal = FVector2D::ZeroVector, Now = FVector2D::ZeroVector, By = FVector2D::ZeroVector;
        void Go(float Dt, double Stiff, double Damp, double Fades);
    };
    struct FFoot
    {
        FVector At = FVector::ZeroVector, From = FVector::ZeroVector, To = FVector::ZeroVector;
        FQuat Spin = FQuat::Identity, SpinFrom = FQuat::Identity, SpinTo = FQuat::Identity;
        float U = -1.f, For = .22f, High = 8.f;
    };
    FSpring Tip, Nod, Hips;                 // the back, the head, the hips: where the top goes, degrees and cm
    FSpring Twist, Down, Arms, Fold;        // X: shoulders, Y: face; X: sink; X: arms out, Y: hands before the belly; X: the back over the belt
    FSpring Knee, Flung;                    // X left, Y right: that leg gives, that arm is torn along with the shoulder
    FFoot Feet[2];
    FVector Left = FVector::ZeroVector, LeftBy = FVector::ZeroVector;       // the way he still goes, world
    FVector2D ArmsWay = FVector2D::ZeroVector, ArmsGo = FVector2D::ZeroVector;     // where the last blow sent them, and where they are on the way
    int32 Wound = INDEX_NONE;               // left and right shoulder, left and right thigh, chest
    float Grip = 0.f;                       // the hand is there
    float Clock = 0.f, Planted = 0.f, Since = 100.f;
    bool bPlanted = false, bCalm = true;
};
