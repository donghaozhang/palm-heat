#include "PalmCrouchPose.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GulfCharacter.h"
#include "HAL/IConsoleManager.h"
#include "PalmWeaponCarry.h"
#include "TwoBoneIK.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmCrouchPose(TEXT("palm.CrouchPose"), 1,
    TEXT("1: whoever crouches goes down on one knee over a shoe that stands flat, hands in front of him, creeps on the walk's own steps, and can hold a gun up and load it down there. ")
    TEXT("0: the clips for crouching, bent over with the arms hanging out, and a gun that points at the ground, as before."));

// Centimetres and degrees for a leg of 85.5 cm. Still: he stays where he is. Creeps: he walks down there. Raised: with a gun up.
constexpr float CrouchLeg = 85.5f;
constexpr float CrouchDropStill = 44.f, CrouchDropCreeps = 25.f, CrouchDropRaised = 40.f;
constexpr float CrouchLeanStill = 25.f, CrouchLeanCreeps = 27.f, CrouchLeanHolds = 15.f;
constexpr float CrouchHeel = 50.f;

FQuat CrouchForward(float Degrees) { return FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Degrees)); }      // in the space of the mesh he looks along +Y
}

bool FPalmCrouchPose::On() { return CVarPalmCrouchPose.GetValueOnGameThread() != 0; }

void FPalmCrouchPose::TakeInputs(const ACharacter* Owner, float Dt)
{
    const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    const bool bNow = Move && Owner->bIsCrouched && Move->IsMovingOnGround() && On();
    if (!bNow && Low <= 0.f) { bDown = false; Step = 0.f; return; }
    const bool bTurned = bNow != bDown;
    bDown = bNow;
    Step += Dt;
    if (!Move) return;
    const double Speed = Owner->GetVelocity().Size2D();
    bWalks = Speed > (bWalks ? 14. : 26.);
    const AGulfCharacter* Hero = Cast<AGulfCharacter>(Owner);
    bHolds = Hero && (Hero->GetEquippedSlot() > 0 || Hero->IsGrenadeInHand());
    bRaised = bHolds && !FPalmWeaponCarry::IsLow(*Hero);
    if (bTurned && Owner->IsPlayerControlled())
        UE_LOG(LogTemp, Display, TEXT("PALM_CROUCH down=%d speed=%.0f holds=%d raised=%d"), bNow ? 1 : 0, Speed, bHolds ? 1 : 0, bRaised ? 1 : 0);
}

void FPalmCrouchPose::FindBones(const FBoneContainer& Bones)
{
    static const FName Names[BoneNum] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"), TEXT("head"),
        TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r"),
        TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("index_01_l"), TEXT("middle_01_l"), TEXT("pinky_01_l"),
        TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("index_01_r"), TEXT("middle_01_r"), TEXT("pinky_01_r")};
    Serial = Bones.GetSerialNumber();
    bBones = true;
    for (int32 I = 0; I < BoneNum; ++I)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Names[I]);
        Bone[I] = Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
        bBones &= Bone[I] != INDEX_NONE;
    }
    if (!bBones) return;
    for (int32 I = 0; I < 2; ++I)
    {
        const FCompactPoseBoneIndex Thigh(Bone[I ? ThighR : ThighL]);
        FQuat Turn = Bones.GetRefPoseTransform(Thigh).GetRotation();
        for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Thigh); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) Turn = Bones.GetRefPoseTransform(Up).GetRotation() * Turn;
        KneeFront[I] = Turn.UnrotateVector(FVector::YAxisVector);
    }
}

void FPalmCrouchPose::Evaluate(FPoseContext& Output)
{
    const float Dt = FMath::Min(Step, .1f);
    Step = 0.f;
    if (!bDown && Low <= 0.f) return;
    if (Dt > UE_SMALL_NUMBER)
    {
        if (Low <= 0.f) { Still = bWalks ? 0.f : 1.f; Empty = bHolds ? 0.f : 1.f; Level = bRaised ? 1.f : 0.f; StillRate = EmptyRate = LevelRate = 0.f; }
        FMath::CriticallyDampedSmoothing(Low, LowRate, bDown ? 1.f : 0.f, 0.f, Dt, bDown ? .105f : .095f);
        FMath::CriticallyDampedSmoothing(Still, StillRate, bWalks ? 0.f : 1.f, 0.f, Dt, .10f);
        FMath::CriticallyDampedSmoothing(Empty, EmptyRate, bHolds ? 0.f : 1.f, 0.f, Dt, .08f);
        FMath::CriticallyDampedSmoothing(Level, LevelRate, bRaised ? 1.f : 0.f, 0.f, Dt, .07f);
        if (!bDown && Low < .002f) { Low = LowRate = 0.f; return; }
    }
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;

    FCSPose<FCompactPose> Was;
    Was.InitPose(Output.Pose);
    const auto Old = [&Was, this](int32 B) { return Was.GetComponentSpaceTransform(FCompactPoseBoneIndex(Bone[B])); };
    FTransform Now[BoneNum];
    // Hangs a bone on what its parent has become, turns it about the axes of the mesh, and writes it down.
    const auto Hang = [&](int32 B, const FTransform& On, const FQuat& Turn)
    {
        Now[B] = Output.Pose[FCompactPoseBoneIndex(Bone[B])] * On;
        Now[B].SetRotation((Turn * Now[B].GetRotation()).GetNormalized());
        Output.Pose[FCompactPoseBoneIndex(Bone[B])] = Now[B].GetRelativeTransform(On);
    };
    const auto Limb = [&](int32 Upper, int32 Lower, int32 End, const FVector& To, const FVector& Pole)
    {
        AnimationCore::SolveTwoBoneIK(Now[Upper], Now[Lower], Now[End], Now[Upper].GetLocation() + Pole * 1000., To, false, 1., 1.);
    };

    const double Leg = FVector::Dist(Old(ThighL).GetLocation(), Old(CalfL).GetLocation()) + FVector::Dist(Old(CalfL).GetLocation(), Old(FootL).GetLocation()), K = Leg / CrouchLeg;
    const double Stays = double(Low * Still), Walks = double(Low * (1.f - Still)), Holds = double(1.f - Empty), Up = double(Level);

    // The hip: down, back over the rear shoe, tipped forward, the right side behind.
    const FTransform HipWas = Old(Hip);
    const FCompactPoseBoneIndex RootBone = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone[Hip]));
    const FTransform Root = RootBone.IsValid() ? Was.GetComponentSpaceTransform(RootBone) : FTransform::Identity;
    double Drop = (Stays * FMath::Lerp(double(CrouchDropStill), double(CrouchDropRaised), Up) + Walks * double(CrouchDropCreeps)) * K;
    Drop = FMath::Min(Drop, FMath::Max(0., HipWas.GetLocation().Z - 46. * K));
    const double Lean = Stays * FMath::Lerp(double(CrouchLeanStill), double(CrouchLeanHolds), Holds) + Walks * FMath::Lerp(double(CrouchLeanCreeps), double(CrouchLeanHolds), Holds);
    const double Tip = Lean * .42 + Low * Up * 3., Bend = Lean * (1. - Up) - Tip;        // of the hip, and what the spine adds: with a gun up it takes all of it back
    const FQuat Side(FVector::ZAxisVector, FMath::DegreesToRadians(11. * Stays));
    Now[Hip] = HipWas;
    Now[Hip].SetTranslation(HipWas.GetLocation() + FVector(0., -(Stays * 9. + Walks * 5.) * K, -Drop));
    Now[Hip].SetRotation((Side * CrouchForward(Tip) * HipWas.GetRotation()).GetNormalized());
    Output.Pose[FCompactPoseBoneIndex(Bone[Hip])] = Now[Hip].GetRelativeTransform(Root);
    const FQuat Curl = FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-11. * Stays / 3.)) * CrouchForward(Bend / 3.);
    Hang(Spine1, Now[Hip], Curl);
    Hang(Spine2, Now[Spine1], Curl);
    Hang(Spine3, Now[Spine2], Curl);
    Hang(Spine4, Now[Spine3], FQuat::Identity);
    Hang(Spine5, Now[Spine4], FQuat::Identity);
    const double Nod = Lean * (1. - Up);        // the eyes stay on the street
    Hang(Neck1, Now[Spine5], CrouchForward(-Nod * .35));
    Hang(Neck2, Now[Neck1], CrouchForward(-Nod * .25));
    Hang(Head, Now[Neck2], CrouchForward(-Nod * .28));

    // The legs. Creeping, every shoe goes where the walk puts it. Still, the left one stands flat in front and the right one is behind, on its ball.
    for (int32 I = 0; I < 2; ++I)
    {
        const int32 Thigh = I ? ThighR : ThighL, Calf = I ? CalfR : CalfL, Foot = I ? FootR : FootL, Ball = I ? BallR : BallL;
        const FTransform FootWas = Old(Foot), BallWas = Old(Ball);
        const FVector Toes = BallWas.GetLocation();
        FVector Ahead = Toes - FootWas.GetLocation();
        Ahead.Z = 0.;
        Ahead = Ahead.GetSafeNormal();
        if (Ahead.IsNearlyZero()) Ahead = FVector::YAxisVector;
        const FVector Stance = (I ? FVector(-13., -21., 0.) : FVector(14., 23., 0.)) * K + FVector(0., 0., Toes.Z);
        FVector At = FMath::Lerp(Toes, Stance, Stays);
        At.Z += 4. * FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(Stays, 0., 1.)) * (I ? 1.5 : 1.);        // it is lifted over there, not dragged
        const FQuat Yaw(FVector::ZAxisVector, FMath::DegreesToRadians((I ? -10. : 4.) * Stays));
        const FQuat Roll = I ? FQuat(FVector(Ahead.Y, -Ahead.X, 0.), -FMath::DegreesToRadians(double(CrouchHeel) * Stays)) : FQuat::Identity;
        const FQuat Turn = Yaw * Roll;
        Hang(Thigh, Now[Hip], FQuat::Identity);
        Hang(Calf, Now[Thigh], FQuat::Identity);
        Hang(Foot, Now[Calf], FQuat::Identity);
        const FVector Knee = Old(Thigh).GetRotation().RotateVector(KneeFront[I]), Rest = I ? FVector(-.22, 1., -.1) : FVector(.20, 1., .25);
        Limb(Thigh, Calf, Foot, At + Turn.RotateVector(FootWas.GetLocation() - Toes), FMath::Lerp(Knee, Rest.GetSafeNormal(), Stays).GetSafeNormal());
        Now[Foot].SetRotation((Turn * FootWas.GetRotation()).GetNormalized());
        Output.Pose[FCompactPoseBoneIndex(Bone[Thigh])] = Now[Thigh].GetRelativeTransform(Now[Hip]);
        Output.Pose[FCompactPoseBoneIndex(Bone[Calf])] = Now[Calf].GetRelativeTransform(Now[Thigh]);
        Output.Pose[FCompactPoseBoneIndex(Bone[Foot])] = Now[Foot].GetRelativeTransform(Now[Calf]);
        Now[Ball] = Output.Pose[FCompactPoseBoneIndex(Bone[Ball])] * Now[Foot];
        Now[Ball].SetRotation((Yaw * BallWas.GetRotation()).GetNormalized());        // the toes stay flat under the heel that came up
        Output.Pose[FCompactPoseBoneIndex(Bone[Ball])] = Now[Ball].GetRelativeTransform(Now[Foot]);
    }

    // Empty hands: the left one on the front knee, the right one ready in front of the belt. Creeping, both swing a little there.
    const double Free = double(Low * Empty);
    if (Free < .001) return;
    for (int32 I = 0; I < 2; ++I)
    {
        const int32 Clav = I ? ClavR : ClavL, Upper = I ? UpperR : UpperL, Lower = I ? LowerR : LowerL, Hand = I ? HandR : HandL, Index = I ? IndexR : IndexL, Middle = I ? MiddleR : MiddleL, Pinky = I ? PinkyR : PinkyL;
        const double Out = I ? -1. : 1.;
        const FVector ShoulderWas = Old(Upper).GetLocation(), HandWas = Old(Hand).GetLocation();
        Hang(Clav, Now[Spine5], FQuat::Identity);
        Hang(Upper, Now[Clav], FQuat::Identity);
        Hang(Lower, Now[Upper], FQuat::Identity);
        Hang(Hand, Now[Lower], FQuat::Identity);
        for (const int32 B : {Index, Middle, Pinky}) Now[B] = Output.Pose[FCompactPoseBoneIndex(Bone[B])] * Now[Hand];
        const FTransform UpperBy = Now[Upper], LowerBy = Now[Lower], HandBy = Now[Hand];
        const FVector Shoulder = UpperBy.GetLocation();
        const double Swing = FMath::Clamp(HandWas.Y - ShoulderWas.Y, -26., 26.);
        const FVector Creeps = Shoulder + FVector(Out * -2., 15. + .62 * Swing, -42. + .20 * FMath::Abs(Swing)) * K;
        const FVector Rests = I ? FVector(-15. * K, Shoulder.Y + 13. * K, Now[Hip].GetLocation().Z + 13. * K)
                                : FMath::Lerp(Now[ThighL].GetLocation(), Now[CalfL].GetLocation(), .80) + FVector(1., 0., 9.) * K;
        const FVector To = FMath::Lerp(HandBy.GetLocation(), FMath::Lerp(Creeps, Rests, double(Still)), Free);
        const FVector Pole = FMath::Lerp((LowerBy.GetLocation() - (Shoulder + HandBy.GetLocation()) * .5).GetSafeNormal(), FVector(Out * .55, -.75, -.35), Free).GetSafeNormal();
        Limb(Upper, Lower, Hand, To, Pole);
        // The wrist goes with the forearm. The hand on the knee lies on it.
        const FQuat Arm = FQuat::FindBetweenNormals((HandBy.GetLocation() - LowerBy.GetLocation()).GetSafeNormal(), (Now[Hand].GetLocation() - Now[Lower].GetLocation()).GetSafeNormal());
        FQuat Turn = Arm;
        {
            const FVector Fingers = Arm.RotateVector((Now[Middle].GetLocation() - HandBy.GetLocation()).GetSafeNormal());
            FVector Palm = Arm.RotateVector(FVector::CrossProduct(Now[Index].GetLocation() - Now[Pinky].GetLocation(), Now[Middle].GetLocation() - HandBy.GetLocation())).GetSafeNormal() * -Out;
            const FVector FingersTo = I ? FVector(.35, .85, -.30).GetSafeNormal() : FVector(-.10, .86, -.50).GetSafeNormal();
            const FQuat First = FQuat::FindBetweenNormals(Fingers, FingersTo);
            Palm = First.RotateVector(Palm);
            FVector PalmTo = I ? FVector(.80, -.10, -.60) : FVector(-.12, -.45, -.88);
            PalmTo = (PalmTo - FingersTo * FVector::DotProduct(PalmTo, FingersTo)).GetSafeNormal();
            Palm = (Palm - FingersTo * FVector::DotProduct(Palm, FingersTo)).GetSafeNormal();
            const double Angle = FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Palm, PalmTo), FingersTo), FVector::DotProduct(Palm, PalmTo));
            const FQuat Flat = FQuat(FingersTo, Angle) * First * Arm;
            Turn = FQuat::Slerp(Arm, Flat, Free * double(Still) * (I ? .7 : 1.)).GetNormalized();
        }
        Now[Hand].SetRotation((Turn * HandBy.GetRotation()).GetNormalized());
        Output.Pose[FCompactPoseBoneIndex(Bone[Upper])] = Now[Upper].GetRelativeTransform(Now[Clav]);
        Output.Pose[FCompactPoseBoneIndex(Bone[Lower])] = Now[Lower].GetRelativeTransform(Now[Upper]);
        Output.Pose[FCompactPoseBoneIndex(Bone[Hand])] = Now[Hand].GetRelativeTransform(Now[Lower]);
    }
}
