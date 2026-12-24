#pragma once

#include "CoreMinimal.h"

struct FPoseContext;

// Poses the game has no clips for: to sit, to drink a coffee, to read the paper, to take a picture, to play the guitar. They are worked out from where the hands,
// the feet and the hip belong, and laid over whatever clip runs, so that somebody who walks can carry a cup and somebody who sits can still wave.
// UPalmLife says who does what; palm.Life.Pose 0 leaves everybody to the clips alone.
enum class EPalmPose : uint8 { None, Sit, SitTable, SitRead, Coffee, Read, Photo, Crossed, Hips, Clap, Guitar, Sway, Tray, Umbrella, Cower, Push, Count };

namespace PalmPose
{
    inline bool Sits(EPalmPose Kind) { return Kind == EPalmPose::Sit || Kind == EPalmPose::SitTable || Kind == EPalmPose::SitRead; }
    const TCHAR* Name(EPalmPose Kind);
}

// What is wanted. A member of the anim instance, written on the game thread.
struct FPalmPoseAsk
{
    EPalmPose Kind = EPalmPose::None;
    bool bGesture = false;          // he talks or waves: the arms are the clip's
    bool bAtOnce = false;           // no blend: he has been put there while nobody looked
    float SeatZ = 45.f;             // the seat, above the floor under him, in his own measure
    float TableZ = 0.f;             // the table before him; 0: none
    float Seed = 0.f;               // 0 to 1, so that no two do the same at the same moment
};

// A member of the player of the clips. Take is called on the game thread before the pose is worked out, Evaluate on a worker.
struct FPalmPoseLayer
{
    void Take(FPalmPoseAsk& Ask, float Dt);
    void Evaluate(FPoseContext& Output);

private:
    static constexpr int32 Parts = 18;
    FPalmPoseAsk Now;
    float Weight = 0.f, Arms = 1.f, Age = 0.f, Lean = 0.f, Nod = 0.f;
    int32 Bones[Parts] = {};
    uint16 Serial = 0;
    bool bLooked = false, bWhole = false;
};
