#include "PalmTurnSteps.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TwoBoneIK.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmTurnSteps(TEXT("palm.TurnSteps"), 2,
    TEXT("Whoever stands with a gun up and turns keeps his shoes where they are until hip and spine have given enough, and then takes a step with one after the other. ")
    TEXT("0: both shoes go round under him, as before. 1: the player. 2 (default): and the officers within fourteen metres of the camera."));

constexpr float StepsOff = 34.f, StepsFar = 17.f;              // degrees and centimetres a shoe may be off while he turns
constexpr float StepsOffRest = 14.f, StepsFarRest = 7.5f;      // and once he has stopped: less than that stays in hip and knees
constexpr float StepsOffMost = 58.f, StepsFarMost = 28.f;      // beyond that it is dragged along
constexpr float StepsHip = .45f;                               // the share of it by which the hip stays behind; the spine takes that back up to the chest

float StepsEase(float Dt, float Seconds) { return 1.f - FMath::Exp(-Dt / Seconds); }
FQuat StepsRound(double Degrees) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees)); }
}

void FPalmTurnSteps::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bAims, float Dt)
{
    if (!bAims && !bOn && Blend <= 0.f) { bSeen = false; Step = 0.f; return; }        // everybody in the street
    const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    const int32 Mode = CVarPalmTurnSteps.GetValueOnGameThread();
    bool bWant = bAims && Mode > 0 && Mesh && Move && Move->IsMovingOnGround() && Owner->GetVelocity().SizeSquared2D() < FMath::Square(bOn ? 40. : 25.);
    bPlayer = Owner && Owner->IsPlayerControlled();
    if (bWant && !bPlayer)
    {
        if ((LookIn -= Dt) <= 0.f)
        {
            const UWorld* Scene = Owner->GetWorld();
            const APlayerController* Viewer = Scene ? Scene->GetFirstPlayerController() : nullptr;
            bNear = Viewer && Viewer->PlayerCameraManager && FVector::DistSquared(Viewer->PlayerCameraManager->GetCameraLocation(), Owner->GetActorLocation()) < FMath::Square(1400.);
            LookIn = .3f;
        }
        bWant = Mode > 1 && bNear;
    }
    if (!Mesh || (!bWant && !bOn && Blend <= 0.f)) { bOn = bSeen = false; Step = 0.f; return; }

    const FTransform Was = World;
    World = Mesh->GetComponentTransform();
    const FVector Went = World.GetLocation() - Was.GetLocation();
    if (bSeen && Went.SizeSquared2D() > FMath::Square(150.))        // put somewhere else
    {
        bOn = bSeen = false;
        Blend = Step = 0.f;
        return;
    }
    if (bSeen && Went.SizeSquared2D() > FMath::Square(60. * Dt))        // not on his own feet: what he stands on takes his shoes along
        for (FShoe& S : Shoes) { S.At += Went; S.From += Went; }
    Step += Dt;
    if (!bSeen) Rate = 0.f;
    else if (Dt > UE_SMALL_NUMBER)
    {
        const float Turned = float(FMath::FindDeltaAngleDegrees(Was.Rotator().Yaw, World.Rotator().Yaw));
        Rate += (Turned / Dt - Rate) * StepsEase(Dt, .05f);
        Sums.Turned += FMath::Abs(Turned);
    }
    const bool bCrouches = Owner && Owner->bIsCrouched;
    if (!bOn || !bWant) Loose = 0.f;
    else if (bCrouches != bLow) Loose = .35f;        // on his way down or up the pose itself puts the shoes elsewhere
    bLow = bCrouches;
    if (bOn && !bWant)
    {
        if (bPlayer && Sums.Turned > 20.f)
            UE_LOG(LogTemp, Display, TEXT("PALM_TURNSTEPS s=%.1f turned=%.0f steps=%d off_most=%.0f give_most=%.1f"), Sums.Seconds, Sums.Turned, Sums.Steps, Sums.Off, Sums.Give);
        Sums = FSums();
    }
    bSeen = true;
    bOn = bWant;
}

void FPalmTurnSteps::FindBones(const FBoneContainer& Bones)
{
    Serial = Bones.GetSerialNumber();
    static const FName HipName(TEXT("pelvis")), SpineNames[] = {TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05")};
    static const FName LegNames[4][2] = {{TEXT("thigh_l"), TEXT("thigh_r")}, {TEXT("calf_l"), TEXT("calf_r")}, {TEXT("foot_l"), TEXT("foot_r")}, {TEXT("ball_l"), TEXT("ball_r")}};
    bBones = true;
    const auto Find = [&Bones, this](FName Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        const int32 Found = Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
        bBones &= Found != INDEX_NONE;
        return Found;
    };
    Pelvis = Find(HipName);
    for (int32 I = 0; I < 5; ++I) Spine[I] = Find(SpineNames[I]);
    for (int32 I = 0; I < 2; ++I)
    {
        Thigh[I] = Find(LegNames[0][I]);
        Calf[I] = Find(LegNames[1][I]);
        Foot[I] = Find(LegNames[2][I]);
        Ball[I] = Find(LegNames[3][I]);
    }
    if (!bBones) return;
    const auto Rest = [&Bones](int32 Bone)
    {
        FTransform T = Bones.GetRefPoseTransform(FCompactPoseBoneIndex(Bone));
        for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone)); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) T *= Bones.GetRefPoseTransform(Up);
        return T;
    };
    for (int32 I = 0; I < 2; ++I)
    {
        const FTransform InFoot = Rest(Foot[I]);
        ToeIn[I] = InFoot.GetRotation().UnrotateVector((Rest(Ball[I]).GetLocation() - InFoot.GetLocation()).GetSafeNormal2D());
        ThighFront[I] = Rest(Thigh[I]).GetRotation().UnrotateVector(FVector::YAxisVector);
    }
}

void FPalmTurnSteps::Evaluate(FPoseContext& Output)
{
    const float Dt = Step;
    Step = 0.f;
    Moved[0] = Moved[1] = FVector::ZeroVector;
    if (!bOn && Blend <= 0.f) { bActive = false; return; }
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;

    FCSPose<FCompactPose> Space;
    Space.InitPose(Output.Pose);
    FTransform Upper[2], Knee[2], Ankle[2], Toes[2];
    FVector Tread[2], Nose[2];        // the ball of the shoe and the way its toes point, as the clip has them
    const FQuat Faces = World.GetRotation();
    for (int32 I = 0; I < 2; ++I)
    {
        Upper[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Thigh[I]));
        Knee[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Calf[I]));
        Ankle[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I]));
        Toes[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Ball[I]));
        Tread[I] = Toes[I].GetLocation();
        Nose[I] = Ankle[I].GetRotation().RotateVector(ToeIn[I]).GetSafeNormal2D();
        const FVector Way = Faces.RotateVector(Nose[I]);
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X));
        Shoes[I].Clip = bOn && !bActive ? Yaw : Shoes[I].Clip + FMath::FindDeltaAngleDegrees(Shoes[I].Clip, Yaw);
    }

    if (bOn && !bActive)        // what is left of the last time goes on from where it is
    {
        for (FShoe& S : Shoes) { S.Aside *= double(Blend); S.Turn *= Blend; S.Lift = S.Heel = 0.f; S.bHeld = false; }
        Hip *= Blend;
        Give *= Blend;
        Sway *= double(Blend);
        Blend = 1.f;
        HipRate = Since = 0.f;
        Quiet = .08f;
        Goes = Last = INDEX_NONE;
    }
    bActive = bOn;

    if (bOn && Dt > UE_SMALL_NUMBER)
    {
        Quiet = FMath::Abs(Rate) < 25.f ? Quiet + Dt : 0.f;
        if ((Since += Dt) > .7f) Last = INDEX_NONE;
        if (Loose > 0.f) { Loose -= Dt; Goes = INDEX_NONE; }
        for (int32 I = 0; I < 2; ++I)
        {
            FShoe& S = Shoes[I];
            if (Loose > 0.f) S.bHeld = false;
            if (S.bHeld) continue;
            const float Fades = FMath::Exp(-Dt / .05f);
            S.Aside *= double(Fades);
            S.Turn *= Fades;
            S.Lift *= Fades;
            S.Heel *= Fades;
            if (Loose > 0.f || Tread[I].Z > 3.) continue;        // in the air it goes on as the clip has it
            S.At = World.TransformPosition(Tread[I] + S.Aside);
            S.Yaw = S.Clip + S.Turn;
            S.bHeld = true;
        }

        const FVector Centre = World.GetLocation();
        if (Goes == INDEX_NONE && Shoes[0].bHeld && Shoes[1].bHeld)
        {
            const float Early = FMath::Clamp(1.f - .0022f * FMath::Abs(Rate), .5f, 1.f);        // the faster he turns, the sooner: the other shoe waits for this one
            float Best = 0.f;
            for (int32 I = 0; I < 2; ++I)
            {
                const FShoe& S = Shoes[I];
                const float Off = float(FMath::Abs(S.Clip - S.Yaw)), Far = float(FVector::Dist2D(S.At, World.TransformPosition(Tread[I])));
                float Need = FMath::Max(Off / StepsOff, Far / StepsFar) / Early;
                if (Quiet > .3f) Need = FMath::Max3(Need, Off / StepsOffRest, Far / StepsFarRest);
                if (Need < 1.f) continue;
                // The leg that has to reach further goes first, and then the other one.
                Need = FMath::Min(Need, 3.f) + .03f * float(FVector::Dist2D(World.TransformPosition(Upper[I].GetLocation()), S.At)) - (I == Last ? 1.f : 0.f);
                if (Need <= Best) continue;
                Best = Need;
                Goes = I;
                Long = FMath::Clamp(.30f - .0007f * FMath::Abs(Rate), bLow ? .22f : .15f, .28f);
                High = FMath::Clamp(2.2f + .13f * Far + .05f * Off, 2.5f, bLow ? 4.f : 6.f);
            }
            if (Goes != INDEX_NONE)
            {
                U = Since = 0.f;
                Shoes[Goes].From = Shoes[Goes].At;
                Shoes[Goes].FromYaw = Shoes[Goes].Yaw;
                ++Sums.Steps;
            }
        }
        if (Goes != INDEX_NONE)
        {
            FShoe& S = Shoes[Goes];
            U = FMath::Min(1.f, U + Dt / Long);
            // To where the clip will have it when it comes down, and while he turns a little ahead of that: then the next step is not due at once.
            const double Ahead = FMath::Clamp(Rate * (1.f - U) * Long, -60.f, 60.f) + FMath::Clamp(Rate * .2f, -22.f, 22.f);
            const FVector To = Centre + StepsRound(Ahead).RotateVector(World.TransformPosition(Tread[Goes]) - Centre);
            const double E = FMath::SmoothStep(.18f, .86f, U);        // up first, and then over
            // Round him and not straight across: right under the hip the leg would have to fold up, and the knee would fly round.
            const FVector Out = S.From - Centre, In = To - Centre;
            const double Arc = FMath::FindDeltaAngleDegrees(FMath::RadiansToDegrees(FMath::Atan2(Out.Y, Out.X)), FMath::RadiansToDegrees(FMath::Atan2(In.Y, In.X)));
            S.At = FMath::Min(Out.SizeSquared2D(), In.SizeSquared2D()) < 36. ? FMath::Lerp(S.From, To, E)
                : Centre + StepsRound(Arc * E).RotateVector(Out.GetSafeNormal2D()) * FMath::Lerp(Out.Size2D(), In.Size2D(), E);
            S.Yaw = FMath::Lerp(S.FromYaw, S.Clip + Ahead, E);
            S.Lift = High * FMath::Sin(PI * U);
            S.Heel = U < .6f ? 16.f * FMath::Square(FMath::Sin(PI * U / .6f)) : -6.f * FMath::Square(FMath::Sin(PI * (U - .6f) / .4f));        // the toes leave last, the heel comes down first
            Since = 0.f;
            if (U >= 1.f)
            {
                S.Lift = S.Heel = 0.f;
                Last = Goes;
                Goes = INDEX_NONE;
            }
        }
        for (int32 I = 0; I < 2; ++I)
        {
            FShoe& S = Shoes[I];
            if (!S.bHeld) continue;
            const FVector Clip = World.TransformPosition(Tread[I]);
            if (I != Goes)
            {
                S.Yaw = S.Clip + FMath::Clamp(S.Yaw - S.Clip, -double(StepsOffMost), double(StepsOffMost));
                S.At = Clip + (S.At - Clip).GetClampedToMaxSize2D(StepsFarMost);
            }
            S.Turn = float(S.Yaw - S.Clip);
            S.Aside = World.InverseTransformVector(S.At - Clip);
            S.Aside.Z = 0.;
            Sums.Off = FMath::Max(Sums.Off, FMath::Abs(S.Turn));
        }
        FMath::CriticallyDampedSmoothing(Hip, HipRate, FMath::Clamp(StepsHip * .5f * (Shoes[0].Turn + Shoes[1].Turn), -26.f, 26.f), 0.f, FMath::Min(Dt, .1f), .06f);
        // The weight goes over to the shoe that stands.
        const FVector Lean = Goes == INDEX_NONE ? FVector::ZeroVector : (Tread[1 - Goes] + Shoes[1 - Goes].Aside).GetSafeNormal2D() * 1.8;
        Sway += (Lean - Sway) * double(StepsEase(Dt, .07f));
        Sums.Seconds += Dt;
    }
    else if (!bOn) Blend = FMath::Max(0.f, Blend - Dt / .16f);

    const float W = FMath::SmoothStep(0.f, 1.f, Blend);
    const FCompactPoseBoneIndex HipBone(Pelvis);
    const FTransform HipWas = Space.GetComponentSpaceTransform(HipBone);
    const FVector Pivot = HipWas.GetLocation();
    const FQuat Twist = StepsRound(double(Hip * W));
    FVector Goal[2];
    FQuat Turn[2];
    double Most[2], Short = 0.;
    for (int32 I = 0; I < 2; ++I)
    {
        const FShoe& S = Shoes[I];
        const FQuat Round = StepsRound(double(S.Turn * W));
        Turn[I] = Round * FQuat(FVector(Nose[I].Y, -Nose[I].X, 0.), -FMath::DegreesToRadians(double(S.Heel * W)));
        Goal[I] = Tread[I] + S.Aside * double(W) + FVector(0., 0., double(S.Lift * W)) + Turn[I].RotateVector(Ankle[I].GetLocation() - Tread[I]);
        const FVector Joint = Pivot + Twist.RotateVector(Upper[I].GetLocation() - Pivot);
        const double Whole = FVector::Dist(Upper[I].GetLocation(), Knee[I].GetLocation()) + FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        Most[I] = FMath::Max(FVector::Dist(Upper[I].GetLocation(), Ankle[I].GetLocation()), .985 * Whole);
        Short = FMath::Max(Short, Joint.Z - Goal[I].Z - FMath::Sqrt(FMath::Max(0., Most[I] * Most[I] - FVector::DistSquared2D(Joint, Goal[I]))));
    }
    if (Dt > UE_SMALL_NUMBER)
    {
        const float Wants = float(FMath::Min(Short, 8.)) + (bOn && Goes != INDEX_NONE ? .8f * FMath::Sin(PI * U) : 0.f);
        Give += (Wants - Give) * StepsEase(Dt, Wants > Give ? .03f : .10f);
        Sums.Give = FMath::Max(Sums.Give, Give);
    }

    // The hip stays behind with the shoes, and every joint of the spine takes a part of that back: from the chest up all is as the clip has it.
    const FVector Shift = (Sway - FVector(0., 0., double(Give))) * double(W);
    const FCompactPoseBoneIndex Root = Bones.GetParentBoneIndex(HipBone);
    FTransform HipNow = HipWas;
    HipNow.SetRotation((Twist * HipWas.GetRotation()).GetNormalized());
    HipNow.AddToTranslation(Shift);
    Output.Pose[HipBone] = HipNow.GetRelativeTransform(Root.IsValid() ? Space.GetComponentSpaceTransform(Root) : FTransform::Identity);
    FTransform On = HipNow;
    for (int32 I = 0; I < 5; ++I)
    {
        FTransform Now = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Spine[I]));
        Now.SetRotation((StepsRound(double(Hip * W) * (1. - (I + 1) / 5.)) * Now.GetRotation()).GetNormalized());
        Now.AddToTranslation(Shift);
        Output.Pose[FCompactPoseBoneIndex(Spine[I])] = Now.GetRelativeTransform(On);
        On = Now;
    }

    for (int32 I = 0; I < 2; ++I)
    {
        const FVector AnkleWas = Ankle[I].GetLocation(), Limb = (AnkleWas - Upper[I].GetLocation()).GetSafeNormal();
        // The knee points between the hip and the toes. Nearly straight, it has no side of its own, and goes where the thigh faces.
        FVector Bend = Knee[I].GetLocation() - (Upper[I].GetLocation() + AnkleWas) * .5, Front = Upper[I].GetRotation().RotateVector(ThighFront[I]);
        Bend -= Limb * FVector::DotProduct(Bend, Limb);
        Front = (Front - Limb * FVector::DotProduct(Front, Limb)).GetSafeNormal();
        const double Trust = FVector::DotProduct(Bend, Front) < 0. ? 0. : FMath::SmoothStep(1.5, 5., Bend.Size());
        FVector Side = StepsRound(double((Hip + Shoes[I].Turn) * .5f * W)).RotateVector((Bend.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal());
        if (Side.IsNearlyZero()) Side = FVector::YAxisVector;
        for (FTransform* Bone : {&Upper[I], &Knee[I], &Ankle[I]})
        {
            Bone->SetTranslation(Pivot + Shift + Twist.RotateVector(Bone->GetLocation() - Pivot));
            Bone->SetRotation((Twist * Bone->GetRotation()).GetNormalized());
        }
        const FQuat Sole = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I])).GetRotation();
        const FVector Joint = Upper[I].GetLocation(), Way = (Goal[I] - Joint).GetClampedToMaxSize(Most[I]);
        AnimationCore::SolveTwoBoneIK(Upper[I], Knee[I], Ankle[I], Joint + Side * 1000., Joint + Way, false, 1., 1.);
        Ankle[I].SetRotation((Turn[I] * Sole).GetNormalized());
        Output.Pose[FCompactPoseBoneIndex(Thigh[I])] = Upper[I].GetRelativeTransform(HipNow);
        Output.Pose[FCompactPoseBoneIndex(Calf[I])] = Knee[I].GetRelativeTransform(Upper[I]);
        Output.Pose[FCompactPoseBoneIndex(Foot[I])] = Ankle[I].GetRelativeTransform(Knee[I]);
        Toes[I].SetRotation((StepsRound(double(Shoes[I].Turn * W)) * Toes[I].GetRotation()).GetNormalized());        // flat, while the heel goes up
        Output.Pose[FCompactPoseBoneIndex(Ball[I])].SetRotation((Ankle[I].GetRotation().Inverse() * Toes[I].GetRotation()).GetNormalized());
        Moved[I] = Ankle[I].GetLocation() - HipNow.GetLocation() - (AnkleWas - Pivot);
    }
}
