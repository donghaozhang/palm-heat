#include "PalmMotion.h"
#include "GulfCharacter.h"
#include "PalmRun2C.h"
#include "PalmRun2Seam.h"
#include "TwoBoneIK.h"
#include "PalmRun2B.h"
#include "PalmRun2SeamB.h"
#include "PalmRun2Game.h"
#include "PalmGait.h"
#include "PalmGaitPose.h"
#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "CustomBoneIndexArray.h"
#include "PalmLoco2B.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "PalmLoco2A.h"
#include "PalmCrouchPose.h"
#include "PalmFootGround.h"
#include "PalmLegEase.h"
#include "PalmTurnSteps.h"
#include "PalmBody.h"
#include "PalmGaze.h"

namespace
{
int32 GPalmMotionPlan = -1;
FAutoConsoleVariableRef CVarPalmMotionPlan(TEXT("palm.MotionPlan"), GPalmMotionPlan,
    TEXT("On-foot animation and speed plan: index into Plans of [/Script/GulfPrototype.PalmMotionLibrary] in DefaultGame.ini, ")
    TEXT("0 = the first one listed. -1 = the DefaultPlan named there."));

int32 GPalmFootSupport = -1;
FAutoConsoleVariableRef CVarPalmFootSupport(TEXT("palm.FootSupport"), GPalmFootSupport,
    TEXT("Corrections to the player's foot support, a bit mask: 1 plant only a foot that is nearly at rest, 2 the knee keeps its ")
    TEXT("direction under a straight leg, 4 never straighten a leg beyond the clip. 0 = as in build B7. -1 = FootSupport of the motion plan in force."));
int32 GPalmMotionLead = -1;
FAutoConsoleVariableRef CVarPalmMotionLead(TEXT("palm.MotionLead"), GPalmMotionLead,
    TEXT("Draft of the pack's transitions: 0 = no clip leads the capsule (starts, stops and turns as before the draft), ")
    TEXT("-1 or 1 = the leading clips of the motion plan in force are used."));

int32 GPalmMotionKeeps = 1;
FAutoConsoleVariableRef CVarPalmMotionKeeps(TEXT("palm.Motion.Keeps"), GPalmMotionKeeps,
    TEXT("1 = when his bones are counted anew while he moves (another level of detail of the same mesh), the blend between two clips, the sprint and the shoes ")
    TEXT("that stand go on. 0 = all of it is forgotten in that picture, as before: his arms and his trunk jump."));

int32 GPalmFootWave = 1;
FAutoConsoleVariableRef CVarPalmFootWave(TEXT("palm.FootWave"), GPalmFootWave,
    TEXT("Feet: 0 = none of the corrections of animation wave 1 (palm.FootSameFrame, palm.FootHold..., palm.FootLift, palm.FootPlantIncoming), ")
    TEXT("whatever their own variables say: the original foot placement. 1 = each by its own variable."));

int32 GPalmFootSameFrame = 0;
FAutoConsoleVariableRef CVarPalmFootSameFrame(TEXT("palm.FootSameFrame"), GPalmFootSameFrame,
    TEXT("Feet: 0 (default) = the play rate of a loop comes from the capsule speed of the frame before, as the driver saw it. ")
    TEXT("1 = from the capsule speed of the frame the pose is shown in, with the 0.075 s smoothing of the rate, 2 = following it at once. ")
    TEXT("1 and 2 change which entry the driver's search picks in some takes: the capsule's path is then not the product's."));
int32 GPalmFootHoldHandover = 1;
FAutoConsoleVariableRef CVarPalmFootHoldHandover(TEXT("palm.FootHoldHandover"), GPalmFootHoldHandover,
    TEXT("Feet: 1 = a shoe that stands keeps its place on the road when a leading clip hands over to its loop, until the loop lifts it."));
int32 GPalmFootHoldIdle = 1;
FAutoConsoleVariableRef CVarPalmFootHoldIdle(TEXT("palm.FootHoldIdle"), GPalmFootHoldIdle,
    TEXT("Feet: 1 = shoes that stand keep their place in the standing idle, through the blend into it and out of it into a start."));
int32 GPalmFootHoldEntry = 1;
FAutoConsoleVariableRef CVarPalmFootHoldEntry(TEXT("palm.FootHoldEntry"), GPalmFootHoldEntry,
    TEXT("Feet: 1 = a shoe that stands keeps its place where a leading clip comes in and while it leads, until the clip lifts it or has moved it away."));
int32 GPalmFootPlantIncoming = 1;
FAutoConsoleVariableRef CVarPalmFootPlantIncoming(TEXT("palm.FootPlantIncoming"), GPalmFootPlantIncoming,
    TEXT("Feet: 1 = while one loop is blended into another (Shift in a jog), the foot support pins no foot that the incoming loop itself still swings."));
int32 GPalmFootLift = 1;
FAutoConsoleVariableRef CVarPalmFootLift(TEXT("palm.FootLift"), GPalmFootLift,
    TEXT("Feet: 1 = a foot that travels low over the road under a leading clip, or after a hold let it go, is raised while it travels, ")
    TEXT("as long as the other shoe is on the road. 2 = also while the other foot is in the air (both feet can then be off the road)."));

int32 GPalmFootRepair = 2047;
FAutoConsoleVariableRef CVarPalmFootRepair(TEXT("palm.FootRepair"), GPalmFootRepair,
    TEXT("Feet, repairs of the holds (wave 1.1), a bit mask: 1 times in seconds whatever the frame rate, 2 the foot history is reset when the body is put ")
    TEXT("somewhere and let go at a change of plan, 4 the closing step of a stop is not taken for a stance, 8 a hold under a clip never straightens the knee ")
    TEXT("beyond the incoming pose, 16 a foot that leaves a hold repays at 30 cm/s, 32 the searches read the ankles as without palm.FootPlantIncoming, ")
    TEXT("64 no hold out of a moving weapon pose or crouch, 128 the raise of both feet is decided before either leg is solved, 256 the incoming guard ")
    TEXT("from its first frame and only between loops, 512 a hold is let go across a step or under the surface, 1024 a standing hold survives a change of plan. 0 = the holds of wave 1 as built."));

struct FPalmGait
{
    FName Keys[8];

    explicit FPalmGait(const TCHAR* Name)
    {
        const TCHAR* Directions[] = { TEXT("Forward"), TEXT("ForwardRight"), TEXT("Right"), TEXT("BackRight"),
            TEXT("Back"), TEXT("BackLeft"), TEXT("Left"), TEXT("ForwardLeft") };
        for (int32 I = 0; I < 8; ++I)
            Keys[I] = FName(FString::Printf(TEXT("%s.%s"), Name, Directions[I]));
    }
};
const FPalmGait Walk(TEXT("Walk")), Jog(TEXT("Jog")), CrouchWalk(TEXT("CrouchWalk")), SprintAround(TEXT("Sprint"));
const FName Idle(TEXT("Idle")), Idle2(TEXT("Idle2")), Idle3(TEXT("Idle3")), Sprint(TEXT("Sprint")), CrouchIdle(TEXT("CrouchIdle"));
const FName JumpStart(TEXT("JumpStart")), Fall(TEXT("Fall")), Land(TEXT("Land"));
const FName WalkStart(TEXT("WalkStart")), WalkStop(TEXT("WalkStop")), JogStart(TEXT("JogStart")), JogStop(TEXT("JogStop"));
const FName SprintStart(TEXT("SprintStart")), SprintStop(TEXT("SprintStop")), JogPivot(TEXT("JogPivot"));

struct FStrideProfile
{
    FName Name;
    int32 First;
    int32 Count;
    int32 Cycles;
};
#include "PalmStrideData.inl"

float MatchStride(const UAnimSequence& Sequence, const FVector (&Ankles)[2], const FVector (&Velocity)[2],
                  float Rate, float PreviousPhase)
{
    const FName Name = Sequence.GetFName();
    const FStrideProfile* Profile = nullptr;
    for (const auto& Item : RecordedStrides)
        if (Item.Name == Name) { Profile = &Item; break; }
    if (!Profile || Profile->Count < 3) return PreviousPhase;
    const int32 Count = Profile->Count;
    const int16 (*Rows)[6] = PalmStrideRows + Profile->First;
    const double Frequency = Count / FMath::Max(double(Sequence.GetPlayLength()), .01);
    double Best = TNumericLimits<double>::Max();
    int32 Selected = 0;
    for (int32 Sample = 0; Sample < Count; ++Sample)
    {
        const auto& At = Rows[Sample];
        const auto& Next = Rows[(Sample + 1) % Count];
        const auto& Prev = Rows[(Sample + Count - 1) % Count];
        double Cost = 0.;
        for (int32 Foot = 0; Foot < 2; ++Foot)
        {
            const int32 J = Foot * 3;
            const FVector Position = FVector(At[J], At[J+1], At[J+2]) * .5;
            const FVector Step(Next[J]-Prev[J],Next[J+1]-Prev[J+1],Next[J+2]-Prev[J+2]);
            const FVector Difference = Position - Ankles[Foot];
            const FVector VelocityError = (Step * (.25 * Frequency * Rate) - Velocity[Foot]).GetClampedToMaxSize(650.);
            Cost += Difference.SizeSquared() + .6 * Difference.Z * Difference.Z + .0009 * VelocityError.SizeSquared();
        }
        if (Cost < Best) { Best = Cost; Selected = Sample; }
    }
    return Selected / float(Count);
}

bool StrideVelocity(const UAnimSequence& Sequence, float Phase, float Rate, FVector (&Out)[2])
{
    const FName Name = Sequence.GetFName();
    const FStrideProfile* Profile = nullptr;
    for (const auto& Item : RecordedStrides)
        if (Item.Name == Name) { Profile = &Item; break; }
    if (!Profile || Profile->Count < 3) return false;
    if (Profile->First < 0 || Profile->First + Profile->Count > int32(UE_ARRAY_COUNT(PalmStrideRows))) return false;
    const int32 Count = Profile->Count;
    const int16 (*Rows)[6] = PalmStrideRows + Profile->First;
    const double Frequency = Count / FMath::Max(double(Sequence.GetPlayLength()), .01);
    const int32 Sample = ((FMath::RoundToInt32(Phase * Count) % Count) + Count) % Count;
    const auto& Next = Rows[(Sample + 1) % Count];
    const auto& Prev = Rows[(Sample + Count - 1) % Count];
    for (int32 Foot = 0; Foot < 2; ++Foot)
    {
        const int32 J = Foot * 3;
        Out[Foot] = FVector(Next[J]-Prev[J],Next[J+1]-Prev[J+1],Next[J+2]-Prev[J+2]) * (.25 * Frequency * Rate);
    }
    return true;
}

template <typename ExtraCost>
double MatchEntry(const UAnimSequence& Sequence, const FVector (&Ankles)[2], const FVector (&Velocity)[2],
                  float From, float To, float Rate, float& OutTime, ExtraCost&& Extra)
{
    OutTime = From;
    const FName Name = Sequence.GetFName();
    const FStrideProfile* Profile = nullptr;
    for (const auto& Item : RecordedStrides)
        if (Item.Name == Name) { Profile = &Item; break; }
    if (!Profile || Profile->Count < 3) return -1.;
    const int32 Count = Profile->Count;
    const int16 (*Rows)[6] = PalmStrideRows + Profile->First;
    const double PerSecond = Profile->Cycles == 0 ? 30. : Count / FMath::Max(double(Sequence.GetPlayLength()), .01);
    const int32 First = FMath::Clamp(FMath::CeilToInt32(From * PerSecond - .001), 0, Count - 1);
    const int32 Last = FMath::Clamp(FMath::FloorToInt32(To * PerSecond + .001), First, Count - 1);
    double Best = TNumericLimits<double>::Max();
    for (int32 Sample = First; Sample <= Last; ++Sample)
    {
        const int32 After = FMath::Min(Sample + 1, Count - 1), Before = FMath::Max(Sample - 1, 0);
        const auto& At = Rows[Sample];
        const auto& Next = Rows[After];
        const auto& Prev = Rows[Before];
        const double PerRow = .5 * PerSecond * Rate / FMath::Max(After - Before, 1);
        double Cost = Extra(float(Sample / PerSecond));
        for (int32 Foot = 0; Foot < 2; ++Foot)
        {
            const int32 J = Foot * 3;
            const FVector Position = FVector(At[J], At[J+1], At[J+2]) * .5;
            const FVector Step(Next[J]-Prev[J],Next[J+1]-Prev[J+1],Next[J+2]-Prev[J+2]);
            const FVector Difference = Position - Ankles[Foot];
            const FVector VelocityError = (Step * PerRow - Velocity[Foot]).GetClampedToMaxSize(650.);
            Cost += Difference.SizeSquared() + .6 * Difference.Z * Difference.Z + .0009 * VelocityError.SizeSquared();
        }
        if (Cost < Best) { Best = Cost; OutTime = float(Sample / PerSecond); }
    }
    return Best;
}

struct FPalmMirror
{
    TArray<FCompactPoseBoneIndex> MirrorBones;
    TCustomBoneIndexArray<FQuat, FCompactPoseBoneIndex> RefRotations;
    uint16 Serial = 0;
    bool bBuilt = false;

    void Build(const FBoneContainer& Bones)
    {
        const int32 Num = Bones.GetCompactPoseNumBones();
        const FReferenceSkeleton& Skeleton = Bones.GetReferenceSkeleton();
        MirrorBones.Reset(Num);
        RefRotations.SetNumUninitialized(Num);
        for (FCompactPoseBoneIndex Index(0); Index < Num; ++Index)
        {
            const FString Name = Skeleton.GetBoneName(Bones.MakeMeshPoseIndex(Index).GetInt()).ToString();
            FCompactPoseBoneIndex Partner = Index;
            const bool bLeft = Name.EndsWith(TEXT("_l"), ESearchCase::CaseSensitive), bRight = Name.EndsWith(TEXT("_r"), ESearchCase::CaseSensitive);
            if (bLeft || bRight)
            {
                const FString Other = Name.LeftChop(1) + (bLeft ? TEXT("r") : TEXT("l"));
                const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(FName(*Other));
                const FCompactPoseBoneIndex Found = Mesh != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh)) : FCompactPoseBoneIndex(INDEX_NONE);
                const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Index);
                if (Found.IsValid() && Parent.IsValid() && Bones.GetParentBoneIndex(Found) == MirrorBones[Parent.GetInt()]) Partner = Found;
            }
            MirrorBones.Add(Partner);
            const FQuat Local = Bones.GetRefPoseTransform(Index).GetRotation();
            RefRotations[Index] = Index.IsRootBone() ? Local : RefRotations[Bones.GetParentBoneIndex(Index)] * Local;
        }
        Serial = Bones.GetSerialNumber();
        bBuilt = true;
    }

    void Apply(FCompactPose& Pose)
    {
        const FBoneContainer& Bones = Pose.GetBoneContainer();
        if (!bBuilt || Serial != Bones.GetSerialNumber() || MirrorBones.Num() != Pose.GetNumBones()) Build(Bones);
        FAnimationRuntime::MirrorPose(Pose, EAxis::X, MirrorBones, RefRotations);
    }
};

struct FFootSupport
{
    bool bActive = false;
    bool bCanPlant = true;
    float Age = 0.f;
    float Weight = 0.f;
    FVector Anchor = FVector::ZeroVector;
    FVector PreviousToe = FVector::ZeroVector;
    bool bHasPrevious = false;
    float PivotReleaseAge = -1.f;
    FVector PivotReleaseAnchor = FVector::ZeroVector;
};

struct FGroundSupport
{
    FTransform MeshToWorld = FTransform::Identity;
    FVector Floor = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    float Speed = 0.f;
    bool bEnabled = false;
    bool bPivotClip = false;
    bool bWasPivotClip = false;
    bool bFemalePivotClip = false;
    bool bLiftAtTransfer = false;
    float PivotTime = -1.f;
    int32 FirstSupport = INDEX_NONE;
    bool bChangedSupport = false;
    FVector PivotAnchor = FVector::ZeroVector;
    bool bSprintStopClip = false;
    bool bWasSprintStop = false;

    bool bNoNewPlants = false;
    bool bHadNoNewPlants = false;

    bool bDropPlants = false;
    int32 BrakeFoot = INDEX_NONE;
    float BrakeTime = -1.f;
    FVector BrakeAnchor = FVector::ZeroVector;
    FFootSupport Feet[2];

    int32 Fix = 0;

    int32 Flags = 0;
    float Hold[2] = {0.f, 0.f};

    FVector HoldBy[2] = {FVector::ZeroVector, FVector::ZeroVector};

    FVector ThighFront[2] = {FVector::ZeroVector, FVector::ZeroVector};

    bool bIncomingGuard = false;
    float IncomingTravel[2] = {0.f, 0.f};

    bool bDropSwing[2] = {false, false};

    bool bGuardFix = false;

    void TakeInputs(const FGroundSupport& From)
    {
        MeshToWorld = From.MeshToWorld;
        Floor = From.Floor;
        Normal = From.Normal;
        Speed = From.Speed;
        bEnabled = From.bEnabled;
        bPivotClip = From.bPivotClip;
        bFemalePivotClip = From.bFemalePivotClip;
        bSprintStopClip = From.bSprintStopClip;
        bNoNewPlants = From.bNoNewPlants;
        bDropPlants = From.bDropPlants;
        Fix = From.Fix;
        bIncomingGuard = bGuardFix = false;
        bDropSwing[0] = bDropSwing[1] = false;
        IncomingTravel[0] = IncomingTravel[1] = 0.f;
    }

    void Reset()
    {
        Feet[0] = Feet[1] = FFootSupport();
        PivotTime = BrakeTime = -1.f;
        bWasPivotClip = bWasSprintStop = false;
        FirstSupport = BrakeFoot = INDEX_NONE;
        Flags = 0;
        Hold[0] = Hold[1] = 0.f;
        HoldBy[0] = HoldBy[1] = FVector::ZeroVector;

        bHadNoNewPlants = false;
    }

    static FVector FrontInThigh(const FBoneContainer& Bones, FCompactPoseBoneIndex Thigh)
    {
        FQuat Rotation = Bones.GetRefPoseTransform(Thigh).GetRotation();
        for (FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Thigh); Parent.IsValid(); Parent = Bones.GetParentBoneIndex(Parent))
            Rotation = Bones.GetRefPoseTransform(Parent).GetRotation() * Rotation;
        return Rotation.UnrotateVector(FVector::YAxisVector);
    }

    void LiftFromPivot(int32 Foot)
    {
        if (bLiftAtTransfer && Foot != INDEX_NONE)
        {
            Feet[Foot].PivotReleaseAge = 0.f;
            Feet[Foot].PivotReleaseAnchor = PivotAnchor;
        }
    }

    void Evaluate(FPoseContext& Output, float Dt)
    {
        if (!bEnabled || Dt <= UE_SMALL_NUMBER || Dt > .15f)
        {
            Reset();
            bDropPlants = false;
            bDropSwing[0] = bDropSwing[1] = false;
            return;
        }
        Flags = 0;
        Hold[0] = Hold[1] = 0.f;
        HoldBy[0] = HoldBy[1] = FVector::ZeroVector;

        if (bHadNoNewPlants && !bNoNewPlants) Feet[0].bCanPlant = Feet[1].bCanPlant = false;
        bHadNoNewPlants = bNoNewPlants;
        static const FName Balls[] = {TEXT("ball_l"), TEXT("ball_r")};
        const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
        FCSPose<FCompactPose> CS;
        CS.InitPose(Output.Pose);
        if (!bSprintStopClip)
        {
            BrakeTime = -1.f;
            BrakeFoot = INDEX_NONE;
        }
        else if (!bWasSprintStop)
        {
            BrakeTime = 0.f;
            BrakeFoot = INDEX_NONE;
        }
        else if (BrakeTime >= 0.f) BrakeTime += Dt;
        bWasSprintStop = bSprintStopClip;
        if (BrakeTime >= 0.f && BrakeTime < .15f && BrakeFoot == INDEX_NONE)
        {
            float BestHeight = 12.f;
            for (int32 I = 0; I < 2; ++I)
            {
                const int32 Index = Bones.GetPoseBoneIndexForBoneName(Balls[I]);
                if (Index == INDEX_NONE) continue;
                const auto Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
                if (!Bone.IsValid()) continue;
                const FVector Toe = MeshToWorld.TransformPosition(CS.GetComponentSpaceTransform(Bone).GetLocation());
                const float Height = FVector::DotProduct(Toe-Floor,Normal);
                if (Height < BestHeight)
                {
                    BrakeFoot = I;
                    BestHeight = Height;
                    BrakeAnchor = Feet[I].bActive ? Feet[I].Anchor : Toe;
                    BrakeAnchor += Normal * (4.f-FVector::DotProduct(BrakeAnchor-Floor,Normal));
                }
            }
        }
        constexpr float Transfer = .18f;
        constexpr float PivotEnd = 2.f * Transfer;
        if (bPivotClip && !bWasPivotClip)
        {
            PivotTime = 0.f;
            FirstSupport = INDEX_NONE;
            bChangedSupport = false;
            bLiftAtTransfer = bFemalePivotClip;
        }
        else if (PivotTime >= 0.f)
        {
            PivotTime += Dt;
            if (PivotTime >= PivotEnd)
            {
                if (bChangedSupport) LiftFromPivot(1 - FirstSupport);
                PivotTime = -1.f;
            }
        }
        bWasPivotClip = bPivotClip;
        const bool bPivot = PivotTime >= 0.f;
        if (bPivot && (FirstSupport == INDEX_NONE || (PivotTime >= Transfer && !bChangedSupport)))
        {
            FVector Toes[2];
            float Cost[2];
            for (int32 I = 0; I < 2; ++I)
            {
                const int32 Index = Bones.GetPoseBoneIndexForBoneName(Balls[I]);
                if (Index == INDEX_NONE) { PivotTime = -1.f; return; }
                const auto Sphere = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
                if (!Sphere.IsValid()) { PivotTime = -1.f; return; }
                Toes[I] = MeshToWorld.TransformPosition(CS.GetComponentSpaceTransform(Sphere).GetLocation());
                const float Height = FVector::DotProduct(Toes[I]-Floor,Normal);
                const float Drift = Feet[I].bHasPrevious ? FVector::Dist2D(Toes[I],Feet[I].PreviousToe) : 0.f;
                Cost[I] = Height + .6f * Drift - (Feet[I].bActive ? 4.f : 0.f);
            }
            if (FirstSupport == INDEX_NONE) FirstSupport = Cost[0] <= Cost[1] ? 0 : 1;
            else
            {
                LiftFromPivot(FirstSupport);
                bChangedSupport = true;
            }
            const int32 Side = bChangedSupport ? 1-FirstSupport : FirstSupport;
            PivotAnchor = Toes[Side] + Normal * (4.f-FVector::DotProduct(Toes[Side]-Floor,Normal));
        }
        for (int32 I=0; I<2; ++I)
        {
            const int32 Index = Bones.GetPoseBoneIndexForBoneName(Balls[I]);
            if (Index == INDEX_NONE) continue;
            const auto Ball = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
            if (!Ball.IsValid()) continue;
            const auto Foot = Bones.GetParentBoneIndex(Ball);
            const auto Calf = Bones.GetParentBoneIndex(Foot);
            const auto Thigh = Bones.GetParentBoneIndex(Calf);
            const auto Hip = Bones.GetParentBoneIndex(Thigh);
            if (!Hip.IsValid()) continue;
            FFootSupport& State = Feet[I];
            const FVector Toe = MeshToWorld.TransformPosition(CS.GetComponentSpaceTransform(Ball).GetLocation());
            const float Height = float(FVector::DotProduct(Toe - Floor, Normal));
            const float Vertical = State.bHasPrevious ? float(FVector::DotProduct(Toe - State.PreviousToe,Normal) / Dt) : 0.f;

            const float Travel = State.bHasPrevious ? float(FVector::VectorPlaneProject(Toe - State.PreviousToe,Normal).Size() / Dt) : 0.f;
            State.PreviousToe = Toe;
            State.bHasPrevious = true;
            if (Height > 11.f || Vertical > 90.f) State.bCanPlant = true;
            const float Limit = Speed > 460.f ? .19f : .28f;
            if (State.bActive && (bDropPlants || bDropSwing[I])) State.bActive = false;
            if (State.bActive)
            {
                State.Age += Dt;
                if (Height > 11.f || Vertical > 100.f || State.Age > Limit || FVector::DistSquared2D(Toe,State.Anchor) > FMath::Square(32.f))
                    State.bActive = false;

                else if (bNoNewPlants && FVector::DistSquared2D(Toe,State.Anchor) > FMath::Square(6.f))
                    State.bActive = false;
            }
            else if (State.Weight < .10f && State.bCanPlant && Height < 7.f && Height > -10.f && Vertical < 42.f && Speed > 9.f && !bNoNewPlants &&
                     !(bIncomingGuard && IncomingTravel[I] > FMath::Max(.9f * Speed, 120.f)) && !(bGuardFix && bDropSwing[I]))
            {

                if ((Fix & 1) && Travel > FMath::Max(1.5f * Speed, 150.f))
                    Flags |= 4 << I;
                else
                {
                    State.Anchor = Toe;
                    State.Age = 0.f;
                    State.bActive = true;
                    State.bCanPlant = false;
                }
            }
            const float Response = State.bActive ? 55.f : 24.f;
            State.Weight = FMath::Lerp(State.Weight,State.bActive ? 1.f : 0.f,1.f-FMath::Exp(-Dt*Response));
            if (State.bActive) Flags |= 1 << I;
            const bool bBrakeSupport = I == BrakeFoot && BrakeTime >= 0.f && BrakeTime < .43f;
            const bool bReleasingPivot = State.PivotReleaseAge >= 0.f;
            if (State.Weight < .01f && !bPivot && !bBrakeSupport && !bReleasingPivot) continue;
            FVector Correction = FVector::VectorPlaneProject(State.Anchor - Toe, Normal).GetClampedToMaxSize(21.f) * State.Weight;
            if (bPivot)
            {
                const bool bStance = I == (bChangedSupport ? 1-FirstSupport : FirstSupport);
                const float Step = FMath::Clamp((PivotTime - (bChangedSupport ? Transfer : 0.f))/Transfer,0.f,1.f);

                const float Off = bLiftAtTransfer && bStance ? 1.f : 1.f-FMath::SmoothStep(.82f,1.f,Step);
                const float Ease = FMath::SmoothStep(0.f,.12f,Step) * Off;
                if (bStance)
                    Correction = FMath::Lerp(Correction,(PivotAnchor-Toe).GetClampedToMaxSize(69.f),Ease);
                else
                {
                    const float Lift = 4.f + 20.f*FMath::Sin(PI*Step);
                    Correction = FMath::Lerp(Correction,Normal*FMath::Max(0.f,Lift-Height),Ease);
                }
            }
            if (bReleasingPivot)
            {
                constexpr float ReleaseDuration = .18f;
                const float Phase = FMath::Clamp(State.PivotReleaseAge / ReleaseDuration,0.f,1.f);
                const float Advance = FMath::SmoothStep(.14f,1.f,Phase);
                const FVector ReleaseTarget = FMath::Lerp(State.PivotReleaseAnchor,Toe+Correction,Advance)
                    + Normal * (16.f*FMath::Sin(PI*Phase));
                Correction = (ReleaseTarget-Toe).GetClampedToMaxSize(95.f);
                State.PivotReleaseAge += Dt;
                if (State.PivotReleaseAge > ReleaseDuration) State.PivotReleaseAge = -1.f;
            }
            if (bBrakeSupport)
            {

                const float Release = FMath::SmoothStep(.22f,.43f,BrakeTime);
                const FVector Recovering = Toe + Normal * (10.f*FMath::Sin(PI*Release));
                const FVector TargetToe = FMath::Lerp(BrakeAnchor,Recovering,Release);
                const float Load = FMath::SmoothStep(0.f,.035f,BrakeTime);
                Correction = FMath::Lerp(Correction,(TargetToe-Toe).GetClampedToMaxSize(95.f),Load);
            }
            FTransform Upper = CS.GetComponentSpaceTransform(Thigh);
            FTransform Knee = CS.GetComponentSpaceTransform(Calf);
            FTransform Ankle = CS.GetComponentSpaceTransform(Foot);
            const FVector HipJoint = Upper.GetLocation(), Shown = Ankle.GetLocation();
            FVector Target = Shown + MeshToWorld.InverseTransformVector(Correction);

            const bool bPlain = !bPivot && !bBrakeSupport && !bReleasingPivot;
            if ((Fix & 4) && bPlain)
            {

                const double Leg = FVector::Dist(HipJoint, Knee.GetLocation()) + FVector::Dist(Knee.GetLocation(), Shown);
                const double Most = FMath::Max(FVector::Dist(HipJoint, Shown), .985 * Leg);
                const FVector Reach = Target - HipJoint;
                const double Wanted = Reach.Size();
                if (Wanted > Most)
                {
                    Target = HipJoint + Reach * (Most / Wanted);
                    if (State.bActive && Wanted > Leg + 2.)
                    {
                        State.bActive = false;
                        Flags |= 16 << I;
                    }
                }
            }
            FVector Pole = Knee.GetLocation() + (Knee.GetLocation()-(HipJoint+Shown)*.5) * 2.;
            if ((Fix & 2) && bPlain)
            {

                const FVector Line = (Shown - HipJoint).GetSafeNormal();
                FVector Bend = Knee.GetLocation() - (HipJoint + Shown) * .5;
                Bend -= Line * FVector::DotProduct(Bend, Line);
                if (ThighFront[I].IsNearlyZero()) ThighFront[I] = FrontInThigh(Bones, Thigh);
                FVector Front = Upper.GetRotation().RotateVector(ThighFront[I]);
                Front = (Front - Line * FVector::DotProduct(Front, Line)).GetSafeNormal();
                const double Size = Bend.Size();
                double Trust = FMath::SmoothStep(1.5, 5., Size);
                if (Size < 5. && FVector::DotProduct(Bend, Front) < 0.) Trust = 0.;
                FVector Direction = (Bend.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal();
                if (Direction.IsNearlyZero()) Direction = Front.IsNearlyZero() ? FVector::YAxisVector : Front;
                if (Trust < .5) Flags |= 64 << I;
                Pole = HipJoint + Direction * 1000.;
            }
            AnimationCore::SolveTwoBoneIK(Upper,Knee,Ankle,Pole,Target,false,1.,1.);
            Hold[I] = float(FVector::Dist(Ankle.GetLocation(), Shown));
            HoldBy[I] = Ankle.GetLocation() - Shown;
            Output.Pose[Thigh] = Upper.GetRelativeTransform(CS.GetComponentSpaceTransform(Hip));
            Output.Pose[Calf] = Knee.GetRelativeTransform(Upper);
            Output.Pose[Foot] = Ankle.GetRelativeTransform(Knee);
        }
        bDropPlants = false;
        bDropSwing[0] = bDropSwing[1] = false;
    }
};

struct FFootHold
{
    bool bOn = false;
    bool bLetGo = false;
    float Ease = 0.f;
    float LetGoSeconds = .1f;
    float Loop = 0.f;
    FVector Anchor = FVector::ZeroVector;
    FVector Gone = FVector::ZeroVector;

    FVector Shown = FVector::ZeroVector;
    float ShownHeight = 0.f, ShownSpeed = 0.f;
    bool bHasShown = false;

    FVector Pose = FVector::ZeroVector;
    bool bHasPose = false;
    float Lift = 0.f;

    FVector Heading = FVector::ZeroVector;
    float Twist = 0.f;

    float Turned = 0.f;
    FVector RawAt = FVector::ZeroVector;
    bool bHasRaw = false;
    float FloorAt = 0.f;
    FVector NormalAt = FVector::UpVector;
};

struct FFootHolds
{

    FTransform MeshToWorld = FTransform::Identity;
    FVector Floor = FVector::ZeroVector;
    FVector Normal = FVector::UpVector;
    bool bGround = false;
    int32 Wave = 0;
    int32 Repair = 0;
    bool bLead = false, bGait = false, bStand = false;
    bool bPlain = false;
    bool bLeadStep = false;
    FVector LeadStep = FVector::ZeroVector;

    bool bRelease = false;

    bool bRaw = false;
    bool bRawSame = false;
    FVector Raw[2] = {FVector::ZeroVector, FVector::ZeroVector};

    FFootHold Feet[2];
    bool bWasLead = false;
    bool bHasPlace = false;
    FVector Place = FVector::ZeroVector;
    FVector ThighFront[2] = {FVector::ZeroVector, FVector::ZeroVector};

    int32 Flags = 0;
    float Held[2] = {0.f, 0.f};
    float Lifted[2] = {0.f, 0.f};

    FVector Moved[2] = {FVector::ZeroVector, FVector::ZeroVector};

    void Reset()
    {
        Feet[0] = Feet[1] = FFootHold();
        bWasLead = bHasPlace = false;
        Flags = 0;
        Held[0] = Held[1] = Lifted[0] = Lifted[1] = 0.f;
        Moved[0] = Moved[1] = FVector::ZeroVector;
    }

    bool Jumped(float Dt) const
    {
        return bHasPlace && FVector::DistSquared(MeshToWorld.GetLocation(), Place) > FMath::Square(50. + 1000. * FMath::Clamp(double(Dt), 0., .5));
    }

    static void LetGo(FFootHold& H, const FVector& Offset, float Dt, bool bOnRoad, bool bSeconds)
    {
        H.bLetGo = true;
        H.Ease = 1.f;
        H.Gone = Offset;

        const float Least = bSeconds ? .10000001f : FMath::Max(.1f, 3.f * Dt);
        if (bOnRoad)
        {
            H.LetGoSeconds = Least;
            return;
        }

        H.LetGoSeconds = FMath::Clamp(.1f + float(Offset.Size()) / 35.f, Least, .32f);
    }

    struct FLeg
    {
        FCompactPoseBoneIndex Ball{INDEX_NONE}, Foot{INDEX_NONE}, Calf{INDEX_NONE}, Thigh{INDEX_NONE}, Hip{INDEX_NONE};
    };

    static bool FindLeg(const FBoneContainer& Bones, int32 I, FLeg& Out)
    {
        static const FName Balls[] = {TEXT("ball_l"), TEXT("ball_r")};
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(Balls[I]);
        if (Index == INDEX_NONE) return false;
        Out.Ball = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
        if (!Out.Ball.IsValid()) return false;
        Out.Foot = Bones.GetParentBoneIndex(Out.Ball);
        if (!Out.Foot.IsValid()) return false;
        Out.Calf = Bones.GetParentBoneIndex(Out.Foot);
        if (!Out.Calf.IsValid()) return false;
        Out.Thigh = Bones.GetParentBoneIndex(Out.Calf);
        if (!Out.Thigh.IsValid()) return false;
        Out.Hip = Bones.GetParentBoneIndex(Out.Thigh);
        return Out.Hip.IsValid();
    }

    FVector SolveLeg(FPoseContext& Output, FCSPose<FCompactPose>& CS, const FBoneContainer& Bones, int32 I, const FLeg& Leg, const FVector& Target, float Turned)
    {
        FTransform Upper = CS.GetComponentSpaceTransform(Leg.Thigh);
        FTransform Knee = CS.GetComponentSpaceTransform(Leg.Calf);
        FTransform Ankle = CS.GetComponentSpaceTransform(Leg.Foot);
        const FVector HipJoint = Upper.GetLocation(), Was = Ankle.GetLocation();
        const FVector Line = (Was - HipJoint).GetSafeNormal();
        FVector Bend = Knee.GetLocation() - (HipJoint + Was) * .5;
        Bend -= Line * FVector::DotProduct(Bend, Line);
        if (ThighFront[I].IsNearlyZero()) ThighFront[I] = FGroundSupport::FrontInThigh(Bones, Leg.Thigh);
        FVector Front = Upper.GetRotation().RotateVector(ThighFront[I]);
        Front = (Front - Line * FVector::DotProduct(Front, Line)).GetSafeNormal();
        const double Size = Bend.Size();
        double Trust = FMath::SmoothStep(1.5, 5., Size);
        if (Size < 5. && FVector::DotProduct(Bend, Front) < 0.) Trust = 0.;
        FVector Direction = (Bend.GetSafeNormal() * Trust + Front * (1. - Trust)).GetSafeNormal();
        if (Direction.IsNearlyZero()) Direction = Front.IsNearlyZero() ? FVector::YAxisVector : Front;
        AnimationCore::SolveTwoBoneIK(Upper, Knee, Ankle, HipJoint + Direction * 1000., Target, false, 1., 1.);
        if (FMath::Abs(Turned) > .001f)
            Ankle.SetRotation(FQuat(MeshToWorld.InverseTransformVector(Normal).GetSafeNormal(), Turned) * Ankle.GetRotation());
        Output.Pose[Leg.Thigh] = Upper.GetRelativeTransform(CS.GetComponentSpaceTransform(Leg.Hip));
        Output.Pose[Leg.Calf] = Knee.GetRelativeTransform(Upper);
        Output.Pose[Leg.Foot] = Ankle.GetRelativeTransform(Knee);
        return Ankle.GetLocation() - Was;
    }

    void Evaluate(FPoseContext& Output, float Dt, bool bBlendBegan)
    {

        const bool bSeconds = (Repair & 1) != 0, bClosing = (Repair & 4) != 0, bKnee = (Repair & 8) != 0, bRepay = (Repair & 16) != 0;
        const bool bBothFirst = (Repair & 128) != 0, bSurface = (Repair & 512) != 0;

        const bool bLive = bGround && (Wave & (4 | 8 | 16 | 32)) != 0;
        const bool bNothing = !bLive && !Feet[0].bOn && !Feet[1].bOn && Feet[0].Lift < .01f && Feet[1].Lift < .01f;

        if (!FMath::IsFinite(Dt) || bNothing || (!bSeconds && (Dt <= UE_SMALL_NUMBER || Dt > .15f)))
        {
            Flags = 0;
            Reset();
            bRelease = false;
            return;
        }
        const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
        FCSPose<FCompactPose> CS;
        CS.InitPose(Output.Pose);
        if (Dt <= UE_SMALL_NUMBER)
        {

            for (int32 I = 0; I < 2; ++I)
            {
                FLeg Leg;
                if ((Moved[I].IsNearlyZero(.001) && FMath::Abs(Feet[I].Turned) <= .001f) || !FindLeg(Bones, I, Leg)) continue;
                SolveLeg(Output, CS, Bones, I, Leg, CS.GetComponentSpaceTransform(Leg.Foot).GetLocation() + Moved[I], Feet[I].Turned);
            }
            return;
        }
        Flags = 0;
        Held[0] = Held[1] = Lifted[0] = Lifted[1] = 0.f;
        Moved[0] = Moved[1] = FVector::ZeroVector;

        const bool bLong = Dt > .15f;
        constexpr float StandHigh = 6.8f;
        constexpr float StandFast = 45.f;
        constexpr float Far = 16.f;

        const bool bLoopShown = (Repair & 64) ? bPlain : bGait;
        const bool bCut = bRelease && !((Repair & 1024) && bStand);
        bRelease = false;
        if (bCut) bWasLead = false;
        const bool bHoldLead = bLive && bLead && (Wave & 16);
        const bool bHoldStand = bLive && bStand && (Wave & 8);
        const bool bEntry = bBlendBegan && bHoldLead;
        const bool bHandOver = bLive && bBlendBegan && bWasLead && !bLead && bLoopShown && (Wave & 4);
        const bool bToStand = bBlendBegan && bHoldStand;

        const FVector Here = MeshToWorld.GetLocation();
        FVector Beyond = FVector::ZeroVector;
        if (bLead && bLeadStep && bHasPlace) Beyond = FVector::VectorPlaneProject(Here - Place - LeadStep, Normal);
        Place = Here;
        bHasPlace = true;
        const float FloorNow = float(FVector::DotProduct(Floor, Normal));

        struct FStep
        {
            bool bValid = false;
            FLeg Leg;
            FVector Toe = FVector::ZeroVector, Offset = FVector::ZeroVector, Correction = FVector::ZeroVector;
            float Height = 0.f, Rise = 0.f, Weight = 0.f, Travel = 0.f, Clear = 0.f;
            bool bBegin = false, bOtherDown = false;
        } Steps[2];

        for (int32 I = 0; I < 2; ++I)
        {
            FFootHold& H = Feet[I];
            FStep& S = Steps[I];
            if (!FindLeg(Bones, I, S.Leg)) { H = FFootHold(); continue; }
            S.bValid = true;

            const FVector Toe = MeshToWorld.TransformPosition(CS.GetComponentSpaceTransform(S.Leg.Ball).GetLocation());
            const float Height = float(FVector::DotProduct(Toe - Floor, Normal));
            const bool bStep = H.bHasPose && !bLong;
            const FVector PoseStep = bStep ? Toe - H.Pose : FVector::ZeroVector;
            const float Rise = float(FVector::DotProduct(PoseStep, Normal) / Dt);

            const float Meant = bStep ? float(FVector::VectorPlaneProject(PoseStep - Beyond, Normal).Size() / Dt) : 0.f;

            const FVector ShownBy = H.bHasShown && H.bHasPose ? FVector::VectorPlaneProject(H.Shown - H.Pose, Normal) : FVector::ZeroVector;

            const FVector ToeSoon = bSeconds && bStep ? H.Pose + PoseStep * double((1.f / 30.f) / Dt) : Toe;
            H.Pose = Toe;
            H.bHasPose = true;

            const FVector RawNow = bRaw ? MeshToWorld.TransformPosition(Raw[I]) : FVector::ZeroVector;
            const float RawMeant = bRaw && H.bHasRaw && bRawSame && !bBlendBegan && !bLong
                ? float(FVector::VectorPlaneProject(RawNow - H.RawAt - Beyond, Normal).Size() / Dt) : -1.f;
            H.RawAt = RawNow;
            H.bHasRaw = bRaw;

            const bool bStays = !bRaw || FVector::VectorPlaneProject(RawNow - H.Shown, Normal).SizeSquared() < FMath::Square(12.);

            if ((!H.bOn || H.bLetGo) && !bLong && !bCut)
            {

                const bool bLow = H.bHasShown && H.ShownHeight < StandHigh && (!bSurface || H.ShownHeight > -3.f);
                const bool bStood = bLow && H.ShownSpeed < StandFast;

                bool bThere = bLow && FVector::VectorPlaneProject(ToeSoon - H.Shown, Normal).SizeSquared() < FMath::Square(H.bLetGo ? 3. : 6.);

                if (bRepay && H.bLetGo) bThere = bLow && H.ShownSpeed < StandFast && H.Gone.SizeSquared() < FMath::Square(6.);

                const bool bClipStands = !bClosing || (bStays && RawMeant < StandFast);
                if ((((bEntry && bStays) || bHandOver || bToStand) && bStood && !H.bLetGo) ||
                    (((bHoldLead && bClipStands) || bHoldStand) && bThere && Height < StandHigh && Meant < StandFast && Rise < 30.f && H.Lift < .5f))
                {
                    H.bOn = true;
                    H.bLetGo = false;
                    H.Ease = 1.f;
                    H.Loop = 0.f;
                    H.Anchor = H.Shown;
                    H.FloorAt = FloorNow;
                    H.NormalAt = Normal;
                }
            }

            FVector Offset = FVector::ZeroVector;
            if (H.bOn)
            {
                Offset = FVector::VectorPlaneProject(H.Anchor - Toe, Normal);
                H.Loop = bLoopShown && !bLead ? H.Loop + Dt : 0.f;
                if (!H.bLetGo && Offset.SizeSquared() > FMath::Square(60.))
                {

                    H.bOn = H.bLetGo = false;
                    H.Ease = 0.f;
                    Offset = FVector::ZeroVector;
                }
                else if (!H.bLetGo)
                {

                    const bool bLifted = Height > StandHigh || (Rise > 60.f && Height > 5.5f) || (Rise > 18.f && Meant > 60.f);
                    bool bMoved = Meant > 170.f || Offset.SizeSquared() > FMath::Square(Far);

                    if (bClosing && bLead && (RawMeant > 60.f || (bEntry && !bStays))) bMoved = true;

                    if (bSurface && (FMath::Abs(FloorNow - H.FloorAt) > 4.f || FVector::DotProduct(Normal, H.NormalAt) < .99 || Height < -3.f)) bMoved = true;
                    const bool bHome = bLive && !bCut && (bLead ? (Wave & (8 | 16)) != 0 : bStand ? (Wave & 8) != 0 : bLoopShown && (Wave & 4) && H.Loop < .5f);

                    const FVector Left = bRepay ? ShownBy : Offset;
                    if (bLifted || !bHome) LetGo(H, Left, Dt, false, bSeconds);
                    else if (bMoved) LetGo(H, Left, Dt, true, bSeconds);
                }
                if (H.bLetGo)
                {
                    if (bRepay)
                    {

                        const float Rate = !bLive || Meant >= StandFast ? 30.f : H.Gone.SizeSquared() > FMath::Square(6.) ? 120.f : 0.f;
                        H.Gone = FMath::VInterpConstantTo(H.Gone, FVector::ZeroVector, Dt, Rate);
                        if (H.Gone.SizeSquared() < FMath::Square(.05))
                        {
                            H.bOn = H.bLetGo = false;
                            H.Ease = 0.f;
                        }
                    }
                    else
                    {
                        H.Ease -= Dt / H.LetGoSeconds;
                        if (H.Ease <= 0.f)
                        {
                            H.bOn = H.bLetGo = false;
                            H.Ease = 0.f;
                        }
                    }
                }
            }

            const float Weight = !H.bOn ? 0.f : !H.bLetGo || bRepay ? 1.f : .5f * H.Ease * H.Ease + .5f * float(FMath::SmoothStep(0.f, 1.f, H.Ease));
            const FVector Correction = !H.bOn ? FVector::ZeroVector : H.bLetGo ? H.Gone * Weight : Offset;

            S.Toe = Toe;
            S.Height = Height;
            S.Rise = Rise;
            S.Offset = Offset;
            S.Weight = Weight;
            S.Correction = Correction;

            S.Travel = H.bHasShown && !bLong ? float(FVector::VectorPlaneProject(Toe + Correction - H.Shown - Beyond, Normal).Size() / Dt) : 0.f;
            S.bBegin = H.Lift > .01f || (S.Travel >= H.ShownSpeed - (bSeconds ? 450.f * Dt : 15.f) && (Rise > -60.f || S.Travel > 300.f));

            S.Clear = 4.6f + 3.5f * FMath::Clamp((S.Travel - StandFast) / 120.f, 0.f, 1.f);
        }

        if (bBothFirst)
        {
            bool bWants[2] = {false, false};
            for (int32 I = 0; I < 2; ++I)
            {
                const FFootHold& H = Feet[I];
                const FFootHold& Other = Feet[1 - I];
                Steps[I].bOtherDown = (Wave & 128) || (Steps[1 - I].bValid && Steps[1 - I].Height < StandHigh && Other.Lift < .5f);
                bWants[I] = Steps[I].bValid && bLive && (Wave & 32) && (bLead || H.bLetGo) && !(H.bOn && !H.bLetGo) &&
                            Steps[I].bBegin && Steps[I].Travel > StandFast && Steps[I].Clear > Steps[I].Height;
            }

            if (!(Wave & 128) && bWants[0] && bWants[1] && Steps[0].bOtherDown && Steps[1].bOtherDown)
            {
                const int32 Keeps = Feet[0].Lift != Feet[1].Lift ? (Feet[0].Lift > Feet[1].Lift ? 0 : 1) : (Steps[0].Travel >= Steps[1].Travel ? 0 : 1);
                Steps[1 - Keeps].bOtherDown = false;
            }
        }

        for (int32 I = 0; I < 2; ++I)
        {
            FStep& S = Steps[I];
            if (!S.bValid) continue;
            FFootHold& H = Feet[I];
            const FLeg& Leg = S.Leg;
            const FVector Toe = S.Toe, Offset = S.Offset;
            const float Height = S.Height, Weight = S.Weight;
            FVector Correction = S.Correction;
            {
                if (!bBothFirst)
                {
                    const FFootHold& Other = Feet[1 - I];
                    S.bOtherDown = (Wave & 128) || (Other.bHasShown && Other.ShownHeight < StandHigh && Other.Lift < .5f);
                }
                const bool bMay = bLive && (Wave & 32) && (bLead || H.bLetGo) && !(H.bOn && !H.bLetGo) && S.bOtherDown;
                const float Wanted = bMay && S.bBegin && S.Travel > StandFast ? FMath::Max(0.f, S.Clear - Height) : 0.f;
                H.Lift = Wanted > H.Lift ? FMath::Min(Wanted, H.Lift + 120.f * Dt) : FMath::Max(Wanted, H.Lift - 45.f * Dt);
            }

            const FVector AnkleAt = MeshToWorld.TransformPosition(CS.GetComponentSpaceTransform(Leg.Foot).GetLocation());
            const FVector BallOff = Toe - AnkleAt;
            const FVector Back = FVector::VectorPlaneProject(-BallOff, Normal);
            float Angle = 0.f;
            const bool bFlatShoe = Back.SizeSquared() > 16.;
            if (bFlatShoe && H.Twist > 0.f)
            {
                const FVector Now = Back.GetSafeNormal();
                Angle = float(FMath::Atan2(FVector::DotProduct(FVector::CrossProduct(Now, H.Heading), Normal), FVector::DotProduct(Now, H.Heading)));
            }
            if (H.bOn && !H.bLetGo && bHoldStand && bFlatShoe)
            {
                if (H.Twist < 1.f)
                {

                    const FVector Now = Back.GetSafeNormal();
                    H.Heading = FQuat(Normal, Angle * H.Twist).RotateVector(Now);
                    Angle *= H.Twist;
                    H.Twist = 1.f;
                }
            }
            else H.Twist = FMath::Max(0.f, H.Twist - Dt / .15f);
            const float Turned = FMath::Clamp(Angle, -.6f, .6f) * H.Twist;
            const FQuat Turn(Normal, Turned);
            H.Turned = 0.f;

            FVector Final = Toe;
            if (Weight > 0.f || H.Lift > .01f || FMath::Abs(Turned) > .001f)
            {

                const FVector HipJoint = CS.GetComponentSpaceTransform(Leg.Thigh).GetLocation();
                const FVector KneeJoint = CS.GetComponentSpaceTransform(Leg.Calf).GetLocation();
                const FVector Was = CS.GetComponentSpaceTransform(Leg.Foot).GetLocation();

                Correction += BallOff - Turn.RotateVector(BallOff);
                const FVector Flat = MeshToWorld.InverseTransformVector(Correction);
                const FVector Up = MeshToWorld.InverseTransformVector(Normal * H.Lift);
                FVector Target = Was + Up + Flat;

                const double Whole = FVector::Dist(HipJoint, KneeJoint) + FVector::Dist(KneeJoint, Was);
                const double Incoming = FVector::Dist(HipJoint, Was);
                const double Most = bKnee && bLead ? Incoming : FMath::Max(Incoming, .985 * Whole);
                if (FVector::Dist(Target, HipJoint) > Most)
                {

                    const FVector Above = MeshToWorld.InverseTransformVector(Normal).GetSafeNormal();
                    Flags |= 64 << I;
                    if (FVector::Dist(Target + Above, HipJoint) <= Most)
                    {
                        double Lo = 0., Hi = 1.;
                        for (int32 Step = 0; Step < 10; ++Step)
                        {
                            const double Mid = .5 * (Lo + Hi);
                            if (FVector::Dist(Target + Above * Mid, HipJoint) <= Most) Hi = Mid;
                            else Lo = Mid;
                        }
                        Target += Above * Hi;
                    }
                    else
                    {
                        FVector Base = Was + Up + Above;
                        if (bKnee && FVector::Dist(Base, HipJoint) > Most)
                        {

                            double A = 0., B = 1.;
                            for (int32 Step = 0; Step < 10; ++Step)
                            {
                                const double Mid = .5 * (A + B);
                                if (FVector::Dist(Was + (Up + Above) * Mid, HipJoint) <= Most) A = Mid;
                                else B = Mid;
                            }
                            Base = Was + (Up + Above) * A;
                        }
                        double Lo = 0., Hi = 1.;
                        for (int32 Step = 0; Step < 10; ++Step)
                        {
                            const double Mid = .5 * (Lo + Hi);
                            if (FVector::Dist(Base + Flat * Mid, HipJoint) <= Most) Lo = Mid;
                            else Hi = Mid;
                        }
                        Target = Base + Flat * Lo;
                        if (H.bOn && !H.bLetGo && (1. - Lo) * Flat.Size() > 6.) LetGo(H, Offset * Lo, Dt, true, bSeconds);
                    }
                }

                Moved[I] = SolveLeg(Output, CS, Bones, I, Leg, Target, Turned);
                H.Turned = Turned;
                Final = Toe + MeshToWorld.TransformVector(Moved[I]) + Turn.RotateVector(BallOff) - BallOff;
            }
            H.ShownSpeed = H.bHasShown ? float(FVector::VectorPlaneProject(Final - H.Shown, Normal).Size() / Dt) : 0.f;
            H.Shown = Final;
            H.ShownHeight = float(FVector::DotProduct(Final - Floor, Normal));
            H.bHasShown = true;
            if (H.bOn)
            {
                Flags |= (H.bLetGo ? 4 : 1) << I;
                Held[I] = H.bLetGo ? float(H.Gone.Size()) * Weight : float(Offset.Size());
            }
            if (H.Lift > .01f)
            {
                Flags |= 16 << I;
                Lifted[I] = H.Lift;
            }
        }
        bWasLead = bLead;
    }
};

struct FTravelWindow
{
    float Start;
    float End;
    float Rate;
};

FTravelWindow TravelWindow(FName State, bool bFemale)
{
    if (State == JogPivot) return bFemale ? FTravelWindow{.70f, 1.04f, 1.34f} : FTravelWindow{.61f, .955f, 1.30f};
    if (State == SprintStart) return {.055f, 1.08f, 1.55f};
    if (State == SprintStop) return bFemale ? FTravelWindow{.51f, 1.46f, 1.65f} : FTravelWindow{.84f, 1.63f, 1.55f};
    if (State == WalkStart) return {.15f, .80f, 1.5f};
    if (State == JogStart) return bFemale ? FTravelWindow{.12f, .78f, 1.5f} : FTravelWindow{.08f, .67f, 1.45f};
    if (State == WalkStop) return bFemale ? FTravelWindow{2.23f, 2.95f, 1.55f} : FTravelWindow{1.29f, 1.83f, 1.45f};
    return bFemale ? FTravelWindow{.78f, 1.32f, 1.5f} : FTravelWindow{.71f, 1.02f, 1.3f};
}
}

int32 UPalmMotionLibrary::ActivePlanIndex()
{
    const UPalmMotionLibrary* Library = GetDefault<UPalmMotionLibrary>();
    if (Library->Plans.IsValidIndex(GPalmMotionPlan)) return GPalmMotionPlan;
    const int32 Named = Library->Plans.IndexOfByPredicate([Library](const FPalmMotionPlan& Plan) { return Plan.Name == Library->DefaultPlan; });
    return Named != INDEX_NONE ? Named : Library->Plans.IsEmpty() ? INDEX_NONE : 0;
}

const FPalmMotionPlan& UPalmMotionLibrary::ActivePlan()
{
    static const FPalmMotionPlan BuildB7;
    const UPalmMotionLibrary* Library = GetDefault<UPalmMotionLibrary>();
    const int32 Index = ActivePlanIndex();
    return Library->Plans.IsValidIndex(Index) ? Library->Plans[Index] : BuildB7;
}

FString UPalmMotionLibrary::CyclePlan()
{
    const UPalmMotionLibrary* Library = GetDefault<UPalmMotionLibrary>();
    const int32 Current = ActivePlanIndex();
    for (int32 Step = 1; Step <= Library->Plans.Num(); ++Step)
    {
        const int32 Next = (FMath::Max(Current, 0) + Step) % Library->Plans.Num();
        if (!Library->Plans[Next].bKeyCycle) continue;

        CVarPalmMotionPlan->Set(Next, ECVF_SetByConsole);
        return Library->Plans[Next].Label;
    }
    return FString();
}

bool UPalmMotionLibrary::LeadsOn() { return GPalmMotionLead != 0; }

bool PalmPoseKeeps(uint64 SeenAt) { return GPalmMotionKeeps && GFrameCounter <= SeenAt + 8; }

bool UPalmMotionLibrary::PlanHasLeads()
{
    const UPalmMotionLibrary* Library = GetDefault<UPalmMotionLibrary>();
    const FPalmMotionPlan& Plan = ActivePlan();
    return Library->Clips.ContainsByPredicate([&Plan](const FPalmMotionClip& Clip) { return !Clip.Lead.IsNone() && Plan.Sets.Contains(Clip.Set); });
}

FString UPalmMotionLibrary::ToggleLeads()
{

    if (!PlanHasLeads()) return TEXT("Transitions: classic only in this mode");

    CVarPalmMotionLead->Set(LeadsOn() ? 0 : 1, ECVF_SetByConsole);
    return LeadsOn() ? TEXT("Transitions: from the set") : TEXT("Transitions: classic");
}

int32 UPalmMotionLibrary::FootSupportInForce(int32 PlanValue)
{
    return GPalmFootSupport >= 0 ? GPalmFootSupport : LeadsOn() ? PlanValue : 0;
}

int32 UPalmMotionLibrary::FootWaveInForce(int32 PlanValue)
{

    if (GPalmFootWave == 0 || !LeadsOn() || PlanValue == 0 || FootSupportInForce(PlanValue) == 0) return 0;
    return (GPalmFootSameFrame > 0 ? 1 : 0) | (GPalmFootSameFrame > 1 ? 2 : 0) | (GPalmFootHoldHandover > 0 ? 4 : 0) |
           (GPalmFootHoldIdle > 0 ? 8 : 0) | (GPalmFootHoldEntry > 0 ? 16 : 0) | (GPalmFootLift > 0 ? 32 : 0) |
           (GPalmFootPlantIncoming > 0 ? 64 : 0) | (GPalmFootLift > 1 ? 128 : 0);
}

FVector2D FPalmLead::PathAt(float Time) const
{
    if (Path.IsEmpty()) return FVector2D::ZeroVector;
    const float At = FMath::Clamp(Time, 0.f, Length) * 120.f;
    const int32 I = FMath::Min(FMath::FloorToInt32(At), Path.Num() - 1), J = FMath::Min(I + 1, Path.Num() - 1);
    return FMath::Lerp(FVector2D(Path[I]), FVector2D(Path[J]), double(At - I));
}

float FPalmLead::YawAt(float Time) const
{
    if (Yaw.IsEmpty()) return 0.f;
    const float At = FMath::Clamp(Time, 0.f, Length) * 120.f;
    const int32 I = FMath::Min(FMath::FloorToInt32(At), Yaw.Num() - 1), J = FMath::Min(I + 1, Yaw.Num() - 1);
    return FMath::Lerp(Yaw[I], Yaw[J], At - I);
}

float FPalmLead::SpeedAt(float Time) const
{
    const float A = FMath::Clamp(Time - 1.f / 60.f, 0.f, Length), B = FMath::Clamp(Time + 1.f / 60.f, 0.f, Length);
    return B > A ? float((PathAt(B) - PathAt(A)).Size()) / (B - A) * Travel : 0.f;
}

void UPalmMotionLibrary::LoadFamily(FName Family, const FPalmMotionPlan& Plan, const USkeleton* Skeleton,
    TMap<FName,TObjectPtr<UAnimSequence>>& Out, TMap<FName,float>& Speeds, TArray<FPalmLead>* Leads)
{
    Out.Reset();
    Speeds.Reset();
    if (Leads) Leads->Reset();
    if (!Skeleton) return;
    auto Usable = [this, Skeleton](const FPalmMotionClip& Clip) -> UAnimSequence*
    {
        const FSoftObjectPath Path = Clip.Sequence.ToSoftObjectPath();
        if (!Loaded.Contains(Path))
        {
            UAnimSequence* Sequence = Clip.Sequence.LoadSynchronous();
            Loaded.Add(Path, Sequence);

            // This library is a class default object. Packaged builds keep those in a pool that garbage collection does not
            // scan, so Loaded alone does not keep a clip alive, and FPalmLead only has a raw pointer to it: the start, stop
            // and turn clips were freed and the next step crashed in FPalmMotionProxy::PreUpdate.
            if (Sequence) Sequence->AddToRoot();
            if (!Sequence || Sequence->GetSkeleton() != Skeleton || Sequence->IsValidAdditive())
                UE_LOG(LogTemp, Warning, TEXT("Palm motion requires a full-body sequence on the leader skeleton: %s"), *Path.ToString());
        }
        UAnimSequence* Sequence = Loaded.FindChecked(Path);
        return Sequence && Sequence->GetSkeleton() == Skeleton && !Sequence->IsValidAdditive() ? Sequence : nullptr;
    };
    const FString Prefixes[] = {TEXT("Shared."), Family.ToString() + TEXT(".")};

    for (const FPalmMotionClip& Clip : Clips)
    {
        const FString FullKey = Clip.Key.ToString();
        if (!Clip.Sequence.IsNull() && (FullKey.StartsWith(Prefixes[0]) || FullKey.StartsWith(Prefixes[1]))) Usable(Clip);
    }

    TArray<FName, TInlineAllocator<4>> Layers;
    Layers.Add(NAME_None);
    Layers.Append(Plan.Sets);
    for (const FName Layer : Layers)
        for (const FString& Prefix : Prefixes)
            for (const FPalmMotionClip& Clip : Clips)
            {
                const FString FullKey = Clip.Key.ToString();
                if (Clip.Set != Layer || !FullKey.StartsWith(Prefix) || Clip.Sequence.IsNull()) continue;
                if (!Clip.Lead.IsNone()) continue;
                if (UAnimSequence* Sequence = Usable(Clip))
                {
                    const FName State(FullKey.RightChop(Prefix.Len()));
                    Out.Add(State, Sequence);
                    Speeds.Add(State, Clip.ReferenceSpeed);
                }
            }

    if (!Leads || !LeadsOn()) return;
    TArray<FName> Keys;
    for (const FName Layer : Layers)
        for (const FString& Prefix : Prefixes)
            for (const FPalmMotionClip& Clip : Clips)
            {
                const FString FullKey = Clip.Key.ToString();
                if (Clip.Set != Layer || !FullKey.StartsWith(Prefix) || Clip.Sequence.IsNull() || Clip.Lead.IsNone()) continue;
                UAnimSequence* Sequence = Usable(Clip);
                if (!Sequence) continue;

                FString Slot = FullKey.RightChop(Prefix.Len());
                const FName Key(Slot);
                Slot.RemoveFromStart(TEXT("Lead."));
                int32 Dot = INDEX_NONE;
                if (Slot.FindLastChar(TEXT('.'), Dot) && Slot.RightChop(Dot + 1).IsNumeric()) Slot.LeftInline(Dot);
                FPalmLead Entry;
                Entry.Slot = FName(Slot);
                Entry.Role = Clip.Lead;
                Entry.Sequence = Sequence;
                Entry.Length = Sequence->GetPlayLength();
                Entry.From = FMath::Clamp(Clip.From, 0.f, Entry.Length);
                Entry.To = FMath::Clamp(FMath::Max(Clip.To, Clip.From), Entry.From, Entry.Length);
                Entry.End = Clip.End < 0.f ? Entry.Length : FMath::Clamp(Clip.End, Entry.From, Entry.Length);
                Entry.Rate = FMath::Clamp(Clip.Rate, .25f, 4.f);
                Entry.Travel = FMath::Clamp(Clip.Travel, .25f, 4.f);
                Entry.Blend = FMath::Clamp(Clip.Blend, 0.f, 1.f);
                Entry.bMirror = Clip.bMirror;
                Entry.Hold = Clip.Hold;
                Entry.Tap = Clip.Tap;
                Entry.Grace = Clip.Grace;
                Entry.Fade = Clip.Fade;
                Entry.bUnplant = Clip.bUnplant;
                Entry.Steps = Clip.Steps;
                Entry.Steps.Sort();
                const int32 Samples = FMath::Max(2, FMath::RoundToInt32(Entry.Length * 120.f) + 1);
                Entry.Path.Reserve(Samples);
                Entry.Yaw.Reserve(Samples);
                float Unwound = 0.f, Before = 0.f;
                for (int32 I = 0; I < Samples; ++I)
                {

                    const FTransform Root = Sequence->ExtractRootTrackTransform(FAnimExtractContext(double(FMath::Min(I / 120.f, Entry.Length))), nullptr);
                    const float Now = float(Root.GetRotation().Rotator().Yaw);
                    Unwound = I ? Unwound + FMath::FindDeltaAngleDegrees(Before, Now) : Now;
                    Before = Now;
                    Entry.Path.Add(FVector2f(float(Root.GetTranslation().X), float(Root.GetTranslation().Y)));
                    Entry.Yaw.Add(Unwound);
                }
                const int32 Same = Keys.IndexOfByKey(Key);
                if (Same != INDEX_NONE) (*Leads)[Same] = MoveTemp(Entry);
                else
                {
                    Keys.Add(Key);
                    Leads->Add(MoveTemp(Entry));
                }
            }
    for (int32 I = 0; I < Leads->Num(); ++I)
    {
        const FPalmLead& L = (*Leads)[I];
        const FVector2D Travelled = L.PathAt(L.Length) - L.PathAt(0.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_LEAD %s %s %s: %.3f s, root %.1f cm, yaw %.1f deg; from %.3f to %.3f end %.3f rate %.2f travel %.3f mirror %d steps %d"),
            *Family.ToString(), *Keys[I].ToString(), *L.Sequence->GetName(), L.Length, Travelled.Size(), L.YawAt(L.Length) - L.YawAt(0.f),
            L.From, L.To, L.End, L.Rate, L.Travel, L.bMirror ? 1 : 0, L.Steps.Num());
    }
}

#include "PalmLobPose.inl"

struct FPalmSequencePlayer : FAnimNode_SequencePlayer_Standalone
{
    float PendingDuration = 0.f;
    float TimeSinceEvaluation = 0.f;
    FGroundSupport Support;
    FFootHolds Holds;
    FPalmLoco2BLean Lean2B;
    FPalmCrouchPose Crouch;
    FPalmTurnSteps Turns;

    FPalmGaitPose Gait;
    FPalmBody Body;
    FPalmFootGround Ground;
    FPalmLegEase Knees;

    FGroundSupport Plain;
    FVector SearchBy[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FPalmRun2B Run2;

    bool bStrideBlend = false;

    void ResetFeet()
    {
        Holds.Reset();
        Holds.bRawSame = false;
        bIncomingBefore = false;
        IncomingOf = RawOf = nullptr;
        bStrideBlend = false;
        Support.bIncomingGuard = false;
        Support.bDropSwing[0] = Support.bDropSwing[1] = false;
        Support.IncomingTravel[0] = Support.IncomingTravel[1] = 0.f;
    }

    bool bMirror = false;
    FPalmMirror Mirror;
    bool bRun2Player = false;
    FPalmLobPose Toss;
    double LauncherAge = -1.;
    float HeadYaw = 0.f, HeadPitch = 0.f;
    FPalmRun2SeamEase Seam2;
    FPalmPoseLayer Pose;

    bool bRootLock = false;
    bool bRise = false;
    TArray<FTransform> Rise;
    float RiseSeconds = 0.f;

    bool NeedsDynamicReset() const override { return true; }

    void ResetDynamics(ETeleportType Teleport) override
    {
        Support.Reset();
        Support.ThighFront[0] = Support.ThighFront[1] = FVector::ZeroVector;
        Holds.Reset();
        Holds.ThighFront[0] = Holds.ThighFront[1] = FVector::ZeroVector;
        ResetFeet();
        Plain.Reset();
        Plain.ThighFront[0] = Plain.ThighFront[1] = FVector::ZeroVector;
        SearchBy[0] = SearchBy[1] = FVector::ZeroVector;
        Previous.Reset();
        Latest.Reset();
        Source.Reset();
        PendingDuration = 0.f;
        Duration = 0.f;
        HistoryStep = 0.f;
    }

    // The same mesh with its bones counted anew (another level of detail): what is remembered of each bone goes with it, and nothing he is in the middle of breaks off.
    bool Renumber(const FCompactPose& Clip)
    {
        const FBoneContainer& Bones = Clip.GetBoneContainer();
        const TArray<FBoneIndexType>& Now = Bones.GetBoneIndicesArray();
        if (!PalmPoseKeeps(SeenAt) || Latest.IsEmpty() || Latest.Num() != BoneList.Num() || BoneAsset != Bones.GetAsset()) return false;
        if (bRun2Player && (PendingDuration > 0.f || Elapsed < Duration || Run2.Weight > 0.f))
            UE_LOG(LogTemp, Display, TEXT("PALM_MOTION_KEEPS bones %d -> %d: a blend at %.2f of %.2f s goes on, the next one %.2f s, sprint %.2f"),
                BoneList.Num(), Now.Num(), FMath::Min(Elapsed, Duration), Duration, PendingDuration, Run2.Weight);
        if (Now == BoneList) return true;
        TArray<int32> Was;
        Was.Reserve(Now.Num());
        for (const FBoneIndexType Each : Now) Was.Add(BoneList.IndexOfByKey(Each));
        const auto Poses = [this, &Was, &Clip](TArray<FTransform>& Each)
        {
            if (Each.Num() != BoneList.Num()) { Each.Reset(); return; }
            TArray<FTransform> New;
            New.Reserve(Was.Num());
            for (int32 I = 0; I < Was.Num(); ++I) New.Add(Was[I] != INDEX_NONE ? Each[Was[I]] : Clip[FCompactPoseBoneIndex(I)]);
            Each = MoveTemp(New);
        };
        const auto Rates = [this, &Was](TArray<FVector>& Each)
        {
            if (Each.Num() != BoneList.Num()) { Each.Reset(); return; }
            TArray<FVector> New;
            New.Reserve(Was.Num());
            for (const int32 I : Was) New.Add(I != INDEX_NONE ? Each[I] : FVector::ZeroVector);
            Each = MoveTemp(New);
        };
        Poses(Latest);
        Poses(Previous);
        Poses(Source);
        Rates(LinearVelocity);
        Rates(AngularVelocity);
        if (Source.IsEmpty() || LinearVelocity.IsEmpty() || AngularVelocity.IsEmpty()) Duration = 0.f;
        return true;
    }

    void Evaluate_AnyThread(FPoseContext& Output) override
    {
        FAnimNode_SequencePlayer_Standalone::Evaluate_AnyThread(Output);
        FPalmRun2C::Pose(Output, GetSequence(), GetAccumulatedTime(), bRun2Player);
        if (bMirror) Mirror.Apply(Output.Pose);
        Seam2.Evaluate(Output, GetSequence(), TimeSinceEvaluation, Holds.bLead);
        if (bRootLock && Output.Pose.GetNumBones() > 0)
            Output.Pose[FCompactPoseBoneIndex(0)] = Output.Pose.GetRefPose(FCompactPoseBoneIndex(0));
        Crouch.Evaluate(Output);
        const float Dt = TimeSinceEvaluation;
        TimeSinceEvaluation = 0.f;

        const uint16 Serial = Output.Pose.GetBoneContainer().GetSerialNumber();
        const int32 Count = Output.Pose.GetNumBones();
        const bool bCounted = Serial != BoneSerial || Latest.Num() != Count;
        if (bCounted && !Renumber(Output.Pose))
        {
            ResetDynamics(ETeleportType::ResetPhysics);
        }
        else if ((Holds.Repair & 2) && Holds.Jumped(Dt)) ResetFeet();
        if (bCounted)
        {
            BoneSerial = Serial;
            BoneList = Output.Pose.GetBoneContainer().GetBoneIndicesArray();
            BoneAsset = Output.Pose.GetBoneContainer().GetAsset();
        }
        SeenAt = GFrameCounter;

        bool bIncomingKnown = false;
        Holds.bRaw = false;
        if ((Holds.Wave & (4 | 8 | 16 | 32 | 64)) && Dt > UE_SMALL_NUMBER && Dt <= .15f)
        {
            static const FName Balls[] = {TEXT("ball_l"), TEXT("ball_r")};
            const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
            FCSPose<FCompactPose> Raw;
            Raw.InitPose(Output.Pose);
            bool bFound = true;
            for (int32 I = 0; I < 2; ++I)
            {
                const int32 Index = Bones.GetPoseBoneIndexForBoneName(Balls[I]);
                const auto Ball = Index != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)) : FCompactPoseBoneIndex(INDEX_NONE);
                if (!Ball.IsValid()) { bFound = false; break; }
                Holds.Raw[I] = Raw.GetComponentSpaceTransform(Ball).GetLocation();
            }
            Holds.bRaw = bFound;

            Holds.bRawSame = bFound && RawOf == GetSequence() && bRawMirror == bMirror;
            RawOf = bFound ? GetSequence() : nullptr;
            bRawMirror = bMirror;
            if (bFound && (Holds.Wave & 64) && Support.bEnabled)
            {
                bIncomingKnown = bIncomingBefore && IncomingOf == GetSequence();
                for (int32 I = 0; I < 2; ++I)
                {
                    const FVector Now = Support.MeshToWorld.TransformPosition(Holds.Raw[I]);
                    Support.IncomingTravel[I] = bIncomingKnown ? float(FVector::VectorPlaneProject(Now - IncomingBefore[I], Support.Normal).Size() / Dt) : 0.f;
                    IncomingBefore[I] = Now;
                }
                bIncomingBefore = true;
                IncomingOf = GetSequence();
            }
            else bIncomingBefore = false;
        }
        else
        {
            bIncomingBefore = false;
            Holds.bRawSame = false;
            RawOf = nullptr;
        }

        const bool bBlendBegan = PendingDuration > 0.f && Latest.Num() == Count && Count > 0;
        if (PendingDuration > 0.f && Latest.Num() == Count && Count > 0)
        {
            Source = Latest;
            const float InvDt = HistoryStep > UE_SMALL_NUMBER && HistoryStep < .30f && Previous.Num() == Count ? 1.f / HistoryStep : 0.f;
            LinearVelocity.SetNumUninitialized(Count);
            AngularVelocity.SetNumUninitialized(Count);
            for (int32 I = 0; I < Count; ++I)
            {
                LinearVelocity[I] = AngularVelocity[I] = FVector::ZeroVector;
                if (InvDt == 0.f) continue;
                LinearVelocity[I] = ((Source[I].GetTranslation() - Previous[I].GetTranslation()) * InvDt).GetClampedToMaxSize(400.f);
                FQuat Rotation = Source[I].GetRotation() * Previous[I].GetRotation().Inverse();
                Rotation.EnforceShortestArcWith(FQuat::Identity);
                AngularVelocity[I] = (Rotation.ToRotationVector() * InvDt).GetClampedToMaxSize(16.f);
            }
            Duration = PendingDuration;
            Elapsed = 0.f;
        }
        PendingDuration = 0.f;

        if (bRise)
        {
            bRise = false;
            if (Count > 0 && RiseSeconds > 0.f)
            {
                const FBoneContainer& Required = Output.Pose.GetBoneContainer();
                Source.SetNumUninitialized(Count);
                LinearVelocity.Init(FVector::ZeroVector, Count);
                AngularVelocity.Init(FVector::ZeroVector, Count);
                for (FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
                {
                    const int32 InMesh = Required.MakeMeshPoseIndex(Index).GetInt();
                    Source[Index.GetInt()] = Rise.IsValidIndex(InMesh) ? Rise[InMesh] : Output.Pose[Index];
                }
                Duration = RiseSeconds;
                Elapsed = 0.f;
            }
            Rise.Reset();
        }
        Elapsed += Dt;
        if (Elapsed < Duration)
        {
            const float U = Elapsed / Duration;
            const float Alpha = U * U * (3.f - 2.f * U);
            const float Decay = .30f * Duration;
            const float Horizon = Decay * (1.f - FMath::Exp(-Elapsed / Decay));
            for (FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
            {
                const int32 I = Index.GetInt();
                FTransform Predicted = Source[I];
                Predicted.AddToTranslation(LinearVelocity[I] * Horizon);
                Predicted.SetRotation(FQuat::MakeFromRotationVector(AngularVelocity[I] * Horizon) * Predicted.GetRotation());
                const FTransform Destination = Output.Pose[Index];
                Output.Pose[Index].Blend(Predicted, Destination, Alpha);
            }
        }
        if (PalmRun2SeamB::Early()) Run2.Evaluate(Output, Dt);
        FPalmWeaponCarry::Layer(Output);
        if (Dt > UE_SMALL_NUMBER || Latest.IsEmpty())
        {
            Swap(Previous, Latest);
            Latest = Output.Pose.GetBones();
            HistoryStep = Dt;
        }

        Support.bIncomingGuard = bIncomingKnown && Elapsed < Duration && (!(Holds.Repair & 256) || bStrideBlend);
        Support.bGuardFix = (Holds.Repair & 256) != 0;

        const bool bShadow = (Holds.Repair & 32) && (Holds.Wave & 64);
        if (bShadow)
        {
            Plain.TakeInputs(Support);
            FPoseContext Copy(Output);
            Copy.Pose = Output.Pose;
            Plain.Evaluate(Copy, Dt);
        }
        Support.Evaluate(Output, Dt);
        if (bShadow)
        {
            SearchBy[0] = Plain.HoldBy[0] - Support.HoldBy[0];
            SearchBy[1] = Plain.HoldBy[1] - Support.HoldBy[1];
        }
        else
        {
            Plain = Support;
            SearchBy[0] = SearchBy[1] = FVector::ZeroVector;
        }
        Holds.Evaluate(Output, Dt, bBlendBegan);
        if (!PalmRun2SeamB::Early()) Run2.Evaluate(Output, Dt);
        if (bRun2Player) PalmRun2Game::Rock(Output);
        if (bRun2Player) Run2.Meet(Output, Dt);
        Lean2B.Evaluate(Output);
        Turns.Evaluate(Output);
        Knees.Watch(Output);
        Gait.Evaluate(Output);
        Ground.Evaluate(Output, &Gait.Plan);
        Knees.Evaluate(Output, &Gait.Plan, &Ground);
        if (LauncherAge >= 0. && LauncherAge < .44) KickLauncher(Output);
        Pose.Evaluate(Output);
        Body.Evaluate(Output);
        Toss.Evaluate(Output);
        if (FMath::Abs(HeadYaw) + FMath::Abs(HeadPitch) > .5f) TurnHead(Output);
    }

private:
    // A third of it with the neck, the rest with the head. Both turn about the same axis, so one does not have to know of the other.
    void TurnHead(FPoseContext& Output) const
    {
        static const FName Bones[] = {TEXT("neck_01"), TEXT("head")};
        static const double Shares[] = {.36, .64};
        const FBoneContainer& Required = Output.Pose.GetBoneContainer();
        const FQuat Aside(FVector::ZAxisVector, FMath::DegreesToRadians(double(HeadYaw)));
        const FQuat Whole = FQuat(Aside.RotateVector(FVector::XAxisVector), FMath::DegreesToRadians(double(HeadPitch))) * Aside;
        FCSPose<FCompactPose> Space;
        Space.InitPose(Output.Pose);
        for (int32 I = 0; I < 2; ++I)
        {
            const int32 Index = Required.GetPoseBoneIndexForBoneName(Bones[I]);
            const FCompactPoseBoneIndex Bone = Index == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Required.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
            const FCompactPoseBoneIndex Parent = Bone.IsValid() ? Required.GetParentBoneIndex(Bone) : Bone;
            if (!Parent.IsValid()) return;
            const FQuat Base = Space.GetComponentSpaceTransform(Parent).GetRotation();
            FTransform& Local = Output.Pose[Bone];
            Local.SetRotation((Base.Inverse() * FQuat::Slerp(FQuat::Identity, Whole, Shares[I]) * Base * Local.GetRotation()).GetNormalized());
        }
    }

    void KickLauncher(FPoseContext& Output) const
    {
        const double T = LauncherAge;
        const double Push = FMath::SmoothStep(0., .086, T) * (1. - FMath::SmoothStep(.094, .425, T));
        const double Lift = FMath::SmoothStep(.055, .178, T) * (1. - FMath::SmoothStep(.185, .44, T));
        const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
        FCSPose<FCompactPose> Space;
        Space.InitPose(Output.Pose);
        auto Tilt = [&](const TCHAR* Name, double Degrees, FVector Offset=FVector::ZeroVector)
        {
            const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(Name));
            if (Index == INDEX_NONE) return;
            const FCompactPoseBoneIndex Bone = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index));
            if (!Bone.IsValid()) return;
            const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
            if (!Parent.IsValid()) return;
            const FTransform& Base = Space.GetComponentSpaceTransform(Parent);
            const FQuat InParent(Base.InverseTransformVectorNoScale(FVector::XAxisVector), FMath::DegreesToRadians(Degrees));
            FTransform& Local = Output.Pose[Bone];
            Local.SetRotation((InParent * Local.GetRotation()).GetNormalized());
            Local.AddToTranslation(Base.InverseTransformVector(Offset));
        };
        Tilt(TEXT("spine_01"), 11. * Push, FVector(4.4 * Push, -3. * Push, 2.2 * Lift));
        Tilt(TEXT("spine_02"), 7. * Push);
        Tilt(TEXT("spine_04"), -16.8 * Push + 5.9 * Lift);
        Tilt(TEXT("neck_01"), -2. * Lift);
    }

    TArray<FTransform> Latest, Previous, Source;
    TArray<FVector> LinearVelocity, AngularVelocity;
    FVector IncomingBefore[2] = {FVector::ZeroVector, FVector::ZeroVector};
    bool bIncomingBefore = false;
    const UAnimSequenceBase* IncomingOf = nullptr;
    const UAnimSequenceBase* RawOf = nullptr;
    bool bRawMirror = false;
    uint16 BoneSerial = 0;
    TArray<FBoneIndexType> BoneList;        // the bones of the mesh that Latest and the others are counted by
    const UObject* BoneAsset = nullptr;     // whose they are; only compared
    uint64 SeenAt = 0;
    float Duration = 0.f, Elapsed = 0.f, HistoryStep = 0.f;
};

struct FPalmMotionProxy : FAnimInstanceProxy
{
    explicit FPalmMotionProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

    FAnimNode_Base* GetCustomRootNode() override { return &Player; }
    void GetCustomNodes(TArray<FAnimNode_Base*>& Out) override { Out.Add(&Player); }

    void PreUpdate(UAnimInstance* Instance, float Dt) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, Dt);
        Player.TimeSinceEvaluation += Dt;
        auto* Motion = CastChecked<UPalmMotionAnimInstance>(Instance);
        UAnimSequence* Next = Motion->ActiveSequence;
        Motion->bMeasured = false;

        Player.bRootLock = Motion->bRootLock;
        if (Motion->RisePose.Num() > 0)
        {
            Player.Rise = MoveTemp(Motion->RisePose);
            Motion->RisePose.Reset();
            Player.RiseSeconds = Motion->RiseSeconds;
            Player.bRise = true;
        }
        if (!Next) return;
        const USkeletalMeshComponent* Mesh = Instance->GetSkelMeshComponent();
        const ACharacter* Owner = Mesh ? Cast<ACharacter>(Mesh->GetOwner()) : nullptr;
        const auto* Move = Owner ? Owner->GetCharacterMovement() : nullptr;
        Player.bRun2Player = Owner && Owner->IsPlayerControlled();
        const AGulfCharacter* Hero = Cast<AGulfCharacter>(Owner);
        Player.HeadYaw = FMath::Clamp(Motion->HeadYaw + Motion->GazeYaw, FMath::Min(-68.f, Motion->HeadYaw), FMath::Max(68.f, Motion->HeadYaw));
        Player.HeadPitch = FMath::Clamp(Motion->HeadPitch + Motion->GazePitch, FMath::Min(-30.f, Motion->HeadPitch), FMath::Max(28.f, Motion->HeadPitch));
        FPalmPoseAsk& Asked = Player.Body.Eases(Hero, Motion->Pose, Motion->bLooping, Dt);
        Player.Pose.Take(Asked, Dt);
        Player.Toss.Take(Hero);
        Player.LauncherAge = Hero && Hero->GetEquippedSlot() == 6 && Hero->GetLauncherFireTime() >= 0.
            ? Hero->GetWorld()->GetTimeSeconds() - Hero->GetLauncherFireTime() : -1.;
        auto& Support = Player.Support;
        static const FName MalePivot(TEXT("MC_Male_JogPivotFwd")), FemalePivot(TEXT("MC_Female_JogPivotFwd"));
        Support.bFemalePivotClip = Next->GetFName() == FemalePivot;
        Support.bPivotClip = Next->GetFName() == MalePivot || Support.bFemalePivotClip;
        static const FName MaleBrake(TEXT("MC_Male_SprintStop")), FemaleBrake(TEXT("MC_Female_SprintStop"));
        Support.bSprintStopClip = Next->GetFName() == MaleBrake || Next->GetFName() == FemaleBrake;
        Support.bNoNewPlants = Motion->bNoNewPlants;
        if (Motion->bDropPlants) { Support.bDropPlants = true; Motion->bDropPlants = false; }
        Support.Fix = Motion->SupportFix;
        Support.bEnabled = Move && Owner->IsPlayerControlled() && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor() &&
                           (Motion->bLocomotionCycle || !Motion->bLooping);
        if (Support.bEnabled)
        {
            Support.MeshToWorld = Mesh->GetComponentTransform();
            Support.Floor = Move->CurrentFloor.HitResult.ImpactPoint;
            Support.Normal = Move->CurrentFloor.HitResult.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
            Support.Speed = Owner->GetVelocity().Size2D();
        }

        auto& Holds = Player.Holds;
        Holds.Wave = Motion->FootWave;
        Holds.Repair = GPalmFootRepair;
        Holds.bGround = Move && Owner->IsPlayerControlled() && Move->IsMovingOnGround() && Move->CurrentFloor.IsWalkableFloor();

        if (Mesh) Holds.MeshToWorld = Mesh->GetComponentTransform();
        Player.Run2.TakeInputs(Mesh, Owner, Motion->Run2Frame == Motion->DriverFrame ? Motion->Run2Gait : 0);
        Player.Crouch.TakeInputs(Owner, Dt);
        Player.Turns.TakeInputs(Mesh, Owner, Motion->bAims, Dt);
        {
            // The clips of a start and of a turn lean by themselves.
            const bool bLeads = !Motion->LeadRole.IsNone();
            static const FName RoleStop(TEXT("Stop")), RoleStart(TEXT("Start"));
            const float Share = (!bLeads || Motion->LeadRole == RoleStop ? 1.f : Motion->LeadRole == RoleStart ? .5f : .3f) * (Motion->bAims ? .35f : 1.f);       // the gun stays on what he aims at
            Player.Gait.TakeInputs(Mesh, Owner, Motion->bLocomotionCycle || Motion->bStand || bLeads, Motion->bStand && !bLeads, Motion->bArmed || (Hero && Hero->GetEquippedSlot() != 0), Share, Dt);
        }
        Player.Ground.bPutDown |= Motion->bFootReset;        // a car, or whatever had him, leaves him with both soles on the ground
        Player.Ground.TakeInputs(Mesh, Owner, Dt);
        Player.Knees.TakeInputs(Mesh, Owner, Motion->bLocomotionCycle || Motion->bStand || !Motion->LeadRole.IsNone(), Dt);
        Player.Body.TakeInputs(Mesh, Owner, Asked, Motion->bAims, Motion->bArmed, Dt);
        if (Holds.bGround && Holds.Wave)
        {
            Holds.Floor = Move->CurrentFloor.HitResult.ImpactPoint;
            Holds.Normal = Move->CurrentFloor.HitResult.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER,FVector::UpVector);
        }
        Holds.bLead = Motion->ExplicitTime >= 0.f;
        Holds.bGait = Motion->bLocomotionCycle;
        Holds.bPlain = Motion->bFeetLoop;
        Holds.bStand = Motion->bStand && !Holds.bLead;
        Holds.bLeadStep = Motion->bLeadStep;
        Holds.LeadStep = Motion->LeadStep;
        const bool bContinueStride = bWasGait && Motion->bLocomotionCycle;
        static const FName Pelvis(TEXT("pelvis")), LeftFoot(TEXT("foot_l")), RightFoot(TEXT("foot_r"));
        FVector Ankles[2] = {}, Velocities[2] = {};
        const bool bMeasure = Mesh && Owner && Owner->IsPlayerControlled();
        if (bMeasure)
        {
            const FVector Hip = Mesh->GetSocketTransform(Pelvis,RTS_Component).GetLocation();
            Ankles[0] = Mesh->GetSocketTransform(LeftFoot,RTS_Component).GetLocation() - Hip;
            Ankles[1] = Mesh->GetSocketTransform(RightFoot,RTS_Component).GetLocation() - Hip;

            Ankles[0] -= Player.Holds.Moved[0];
            Ankles[1] -= Player.Holds.Moved[1];

            Ankles[0] += Player.SearchBy[0];
            Ankles[1] += Player.SearchBy[1];
            Ankles[0] -= Player.Run2.MeetMoved[0];
            Ankles[1] -= Player.Run2.MeetMoved[1];
            Ankles[0] -= Player.Gait.Moved[0];
            Ankles[1] -= Player.Gait.Moved[1];
            Ankles[0] -= Player.Ground.Moved[0];
            Ankles[1] -= Player.Ground.Moved[1];
            Ankles[0] -= Player.Knees.Moved[0];
            Ankles[1] -= Player.Knees.Moved[1];
            Ankles[0] -= Player.Turns.Moved[0];
            Ankles[1] -= Player.Turns.Moved[1];
            Ankles[0] -= Player.Body.Moved[0];
            Ankles[1] -= Player.Body.Moved[1];
            Player.Lean2B.PreUpdate(Owner, Dt, Motion->bLocomotionCycle && Motion->ExplicitTime < 0.f, Ankles);
            for (int32 I=0; I<2; ++I)
            {
                if (bHadSample && Dt > .001f && Dt < .15f)
                    Velocities[I] = ((Ankles[I]-PreviousAnkles[I])/Dt).GetClampedToMaxSize(700.);
                PreviousAnkles[I] = Ankles[I];
            }

            for (int32 I=0; I<2; ++I)
            {
                Motion->MeasuredAnkles[I] = Ankles[I];
                Motion->MeasuredVelocities[I] = Velocities[I];
            }
            Motion->bMeasured = bHadSample;
            bHadSample = true;
        }

        if (Motion->bFootReset)
        {
            if (GPalmFootRepair & 2) Player.ResetFeet();
            Motion->bFootReset = false;
        }
        if (Motion->bFootRelease)
        {
            if (GPalmFootRepair & 2) Player.Holds.bRelease = true;
            Motion->bFootRelease = false;
        }
        if (Player.GetSequence() != Next)
        {
            float Phase = Motion->StartPhase;
            if (Player.GetSequence())
            {
                if (bContinueStride)
                    Phase = Player.GetAccumulatedTime() / FMath::Max(Player.GetCurrentAssetLength(), KINDA_SMALL_NUMBER);
                if (Motion->bLocomotionCycle && bMeasure && bHadSample)
                    Phase = MatchStride(*Next, Ankles, Velocities, Motion->PlayRate, Phase);
                Phase = FPalmRun2Seam::EntryPhase(this, Player.GetSequence(), Player.GetAccumulatedTime(), *Next, Ankles, Velocities, Motion->PlayRate, Phase, Motion->bLocomotionCycle && bMeasure && bHadSample);
                Player.PendingDuration = Motion->BlendDuration;
                Player.bStrideBlend = bContinueStride;

                if ((Motion->FootWave & 64) && bContinueStride && Support.bEnabled && Owner)
                {
                    FVector Swing[2];
                    if (StrideVelocity(*Next, Phase, Motion->PlayRate, Swing))
                        for (int32 I = 0; I < 2; ++I)
                        {
                            const FVector Over = FVector::VectorPlaneProject(Support.MeshToWorld.TransformVector(Swing[I]) + Owner->GetVelocity(), Support.Normal);
                            if (Over.Size() > FMath::Max(1.5f * Support.Speed, 150.f)) Support.bDropSwing[I] = true;
                        }
                }
            }
            const float StartTime = Motion->ExplicitTime >= 0.f ? FMath::Min(Motion->ExplicitTime, Next->GetPlayLength())
                                                                : Next->GetPlayLength() * FMath::Clamp(Phase, 0.f, 1.f);
            Player.SetSequence(Next);
            Player.SetLoopAnimation(Motion->bLooping);
            Player.SetStartPosition(StartTime);
            Player.SetAccumulatedTime(StartTime);
        }

        float WantedRate = Motion->PlayRate;
        float FrameSkew = 0.f;
        if (bMeasure)
        {
            Motion->FootPoseLag = int32(GFrameCounter - Motion->DriverFrame);
            if (Motion->bLocomotionCycle && Motion->RateDivisor > 0.f)
            {
                const float Now = FMath::Clamp(float(Owner->GetVelocity().Size2D()) / Motion->RateDivisor, Motion->RateLeast, Motion->RateMost);
                FrameSkew = FMath::Abs(Now - Motion->PlayRate) * Motion->RateDivisor * Dt;
                if (Motion->FootWave & 1)
                {
                    WantedRate = Now;
                    FrameSkew = 0.f;
                }
            }
            Motion->FootFrameSkew = FrameSkew;
        }
        const float RateAlpha = bContinueStride && !(Motion->FootWave & 2) ? 1.f - FMath::Exp(-Dt / .075f) : 1.f;
        SmoothedRate = FMath::Lerp(SmoothedRate, WantedRate, RateAlpha);
        Player.SetPlayRate(SmoothedRate);
        bWasGait = Motion->bLocomotionCycle;

        if (Motion->ExplicitTime >= 0.f)
        {

            if (LastExplicit >= 0.f && FMath::Abs(Motion->ExplicitTime - LastExplicit) > .2f && Player.PendingDuration <= 0.f)
            {
                Player.PendingDuration = Motion->BlendDuration;
                Player.bStrideBlend = false;
            }
            Player.SetAccumulatedTime(FMath::Min(Motion->ExplicitTime, Next->GetPlayLength()));
            Player.SetPlayRate(0.f);
        }
        LastExplicit = Motion->ExplicitTime;
        if (Player.bMirror != Motion->bMirror)
        {
            if (Player.PendingDuration <= 0.f)
            {
                Player.PendingDuration = Motion->BlendDuration;
                Player.bStrideBlend = false;
            }
            Player.bMirror = Motion->bMirror;
        }
    }

    void PostEvaluate(UAnimInstance* Instance) override
    {
        FAnimInstanceProxy::PostEvaluate(Instance);
        auto* Motion = CastChecked<UPalmMotionAnimInstance>(Instance);
        Motion->ActiveTime = Player.GetAccumulatedTime();
        Motion->bPoseMirrored = Player.bMirror;
        Motion->SupportFlags = Player.Support.Flags;
        Motion->SupportHoldLeft = Player.Support.Hold[0];
        Motion->SupportHoldRight = Player.Support.Hold[1];

        if (!Player.Holds.Moved[0].IsZero()) Motion->SupportHoldLeft = float(((Player.Support.bEnabled ? Player.Support.HoldBy[0] : FVector::ZeroVector) + Player.Holds.Moved[0]).Size());
        if (!Player.Holds.Moved[1].IsZero()) Motion->SupportHoldRight = float(((Player.Support.bEnabled ? Player.Support.HoldBy[1] : FVector::ZeroVector) + Player.Holds.Moved[1]).Size());
        Motion->FootHoldFlags = Player.Holds.Flags;
        Motion->FootHoldLeft = Player.Holds.Held[0];
        Motion->FootHoldRight = Player.Holds.Held[1];
        Motion->FootLiftLeft = Player.Holds.Lifted[0];
        Motion->FootLiftRight = Player.Holds.Lifted[1];
    }

private:
    FPalmSequencePlayer Player;
    FVector PreviousAnkles[2] = {};
    bool bHadSample = false;
    float SmoothedRate = 1.f;
    bool bWasGait = false;
    float LastExplicit = -1.f;
};

FAnimInstanceProxy* UPalmMotionAnimInstance::CreateAnimInstanceProxy() { return new FPalmMotionProxy(this); }
void UPalmMotionAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* Proxy) { delete static_cast<FPalmMotionProxy*>(Proxy); }

void UPalmMotionAnimInstance::SetMotion(UAnimSequence* Sequence, bool bLoop, float Rate, bool bGait, float InitialPhase, float BlendSeconds,
    float ExplicitSeconds, bool bMirrorPose)
{
    ActiveSequence = Sequence;
    ActiveRate = Rate;
    bLooping = bLoop;
    PlayRate = Rate;
    bLocomotionCycle = bGait;
    StartPhase = InitialPhase;
    BlendDuration = BlendSeconds;
    ExplicitTime = ExplicitSeconds;
    bMirror = bMirrorPose;
}

void FPalmMotionDriver::Configure(USkeletalMeshComponent* Leader, const FSoftObjectPath& Outfit, int32 Preset)
{
    if (!DefaultClass) DefaultClass = Leader->GetAnimClass();
    bFemale = Outfit.GetLongPackageName().Contains(TEXT("/Female/"));
    PresetIndex = Preset;
    PlanIndex = MIN_int32;
    SyncPlan(Leader);
    Action = NAME_None;
    if (StrikeClip) EndStrike();
    ResetTravel();
}

void FPalmMotionDriver::SyncPlan(USkeletalMeshComponent* Leader)
{
    const int32 Wanted = UPalmMotionLibrary::ActivePlanIndex();
    const int32 Switch = bLeadCapable && UPalmMotionLibrary::LeadsOn() ? 1 : 0;
    if (bLeadCapable && PalmLoco2A::Stale(this)) PlanIndex = MIN_int32;
    if (Wanted == PlanIndex && Switch == LeadSwitch) return;
    PlanIndex = Wanted;
    LeadSwitch = Switch;
    bFeetCut = true;
    EndLead();
    bMirror = false;
    const FPalmMotionPlan& Plan = UPalmMotionLibrary::ActivePlan();
    JogFrom = Plan.JogFrom;
    SprintFrom = Plan.SprintFrom;

    SprintBand = FMath::Clamp((Plan.SprintSpeed - Plan.JogSpeed) / 320.f, .1f, 2.f);
    FootSupport = Plan.FootSupport;
    const USkeletalMesh* Body = Leader->GetSkeletalMeshAsset();
    const FName Family = bFemale ? TEXT("Female") : TEXT("Male");
    GetMutableDefault<UPalmMotionLibrary>()->LoadFamily(Family, Plan, Body ? Body->GetSkeleton() : nullptr, Clips, Speeds,
        bLeadCapable ? &Leads : nullptr);
    if (bLeadCapable) PalmLoco2A::Leads(this, Family, Body ? Body->GetSkeleton() : nullptr, Leads);
}

void FPalmMotionDriver::Gesture(FName Key)
{
    static const FName Talks(TEXT("Talk"));
    if (Action == Key && ActionLeft > 0.f) return;
    if (Key == Talks) bSaysNow = true;          // the mouth goes with the hands. Who walks on has only the mouth
    if (const UAnimSequence* Sequence = Clips.FindRef(Key))
    {
        Action = Key;
        ActionLeft = Sequence->GetPlayLength();
    }
}

void FPalmMotionDriver::Suspend(USkeletalMeshComponent* Leader)
{
    Resumed(Leader, 0.f);
    if (Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance())) Leader->SetAnimInstanceClass(DefaultClass);
    Action = NAME_None;
    if (StrikeClip) EndStrike();
    bWasFalling = false;
    PeakFallSpeed = 0.f;
    bMirror = false;
    ResetTravel();
}

void FPalmMotionDriver::ResetTravel()
{
    Gait = EGroundGait::Idle;
    Direction = 0;
    PreviousSpeed = 0.f;
    bHadInput = false;
    ReleaseGrace = ReleaseSpeed = PivotCooldown = 0.f;
    PreviousInputDirection = FVector::ZeroVector;
    TravelTransition = NAME_None;
    TravelRemaining = 0.f;
    EndLead();
    Command = FPalmCapsuleCommand();
    bLeadConfirmed = bLeadTapped = false;
    StopHandedLeft = 0.f;

    bLeadAllowed = false;
    Withheld = FVector::ZeroVector;
}

bool FPalmMotionDriver::Resumed(const USkeletalMeshComponent* Leader, float Dt)
{
    const UWorld* World = Leader ? Leader->GetWorld() : nullptr;
    const AActor* Owner = Leader ? Leader->GetOwner() : nullptr;
    if (!World || !Owner) return false;
    const double Now = World->GetTimeSeconds();
    const FVector Here = Owner->GetActorLocation();

    const double Reach = ServicedAt >= 0. ? PalmRun2Game::Reach(Owner, 250., FMath::Max(double(Dt), Now - ServicedAt)) : 250.;
    const bool bGap = ServicedAt >= 0. && (Now - ServicedAt > FMath::Max(.12, 2.5 * double(Dt)) || FVector::DistSquared2D(Here, ServicedPlace) > FMath::Square(Reach));
    if (ServicedAt >= 0.) PalmRun2Game::Why(Owner, bGap, Now - ServicedAt, Dt, FVector::Dist2D(Here, ServicedPlace), Reach);
    ServicedAt = Now;
    ServicedPlace = Here;
    return bGap;
}

namespace
{
const FName LeadStart(TEXT("Start")), LeadStop(TEXT("Stop")), LeadReverse(TEXT("Reverse")), LeadTurnStart(TEXT("TurnStart")), LeadTurnInPlace(TEXT("TurnInPlace"));
const FName SlotWalkStart(TEXT("WalkStart")), SlotJogStart(TEXT("JogStart")), SlotSprintStart(TEXT("SprintStart"));
const FName SlotWalkStop(TEXT("WalkStop")), SlotJogStop(TEXT("JogStop")), SlotSprintStop(TEXT("SprintStop"));
const FName SlotWalkReverse(TEXT("WalkReverse")), SlotJogReverse(TEXT("JogReverse")), SlotSprintReverse(TEXT("SprintReverse"));

const FName SlotWalkQuarter(TEXT("WalkQuarter")), SlotJogQuarter(TEXT("JogQuarter")), SlotSprintQuarter(TEXT("SprintQuarter"));
const FName SlotWalkTurnStart(TEXT("WalkTurnStart")), SlotJogTurnStart(TEXT("JogTurnStart")), SlotSprintTurnStart(TEXT("SprintTurnStart"));
const FName SlotTurnInPlace(TEXT("TurnInPlace"));

constexpr double LeadSpeedWeight = .02;

constexpr float LeadOffsetSeconds = .25f;

constexpr float LeadStopNowCost = 450.f;

constexpr float LeadStraightDegrees = 50.f;

constexpr float LeadTurnLeastDegrees = 15.f;

constexpr float LeadQuarterLeastDegrees = 35.f;

constexpr float LeadQuarterMostCost = 2000.f;

constexpr float LeadTurnDoneDegrees = 25.f;

constexpr double LeadMirrorChangeCost = 400.;
}

FName FPalmMotionDriver::StopSlot(float AtSpeed) const
{
    return AtSpeed < 140.f ? SlotWalkStop : AtSpeed > SprintFrom - 55.f * SprintBand ? SlotSprintStop : SlotJogStop;
}

FName FPalmMotionDriver::ReverseSlot() const
{
    return Gait == EGroundGait::Sprint ? SlotSprintReverse : Gait == EGroundGait::Walk ? SlotWalkReverse : SlotJogReverse;
}

FName FPalmMotionDriver::QuarterSlot() const
{
    return Gait == EGroundGait::Sprint ? SlotSprintQuarter : Gait == EGroundGait::Walk ? SlotWalkQuarter : SlotJogQuarter;
}

void FPalmMotionDriver::NoteKeys(const FVector2D& Keys, double Now)
{
    KeysTurn = 0.f;
    const FVector2D Dir = Keys.GetSafeNormal();
    if (Dir.IsNearlyZero()) return;
    if (FVector2D::DotProduct(Dir, CandidateKeys) < .985)
    {
        CandidateKeys = Dir;
        CandidateSince = Now;
        if (!SteadyKeys.IsNearlyZero() && Now - SteadyAt <= .3)
        {
            const double Turn = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(SteadyKeys, Dir), FVector2D::DotProduct(SteadyKeys, Dir)));
            if (FMath::Abs(Turn) >= 60. && FMath::Abs(Turn) <= 125.)
            {
                KeysTurn = float(Turn);
                SteadyKeys = Dir;
                SteadyAt = Now;
            }
        }
    }
    if (FVector2D::DotProduct(Dir, SteadyKeys) >= .985) SteadyAt = Now;
    else if (Now - CandidateSince >= .12)
    {
        SteadyKeys = CandidateKeys;
        SteadyAt = Now;
    }
}

FName FPalmMotionDriver::TurnStartSlot(float DesiredSpeed) const
{
    return DesiredSpeed >= SprintFrom ? SlotSprintTurnStart : DesiredSpeed < JogFrom ? SlotWalkTurnStart : SlotJogTurnStart;
}

bool FPalmMotionDriver::BeginTurnInPlace(const ACharacter& Character, const FVector& Target, float Dt)
{
    const float Wanted = FMath::FindDeltaAngleDegrees(Character.GetActorForwardVector().GetSafeNormal2D().Rotation().Yaw, Target.Rotation().Yaw);
    if (Target.IsNearlyZero() || FMath::Abs(Wanted) < LeadTurnLeastDegrees) return false;
    float Time = 0.f, Cost = -1.f;
    bool bMirrored = false;
    const FPalmLead* Clip = MatchLead(SlotTurnInPlace, Character, 0.f, Wanted, Time, bMirrored, Cost);
    if (!Clip) return false;
    BeginLead(Clip, Time, bMirrored, 0.f, Dt);
    LeadCost = Cost;
    const float ClipYaw = (bMirrored ? -1.f : 1.f) * (Clip->YawAt(Clip->Length) - Clip->YawAt(Time));
    float Need = Wanted;
    if (Need * ClipYaw < 0.f) Need += ClipYaw > 0.f ? 360.f : -360.f;
    LeadYawScale = FMath::Abs(ClipYaw) > 1.f ? FMath::Clamp(Need / ClipYaw, .3f, 1.5f) : 1.f;
    LeadTarget = Target;
    return true;
}

int32 FPalmMotionDriver::Foresee(const ACharacter& Character, const FVector& InputDirection)
{
    Withheld = FVector::ZeroVector;
    if (Leads.IsEmpty() || !bLeadAllowed || Lead) return 0;
    if (PalmGait::Blocked() && PalmRun2Game::AtThing(Character) != 0) return 0;        // he pushes against something: there is no way to turn into
    if (InputDirection.IsNearlyZero())
        return bHadInput && Direction == 0 && PreviousSpeed > 45.f && FindLead(StopSlot(PreviousSpeed)) ? 1 : 0;
    if (PreviousSpeed > (Gait == EGroundGait::Walk ? 60.f : 140.f) && !PreviousInputDirection.IsNearlyZero() &&
        FVector::DotProduct(PreviousInputDirection, InputDirection) < -.55f &&
        FVector::DotProduct(Character.GetVelocity().GetSafeNormal2D(), InputDirection) < -.5f && FindLead(ReverseSlot()))
    {
        Withheld = InputDirection;
        return 2;
    }

    if (KeysTurn != 0.f && PreviousSpeed > (Gait == EGroundGait::Walk ? 60.f : 140.f) && FindLead(QuarterSlot()))
    {
        const float Off = FMath::FindDeltaAngleDegrees(Character.GetActorForwardVector().GetSafeNormal2D().Rotation().Yaw, InputDirection.Rotation().Yaw);
        if (FMath::Abs(Off) >= LeadQuarterLeastDegrees && FMath::Abs(Off) <= 135.f)
        {
            Withheld = InputDirection;
            return 2;
        }
    }

    if (!bHadInput && PreviousSpeed < 55.f)
    {
        const float Off = FMath::FindDeltaAngleDegrees(Character.GetActorForwardVector().GetSafeNormal2D().Rotation().Yaw, InputDirection.Rotation().Yaw);
        if (FMath::Abs(Off) > LeadStraightDegrees && FindLead(TurnStartSlot(Character.GetCharacterMovement()->GetMaxSpeed())))
        {
            Withheld = InputDirection;
            return 2;
        }
    }
    return 0;
}

const FPalmLead* FPalmMotionDriver::FindLead(FName Slot) const
{
    for (const FPalmLead& Candidate : Leads)
        if (Candidate.Slot == Slot) return &Candidate;
    return nullptr;
}

const FPalmLead* FPalmMotionDriver::MatchLead(FName Slot, const ACharacter& Character, float Speed, float WantedYaw,
    float& OutTime, bool& bOutMirror, float& OutCost) const
{
    const USkeletalMeshComponent* Mesh = Character.GetMesh();
    const auto* Instance = Mesh ? Cast<UPalmMotionAnimInstance>(Mesh->GetAnimInstance()) : nullptr;
    const bool bMeasured = Instance && Instance->bMeasured;
    const FPalmLead* Best = nullptr;
    double BestCost = TNumericLimits<double>::Max();
    for (const FPalmLead& Candidate : Leads)
    {
        if (Candidate.Slot != Slot) continue;
        for (int32 Side = 0; Side < (Candidate.bMirror ? 2 : 1); ++Side)
        {
            float From = Candidate.From, To = Candidate.To;
            PalmGait::Window(Candidate, From, To);
            const float Pace = Candidate.Rate * PalmGait::Pace(Candidate);
            float Time = From;
            double Cost = 0.;
            if (bMeasured && To > From)
            {

                FVector Ankles[2] = {Instance->MeasuredAnkles[0], Instance->MeasuredAnkles[1]};
                FVector Velocity[2] = {Instance->MeasuredVelocities[0], Instance->MeasuredVelocities[1]};
                if (Side)
                {
                    Swap(Ankles[0], Ankles[1]);
                    Swap(Velocity[0], Velocity[1]);
                    for (int32 I = 0; I < 2; ++I) { Ankles[I].X = -Ankles[I].X; Velocity[I].X = -Velocity[I].X; }
                }
                Cost = MatchEntry(*Candidate.Sequence, Ankles, Velocity, From, To, Pace, Time,
                    [&Candidate, Pace, Speed](float At)
                    {
                        const double Miss = Candidate.SpeedAt(At) * Pace - Speed;
                        return LeadSpeedWeight * Miss * Miss;
                    });
                if (Cost < 0.) { Cost = 0.; Time = From; }
            }
            else if ((Side != 0) != bMirror) Cost += LeadMirrorChangeCost;
            if (Candidate.Role == LeadReverse || Candidate.Role == LeadTurnStart || Candidate.Role == LeadTurnInPlace)
            {
                const float ClipYaw = (Side ? -1.f : 1.f) * (Candidate.YawAt(Candidate.Length) - Candidate.YawAt(Time));
                if (FMath::Abs(ClipYaw) > 1.f)
                {
                    float Need = WantedYaw;
                    if (Need * ClipYaw < 0.f) Need += ClipYaw > 0.f ? 360.f : -360.f;
                    const double Off = FMath::Abs(Need - ClipYaw);
                    Cost += .5 * Off * Off;
                    if (FMath::Abs(Need) > 180.f) Cost += 30. * (FMath::Abs(Need) - 180.);
                }
            }
            if (Cost < BestCost)
            {
                BestCost = Cost;
                Best = &Candidate;
                OutTime = Time;
                bOutMirror = Side != 0;
            }
        }
    }
    OutCost = Best ? float(BestCost) : -1.f;
    return Best;
}

void FPalmMotionDriver::BeginLead(const FPalmLead* Clip, float Time, bool bMirrored, float Speed, float Dt)
{
    Lead = Clip;

    const float Pace = Clip->Rate * PalmGait::Pace(*Clip);
    LeadTime = FMath::Max(0.f, Time - Pace * Dt);
    LeadStopAt = -1.f;
    bMirror = bMirrored;
    LeadYawScale = 1.f;
    LeadTarget = FVector::ZeroVector;

    LeadOffset = Clip->Role == LeadStop || Clip->Role == LeadReverse ? Speed - Clip->SpeedAt(Time) * Pace : 0.f;
    LeadAsked = LeadStalled = 0.f;
    LeadOffsetLeft = Clip->Fade > 0.f ? Clip->Fade : LeadOffsetSeconds;
    bDropPlants = Clip->bUnplant;

    LeadCap = Clip->Role == LeadStop || Clip->Role == LeadReverse ? Speed : 0.f;
    LeadCapUntil = Clip->End;
    if (LeadCap > 0.f)
    {
        float Slowest = TNumericLimits<float>::Max();
        for (float At = Time; At <= Clip->End; At += 1.f / 60.f)
        {
            const float Now = Clip->SpeedAt(At);
            if (Now < Slowest - .5f) { Slowest = Now; LeadCapUntil = At; }
        }
    }
}

void FPalmMotionDriver::EndLead()
{
    Lead = nullptr;
    LeadStopAt = -1.f;
    LeadOffset = LeadOffsetLeft = LeadCap = 0.f;
}

bool FPalmMotionDriver::UpdateLead(ACharacter& Character, bool bAllowed, bool bHasInput, bool bForwardInput, bool bFlip, bool bQuarter,
    const FVector& Intent, float Speed, float DesiredSpeed, float Dt)
{
    Command = FPalmCapsuleCommand();
    if (Leads.IsEmpty() || !bAllowed || Dt <= UE_SMALL_NUMBER) bLeadConfirmed = bLeadTapped = false;
    if (Leads.IsEmpty()) return false;
    bLeadAllowed = bAllowed;
    if (!bAllowed || Dt <= UE_SMALL_NUMBER)
    {
        EndLead();
        return false;
    }

    const bool bPressed = bHasInput && !bHadInput;
    const bool bReleased = !bHasInput && bHadInput;
    float Grace = ReleaseGrace, LetGoSpeed = ReleaseSpeed;
    if (bReleased) { Grace = .075f; LetGoSpeed = PreviousSpeed; }
    if (bHasInput) Grace = 0.f;

    if (bHasInput || bReleased) bLeadConfirmed = bLeadTapped = false;
    bool bCommitStop = !bHasInput && Grace > 0.f && Grace <= Dt;
    if (!bHasInput && Grace > 0.f && !bCommitStop && !bLeadConfirmed && Direction == 0 && LetGoSpeed > 45.f)
        if (const FPalmLead* Stop = FindLead(StopSlot(LetGoSpeed)))
            bCommitStop = Stop->Grace >= 0.f && .075f - Grace + Dt >= Stop->Grace - .0001f;
    bCommitStop = bCommitStop && !bLeadConfirmed && !bLeadTapped;
    if (bCommitStop) bLeadConfirmed = true;
    bool bInGrace = !bHasInput && Grace > 0.f && !bLeadConfirmed && !bLeadTapped;
    const FVector Facing = Character.GetActorForwardVector().GetSafeNormal2D();
    const FName DesiredStart = DesiredSpeed >= SprintFrom ? SlotSprintStart : DesiredSpeed < JogFrom ? SlotWalkStart : SlotJogStart;

    auto BeginStop = [&](FName Slot, float AtSpeed, float Most = TNumericLimits<float>::Max())
    {
        float Time = 0.f, Cost = -1.f;
        bool bMirrored = false;
        const FPalmLead* Clip = MatchLead(Slot, Character, AtSpeed, 0.f, Time, bMirrored, Cost);
        if (!Clip || Cost > Most) return false;
        BeginLead(Clip, Time, bMirrored, AtSpeed, Dt);
        if (const float Later = PalmLoco2A::EntryTime(*Clip, Time, Dt); Later != Time) BeginLead(Clip, Later, bMirrored, AtSpeed, Dt);
        LeadCost = Cost;
        return true;
    };

    auto StopAfter = [&](FName Slot)
    {
        if (const FName Mine = PalmLoco2A::StopAfterStart(Slot, Leads); !Mine.IsNone()) return Mine;
        const FString Name = Slot.ToString();
        return Name.StartsWith(TEXT("Walk")) ? SlotWalkStop : Name.StartsWith(TEXT("Jog")) ? SlotJogStop : Name.StartsWith(TEXT("Sprint")) ? SlotSprintStop : StopSlot(Speed);
    };

    bool bSteered = false;
    if (Lead)
    {
        const FName Role = Lead->Role;
        if (Role == LeadStop || Role == LeadTurnInPlace)
        {
            if (bHasInput) EndLead();
        }
        else
        {
            if (bHasInput) LeadStopAt = -1.f;
            else if (bReleased && Role == LeadStart && Lead->Tap >= 0.f && LeadTime < Lead->Tap)
            {

                EndLead();
                bLeadTapped = true;
                bCommitStop = bInGrace = false;
            }
            else if (bCommitStop && LeadStopAt < 0.f)
            {

                auto TurnLeft = [&](float At)
                {
                    return Role == LeadStart ? 0.f : FMath::Abs(LeadYawScale * (Lead->YawAt(Lead->End) - Lead->YawAt(At)));
                };
                const bool bMidTurn = TurnLeft(LeadTime) > LeadTurnDoneDegrees;
                if (LeadTime < Lead->Hold || (Role == LeadTurnStart && bMidTurn && Speed < 60.f))
                {

                    const FVector Target = Role == LeadTurnStart ? LeadTarget : FVector::ZeroVector;
                    const FName After = StopAfter(Lead->Slot);
                    const float Hold = Lead->Hold, HandOver = Lead->End;
                    EndLead();

                    const bool bWholeHold = Role == LeadStart && Hold >= HandOver - .01f;
                    if (!BeginTurnInPlace(Character, Target, Dt) && Role == LeadStart && Speed > 100.f && !bWholeHold) BeginStop(After, Speed);
                }
                else if (!bMidTurn && Speed > 45.f && BeginStop(StopAfter(Lead->Slot), Speed, LeadStopNowCost)) {   }
                else
                {

                    LeadStopAt = bMidTurn ? Lead->End : LeadTime;
                    for (const float Step : Lead->Steps)
                        if (Step >= LeadTime - .001f && TurnLeft(Step) <= LeadTurnDoneDegrees) { LeadStopAt = Step; break; }
                }
            }
            if (Lead && Role == LeadStart && bHasInput && Lead->Slot != DesiredStart) EndLead();
            if (Lead && Role == LeadTurnStart && bHasInput && Lead->Slot != TurnStartSlot(DesiredSpeed)) EndLead();

            if (Lead && Role == LeadStart && bHasInput && (bFlip || FVector::DotProduct(Facing, Intent) < -.2f))
            {
                EndLead();
                bSteered = true;
            }
            if (Lead && Role != LeadStart && bHasInput && !LeadTarget.IsNearlyZero() && FVector::DotProduct(Intent, LeadTarget) < .3f)
            {
                EndLead();
                bSteered = true;
            }
            if (Lead && LeadStopAt >= 0.f && LeadTime >= LeadStopAt - .001f)
            {
                const FName Next = StopAfter(Lead->Slot);
                EndLead();
                if (Speed > 45.f) BeginStop(Next, Speed);
            }
        }
    }

    if (!Lead)
    {
        const float Off = bHasInput ? FMath::FindDeltaAngleDegrees(Facing.Rotation().Yaw, Intent.Rotation().Yaw) : 0.f;
        if (bPressed && PreviousSpeed < 55.f && FMath::Abs(Off) <= LeadStraightDegrees)
        {
            if (const FPalmLead* Clip = FindLead(DesiredStart))
            {
                BeginLead(Clip, Clip->From, bMirror, Speed, Dt);
                LeadCost = -1.f;
            }
        }
        else if ((bPressed || bSteered) && PreviousSpeed < 55.f && FMath::Abs(Off) > LeadStraightDegrees)
        {

            float Time = 0.f, Cost = -1.f;
            bool bMirrored = false;
            if (const FPalmLead* Clip = MatchLead(TurnStartSlot(DesiredSpeed), Character, Speed, Off, Time, bMirrored, Cost))
            {
                BeginLead(Clip, Time, bMirrored, Speed, Dt);
                LeadCost = Cost;
                const float ClipYaw = (bMirrored ? -1.f : 1.f) * (Clip->YawAt(Clip->Length) - Clip->YawAt(Time));
                float Need = Off;
                if (Need * ClipYaw < 0.f) Need += ClipYaw > 0.f ? 360.f : -360.f;
                LeadYawScale = FMath::Abs(ClipYaw) > 1.f ? FMath::Clamp(Need / ClipYaw, .5f, 1.5f) : 1.f;
                LeadTarget = Intent;
            }
        }
        else if (bFlip && FVector::DotProduct(Character.GetVelocity().GetSafeNormal2D(), Intent) < -.5f)
        {

            const FName Slot = ReverseSlot();
            const float Wanted = FMath::FindDeltaAngleDegrees(Facing.Rotation().Yaw, Intent.Rotation().Yaw);
            float Time = 0.f, Cost = -1.f;
            bool bMirrored = false;

            const float Before = FMath::Max(Speed, PreviousSpeed);
            if (const FPalmLead* Clip = MatchLead(Slot, Character, Before, Wanted, Time, bMirrored, Cost))
            {
                BeginLead(Clip, Time, bMirrored, Before, Dt);
                LeadCost = Cost;
                const float ClipYaw = (bMirrored ? -1.f : 1.f) * (Clip->YawAt(Clip->Length) - Clip->YawAt(Time));
                float Need = Wanted;
                if (Need * ClipYaw < 0.f) Need += ClipYaw > 0.f ? 360.f : -360.f;
                LeadYawScale = FMath::Abs(ClipYaw) > 1.f ? FMath::Clamp(Need / ClipYaw, .75f, 1.25f) : 1.f;
                LeadTarget = Intent;
            }
        }
        else if (bQuarter && FMath::Abs(Off) >= LeadQuarterLeastDegrees && FMath::Abs(Off) <= 135.f && FindLead(QuarterSlot()))
        {

            float Time = 0.f, Cost = -1.f;
            bool bMirrored = false;
            const float Before = FMath::Max(Speed, PreviousSpeed);

            const FPalmLead* Clip = MatchLead(QuarterSlot(), Character, Before, Off, Time, bMirrored, Cost);
            if (Clip && Cost <= LeadQuarterMostCost)
            {
                BeginLead(Clip, Time, bMirrored, Before, Dt);
                LeadCost = Cost;
                const float ClipYaw = (bMirrored ? -1.f : 1.f) * (Clip->YawAt(Clip->Length) - Clip->YawAt(Time));
                LeadYawScale = FMath::Abs(ClipYaw) > 1.f && Off * ClipYaw > 0.f ? FMath::Clamp(Off / ClipYaw, .4f, 1.5f) : 1.f;
                LeadTarget = Intent;
            }
        }
        else if (bCommitStop && LetGoSpeed > 45.f && Direction == 0)
            BeginStop(StopSlot(LetGoSpeed), LetGoSpeed);
    }

    if (!Lead)
    {

        if (bInGrace && LetGoSpeed > 45.f && Direction == 0 && FindLead(StopSlot(LetGoSpeed)))
        {
            const FVector Course = Character.GetVelocity().GetSafeNormal2D();
            Command.bActive = true;
            Command.Velocity = (Course.IsNearlyZero() ? Facing : Course) * LetGoSpeed;
        }
        return false;
    }

    const FVector Here = Character.GetActorLocation();
    if (LeadAsked > 30.f && FVector::Dist2D(Here, LeadPlace) < .2f * LeadAsked * Dt) LeadStalled += Dt;
    else LeadStalled = 0.f;
    LeadPlace = Here;
    if (LeadStalled > .15f)
    {
        EndLead();
        return false;
    }

    const float Shown = LeadTime;
    const float LeadPace = Lead->Rate * PalmGait::Pace(*Lead);
    if (Shown + LeadPace * Dt > Lead->End + .0001f)
    {
        StopHandedLeft = Lead->Role == LeadStop ? .25f : 0.f;
        EndLead();
        return false;
    }
    LeadTime = Shown + LeadPace * Dt;
    const float Side = bMirror ? -1.f : 1.f;

    const FVector2D Step = (Lead->PathAt(LeadTime) - Lead->PathAt(Shown)).GetRotated(-Lead->YawAt(Shown)) * double(Lead->Travel);
    FVector Move = Character.GetActorRotation().RotateVector(FVector(Step.Y, -Step.X * Side, 0.));
    Move.Z = 0.;
    LeadStepNow = Move;
    bLeadStepNow = true;
    if (LeadOffsetLeft > 0.f)
    {
        Move += Facing * (LeadOffset * (LeadOffsetLeft / (Lead->Fade > 0.f ? Lead->Fade : LeadOffsetSeconds)) * Dt);
        LeadOffsetLeft = FMath::Max(0.f, LeadOffsetLeft - Dt);
    }
    if (LeadCap > 0.f)
    {
        const double Asked = Move.Size2D() / Dt;
        if (Asked > LeadCap) Move *= LeadCap / Asked;
        if (LeadTime >= LeadCapUntil) LeadCap = 0.f;
    }
    Command.bActive = true;
    Command.Velocity = Move / Dt;
    LeadAsked = float(Command.Velocity.Size2D());

    if (Lead->Role != LeadStart)
    {
        Command.bOwnYaw = true;
        if (Lead->Role != LeadStop) Command.YawStep = Side * LeadYawScale * (Lead->YawAt(LeadTime) - Lead->YawAt(Shown));
    }
    return true;
}

UAnimSequence* FPalmMotionDriver::UpdateTravel(bool bEligible, bool bHasInput, bool bForwardInput, bool bPivot, float Speed, float DesiredSpeed, float Dt)
{
    const bool bPressed = bHasInput && !bHadInput;
    const bool bReleased = !bHasInput && bHadInput;
    const bool bStarting = TravelTransition == WalkStart || TravelTransition == JogStart || TravelTransition == SprintStart;
    const FName DesiredStart = DesiredSpeed >= SprintFrom ? SprintStart : DesiredSpeed < JogFrom ? WalkStart : JogStart;
    FName NewTransition;
    PivotCooldown = FMath::Max(0.f, PivotCooldown - Dt);

    if (bReleased) { ReleaseGrace = .075f; ReleaseSpeed = PreviousSpeed; }
    if (bHasInput) ReleaseGrace = 0.f;
    const bool bCommitStop = !bHasInput && ReleaseGrace > 0.f && ReleaseGrace <= Dt;
    ReleaseGrace = FMath::Max(0.f,ReleaseGrace - Dt);
    if (bEligible)
    {
        if (bPressed && bForwardInput && PreviousSpeed < 55.f)
            NewTransition = DesiredStart;
        if (bPivot && PivotCooldown <= 0.f && Clips.Contains(JogPivot))
        {
            NewTransition = JogPivot;
            PivotCooldown = .56f;
        }
        if (bCommitStop && ReleaseSpeed > 45.f && Direction == 0 && !bLeadTapped)
        {
            if (ReleaseSpeed < 140.f) NewTransition = WalkStop;
            else if (ReleaseSpeed > SprintFrom - 55.f * SprintBand) NewTransition = SprintStop;
            else NewTransition = JogStop;
        }
    }
    bHadInput = bHasInput;
    PreviousSpeed = Speed;
    TravelRemaining -= Dt;
    if (!bEligible || TravelRemaining <= 0.f || (TravelTransition != JogPivot && ((bStarting && (!bForwardInput || DesiredStart != TravelTransition)) || bStarting != bHasInput)) || (TravelTransition == JogPivot && !bHasInput && bCommitStop))
        TravelTransition = NAME_None;

    if (UAnimSequence* Clip = Clips.FindRef(NewTransition))
    {
        TravelTransition = NewTransition;
        const float ClipLength = Clip->GetPlayLength();
        const auto Window = TravelWindow(NewTransition, bFemale);
        const float Start = FMath::Min(Window.Start, ClipLength);
        TravelRate = Window.Rate;
        TravelRemaining = (FMath::Min(Window.End, ClipLength) - Start) / TravelRate;
        TravelStartPhase = Start / FMath::Max(ClipLength, KINDA_SMALL_NUMBER);
    }
    return Clips.FindRef(TravelTransition);
}

bool FPalmMotionDriver::BeginStrike(const FPalmMeleeStrike& Spec, const ACharacter& Character)
{
    const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
    const USkeletalMeshComponent* Leader = Character.GetMesh();
    const USkeletalMesh* Body = Leader ? Leader->GetSkeletalMeshAsset() : nullptr;
    if (!Spec.Clip || !Body || !Movement || !Movement->IsMovingOnGround() || Character.bIsCrouched) return false;
    if (Spec.Clip->GetSkeleton() != Body->GetSkeleton() || Spec.Clip->IsValidAdditive()) return false;
    const float Length = Spec.Clip->GetPlayLength();
    Strike = Spec;
    Strike.End = Spec.End < 0.f ? Length : FMath::Clamp(Spec.End, 0.f, Length);
    Strike.From = FMath::Clamp(Spec.From, 0.f, Strike.End);
    Strike.Contact = FMath::Clamp(Spec.Contact, Strike.From, Strike.End);
    Strike.Windup = Spec.Windup > 0.f ? Spec.Windup : FMath::Max(Strike.Contact - Strike.From, .01f);
    Strike.Hold = FMath::Max(Spec.Hold, 0.f);
    Strike.Recover = FMath::Clamp(Spec.Recover, .25f, 4.f);
    Strike.Back = FMath::Max(Spec.Back, 0.f);
    Strike.Free = FMath::Max(Spec.Free, 0.f);
    Strike.Blend = FMath::Clamp(Spec.Blend, 0.f, 1.f);
    Strike.Step = FMath::Clamp(Spec.Step, 0.f, 2.f);
    StrikeClip = Spec.Clip;
    StrikeAge = 0.f;
    StrikeTime = Strike.From;
    StrikePhase = 0;
    StrikeCarry = FVector(Character.GetVelocity().X, Character.GetVelocity().Y, 0.);
    return true;
}

bool FPalmMotionDriver::UpdateStrike(ACharacter& Character, bool bHasInput, float Dt, FPalmCapsuleCommand& Ask)
{
    const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
    if (!Movement || !Movement->IsMovingOnGround() || Character.bIsCrouched)
    {
        EndStrike();
        return false;
    }
    Ask.bActive = true;
    Ask.bOwnYaw = true;
    if (Dt <= UE_SMALL_NUMBER) return true;
    const float Shown = StrikeTime;
    StrikeAge += Dt;
    if (StrikePhase == 0)
    {

        if (StrikeAge >= Strike.Windup - 1.e-4f)
        {
            StrikeAge = Strike.Windup;
            StrikePhase = 1;
        }
    }
    else if (StrikePhase == 1)
    {

        StrikePhase = 2;
        ++StrikeLanded;
    }
    const float AfterHold = StrikeAge - Strike.Windup - Strike.Hold;
    float Time = Strike.Contact;
    bool bOver = false;
    if (StrikeAge < Strike.Windup) Time = Strike.From + (Strike.Contact - Strike.From) * (StrikeAge / Strike.Windup);
    else if (AfterHold > 0.f && Strike.Back > 0.f)
    {

        Time = Strike.Contact - (Strike.Contact - Strike.From) * FMath::Min(AfterHold / Strike.Back, 1.f);
        bOver = AfterHold >= Strike.Back;
    }
    else if (AfterHold > 0.f)
    {
        Time = Strike.Contact + AfterHold * Strike.Recover;
        bOver = Time >= Strike.End - 1.e-4f;
    }
    if (StrikePhase == 2 && (bOver || (bHasInput && AfterHold >= Strike.Free)))
    {
        EndStrike();

        Ask.bActive = true;
        Ask.bOwnYaw = false;
        Ask.Velocity = FVector::ZeroVector;
        Ask.YawStep = 0.f;
        return false;
    }
    StrikeTime = FMath::Clamp(Time, Strike.From, Strike.End);

    const FTransform Before = StrikeClip->ExtractRootTrackTransform(FAnimExtractContext(double(Shown)), nullptr);
    const FTransform After = StrikeClip->ExtractRootTrackTransform(FAnimExtractContext(double(StrikeTime)), nullptr);
    const float YawBefore = float(Before.GetRotation().Rotator().Yaw);
    const FVector2D Step = FVector2D(After.GetTranslation().X - Before.GetTranslation().X, After.GetTranslation().Y - Before.GetTranslation().Y)
        .GetRotated(-YawBefore) * double(Strike.Step);
    FVector Move = Character.GetActorRotation().RotateVector(FVector(Step.Y, -Step.X, 0.));
    Move.Z = 0.;

    if (StrikePhase == 2 && AfterHold > 0.f && (Strike.Back <= 0.f || bHasInput)) Move = FVector::ZeroVector;
    LeadStepNow = Move;
    bLeadStepNow = true;
    Ask.Velocity = Move / Dt;
    if (Strike.Carry > 0.f && StrikeAge < Strike.Carry) Ask.Velocity += StrikeCarry * (1.f - StrikeAge / Strike.Carry);
    Ask.YawStep = FMath::FindDeltaAngleDegrees(YawBefore, float(After.GetRotation().Rotator().Yaw));
    return true;
}

void FPalmMotionDriver::Update(ACharacter& Character, float Dt)
{
    USkeletalMeshComponent* Leader = Character.GetMesh();
    SyncPlan(Leader);
    LoopDivisor = LoopLeast = LoopMost = 0.f;
    bStandNow = bLeadStepNow = bFeetLoopNow = bAimsNow = bArmedNow = false;
    LeadStepNow = FVector::ZeroVector;

    if (Resumed(Leader, Dt)) Displaced();
    if (Clips.IsEmpty()) { Suspend(Leader); return; }
    if (bSaysNow) { bSaysNow = false; UPalmGaze::Say(&Character, Character.IsPlayerControlled() ? .9f : FMath::Clamp(ActionLeft * .7f, 1.3f, 3.2f) * FMath::FRandRange(.85f, 1.15f)); }

    const auto* Movement = Character.GetCharacterMovement();
    const int32 AtThing = PalmRun2Game::AtThing(Character);
    const FVector Local = AtThing ? FVector::ZeroVector : Character.GetActorRotation().UnrotateVector(Character.GetVelocity());
    const float Speed = Local.Size2D();
    const bool bFalling = Movement->IsFalling();

    FVector Keys = AtThing == 2 ? FVector::ZeroVector : Movement->GetCurrentAcceleration();
    if (!Withheld.IsNearlyZero())
    {
        if (Keys.SizeSquared2D() <= 1.f) Keys = Withheld * 8.f;
        Withheld = FVector::ZeroVector;
    }
    const FVector Acceleration = Character.GetActorRotation().UnrotateVector(Keys);
    const bool bHasInput = Acceleration.SizeSquared2D() > 1.f;
    bool bMoving = Speed > (Gait == EGroundGait::Idle ? 16.f : 9.f);
    const bool bForwardInput = bHasInput && Acceleration.X > FMath::Abs(Acceleration.Y);

    if (StopHandedLeft > 0.f && (bHasInput || Speed <= 9.f)) StopHandedLeft = 0.f;
    if (bFalling) PeakFallSpeed = FMath::Max(PeakFallSpeed, static_cast<float>(-Character.GetVelocity().Z));
    else if (bWasFalling)
    {

        if (Movement->IsMovingOnGround() && PeakFallSpeed > 190.f)
        {
            Gesture(Land);
            MovingLandingDuration = FMath::GetMappedRangeValueClamped(FVector2f(220.f, 850.f), FVector2f(.11f, .25f), PeakFallSpeed);
        }
        PeakFallSpeed = 0.f;
    }
    bWasFalling = bFalling;

    FPalmCapsuleCommand StrikeAsk;
    bStrikeNow = StrikeClip && UpdateStrike(Character, bHasInput, Dt, StrikeAsk);
    if (bStrikeNow) Action = NAME_None;
    if (bFalling || Character.bIsCrouched || ((bMoving || bHasInput) && Action != Land)) Action = NAME_None;
    if (!Action.IsNone())
    {

        if (Action == Land && bMoving) ActionLeft = FMath::Min(ActionLeft, MovingLandingDuration);
        ActionLeft -= Dt;
        if (ActionLeft <= 0.f) Action = NAME_None;
    }

    const bool bTravelEligible = Movement->IsMovingOnGround() && !Character.bIsCrouched && Action.IsNone() && !bStrikeNow;
    const FVector Intent = Keys.GetSafeNormal2D();
    const bool bPivot = Character.IsPlayerControlled() && bTravelEligible && bHasInput && Speed > 140.f &&
        !PreviousInputDirection.IsNearlyZero() && FVector::DotProduct(PreviousInputDirection, Intent) < -.55f;

    const bool bFlip = Character.IsPlayerControlled() && bTravelEligible && bHasInput &&
        FMath::Max(Speed, PreviousSpeed) > (Gait == EGroundGait::Walk ? 60.f : 140.f) &&
        !PreviousInputDirection.IsNearlyZero() && FVector::DotProduct(PreviousInputDirection, Intent) < -.55f;
    if (bHasInput) PreviousInputDirection = Intent;
    else if (Speed < 12.f) PreviousInputDirection = FVector::ZeroVector;

    const bool bQuarter = KeysTurn != 0.f && Character.IsPlayerControlled() && bTravelEligible && bHasInput && !bFlip &&
        FMath::Max(Speed, PreviousSpeed) > (Gait == EGroundGait::Walk ? 60.f : 140.f);
    KeysTurn = 0.f;

    const bool bLeads = UpdateLead(Character, bTravelEligible && Character.IsPlayerControlled() && !Character.bUseControllerRotationYaw,
        bHasInput, bForwardInput, bFlip, bQuarter, Intent, Speed, Movement->GetMaxSpeed(), Dt);
    if (bStrikeNow || StrikeAsk.bActive) Command = StrikeAsk;
    if (StopHandedLeft > 0.f)
    {
        bMoving = false;
        StopHandedLeft -= Dt;
    }

    const bool bOldPivot = bPivot && !(bLeadAllowed && FindLead(ReverseSlot()));
    UAnimSequence* Transition = UpdateTravel(bTravelEligible && !bLeads, bHasInput, bForwardInput, bOldPivot, Speed, Movement->GetMaxSpeed(), Dt);

    const bool bCoastingToStop = !bHasInput && ReleaseGrace > 0.f && bTravelEligible;
    if (!bMoving)
        Gait = EGroundGait::Idle;
    else if (!bCoastingToStop)
    {

        const float Angle = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
        if (Gait == EGroundGait::Idle || FMath::Abs(FMath::FindDeltaAngleDegrees(Direction * 45.f, Angle)) > 29.f)
            Direction = (FMath::RoundToInt(Angle / 45.f) + 8) % 8;

        const bool bPlayerIntent = Character.IsPlayerControlled() && bHasInput && !PalmRun2Game::Held(Character);
        const float DesiredSpeed = Movement->GetMaxSpeed();

        const bool bJog = bPlayerIntent ? DesiredSpeed >= JogFrom : Speed > JogFrom + (Gait == EGroundGait::Walk || Gait == EGroundGait::Idle ? 10.f : -13.f);
        const bool bSprint = bPlayerIntent ? (DesiredSpeed >= SprintFrom && Speed > SprintFrom - (Gait == EGroundGait::Sprint ? 100.f : 40.f) * SprintBand)
                                           : Speed > SprintFrom + (Gait == EGroundGait::Sprint ? -25.f : 15.f) * SprintBand;
        Gait = bSprint ? EGroundGait::Sprint : bJog ? EGroundGait::Jog : EGroundGait::Walk;
    }

    const bool bLowClips = Character.bIsCrouched && !FPalmCrouchPose::On();        // else he plays what he would on his feet, and the pose lets him down
    bool bLoop = true, bGait = false;
    float Rate = 1.f, BlendSeconds = .22f, StartPhase = 0.f;
    float Explicit = -1.f;
    bool bKeepMirror = false;
    UAnimSequence* Sequence = nullptr;
    if (bStrikeNow)
    {

        Sequence = StrikeClip;
        bLoop = false;
        BlendSeconds = Strike.Blend;
        Explicit = StrikeTime;
    }
    else if (bFalling)
    {
        Sequence = Clips.FindRef(Local.Z > 0.f ? JumpStart : Fall);
        bLoop = Local.Z <= 0.f;
        BlendSeconds = .095f;
    }
    else if (!Action.IsNone())
    {
        Sequence = Clips.FindRef(Action);
        bLoop = false;
        BlendSeconds = Action == Land ? .1f : .16f;
    }
    else if (bLeads && Lead)
    {

        Sequence = Lead->Sequence;
        bLoop = false;
        Rate = Lead->Rate * PalmGait::Pace(*Lead);
        BlendSeconds = Lead->Blend;
        Explicit = LeadTime;
        bKeepMirror = true;
    }
    else if (Transition)
    {
        Sequence = Transition;
        bLoop = false;
        StartPhase = TravelStartPhase;
        Rate = TravelRate;
        BlendSeconds = TravelTransition == JogPivot ? .09f : .12f;
    }
    else if (!bMoving)
    {
        Sequence = Clips.FindRef(bLowClips ? CrouchIdle : Idle);
        BlendSeconds = .28f;
        StartPhase = (PresetIndex * 37 % 100) * .01f;

        if (!Leads.IsEmpty() && !bLowClips)
        {
            StartPhase = 0.f;
            bKeepMirror = bTravelEligible;
        }
        bStandNow = !Character.bIsCrouched && bTravelEligible;
        if (!bLowClips && PresetIndex % 3 != 0)
            if (auto* Variant = Clips.FindRef(PresetIndex % 3 == 1 ? Idle2 : Idle3).Get()) Sequence = Variant;
    }
    else
    {
        const FPalmGait& Cycle = bLowClips ? CrouchWalk : Gait == EGroundGait::Walk ? Walk : Jog;
        FName State = Cycle.Keys[Direction];
        if (!bLowClips && Gait == EGroundGait::Sprint)
        {

            if (Direction == 0 && Clips.Contains(Sprint)) State = Sprint;
            else if (Clips.Contains(SprintAround.Keys[Direction])) State = SprintAround.Keys[Direction];
        }
        if (!Clips.Contains(State)) State = Cycle.Keys[0];
        Sequence = Clips.FindRef(State);
        const float CapturedSpeed = Speeds.FindRef(State);
        const float DefaultSpeed = State == Sprint ? 690.f : bLowClips ? 145.f : Speed < 225.f ? 150.f : 380.f;

        Rate = CapturedSpeed > 0.f ? FMath::Clamp(Speed / CapturedSpeed, .05f, 3.1f)
                                   : FMath::Clamp(Speed / DefaultSpeed, .55f, 1.85f);
        bGait = true;
        bFeetLoopNow = !bLowClips;

        LoopDivisor = CapturedSpeed > 0.f ? CapturedSpeed : DefaultSpeed;
        LoopLeast = CapturedSpeed > 0.f ? .05f : .55f;
        LoopMost = CapturedSpeed > 0.f ? 3.1f : 1.85f;
    }

    if (!bKeepMirror) bMirror = false;
    Apply(Leader, Sequence, bLoop, Rate, bGait, StartPhase, BlendSeconds, Explicit);
    PalmRun2B::Tell(Leader, PalmRun2Game::Gait2(Character, PalmRun2Game::Gait(Character, bGait && !Lead && !Character.bIsCrouched && Direction == 0 ? (Gait == EGroundGait::Sprint ? 2 : Gait == EGroundGait::Jog ? 1 : 0) : 0,
        bGait && !Lead && !Character.bIsCrouched && Gait == EGroundGait::Sprint, Local, Dt), bGait && !Lead && !Character.bIsCrouched, Dt));
    if (bLeadCapable)
        if (auto* Instance = Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance()))
        {
            Instance->LeadRole = Lead ? Lead->Role : FName();
            Instance->LeadSlot = Lead ? Lead->Slot : FName();
            Instance->LeadTime = Lead ? LeadTime : -1.f;
            Instance->LeadEntryCost = Lead ? LeadCost : -1.f;
            Instance->LeadCommandSpeed = Command.bActive ? float(Command.Velocity.Size2D()) : -1.f;
        }
}

void FPalmMotionDriver::EquipmentPose(USkeletalMeshComponent* Leader, UAnimSequence* Sequence, bool bMoving, float Rate)
{
    if (Resumed(Leader, 0.f)) bFeetMoved = true;
    Action = NAME_None;
    bWasFalling = false;
    PeakFallSpeed = 0.f;
    ResetTravel();
    bMirror = false;
    SyncPlan(Leader);
    LoopDivisor = LoopLeast = LoopMost = 0.f;
    bStandNow = bLeadStepNow = bFeetLoopNow = bAimsNow = bArmedNow = false;
    LeadStepNow = FVector::ZeroVector;

    if (bMoving)
    {
        bHadInput = true;
        PreviousSpeed = Leader->GetOwner()->GetVelocity().Size2D();
        Gait = PreviousSpeed >= JogFrom ? EGroundGait::Jog : EGroundGait::Walk;
    }

    bStrikeNow = false;
    if (StrikeClip)
    {
        ACharacter* Owner = Cast<ACharacter>(Leader->GetOwner());
        const UCharacterMovementComponent* Movement = Owner ? Owner->GetCharacterMovement() : nullptr;
        const UWorld* World = Leader->GetWorld();
        FPalmCapsuleCommand StrikeAsk;
        if (!Movement || !World) EndStrike();
        else if (UpdateStrike(*Owner, Movement->GetCurrentAcceleration().SizeSquared2D() > 1., World->GetDeltaSeconds(), StrikeAsk))
        {
            bStrikeNow = true;
            Command = StrikeAsk;
            Sequence = StrikeClip;
        }
        else if (StrikeAsk.bActive) Command = StrikeAsk;
    }
    bAimsNow = !bMoving && !bStrikeNow;
    bArmedNow = !bStrikeNow;
    if (bSaysNow) { bSaysNow = false; UPalmGaze::Say(Cast<ACharacter>(Leader->GetOwner()), 1.4f); }        // his hands are on the gun
    if (bStrikeNow) Apply(Leader, Sequence, false, 1.f, false, 0.f, Strike.Blend, StrikeTime);
    else Apply(Leader, Sequence, true, Rate, bMoving, 0.f, .18f);

    if (bLeadCapable)
        if (auto* Instance = Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance()))
        {
            Instance->LeadRole = Instance->LeadSlot = FName();
            Instance->LeadTime = Instance->LeadEntryCost = Instance->LeadCommandSpeed = -1.f;
        }
}

void FPalmMotionDriver::Apply(USkeletalMeshComponent* Leader, UAnimSequence* Sequence, bool bLoop, float Rate,
    bool bGait, float StartPhase, float BlendSeconds, float ExplicitSeconds)
{
    if (!Sequence)
    {

        if (Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance())) Leader->SetAnimInstanceClass(DefaultClass);
        return;
    }
    auto* Instance = Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance());
    if (!Instance)
    {
        Leader->SetAnimInstanceClass(UPalmMotionAnimInstance::StaticClass());
        Instance = Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance());
    }
    if (Instance)
    {
        Instance->SetMotion(Sequence, bLoop, Rate, bGait, StartPhase, BlendSeconds, ExplicitSeconds, bMirror);

        Instance->bNoNewPlants = Lead != nullptr || bLeadTapped || bStrikeNow;

        Instance->bRootLock = bStrikeNow;
        if (RisePose.Num() > 0)
        {
            Instance->RisePose = MoveTemp(RisePose);
            RisePose.Reset();
            Instance->RiseSeconds = RiseSeconds;
        }
        if (bDropPlants) { Instance->bDropPlants = true; bDropPlants = false; }
        Instance->SupportFix = UPalmMotionLibrary::FootSupportInForce(FootSupport);

        Instance->FootWave = bLeadCapable ? UPalmMotionLibrary::FootWaveInForce(FootSupport) : 0;
        Instance->DriverFrame = GFrameCounter;
        Instance->RateDivisor = LoopDivisor;
        Instance->RateLeast = LoopLeast;
        Instance->RateMost = LoopMost;
        Instance->bStand = bStandNow;
        Instance->bLeadStep = bLeadStepNow;
        Instance->LeadStep = LeadStepNow;

        Instance->bFeetLoop = bFeetLoopNow;
        Instance->bAims = bAimsNow;
        Instance->bArmed = bArmedNow;
        if (bFeetMoved) { Instance->bFootReset = true; bFeetMoved = false; }
        if (bFeetCut) { Instance->bFootRelease = true; bFeetCut = false; }
    }
}
