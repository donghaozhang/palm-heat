#pragma once

#include "CoreMinimal.h"
#include "PalmRun2Game.h"

struct FPoseContext;
struct FBoneContainer;
class USkeletalMeshComponent;
class ACharacter;

struct FPalmRun2B
{

    void TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, int32 GaitCode);

    void Evaluate(FPoseContext& Output, float Dt);
    void Reset();

    void Meet(FPoseContext& Output, float Dt);

    FVector MeetMoved[2] = { FVector::ZeroVector, FVector::ZeroVector };

    double Phase = 0.;
    float Weight = 0.f;

private:
    bool Resolve(const FBoneContainer& Bones);

    int32 Gait = 0;
    bool bPlayer = false;
    float Speed = 0.f;
    FTransform MeshToWorld = FTransform::Identity;
    FPalmRun2GameIn Game;
    int32 MeetSerial = 0;
    float MeetStepT = 0.f, MeetOther = -1.f;        // the second hand as far as it is up now, -1: nothing was met
    FVector MeetFromW[2] = { FVector::ZeroVector, FVector::ZeroVector }, MeetToW[2] = { FVector::ZeroVector, FVector::ZeroVector };

    float Mix = 0.f;
    float StrideSpeed = 0.f;
    double Strides = 0.;
    bool bHadPlace = false;
    FVector Place = FVector::ZeroVector;
    struct FShoe
    {
        bool bPlanted = false;
        bool bSwingKnown = false;
        FVector PlantWorld = FVector::ZeroVector;
        FVector SwingFrom = FVector::ZeroVector;
    };
    FShoe Shoes[2];

    float PlantT = -1.f, PlantW = 0.f;
    double PlantP0 = 0., PlantGone = 0.;
    float HipGives = 0.f, HipGivesRate = 0.f, PlantAim[2] = { 0.f, 0.f };
    int32 PlantSide = -1;
    bool bPlantDone = false, bPlantFar = false, bPlantNew = false, bPlantLetGo = false;

    enum { BoneCount = 25 };
    int32 Bone[BoneCount] = {};
    int32 Finger[2][4][3] = {};
    uint16 Serial = 0;
    const UObject* Asset = nullptr;
    uint64 SeenAt = 0;
    bool bResolved = false, bBones = false;
};

namespace PalmRun2B
{
    bool On();

    float SprintSpeed(float Today);

    bool Early();

    void Tell(USkeletalMeshComponent* Leader, int32 GaitCode);
}
