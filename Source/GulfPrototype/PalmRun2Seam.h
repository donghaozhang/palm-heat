#pragma once

#include "CoreMinimal.h"

class UAnimSequenceBase;
struct FAnimInstanceProxy;
struct FPoseContext;

// palm.Motion.Keeps: his bones were counted anew (another level of detail of the same mesh) while he is drawn, last in the frame SeenAt: what a layer remembers goes on.
bool PalmPoseKeeps(uint64 SeenAt);

struct FPalmRun2Seam
{

    static bool GaitOn(const UAnimSequenceBase* Sequence);

    static float EntryPhase(FAnimInstanceProxy* Proxy, const UAnimSequenceBase* Before, float BeforeTime, const UAnimSequenceBase& Next,
        const FVector (&Ankles)[2], const FVector (&Velocity)[2], float Rate, float Phase, bool bSearched);
};

struct FPalmRun2SeamEase
{

    void Evaluate(FPoseContext& Output, const UAnimSequenceBase* Sequence, float DeltaSeconds, bool bLead);

private:
    enum { Tracked = 9 };
    int32 Bone[Tracked] = {};
    FQuat Last[Tracked];
    FQuat Offset[Tracked];
    FQuat LastTrunk = FQuat::Identity;
    const UAnimSequenceBase* LastSequence = nullptr;
    float Age = 0.f, Duration = 0.f;
    uint16 Serial = 0;
    const UObject* Asset = nullptr;
    uint64 SeenAt = 0;
    bool bResolved = false, bUsable = false, bHave = false, bLastOurs = false, bLastSet = false, bActive = false;
};
