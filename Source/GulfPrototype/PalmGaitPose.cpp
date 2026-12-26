#include "PalmGaitPose.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PalmGait.h"
#include "PalmRun2Game.h"
#include "TwoBoneIK.h"

namespace
{
// The lean. Degrees, cm/s2, seconds.
constexpr float LeanMost = 17.f, LeanAt = 260.f, LeanQuiet = 40.f;      // as far as he leans, how soon, and what is no change of pace yet
constexpr float LeanForward = .55f, LeanAcross = .85f, LeanAcrossFast = .25f;        // the clips of a start lean by themselves, and the sprint has a bank of its own
constexpr float LeanSlow = .3f, LeanSlowFrom = 15.f, LeanSlowTo = 190.f; // who has nearly come to a stop is nearly upright again: this share of it, and the speeds between
constexpr float LeanFastFrom = 290.f, LeanFastTo = 420.f;               // cm/s
constexpr float LeanRuns = 6.f, LeanRunsFrom = 430.f, LeanRunsFull = 640.f;                // degrees forward for as long as he sprints
constexpr float WhirlFrom = 150.f, WhirlFull = 420.f, WhirlSlow = 140.f, WhirlFast = 330.f, WhirlDown = 8.f, WhirlLeans = .3f;      // deg/s, cm/s: he turns round at a run, goes down for it, and leans further
constexpr float LeanSpring = 12.f, LeanDamp = .58f;                     // it swings a little past upright when he has come to a stop
constexpr float LeanBackAll = 19.f, LeanForeAll = 31.f, LeanDriveAll = 42.f;        // with what the clip has itself; the last for as long as he drives himself off
constexpr float DrivesFrom = 180.f, DrivesFull = 420.f;                 // cm/s2
constexpr float SetsGap = 190.f, SetsBelow = 450.f, SetsThere = .93f;   // cm/s that the pace he asks for is above his, and the most he may have; a share of the former
constexpr float SetsCalm = .2f, SetsRough = .3f, SetsClimbs = 100.f, SetsArmed = .45f;      // seconds, seconds, cm/s up or down, and the share with a gun in his hands
constexpr float LeanLegs = .40f, LeanLegsDrive = .12f, LeanHip = .45f;                        // shares: the whole man over his shoes, and the pelvis. The spine has the rest
constexpr float GiveBack = 6.f, GiveElse = 2.f;                         // cm the knees give way at fourteen degrees
constexpr float ArmsFore = 17.f, ArmsOut = 13.f;                        // degrees at fourteen
constexpr float SwingFrom = 130.f, SwingFull = 205.f, SwingEnds = 300.f, SwingGone = 400.f;       // cm/s: a jog. The running model has arms of its own
constexpr float SwingJog = .5f, SwingSets = .35f, SwingMost = 17.f, SwingMiddle = .45f;          // so much further than the clip, and while he sets off; degrees; seconds

// The shoes. cm, cm/s, degrees, seconds.
constexpr float PlantHigh = 2.6f, PlantRises = 40.f, PlantGoes = 120.f; // this low, this quiet: it has come down
constexpr float FreeHigh = 3.f, FreeLowest = 1.9f, FreeRises = 45.f, FreeDrifts = 110.f, FreeLifts = 10.f; // the ball leaves the ground, or goes along just over it on its way up. One that a blend drags along stays down
constexpr float FreeGoes = 240.f, FreeAfter = .05f;                     // or the clip has begun another stride with it
constexpr float GoesPerSpeed = .3f;                                     // of both: a clip that has not come down to his pace yet pulls its shoes along
constexpr float KeepMost = 22.f, TurnMost = 42.f;
constexpr float KeepFades = .07f, TurnFades = .09f, KeepLift = .3f, KeepLiftMost = 4.f;       // on its way back to the clip it comes off the ground
constexpr float StepFrom = 5.5f, StepTurn = 13.f, StepAfter = .12f, StepTakes = .26f, StepLift = 4.2f;
constexpr float ReachMost = 11.f, ReachShare = .99f;

float GaitEase(float Dt, float Seconds) { return 1.f - FMath::Exp(-Dt / Seconds); }

FVector GaitFront(const FBoneContainer& Bones, FCompactPoseBoneIndex Thigh)
{
    FQuat Rotation = Bones.GetRefPoseTransform(Thigh).GetRotation();
    for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Thigh); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) Rotation = Bones.GetRefPoseTransform(Up).GetRotation() * Rotation;
    return Rotation.UnrotateVector(FVector::YAxisVector);
}
}

void FPalmGaitPose::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, bool bLegs, bool bStands, bool bArmed, float Share, float Dt)
{
    const UCharacterMovementComponent* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    const bool bMine = Mesh && Move && Owner->IsPlayerControlled();
    bWeight = bMine && PalmGait::Weight();
    bPlant = bMine && PalmGait::Plant();
    const bool bFeet = bMine && bLegs && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor() && !Owner->bIsCrouched;
    Amount = FMath::Clamp(Amount + (bFeet && bWeight ? Dt / .15f : -Dt / .12f), 0.f, 1.f);
    Grip = FMath::Clamp(Grip + (bFeet && bPlant ? Dt / .08f : -Dt / .10f), 0.f, 1.f);
    if (!bMine || (Amount <= 0.f && Grip <= 0.f))
    {
        Amount = Grip = Step = Stood = Swing = Whirl = Pace = Drives = Calm = Rough = 0.f;
        Lean = LeanRate = FVector2D::ZeroVector;
        Change = FVector::ZeroVector;
        bHas = bStill = bSets = false;
        if (bMine) PalmGait::SetsOff(0.f);
        return;
    }

    const FVector Goes = Owner->GetVelocity(), Now(Goes.X, Goes.Y, 0.);
    const float Speed = float(Now.Size());
    World = Mesh->GetComponentTransform();
    if (bHas && FVector::DistSquared(Place, World.GetLocation()) > FMath::Square(120. + 1500. * FMath::Min(Dt, .2f)))        // put somewhere else
    {
        Shoes[0] = Shoes[1] = FShoe();
        bHas = false;
    }
    // On something that moves, a boat or the roof of a car, his shoes go along with it.
    const UPrimitiveComponent* const Floor = Cast<UPrimitiveComponent>(Owner->GetMovementBaseObject());
    if (Floor && Under.Get() == Floor && !Floor->GetComponentTransform().Equals(UnderWas, .001))
    {
        const FTransform UnderNow = Floor->GetComponentTransform();
        const float Round = float(FMath::FindDeltaAngleDegrees(UnderWas.Rotator().Yaw, UnderNow.Rotator().Yaw));
        for (FShoe& S : Shoes)
        {
            S.Anchor = UnderNow.TransformPosition(UnderWas.InverseTransformPosition(S.Anchor));
            S.Was = UnderNow.TransformPosition(UnderWas.InverseTransformPosition(S.Was));
            S.Heading += Round;
        }
    }
    Under = Floor;
    if (Floor) UnderWas = Floor->GetComponentTransform();
    const double Climbs = bHas ? FMath::Abs(World.GetLocation().Z - Place.Z) : 0.;
    Place = World.GetLocation();
    Step += Dt;
    Stood = bStands && Speed < 5.f ? Stood + Dt : 0.f;
    bStill = Stood > StepAfter;
    bFree = !bArmed;
    Free += ((bFree ? 1.f : 0.f) - Free) * GaitEase(Dt, .12f);

    // What his pace does, over a few pictures: a command moves the capsule by jerks.
    const bool bAtThing = PalmRun2Game::AtThing(*Owner) != 0;
    FVector Jerk = bHas && !bAtThing && Dt > .001f ? ((Now - Last) / Dt).GetClampedToMaxSize(2600.) : FVector::ZeroVector;
    if (bAtThing) Change = FVector::ZeroVector;
    Change += (Jerk - Change) * GaitEase(Dt, .055f);
    Last = Now;
    const float Yaw = float(Owner->GetActorRotation().Yaw), Rate = bHas && Dt > .001f ? FMath::Abs(FMath::FindDeltaAngleDegrees(YawWas, Yaw)) / Dt : 0.f;
    YawWas = Yaw;
    Pace = FMath::Max(Speed, Pace - 700.f * Dt);        // he has nearly stopped when he comes round: what counts is how he came
    const float Whirls = FMath::SmoothStep(WhirlFrom, WhirlFull, Rate) * FMath::SmoothStep(WhirlSlow, WhirlFast, Pace);
    Whirl += (Whirls - Whirl) * GaitEase(Dt, Whirls > Whirl ? .05f : .17f);
    bHas = true;

    const FVector Fore = Owner->GetActorForwardVector().GetSafeNormal2D();
    const double Along = FVector::DotProduct(Change, Fore);
    // A start is one when the pace he asks for is far above his own. What a kerb, a stair, a bend or somebody he runs into costs him he has back without another push.
    const FPalmRun2GameIn InHisWay = PalmRun2Game::In(Owner);
    const float Asks = Move->GetMaxSpeed();
    Rough = Climbs > FMath::Max(1.5, double(SetsClimbs * Dt)) ? SetsRough : FMath::Max(0.f, Rough - Dt);
    Calm = Along > DrivesFrom ? 0.f : Calm + Dt;
    if (Amount < 1.f || Rough > 0.f || bAtThing || InHisWay.MeetT >= 0.f || InHisWay.Hold > 0.f || Move->GetCurrentAcceleration().IsNearlyZero()) bSets = false;
    else if (Speed < SetsBelow && Asks - Speed > SetsGap) bSets = true;
    else if (Speed > SetsThere * Asks || Calm > SetsCalm) bSets = false;
    const float SetsOff = bSets && bWeight ? (bArmed ? SetsArmed : 1.f) : 0.f;
    PalmGait::SetsOff(SetsOff);
    const float Driven = SetsOff * FMath::SmoothStep(DrivesFrom, DrivesFull, float(Along));
    Drives += (Driven - Drives) * GaitEase(Dt, Driven > Drives ? .05f : .16f);
    const float Fast = FMath::SmoothStep(LeanFastFrom, LeanFastTo, Speed);
    const float Upright = FMath::Lerp(LeanSlow, 1.f, FMath::SmoothStep(LeanSlowFrom, LeanSlowTo, Speed));
    const FVector Pull = Fore * (Along * (Along > 0. ? LeanForward : Upright)) + (Change - Fore * Along) * FMath::Lerp(LeanAcross, LeanAcrossFast, Fast);
    // The arms go with the pace: the clip of the jog hardly takes the hands along.
    const float Jogs = FMath::SmoothStep(SwingFrom, SwingFull, Speed) * (1.f - FMath::SmoothStep(SwingEnds, SwingGone, Speed));
    const float Sets = FMath::Clamp(float(Along) / 500.f, 0.f, 1.f) * (1.f - Fast);
    Swing += ((Along > -300. && !bAtThing ? Jogs * SwingJog + Sets * SwingSets : 0.f) - Swing) * GaitEase(Dt, .16f);
    const float Size = FMath::Max(0.f, float(Pull.Size()) - LeanQuiet);
    const float Runs = Along > -300. && !bAtThing ? LeanRuns * FMath::SmoothStep(LeanRunsFrom, LeanRunsFull, Speed) : 0.f;
    const FVector Way = (Pull.GetSafeNormal() * double(LeanMost * (1.f - FMath::Exp(-Size / LeanAt)) * (1.f + WhirlLeans * Whirl)) + Fore * double(Runs)) * double(FMath::Clamp(Share, 0.f, 1.f));
    const FVector2D Goal(Way.X, Way.Y);
    float Left = FMath::Min(Dt, .1f);
    while (Left > 1.e-4f)
    {
        const float Part = FMath::Min(Left, .012f);
        LeanRate += ((Goal - Lean) * double(LeanSpring * LeanSpring) - LeanRate * double(2.f * LeanDamp * LeanSpring)) * double(Part);
        Lean += LeanRate * double(Part);
        Left -= Part;
    }
}

void FPalmGaitPose::FindBones(const FBoneContainer& Bones)
{
    Serial = Bones.GetSerialNumber();
    static const FName Parts[Count] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("neck_01"), TEXT("head"), TEXT("upperarm_l"), TEXT("upperarm_r")};
    static const FName Elbows[2] = {TEXT("lowerarm_l"), TEXT("lowerarm_r")};
    static const FName Legs[4][2] = {{TEXT("thigh_l"), TEXT("thigh_r")}, {TEXT("calf_l"), TEXT("calf_r")}, {TEXT("foot_l"), TEXT("foot_r")}, {TEXT("ball_l"), TEXT("ball_r")}};
    const auto Find = [&Bones](FName Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        return Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
    };
    bBones = true;
    for (int32 I = 0; I < Count; ++I)
    {
        Body[I] = Find(Parts[I]);
        bBones &= Body[I] != INDEX_NONE;
    }
    for (int32 I = 0; I < 2; ++I)
    {
        Thigh[I] = Find(Legs[0][I]);
        Calf[I] = Find(Legs[1][I]);
        Foot[I] = Find(Legs[2][I]);
        Ball[I] = Find(Legs[3][I]);
        Elbow[I] = Find(Elbows[I]);
        bBones &= Elbow[I] != INDEX_NONE && Thigh[I] != INDEX_NONE && Calf[I] != INDEX_NONE && Foot[I] != INDEX_NONE && Ball[I] != INDEX_NONE;
        if (bBones) ThighFront[I] = GaitFront(Bones, FCompactPoseBoneIndex(Thigh[I]));
    }
}

void FPalmGaitPose::Evaluate(FPoseContext& Output)
{
    const float Dt = FMath::Min(Step, .1f);
    const bool bMoves = Dt > UE_SMALL_NUMBER;
    Step = 0.f;
    Moved[0] = Moved[1] = FVector::ZeroVector;
    if (Amount <= 0.f && Grip <= 0.f)
    {
        Shoes[0] = Shoes[1] = FShoe();
        Reach = 0.f;
        return;
    }
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;

    FCSPose<FCompactPose> Space;
    Space.InitPose(Output.Pose);
    const auto Of = [&Space](int32 Bone) { return Space.GetComponentSpaceTransform(FCompactPoseBoneIndex(Bone)); };
    const FTransform HipWas = Of(Body[Hip]);
    const double Scale = FMath::Max(.2, World.GetScale3D().Z);

    // ---- the lean, over the shoes
    FVector Way = World.InverseTransformVectorNoScale(FVector(Lean.X, Lean.Y, 0.));
    Way.Z = 0.;
    double Angle = Way.Size() * Amount;
    Way = Way.GetSafeNormal();
    if (Angle > .01)
    {
        const FVector Trunk = (Of(Body[Neck]).GetLocation() - HipWas.GetLocation()).GetSafeNormal();
        const double Own = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Trunk, Way), -1., 1.)));
        const double All = FMath::Lerp(double(FMath::Lerp(LeanForeAll, LeanDriveAll, Drives)), double(LeanBackAll), FMath::Clamp(.5 - .5 * Way.Y, 0., 1.));
        Angle = FMath::Clamp(All - Own, 0., Angle);
    }
    const double Turned = FMath::DegreesToRadians(Angle), Back = FMath::Max(0., -Way.Y) * Angle / 14.;
    const FVector Axis = FVector::CrossProduct(FVector::UpVector, Way);
    const FQuat ByHip = Angle > .01 ? FQuat(Axis, Turned * LeanHip) : FQuat::Identity;
    const double High = FMath::Max(40., HipWas.GetLocation().Z);
    FTransform HipNow = HipWas;
    HipNow.SetRotation((ByHip * HipWas.GetRotation()).GetNormalized());
    HipNow.AddToTranslation(Way * (High * FMath::Sin(Turned * FMath::Lerp(LeanLegs, LeanLegsDrive, Drives))) - FVector(0., 0., Angle / 14. * FMath::Lerp(double(GiveElse), double(GiveBack), FMath::Max(0., -Way.Y)) + double(WhirlDown * Whirl * Amount)));

    // ---- the shoes
    FTransform Upper[2], Knee[2], Ankle[2];
    FVector Toe[2], Target[2];
    FQuat Twist[2];
    const float Allowed = GoesPerSpeed * float(Last.Size());
    float Kept = 0.f;
    int32 Worst = INDEX_NONE;
    if (bStill && Shoes[0].bDown && Shoes[1].bDown && Shoes[0].Step < 0.f && Shoes[1].Step < 0.f)        // he stands: what is still off goes with a small step, one shoe after the other
    {
        const auto Miss = [](const FShoe& S) { return float(S.Keep.Size()) / StepFrom + FMath::Abs(S.Turn) / StepTurn; };
        const int32 More = Miss(Shoes[0]) >= Miss(Shoes[1]) ? 0 : 1;
        if (Shoes[More].Keep.Size() > StepFrom || FMath::Abs(Shoes[More].Turn) > StepTurn) Worst = More;
    }
    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        Upper[I] = Of(Thigh[I]);
        Knee[I] = Of(Calf[I]);
        Ankle[I] = Of(Foot[I]);
        Toe[I] = Of(Ball[I]).GetLocation();
        const FVector Ground = World.TransformPosition(Toe[I]);
        const FVector Points = World.TransformVectorNoScale(Toe[I] - Ankle[I].GetLocation());
        const float Heading = float(FMath::RadiansToDegrees(FMath::Atan2(Points.Y, Points.X)));
        const float Low = float(Toe[I].Z * Scale);
        const float Rises = S.bSeen && bMoves ? (Low - S.High) / Dt : 0.f;
        const float Goes = S.bSeen && bMoves ? float(FVector::Dist2D(Ground, S.Was)) / Dt : 0.f;
        float Lift = 0.f;
        if (bMoves)
        {
            if (S.bDown)
            {
                S.Off = Goes > FreeGoes + Allowed ? S.Off + Dt : 0.f;
                if (S.Step < 0.f && (Low > FreeHigh || (Low > FreeLowest && (Rises > FreeRises || (Rises > FreeLifts && Goes > FreeDrifts + Allowed))) || S.Off > FreeAfter)) S.bDown = false;
            }
            else if (S.bSeen && Low < PlantHigh && FMath::Abs(Rises) < PlantRises && Goes < PlantGoes + Allowed)
            {
                S.bDown = true;
                S.Anchor = Ground + S.Keep;
                S.Heading = Heading + S.Turn;
                S.Off = 0.f;
            }
            if (I == Worst)
            {
                S.Step = 0.f;
                S.From = S.Keep;
                S.TurnFrom = S.Turn;
            }
            if (S.Step >= 0.f && !bStill)        // he goes: the swing takes it along
            {
                S.Step = -1.f;
                S.bDown = false;
            }
            if (S.Step >= 0.f)
            {
                S.Step += Dt;
                const float Part = FMath::Clamp(S.Step / StepTakes, 0.f, 1.f), Left = 1.f - FMath::SmoothStep(0.f, 1.f, Part);
                S.Keep = S.From * double(Left);
                S.Turn = S.TurnFrom * Left;
                Lift = StepLift * FMath::Sin(PI * Part);
                if (Part >= 1.f)
                {
                    S.Step = -1.f;
                    S.Anchor = Ground;
                    S.Heading = Heading;
                }
            }
            else if (S.bDown)
            {
                FVector Want(S.Anchor.X - Ground.X, S.Anchor.Y - Ground.Y, 0.);
                if (Want.SizeSquared() > FMath::Square(double(KeepMost)))        // further than a leg gives: it is dragged along, no more than it must be
                {
                    Want = Want.GetSafeNormal() * double(KeepMost);
                    S.Anchor = Ground + Want;
                }
                S.Keep = Want;
                const float Wide = FMath::FindDeltaAngleDegrees(Heading, S.Heading);
                S.Turn = FMath::Clamp(Wide, -TurnMost, TurnMost);
                if (S.Turn != Wide) S.Heading = Heading + S.Turn;
            }
            else
            {
                S.Keep *= double(FMath::Exp(-Dt / KeepFades));
                S.Turn *= FMath::Exp(-Dt / TurnFades);
                Lift = FMath::Min(KeepLiftMost, KeepLift * float(S.Keep.Size())) * (1.f - FMath::SmoothStep(3.f, 8.f, Low));
            }
            S.Was = Ground;
            S.High = Low;
            S.bSeen = true;
        }
        Twist[I] = FQuat(FVector::UpVector, FMath::DegreesToRadians(double(S.Turn * Grip)));
        const FVector Aim = Toe[I] + World.InverseTransformVector(S.Keep * double(Grip)) + FVector(0., 0., Lift * Grip / Scale);
        Target[I] = Aim - Twist[I].RotateVector(Toe[I] - Ankle[I].GetLocation());        // the ball holds, the ankle goes round it
        Kept = FMath::Max(Kept, float(S.Keep.Size()) * Grip);
    }

    // What the leg that bears him cannot reach, the hip gives.
    double Extra = 0.;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Joint = HipNow.TransformPosition(HipWas.InverseTransformPosition(Upper[I].GetLocation()));
        const double Whole = FVector::Dist(Upper[I].GetLocation(), Knee[I].GetLocation()) + FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        const double Most = FMath::Max(FVector::Dist(Upper[I].GetLocation(), Ankle[I].GetLocation()), ReachShare * Whole);
        const double Stands = FMath::Sqrt(FMath::Max(0., Most * Most - FVector::DistSquared2D(Joint, Target[I])));
        if (Shoes[I].bDown) Extra = FMath::Max(Extra, Joint.Z - Target[I].Z - Stands);
    }
    Extra = FMath::Min(Extra, double(ReachMost));
    if (bMoves) Reach += (float(Extra) - Reach) * GaitEase(Dt, Extra > Reach ? .025f : .12f);
    HipNow.AddToTranslation(FVector(0., 0., -Reach));

    // ---- the legs hang from the hip as it is now
    const FCompactPoseBoneIndex HipBone(Body[Hip]), Root = Bones.GetParentBoneIndex(HipBone);
    const FTransform Base = Root.IsValid() ? Space.GetComponentSpaceTransform(Root) : FTransform::Identity;
    const FVector HipMoved = HipNow.GetLocation() - HipWas.GetLocation();
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Was = Ankle[I].GetLocation(), JointWas = Upper[I].GetLocation(), Limb = (Was - JointWas).GetSafeNormal();
        FVector Bend = Knee[I].GetLocation() - (JointWas + Was) * .5;
        Bend -= Limb * FVector::DotProduct(Bend, Limb);
        FVector Front = Upper[I].GetRotation().RotateVector(ThighFront[I]);
        Front = (Front - Limb * FVector::DotProduct(Front, Limb)).GetSafeNormal();
        const double Size = Bend.Size();
        double Trust = FMath::SmoothStep(1.5, 5., Size);
        if (Size < 5. && FVector::DotProduct(Bend, Front) < 0.) Trust = 0.;
        FVector Side = (Bend.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal();
        if (Side.IsNearlyZero()) Side = FVector::YAxisVector;
        Side = FQuat::Slerp(FQuat::Identity, Twist[I], .5).RotateVector(Side);        // the knee looks half the way between the hip and the shoe

        const FQuat Sole = (Twist[I] * Ankle[I].GetRotation()).GetNormalized();
        Upper[I] = Upper[I].GetRelativeTransform(HipWas) * HipNow;
        Knee[I] = Knee[I].GetRelativeTransform(HipWas) * HipNow;
        Ankle[I] = Ankle[I].GetRelativeTransform(HipWas) * HipNow;
        AnimationCore::SolveTwoBoneIK(Upper[I], Knee[I], Ankle[I], Upper[I].GetLocation() + Side * 1000., Target[I], false, 1., 1.);
        Ankle[I].SetRotation(Sole);
        Output.Pose[FCompactPoseBoneIndex(Thigh[I])] = Upper[I].GetRelativeTransform(HipNow);
        Output.Pose[FCompactPoseBoneIndex(Calf[I])] = Knee[I].GetRelativeTransform(Upper[I]);
        Output.Pose[FCompactPoseBoneIndex(Foot[I])] = Ankle[I].GetRelativeTransform(Knee[I]);
        Moved[I] = Ankle[I].GetLocation() - Was - HipMoved;
    }
    Output.Pose[HipBone] = HipNow.GetRelativeTransform(Base);

    // ---- the spine has the rest of the lean, the eyes stay on the way, the arms swing with the pace and go out when he brakes
    const auto Set = [&](int32 Bone, const FQuat& Above, const FQuat& Own)
    {
        const FCompactPoseBoneIndex Index(Bone);
        const FQuat Up = Above * Space.GetComponentSpaceTransform(Bones.GetParentBoneIndex(Index)).GetRotation();
        FTransform Local = Output.Pose[Index];
        Local.SetRotation((Up.Inverse() * Own * Above * Space.GetComponentSpaceTransform(Index).GetRotation()).GetNormalized());
        Output.Pose[Index] = Local;
    };
    FQuat Above = FQuat::Identity;
    if (Angle > .01)
    {
        const FQuat Part(Axis, Turned * (1. - LeanHip) / 3.);
        Above = ByHip;
        for (const int32 Bone : {Body[Back1], Body[Back2], Body[Back3]})
        {
            Set(Bone, Above, Part);
            Above = Part * Above;
        }
        const FQuat Nods(Axis, -.35 * Turned);
        Set(Body[Neck], Above, Nods);
        Set(Body[Head], Nods * Above, Nods);
    }
    const double Arms = Angle > .01 ? FMath::Min(Back, 1.3) * Free : 0.;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Hangs = Of(Elbow[I]).GetLocation() - Of(Body[ArmL + I]).GetLocation();
        const float At = float(FMath::RadiansToDegrees(FMath::Atan2(Hangs.Y, FMath::Max(-Hangs.Z, .2 * Hangs.Size()))));
        if (bMoves) Middle[I] += (At - Middle[I]) * GaitEase(Dt, SwingMiddle);
        const double Further = FMath::Clamp(double((At - Middle[I]) * Swing), -double(SwingMost), double(SwingMost)) * Free * Amount;
        if (Arms <= .01 && FMath::Abs(Further) < .05) continue;
        const FQuat Out(FVector(0., I == 0 ? -1. : 1., 0.), FMath::DegreesToRadians(ArmsOut * Arms)), Before(FVector::XAxisVector, FMath::DegreesToRadians(ArmsFore * Arms + Further));
        Set(Body[ArmL + I], Above, Out * Before);
    }
    PalmGait::Held((Shoes[0].bDown ? 1 : 0) | (Shoes[1].bDown ? 2 : 0));
    PalmGait::Told(float(Angle) * (Way.Y < 0. ? 1.f : 0.f), float(Angle) * (Way.Y < 0. ? 0.f : 1.f), Kept, Reach);
}
