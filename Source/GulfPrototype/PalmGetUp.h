#pragma once

#include "CoreMinimal.h"
#include "PalmStaggerPose.h"

/** Which way he goes down, or how he lies: on his back, on his face, on one side. */
enum class EPalmLies : uint8 { Back, Face, Left, Right };

/** A fall and the way up again without a clip. The hips, the tilt of the back, hands and shoes go from station to station on a floor of their own, the limbs follow them: knees, seat, back and head
    come down one after the other, the hands before them. The floor (Stage) stays where he stood; he looks along its +Y. */
struct FPalmTumble
{
    /** From his feet. Lies: seconds on the ground before he gets up. Hurry: how fast he gets up, 1 = an ordinary man. Folds: nothing sweeps him away, a knee gives and he sinks on his seat.
        Thrown: backwards through the air, over his shoulder on to his face, and up from there; he looks the other way then. */
    void Fall(EPalmLies Way, float Lies, float Hurry, bool bFolds = false, bool bThrown = false);
    /** Out of any pose he lies in, of a limp body for one. */
    void Rise(EPalmLies Way, float Hurry);
    /** The pose at this time, laid over what the clips say. Stage: the floor, in the space of the mesh. Out: how deep anything was in the ground before it was lifted out of it, cm. */
    float Pose(const FPalmLimbs& Limbs, const FTransform& Stage, float At, TArray<FTransform>& Space) const;
    /** Where the capsule belongs at this time, on the stage. */
    FVector Root(float At) const;
    /** Where he will stand. */
    FVector End() const { return Stops.Num() ? Stops.Last().Root : FVector::ZeroVector; }
    float Seconds() const { return Stops.Num() ? Stops.Last().T : 0.f; }
    float Landed = 0.f, Rises = 0.f, OnFeet = 0.f;      // when he lies, starts up, carries himself
    float Faces = 0.f;                                  // which way he looks in the end, degrees round the stage

    /** Everything he does with his body at one moment. */
    struct FStop
    {
        float T = 0.f;
        bool bHard = false;                             // he runs into the ground here and does not slow down before it
        FVector Hip = FVector::ZeroVector, Root = FVector::ZeroVector;
        FVector2D Tip = FVector2D::ZeroVector, Bend = FVector2D::ZeroVector;      // of the hips, of the back over them: degrees that way
        float Spin = 0.f, Nod = 0.f, Look = 0.f;
        FVector Hand[2], Foot[2];
        float Flat[2] = {0.f, 0.f};                     // the palm lies on the ground
        FVector2D Toe[2];
    };
private:
    TArray<FStop> Stops;
    FStop Now(float At) const;
    void Add(EPalmLies Way, const struct FPalmStation* From, int32 Count, float Start, float Rate);
    void Up(EPalmLies Way, bool bQuick, int32 First, float Hurry, const FStop* About = nullptr);
};
