#pragma once

#include "CoreMinimal.h"
#include "PalmPose.h"

class ACharacter;
class AGulfCharacter;
class USkeletalMeshComponent;
struct FBoneContainer;

// What a body does without being asked, over whatever clip runs. Who stands breathes, and pants when he has just run; every few seconds his weight goes over to the other leg and the free hip
// drops; his fingers hang loose and move. Who walks turns his shoulders against his legs, keeps his head still over them, and his forearms trail behind the swing. Before a jump the knees bend, and they
// take the blow when he comes down. And no hand hangs inside a thigh. The shoes stay where the clip and the ground want them. Only for the player and who is near the lens.
//   palm.Body 0     the clips alone, as before
// The player who stands for a while with nothing to do does not let both arms hang for ever either: hands on the hips, arms crossed, one hand on the hip, until he moves. The people of the street
// have UPalmLife for that.
//   palm.Body.Ease 0     he does
struct FPalmBody
{
    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, const FPalmPoseAsk& Pose, bool bAims, bool bArmed, float Dt);      // game thread. bArmed: he plays a clip with a gun in both hands
    /** What he does with his hands: as he is told, or his own way of standing. Hero: nobody, for all but him. bLoops: the clip goes on for ever, so he neither waves nor strikes. Game thread, before the pose is taken. */
    FPalmPoseAsk& Eases(const AGulfCharacter* Hero, FPalmPoseAsk& Asked, bool bLoops, float Dt);
    void Evaluate(FPoseContext& Output);                                                                                               // the thread of the pose

    /** By how much it moved the ankles against the hip. */
    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

    /** palm.Body: a jump begins with the knees. */
    static bool JumpsFromTheKnees();

private:
    enum { Hip, Spine1, Spine2, Spine3, Spine4, Spine5, Neck1, Neck2, ClavL, ClavR, UpperL, UpperR, LowerL, LowerR, HandL, HandR, ThighL, ThighR, CalfL, CalfR, FootL, FootR, BoneNum };
    void FindBones(const FBoneContainer& Bones);

    // What the game thread says.
    bool bOn = false, bGround = false, bStands = false, bHolds = false, bPosed = false, bSits = false, bBends = false, bPlayer = false, bNear = false, bClose = false, bFell = false, bAimed = false;
    float Speed = 0.f, Fall = 0.f, Step = 0.f, LookIn = 0.f, Blow = 0.f;
    float Puff = 0.f;                               // 0 rested, 1 out of breath
    FPalmPoseAsk Ease;                              // how he stands
    FVector EaseAt = FVector::ZeroVector;           // and where
    float Still = 0.f;                              // for so many seconds
    int32 EaseWay = 0;

    // What goes on from frame to frame.
    float Whole = 0.f;                              // how much of it all there is
    float Posed = 0.f, Hangs = 0.f;                 // how far a pose has his arms, and how far they hang our way. Both come and go slowly, or his hands jump by some centimetres in one picture
    float Breath = 0.f, Clock = 0.f;                // the first runs from 0 to 1 with every breath
    float Stand = 0.f, StandBy = 0.f, Go = 0.f, GoBy = 0.f;
    float Side = 0.f, SideBy = 0.f, SideTo = 0.f, SideFor = 0.f;       // which leg carries him: 1 his left one
    float Own = 0.f;                                // how far the clip itself has taken the hip aside of late, in centimetres
    float Bend = 0.f, BendBy = 0.f, Throw = 0.f, ThrowFor = 0.f;       // before the jump, and the arms on the way up
    float Drop = 0.f, DropBy = 0.f;                 // after it: how deep the knees went, in centimetres
    float Swing = 0.f, Late = 0.f;                  // which foot is in front, and the same a little later
    FVector2f Off[2] = {FVector2f::ZeroVector, FVector2f::ZeroVector};
    FRandomStream Chance;
    bool bSeeded = false;

    uint16 Serial = 0;
    bool bBones = false;
    int32 Bone[BoneNum] = {}, Finger[2][4][2] = {};
    FVector ThighFront[2] = {FVector::YAxisVector, FVector::YAxisVector};
};
