#include "PalmDoorSide.h"

#include "HAL/IConsoleManager.h"
#include "ReferenceSkeleton.h"

namespace
{
TAutoConsoleVariable<int32> CVarBoardRight(TEXT("palm.Board.Right"), 1,
    TEXT("1: with palm.Board.New 2 he gets in and out at the right door by the same keys as at the left: hand on the handle, round the leaf, one foot over the sill, the door pulled shut, and then across to the wheel. 0: the plain blend there, as before."));

// Turned over across the car, and across the man.
FQuat OverY(const FQuat& Q) { return FQuat(-Q.X, Q.Y, -Q.Z, Q.W); }
FQuat OverX(const FQuat& Q) { return FQuat(Q.X, -Q.Y, -Q.Z, Q.W); }
}

bool FPalmDoorSide::On() { return CVarBoardRight.GetValueOnGameThread() != 0; }

FTransform FPalmDoorSide::Leaf(const FTransform& Door) { return FTransform(OverY(Door.GetRotation()), Flip(Door.GetLocation()), Door.GetScale3D()); }

FBox FPalmDoorSide::Leaf(const FBox& Box) { return FBox(FVector(Box.Min.X, -Box.Max.Y, Box.Min.Z), FVector(Box.Max.X, -Box.Min.Y, Box.Max.Z)); }

FTransform FPalmDoorSide::Root(const FTransform& Man)
{
    return FTransform((OverY(Man.GetRotation()) * FQuat(0., 0., 1., 0.)).GetNormalized(), Flip(Man.GetLocation()), Man.GetScale3D());
}

bool FPalmDoorSide::FHalves::Make(const FReferenceSkeleton& Ref)
{
    const int32 Bones = Ref.GetNum();
    Other.Reset(Bones);
    Before.Reset(Bones);
    After.Reset(Bones);
    TArray<FQuat> Rest;             // each bone as he stands with his arms out, in the space of the body
    Rest.Reserve(Bones);
    for (int32 Bone = 0; Bone < Bones; ++Bone)
    {
        const int32 Parent = Ref.GetParentIndex(Bone);
        const FQuat Own = Ref.GetRefBonePose()[Bone].GetRotation();
        Rest.Add(Parent == INDEX_NONE ? Own : Rest[Parent] * Own);
        FString Name = Ref.GetBoneName(Bone).ToString();
        const bool bLeft = Name.EndsWith(TEXT("_l")), bRight = Name.EndsWith(TEXT("_r"));
        int32 Mate = Bone;
        if (bLeft || bRight)
        {
            Name.LeftChopInline(2);
            Mate = Ref.FindBoneIndex(FName(*(Name + (bLeft ? TEXT("_r") : TEXT("_l")))));
        }
        Other.Add(Mate);
    }
    int32 Alone = 0;
    for (int32 Bone = 0; Bone < Bones; ++Bone)
    {
        const int32 Parent = Ref.GetParentIndex(Bone);
        int32& Mate = Other[Bone];
        if (Mate != INDEX_NONE && Parent != INDEX_NONE && (Other[Parent] == INDEX_NONE || Other[Parent] != Ref.GetParentIndex(Mate))) Mate = INDEX_NONE;
        Alone += Mate == INDEX_NONE;
        Before.Add(Mate == INDEX_NONE || Parent == INDEX_NONE ? FQuat::Identity : Rest[Parent].Inverse() * OverX(Rest[Other[Parent]]));
        After.Add(Mate == INDEX_NONE ? FQuat::Identity : OverX(Rest[Mate]).Inverse() * Rest[Bone]);
    }
    for (const TCHAR* Name : {TEXT("pelvis"), TEXT("spine_03"), TEXT("head"), TEXT("hand_l"), TEXT("hand_r"), TEXT("foot_l"), TEXT("foot_r")})
        if (const int32 Bone = Ref.FindBoneIndex(Name); Bone == INDEX_NONE || Other[Bone] == INDEX_NONE) return false;
    static int32 Told = 0;
    if (Told != Bones)
    {
        Told = Bones;
        UE_LOG(LogTemp, Display, TEXT("PALM_DOORSIDE bones=%d alone=%d"), Bones, Alone);
    }
    return true;
}

void FPalmDoorSide::FHalves::Turn(const TArray<FTransform>& Pose, TArray<FTransform>& Out) const
{
    if (Pose.Num() != Other.Num()) return;
    TArray<FTransform> Turned;
    Turned.SetNumUninitialized(Pose.Num());
    for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
    {
        if (Other[Bone] == INDEX_NONE)
        {
            Turned[Bone] = Pose[Bone];
            continue;
        }
        const FTransform& From = Pose[Other[Bone]];
        const FVector At = From.GetTranslation();
        Turned[Bone] = FTransform((Before[Bone] * OverX(From.GetRotation()) * After[Bone]).GetNormalized(), Before[Bone].RotateVector(FVector(-At.X, At.Y, At.Z)), From.GetScale3D());
    }
    Out = MoveTemp(Turned);
}
