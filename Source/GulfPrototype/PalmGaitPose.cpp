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
#include "PalmStagger.h"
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

// The lock. cm, cm/s, degrees, seconds.
constexpr float LandHigh = 3.f, LandRises = 40.f, LandGoes = 125.f;     // it has come down
constexpr float StaysHigh = 5.5f, StaysRises = 15.f, StaysGoes = 45.f;  // or it stands on its toes
constexpr float LiftHigh = 4.5f, LiftRises = 6.f;                       // it goes up: this high, or over FreeHigh and still rising
constexpr float HeelBack = 5.5f, HeelWide = 3.f, TipFore = 7.f, TipSide = 3.f, SoleHigh = 1.5f;        // the heel behind the ankle and half its width, the big toe before the ball and beside it, and how high the ball is in a flat shoe
constexpr float HeelToes = 1.f, HeelLands = 1.2f, HeelGoes = 190.f, HeelLeaves = 2.2f, HeelRises = 30.f, HeelPeels = 4.f;     // the toes are up by that; the heel has come down, however far a clip that he only half stops in still takes it, and goes up; not one that the lock itself has off the ground
constexpr float TipBall = .3f, TipLeaves = .6f, TipLands = 40.f;         // the ball is off the ground by that; the tip has left it; and cm/s, faster and it goes on through the air
constexpr float ToesFrom = 3.f, ToesLess = 2.f, PeelLifts = .3f;         // the heel is up by that, and he stands on his toes; cm to the degree
constexpr float LandNear = 6.f;                                         // neither on the heel nor on the tip while it is still that far from the clip
constexpr float Touches = .4f;                                          // a sole this high is on the ground
constexpr float LandsFor = .9f, LandsWith = 400.f;                      // seconds, the clip of a landing is over by then; and cm/s, faster and he runs on without one
constexpr float RestFrom = 11.f, RestTurn = 28.f;                       // who stands: so far from where the hip has settled over both of them a shoe goes to its place in the clip. Less is a stance like another
constexpr float SettleMost = 7.f, SettleTakes = .12f, RestRate = 20.f;  // so far the hip goes over his shoes then, and deg/s, faster and he turns
constexpr float FarMost = 14.f, FarTurn = 38.f, FarUtmost = 30.f;       // off the clip: from here on it goes after him as soon as the other shoe has him, and from the last on in any case
constexpr float BearsAfter = .03f;                                      // the other one has him
constexpr float GoTakes = .22f, GoLift = 5.f, GoAhead = .10f;           // the step it does then, and so far ahead of the way the clip drifts
constexpr float GoRises = .18f, GoLands = .85f;                         // before that share of it the shoe only comes up, and after it only goes down. On the ground it goes nowhere
constexpr float SwingTakes = .055f, SwingRate = 100.f;                  // in the air the rest of it goes, beginning with the pace the shoe has on the ground
constexpr float AimMost = 12.f;                                         // it comes down so far before the clip that the clip has passed it at half the step
constexpr float OutAhead = .034f;                                       // the leg will be out by then: up with the shoe while there is still time for it
constexpr float LiftRate = 130.f;                                       // cm/s
constexpr float SwingLow = 1.5f, SwingSlow = 20.f, SwingFast = 70.f;   // cm over the ground, for one that goes along it so fast
constexpr float HopMost = 8.f, HopEven = 5.f, HopAt = 13.f, HopSoon = .05f;           // cm, cm, cm, seconds: the further it goes the higher, or it might as well slide. Less in a pace that he keeps
constexpr float HopWalks = 200.f, HopJogs = 330.f;                       // cm/s of the shoe: as high as that only when it is quick
constexpr float HopSlow = .3f, HopFast = .9f, HopTop = 60.f, HopRuns = 400.f, HopFlies = 550.f;    // of its top pace: down with it as it slows down; cm/s, no top pace below that; and cm/s of his own, a run has strides enough
constexpr float HopTakes = .15f, HopFar = 4.f, HopDown = 80.f, HopRests = 1.f;       // seconds a shoe is in the air that goes further than that; cm/s it comes down at most; cm, and then he can stand on it
constexpr float HopLow = 1.f, HopOwn = 2.5f;                            // cm. A clip that has the shoe so high itself brings it down as well: what is added is gone before that has it so low again
constexpr float HopFrom = 7.f, HopFull = 14.f;                          // cm off the clip when it was let go
constexpr float UnevenFrom = 300.f, UnevenTakes = .4f;                  // cm/s2, seconds. A clip that he goes evenly in lifts its shoes well enough
constexpr float LiftFrom = 1.5f, LiftTo = 6.5f;                         // cm: the higher the clip has its lowest place, the less it needs
constexpr float LooseWaits = .034f;                                     // let go while the clip still has it on the ground: it comes up first here too
constexpr float HipMost = 7.f, HipShare = .5f, LegMost = .965f;         // the hip gives that share of what a leg lacks, the heel the rest. No leg gets straighter than that by what is done here: the ground may lie lower than the clip has it
constexpr float PeelMost = 55.f, PeelFlat = 26.f, PeelComes = 700.f, PeelBack = 420.f;        // degrees the heel comes up, the slope from the ball to the ankle of a flat shoe, and deg/s up and down
constexpr float TurnsFrom = 120.f, StopsFrom = 30.f;                    // deg/s, cm/s
constexpr float TakesHold = .05f, LetsGo = .10f, LoadTakes = .05f;      // of FPalmFootPlan

float GaitEase(float Dt, float Seconds) { return 1.f - FMath::Exp(-Dt / Seconds); }

FTransform GaitRest(const FBoneContainer& Bones, FCompactPoseBoneIndex Bone)
{
    FTransform At = Bones.GetRefPoseTransform(Bone);
    for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Bone); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) At = At * Bones.GetRefPoseTransform(Up);
    return At;
}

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
    bLock = PalmGait::Lock();
    if (bMine) PalmGait::Asked(*Mesh, Dt);
    const bool bFloor = bMine && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor() && !Owner->bIsCrouched && !(bLock && PalmStagger::Holds(*Owner)), bFeet = bFloor && bLegs;        // who reels sees to his feet himself
    // He stands on what he has come down on from the first picture, though the clip of a landing is none of those: he may be off again before it is over, and then his shoes stay and he goes.
    Landed = bMine && Move->IsFalling() ? 0.f : bLegs && Landed > 0.f ? LandsFor : Landed + Dt;
    const bool bGrips = bFeet || (bLock && bFloor && Landed < LandsFor);
    Amount = FMath::Clamp(Amount + (bFeet && bWeight ? Dt / .15f : -Dt / .12f), 0.f, 1.f);
    Grip = FMath::Clamp(Grip + (bGrips && bPlant ? Dt / .08f : -Dt / .10f), 0.f, 1.f);
    const auto Fresh = [](const FShoe& S) { return S.Keep.SizeSquared() < .25 && FMath::Abs(S.Turn) < 1.f && S.Step < 0.f; };
    if (bLock && bGrips && bPlant && Fresh(Shoes[0]) && Fresh(Shoes[1])) Grip = 1.f;        // nothing to blend in: who comes down from a jump stands at once
    if (!bMine || (Amount <= 0.f && Grip <= 0.f))
    {
        Amount = Grip = Step = Stood = Rested = Swing = Whirl = Pace = Drives = Calm = Rough = Uneven = 0.f;
        Lean = LeanRate = FVector2D::ZeroVector;
        Change = FVector::ZeroVector;
        bHas = bStill = bSets = bStops = bTurns = false;
        Drift = DriftLong = FVector::ZeroVector;
        if (bMine)
        {
            PalmGait::SetsOff(0.f);
            for (int32 I = 0; I < 2; ++I) PalmGait::Held(I, 0, 0.f, 0.f);
        }
        return;
    }

    const FVector Goes = Owner->GetVelocity(), Now(Goes.X, Goes.Y, 0.);
    const float Speed = float(Now.Size());
    World = Mesh->GetComponentTransform();
    if (bHas && FVector::DistSquared(Place, World.GetLocation()) > FMath::Square(120. + 1500. * FMath::Min(Dt, .2f)))        // put somewhere else
    {
        Shoes[0] = Shoes[1] = FShoe();
        Settled = SettleRate = FVector::ZeroVector;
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
            for (FVector* const At : {&S.Anchor, &S.Was, &S.Spot, &S.Left, &S.SpotWas[AtBall], &S.SpotWas[AtHeel], &S.SpotWas[AtTip], &S.SpotShown[AtBall], &S.SpotShown[AtHeel], &S.SpotShown[AtTip]}) *At = UnderNow.TransformPosition(UnderWas.InverseTransformPosition(*At));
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
    Rested = Speed < 5.f && Rate < RestRate ? Rested + Dt : 0.f;
    Pace = FMath::Max(Speed, Pace - 700.f * Dt);        // he has nearly stopped when he comes round: what counts is how he came
    const float Whirls = FMath::SmoothStep(WhirlFrom, WhirlFull, Rate) * FMath::SmoothStep(WhirlSlow, WhirlFast, Pace);
    Whirl += (Whirls - Whirl) * GaitEase(Dt, Whirls > Whirl ? .05f : .17f);
    bHas = true;
    bTurns = Rate > TurnsFrom;
    bStops = Pace > StopsFrom && Move->GetCurrentAcceleration().IsNearlyZero();
    Uneven = bTurns || bStops || Change.SizeSquared() > FMath::Square(UnevenFrom) ? 1.f : FMath::Max(0.f, Uneven - Dt / UnevenTakes);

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
        if (!bBones) continue;
        ThighFront[I] = GaitFront(Bones, FCompactPoseBoneIndex(Thigh[I]));
        const FTransform InFoot = GaitRest(Bones, FCompactPoseBoneIndex(Foot[I]));
        const FTransform InToes = GaitRest(Bones, FCompactPoseBoneIndex(Ball[I]));
        const FVector A = InFoot.GetLocation(), B = InToes.GetLocation(), Way = (B - A).GetSafeNormal2D();
        HeelIn[I] = InFoot.InverseTransformPosition(FVector(A.X, A.Y, 0.) - Way * double(HeelBack));
        const FVector In = FVector(-Way.Y, Way.X, 0.) * (FVector::DotProduct(FVector(-Way.Y, Way.X, 0.), FVector(B.X, B.Y, 0.)) > 0. ? -1. : 1.);        // the side of the other shoe
        TipIn[I] = InToes.InverseTransformPosition(FVector(B.X, B.Y, 0.) + Way * double(TipFore) + In * double(TipSide));
        ToesFore[I] = InToes.InverseTransformVectorNoScale(Way);
        HeelSide[I] = InFoot.InverseTransformVectorNoScale(In * double(HeelWide));
    }
}

/** The shoes as they were without the lock: what is further off than a leg gives is dragged along. */
void FPalmGaitPose::Drag(const FVector (&Ground)[2], const float (&Points)[2], const float (&Low)[2], float (&Lift)[2], float Dt)
{
    const float Allowed = GoesPerSpeed * float(Last.Size());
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
        const float Rises = S.bSeen ? (Low[I] - S.High) / Dt : 0.f;
        const float Goes = S.bSeen ? float(FVector::Dist2D(Ground[I], S.Was)) / Dt : 0.f;
        if (S.bDown)
        {
            S.Off = Goes > FreeGoes + Allowed ? S.Off + Dt : 0.f;
            if (S.Step < 0.f && (Low[I] > FreeHigh || (Low[I] > FreeLowest && (Rises > FreeRises || (Rises > FreeLifts && Goes > FreeDrifts + Allowed))) || S.Off > FreeAfter)) S.bDown = false;
        }
        else if (S.bSeen && Low[I] < PlantHigh && FMath::Abs(Rises) < PlantRises && Goes < PlantGoes + Allowed)
        {
            S.bDown = true;
            S.Anchor = Ground[I] + S.Keep;
            S.Heading = Points[I] + S.Turn;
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
            Lift[I] = StepLift * FMath::Sin(PI * Part);
            if (Part >= 1.f)
            {
                S.Step = -1.f;
                S.Anchor = Ground[I];
                S.Heading = Points[I];
            }
        }
        else if (S.bDown)
        {
            FVector Want(S.Anchor.X - Ground[I].X, S.Anchor.Y - Ground[I].Y, 0.);
            if (Want.SizeSquared() > FMath::Square(double(KeepMost)))        // further than a leg gives: it is dragged along, no more than it must be
            {
                Want = Want.GetSafeNormal() * double(KeepMost);
                S.Anchor = Ground[I] + Want;
            }
            S.Keep = Want;
            const float Wide = FMath::FindDeltaAngleDegrees(Points[I], S.Heading);
            S.Turn = FMath::Clamp(Wide, -TurnMost, TurnMost);
            if (S.Turn != Wide) S.Heading = Points[I] + S.Turn;
        }
        else
        {
            S.Keep *= double(FMath::Exp(-Dt / KeepFades));
            S.Turn *= FMath::Exp(-Dt / TurnFades);
            Lift[I] = FMath::Min(KeepLiftMost, KeepLift * float(S.Keep.Size())) * (1.f - FMath::SmoothStep(3.f, 8.f, Low[I]));
        }
        S.Was = Ground[I];
        S.High = Low[I];
        S.bSeen = true;
    }
}

/** The lock. A shoe on the ground does not move; it only turns on what it stands on, the heel, the ball or the tip. It goes when the clip lifts it, or with a step of its own when it is too far off and the other one has him. */
void FPalmGaitPose::Hold(const FSole (&Soles)[2], float Dt)
{
    const float Allowed = Landed < LandsFor ? LandsWith : GoesPerSpeed * float(Last.Size());        // he comes down on both, however fast he goes
    const FVector Course = Last.GetSafeNormal();
    FVector Drifts = FVector::ZeroVector;
    bool bUp[2], bOn[2][Spots];
    float Fast[2];
    int32 Stand = 0;
    const auto Flat = [](const FVector& V) { return FVector(V.X, V.Y, 0.); };
    const auto Shown = [&](int32 I, int32 Spot) { return Soles[I].At[AtBall] + Shoes[I].Keep + FQuat(FVector::UpVector, FMath::DegreesToRadians(double(Shoes[I].Turn))).RotateVector(Soles[I].At[Spot] - Soles[I].At[AtBall]); };
    const auto Stands = [&](int32 I, int32 Spot, const FVector& At)
    {
        FShoe& S = Shoes[I];
        S.bDown = true;
        S.Pivot = Spot;
        S.Spot = At;
        S.Heading = Soles[I].Points + S.Turn;
    };
    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        const FSole& Sole = Soles[I];
        FVector Runs[Spots];
        float Rises[Spots], Goes[Spots];
        bool bFore[Spots];        // else the clip only takes it back faster than he goes, and it stands
        for (int32 Spot = 0; Spot < Spots; ++Spot)
        {
            Runs[Spot] = S.bSeen ? Flat(Sole.At[Spot] - S.SpotWas[Spot]) / Dt : FVector::ZeroVector;
            Rises[Spot] = S.bSeen ? (Sole.Low[Spot] - S.LowWas[Spot]) / Dt : 0.f;
            Goes[Spot] = float(Runs[Spot].Size());
            bFore[Spot] = FVector::DotProduct(Runs[Spot], Course) >= 0.;
        }
        const float Low = Sole.Low[AtBall], Up = Rises[AtBall], Quick = Goes[AtBall];
        const bool bStays = S.bSeen && Low < StaysHigh && FMath::Abs(Up) < StaysRises && Quick < StaysGoes;       // on its toes maybe, but it stands
        S.Off = bFore[AtBall] && Quick > FreeGoes + Allowed ? S.Off + Dt : 0.f;
        bUp[I] = !bStays && (Low > LiftHigh || (Low > FreeHigh && Up > LiftRises) || (Low > FreeLowest && (Up > FreeRises || (Up > FreeLifts && Quick > FreeDrifts + Allowed))) || S.Off > FreeAfter);
        bOn[I][AtBall] = bStays || (S.bSeen && !bUp[I] && Low < LandHigh && (FMath::Abs(Up) < LandRises || (Up < 0.f && Low < SoleHigh + Touches)) && (!bFore[AtBall] || Quick < LandGoes + Allowed));
        // One that comes down heel first stands on it already while its toes are still up, and so does one he comes round on. And one that goes stands on its tip to the last.
        const bool bHeel = S.bDown && S.Pivot == AtHeel, bFlies = !S.bDown;
        const bool bSlaps = bHeel && Up < 0.f && Sole.Low[AtHeel] < HeelLeaves;        // its toes come down: the heel has it until they are there, however fast that goes
        bOn[I][AtHeel] = S.bSeen && (bSlaps || (Low - Sole.Low[AtHeel] > SoleHigh + HeelToes && Sole.Low[AtHeel] < (bHeel ? HeelLeaves : HeelLands) && Rises[AtHeel] < HeelRises && (bHeel || !bFore[AtHeel] || Goes[AtHeel] < HeelGoes + Allowed)))
            && S.Peel < HeelPeels && !(bHeel && S.bOut);
        bOn[I][AtTip] = S.bSeen && Low - Sole.Low[AtTip] > SoleHigh + TipBall && Sole.Low[AtTip] < (bFlies ? Touches : TipLeaves) && (!bFore[AtTip] || Goes[AtTip] < (bFlies ? TipLands : LandGoes) + Allowed);
        Fast[I] = Goes[Sole.Low[AtHeel] < FMath::Min(Sole.Low[AtTip], Low - SoleHigh) ? AtHeel : Sole.Low[AtTip] < Low - SoleHigh ? AtTip : AtBall];
        if (S.bDown)
        {
            const FVector Kept = S.Keep;
            if (S.Lift + S.Sunk < HopRests) S.Held += Dt;
            if (S.Pivot != AtHeel)
            {
                S.Turn = FMath::Clamp(FMath::FindDeltaAngleDegrees(Sole.Points, S.Heading), -TurnMost, TurnMost);
                S.Heading = Sole.Points + S.Turn;
            }
            else S.Turn *= FMath::Exp(-Dt / TurnFades);
            S.Keep = FVector::ZeroVector;
            S.Keep = Flat(S.Spot - Shown(I, S.Pivot));
            S.Rate = ((S.Keep - Kept) / Dt).GetClampedToMaxSize(SwingRate);
            const bool bToes = Sole.Low[AtHeel] - (Low - SoleHigh) + S.Peel * PeelLifts > (S.Pivot == AtTip ? ToesLess : ToesFrom);
            const int32 Next = (S.Pivot != AtHeel ? !bUp[I] : bOn[I][AtBall]) ? (bToes ? int32(AtTip) : int32(AtBall)) : bOn[I][AtHeel] ? int32(AtHeel) : bOn[I][AtTip] ? int32(AtTip) : int32(INDEX_NONE);
            const bool bPast = S.bOut && S.Pivot == AtTip;        // the leg is out: up with it, not along the ground
            if (Next == INDEX_NONE || bPast)
            {
                S.bDown = false;
                S.bGone = bPast;
                S.Anchor = S.Left = Shown(I, AtBall);
                S.Air = S.Top = S.Peak = 0.f;
                S.Hops = FMath::SmoothStep(HopFrom, HopFull, float(S.Keep.Size()));
                S.Loose = Low < FreeLowest && S.Pivot != AtHeel ? 0.f : 1.f;
                Stance += (FMath::Clamp(S.Held, .1f, .6f) - Stance) * .35f;
            }
            else if (Next != S.Pivot) Stands(I, Next, Shown(I, Next));
        }
        if (S.bDown || bOn[I][AtBall])
        {
            Drifts += Runs[S.bDown ? S.Pivot : int32(AtBall)];
            ++Stand;
        }
    }

    // How the clip and the ground part company, if it goes on like that: along a wall, or in a bend.
    if (bStill) Drift = DriftLong = FVector::ZeroVector;
    else if (Stand > 0)
    {
        Drift += (Drifts / double(Stand) - Drift) * GaitEase(Dt, .05f);
        DriftLong += (Drifts / double(Stand) - DriftLong) * GaitEase(Dt, .16f);
    }
    else DriftLong *= double(FMath::Exp(-Dt / .3f));
    const FVector Lasts = DriftLong * FMath::Clamp(FVector::DotProduct(Drift, DriftLong) / FMath::Max(1., DriftLong.SizeSquared()), 0., 1.);

    // He stands: where the two came down is as good a stance as that of the clip, and his weight goes to between them.
    const FVector Between = Rested > StepAfter ? ((Shoes[0].Keep + Shoes[1].Keep) * .5).GetClampedToMaxSize(SettleMost) : FVector::ZeroVector, BetweenPull = SettleRate + (Settled - Between) / double(SettleTakes);
    const double SettleLeft = FMath::Exp(-Dt / SettleTakes);
    Settled = Between + (Settled - Between + BetweenPull * double(Dt)) * SettleLeft;
    SettleRate = (SettleRate - BetweenPull * double(Dt / SettleTakes)) * SettleLeft;

    // The one that is too far off goes, as soon as the other one has him.
    int32 Goes = INDEX_NONE;
    float Worst = 1.f;
    for (int32 I = 0; I < 2; ++I)
    {
        const FShoe& S = Shoes[I];
        const FShoe& Other = Shoes[1 - I];
        if (!S.bDown) continue;
        const float Far = float(S.Keep.Size()), Wide = FMath::Abs(S.Turn), Off = float((S.Keep - Between).Size()), Rest = FMath::Sqrt(FMath::Square(Off / RestFrom) + FMath::Square(Wide / RestTurn));
        const float Miss = !bStill ? FMath::Max(Off / FarMost, Wide / FarTurn) : Rest > 1.f ? Rest + Far : 0.f;        // of two that stand too far apart the one that is out of place
        if (Miss <= Worst || !((Other.bDown && Other.Held > BearsAfter) || Far > FarUtmost || S.bOut)) continue;
        Worst = Miss;
        Goes = I;
    }
    if (Goes != INDEX_NONE)
    {
        FShoe& S = Shoes[Goes];
        S.From = S.Left = Shown(Goes, AtBall);
        S.Air = S.Top = S.Peak = 0.f;
        S.Hops = 1.f;
        S.TurnFrom = Soles[Goes].Points + S.Turn;
        S.bDown = S.bOut = false;
        S.Step = 0.f;
    }

    for (int32 I = 0; I < 2; ++I)
    {
        FShoe& S = Shoes[I];
        const FSole& Sole = Soles[I];
        const FVector Ground = Sole.At[AtBall];
        const float Least = FMath::Min3(Sole.Low[AtBall] - SoleHigh, Sole.Low[AtHeel], Sole.Low[AtTip]);        // its lowest place
        FVector Aim = FVector::ZeroVector;
        float High = 0.f;
        S.Air += Dt;
        if (S.Step >= 0.f && bUp[I]) S.Step = -1.f;        // the clip takes it along
        if (S.Step >= 0.f)
        {
            S.Step += Dt;
            const float Part = FMath::Clamp(S.Step / (bStill ? StepTakes : GoTakes), 0.f, 1.f), On = FMath::SmoothStep(GoRises, GoLands, Part);
            const FVector To = Ground + Lasts * double(GoAhead), Want = Flat(FMath::Lerp(S.From, To, double(On)) - Ground);
            S.Rate = ((Want - S.Keep) / Dt).GetClampedToMaxSize(SwingRate);
            S.Keep = Want;
            S.Turn = FMath::Clamp(FMath::FindDeltaAngleDegrees(Sole.Points, S.TurnFrom), -90.f, 90.f) * (1.f - On);
            High = (bStill ? StepLift : GoLift) * FMath::Sin(PI * Part);
            if (Part >= 1.f)
            {
                S.Step = -1.f;
                bOn[I][AtBall] = true;
            }
        }
        else if (!S.bDown)
        {
            Aim = (Lasts * double(.5f * Stance)).GetClampedToMaxSize(AimMost);
            const FVector Off = S.Keep - Aim, Pull = S.Rate + Off / double(SwingTakes);
            const double Left = FMath::Exp(-Dt / SwingTakes);
            if ((S.Loose += Dt) < LooseWaits) S.Keep = Flat(S.Anchor - Ground);
            else
            {
                S.Keep = Aim + (Off + Pull * double(Dt)) * Left;
                S.Rate = (S.Rate - Pull * double(Dt / SwingTakes)) * Left;
                S.Turn *= FMath::Exp(-Dt / TurnFades);
            }
            High = FMath::Min(KeepLiftMost, KeepLift * float((S.Keep - Aim).Size())) * (1.f - FMath::SmoothStep(LiftFrom, LiftTo, Least));
        }
        const bool bNear = (S.Keep - Aim).SizeSquared() < FMath::Square(LandNear);
        const FVector There = Shown(I, AtBall);
        const float Clear = SwingLow * FMath::SmoothStep(SwingSlow, SwingFast, Fast[I]), Hops = FMath::Max(Uneven, S.Hops) * (1.f - FMath::SmoothStep(HopRuns, HopFlies, float(Last.Size())));
        if (!S.bDown)
        {
            const float Quick = S.bSeen ? float(Flat(There - S.SpotShown[AtBall]).Size()) / Dt : 0.f, Went = float(Flat(There - S.Left).Size()) + Quick * HopSoon;
            S.Top = FMath::Max3(S.Top, Quick, HopTop);
            S.Peak = FMath::Max(S.Peak, Least);
            const float Hop = FMath::Min(HopMost * (1.f - FMath::Exp(-Went / HopAt)), FMath::Lerp(HopEven, HopMost, Uneven * FMath::Lerp(.3f, 1.f, FMath::SmoothStep(HopWalks, HopJogs, S.Top)))) * Hops;
            // Along the ground in the clip: down as it slows down. Up and down in the clip: a little more of the same.
            const float Along = Hop * FMath::SmoothStep(HopSlow, HopFast, Quick / S.Top) - FMath::Max(Least, Clear);
            const float More = (FMath::Min(Hop, HopEven) - S.Peak) * FMath::Clamp((Least - HopLow) / FMath::Max(S.Peak - HopLow, .1f), 0.f, 1.f);
            High = FMath::Max(High, FMath::Lerp(FMath::Max(0.f, Along), FMath::Max(0.f, More), FMath::SmoothStep(HopLow, HopOwn, S.Peak)));
        }
        const bool bSoon = Hops > 0.f && S.Air < HopTakes && Shoes[1 - I].bDown && S.Keep.SizeSquared() > FMath::Square(HopFar);        // one step, not three little ones
        S.bGone &= !bUp[I] && !bNear;
        if (!S.bDown && S.Step < 0.f && !S.bGone && !bSoon)
        {
            const int32 On = bOn[I][AtBall] ? int32(AtBall) : !bNear ? int32(INDEX_NONE) : bOn[I][AtHeel] ? int32(AtHeel) : bOn[I][AtTip] ? int32(AtTip) : int32(INDEX_NONE);
            if (On != INDEX_NONE)
            {
                // It came down some time between the last picture and this one, and that is where it stands.
                const float Over = On == AtBall ? SoleHigh : 0.f, Was = S.LowWas[On] - Over, Is = Sole.Low[On] - Over;
                const FVector At = Shown(I, On);
                Stands(I, On, FMath::Lerp(At, S.SpotShown[On], double(Was <= Touches ? 1.f : Is >= Touches ? 0.f : (Touches - Is) / (Was - Is))));
                S.Keep += Flat(S.Spot - At);
                S.Held = High = 0.f;
            }
        }
        // A blend of two clips may have it under the ground. How high one stands is not said here, but one that swings does so over it.
        S.Sunk += ((S.bDown ? 0.f : FMath::Max(0.f, Clear - Least)) - S.Sunk) * GaitEase(Dt, S.bDown ? .05f : .01f);
        S.Lift += FMath::Clamp(High - S.Lift, -HopDown * Dt, LiftRate * Dt);
        for (int32 Spot = 0; Spot < Spots; ++Spot)
        {
            S.SpotWas[Spot] = Sole.At[Spot];
            S.SpotShown[Spot] = Shown(I, Spot);
            S.LowWas[Spot] = Sole.Low[Spot];
        }
        S.Was = Ground;
        S.High = Sole.Low[AtBall];
        S.bSeen = true;
    }
}

/** For the layers after this one. */
void FPalmGaitPose::Tell(const FVector (&Ground)[2], const float (&Points)[2], const FVector& Hip, float Dt)
{
    Plan.bOn = bLock && Grip > 0.f;
    Plan.bStops = Plan.bOn && bStops;
    Plan.bTurns = Plan.bOn && bTurns;
    FVector At[2];
    float Has[2];
    for (int32 I = 0; I < 2; ++I)
    {
        const FShoe& S = Shoes[I];
        FPalmFootPlan::FShoe& Out = Plan.Shoes[I];
        const bool bHolds = Plan.bOn && S.bDown && S.Lift + S.Sunk < HopRests;
        Out.Holds = FMath::Min(Grip, FMath::Clamp(Out.Holds + (bHolds ? Dt / TakesHold : -Dt / LetsGo), 0.f, 1.f));
        At[I] = Ground[I] + S.Keep * double(Grip);
        Out.Ball = At[I];
        Out.Heading = float(FRotator::NormalizeAxis(Points[I] + S.Turn * Grip));
        Out.Frees = -1.f;
        Has[I] = Out.Holds;
    }
    // Of two that stand, the one he is over has more of him.
    const FVector Apart(At[1].X - At[0].X, At[1].Y - At[0].Y, 0.);
    const float Over = Apart.SizeSquared() > 64. ? float(FMath::Clamp(FVector::DotProduct(Hip - At[0], Apart) / Apart.SizeSquared(), .02, .98)) : .5f;
    const float Left = Has[0] * (1.f - Over), Right = Has[1] * Over, Whole = FMath::Max(Has[0], Has[1]) / FMath::Max(Left + Right, .001f);
    Plan.Shoes[0].Load += (Left * Whole - Plan.Shoes[0].Load) * GaitEase(Dt, LoadTakes);
    Plan.Shoes[1].Load += (Right * Whole - Plan.Shoes[1].Load) * GaitEase(Dt, LoadTakes);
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
        Settled = SettleRate = FVector::ZeroVector;
        Plan = FPalmFootPlan();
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
    FVector Toe[2], Target[2], Ground[2];
    FQuat Twist[2];
    FSole Soles[2];
    float Points[2], Low[2], Lift[2] = {0.f, 0.f}, Kept = 0.f;
    for (int32 I = 0; I < 2; ++I)
    {
        Upper[I] = Of(Thigh[I]);
        Knee[I] = Of(Calf[I]);
        Ankle[I] = Of(Foot[I]);
        Toe[I] = Of(Ball[I]).GetLocation();
        Ground[I] = World.TransformPosition(Toe[I]);
        const FVector Sole = World.TransformVectorNoScale(Toe[I] - Ankle[I].GetLocation());
        Points[I] = float(FMath::RadiansToDegrees(FMath::Atan2(Sole.Y, Sole.X)));
        Low[I] = float(Toe[I].Z * Scale);
        const FVector Places[Spots] = {Toe[I], Ankle[I].TransformPosition(HeelIn[I]), Of(Ball[I]).TransformPosition(TipIn[I])};
        for (int32 Spot = 0; Spot < Spots; ++Spot)
        {
            Soles[I].At[Spot] = World.TransformPosition(Places[Spot]);
            Soles[I].Low[Spot] = float(Places[Spot].Z * Scale);
        }
        Soles[I].Low[AtHeel] -= float(FMath::Abs(Ankle[I].TransformVectorNoScale(HeelSide[I]).Z) * Scale);        // it comes down on an edge
        const FVector Toes = World.TransformVectorNoScale(Of(Ball[I]).TransformVectorNoScale(ToesFore[I]));        // not the way from the ankle: who pushes off has that nearly upright, and it points anywhere
        Soles[I].Points = float(FMath::RadiansToDegrees(FMath::Atan2(Toes.Y, Toes.X)));
    }
    if (bLock && bMoves) Hold(Soles, Dt);
    else if (bMoves) Drag(Ground, Points, Low, Lift, Dt);
    const FVector Settles = bLock ? World.InverseTransformVector(Settled * double(Grip)) : FVector::ZeroVector;
    HipNow.AddToTranslation(Settles);
    for (int32 I = 0; I < 2; ++I)
    {
        const FShoe& S = Shoes[I];
        if (bLock) Lift[I] = S.Lift + S.Sunk;
        Twist[I] = FQuat(FVector::UpVector, FMath::DegreesToRadians(double(S.Turn * Grip)));
        const FVector Aim = Toe[I] + World.InverseTransformVector(S.Keep * double(Grip)) + FVector(0., 0., Lift[I] * Grip / Scale);
        Target[I] = Aim - Twist[I].RotateVector(Toe[I] - Ankle[I].GetLocation());        // the ball holds, the ankle goes round it
        Kept = FMath::Max(Kept, float(S.Keep.Size()) * Grip);
    }

    // What the leg that bears him cannot reach, the hip gives.
    double Extra = 0.;
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Joint = HipNow.TransformPosition(HipWas.InverseTransformPosition(Upper[I].GetLocation()));
        const double Whole = FVector::Dist(Upper[I].GetLocation(), Knee[I].GetLocation()) + FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        const double Most = FMath::Max(FVector::Dist(Upper[I].GetLocation(), Ankle[I].GetLocation()), double(bLock ? LegMost : ReachShare) * Whole);
        const double Stands = FMath::Sqrt(FMath::Max(0., Most * Most - FVector::DistSquared2D(Joint, Target[I])));
        if (Shoes[I].bDown) Extra = FMath::Max(Extra, Joint.Z - Target[I].Z - Stands);
    }
    Extra = bLock ? FMath::Min(Extra * HipShare, double(HipMost)) : FMath::Min(Extra, double(ReachMost));
    if (bMoves) Reach += (float(Extra) - Reach) * GaitEase(Dt, Extra > Reach ? .025f : .12f);
    HipNow.AddToTranslation(FVector(0., 0., -Reach));

    // And what is still missing then the heel gives: it comes up, and the ball stays where it is.
    FQuat Heel[2] = {FQuat::Identity, FQuat::Identity};
    for (int32 I = 0; I < 2 && bLock; ++I)
    {
        FShoe& S = Shoes[I];
        const FVector Joint = HipNow.TransformPosition(HipWas.InverseTransformPosition(Upper[I].GetLocation())), Arm = Twist[I].RotateVector(Ankle[I].GetLocation() - Toe[I]), At = Target[I] - Arm;
        const FVector Round = FVector::CrossProduct(FVector::UpVector, FVector(-Arm.X, -Arm.Y, 0.)).GetSafeNormal();
        const double Whole = FVector::Dist(Upper[I].GetLocation(), Knee[I].GetLocation()) + FVector::Dist(Knee[I].GetLocation(), Ankle[I].GetLocation());
        const double Own = FVector::Dist(Upper[I].GetLocation(), Ankle[I].GetLocation()), Spare = FMath::Max(0., LegMost * Whole - Own);
        const auto Far = [&](double Degrees) { return FVector::Dist(Joint, At + FQuat(Round, FMath::DegreesToRadians(Degrees)).RotateVector(Arm)); };
        const double Over = Far(0.) - Own;        // the longer the leg would have to be than in the clip, the higher the heel, long before the knee is straight
        double Needs = 0.;
        S.bOut = S.bDown && S.Pivot == AtHeel && Over > Spare;
        if (S.bDown && S.Pivot != AtHeel && Over > 0.)
        {
            const double Up = FMath::RadiansToDegrees(FMath::Atan2(Arm.Z, FMath::Max(.1, Arm.Size2D()))) - PeelFlat;        // the heel is up in the clip already
            const double Most = Own + (Spare > .01 ? Spare * (1. - FMath::Exp(-Over / Spare)) : 0.), Limit = FMath::Clamp(PeelMost - FMath::Max(0., Up), 0., double(S.Peel + PeelComes * Dt));
            double Less = 0., More = Limit;
            for (int32 Try = 0; Try < 12; ++Try) (Far(.5 * (Less + More)) > Most ? Less : More) = .5 * (Less + More);
            Needs = More;
            const double Out = Far(FMath::Clamp(PeelMost - FMath::Max(0., Up), 0., double(PeelMost)));
            S.bOut = Out + (S.Held > Dt ? FMath::Max(0., Out - double(S.Out)) / Dt * double(OutAhead) : 0.) > Own + Spare;
            S.Out = float(Out);
        }
        S.Peel = FMath::Max(float(Needs), S.Peel - PeelBack * Dt);
        if (S.Peel > 0.f)
        {
            Heel[I] = FQuat(Round, FMath::DegreesToRadians(double(S.Peel * Grip)));
            Target[I] = At + Heel[I].RotateVector(Arm);
        }
        if (const FVector Leg = Target[I] - Joint; Leg.Size() > Own + Spare) Target[I] = Joint + Leg.GetSafeNormal() * (Own + Spare);        // it comes off, toes last
    }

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

        const FQuat Sole = (Heel[I] * Twist[I] * Ankle[I].GetRotation()).GetNormalized();
        Upper[I] = Upper[I].GetRelativeTransform(HipWas) * HipNow;
        Knee[I] = Knee[I].GetRelativeTransform(HipWas) * HipNow;
        Ankle[I] = Ankle[I].GetRelativeTransform(HipWas) * HipNow;
        AnimationCore::SolveTwoBoneIK(Upper[I], Knee[I], Ankle[I], Upper[I].GetLocation() + Side * 1000., Target[I], false, 1., 1.);
        Ankle[I].SetRotation(Sole);
        Output.Pose[FCompactPoseBoneIndex(Thigh[I])] = Upper[I].GetRelativeTransform(HipNow);
        Output.Pose[FCompactPoseBoneIndex(Calf[I])] = Knee[I].GetRelativeTransform(Upper[I]);
        Output.Pose[FCompactPoseBoneIndex(Foot[I])] = Ankle[I].GetRelativeTransform(Knee[I]);
        if (bLock && Shoes[I].Peel > 0.f)        // the toes stay flat on the ground
        {
            FTransform& Toes = Output.Pose[FCompactPoseBoneIndex(Ball[I])];
            Toes.SetRotation((Sole.Inverse() * Twist[I] * Of(Ball[I]).GetRotation()).GetNormalized());
        }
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
    if (bMoves) Tell(Ground, Points, World.TransformPosition(HipNow.GetLocation()), Dt);
    Plan.HipGave = Settles - FVector(0., 0., Reach);
    for (int32 I = 0; I < 2; ++I) PalmGait::Held(I, Shoes[I].Step >= 0.f ? 2 : Shoes[I].bDown ? 1 : 0, float(Shoes[I].Keep.Size()), Low[I]);
    PalmGait::Told(float(Angle) * (Way.Y < 0. ? 1.f : 0.f), float(Angle) * (Way.Y < 0. ? 0.f : 1.f), Kept, Reach);
}
