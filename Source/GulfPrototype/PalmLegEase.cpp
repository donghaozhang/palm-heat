#include "PalmLegEase.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "PalmFootGround.h"
#include "PalmFootPlan.h"
#include "PalmStagger.h"
#include "TwoBoneIK.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmLegEase(TEXT("palm.LegEase"), 1,
    TEXT("1 = no leg of the player snaps straight and no knee bends or turns by a jerk: the hip gives a little where the leg carries him, the shoe trails where it is in the air. 0 = the knees go where the shoes pull them, as before."));
TAutoConsoleVariable<int32> CVarPalmLegEaseLog(TEXT("palm.LegEase.Log"), 1,
    TEXT("1: a line PALM_LEGS for every four seconds the player is on his feet, with the greatest step of a knee from one picture to the next, before and after. Also with palm.LegEase 0."));

constexpr double LegsSoft = .97, LegsLong = .993;        // of the whole length: from here it gets harder to pull a leg straight, and further than this it goes only if the clip does it: 14 degrees
constexpr double LegsBears = 400., LegsSwings = 540.;    // degrees a second a knee may bend or stretch besides what it does in the clip: one that carries him, and one in the air
constexpr double LegsMost = 1150.;                       // and all in all
constexpr double LegsTurns = 330.;                       // degrees a second a knee may turn about its leg besides the clip
constexpr double LegsGive = 6., LegsTrail = 14.;         // cm: the hip, the shoe
constexpr double LegsTrails = 620.;                      // cm/s by which the shoe is taken out of its way
constexpr float LegsHip = .035f;                         // seconds the hip takes to go up or down for the knees
constexpr float LegsLands = .6f;                         // seconds from when he is on the ground again: he goes down into his knees, whichever clip has him

double LegsLength(double Upper, double Lower, double Bend) { return FMath::Sqrt(FMath::Max(1., Upper * Upper + Lower * Lower + 2. * Upper * Lower * FMath::Cos(FMath::DegreesToRadians(Bend)))); }
}

void FPalmLegEase::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bLegs, float Dt)
{
    const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    bMine = Mesh && Move && Owner->IsPlayerControlled();
    if (!bMine) { bOn = bHas = bWatched = false; Blend = 0.f; return; }
    const FVector Was = World.GetLocation();
    World = Mesh->GetComponentTransform();
    if (FVector::DistSquared(Was, World.GetLocation()) > FMath::Square(120. + 1500. * FMath::Min(Dt, .2f))) bHas = false;        // put somewhere else
    Step += Dt;
    bAir = Move->IsFalling();
    Fell = bAir ? LegsLands : FMath::Max(0.f, Fell - Dt);
    bOn = (bAir || ((bLegs || Fell > 0.f) && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor())) && !Owner->bIsCrouched && !PalmStagger::Holds(*Owner);        // who reels or lies there sees to his legs himself
    if (Sums.Seconds >= 4.f)
    {
        UE_CLOG(CVarPalmLegEaseLog.GetValueOnGameThread() > 0, LogTemp, Display, TEXT("PALM_LEGS on=%d s=%.1f speed=%.0f knee_step=%.1f->%.1f knee_turn=%.1f->%.1f snaps=%d->%d hip=%.1f hip_most=%.1f trail=%.1f"),
            CVarPalmLegEase.GetValueOnGameThread(), Sums.Seconds, Owner->GetVelocity().Size2D(), Sums.StepIn, Sums.Step, Sums.TurnIn, Sums.Turn, Sums.SnapsIn, Sums.Snaps, Sums.Hip, Sums.HipMost, Sums.Trail);
        Sums = FSums();
    }
}

void FPalmLegEase::FindBones(const FBoneContainer& Bones)
{
    Serial = Bones.GetSerialNumber();
    static const FName HipName(TEXT("pelvis")), Names[3][2] = {{TEXT("thigh_l"), TEXT("thigh_r")}, {TEXT("calf_l"), TEXT("calf_r")}, {TEXT("foot_l"), TEXT("foot_r")}};
    const auto Find = [&Bones](FName Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        return Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
    };
    Pelvis = Find(HipName);
    bBones = Pelvis != INDEX_NONE;
    for (int32 I = 0; I < 2; ++I)
    {
        Thigh[I] = Find(Names[0][I]);
        Calf[I] = Find(Names[1][I]);
        Foot[I] = Find(Names[2][I]);
        bBones &= Thigh[I] != INDEX_NONE && Calf[I] != INDEX_NONE && Foot[I] != INDEX_NONE;
    }
    bHas = bWatched = false;
}

FPalmLegEase::FKnee FPalmLegEase::Read(const FVector& Hip, const FVector& Knee, const FVector& Ankle)
{
    FKnee K;
    const FVector Upper = Knee - Hip, Lower = Ankle - Knee;
    K.Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Upper.GetSafeNormal(), Lower.GetSafeNormal()), -1., 1.)));
    K.Limb = (Ankle - Hip).GetSafeNormal();
    const FVector Out = Upper - K.Limb * FVector::DotProduct(Upper, K.Limb);
    K.bSide = Out.SizeSquared() > FMath::Square(1.2);
    if (K.bSide) K.Side = Out.GetSafeNormal();
    return K;
}

/** Degrees by which the knee has turned about the leg, wherever the leg has swung in the meantime. */
double FPalmLegEase::Turned(const FKnee& From, const FKnee& To)
{
    const FVector Side = FQuat::FindBetweenNormals(From.Limb, To.Limb).RotateVector(From.Side);
    return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Side, To.Side), To.Limb), FVector::DotProduct(Side, To.Side)));
}

void FPalmLegEase::Watch(FPoseContext& Output)
{
    bWatched = false;
    if (!bMine || (!bOn && Blend <= 0.f)) return;
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;
    FCSPose<FCompactPose> Space;
    Space.InitPose(Output.Pose);
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Hip = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Thigh[I])).GetLocation(), Knee = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Calf[I])).GetLocation(),
            Ankle = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I])).GetLocation();
        const FVector Side = Clip[I].Side;
        Clip[I] = Read(Hip, Knee, Ankle);
        if (!Clip[I].bSide) Clip[I].Side = Side;
        ClipLong[I] = FVector::Dist(Hip, Ankle) / FMath::Max(1., FVector::Dist(Hip, Knee) + FVector::Dist(Knee, Ankle));
    }
    bWatched = true;
}

void FPalmLegEase::Evaluate(FPoseContext& Output, const FPalmFootPlan* Plan, const FPalmFootGround* Ground)
{
    const float Dt = Step;
    Step = 0.f;
    Moved[0] = Moved[1] = FVector::ZeroVector;
    if (!bMine || (!bOn && Blend <= 0.f)) { bHas = false; return; }
    const bool bEases = bOn && CVarPalmLegEase.GetValueOnAnyThread() != 0;
    Blend = FMath::Clamp(Blend + (bEases ? Dt / .12f : -Dt / .10f), 0.f, 1.f);
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;

    FCSPose<FCompactPose> Space;
    Space.InitPose(Output.Pose);
    FTransform Upper[2], Knee[2], Ankle[2];
    FKnee In[2];
    double Long[2][2], Held[2];
    const bool bMoves = Dt > UE_SMALL_NUMBER;
    for (int32 I = 0; I < 2; ++I)
    {
        Upper[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Thigh[I]));
        Knee[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Calf[I]));
        Ankle[I] = Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Foot[I]));
        Long[I][0] = FVector::Dist(Upper[I].GetLocation(), Knee[I].GetLocation());
        Long[I][1] = FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        In[I] = Read(Upper[I].GetLocation(), Knee[I].GetLocation(), Ankle[I].GetLocation());
        // Whether it is held where it is, or is on the ground and stays there.
        const FVector At = World.TransformPosition(Ankle[I].GetLocation());
        const double Goes = bHas && bMoves ? FVector::Dist(At, AnkleWas[I]) / Dt : 0.;
        const float Holds = Plan && Plan->bOn ? Plan->Shoes[I].Holds : 0.f;
        if (bMoves)
        {
            bHeld[I] = Holds >= .999f || Holds > HeldWas[I] + .001f;        // on its way to nought it is off the ground already
            HeldWas[I] = Holds;
        }
        Held[I] = bAir ? 0. : bHeld[I] ? 1. : (1. - FMath::SmoothStep(40., 110., Goes)) * (Ground ? 1. - FMath::SmoothStep(.6, 2.5, double(Ground->Clear[I])) : 1.);
        AnkleWas[I] = At;
    }

    const bool bGoesOn = bHas && bMoves && Dt < .1f;
    double Hip = 0.;
    FKnee Out[2] = {In[0], In[1]};
    FVector Goal[2] = {Ankle[0].GetLocation(), Ankle[1].GetLocation()};
    if (Blend > 0.f)
    {
        // Pulled nearly straight: the longest a leg gets, a little more than in the clip. The hip comes down for a leg that carries him.
        double Least[2], Clips[2] = {0., 0.}, Needs = 0.;
        const auto Height = [&](int32 I, double Bend)        // of the hip over where it is, for a knee bent so
        {
            const double Reach = LegsLength(Long[I][0], Long[I][1], Bend);
            return Goal[I].Z + FMath::Sqrt(FMath::Max(0., Reach * Reach - FVector::DistSquared2D(Upper[I].GetLocation(), Goal[I]))) - Upper[I].GetLocation().Z;
        };
        for (int32 I = 0; I < 2; ++I)
        {
            const double Whole = Long[I][0] + Long[I][1], From = FMath::Max(bWatched ? ClipLong[I] : 0., LegsSoft), Most = FMath::Max(From + .002, LegsLong);
            const double Share = FVector::Dist(Upper[I].GetLocation(), Goal[I]) / Whole, Soft = Share <= From ? Share : From + (Most - From) * (1. - FMath::Exp(-(Share - From) / (Most - From)));
            const double Cos = (FMath::Square(FMath::Min(Soft, .99995) * Whole) - Long[I][0] * Long[I][0] - Long[I][1] * Long[I][1]) / (2. * Long[I][0] * Long[I][1]);
            Least[I] = FMath::Min(FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1., 1.))), 60.);
            if (bWatched && bWasWatched && bGoesOn) Clips[I] = Clip[I].Bend - ClipWas[I].Bend;
            if (Soft < Share) Needs = FMath::Max(Needs, -Height(I, Least[I]) * Held[I]);
        }
        if (!bHas) { Give = GiveRate = HipNow = HipRate = 0.f; Trails[0] = Trails[1] = FVector::ZeroVector; }
        else if (bMoves) FMath::CriticallyDampedSmoothing(Give, GiveRate, float(FMath::Min(Needs, LegsGive)), 0.f, FMath::Min(Dt, .1f), Needs > Give ? .045f : .10f);
        Hip = -FMath::Clamp(double(Give), 0., LegsGive);

        // How far each knee may go in this picture. A leg that carries him has it from the height of the hip.
        double May[2][2];
        for (int32 I = 0; I < 2; ++I)
        {
            const double Rate = FMath::Lerp(LegsSwings, LegsBears, Held[I]) * Dt, Most = LegsMost * Dt, With = Shown[I].Bend + Clips[I];
            May[I][0] = bGoesOn ? FMath::Clamp(With - Rate, Shown[I].Bend - Most, Shown[I].Bend + Most) : 0.;
            May[I][1] = bGoesOn ? FMath::Clamp(With + Rate, Shown[I].Bend - Most, Shown[I].Bend + Most) : 170.;
        }
        if (bGoesOn)
        {
            double Low = -LegsGive, High = LegsGive;
            for (int32 I = 0; I < 2; ++I)
            {
                if (Held[I] < .5) continue;
                Low = FMath::Max(Low, Height(I, FMath::Min(May[I][1], 170.)));
                High = FMath::Min(High, Height(I, FMath::Max(May[I][0], 0.)));
            }
            Hip = Low <= High ? FMath::Clamp(Hip, Low, High) : FMath::Min(Hip, Low);
            FMath::CriticallyDampedSmoothing(HipNow, HipRate, float(Hip), 0.f, Dt, LegsHip);
            Hip = HipNow;
            for (int32 I = 0; I < 2; ++I) if (Held[I] > .5) Hip = FMath::Min(Hip, Height(I, .8));        // whatever the knees want, no shoe that stands is pulled off its place
        }
        HipNow = float(Hip);
        Hip *= Blend;

        for (int32 I = 0; I < 2; ++I)
        {
            const FVector Joint = Upper[I].GetLocation() + FVector(0., 0., Hip);
            FVector Way = Goal[I] - Joint;
            const double Reach = Way.Size(), Free = (1. - Held[I]) * Blend, Cos = (Reach * Reach - Long[I][0] * Long[I][0] - Long[I][1] * Long[I][1]) / (2. * Long[I][0] * Long[I][1]);
            const double Bend = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Cos, -1., 1.)));
            double Wants = FMath::Max(Bend, Least[I]);
            if (bGoesOn) Wants = FMath::Clamp(Wants, FMath::Max(0., May[I][0]), FMath::Max(1., May[I][1]));
            FVector Trail = FVector::ZeroVector;
            if (Free > .001 && FMath::Abs(Wants - Bend) > .01)
            {
                const double Now = LegsLength(Long[I][0], Long[I][1], Wants);
                FVector To;
                if (Now < Reach) To = Way * (Now / Reach);
                else
                {
                    // Longer than it wants to be: it stays behind, along the ground or a little nearer to it, as far as there is room.
                    const double Room = bAir ? LegsTrail : Ground ? FMath::Max(0., double(Ground->Clear[I]) - .3) : 0., Drop = FMath::Min(Room, -Way.Z * (Now / Reach - 1.));
                    const FVector Lower = Way - FVector(0., 0., Drop), Faces = Ground ? Ground->Lies[I] : FVector::UpVector;
                    FVector Dir = Lower.GetSafeNormal2D();
                    Dir = (Dir - FVector::UpVector * (FVector::DotProduct(Dir, Faces) / FMath::Max(.3, Faces.Z))).GetSafeNormal();
                    const double Along = FVector::DotProduct(Lower, Dir);        // |Lower + Dir * Far| = Now
                    const double Far = -Along + FMath::Sqrt(FMath::Max(0., Along * Along + Now * Now - Lower.SizeSquared()));
                    To = Lower + (Lower.SizeSquared2D() > 16. ? Dir * FMath::Clamp(Far, 0., LegsTrail) : FVector::ZeroVector);
                }
                Trail = (To - Way).GetClampedToMaxSize(LegsTrail) * Free;
            }
            if (bGoesOn) Trail = Trails[I] + (Trail - Trails[I]).GetClampedToMaxSize(LegsTrails * Dt);
            Trail *= Free;
            Trails[I] = Trail;
            Way += Trail;
            Goal[I] = Joint + Way;

            // Where the knee points. A leg that is straight points nowhere: it keeps what it had.
            FKnee Now = In[I];
            Now.Limb = Way.GetSafeNormal();
            if (bGoesOn)
            {
                const FVector Kept = FQuat::FindBetweenNormals(Shown[I].Limb, Now.Limb).RotateVector(Shown[I].Side);
                const FVector Asked = (In[I].Side - Now.Limb * FVector::DotProduct(In[I].Side, Now.Limb)).GetSafeNormal();
                if (!In[I].bSide || Asked.IsNearlyZero()) Now.Side = Kept;
                else
                {
                    Now.Side = Asked;
                    const double Turn = Turned(Shown[I], Now), ByClip = bWatched && bWasWatched && Clip[I].bSide && ClipWas[I].bSide ? FMath::Clamp(Turned(ClipWas[I], Clip[I]), -25., 25.) : 0.;
                    const double Allowed = FMath::Clamp(Turn, FMath::Min(0., ByClip) - LegsTurns * Dt, FMath::Max(0., ByClip) + LegsTurns * Dt);
                    Now.Side = FQuat(Now.Limb, FMath::DegreesToRadians(FMath::Lerp(Turn, Allowed, double(Blend)))).RotateVector(Kept);
                }
            }
            Out[I] = Now;
        }

        const FVector Shift(0., 0., Hip);
        const FCompactPoseBoneIndex HipBone(Pelvis), Root = Bones.GetParentBoneIndex(HipBone);
        FTransform Middle = Space.GetComponentSpaceTransform(HipBone);
        const FTransform Base = Root.IsValid() ? Space.GetComponentSpaceTransform(Root) : FTransform::Identity;
        Middle.AddToTranslation(Shift);
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector Was = Ankle[I].GetLocation();
            const FQuat Lies = Ankle[I].GetRotation();
            Upper[I].AddToTranslation(Shift);
            Knee[I].AddToTranslation(Shift);
            Ankle[I].AddToTranslation(Shift);
            AnimationCore::SolveTwoBoneIK(Upper[I], Knee[I], Ankle[I], Upper[I].GetLocation() + Out[I].Side * 1000., Goal[I], false, 1., 1.);
            Ankle[I].SetRotation(Lies);
            Output.Pose[FCompactPoseBoneIndex(Thigh[I])] = Upper[I].GetRelativeTransform(Middle);
            Output.Pose[FCompactPoseBoneIndex(Calf[I])] = Knee[I].GetRelativeTransform(Upper[I]);
            Output.Pose[FCompactPoseBoneIndex(Foot[I])] = Ankle[I].GetRelativeTransform(Knee[I]);
            Moved[I] = Ankle[I].GetLocation() - Was - Shift;
            Sums.Trail = FMath::Max(Sums.Trail, float(FVector::Dist(Ankle[I].GetLocation(), Was)));
        }
        Output.Pose[HipBone] = Middle.GetRelativeTransform(Base);
    }
    else
    {
        Give = GiveRate = HipNow = HipRate = 0.f;
        Trails[0] = Trails[1] = FVector::ZeroVector;
    }

    for (int32 I = 0; I < 2; ++I)
    {
        const FKnee Was = Shown[I], Came = CameIn[I];
        const FVector Side = Out[I].Side;
        Shown[I] = Read(Upper[I].GetLocation(), Knee[I].GetLocation(), Ankle[I].GetLocation());
        if (!Shown[I].bSide) Shown[I].Side = bHas ? FQuat::FindBetweenNormals(Was.Limb, Shown[I].Limb).RotateVector(Was.Side) : Side;
        CameIn[I] = In[I];
        if (!bGoesOn) continue;
        // As if there were sixty pictures a second.
        const float Rate = 1.f / (60.f * Dt), Step1 = float(FMath::Abs(Shown[I].Bend - Was.Bend)) * Rate, Step0 = float(FMath::Abs(In[I].Bend - Came.Bend)) * Rate;
        Sums.Step = FMath::Max(Sums.Step, Step1);
        Sums.StepIn = FMath::Max(Sums.StepIn, Step0);
        Sums.Snaps += Step1 > 22.f;
        Sums.SnapsIn += Step0 > 22.f;
        if (Shown[I].bSide && Was.bSide) Sums.Turn = FMath::Max(Sums.Turn, float(FMath::Abs(Turned(Was, Shown[I]))) * Rate);
        if (In[I].bSide && Came.bSide) Sums.TurnIn = FMath::Max(Sums.TurnIn, float(FMath::Abs(Turned(Came, In[I]))) * Rate);
    }
    if (bGoesOn)
    {
        Sums.Seconds += Dt;
        Sums.Hip = FMath::Min(Sums.Hip, float(Hip));
        Sums.HipMost = FMath::Max(Sums.HipMost, float(Hip));
    }
    ClipWas[0] = Clip[0];
    ClipWas[1] = Clip[1];
    bWasWatched = bWatched;
    bHas = true;
}
