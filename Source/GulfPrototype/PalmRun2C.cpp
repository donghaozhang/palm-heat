#include "PalmRun2C.h"
#include "PalmRun2Seam.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include <atomic>

namespace PalmRun2CDetail
{
#include "PalmRun2CTable.inl"

int32 GPalmRun2C = 0;
FAutoConsoleVariableRef CVarPalmRun2C(TEXT("palm.Run2C"), GPalmRun2C,
    TEXT("0: the forward jog and sprint loops are the clips of the table, as before. 1: our own run (attempt c) for the player's ")
    TEXT("own character: the pose of GS_Jog_F_Loop and GS_Run_F_Loop is replaced by the one of PalmRun2CTable.inl at the clip's own ")
    TEXT("clock. 2: the same for everybody who plays the two loops (pedestrians too). ")
    TEXT("Start value: Config/DefaultPalmRun2C.ini, start switch -PalmRun2C=."));

int32 GPalmRun2CSet = 1;
FAutoConsoleVariableRef CVarPalmRun2CSet(TEXT("palm.Run2C.Set"), GPalmRun2CSet,
    TEXT("Which character our own run has while palm.Run2C is on: 0 the base, 1 K1 collected and ")
    TEXT("athletic, 2 K2 heavier and wider, 3 K3 a third reading. Start value: Config/DefaultPalmRun2C.ini (Set=), start switch -PalmRun2CSet=."));

const float GRun2CSpeedJog = 215.3f, GRun2CSpeedSprint = 366.7f;

std::atomic<int32> GRun2CSaid[2];
std::atomic<int32> GRun2CShort{0};

FDelayedAutoRegisterHelper GRun2CStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    int32 Value = 0;
    const TCHAR* From = TEXT("default");
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2C.ini"));
    int32 FromIni = 0;
    if (Ini.GetInt(TEXT("PalmRun2C"), TEXT("Run2C"), FromIni)) { Value = FromIni; From = TEXT("config"); }
    int32 FromLine = 0;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2C="), FromLine);
    if (bLine) { Value = FromLine; From = TEXT("command-line"); }
    CVarPalmRun2C->Set(FMath::Clamp(Value, 0, 2), bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    int32 Set = GPalmRun2CSet, SetFromIni = 0, SetFromLine = 0;
    if (Ini.GetInt(TEXT("PalmRun2C"), TEXT("Set"), SetFromIni)) Set = SetFromIni;
    const bool bSetLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2CSet="), SetFromLine);
    if (bSetLine) Set = SetFromLine;
    CVarPalmRun2CSet->Set(FMath::Clamp(Set, 0, GRun2CSetCount - 1), bSetLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    int32 Uneven = 0;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2CUneven="), Uneven);
    if (Uneven != 0 && FApp::UseFixedTimeStep())
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float)
        {
            static uint32 Seed = 20261120u;
            Seed = Seed * 1664525u + 1013904223u;
            FApp::SetFixedDeltaTime(.025 + .100 * double((Seed >> 8) & 0xFFFFu) / 65535.);
            return true;
        }));
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2C start value=%d from=%s uneven=%d set=%d"), GPalmRun2C, From, Uneven, GPalmRun2CSet);
});

FORCEINLINE FQuat Yaw(float Degrees) { return FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(Degrees)); }
FORCEINLINE FQuat Roll(float Degrees) { return FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Degrees)); }
FORCEINLINE FQuat Pitch(float Degrees) { return FQuat(FVector::XAxisVector, -FMath::DegreesToRadians(Degrees)); }

void Sample(const FRun2CGait& Gait, double Cycles, float* Out)
{
    double Share = Cycles / double(Gait.TableCycles);
    Share -= FMath::FloorToDouble(Share);
    const int32 Rows = Gait.NumRows;
    const double At = Share * Rows;
    const int32 I1 = int32(FMath::FloorToDouble(At)) % Rows;
    const float T = float(At - FMath::FloorToDouble(At));
    const int32 I0 = (I1 + Rows - 1) % Rows, I2 = (I1 + 1) % Rows, I3 = (I1 + 2) % Rows;
    const float* P0 = Gait.Rows[I0];
    const float* P1 = Gait.Rows[I1];
    const float* P2 = Gait.Rows[I2];
    const float* P3 = Gait.Rows[I3];
    for (int32 C = 0; C < GRun2CCols; ++C)
        Out[C] = .5f * (2.f * P1[C] + (P2[C] - P0[C]) * T + (2.f * P0[C] - 5.f * P1[C] + 4.f * P2[C] - P3[C]) * T * T +
                        (3.f * P1[C] - P0[C] - 3.f * P2[C] + P3[C]) * T * T * T);
}

enum ERun2CRole : uint8
{
    R_None, R_Pelvis, R_Spine1, R_Spine2, R_Spine3, R_Spine4, R_Spine5, R_Neck1, R_Neck2, R_Head, R_UpperL, R_LowerL, R_HandL, R_UpperR, R_LowerR, R_HandR, R_ThighL, R_CalfL, R_FootL, R_BallL, R_ThighR, R_CalfR, R_FootR, R_BallR, R_FingerL1, R_FingerL2, R_FingerL3, R_FingerR1, R_FingerR2, R_FingerR3, R_ClavL, R_ClavR
};

int32 Find(const FBoneContainer& Bones, const FName& Name)
{
    const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
    if (Mesh == INDEX_NONE) return INDEX_NONE;
    const FCompactPoseBoneIndex Found = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
    return Found.IsValid() ? Found.GetInt() : INDEX_NONE;
}

bool Build(FPoseContext& Output, const FRun2CGait& Gait, const float* R, float Forward, int32 Which)
{
    FCompactPose& Pose = Output.Pose;
    const FBoneContainer& Bones = Pose.GetBoneContainer();
    const int32 Num = Pose.GetNumBones();
    if (Num < 20) return false;
    static const FName Names[] = {NAME_None, TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"),
        TEXT("neck_01"), TEXT("neck_02"), TEXT("head"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("upperarm_r"), TEXT("lowerarm_r"),
        TEXT("hand_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r")};
    int32 At[R_BallR + 1];
    At[R_None] = INDEX_NONE;
    for (int32 K = R_Pelvis; K <= R_BallR; ++K)
    {
        At[K] = Find(Bones, Names[K]);
        if (At[K] == INDEX_NONE) return false;
    }
    TArray<uint8, TInlineAllocator<160>> Role;
    Role.SetNumZeroed(Num);
    for (int32 K = R_Pelvis; K <= R_BallR; ++K) Role[At[K]] = uint8(K);

    static const FName Clavicles[2] = {TEXT("clavicle_l"), TEXT("clavicle_r")};
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 Bone = Find(Bones, Clavicles[S]);
        if (Bone != INDEX_NONE) Role[Bone] = uint8(S == 0 ? R_ClavL : R_ClavR);
    }

    static const FName Fingers[2][4][3] = {
        {{TEXT("index_01_l"), TEXT("index_02_l"), TEXT("index_03_l")}, {TEXT("middle_01_l"), TEXT("middle_02_l"), TEXT("middle_03_l")},
         {TEXT("ring_01_l"), TEXT("ring_02_l"), TEXT("ring_03_l")}, {TEXT("pinky_01_l"), TEXT("pinky_02_l"), TEXT("pinky_03_l")}},
        {{TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r")}, {TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r")},
         {TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r")}, {TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")}}};
    int32 Knuckle[2][2] = {{INDEX_NONE, INDEX_NONE}, {INDEX_NONE, INDEX_NONE}};
    for (int32 S = 0; S < 2; ++S)
        for (int32 F = 0; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J)
            {
                const int32 Bone = Find(Bones, Fingers[S][F][J]);
                if (Bone == INDEX_NONE) continue;
                Role[Bone] = uint8((S == 0 ? R_FingerL1 : R_FingerR1) + J);
                if (J == 0 && F == 0) Knuckle[S][0] = Bone;
                if (J == 0 && F == 3) Knuckle[S][1] = Bone;
            }

    TArray<FTransform, TInlineAllocator<160>> Ref;
    Ref.SetNumUninitialized(Num);
    for (int32 I = 0; I < Num; ++I)
    {
        const FCompactPoseBoneIndex Bone(I);
        const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
        Ref[I] = Parent.IsValid() ? Pose.GetRefPose(Bone) * Ref[Parent.GetInt()] : Pose.GetRefPose(Bone);
    }
    auto At3 = [&Ref](int32 I) { return Ref[I].GetLocation(); };

    const FQuat PelvisTurn = Yaw(R[3]) * Roll(R[4]) * Pitch(R[5]);
    const FQuat ChestTurn = Yaw(R[6]) * Roll(R[7]) * Pitch(R[8]);

    const bool bSpineTwist = Gait.ChestAxial != 0;
    const FQuat PelvisLean = Roll(R[4]) * Pitch(R[5]), ChestLean = Roll(R[7]) * Pitch(R[8]);
    const FQuat HeadTurn = Yaw(R[9]) * Roll(R[10]) * Pitch(R[11]);
    const float HipsRef = .5f * float(At3(At[R_ThighL]).Z + At3(At[R_ThighR]).Z);

    FVector CurlAxis[2] = {FVector::ZeroVector, FVector::ZeroVector};
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 Hand = At[S == 0 ? R_HandL : R_HandR];
        if (Knuckle[S][0] == INDEX_NONE || Knuckle[S][1] == INDEX_NONE) continue;
        const FVector Along = (.5 * (At3(Knuckle[S][0]) + At3(Knuckle[S][1])) - At3(Hand)).GetSafeNormal();
        FVector Palm = FVector::CrossProduct(At3(Knuckle[S][0]) - At3(Hand), At3(Knuckle[S][1]) - At3(Hand)).GetSafeNormal();
        if (Palm.Z > 0.) Palm = -Palm;
        CurlAxis[S] = FVector::CrossProduct(Along, Palm).GetSafeNormal();
    }

    TArray<FQuat, TInlineAllocator<160>> D;
    TArray<FVector, TInlineAllocator<160>> P;
    TArray<FQuat, TInlineAllocator<160>> DP;
    DP.Init(FQuat::Identity, Num);
    D.SetNumUninitialized(Num);
    P.SetNumUninitialized(Num);
    FVector Knee[2] = {FVector::ZeroVector, FVector::ZeroVector}, Ankle[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FQuat Shoe[2] = {FQuat::Identity, FQuat::Identity};
    for (int32 I = 0; I < Num; ++I)
    {
        const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(I));
        const int32 Up = Parent.IsValid() ? Parent.GetInt() : INDEX_NONE;
        if (Up == INDEX_NONE) { D[I] = FQuat::Identity; P[I] = At3(I); }
        else
        {
            D[I] = D[Up];
            const uint8 Child = Role[I];
            const bool bChain = bSpineTwist && ((Child >= R_Spine2 && Child <= R_Spine5) || Child == R_Neck1);
            P[I] = P[Up] + (bChain ? DP[Up] : D[Up]).RotateVector(At3(I) - At3(Up));
        }
        const uint8 Is = Role[I];
        if (Is == R_None) continue;
        if (Is == R_Pelvis)
        {
            D[I] = PelvisTurn;
            P[I] = FVector(At3(I).X + R[0], At3(I).Y + R[1], R[2] + (At3(I).Z - HipsRef));
        }
        else if (Is >= R_Spine1 && Is <= R_Spine5)
        {
            D[I] = FQuat::Slerp(PelvisTurn, ChestTurn, float(Is - R_Spine1 + 1) / 5.f);
            DP[I] = FQuat::Slerp(PelvisLean, ChestLean, float(Is - R_Spine1 + 1) / 5.f);
        }
        else if (Is == R_Neck1) D[I] = FQuat::Slerp(ChestTurn, HeadTurn, .35f);
        else if (Is == R_Neck2) D[I] = FQuat::Slerp(ChestTurn, HeadTurn, .7f);
        else if (Is == R_Head) D[I] = HeadTurn;
        else if (Is == R_ClavL || Is == R_ClavR)
        {
            const float Side = Is == R_ClavL ? 1.f : -1.f;
            const float* C = R + (Is == R_ClavL ? 32 : 34);
            D[I] = ChestTurn * Yaw(Side * C[0]) * Roll(-Side * C[1]);
        }
        else if (Is == R_UpperL || Is == R_UpperR)
        {
            const int32 S = Is == R_UpperL ? 0 : 1;
            const float Side = S == 0 ? 1.f : -1.f;
            const float* A = R + (S == 0 ? 24 : 28);
            const float Swing = FMath::DegreesToRadians(A[0]), Out = FMath::DegreesToRadians(A[1]);
            const FVector Hang = ChestTurn.RotateVector(FVector(Side * FMath::Sin(Out), FMath::Sin(Swing) * FMath::Cos(Out), -FMath::Cos(Swing) * FMath::Cos(Out)));
            const int32 Elbow = At[S == 0 ? R_LowerL : R_LowerR];
            D[I] = FQuat::FindBetweenNormals((At3(Elbow) - At3(I)).GetSafeNormal(), Hang.GetSafeNormal());
        }
        else if (Is == R_LowerL || Is == R_LowerR)
        {
            const int32 S = Is == R_LowerL ? 0 : 1;
            const float Side = S == 0 ? 1.f : -1.f;
            const float* A = R + (S == 0 ? 24 : 28);
            const float Bend = FMath::DegreesToRadians(A[2]), In = FMath::DegreesToRadians(A[3]);
            const int32 Shoulder = At[S == 0 ? R_UpperL : R_UpperR], Wrist = At[S == 0 ? R_HandL : R_HandR];
            const FVector Arm = (P[I] - P[Shoulder]).GetSafeNormal();
            const FVector To = ChestTurn.RotateVector(FVector(-Side * FMath::Sin(In), FMath::Cos(In), .25).GetSafeNormal());
            const FVector Across = (To - Arm * FVector::DotProduct(To, Arm)).GetSafeNormal();
            const FVector Fore = (Arm * FMath::Cos(Bend) + Across * FMath::Sin(Bend)).GetSafeNormal();
            const FVector Was = D[Shoulder].RotateVector((At3(Wrist) - At3(I)).GetSafeNormal());
            D[I] = FQuat::FindBetweenNormals(Was, Fore) * D[Shoulder];
        }
        else if (Is == R_ThighL || Is == R_ThighR)
        {
            const int32 S = Is == R_ThighL ? 0 : 1;
            const float Side = S == 0 ? 1.f : -1.f;
            const float* L = R + (S == 0 ? 12 : 18);
            const int32 Calf = At[S == 0 ? R_CalfL : R_CalfR], Foot = At[S == 0 ? R_FootL : R_FootR], Ball = At[S == 0 ? R_BallL : R_BallR];
            Shoe[S] = Yaw(-Side * Gait.ToeOut) * Pitch(L[3]);
            const FVector BallAt(L[0], L[1] * Forward, At3(Ball).Z + L[2]);
            FVector Target = BallAt - Shoe[S].RotateVector(At3(Ball) - At3(Foot));
            const double Upper = (At3(Calf) - At3(I)).Size(), Lower = (At3(Foot) - At3(Calf)).Size();
            FVector Line = Target - P[I];
            double Far = Line.Size();
            const double Most = .992 * (Upper + Lower);
            if (Far > Most)
            {
                if (GRun2CShort.fetch_add(1) < 6)
                    UE_LOG(LogTemp, Warning, TEXT("PALM_RUN2C leg %d too short by %.2f cm (gait %d): the ankle is pulled in"), S, Far - Most, Which);
                Target = P[I] + Line * (Most / Far);
                Line = Target - P[I];
                Far = Most;
            }
            Far = FMath::Max(Far, FMath::Abs(Upper - Lower) + 1.);
            const FVector Along = Line.GetSafeNormal();
            const double Cos = FMath::Clamp((Upper * Upper + Far * Far - Lower * Lower) / (2. * Upper * Far), -1., 1.);
            FVector Front(Side * L[5], 1., 0.);
            Front = (Front - Along * FVector::DotProduct(Front, Along)).GetSafeNormal();
            Knee[S] = P[I] + Along * (Upper * Cos) + Front * (Upper * FMath::Sqrt(1. - Cos * Cos));
            Ankle[S] = Target;
            D[I] = FQuat::FindBetweenNormals((At3(Calf) - At3(I)).GetSafeNormal(), (Knee[S] - P[I]).GetSafeNormal());
        }
        else if (Is == R_CalfL || Is == R_CalfR)
        {
            const int32 S = Is == R_CalfL ? 0 : 1;
            const int32 Thigh = At[S == 0 ? R_ThighL : R_ThighR], Foot = At[S == 0 ? R_FootL : R_FootR];
            P[I] = Knee[S];
            const FVector Was = D[Thigh].RotateVector((At3(Foot) - At3(I)).GetSafeNormal());
            D[I] = FQuat::FindBetweenNormals(Was, (Ankle[S] - Knee[S]).GetSafeNormal()) * D[Thigh];
        }
        else if (Is == R_FootL || Is == R_FootR)
        {
            const int32 S = Is == R_FootL ? 0 : 1;
            P[I] = Ankle[S];
            D[I] = Shoe[S];
        }
        else if (Is == R_BallL || Is == R_BallR)
        {
            const int32 S = Is == R_BallL ? 0 : 1;
            const float Side = S == 0 ? 1.f : -1.f;
            const float Flat = FMath::Clamp(R[(S == 0 ? 12 : 18) + 4], 0.f, 1.f);
            D[I] = FQuat::Slerp(Shoe[S], Yaw(-Side * Gait.ToeOut), Flat);
        }
        else if (Is >= R_FingerL1 && Is <= R_FingerR3)
        {
            const int32 S = Is >= R_FingerR1 ? 1 : 0;
            const int32 Joint = Is - (S == 0 ? R_FingerL1 : R_FingerR1);
            static const float Curl[3] = {34.f, 76.f, 110.f};
            const int32 Hand = At[S == 0 ? R_HandL : R_HandR];
            if (!CurlAxis[S].IsNearlyZero()) D[I] = D[Hand] * FQuat(CurlAxis[S], FMath::DegreesToRadians(Curl[Joint]));
        }
    }
    for (int32 I = 0; I < Num; ++I)
    {
        const FCompactPoseBoneIndex Bone(I);
        const FCompactPoseBoneIndex Parent = Bones.GetParentBoneIndex(Bone);
        FTransform Local = Pose.GetRefPose(Bone);
        const FQuat Turn = D[I] * Ref[I].GetRotation();
        if (Parent.IsValid())
        {
            const int32 Up = Parent.GetInt();
            const FQuat Above = D[Up] * Ref[Up].GetRotation();
            Local.SetRotation((Above.Inverse() * Turn).GetNormalized());
            Local.SetTranslation(Above.UnrotateVector(P[I] - P[Up]));
        }
        else
        {
            Local.SetRotation(Turn.GetNormalized());
            Local.SetTranslation(P[I]);
        }
        Pose[Bone] = Local;
    }
    if (GRun2CSaid[Which].fetch_add(1) == 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2C first pose gait=%d bones=%d forward=%.5f ref: pelvis (%.2f %.2f %.2f) hips %.2f thigh_l (%.2f %.2f %.2f) foot_l (%.2f %.2f %.2f) ball_l (%.2f %.2f %.2f) thigh %.2f calf %.2f upperarm_l->elbow (%.2f %.2f %.2f) curl_l (%.2f %.2f %.2f)"),
            Which, Num, Forward, At3(At[R_Pelvis]).X, At3(At[R_Pelvis]).Y, At3(At[R_Pelvis]).Z, HipsRef,
            At3(At[R_ThighL]).X, At3(At[R_ThighL]).Y, At3(At[R_ThighL]).Z, At3(At[R_FootL]).X, At3(At[R_FootL]).Y, At3(At[R_FootL]).Z,
            At3(At[R_BallL]).X, At3(At[R_BallL]).Y, At3(At[R_BallL]).Z, (At3(At[R_CalfL]) - At3(At[R_ThighL])).Size(), (At3(At[R_FootL]) - At3(At[R_CalfL])).Size(),
            (At3(At[R_LowerL]) - At3(At[R_UpperL])).X, (At3(At[R_LowerL]) - At3(At[R_UpperL])).Y, (At3(At[R_LowerL]) - At3(At[R_UpperL])).Z,
            CurlAxis[0].X, CurlAxis[0].Y, CurlAxis[0].Z);
    return true;
}
}

using namespace PalmRun2CDetail;

bool FPalmRun2C::Pose(FPoseContext& Output, const UAnimSequenceBase* Sequence, float ClipTime, bool bPlayer)
{
    if (GPalmRun2C == 0 || (GPalmRun2C == 1 && !bPlayer) || !Sequence) return false;
    if (!FPalmRun2Seam::GaitOn(Sequence)) return false;
    static const FName JogLoop(TEXT("GS_Jog_F_Loop")), RunLoop(TEXT("GS_Run_F_Loop"));
    const FName Name = Sequence->GetFName();
    const int32 Which = Name == JogLoop ? 0 : Name == RunLoop ? 1 : INDEX_NONE;
    if (Which == INDEX_NONE) return false;
    const FRun2CGait& Gait = GRun2CSets[FMath::Clamp(GPalmRun2CSet, 0, GRun2CSetCount - 1)][Which];
    const float Length = Sequence->GetPlayLength();
    if (Length <= KINDA_SMALL_NUMBER) return false;

    const double Cycles = double(ClipTime) / Length * Gait.ClipCycles - Gait.Phase0;

    const float Forward = Length / Gait.ClipCycles / Gait.Cycle;
    float Row[36];
    static_assert(GRun2CCols == 36, "the row buffer follows the table");
    Sample(Gait, Cycles, Row);
    return Build(Output, Gait, Row, Forward, Which);
}
