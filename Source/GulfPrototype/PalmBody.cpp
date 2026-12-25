#include "PalmBody.h"
#include "Animation/AnimNodeBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GulfCharacter.h"
#include "HAL/IConsoleManager.h"
#include "PalmCityState.h"
#include "PalmPed.h"
#include "PalmPose.h"
#include "TwoBoneIK.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmBody(TEXT("palm.Body"), 1,
    TEXT("1: people near the lens breathe, shift their weight, move their fingers, turn their shoulders as they walk, bend their knees before a jump and after it, and keep their hands out of their thighs. 0: the clips alone, as before. At once."));
TAutoConsoleVariable<float> CVarPalmBodyMuch(TEXT("palm.Body.Much"), 1.f, TEXT("How much of the breath, the weight and the turning shoulders: 1 as it should be, 2 to see where it is."));

TAutoConsoleVariable<float> CVarPalmBodyEase(TEXT("palm.Body.Ease"), 8.f,
    TEXT("For so many seconds the player stands with nothing to do before he puts his hands on his hips or into his pockets, crosses his arms or puts one hand on the hip, by turns, until he moves. 0 = both arms hang, as before."));

constexpr float BodyLeg = 85.5f;                    // the centimetres below are for a leg of that length
constexpr float BodySway = 3.4f, BodyRoll = 3.8f;   // the hip goes aside, and its free side down (degrees)
constexpr float BodySquat = 15.f;                   // before a jump
constexpr float BodyThigh = 11.8f;                  // no palm comes nearer to the middle of a thigh
constexpr float BodyHang = 13.6f;                   // and none that hangs is further to the side of it, if the shoulder can help it

FQuat BodyLean(double Degrees) { return FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Degrees)); }          // forward; in the space of the mesh he looks along +Y. A hand that hangs goes back
FQuat BodyTilt(double Degrees) { return FQuat(FVector::YAxisVector, -FMath::DegreesToRadians(Degrees)); }          // his left side up
FQuat BodyTurn(double Degrees) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees)); }           // his left shoulder forward
float BodyRise(float From, float To, float X) { return FMath::SmoothStep(From, To, X); }
}

bool FPalmBody::JumpsFromTheKnees() { return CVarPalmBody.GetValueOnGameThread() != 0; }

void FPalmBody::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, const FPalmPoseAsk& Pose, bool bAims, bool bArmed, float Dt)
{
    const UCharacterMovementComponent* const Move = Owner ? Owner->GetCharacterMovement() : nullptr;
    const UWorld* const World = Owner ? Owner->GetWorld() : nullptr;
    if (!Mesh || !Move || !World) { bOn = false; return; }
    if (!bSeeded) { bSeeded = true; Chance.Initialize(int32(Owner->GetUniqueID())); Clock = Chance.FRandRange(0.f, 60.f); Breath = Chance.FRand(); }
    bPlayer = Owner->IsPlayerControlled();
    if ((LookIn -= Dt) <= 0.f)
    {
        const APlayerController* const Viewer = World->GetFirstPlayerController();
        const APlayerCameraManager* const Lens = Viewer ? Viewer->PlayerCameraManager.Get() : nullptr;
        const double Far = Lens ? FVector::Dist(Lens->GetCameraLocation(), Owner->GetActorLocation()) * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Lens->GetFOVAngle(), 5.f, 120.f)) * .5) / .839 : 1.e6;
        const bool bLate = PalmCity::Now(World).Late > .2f;         // the frames are late: only who fills the picture
        bNear = Far < (bLate ? 700. : 1300.);
        bClose = Far < (bLate ? 400. : 700.);
        LookIn = .3f;
    }
    const AGulfCharacter* const Hero = Cast<AGulfCharacter>(Owner);
    const APalmPed* const Ped = Cast<APalmPed>(Owner);
    const bool bSwims = Move->IsSwimming() || Move->IsFlying(), bDown = (Hero && Hero->IsDead()) || (Ped && !Ped->IsAvailable());
    bOn = CVarPalmBody.GetValueOnGameThread() != 0 && (bPlayer || bNear) && !bSwims && !bDown && !Mesh->IsSimulatingPhysics();
    if (!bOn && Whole <= 0.f) { Step = 0.f; return; }
    Step += Dt;
    Speed = float(Owner->GetVelocity().Size2D());
    const bool bWas = bGround;
    bGround = Move->IsMovingOnGround() || Move->MovementMode == MOVE_None;         // who was told to stand here stands on something
    if (!bGround) { Fall = FMath::Max(Fall, float(-Owner->GetVelocity().Z)); bFell = true; }
    else if (bFell && !bWas)
    {
        if (Fall > 190.f) Blow = FMath::Min(Fall, 1100.f);
        if (bPlayer && Fall > 190.f) UE_LOG(LogTemp, Display, TEXT("PALM_BODY lands down=%.0f on=%d"), Fall, bOn ? 1 : 0);
        Fall = 0.f;
        bFell = false;
    }
    bAimed = bAims || (Hero && Hero->IsAiming());
    bHolds = Hero ? Hero->GetEquippedSlot() > 0 || Hero->IsGrenadeInHand() : bArmed;
    const bool bBent = bBends;
    bBends = Hero && Hero->IsAboutToJump();
    if (bBends && !bBent) UE_LOG(LogTemp, Display, TEXT("PALM_BODY knees speed=%.0f"), Speed);
    bPosed = Pose.Kind != EPalmPose::None;
    bSits = PalmPose::Sits(Pose.Kind) || PalmPose::Frights(Pose.Kind);
    bStands = bGround && Speed < 12.f && !Owner->bIsCrouched && !bAimed && !bSits && !bBends;
    Puff = FMath::Clamp(Puff + (Speed > 430.f ? Dt / 7.f : Speed > 250.f ? Dt / 40.f : -Dt / 14.f), 0.f, 1.f);
}

FPalmPoseAsk& FPalmBody::Eases(const AGulfCharacter* Hero, FPalmPoseAsk& Asked, bool bLoops, float Dt)
{
    // Arms crossed and hands in the pockets only if they are well made (palm.Life.Hands): the lens stands right before him.
    static constexpr EPalmPose Ways[] = {EPalmPose::Hips, EPalmPose::Crossed, EPalmPose::Pockets, EPalmPose::OneHip}, Few[] = {EPalmPose::Hips, EPalmPose::OneHip};
    static const IConsoleVariable* const Hands = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Life.Hands"));
    const float After = CVarPalmBody.GetValueOnGameThread() != 0 ? CVarPalmBodyEase.GetValueOnGameThread() : 0.f;
    const UCharacterMovementComponent* const Move = Hero ? Hero->GetCharacterMovement() : nullptr;
    const FVector Was = EaseAt;
    if (Move) EaseAt = Hero->GetActorLocation();
    // Both hands free, on dry ground, nobody after him and no key pressed; and who has been put somewhere else has only just come there.
    const bool bNothing = After > 0.f && Move && Asked.Kind == EPalmPose::None && bLoops && Hero->IsPlayerControlled() && !Hero->IsDead() && !Hero->IsHidden() && Move->IsMovingOnGround()
        && Hero->GetVelocity().SizeSquared2D() < 64. && Move->GetCurrentAcceleration().IsNearlyZero(1.) && FVector::DistSquared2D(Was, EaseAt) < 900. && !Hero->bIsCrouched && !Hero->IsAboutToJump()
        && Hero->GetEquippedSlot() == 0 && !Hero->IsGrenadeInHand() && !Hero->IsAiming() && !Hero->IsWeaponWheelOpen() && !Hero->IsFirstPerson() && !Hero->IsBoardWalking() && !Hero->IsSwimmingNow()
        && Hero->GetWantedLevel() == 0;
    if (!bNothing)
    {
        Still = 0.f;
        EaseWay = 0;
        Ease.Kind = EPalmPose::None;
        return Asked;
    }
    Still += Dt;
    if (Ease.Kind == EPalmPose::None && Still > After)
    {
        // The metre he stands on says which way comes first, so that a scene filmed twice is the same twice.
        const int32 Metre = FMath::FloorToInt32(EaseAt.X * .01) + FMath::FloorToInt32(EaseAt.Y * .01);
        const uint32 Turn = uint32(Metre + EaseWay++ + 300000);
        Ease.Kind = Hands && Hands->GetInt() != 0 ? Ways[Turn % UE_ARRAY_COUNT(Ways)] : Few[Turn % UE_ARRAY_COUNT(Few)];
        Ease.Rush = .7f;            // he is in no hurry
        Still = 0.f;
        UE_LOG(LogTemp, Display, TEXT("PALM_BODY stands %s after=%.0f"), PalmPose::Name(Ease.Kind), After);
    }
    else if (Ease.Kind != EPalmPose::None && Still > 14.f + 3.f * (EaseWay % 3))
    {
        // The arms down for some seconds, and then another way.
        Ease.Kind = EPalmPose::None;
        Still = FMath::Max(0.f, After - 5.f);
    }
    return Ease;
}

void FPalmBody::FindBones(const FBoneContainer& Bones)
{
    static const FName Names[BoneNum] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"), TEXT("neck_01"), TEXT("neck_02"),
        TEXT("clavicle_l"), TEXT("clavicle_r"), TEXT("upperarm_l"), TEXT("upperarm_r"), TEXT("lowerarm_l"), TEXT("lowerarm_r"), TEXT("hand_l"), TEXT("hand_r"),
        TEXT("thigh_l"), TEXT("thigh_r"), TEXT("calf_l"), TEXT("calf_r"), TEXT("foot_l"), TEXT("foot_r")};
    static const FName Tips[2][4][2] =
    {
        {{TEXT("index_01_l"), TEXT("index_02_l")}, {TEXT("middle_01_l"), TEXT("middle_02_l")}, {TEXT("ring_01_l"), TEXT("ring_02_l")}, {TEXT("pinky_01_l"), TEXT("pinky_02_l")}},
        {{TEXT("index_01_r"), TEXT("index_02_r")}, {TEXT("middle_01_r"), TEXT("middle_02_r")}, {TEXT("ring_01_r"), TEXT("ring_02_r")}, {TEXT("pinky_01_r"), TEXT("pinky_02_r")}}
    };
    const auto Find = [&Bones](FName Name)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
        return Index == INDEX_NONE ? INDEX_NONE : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt();
    };
    Serial = Bones.GetSerialNumber();
    bBones = true;
    for (int32 I = 0; I < BoneNum; ++I) { Bone[I] = Find(Names[I]); bBones &= Bone[I] != INDEX_NONE; }
    for (int32 I = 0; I < 2; ++I) for (int32 F = 0; F < 4; ++F) for (int32 J = 0; J < 2; ++J) Finger[I][F][J] = Find(Tips[I][F][J]);
    if (!bBones) return;
    for (int32 I = 0; I < 2; ++I)
    {
        const FCompactPoseBoneIndex Thigh(Bone[ThighL + I]);
        FQuat Turn = Bones.GetRefPoseTransform(Thigh).GetRotation();
        for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(Thigh); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) Turn = Bones.GetRefPoseTransform(Up).GetRotation() * Turn;
        ThighFront[I] = Turn.UnrotateVector(FVector::YAxisVector);
    }
}

void FPalmBody::Evaluate(FPoseContext& Output)
{
    const float Dt = FMath::Min(Step, .1f);
    Step = 0.f;
    Moved[0] = Moved[1] = FVector::ZeroVector;
    if (!bOn && Whole <= 0.f) return;
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!bBones || Serial != Bones.GetSerialNumber()) FindBones(Bones);
    if (!bBones) return;

    if (Dt > UE_SMALL_NUMBER)
    {
        Whole = FMath::Clamp(Whole + (bOn ? Dt / .5f : -Dt / .25f), 0.f, 1.f);
        Posed = FMath::Clamp(Posed + (bPosed ? Dt : -Dt) / .4f, 0.f, 1.f);
        Hangs = bHolds ? 0.f : FMath::Clamp(Hangs + (bClose && Posed <= 0.f ? Dt : -Dt) / .3f, 0.f, 1.f);
        Clock += Dt;
        Breath += Dt * FMath::Lerp(.245f, .60f, Puff);
        Breath -= FMath::FloorToFloat(Breath);
        FMath::CriticallyDampedSmoothing(Stand, StandBy, bStands ? 1.f : 0.f, 0.f, Dt, bStands ? .45f : .12f);
        FMath::CriticallyDampedSmoothing(Go, GoBy, bGround && !bStands && !bAimed && !bSits ? BodyRise(40.f, 125.f, Speed) : 0.f, 0.f, Dt, .16f);
        // The weight stays on a leg for some seconds, and is over on the other in about one.
        if ((SideFor -= Dt) <= 0.f)
        {
            SideTo = Chance.FRandRange(.55f, 1.f) * (SideTo > 0.f ? -1.f : 1.f);
            SideFor = Chance.FRandRange(4.5f, 10.f);
        }
        FMath::CriticallyDampedSmoothing(Side, SideBy, SideTo * Stand, 0.f, Dt, Stand > .5f ? .55f : .2f);
        FMath::CriticallyDampedSmoothing(Bend, BendBy, bBends ? 1.f : 0.f, 0.f, Dt, bBends ? .034f : bGround ? .07f : .045f);
        if (bBends) ThrowFor = .17f;
        else ThrowFor = FMath::Max(0.f, ThrowFor - Dt);
        const bool bUp = !bBends && !bGround && ThrowFor > 0.f;
        Throw += ((bUp ? 1.f : 0.f) - Throw) * (1.f - FMath::Exp(-Dt / (bUp ? .05f : .19f)));
        if (Blow > 0.f)
        {
            // As deep as he came down fast. The clip for landing has some of it already, and one who runs on takes less.
            DropBy += Blow * (Speed > 180.f ? .24f : .34f);
            Blow = 0.f;
        }
        const float Stiff = 13.f, Pull = -Stiff * Stiff * Drop - 2.f * Stiff * DropBy;
        DropBy += Pull * Dt;
        Drop = FMath::Clamp(Drop + DropBy * Dt, 0.f, 17.f);
        if (Drop <= .01f && FMath::Abs(DropBy) < 1.f) Drop = DropBy = 0.f;
    }

    FCSPose<FCompactPose> Was;
    Was.InitPose(Output.Pose);
    const auto Old = [&Was, this](int32 B) { return Was.GetComponentSpaceTransform(FCompactPoseBoneIndex(Bone[B])); };
    // Turns a bone about the axes of the mesh, as if what is above it had not been turned.
    const auto Turn = [&](int32 At, const FQuat& By)
    {
        const FCompactPoseBoneIndex B(At), Parent = Bones.GetParentBoneIndex(B);
        const FQuat Base = Parent.IsValid() ? Was.GetComponentSpaceTransform(Parent).GetRotation() : FQuat::Identity;
        FTransform& Local = Output.Pose[B];
        Local.SetRotation((Base.Inverse() * By * Base * Local.GetRotation()).GetNormalized());
    };

    const double Much = FMath::Clamp(CVarPalmBodyMuch.GetValueOnAnyThread(), 0.f, 4.f) * Whole;
    const FTransform HipWas = Old(Hip), AnkleWas[2] = {Old(FootL), Old(FootR)};
    const double Leg = FVector::Dist(Old(ThighL).GetLocation(), Old(CalfL).GetLocation()) + FVector::Dist(Old(CalfL).GetLocation(), AnkleWas[0].GetLocation()), K = Leg / BodyLeg;

    // The breath: in for two fifths of it, out for the rest. The chest comes up and back, the shoulders with it.
    const double In = (Breath < .42f ? BodyRise(0.f, .42f, Breath) : 1.f - BodyRise(.42f, .96f, Breath)) - .45;
    const double Air = Much * In * FMath::Lerp(2.7, 4.8, double(Puff)) * (bAimed ? .4 : FMath::Lerp(1., .6, double(Posed)));
    const double Lift = Much * In * FMath::Lerp(3.6, 6.4, double(Puff)) * (bHolds ? 0. : FMath::Lerp(1., .3, double(Posed)));        // two hands on a gun, or on a wheel, are not to come apart

    // The weight. Some clips shift it themselves, by more than a hand: both at once and he staggers, so this is for those who would stand like a post.
    const double ClipSide = FMath::Abs(HipWas.GetLocation().X - (AnkleWas[0].GetLocation().X + AnkleWas[1].GetLocation().X) * .5) / K;
    Own = FMath::Max(Own * FMath::Exp(-Dt / 14.f), Stand > .9f ? float(ClipSide) : 0.f);
    const double Over = Side * Stand * Much * FMath::Lerp(1., .25, double(Posed)) * (1. - FMath::SmoothStep(2.4, 5., double(Own))), Roll = BodyRoll * Over;
    const double Down = Bend * BodySquat * Whole + Drop * Whole;

    // The legs in front of each other, and the shoulders the other way.
    const double Reach = (AnkleWas[0].GetLocation().Y - AnkleWas[1].GetLocation().Y) / ((52. + .055 * Speed) * K);
    if (Dt > UE_SMALL_NUMBER)
    {
        Swing = float(FMath::Clamp(Reach, -1.2, 1.2));
        Late += (Swing - Late) * (1.f - FMath::Exp(-Dt / .085f));
    }
    const double Turns = -Swing * Go * Much * (Speed > 420.f ? 6.4 : Speed > 230.f ? 6.0 : 5.2) * (bHolds ? .35 : 1.);
    const double Trail = FMath::Clamp(double(Swing - Late) * 11., -7., 7.) * Go * Much * (bHolds ? 0. : 1.);

    // A look about, very small and slow, that never repeats itself.
    const double Drift = FMath::PerlinNoise1D(Clock * .21f) * 1.6 * Much, Nods = FMath::PerlinNoise1D(Clock * .17f + 31.7f) * 1.2 * Much;
    const double Lean = 13. * Bend * Whole + .55 * Drop * Whole;

    const bool bLegs = (!bSits || Posed < 1.f) && (FMath::Abs(Over) > .004 || Down > .03);
    FTransform HipNow = HipWas;
    if (bLegs)
    {
        HipNow.SetTranslation(HipWas.GetLocation() + FVector(BodySway * Over, -.22 * Down, -Down - .45 * FMath::Abs(Over)) * K);
        HipNow.SetRotation((BodyTurn(1.8 * Over) * BodyTilt(Roll) * HipWas.GetRotation()).GetNormalized());
        const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone[Hip]));
        Output.Pose[FCompactPoseBoneIndex(Bone[Hip])] = HipNow.GetRelativeTransform(Above.IsValid() ? Was.GetComponentSpaceTransform(Above) : FTransform::Identity);
    }
    // Over a tilted hip the back bends the other way, and the shoulders end up a little lower on the side that carries.
    Turn(Bone[Spine1], BodyTilt(-Roll * .55) * BodyLean(Lean * .35));
    Turn(Bone[Spine2], BodyTilt(-Roll * .5) * BodyTurn(Turns * .30 - .9 * Over) * BodyLean(Lean * .35));
    Turn(Bone[Spine3], BodyTilt(-Roll * .4) * BodyTurn(Turns * .35 - .9 * Over) * BodyLean(Lean * .30 - Air * .42));
    Turn(Bone[Spine4], BodyTurn(Turns * .35) * BodyLean(-Air * .58));
    Turn(Bone[Neck1], BodyTilt(Roll * .25 + Drift * .2) * BodyTurn(-Turns * .5 + Drift * .5) * BodyLean(Air * .55 - Lean * .45 + Nods * .4));
    Turn(Bone[Neck2], BodyTilt(Roll * .2) * BodyTurn(-Turns * .4 + Drift * .5) * BodyLean(Air * .35 - Lean * .40 + Nods * .6));
    Turn(Bone[ClavL], BodyTilt(Lift));
    Turn(Bone[ClavR], BodyTilt(-Lift));
    if (const double Free = 1. - Posed; !bHolds && Free > 0.)
    {
        // Back with both arms while the knees bend, forward and up with the jump. In the walk the forearms come after.
        const double Back = Free * (27. * Bend * Whole + 5. * FMath::Min(1.f, Drop / 8.f) * Whole - 24. * Throw * Whole), Away = Free * (1.6 * Much * (Stand + Go) * .5 + Lift * .3);
        Turn(Bone[UpperL], BodyLean(Back) * BodyTilt(Away));
        Turn(Bone[UpperR], BodyLean(Back) * BodyTilt(-Away));
        Turn(Bone[LowerL], BodyLean(Free * (-Trail - 4. * Go * Much - 14. * Bend * Whole + FMath::PerlinNoise1D(Clock * .26f + 7.1f) * 2.4 * Stand * Much)));
        Turn(Bone[LowerR], BodyLean(Free * (Trail - 4. * Go * Much - 14. * Bend * Whole + FMath::PerlinNoise1D(Clock * .23f + 91.3f) * 2.4 * Stand * Much)));
    }

    // The legs give where the hip went. Every shoe stays where it was.
    if (bLegs)
        for (int32 I = 0; I < 2; ++I)
        {
            const FCompactPoseBoneIndex ThighBone(Bone[ThighL + I]), CalfBone(Bone[CalfL + I]), FootBone(Bone[FootL + I]);
            const FTransform UpperWas = Old(ThighL + I), KneeWas = Old(CalfL + I);
            FTransform Upper = Output.Pose[ThighBone] * HipNow, Knee = Output.Pose[CalfBone] * Upper, Ankle = Output.Pose[FootBone] * Knee;
            const FVector Joint = Upper.GetLocation(), To = AnkleWas[I].GetLocation();
            const double Long = FVector::Dist(Joint, Knee.GetLocation()) + FVector::Dist(Knee.GetLocation(), Ankle.GetLocation());
            const double Most = FMath::Max(FVector::Dist(UpperWas.GetLocation(), To), .988 * Long);
            FVector Way = To - Joint;
            if (Way.Size() > Most) Way *= Most / Way.Size();
            // The knee keeps its side. Nearly straight, it has none of its own, and goes where the thigh faces.
            const FVector Limb = (To - UpperWas.GetLocation()).GetSafeNormal();
            FVector Out = KneeWas.GetLocation() - (UpperWas.GetLocation() + To) * .5;
            Out -= Limb * FVector::DotProduct(Out, Limb);
            FVector Front = UpperWas.GetRotation().RotateVector(ThighFront[I]);
            Front = (Front - Limb * FVector::DotProduct(Front, Limb)).GetSafeNormal();
            const double Size = Out.Size(), Trust = Size < 5. && FVector::DotProduct(Out, Front) < 0. ? 0. : FMath::SmoothStep(1.5, 5., Size);
            FVector Pole = (Out.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal();
            if (Pole.IsNearlyZero()) Pole = FVector::YAxisVector;
            AnimationCore::SolveTwoBoneIK(Upper, Knee, Ankle, Joint + Pole * 1000., Joint + Way, false, 1., 1.);
            Ankle.SetRotation(AnkleWas[I].GetRotation());
            Output.Pose[ThighBone] = Upper.GetRelativeTransform(HipNow);
            Output.Pose[CalfBone] = Knee.GetRelativeTransform(Upper);
            Output.Pose[FootBone] = Ankle.GetRelativeTransform(Knee);
            Moved[I] = (Ankle.GetLocation() - HipNow.GetLocation()) - (To - HipWas.GetLocation());
        }

    if (Hangs <= 0.f) return;
    const double Ours = FMath::SmoothStep(0., 1., double(Hangs));
    FCSPose<FCompactPose> Now;
    Now.InitPose(Output.Pose);
    const auto New = [&Now, this](int32 B) { return Now.GetComponentSpaceTransform(FCompactPoseBoneIndex(Bone[B])); };
    for (int32 I = 0; I < 2; ++I)
    {
        const FTransform Hand = New(HandL + I);
        FVector Tip[4];
        bool bAll = true;
        for (int32 F = 0; F < 4; ++F)
        {
            if (Finger[I][F][0] == INDEX_NONE || Finger[I][F][1] == INDEX_NONE) { bAll = false; break; }
            Tip[F] = Now.GetComponentSpaceTransform(FCompactPoseBoneIndex(Finger[I][F][0])).GetLocation();
        }
        // Out of the thigh, by the shoulder: a hand that hangs in the trousers is the first thing one sees.
        const FVector Palm = bAll ? (Hand.GetLocation() + Tip[1]) * .5 : Hand.GetLocation(), Joint = New(UpperL + I).GetLocation(), From = New(ThighL + I).GetLocation(), To = New(CalfL + I).GetLocation();
        const FVector On = FMath::ClosestPointOnSegment(Palm, From, To), Away = Palm - On;
        const double Far = Away.Size(), Arm = FVector::Dist(Palm, Joint);
        const float Wants = Far < BodyThigh * K && Far > 1. && Arm > 20. ? float((BodyThigh * K - Far) / Arm) : 0.f;
        Off[I].X += (Wants - Off[I].X) * (Dt > 0.f ? 1.f - FMath::Exp(-Dt / .05f) : 0.f);
        // The clips hold the arms away from the body like a wrestler's, a palm eight centimetres further from the trousers than it hangs, and in the walk no less. Only to the side: forward and back
        // they swing. And only so far as there is room at this moment, for a swinging hand comes near the thigh by itself.
        const double Wide = (Palm.X - On.X) * (I ? -1. : 1.);
        const float Comes = Arm > 20. ? float(FMath::Clamp((Wide - BodyHang * K) / Arm, 0., FMath::Lerp(.08, .16, double(Go)))) * FMath::Min(1.f, Stand + .95f * Go) : 0.f;
        Off[I].Y += (Comes - Off[I].Y) * (Dt > 0.f ? 1.f - FMath::Exp(-Dt / .25f) : 0.f);
        const double Room = Arm > 20. ? FMath::Max((Wide - BodyThigh * K) / Arm, 0.) : 0.;
        FQuat Moves = BodyTilt(FMath::RadiansToDegrees(FMath::Min(double(Off[I].Y), Room)) * Whole * Ours * (I ? 1. : -1.));
        if (Off[I].X > .002f)
        {
            FVector Aside = Away.GetSafeNormal(1.e-4, FVector(I ? -1. : 1., 0., 0.));
            const FVector Axis = FVector::CrossProduct((Palm - Joint).GetSafeNormal(), Aside).GetSafeNormal();
            if (!Axis.IsNearlyZero()) Moves = FQuat(Axis, FMath::Min(double(Off[I].X), .22) * Whole * Ours) * Moves;
        }
        if (Off[I].X > .002f || Off[I].Y > .002f)
        {
            const FQuat Base = New(ClavL + I).GetRotation();
            FTransform& Local = Output.Pose[FCompactPoseBoneIndex(Bone[UpperL + I])];
            Local.SetRotation((Base.Inverse() * Moves * Base * Local.GetRotation()).GetNormalized());
        }
        if (!bAll) continue;
        // The fingers, each by itself, a little closed.
        const FVector Along = (Tip[1] - Hand.GetLocation()).GetSafeNormal(), Inward = FVector::CrossProduct(Tip[0] - Tip[3], Along).GetSafeNormal() * (I ? 1. : -1.), Knuckle = FVector::CrossProduct(Along, Inward).GetSafeNormal();
        if (Knuckle.IsNearlyZero()) continue;
        for (int32 F = 0; F < 4; ++F)
        {
            const double Curl = (3.5 + F * 1.1 + FMath::PerlinNoise1D(Clock * .33f + F * 5.3f + I * 41.f) * 9.) * Much * Ours;
            for (int32 J = 0; J < 2; ++J)
            {
                const FCompactPoseBoneIndex B(Finger[I][F][J]), Parent = Bones.GetParentBoneIndex(B);
                if (!Parent.IsValid()) continue;
                const FQuat Base = Now.GetComponentSpaceTransform(Parent).GetRotation();
                FTransform& Local = Output.Pose[B];
                Local.SetRotation((Base.Inverse() * FQuat(Knuckle, FMath::DegreesToRadians(Curl * (J ? 1.3 : 1.))) * Base * Local.GetRotation()).GetNormalized());
            }
        }
    }
}
