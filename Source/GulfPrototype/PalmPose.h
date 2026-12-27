#pragma once

#include "CoreMinimal.h"

struct FPoseContext;

// Poses the game has no clips for: to sit, to drink a coffee, to read the paper, to take a picture, to play the guitar. They are worked out from where the hands,
// the feet and the hip belong, and laid over whatever clip runs, so that somebody who walks can carry a cup and somebody who sits can still wave.
// UPalmLife says who does what; palm.Life.Pose 0 leaves everybody to the clips alone.
enum class EPalmPose : uint8 { None, Sit, SitTable, SitRead, Coffee, Read, Photo, Crossed, Hips, Clap, Guitar, Sway, Tray, Umbrella, Cower, Push, Pockets, OneHip, Chat, Point,
    Flinch, Shield, Shock, Phone, HandsUp, Kneel, Prone, Hide, Cringe,       // what fear does with them: UPalmFear says when
    Carry,                // a bag in the hand that hangs down
    Lean, Count };        // his back against a wall

namespace PalmPose
{
    inline bool Sits(EPalmPose Kind) { return Kind == EPalmPose::Sit || Kind == EPalmPose::SitTable || Kind == EPalmPose::SitRead || Kind == EPalmPose::Cringe; }
    /** Fear on two feet: from one of these to the next the body goes straight over, without standing up in between. */
    inline bool Frights(EPalmPose Kind) { return Kind == EPalmPose::Cower || (Kind >= EPalmPose::Flinch && Kind <= EPalmPose::Hide); }
    const TCHAR* Name(EPalmPose Kind);

    /** palm.Life.Grip: the right hand closes round what it holds, and the cups and the guitar are modelled. Any thread. */
    bool Grips();
    /** palm.Life.Hands: arms, palms and the phone lie where they belong instead of inside of him. Any thread. */
    bool Hands();
    /** The right hand in its own space, from the rest pose: the way of the fingers, the way to the thumb, and the root of the middle finger. False: no such bones. */
    struct FHandShape { FVector Fingers = FVector::ForwardVector, Thumb = FVector::UpVector, Root = FVector::ZeroVector; FVector Palm() const { return FVector::CrossProduct(Fingers, Thumb); } };
    bool Shape(const FVector& Index, const FVector& Middle, const FVector& Pinky, FHandShape& Out);
}

// What is wanted. A member of the anim instance, written on the game thread.
struct FPalmPoseAsk
{
    EPalmPose Kind = EPalmPose::None;
    bool bGesture = false;          // he talks or waves: the arms are the clip's, but not of one who sits
    bool bTells = false;            // a bag hangs from his right hand and he talks to those he walks with: the left one says it with him
    bool bAtOnce = false;           // no blend: he has been put there while nobody looked
    float SeatZ = 45.f;             // the seat, above the floor under him, in his own measure
    float TableZ = 0.f;             // the table before him; 0: none
    float Behind = 46.f;            // the wall he leans on, so far behind the middle of him
    float Seed = 0.f;               // 0 to 1, so that no two do the same at the same moment
    float Rush = 1.f;               // so many times faster than usual he takes it up
    // Optional player sit. The same clock moves the capsule and bends the
    // legs. Steps are ankle targets in the skeleton's component space.
    float ChairPhase = -1.f;
    FVector3f StepLeft = FVector3f::ZeroVector;
    FVector3f StepRight = FVector3f::ZeroVector;
    float StepTurnLeft = 0.f;       // degrees each sole is turned from the way he faces: a planted foot does not spin with him
    float StepTurnRight = 0.f;
    float ChairHip = 0.f;           // how high his pelvis was when he set off, in the component's space; 0: as in the clip
    float ChairBob = 0.f;           // so far down between two steps
    float ChairLead = 0.f;          // degrees the head and shoulders look ahead of a turn
    float ChairRelax = 0.f;         // 0 upright on the cushion, 1 against the backrest
    // Written back by the layer: where the clip alone has his ankles.
    FVector3f ClipLeft = FVector3f::ZeroVector;
    FVector3f ClipRight = FVector3f::ZeroVector;
    bool bClipFeet = false;
};

// A member of the player of the clips. Take is called on the game thread before the pose is worked out, Evaluate on a worker.
struct FPalmPoseLayer
{
    void Take(FPalmPoseAsk& Ask, float Dt);
    void Evaluate(FPoseContext& Output);

private:
    void EvaluateChair(FPoseContext& Output);
    static constexpr int32 Parts = 18;
    FPalmPoseAsk Now;
    float Weight = 0.f, Arms = 1.f, Holder = 1.f, Age = 0.f, Lean = 0.f, Nod = 0.f, Tells = 0.f;       // Holder: how much of the right arm is ours, which holds on to an umbrella, a cup or a tray while the left one is the clip's. Tells: he talks with his hands on a chair, or with the one that carries no bag
    int32 Bones[Parts] = {}, Fingers[4][3] = {};
    EPalmPose Before = EPalmPose::None;     // the fright he comes from, and how far he is on the way to the next
    float Change = 1.f;
    PalmPose::FHandShape RightHand, LeftHand;
    uint16 Serial = 0;
    bool bLooked = false, bWhole = false, bFingers = false, bPalms = false;
    // The lounge chair. The clip's hip floats while the ground layer is off:
    // the first picture measures by how much.
    FVector3f ClipFeet[2] = {FVector3f::ZeroVector, FVector3f::ZeroVector};
    float ChairDrop = 0.f;
    bool bChairFirst = false, bClipFeet = false;
};
