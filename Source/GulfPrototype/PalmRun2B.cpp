#include "PalmRun2B.h"
#include "PalmRun2SeamB.h"
#include "PalmRun2Seam.h"
#include "PalmRun2Game.h"
#include "PalmMotion.h"
#include "TwoBoneIK.h"
#include "BonePose.h"
#include "BoneContainer.h"
#include "Animation/AnimNodeBase.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
int32 GPalmRun2B = 0;
FAutoConsoleVariableRef CVarPalmRun2B(TEXT("palm.Run2B"), GPalmRun2B,
    TEXT("RUN2 attempt b: 1 = the player's forward jog and sprint are the parametric gait of PalmRun2B.cpp (numbers in ")
    TEXT("Config/DefaultPalmRun2B.ini), 0 = the pose is not touched. Start value: [PalmRun2B] Run2B= of that ini, then -PalmRun2B=."));

struct FRun2Set
{
    float StepsPerMinute = 160.f;
    float SpeedRef = 221.f;
    float StepGrow = .6f;
    float Duty = .4f;
    float AheadShare = .55f;
    float HipDrop = 5.f;
    float HipBob = 3.4f;
    float BobSkew = .35f;
    float HipSway = 2.4f;
    float HipTurn = 7.f;
    float HipList = 4.5f;
    float Lean = 11.f;
    float ChestTurn = 14.f;
    float ChestLag = .04f;
    float ArmSwing = 27.f;
    float ArmBack = 12.f;
    float ArmLag = .035f;
    float ArmOut = 20.f;
    float ArmAcross = 24.f;
    float Elbow = 80.f;
    float ElbowPump = 12.f;
    float TrackWidth = .95f;
    float HeelStrike = 10.f;
    float ToeOff = 52.f;
    float HeelKick = 30.f;
    float KickPitch = 35.f;
    float HeadNod = 1.2f;
    float HeadLean = .22f;
    float HeadSway = .5f;
    float Asym = .06f;
    float FingerCurl = 40.f;

    float Regime = 0.f;
    float FoldAt = .30f;
    float FoldThigh = 8.f;
    float FoldKnee = 46.f;
    float DriveAt = .66f;
    float DriveThigh = 68.f;
    float DriveKnee = 80.f;
    float ReachAt = .87f;
    float ReachThigh = 38.f;
    float ReachKnee = 152.f;
    float HeelFloat = 0.f;
    float FootFollow = .85f;
    float FootPoint = 8.f;
    float LeanBeat = .08f;
    float PelvisLean = .30f;
    float BackStraight = 0.f;
    float ChestRoll = 0.f;
    float ArmFlare = 0.f;
    float Vary = 0.f;

    float KneeGive = 0.f;
    float ShoulderLift = 0.f;
    float ShoulderDrive = 0.f;
    float HeadRide = 0.f;
    float LegAsym = 0.f;
    float LegVary = 0.f;
    float FistLive = 0.f;
    float WristLag = 0.f;
    float FlareSharp = 0.f;
    float ForearmIn = 0.f;
};
struct FRun2Key { const TCHAR* Name; float FRun2Set::* Value; };
#define RUN2_KEY(N) { TEXT(#N), &FRun2Set::N }
const FRun2Key Run2Keys[] = {
    RUN2_KEY(StepsPerMinute), RUN2_KEY(SpeedRef), RUN2_KEY(StepGrow), RUN2_KEY(Duty), RUN2_KEY(AheadShare), RUN2_KEY(HipDrop),
    RUN2_KEY(HipBob), RUN2_KEY(BobSkew), RUN2_KEY(HipSway), RUN2_KEY(HipTurn), RUN2_KEY(HipList), RUN2_KEY(Lean), RUN2_KEY(ChestTurn),
    RUN2_KEY(ChestLag), RUN2_KEY(ArmSwing), RUN2_KEY(ArmBack), RUN2_KEY(ArmLag), RUN2_KEY(ArmOut), RUN2_KEY(ArmAcross), RUN2_KEY(Elbow),
    RUN2_KEY(ElbowPump), RUN2_KEY(TrackWidth), RUN2_KEY(HeelStrike), RUN2_KEY(ToeOff), RUN2_KEY(HeelKick), RUN2_KEY(KickPitch),
    RUN2_KEY(HeadNod), RUN2_KEY(HeadLean), RUN2_KEY(HeadSway), RUN2_KEY(Asym), RUN2_KEY(FingerCurl),
    RUN2_KEY(Regime), RUN2_KEY(FoldAt), RUN2_KEY(FoldThigh), RUN2_KEY(FoldKnee), RUN2_KEY(DriveAt), RUN2_KEY(DriveThigh), RUN2_KEY(DriveKnee),
    RUN2_KEY(ReachAt), RUN2_KEY(ReachThigh), RUN2_KEY(ReachKnee), RUN2_KEY(HeelFloat), RUN2_KEY(FootFollow), RUN2_KEY(FootPoint), RUN2_KEY(LeanBeat),
    RUN2_KEY(PelvisLean), RUN2_KEY(BackStraight), RUN2_KEY(ChestRoll), RUN2_KEY(ArmFlare), RUN2_KEY(Vary),
    RUN2_KEY(KneeGive), RUN2_KEY(ShoulderLift), RUN2_KEY(ShoulderDrive), RUN2_KEY(HeadRide), RUN2_KEY(LegAsym), RUN2_KEY(LegVary),
    RUN2_KEY(FistLive), RUN2_KEY(WristLag), RUN2_KEY(FlareSharp), RUN2_KEY(ForearmIn) };
#undef RUN2_KEY

FRun2Set GRun2Jog, GRun2Sprint, GRun2SprintFast;

enum { Run2Looks = 3 };
FRun2Set GRun2SprintLook[Run2Looks], GRun2SprintFastLook[Run2Looks];
int32 GRun2Look = 0;
FAutoConsoleVariableRef CVarPalmRun2BSet(TEXT("palm.Run2B.Set"), GRun2Look,
    TEXT("RUN2 sprint 2, the look: 0 = the sprint as it was chosen, 1 = V1 (the live trunk: [PalmRun2B.Look1]), 2 = V2 (V1 + the arms seen from behind: [PalmRun2B.Look2]). Start: [PalmRun2B] Set=, -PalmRun2BSet=."));
float GRun2SprintSpeed = 0.f;
int32 GRun2Early = 0;
FAutoConsoleVariableRef CVarPalmRun2BSprintSpeed(TEXT("palm.Run2B.SprintSpeed"), GRun2SprintSpeed,
    TEXT("RUN2 sprint b: > 0 = the player's sprint speed in cm/s instead of the pace plan's (takes effect at the next press of Shift). 0 = the plan's. Start: [PalmRun2B] SprintSpeed=, -PalmRun2SprintSpeed=."));
FAutoConsoleVariableRef CVarPalmRun2BEarly(TEXT("palm.Run2B.Early"), GRun2Early,
    TEXT("RUN2 sprint b: 1 = the run's pose is written right after the node's own blend (before its history, the foot support and the holds), 0 = last. Start: [PalmRun2B] Early=, -PalmRun2BEarly=."));
float GRun2BlendIn = .22f, GRun2BlendOut = .16f, GRun2GaitMix = .30f, GRun2HeelBehind = 6.5f, GRun2MaxReach = .985f, GRun2PlantSlack = 15.f;
int32 GRun2HandOverPlant = 1;
int32 GRun2Smooth = 1;
constexpr float GRun2PlantRuns = 3.2f;        // strides a second, at most, to get to that step and through the end of it
FAutoConsoleVariableRef CVarPalmRun2BSmooth(TEXT("palm.Run2B.Smooth"), GRun2Smooth,
    TEXT("1 = the hip gives for a leg that carries him and not for one that is about to leave the ground, and the foot he plants in a hard turn goes there and leaves it without a jump. 0 = as before."));
bool GRun2Read = false;

void Run2Read()
{
    GRun2Read = true;
    GRun2Jog = FRun2Set();
    GRun2Sprint = FRun2Set();

    GRun2Sprint.StepsPerMinute = 200.f; GRun2Sprint.SpeedRef = 370.f; GRun2Sprint.Duty = .31f; GRun2Sprint.AheadShare = .5f;
    GRun2Sprint.HipDrop = 7.f; GRun2Sprint.HipBob = 3.7f; GRun2Sprint.HipSway = 2.2f; GRun2Sprint.HipTurn = 11.f;
    GRun2Sprint.HipList = 5.5f; GRun2Sprint.Lean = 16.f; GRun2Sprint.ChestTurn = 20.f; GRun2Sprint.ArmSwing = 36.f;
    GRun2Sprint.ArmBack = 8.f; GRun2Sprint.ArmLag = .03f; GRun2Sprint.ArmOut = 24.f; GRun2Sprint.ArmAcross = 22.f;
    GRun2Sprint.Elbow = 88.f; GRun2Sprint.ElbowPump = 15.f; GRun2Sprint.TrackWidth = .9f; GRun2Sprint.HeelStrike = 3.f;
    GRun2Sprint.ToeOff = 62.f; GRun2Sprint.HeelKick = 44.f; GRun2Sprint.KickPitch = 40.f; GRun2Sprint.HeadNod = 1.8f;
    GRun2Sprint.FingerCurl = 50.f;

    GRun2Sprint.Regime = 1.f; GRun2Sprint.StepsPerMinute = 174.f; GRun2Sprint.SpeedRef = 367.f; GRun2Sprint.Duty = .30f; GRun2Sprint.AheadShare = .40f;
    GRun2Sprint.HeelFloat = 5.f; GRun2Sprint.LeanBeat = .10f; GRun2Sprint.PelvisLean = .5f; GRun2Sprint.BackStraight = 1.f; GRun2Sprint.ChestRoll = 4.f;
    GRun2Sprint.ArmFlare = 18.f; GRun2Sprint.Vary = .04f;
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2B.ini"));
    int32 Found = 0;
    for (const FRun2Key& Key : Run2Keys)
    {
        if (Ini.GetFloat(TEXT("PalmRun2B.Jog"), Key.Name, GRun2Jog.*Key.Value)) ++Found;
        if (Ini.GetFloat(TEXT("PalmRun2B.Sprint"), Key.Name, GRun2Sprint.*Key.Value)) ++Found;
    }

    GRun2SprintFast = GRun2Sprint;
    GRun2SprintFast.StepsPerMinute = 216.f; GRun2SprintFast.SpeedRef = 690.f; GRun2SprintFast.Duty = .21f;
    for (const FRun2Key& Key : Run2Keys)
        if (Ini.GetFloat(TEXT("PalmRun2B.SprintFast"), Key.Name, GRun2SprintFast.*Key.Value)) ++Found;
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("BlendIn"), GRun2BlendIn);
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("BlendOut"), GRun2BlendOut);
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("GaitMix"), GRun2GaitMix);
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("HeelBehind"), GRun2HeelBehind);
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("MaxReach"), GRun2MaxReach);
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("PlantSlack"), GRun2PlantSlack);
    Ini.GetInt(TEXT("PalmRun2B"), TEXT("HandOverPlant"), GRun2HandOverPlant);
    GRun2SprintFast.SpeedRef = FMath::Max(GRun2SprintFast.SpeedRef, GRun2Sprint.SpeedRef + 50.f);
    for (FRun2Set* Set : {&GRun2Jog, &GRun2Sprint, &GRun2SprintFast})
    {
        Set->FoldAt = FMath::Clamp(Set->FoldAt, .1f, .5f);
        Set->DriveAt = FMath::Clamp(Set->DriveAt, Set->FoldAt + .1f, .85f);
        Set->ReachAt = FMath::Clamp(Set->ReachAt, Set->DriveAt + .05f, .95f);
        Set->Duty = FMath::Clamp(Set->Duty, .15f, .60f);
        Set->StepsPerMinute = FMath::Clamp(Set->StepsPerMinute, 60.f, 320.f);
        Set->SpeedRef = FMath::Max(Set->SpeedRef, 50.f);
    }

    static const TCHAR* const Run2LookKept[] = { TEXT("StepsPerMinute"), TEXT("SpeedRef"), TEXT("StepGrow"), TEXT("Duty"), TEXT("AheadShare"),
        TEXT("TrackWidth"), TEXT("Regime"), TEXT("FoldAt"), TEXT("DriveAt"), TEXT("ReachAt") };
    GRun2SprintLook[0] = GRun2Sprint;
    GRun2SprintFastLook[0] = GRun2SprintFast;
    for (int32 N = 1; N < Run2Looks; ++N)
    {
        GRun2SprintLook[N] = GRun2SprintLook[N - 1];
        GRun2SprintFastLook[N] = GRun2SprintFastLook[N - 1];
        const FString Section = FString::Printf(TEXT("PalmRun2B.Look%d"), N);
        for (const FRun2Key& Key : Run2Keys)
        {
            bool bKept = false;
            for (const TCHAR* Name : Run2LookKept) bKept |= FCString::Stricmp(Name, Key.Name) == 0;
            float Value = 0.f;
            if (bKept || !Ini.GetFloat(*Section, Key.Name, Value)) continue;
            GRun2SprintLook[N].*Key.Value = Value;
            GRun2SprintFastLook[N].*Key.Value = Value;
            ++Found;
        }
    }
    GRun2BlendIn = FMath::Max(GRun2BlendIn, .01f);
    GRun2BlendOut = FMath::Max(GRun2BlendOut, .01f);
    GRun2GaitMix = FMath::Max(GRun2GaitMix, .01f);
    GRun2MaxReach = FMath::Clamp(GRun2MaxReach, .8f, .999f);
}

void Run2Start()
{
    if (GRun2Read) return;
    Run2Read();
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2B.ini"));
    const TCHAR* From = TEXT("code");
    int32 Value = 0, Wanted = 0;
    if (Ini.GetInt(TEXT("PalmRun2B"), TEXT("Run2B"), Wanted)) { Value = Wanted; From = TEXT("config"); }
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2B="), Wanted)) { Value = Wanted; From = TEXT("command-line"); }
    GPalmRun2B = Value;
    Ini.GetFloat(TEXT("PalmRun2B"), TEXT("SprintSpeed"), GRun2SprintSpeed);
    FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2SprintSpeed="), GRun2SprintSpeed);
    Ini.GetInt(TEXT("PalmRun2B"), TEXT("Early"), GRun2Early);
    FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2BEarly="), GRun2Early);
    Ini.GetInt(TEXT("PalmRun2B"), TEXT("Set"), GRun2Look);
    FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2BSet="), GRun2Look);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2B look set=%d (0 = the sprint as chosen) chest_turn %.1f|%.1f|%.1f knee_give %.1f|%.1f|%.1f arm_flare %.1f|%.1f|%.1f"), GRun2Look,
        GRun2SprintFastLook[0].ChestTurn, GRun2SprintFastLook[1].ChestTurn, GRun2SprintFastLook[2].ChestTurn, GRun2SprintFastLook[0].KneeGive, GRun2SprintFastLook[1].KneeGive,
        GRun2SprintFastLook[2].KneeGive, GRun2SprintFastLook[0].ArmFlare, GRun2SprintFastLook[1].ArmFlare, GRun2SprintFastLook[2].ArmFlare);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2B start value=%d from=%s jog: %.0f steps/min at %.0f cm/s duty %.2f; sprint: %.0f steps/min at %.0f cm/s duty %.2f; sprint fast: %.0f steps/min at %.0f cm/s duty %.2f; sprint_speed=%.0f early=%d"),
        Value, From, GRun2Jog.StepsPerMinute, GRun2Jog.SpeedRef, GRun2Jog.Duty, GRun2Sprint.StepsPerMinute, GRun2Sprint.SpeedRef, GRun2Sprint.Duty,
        GRun2SprintFast.StepsPerMinute, GRun2SprintFast.SpeedRef, GRun2SprintFast.Duty, GRun2SprintSpeed, GRun2Early);
}

FAutoConsoleCommand CmdPalmRun2BReload(TEXT("palm.Run2B.Reload"), TEXT("RUN2 attempt b: read the numbers of Config/DefaultPalmRun2B.ini again."),
    FConsoleCommandDelegate::CreateLambda([] { Run2Read(); }));

FQuat Run2Toward(const FVector& From, const FVector& To, double Degrees)
{
    return FQuat(FVector::CrossProduct(From, To).GetSafeNormal(), FMath::DegreesToRadians(Degrees));
}

struct FRun2Body
{
    FVector F, L, U;
    FVector Origin;
    double HipHalf = 9.;
    double AnkleH = 8., BallH = 2., BallAhead = 16.;
    double HipH = 95., HipAhead = 0., ThighLen = 46., CalfLen = 42.;
};

enum { KPelvis, KSpine1, KSpine2, KSpine3, KSpine4, KSpine5, KNeck1, KNeck2, KHead, KClavL, KUpperL, KLowerL, KHandL, KClavR, KUpperR, KLowerR, KHandR,
       KThighL, KCalfL, KFootL, KBallL, KThighR, KCalfR, KFootR, KBallR, Run2Bones };
const TCHAR* const Run2Names[Run2Bones] = { TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"),
    TEXT("neck_01"), TEXT("neck_02"), TEXT("head"), TEXT("clavicle_l"), TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"),
    TEXT("clavicle_r"), TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"),
    TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r") };
static_assert(int32(Run2Bones) == 25, "FPalmRun2B::Bone holds 25");
const int32 Run2Parent[Run2Bones] = { -1, KPelvis, KSpine1, KSpine2, KSpine3, KSpine4, KSpine5, KNeck1, KNeck2, KSpine5, KClavL, KUpperL, KLowerL,
    KSpine5, KClavR, KUpperR, KLowerR, KPelvis, KThighL, KCalfL, KFootL, KPelvis, KThighR, KCalfR, KFootR };

FVector Run2AnkleFrom(const FRun2Body& B, const FVector& C, double Pitch, FQuat& OutTurn)
{
    if (Pitch >= 0.)
    {
        OutTurn = Run2Toward(B.F, B.U, Pitch);
        const FVector Heel = C - B.F * (B.BallAhead + GRun2HeelBehind);
        return Heel + OutTurn.RotateVector(B.F * GRun2HeelBehind + B.U * B.AnkleH);
    }
    OutTurn = Run2Toward(B.F, -B.U, -Pitch);
    return C + B.U * B.BallH + OutTurn.RotateVector(B.U * (B.AnkleH - B.BallH) - B.F * B.BallAhead);
}

double Run2StancePitch(const FRun2Set& Set, double S)
{
    const double RollEnd = .16, HeelOff = .46;
    double Pitch = 0.;
    if (S < RollEnd) Pitch = Set.HeelStrike * (1. - FMath::SmoothStep(0., 1., S / RollEnd));
    else if (S >= HeelOff) Pitch = -Set.ToeOff * FMath::Pow((S - HeelOff) / (1. - HeelOff), 1.5);
    if (Set.HeelFloat > 0.f) Pitch = FMath::Min(Pitch, -double(Set.HeelFloat));
    return Pitch;
}

void Run2LegPoint(const FRun2Body& B, const FRun2Set& Set, double Thigh, double Knee, double& OutX, double& OutZ)
{
    const double T = FMath::DegreesToRadians(Thigh), S = FMath::DegreesToRadians(Thigh - (180. - Knee));
    OutX = B.HipAhead + B.ThighLen * FMath::Sin(T) + B.CalfLen * FMath::Sin(S);
    OutZ = B.HipH - Set.HipDrop - B.ThighLen * FMath::Cos(T) - B.CalfLen * FMath::Cos(S);
}

struct FRun2Foot
{
    FVector Ankle = FVector::ZeroVector;
    FQuat Turn = FQuat::Identity;
    double ToeFlat = 0.;
    bool bStance = false;
    double Pitch = 0., SwingT = 0.;
};

FRun2Foot Run2FootAt(const FRun2Body& B, const FRun2Set& Set, double Stride, int32 Side, double P, const FVector* Plant, const FVector* SwingFrom, const FVector* SwingTo = nullptr)
{
    const double Track = (Side == 0 ? 1. : -1.) * Set.TrackWidth * B.HipHalf;
    const double Ahead = Set.AheadShare * Set.Duty * Stride;
    FRun2Foot Out;
    if (P < Set.Duty)
    {
        const FVector C = Plant ? *Plant : B.Origin + B.F * (Ahead - P * Stride) + B.L * Track;
        const double Pitch = Run2StancePitch(Set, P / Set.Duty);
        Out.Ankle = Run2AnkleFrom(B, C, Pitch, Out.Turn);
        Out.ToeFlat = Pitch < 0. ? 1. : 0.;
        Out.bStance = true;
        Out.Pitch = Pitch;
        return Out;
    }
    const double T = (P - Set.Duty) / (1. - Set.Duty);
    const FVector From = SwingFrom ? *SwingFrom : B.Origin + B.F * (Ahead - Set.Duty * Stride) + B.L * Track;
    const FVector To = SwingTo ? *SwingTo : B.Origin + B.F * Ahead + B.L * Track;
    FQuat Unused;
    const FVector A0 = Run2AnkleFrom(B, From, -Set.ToeOff, Unused) - B.Origin;
    const FVector A1 = Run2AnkleFrom(B, To, Set.HeelStrike, Unused) - B.Origin;

    const double Slope = -(1. - Set.Duty) * Stride;
    const double T2 = T * T, T3 = T2 * T;
    const double X0 = FVector::DotProduct(A0, B.F), X1 = FVector::DotProduct(A1, B.F);
    const double X = (2. * T3 - 3. * T2 + 1.) * X0 + (T3 - 2. * T2 + T) * Slope + (-2. * T3 + 3. * T2) * X1 + (T3 - T2) * Slope;
    const double Ease = T2 * (3. - 2. * T);
    const double Bump = FMath::Square(FMath::Sin(UE_DOUBLE_PI * FMath::Pow(T, .8)));
    const double Y = FMath::Lerp(FVector::DotProduct(A0, B.L), FVector::DotProduct(A1, B.L), Ease);
    double Z = FMath::Lerp(FVector::DotProduct(A0, B.U), FVector::DotProduct(A1, B.U), Ease) + Set.HeelKick * Bump;
    double XNow = X;
    if (Set.Regime > 0.f)
    {

        double Xk[5], Zk[5];
        const double Tk[5] = { 0., Set.FoldAt, Set.DriveAt, Set.ReachAt, 1. };
        Xk[0] = X0; Zk[0] = FVector::DotProduct(A0, B.U);
        Run2LegPoint(B, Set, Set.FoldThigh, Set.FoldKnee, Xk[1], Zk[1]);
        Run2LegPoint(B, Set, Set.DriveThigh, Set.DriveKnee, Xk[2], Zk[2]);
        Run2LegPoint(B, Set, Set.ReachThigh, Set.ReachKnee, Xk[3], Zk[3]);
        Xk[4] = X1; Zk[4] = FVector::DotProduct(A1, B.U);
        Zk[3] = FMath::Max(Zk[3], Zk[4] + 1.5);
        double Mx[5], Mz[5];
        for (int32 I = 1; I < 4; ++I)
        {
            Mx[I] = (Xk[I + 1] - Xk[I - 1]) / (Tk[I + 1] - Tk[I - 1]);
            Mz[I] = (Zk[I + 1] - Zk[I - 1]) / (Tk[I + 1] - Tk[I - 1]);
        }
        Mx[0] = Mx[4] = Slope;
        Mz[0] = (Zk[1] - Zk[0]) / (Tk[1] - Tk[0]);
        Mz[4] = .5 * (Zk[4] - Zk[3]) / (Tk[4] - Tk[3]);
        int32 I = 0;
        while (I < 3 && T >= Tk[I + 1]) ++I;
        const double H = Tk[I + 1] - Tk[I], Uu = FMath::Clamp((T - Tk[I]) / H, 0., 1.), U2 = Uu * Uu, U3 = U2 * Uu;
        const double H00 = 2. * U3 - 3. * U2 + 1., H10 = U3 - 2. * U2 + Uu, H01 = -2. * U3 + 3. * U2, H11 = U3 - U2;
        const double Xs = H00 * Xk[I] + H10 * H * Mx[I] + H01 * Xk[I + 1] + H11 * H * Mx[I + 1];
        const double Zs = H00 * Zk[I] + H10 * H * Mz[I] + H01 * Zk[I + 1] + H11 * H * Mz[I + 1];
        XNow = FMath::Lerp(X, Xs, double(Set.Regime));
        Z = FMath::Lerp(Z, FMath::Max(Zs, B.AnkleH), double(Set.Regime));
    }
    Out.Ankle = B.Origin + B.F * XNow + B.L * Y + B.U * Z;
    Out.SwingT = T;
    const double Pitch = FMath::Lerp(-double(Set.ToeOff), double(Set.HeelStrike), Ease) - Set.KickPitch * Bump * (1. - Set.Regime);
    Out.Pitch = Pitch;
    Out.Turn = Pitch >= 0. ? Run2Toward(B.F, B.U, Pitch) : Run2Toward(B.F, -B.U, -Pitch);
    Out.ToeFlat = 1. - FMath::SmoothStep(0., .25, T);
    return Out;
}
}

bool PalmRun2B::On() { Run2Start(); return GPalmRun2B != 0; }
float PalmRun2B::SprintSpeed(float Today) { Run2Start(); return GRun2SprintSpeed > 0.f ? GRun2SprintSpeed : Today; }
bool PalmRun2B::Early() { Run2Start(); return GRun2Early != 0; }

void PalmRun2B::Tell(USkeletalMeshComponent* Leader, int32 GaitCode)
{
    Run2Start();
    if (auto* Instance = Leader ? Cast<UPalmMotionAnimInstance>(Leader->GetAnimInstance()) : nullptr)
    {
        Instance->Run2Gait = GaitCode;
        Instance->Run2Frame = GFrameCounter;
    }
}

void FPalmRun2B::Reset()
{
    Weight = 0.f;
    Strides = 0.;
    bHadPlace = false;
    Shoes[0] = Shoes[1] = FShoe();
}

void FPalmRun2B::TakeInputs(const USkeletalMeshComponent* Mesh, const ACharacter* Owner, int32 GaitCode)
{
    Run2Start();
    bPlayer = Mesh && Owner && Owner->IsPlayerControlled();
    Gait = bPlayer ? GaitCode : 0;
    if (GPalmRun2B == 2 && Gait == 1) Gait = 0;
    if (!bPlayer) return;
    MeshToWorld = Mesh->GetComponentTransform();
    Speed = float(Owner->GetVelocity().Size2D());
    Game = PalmRun2Game::In(Owner);
}

bool FPalmRun2B::Resolve(const FBoneContainer& Bones)
{
    const uint64 Seen = SeenAt;
    SeenAt = GFrameCounter;
    if (bResolved && Serial == Bones.GetSerialNumber()) return bBones;
    const bool bSame = bResolved && Asset == Bones.GetAsset() && PalmPoseKeeps(Seen);
    Asset = Bones.GetAsset();
    bResolved = true;
    Serial = Bones.GetSerialNumber();
    bBones = true;
    for (int32 I = 0; I < Run2Bones; ++I)
    {
        const int32 Index = Bones.GetPoseBoneIndexForBoneName(FName(Run2Names[I]));
        const FCompactPoseBoneIndex Compact = Index != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)) : FCompactPoseBoneIndex(INDEX_NONE);
        Bone[I] = Compact.GetInt();
        if (!Compact.IsValid()) bBones = false;
        else if (Run2Parent[I] >= 0 && Bones.GetParentBoneIndex(Compact).GetInt() != Bone[Run2Parent[I]]) bBones = false;
    }
    static const TCHAR* const FingerNames[4] = { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky") };
    for (int32 Side = 0; Side < 2; ++Side)
        for (int32 F = 0; F < 4; ++F)
            for (int32 J = 0; J < 3; ++J)
            {
                const FName Name(*FString::Printf(TEXT("%s_0%d_%s"), FingerNames[F], J + 1, Side == 0 ? TEXT("l") : TEXT("r")));
                const int32 Index = Bones.GetPoseBoneIndexForBoneName(Name);
                Finger[Side][F][J] = Index != INDEX_NONE ? Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Index)).GetInt() : INDEX_NONE;
            }
    if (!bBones) UE_LOG(LogTemp, Warning, TEXT("PALM_RUN2B the skeleton is not the leader's (a bone is missing or hangs elsewhere): the layer stays off for it"));
    if (!bSame || !bBones) Reset();
    return bBones;
}

void FPalmRun2B::Evaluate(FPoseContext& Output, float Dt)
{
    if (!GPalmRun2B || !bPlayer)
    {
        if (Weight > 0.f || bHadPlace) Reset();
        return;
    }
    const float Wanted = Gait != 0 ? 1.f : 0.f;
    if (Wanted <= 0.f && Weight <= 0.f)
    {
        if (bHadPlace) Reset();
        return;
    }
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!Resolve(Bones)) return;
    Dt = FMath::Clamp(Dt, 0.f, .25f);
    const auto At = [this](int32 I) { return FCompactPoseBoneIndex(Bone[I]); };

    const bool bComesIn = Weight <= 0.f;
    if (Gait != 0)
    {
        const float To = Gait == 2 ? 1.f : 0.f;
        Mix = bComesIn ? To : FMath::FInterpConstantTo(Mix, To, Dt, 1.f / GRun2GaitMix);
    }
    StrideSpeed = bComesIn ? Speed : FMath::FInterpTo(StrideSpeed, Speed, Dt, 8.f);

    const double V = FMath::Max(StrideSpeed, 80.f);
    const float Fast = float(FMath::Clamp((V - GRun2Sprint.SpeedRef) / (GRun2SprintFast.SpeedRef - GRun2Sprint.SpeedRef), 0., 1.));
    const float M = Mix * Mix * (3.f - 2.f * Mix);
    const int32 Look = FMath::Clamp(GRun2Look, 0, int32(Run2Looks) - 1);
    FRun2Set Set;
    for (const FRun2Key& Key : Run2Keys)
        Set.*Key.Value = FMath::Lerp(GRun2Jog.*Key.Value, FMath::Lerp(GRun2SprintLook[Look].*Key.Value, GRun2SprintFastLook[Look].*Key.Value, Fast), M);
    PalmRun2SeamB::Shape([&Set](const TCHAR* Name) -> float* { for (const FRun2Key& Key : Run2Keys) if (!FCString::Stricmp(Key.Name, Name)) return &(Set.*Key.Value); return nullptr; }, Speed, Dt, bComesIn, Phase);
    if (Game.LandT >= 0.f)
    {
        const float E = Game.LandT < Game.LandDown ? FMath::SmoothStep(0.f, 1.f, (Game.LandT + .4f * Game.LandDown) / (1.4f * Game.LandDown)) : 1.f - FMath::SmoothStep(0.f, 1.f, (Game.LandT - Game.LandDown) / Game.LandUp);
        Set.HipDrop += Game.LandDip * E; Set.KneeGive += .5f * Game.LandDip * E; Set.Lean += Game.LandLean * E; Set.ArmOut += Game.LandArms * E;
    }
    if (Game.Turn > 0.f)
    {
        Set.ArmOut += Game.TurnArms * Game.Turn; Set.ArmSwing *= 1.f - .3f * Game.Turn; Set.ChestTurn *= 1.f - .4f * Game.Turn;
        Set.HipDrop += Game.TurnDrop * Game.Turn; Set.TrackWidth += Game.TurnTrack * Game.Turn; Set.HeelKick *= 1.f - .3f * Game.Turn;
    }

    const double JogStride = 2. * (GRun2Jog.SpeedRef * 60. / GRun2Jog.StepsPerMinute) * FMath::Pow(V / GRun2Jog.SpeedRef, double(GRun2Jog.StepGrow));
    const double SprintStride = V <= GRun2Sprint.SpeedRef
        ? 2. * (GRun2Sprint.SpeedRef * 60. / GRun2Sprint.StepsPerMinute) * FMath::Pow(V / GRun2Sprint.SpeedRef, double(GRun2Sprint.StepGrow))
        : 2. * V * 60. / FMath::Lerp(GRun2Sprint.StepsPerMinute, GRun2SprintFast.StepsPerMinute, Fast);
    const double Stride = FMath::Lerp(JogStride, SprintStride, double(M)) * PalmRun2SeamB::Longer();

    FPoseContext Mine(Output);
    Mine.ResetToRefPose();
    FTransform Ref[Run2Bones], Local[Run2Bones], PelvisParent;
    FCSPose<FCompactPose> RefPose;
    RefPose.InitPose(Mine.Pose);
    {
        for (int32 I = 0; I < Run2Bones; ++I)
        {
            Ref[I] = RefPose.GetComponentSpaceTransform(At(I));
            Local[I] = Mine.Pose[At(I)];
        }
        const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(At(KPelvis));
        PelvisParent = Above.IsValid() ? RefPose.GetComponentSpaceTransform(Above) : FTransform::Identity;
    }
    FRun2Body B;
    B.U = FVector::UpVector;
    B.L = FVector::VectorPlaneProject(Ref[KThighL].GetLocation() - Ref[KThighR].GetLocation(), B.U).GetSafeNormal();
    B.F = FVector::VectorPlaneProject((Ref[KBallL].GetLocation() - Ref[KFootL].GetLocation()) + (Ref[KBallR].GetLocation() - Ref[KFootR].GetLocation()), B.U);
    B.F = (B.F - B.L * FVector::DotProduct(B.F, B.L)).GetSafeNormal();
    if (B.L.IsNearlyZero() || B.F.IsNearlyZero()) return;
    B.Origin = FVector::VectorPlaneProject(Ref[KPelvis].GetLocation(), B.U);
    B.HipHalf = .5 * FVector::Dist(Ref[KThighL].GetLocation(), Ref[KThighR].GetLocation());
    B.AnkleH = .5 * (Ref[KFootL].GetLocation().Z + Ref[KFootR].GetLocation().Z);
    B.BallH = .5 * (Ref[KBallL].GetLocation().Z + Ref[KBallR].GetLocation().Z);
    B.BallAhead = .5 * (FVector::DotProduct(Ref[KBallL].GetLocation() - Ref[KFootL].GetLocation(), B.F) + FVector::DotProduct(Ref[KBallR].GetLocation() - Ref[KFootR].GetLocation(), B.F));
    B.HipH = .5 * (Ref[KThighL].GetLocation().Z + Ref[KThighR].GetLocation().Z);
    B.HipAhead = .5 * FVector::DotProduct(Ref[KThighL].GetLocation() + Ref[KThighR].GetLocation() - 2. * B.Origin, B.F);
    B.ThighLen = Local[KCalfL].GetLocation().Size();
    B.CalfLen = Local[KFootL].GetLocation().Size();

    const FVector Here = MeshToWorld.GetLocation();
    double Travel = double(Speed) * Dt;
    if (bHadPlace)
    {
        const double Moved = FVector::Dist2D(Here, Place);
        if (Moved > 250.) Shoes[0] = Shoes[1] = FShoe();
        else Travel = Moved;
    }
    else Travel = 0.;
    Place = Here;
    bHadPlace = true;
    Travel += PalmRun2Game::WallStride(Dt) * Stride;
    if (bComesIn)
    {

        FCSPose<FCompactPose> Shown;
        Shown.InitPose(Output.Pose);
        const FVector Hips = Shown.GetComponentSpaceTransform(At(KPelvis)).GetLocation();
        const FVector Seen[2] = { Shown.GetComponentSpaceTransform(At(KFootL)).GetLocation() - Hips, Shown.GetComponentSpaceTransform(At(KFootR)).GetLocation() - Hips };
        double Best = TNumericLimits<double>::Max();
        for (int32 Step = 0; Step < 64; ++Step)
        {
            const double Try = Step / 64.;
            double Cost = 0.;
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const FRun2Foot Foot = Run2FootAt(B, Set, Stride, Side, FMath::Frac(Try + (Side == 0 ? 0. : .5)), nullptr, nullptr);
                const FVector Off = Foot.Ankle - B.Origin;
                Cost += FMath::Square(FVector::DotProduct(Off, B.F) - FVector::DotProduct(Seen[Side], B.F)) + FMath::Square(Off.Z - (Seen[Side].Z + Hips.Z));
            }
            if (Cost < Best) { Best = Cost; Phase = Try; }
        }
        if (Game.LandT >= 0.f) Phase = Seen[0].Z <= Seen[1].Z ? .01 : .51;
        Shoes[0] = Shoes[1] = FShoe();

        if (GRun2HandOverPlant)
            for (int32 Side = 0; Side < 2; ++Side)
            {
                if (FMath::Frac(Phase + (Side == 0 ? 0. : .5)) >= Set.Duty) continue;
                FVector Ball = Shown.GetComponentSpaceTransform(At(Side == 0 ? KBallL : KBallR)).GetLocation();
                Ball.Z = B.Origin.Z;
                Shoes[Side].PlantWorld = MeshToWorld.TransformPosition(Ball);
                Shoes[Side].bPlanted = true;
            }
    }
    else
    {
        double Adv = Travel / FMath::Max(Stride, 20.);

        const int32 Inner = Game.TurnPlant > 0.f ? 1 : Game.TurnPlant < 0.f ? 0 : -1;
        bPlantNew = false; bPlantLetGo = false;
        if (Inner < 0 || Game.Turn < .05f)
        {
            PlantT = -1.f;
            if (Game.Turn < .05f) bPlantDone = false;
        }
        else if (!bPlantDone)
        {
            const double Pin = FMath::Frac(Phase + (Inner == 0 ? 0. : .5));
            if (PlantT < 0.f)
            {
                if (Game.Turn >= Game.PlantFrom && Speed <= Game.PlantUnder)
                {
                    if (Pin >= Set.Duty) Adv = FMath::Min(1. - Pin + 1.e-3, FMath::Max(Adv, double(GRun2Smooth ? FMath::Min(Game.PlantHurry, GRun2PlantRuns) : Game.PlantHurry) * Dt));
                    if (FMath::Frac(Pin + Adv) < Set.Duty) { PlantT = 0.f; PlantSide = Inner; bPlantNew = Pin >= Set.Duty; bPlantFar = false; PlantP0 = FMath::Frac(Pin + Adv); }
                }
            }
            else
            {
                PlantT += Dt;
                Adv = double(Dt) * FMath::Max(Set.Duty - PlantP0, .05) / FMath::Max(Game.PlantMost, .05f);
                if (GRun2Smooth) Adv = FMath::Clamp(PlantGone * Set.Duty - Pin + 1.e-3, Adv, FMath::Max(Adv, double(GRun2PlantRuns) * Dt));        // as far as the hip has gone past the foot, so far the step has gone: the heel is up when he leaves it
                const bool bEnds = PlantSide != Inner || Game.Turn < .6f * Game.PlantFrom || PlantT > Game.PlantMost || bPlantFar;
                if (GRun2Smooth && bEnds && Pin < Set.Duty) Adv = FMath::Min(Set.Duty - Pin + 1.e-3, FMath::Max(Adv, double(GRun2PlantRuns) * Dt));        // he does not jump to the end of the step, he runs through it
                else if (bEnds || Pin >= Set.Duty)
                {
                    Adv = FMath::Max(Set.Duty - Pin, 0.) + 1.e-3;
                    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 PLANT the inner foot (%s) is let go after %.2f s (%s)"), PlantSide == 0 ? TEXT("left") : TEXT("right"), PlantT,
                        bPlantFar ? TEXT("the hips are too far from it") : Pin >= Set.Duty ? TEXT("its stance ended") : PlantT > Game.PlantMost ? TEXT("PlantMost") : TEXT("the turn is over"));
                    PlantT = -1.f; bPlantDone = true; bPlantLetGo = true;
                }
            }
        }
        Phase = FMath::Frac(Phase + Adv);
        Strides += Adv;
    }
    if (bComesIn) { PlantT = -1.f; bPlantDone = false; bPlantNew = false; bPlantLetGo = false; }
    for (int32 Side = 0; Side < 2; ++Side)        // on its way to where he will plant it
    {
        const bool bAims = GRun2Smooth && !bPlantDone && Game.Turn >= Game.PlantFrom && Speed <= Game.PlantUnder && (Side == 0 ? Game.TurnPlant < 0.f : Game.TurnPlant > 0.f);
        PlantAim[Side] = bComesIn ? 0.f : FMath::FInterpConstantTo(PlantAim[Side], bAims ? 1.f : 0.f, Dt, 1.f / .08f);
    }
    PlantW = FMath::FInterpConstantTo(PlantW, PlantT >= 0.f ? 1.f : 0.f, Dt, 1.f / .08f);
    if (bComesIn)
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2B comes in gait=%d phase=%.3f speed=%.0f stride=%.1f fast=%.2f hip_h=%.1f thigh=%.1f calf=%.1f ankle_h=%.1f ball_h=%.1f ball_ahead=%.1f"),
            Gait, Phase, Speed, Stride, Fast, B.HipH, B.ThighLen, B.CalfLen, B.AnkleH, B.BallH, B.BallAhead);
    Weight = FMath::FInterpConstantTo(Weight, Wanted, Dt, 1.f / (Wanted > 0.f ? (Game.LandT >= 0.f ? Game.LandIn : GRun2BlendIn) : PalmRun2Game::Out(GRun2BlendOut)));
    if (bComesIn && Weight <= 0.f) Weight = .001f;

    FRun2Set LegSet[2] = { Set, Set };
    if (Set.LegAsym != 0.f || Set.LegVary != 0.f)
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Sign = Side == 0 ? 1. : -1.;
            const double Drift = Set.LegVary * FMath::Sin(2. * UE_DOUBLE_PI * (Side == 0 ? .309 : .273) * Strides + (Side == 0 ? .4 : 2.1));
            LegSet[Side].DriveThigh = float(Set.DriveThigh * (1. + Sign * Set.LegAsym + Drift));
            LegSet[Side].FoldKnee = float(Set.FoldKnee * (1. + Sign * Set.LegAsym - Drift));
            LegSet[Side].ReachThigh = float(Set.ReachThigh * (1. + .5 * Drift));
        }

    FRun2Foot Feet[2];
    for (int32 Side = 0; Side < 2; ++Side)
    {
        FShoe& Shoe = Shoes[Side];
        const double P = FMath::Frac(Phase + (Side == 0 ? 0. : .5));
        const double Track = (Side == 0 ? 1. : -1.) * Set.TrackWidth * B.HipHalf;
        const FVector Model = B.Origin + B.F * (Set.AheadShare * Set.Duty * Stride - P * Stride) + B.L * Track;
        const FVector Inside = B.Origin + B.F * double(Game.PlantAhead) + B.L * ((Side == 0 ? 1. : -1.) * Game.PlantIn * Game.Turn);
        const FVector Lands = GRun2Smooth ? FMath::Lerp(B.Origin + B.F * (Set.AheadShare * Set.Duty * Stride) + B.L * Track, Inside, double(PlantAim[Side])) : Inside;        // where he plants it
        if (P < Set.Duty)
        {
            const bool bHeld = PlantT >= 0.f && PlantSide == Side;
            if (!Shoe.bPlanted)
            {
                Shoe.PlantWorld = MeshToWorld.TransformPosition(bHeld ? Lands : Model);
                Shoe.bPlanted = true;
                if (bHeld) UE_LOG(LogTemp, Display, TEXT("PALM_RUN2GAME3 PLANT the inner foot (%s) comes down %.0f cm to the inside at regime %.2f, speed %.0f"), Side == 0 ? TEXT("left") : TEXT("right"), Game.PlantIn * Game.Turn, Game.Turn, Speed);
            }
            FVector Plant = MeshToWorld.InverseTransformPosition(Shoe.PlantWorld);
            Plant.Z = B.Origin.Z;

            Plant = Model + (Plant - Model).GetClampedToMaxSize(bHeld ? 400. : GRun2PlantSlack);
            if (bHeld)
            {
                const FVector Off = B.Origin + B.L * ((Side == 0 ? 1. : -1.) * B.HipHalf) - Plant;
                const double Behind = FVector::DotProduct(Off, B.F), Beside = FVector::DotProduct(Off, B.L), Can = FMath::Sqrt(FMath::Max(100., FMath::Square(.85 * Game.PlantReach) - Beside * Beside));
                bPlantFar = Off.Size2D() > Game.PlantReach;
                PlantGone = FMath::Clamp((Behind + Game.PlantAhead) / (Can + Game.PlantAhead), 0., 1.);
            }
            Feet[Side] = Run2FootAt(B, LegSet[Side], Stride, Side, P, &Plant, nullptr);
            Shoe.SwingFrom = Plant;
            Shoe.bSwingKnown = false;
        }
        else
        {
            if (Shoe.bPlanted)
            {

                FVector Plant = MeshToWorld.InverseTransformPosition(Shoe.PlantWorld);
                Plant.Z = B.Origin.Z;
                Plant = Model + (Plant - Model).GetClampedToMaxSize((bPlantLetGo || PlantT >= 0.f) && PlantSide == Side ? 400. : GRun2PlantSlack);
                Shoe.SwingFrom = Plant + B.F * ((P - Set.Duty) * Stride);
                Shoe.bPlanted = false;
                Shoe.bSwingKnown = true;
            }
            Feet[Side] = Run2FootAt(B, LegSet[Side], Stride, Side, P, nullptr, Shoe.bSwingKnown ? &Shoe.SwingFrom : nullptr, GRun2Smooth && PlantAim[Side] > 0.f ? &Lands : nullptr);
        }
    }

    const double Tau = 2. * UE_DOUBLE_PI;
    const double Mid = Set.Duty * .5;
    const double Beat = Tau * 2. * (Phase - Mid);
    const double Side1 = FMath::Cos(Tau * (Phase - Mid));

    const double Drift1 = Set.Vary * FMath::Sin(Tau * .381 * Strides), Drift2 = Set.Vary * FMath::Sin(Tau * .236 * Strides + 1.3);
    double Bob = -Set.HipBob * FMath::Cos(Beat + Set.BobSkew * FMath::Sin(Beat)) * (1. + Set.Asym * Side1) * (1. + Drift2);
    if (Set.KneeGive != 0.f)
    {

        double Give = 0.;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double P = FMath::Frac(Phase + (Side == 0 ? 0. : .5));
            if (P < Set.Duty) Give = FMath::Max(Give, FMath::Sin(UE_DOUBLE_PI * FMath::Pow(P / Set.Duty, .8)));
        }
        Bob -= Set.KneeGive * Give;
    }
    const double Sway = Set.HipSway * Side1 * (1. + .5 * Set.Asym);
    const double Turn = Set.HipTurn * FMath::Cos(Tau * (Phase - .02));
    const double List = Set.HipList * Side1;
    const double Chest = -Set.ChestTurn * (1. + 2. * Drift1) * FMath::Cos(Tau * (Phase - .02 - Set.ChestLag));

    static const double RoundBack[7] = {.45, .60, .78, .92, 1., .65, .40}, StraightBack[7] = {.88, .96, 1., 1., 1., .80, .55};
    double SpineLean[8];
    for (int32 I = 0; I < 7; ++I) SpineLean[I] = FMath::Lerp(RoundBack[I], StraightBack[I], double(Set.BackStraight));
    SpineLean[7] = Set.HeadLean;
    const double HipsLean = Set.PelvisLean;
    const auto LineLean = [&](double Applied)
    {
        FTransform Chain = Ref[KPelvis];
        Chain.SetRotation(Run2Toward(B.U, B.F, HipsLean * Applied) * Ref[KPelvis].GetRotation());
        const FVector Hips = Chain.GetLocation();
        for (int32 I = KSpine1; I <= KNeck1; ++I)
        {
            Chain = Local[I] * Chain;
            Chain.SetRotation(Run2Toward(B.U, B.F, SpineLean[I - KSpine1] * Applied) * Ref[I].GetRotation());
        }
        const FVector Line = Chain.GetLocation() - Hips;
        return FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Line, B.F), FVector::DotProduct(Line, B.U)));
    };
    const double LeanAt0 = LineLean(0.), LeanAt20 = LineLean(20.);
    const double Lean = (Set.Lean * (1. + Set.LeanBeat * FMath::Cos(Beat)) - LeanAt0) * 20. / FMath::Max(LeanAt20 - LeanAt0, 1.);
    const auto Trunk = [&B](double Yaw, double Roll, double Pitch)
    {
        return Run2Toward(B.L, B.F, Yaw) * Run2Toward(B.L, B.U, Roll) * Run2Toward(B.U, B.F, Pitch);
    };
    FTransform Now[Run2Bones];
    Now[KPelvis] = Ref[KPelvis];
    Now[KPelvis].SetRotation(Trunk(Turn, List, HipsLean * Lean) * Ref[KPelvis].GetRotation());
    Now[KPelvis].SetTranslation(Ref[KPelvis].GetLocation() + B.L * Sway + B.U * (Bob - Set.HipDrop));
    const double Bank = PalmRun2Game::Bank() + double(Game.TurnPlant) * Game.PlantLean * PlantW;
    if (Bank != 0.) { Now[KPelvis].SetRotation(Trunk(Turn, List + Bank, HipsLean * Lean) * Ref[KPelvis].GetRotation()); Now[KPelvis].AddToTranslation(-B.L * (PalmRun2Game::BankShift() * B.HipH * FMath::Sin(FMath::DegreesToRadians(Bank)))); }

    {
        double Lower = 0.;
        for (int32 Side = 0; Side < 2; ++Side)
        {
            if (!Feet[Side].bStance) continue;
            const int32 Thigh = Side == 0 ? KThighL : KThighR, Calf = Side == 0 ? KCalfL : KCalfR, Foot = Side == 0 ? KFootL : KFootR;
            const double Reach = GRun2MaxReach * (Local[Calf].GetLocation().Size() + Local[Foot].GetLocation().Size());
            const FVector Hip = (Local[Thigh] * Now[KPelvis]).GetLocation();
            const FVector To = Feet[Side].Ankle - Hip;
            const double Flat = FVector(To.X, To.Y, 0.).Size();
            const double Leaves = GRun2Smooth ? 1. - FMath::SmoothStep(.5, .85, FMath::Frac(Phase + (Side == 0 ? 0. : .5)) / Set.Duty) : 1.;        // a shoe about to leave the ground goes with the leg
            if (To.Size() > Reach && Flat < Reach) Lower = FMath::Max(Lower, (-To.Z - FMath::Sqrt(Reach * Reach - Flat * Flat)) * Leaves);
        }
        Lower = FMath::Min(Lower, 10. + Game.PlantDrop * PlantW);
        if (bComesIn || !GRun2Smooth) { HipGives = float(Lower); HipGivesRate = 0.f; }
        else
        {
            FMath::CriticallyDampedSmoothing(HipGives, HipGivesRate, float(Lower), 0.f, Dt, Lower > HipGives ? .03f : .06f);
            Lower = HipGives;
        }
        Now[KPelvis].AddToTranslation(-B.U * Lower);
        if (PlantW > 0.f && PlantSide >= 0 && Feet[PlantSide].bStance)
            Now[KPelvis].AddToTranslation(FVector::VectorPlaneProject(Feet[PlantSide].Ankle - Now[KPelvis].GetLocation(), B.U) * (.2 * PlantW));
    }

    const double Nod = Set.HeadNod * FMath::Cos(Beat - 1.);
    const double Spine[8][3] = {
        {.70, .00, .60}, {.40, .20, .30}, {.15, .50, .00}, {.00, .80, -.20}, {.00, 1.0, -.35}, {.00, .50, .00}, {.00, .20, .00}, {.00, .05, .00} };

    const double NeckShare[4] = {.25, .35, .25, .15};

    double RideYaw = 0., RideRoll = 0.;
    if (Set.HeadRide != 0.f)
    {
        const double Late = .07;
        RideYaw = -Set.HeadRide * Set.ChestTurn * (1. + 2. * Drift1) * FMath::Cos(Tau * (Phase - .02 - Set.ChestLag - Late));
        RideRoll = -Set.HeadRide * Set.ChestRoll * FMath::Cos(Tau * (Phase - Mid - Late));
    }
    double NeckOff = 0.;
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        for (int32 I = KSpine1; I <= KHead; ++I)
        {
            const double* Row = Spine[I - KSpine1];
            Now[I] = Local[I] * Now[I - 1];
            static const double RollShare[8] = {0., .15, .45, .80, 1., .55, .25, 0.};
            double Yaw = Row[0] * Turn + Row[1] * Chest, Roll = Row[2] * List - RollShare[I - KSpine1] * Set.ChestRoll * Side1;
            if (Set.HeadRide != 0.f && I >= KNeck2) { Yaw += (I == KHead ? 1. : .5) * RideYaw; Roll += (I == KHead ? 1. : .5) * RideRoll; }
            if (Bank != 0.) Roll += (I == KHead ? PalmRun2Game::BankHead() : 1.) * Bank;
            Now[I].SetRotation(Trunk(Yaw, Roll,
                (I == KHead ? Set.HeadLean * Set.Lean + Nod : SpineLean[I - KSpine1] * Lean)) * Ref[I].GetRotation());
            if (Pass == 1 && I >= KSpine3 && I <= KNeck1) Now[I].AddToTranslation(-B.L * (NeckOff * NeckShare[I - KSpine3]));
        }
        if (Pass == 0)
            NeckOff = FVector::DotProduct(Now[KNeck1].GetLocation() - Now[KPelvis].GetLocation(), B.L)
                - FVector::DotProduct(Ref[KNeck1].GetLocation() - Ref[KPelvis].GetLocation(), B.L) + (1. - Set.HeadSway) * Sway;
        if (Pass == 0 && Bank != 0. && Game.Turn > 0.f)
            NeckOff += Game.TurnTip * Game.Turn * (Now[KNeck1].GetLocation().Z - Now[KPelvis].GetLocation().Z) * FMath::Sin(FMath::DegreesToRadians(Bank));
    }

    const FQuat ArmFrame = Trunk(Chest, 0., .5 * Lean);

    const double ArmPeak = FMath::Lerp(.5, Set.Duty + Set.DriveAt * (1. - Set.Duty) - .5, double(Set.Regime));
    double ArmSwingNow[2] = { 0., 0. };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Clav = Side == 0 ? KClavL : KClavR, Upper = Clav + 1, Lower = Clav + 2, Hand = Clav + 3;
        const FVector Out = B.L * (Side == 0 ? 1. : -1.);
        const double Part = 1. + Set.Asym * (Side == 0 ? -1. : 1.);
        const double Swing = FMath::Cos(Tau * (Phase - (Side == 0 ? ArmPeak : ArmPeak + .5) - Set.ArmLag * Part));
        const double AtShoulder = -Set.ArmBack + Set.ArmSwing * Part * (1. + (Side == 0 ? 1. : -.6) * Drift1) * Swing;
        const double AtElbow = Set.Elbow * (1. + .5 * Set.Asym * (Side == 0 ? 1. : -1.)) + Set.ElbowPump * Swing;
        ArmSwingNow[Side] = Swing;
        double FlareW = .5 - .5 * Swing;
        if (Set.FlareSharp != 0.f) FlareW = FMath::Lerp(FlareW, FlareW * FlareW, double(Set.FlareSharp));
        const double ArmOutNow = Set.ArmOut + (Game.TurnPlant != 0.f ? ((Game.TurnPlant > 0.f) == (Side == 1) ? -.4 : 1.) * Game.PlantOuter * Game.Turn : 0.);
        const FQuat Off = Run2Toward(-B.F, Out, Set.ArmFlare * FlareW) * Run2Toward(-B.U, Out, ArmOutNow);
        const FVector UpperDir = ArmFrame.RotateVector(Off.RotateVector(Run2Toward(-B.U, B.F, AtShoulder).RotateVector(-B.U)));
        const FQuat Across = Run2Toward(B.F, -Out, Set.ArmAcross * (.5 + .5 * Swing));

        const FQuat LowerOff = Set.ArmFlare > 0.f ? Run2Toward(-B.U, Out, ArmOutNow * (.5 + .5 * Swing)) : Off;
        FVector LowerOwn = Across.RotateVector(LowerOff.RotateVector(Run2Toward(-B.U, B.F, AtShoulder + AtElbow).RotateVector(-B.U)));
        if (Set.ForearmIn != 0.f) LowerOwn = Run2Toward(-B.U, -Out, Set.ForearmIn * FlareW).RotateVector(LowerOwn);
        const FVector LowerDir = ArmFrame.RotateVector(LowerOwn);
        Now[Clav] = Local[Clav] * Now[KSpine5];
        if (Set.ShoulderLift != 0.f || Set.ShoulderDrive != 0.f)
        {

            const double BackW = .5 - .5 * Swing, FrontW = .5 + .5 * Swing;
            const FVector OutC = ArmFrame.RotateVector(Out), UpC = ArmFrame.RotateVector(B.U), FwdC = ArmFrame.RotateVector(B.F);
            const FQuat Shrug = Run2Toward(OutC, UpC, Set.ShoulderLift * (BackW * BackW - .33 * FrontW * FrontW)) * Run2Toward(OutC, FwdC, Set.ShoulderDrive * Swing);
            Now[Clav].SetRotation(Shrug * Now[Clav].GetRotation());
        }
        Now[Upper] = Local[Upper] * Now[Clav];
        const FVector WasUpper = ((Local[Lower] * Now[Upper]).GetLocation() - Now[Upper].GetLocation()).GetSafeNormal();
        Now[Upper].SetRotation(FQuat::FindBetweenNormals(WasUpper, UpperDir.GetSafeNormal()) * Now[Upper].GetRotation());
        Now[Lower] = Local[Lower] * Now[Upper];
        const FVector WasLower = ((Local[Hand] * Now[Lower]).GetLocation() - Now[Lower].GetLocation()).GetSafeNormal();
        Now[Lower].SetRotation(FQuat::FindBetweenNormals(WasLower, LowerDir.GetSafeNormal()) * Now[Lower].GetRotation());
        Now[Hand] = Local[Hand] * Now[Lower];
        if (Set.WristLag != 0.f)
        {

            const double SwingVel = -FMath::Sin(Tau * (Phase - (Side == 0 ? ArmPeak : ArmPeak + .5) - Set.ArmLag * Part));
            Now[Hand].SetRotation(Run2Toward(-B.U, B.F, -Set.WristLag * SwingVel) * Now[Hand].GetRotation());
        }
    }

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Thigh = Side == 0 ? KThighL : KThighR, Calf = Thigh + 1, Foot = Thigh + 2, Ball = Thigh + 3;
        const FVector Out = B.L * (Side == 0 ? 1. : -1.);
        Now[Thigh] = Local[Thigh] * Now[KPelvis];
        Now[Calf] = Local[Calf] * Now[Thigh];
        Now[Foot] = Local[Foot] * Now[Calf];
        const FVector Hip = Now[Thigh].GetLocation();
        const double Reach = GRun2MaxReach * (Local[Calf].GetLocation().Size() + Local[Foot].GetLocation().Size());
        FVector Target = Feet[Side].Ankle;
        if (FVector::Dist(Hip, Target) > Reach) Target = Hip + (Target - Hip).GetSafeNormal() * Reach;
        AnimationCore::SolveTwoBoneIK(Now[Thigh], Now[Calf], Now[Foot], Hip + B.F * 1000. + Out * 70., Target, false, 1., 1.);
        if (Set.Regime > 0.f && !Feet[Side].bStance)
        {

            const FVector Shank = (Now[Foot].GetLocation() - Now[Calf].GetLocation()).GetSafeNormal();
            const double Phi = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Shank, B.F), -FVector::DotProduct(Shank, B.U)));
            const double Tw = Feet[Side].SwingT;
            const double Win = Set.Regime * FMath::SmoothStep(0., .18, Tw) * (1. - FMath::SmoothStep(.78, 1., Tw));
            const double Pitch = FMath::Lerp(Feet[Side].Pitch, Set.FootFollow * Phi - Set.FootPoint, Win);
            Feet[Side].Turn = Pitch >= 0. ? Run2Toward(B.F, B.U, Pitch) : Run2Toward(B.F, -B.U, -Pitch);
        }
        Now[Foot].SetRotation(Feet[Side].Turn * Ref[Foot].GetRotation());
        Now[Ball] = Local[Ball] * Now[Foot];
        Now[Ball].SetRotation(FQuat::Slerp(Feet[Side].Turn * Ref[Ball].GetRotation(), Ref[Ball].GetRotation(), Feet[Side].ToeFlat));
    }

    if (Set.FingerCurl != 0.f)
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const int32* Index = Finger[Side][0];
            const int32* Little = Finger[Side][3];
            if (Index[0] == INDEX_NONE || Little[0] == INDEX_NONE) continue;
            const FVector Wrist = Ref[Side == 0 ? KHandL : KHandR].GetLocation();
            FVector Palm = FVector::CrossProduct(RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Index[0])).GetLocation() - Wrist,
                RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Little[0])).GetLocation() - Wrist).GetSafeNormal();
            if (Palm.Z > 0.) Palm = -Palm;
            static const double PerFinger[4] = {.85, 1., 1.1, 1.2}, PerJoint[3] = {1., 1.25, .8};
            double CurlNow = Set.FingerCurl;
            if (Set.FistLive != 0.f) CurlNow += Set.FistLive * ArmSwingNow[Side];
            for (int32 F = 0; F < 4; ++F)
            {
                const int32* Chain = Finger[Side][F];
                if (Chain[0] == INDEX_NONE || Chain[1] == INDEX_NONE || Chain[2] == INDEX_NONE) continue;
                const FVector Along = (RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Chain[2])).GetLocation()
                    - RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Chain[0])).GetLocation()).GetSafeNormal();
                const FVector Towards = (Palm - Along * FVector::DotProduct(Palm, Along)).GetSafeNormal();
                if (Along.IsNearlyZero() || Towards.IsNearlyZero()) continue;
                for (int32 J = 0; J < 3; ++J)
                {
                    const FCompactPoseBoneIndex Joint(Chain[J]);
                    const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(Joint);
                    if (!Above.IsValid()) continue;
                    const FQuat Curl = Run2Toward(Along, Towards, CurlNow * PerFinger[F] * PerJoint[J]);
                    Mine.Pose[Joint].SetRotation((RefPose.GetComponentSpaceTransform(Above).GetRotation().Inverse() * Curl
                        * RefPose.GetComponentSpaceTransform(Joint).GetRotation()).GetNormalized());
                }
            }
        }

    Mine.Pose[At(KPelvis)] = Now[KPelvis].GetRelativeTransform(PelvisParent);
    for (int32 I = 1; I < Run2Bones; ++I) Mine.Pose[At(I)] = Now[I].GetRelativeTransform(Now[Run2Parent[I]]);
    const float Alpha = Weight >= 1.f ? 1.f : Weight * Weight * (3.f - 2.f * Weight);
    if (PalmRun2Game::LegsOnly(Wanted > 0.f))
    {
        FCSPose<FCompactPose> Aimed;
        Aimed.InitPose(Output.Pose);
        const FQuat TrunkAimed = Aimed.GetComponentSpaceTransform(At(KSpine1)).GetRotation();
        const FCompactPoseBoneIndex AboveHips = Bones.GetParentBoneIndex(At(KPelvis));
        const FQuat AboveAimed = AboveHips.IsValid() ? Aimed.GetComponentSpaceTransform(AboveHips).GetRotation() : FQuat::Identity;
        for (int32 I : { int32(KPelvis), int32(KThighL), int32(KCalfL), int32(KFootL), int32(KBallL), int32(KThighR), int32(KCalfR), int32(KFootR), int32(KBallR) })
        {
            const FTransform Was = Output.Pose[At(I)];
            Output.Pose[At(I)].Blend(Was, Mine.Pose[At(I)], Alpha);
        }
        Output.Pose[At(KSpine1)].SetRotation(((AboveAimed * Output.Pose[At(KPelvis)].GetRotation()).Inverse() * TrunkAimed).GetNormalized());
        return;
    }
    for (FCompactPoseBoneIndex Index : Output.Pose.ForEachBoneIndex())
    {
        if (Alpha >= 1.f) Output.Pose[Index] = Mine.Pose[Index];
        else
        {
            const FTransform Shown = Output.Pose[Index];
            Output.Pose[Index].Blend(Shown, Mine.Pose[Index], Alpha);
        }
    }
}

namespace
{

double Run2Keyed(double T, const double* Ts, const double* Vs, int32 Count)
{
    if (T <= Ts[0]) return Vs[0];
    for (int32 I = 1; I < Count; ++I)
        if (T < Ts[I])
        {
            const double U = (T - Ts[I - 1]) / FMath::Max(Ts[I] - Ts[I - 1], 1.e-4);
            return FMath::Lerp(Vs[I - 1], Vs[I], U * U * (3. - 2. * U));
        }
    return Vs[Count - 1];
}
}

void FPalmRun2B::Meet(FPoseContext& Output, float Dt)
{
    const FPalmRun2GameIn& G = Game;
    MeetMoved[0] = MeetMoved[1] = FVector::ZeroVector;
    if (!GPalmRun2B || !bPlayer || (G.MeetArms <= 0.f && G.MeetT < 0.f && G.Hold <= 0.f && G.MeetKeep <= 0.f && G.MeetStay <= 0.f))
    {
        MeetSerial = 0;
        MeetOther = -1.f;
        return;
    }
    const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
    if (!Resolve(Bones)) return;
    const auto At = [this](int32 I) { return FCompactPoseBoneIndex(Bone[I]); };

    FPoseContext Mine(Output);
    Mine.ResetToRefPose();
    FCSPose<FCompactPose> RefPose;
    RefPose.InitPose(Mine.Pose);
    FCSPose<FCompactPose> ShownPose;
    ShownPose.InitPose(Output.Pose);
    FTransform Ref[Run2Bones], Local[Run2Bones], Shown[Run2Bones], ShownLocal[Run2Bones];
    for (int32 I = 0; I < Run2Bones; ++I)
    {
        Ref[I] = RefPose.GetComponentSpaceTransform(At(I));
        Local[I] = Mine.Pose[At(I)];
        Shown[I] = ShownPose.GetComponentSpaceTransform(At(I));
        ShownLocal[I] = Output.Pose[At(I)];
    }
    const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(At(KPelvis));
    const FTransform AboveShown = Above.IsValid() ? ShownPose.GetComponentSpaceTransform(Above) : FTransform::Identity;
    FRun2Body B;
    B.U = FVector::UpVector;
    B.L = FVector::VectorPlaneProject(Ref[KThighL].GetLocation() - Ref[KThighR].GetLocation(), B.U).GetSafeNormal();
    B.F = FVector::VectorPlaneProject((Ref[KBallL].GetLocation() - Ref[KFootL].GetLocation()) + (Ref[KBallR].GetLocation() - Ref[KFootR].GetLocation()), B.U);
    B.F = (B.F - B.L * FVector::DotProduct(B.F, B.L)).GetSafeNormal();
    if (B.L.IsNearlyZero() || B.F.IsNearlyZero()) return;
    B.Origin = FVector::VectorPlaneProject(Ref[KPelvis].GetLocation(), B.U);
    B.HipHalf = .5 * FVector::Dist(Ref[KThighL].GetLocation(), Ref[KThighR].GetLocation());
    B.AnkleH = .5 * (Ref[KFootL].GetLocation().Z + Ref[KFootR].GetLocation().Z);

    const float T = G.MeetT;
    const float Let = (1.f - FMath::SmoothStep(0.f, 1.f, G.MeetRel)) * (1.f - G.MeetOut);
    // Who came slowly keeps one hand at the wall: the other one goes down, it is not simply gone.
    MeetOther = MeetOther > G.MeetOther && PalmPoseKeeps(GFrameCounter) ? FMath::Max(G.MeetOther, MeetOther - Dt / .25f) : G.MeetOther;
    const float Second = FMath::SmoothStep(0.f, 1.f, MeetOther);
    const float WBody = (T < 0.f ? 0.f : FMath::SmoothStep(0.f, 1.f, (T + G.MeetAhead * G.MeetBodyIn) / G.MeetBodyIn)) * Let;
    const float WStand = WBody * FMath::SmoothStep(0.f, 1.f, G.MeetStand);
    const float WArms = FMath::Max(T < 0.f ? 0.f : 1.f, FMath::SmoothStep(0.f, 1.f, G.MeetArms)) * Let;

    const double Keep = G.Hold * G.HoldRock * (1. - WBody);
    const float WLegs = FMath::Max(WStand, FMath::SmoothStep(0.f, 1.f, G.MeetStay)), WHand = FMath::SmoothStep(0.f, 1.f, G.MeetKeep);
    const double LeansIn = (8. + 5. * G.MeetKeepLow) * WHand * (1. - WBody);

    const double Tt = FMath::Max(T, 0.f), End = G.MeetEnd;

    double Low = 0.;
    {
        double Sum = 0.; int32 Count = 0;
        for (int32 Side = 0; Side < 2; ++Side)
            if (G.bMeetPalm[Side]) { Sum += MeshToWorld.InverseTransformPosition(G.MeetPalm[Side]).Z - B.Origin.Z; ++Count; }
        if (Count > 0) Low = FMath::Clamp((112. - Sum / Count) / 25., 0., 1.);
        for (int32 Side = 0; Side < 2; ++Side)
            if (G.bMeetPalm[Side] && G.MeetPalmN[Side].Z > .7) Low = FMath::Max(Low, .7);
    }
    const double PT[4] = { 0., .10, .26, End }, PV[4] = { G.MeetChest + 8. * Low, .3 * G.MeetChest + 20. * Low, -G.MeetRock * (1. - Low) + 14. * Low, G.MeetLeanIn };
    const double DT[4] = { 0., .09, .30, End }, DV[4] = { .4 * G.MeetDip, G.MeetDip, .35 * G.MeetDip, 0. };
    const double ST[4] = { 0., .08, .26, End }, SV[4] = { 4., 6., -G.MeetBack * (1. - Low), 0. };
    const double NT[4] = { 0., .07, .24, End }, NV[4] = { .6 * G.MeetNod, G.MeetNod, -.35 * G.MeetNod, 0. };
    const double Pitch = Run2Keyed(Tt, PT, PV, 4), Dip = Run2Keyed(Tt, DT, DV, 4), Shift = Run2Keyed(Tt, ST, SV, 4), Nod = Run2Keyed(Tt, NT, NV, 4);

    const double AT[3] = { 0., .10, .26 }, AV[3] = { 0., .5, 1. };
    const double Aside = Run2Keyed(Tt, AT, AV, 3), SideRoll = G.WalkerLean * Aside, SideShift = G.WalkerAside * Aside;

    const double KeepRoll = G.Hold * G.WalkerLean * .35 * (1. - WBody), KeepShift = G.Hold * G.WalkerAside * 1.6 * (1. - WStand);
    FTransform Now[Run2Bones], Fin[Run2Bones], FinLocal[Run2Bones];
    Now[KPelvis] = Ref[KPelvis];
    Now[KPelvis].SetRotation(Run2Toward(B.U, B.F, .35 * Pitch) * Ref[KPelvis].GetRotation());
    Now[KPelvis].SetTranslation(Ref[KPelvis].GetLocation() + B.F * Shift - B.U * (2. + Dip) - B.L * SideShift);
    static const double Share[8] = { .55, .75, .90, 1., 1., .55, .35, .15 };
    for (int32 I = KSpine1; I <= KHead; ++I)
    {
        Now[I] = Local[I] * Now[I - 1];
        Now[I].SetRotation(Run2Toward(B.L, B.U, Share[I - KSpine1] * SideRoll) * Run2Toward(B.U, B.F, Share[I - KSpine1] * Pitch + (I == KHead ? 1. : I >= KNeck1 ? .5 : 0.) * Nod) * Ref[I].GetRotation());
    }
    for (int32 I = KPelvis; I <= KHead; ++I)
    {
        const FTransform MineLocal = I == KPelvis ? Now[I].GetRelativeTransform(AboveShown) : Now[I].GetRelativeTransform(Now[I - 1]);
        FinLocal[I].Blend(ShownLocal[I], MineLocal, I == KPelvis ? WStand : WBody);
        Fin[I] = FinLocal[I] * (I == KPelvis ? AboveShown : Fin[I - 1]);
        if (I == KPelvis && G.HoldBack > 0.f && G.Hold > 0.f)
        {
            Fin[I].AddToTranslation(-B.F * (double(G.HoldBack) * G.Hold * (1. - WStand)) - B.L * KeepShift);
            FinLocal[I] = Fin[I].GetRelativeTransform(AboveShown);
        }
        if (I == KPelvis && G.bHipGives && WLegs > 0.f && MeetSerial == G.MeetSerial)
        {
            const double Goes = FMath::SmoothStep(0., 1., (double(MeetStepT + Dt) + .03) / G.MeetStep);
            double Gives = 0.;
            for (int32 Side = 0; Side < 2; ++Side)
            {
                const int32 Thigh = Side == 0 ? KThighL : KThighR;
                FVector Ankle = FMath::Lerp(MeshToWorld.InverseTransformPosition(MeetFromW[Side]), MeshToWorld.InverseTransformPosition(MeetToW[Side]), Goes);
                Ankle.Z = FMath::Max(Ankle.Z, B.AnkleH);
                const FVector Joint = (ShownLocal[Thigh] * Fin[I]).GetLocation();
                const double Long = GRun2MaxReach * (Local[Thigh + 1].GetLocation().Size() + Local[Thigh + 2].GetLocation().Size());
                Gives = FMath::Max(Gives, Joint.Z - Ankle.Z - FMath::Sqrt(FMath::Max(0., Long * Long - FVector::DistSquared2D(Joint, Ankle))));
            }
            Fin[I].AddToTranslation(B.U * (-FMath::Min(Gives, 12.) * WLegs));
            FinLocal[I] = Fin[I].GetRelativeTransform(AboveShown);
        }
        if ((Keep > 0. || LeansIn > 0.) && (I == KSpine1 || I == KNeck1))
        {

            Fin[I].SetRotation((Run2Toward(B.L, B.U, I == KSpine1 ? KeepRoll : -.5 * KeepRoll) * Run2Toward(B.U, B.F, I == KSpine1 ? LeansIn - Keep : .5 * Keep + .3 * LeansIn) * Fin[I].GetRotation()).GetNormalized());
            FinLocal[I] = Fin[I].GetRelativeTransform(Fin[I - 1]);
        }
    }

    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Clav = Side == 0 ? KClavL : KClavR, Upper = Clav + 1, Lower = Clav + 2, Hand = Clav + 3;
        const FVector OutDir = B.L * (Side == 0 ? 1. : -1.);
        FinLocal[Clav] = ShownLocal[Clav];
        Fin[Clav] = FinLocal[Clav] * Fin[KSpine5];
        const bool bFree = G.Armed == 0 || (G.Armed == 1 && Side == 0);
        const float W = !bFree ? 0.f : Side == G.MeetKeepSide ? FMath::Max(WArms, WHand) : FMath::Max(WArms * Second, WHand * G.MeetKeepLow);
        FTransform U0 = ShownLocal[Upper] * Fin[Clav], L0 = ShownLocal[Lower] * U0, H0 = ShownLocal[Hand] * L0;
        if (W > 0.f)
        {
            const FVector Shoulder = U0.GetLocation();
            FVector PalmAt = Shoulder + B.F * 38. - B.U * 6. - OutDir * 3., PalmN = -B.F;
            if (G.bWalker) PalmAt = Shoulder + B.F * 25. - B.U * 9. - OutDir * 9.;
            if (G.bWalker && G.WalkerArm > 0.f)
            {
                const double Wipe = FMath::SmoothStep(0., .30, double(FMath::Max(T, 0.f)));
                PalmAt = Shoulder + B.F * FMath::Lerp(35., 14., Wipe) - B.U * FMath::Lerp(5., 15., Wipe) + OutDir * FMath::Lerp(-6., 25., Wipe);
                PalmN = -(B.F * (1. - Wipe) + OutDir * Wipe).GetSafeNormal();
            }
            if (G.bMeetPalm[Side])
            {
                PalmAt = MeshToWorld.InverseTransformPosition(G.MeetPalm[Side]);
                PalmN = MeshToWorld.InverseTransformVector(G.MeetPalmN[Side]).GetSafeNormal();
                if (PalmN.IsNearlyZero()) PalmN = -B.F;
            }
            FVector Fingers = FVector::VectorPlaneProject(B.U * .85 + B.F * .5 - OutDir * .15, PalmN).GetSafeNormal();
            if (Fingers.IsNearlyZero()) Fingers = B.U;
            FVector Wrist = PalmAt + PalmN * 3. - Fingers * 8.;
            const double Reach = .985 * (Local[Lower].GetLocation().Size() + Local[Hand].GetLocation().Size());
            if (FVector::Dist(Shoulder, Wrist) > Reach) Wrist = Shoulder + (Wrist - Shoulder).GetSafeNormal() * Reach;
            AnimationCore::SolveTwoBoneIK(U0, L0, H0, G.bWalker ? Shoulder + OutDir * 75. - B.U * 30. - B.F * 8. : Shoulder + OutDir * 45. - B.U * 60. - B.F * 15., Wrist, false, 1., 1.);

            const int32 Idx = Finger[Side][0][0], Mid = Finger[Side][1][0], Lit = Finger[Side][3][0];
            if (Idx != INDEX_NONE && Mid != INDEX_NONE && Lit != INDEX_NONE)
            {
                const FVector WristRef = Ref[Hand].GetLocation();
                const FVector AlongRef = (RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Mid)).GetLocation() - WristRef).GetSafeNormal();
                FVector PalmRef = FVector::CrossProduct(RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Idx)).GetLocation() - WristRef,
                    RefPose.GetComponentSpaceTransform(FCompactPoseBoneIndex(Lit)).GetLocation() - WristRef).GetSafeNormal();
                if (PalmRef.Z > 0.) PalmRef = -PalmRef;
                if (!AlongRef.IsNearlyZero() && !PalmRef.IsNearlyZero())
                {
                    const FQuat Want = FRotationMatrix::MakeFromXZ(Fingers, -PalmN).ToQuat(), Have = FRotationMatrix::MakeFromXZ(AlongRef, PalmRef).ToQuat();
                    H0.SetRotation((Want * Have.Inverse() * Ref[Hand].GetRotation()).GetNormalized());
                }
            }
        }
        FinLocal[Upper].Blend(ShownLocal[Upper], U0.GetRelativeTransform(Fin[Clav]), W);
        Fin[Upper] = FinLocal[Upper] * Fin[Clav];
        FinLocal[Lower].Blend(ShownLocal[Lower], L0.GetRelativeTransform(U0), W);
        Fin[Lower] = FinLocal[Lower] * Fin[Upper];
        FinLocal[Hand].Blend(ShownLocal[Hand], H0.GetRelativeTransform(L0), W);
        Fin[Hand] = FinLocal[Hand] * Fin[Lower];

        if (W > 0.f)
            for (int32 F = 0; F < 4; ++F)
                for (int32 J = 0; J < 3; ++J)
                    if (Finger[Side][F][J] != INDEX_NONE)
                    {
                        const FCompactPoseBoneIndex Joint(Finger[Side][F][J]);
                        const FTransform Was = Output.Pose[Joint];
                        Output.Pose[Joint].Blend(Was, Mine.Pose[Joint], .85f * W);
                    }
    }

    if (T >= 0.f && G.MeetStand > 0.f && MeetSerial != G.MeetSerial)
    {
        MeetSerial = G.MeetSerial;
        const int32 Lead = Shown[KFootL].GetLocation().Z <= Shown[KFootR].GetLocation().Z ? 0 : 1;
        FVector To[2];
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const FVector A = Shown[Side == 0 ? KFootL : KFootR].GetLocation();
            MeetFromW[Side] = MeshToWorld.TransformPosition(A);
            To[Side] = B.Origin + B.F * FMath::Clamp(FVector::DotProduct(A - B.Origin, B.F), -6., 24.) + B.L * ((Side == 0 ? 1. : -1.) * 1.05 * B.HipHalf) + B.U * B.AnkleH;
        }
        const int32 Other = 1 - Lead;
        To[Other] = B.Origin + B.F * FMath::Clamp(FVector::DotProduct(To[Lead] - B.Origin, B.F) - G.MeetStagger, -34., 6.) + B.L * ((Other == 0 ? 1. : -1.) * 1.05 * B.HipHalf) + B.U * B.AnkleH;
        for (int32 Side = 0; Side < 2; ++Side) MeetToW[Side] = MeshToWorld.TransformPosition(To[Side]);
    }
    if ((T < 0.f && G.MeetStay <= 0.f) || MeetSerial != G.MeetSerial) MeetStepT = 0.f;
    else MeetStepT += Dt;
    const double StepK = MeetSerial != G.MeetSerial ? 0. : FMath::SmoothStep(0., 1., (double(MeetStepT) + .03) / G.MeetStep);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Thigh = Side == 0 ? KThighL : KThighR, Calf = Thigh + 1, Foot = Thigh + 2, Ball = Thigh + 3;
        const FVector OutDir = B.L * (Side == 0 ? 1. : -1.);
        FTransform T0 = ShownLocal[Thigh] * Fin[KPelvis], C0 = ShownLocal[Calf] * T0, F0 = ShownLocal[Foot] * C0;
        const bool bPlaced = WLegs > 0.f && MeetSerial == G.MeetSerial;
        if (bPlaced)
        {
            FVector Ankle = FMath::Lerp(MeshToWorld.InverseTransformPosition(MeetFromW[Side]), MeshToWorld.InverseTransformPosition(MeetToW[Side]), StepK);
            Ankle.Z = FMath::Max(Ankle.Z, B.AnkleH);
            const FVector Hip = T0.GetLocation();
            const double Reach = GRun2MaxReach * (Local[Calf].GetLocation().Size() + Local[Foot].GetLocation().Size());
            if (FVector::Dist(Hip, Ankle) > Reach) Ankle = Hip + (Ankle - Hip).GetSafeNormal() * Reach;
            AnimationCore::SolveTwoBoneIK(T0, C0, F0, Hip + B.F * 1000. + OutDir * 70., Ankle, false, 1., 1.);
            F0.SetRotation(FQuat::Slerp(Shown[Foot].GetRotation(), Ref[Foot].GetRotation(), StepK));
        }
        const float W = bPlaced ? WLegs : 0.f;
        FinLocal[Thigh].Blend(ShownLocal[Thigh], T0.GetRelativeTransform(Fin[KPelvis]), W);
        Fin[Thigh] = FinLocal[Thigh] * Fin[KPelvis];
        FinLocal[Calf].Blend(ShownLocal[Calf], C0.GetRelativeTransform(T0), W);
        Fin[Calf] = FinLocal[Calf] * Fin[Thigh];
        FinLocal[Foot].Blend(ShownLocal[Foot], F0.GetRelativeTransform(C0), W);
        Fin[Foot] = FinLocal[Foot] * Fin[Calf];
        FinLocal[Ball].Blend(ShownLocal[Ball], Local[Ball], W * float(StepK));
    }

    for (int32 I = 0; I < Run2Bones; ++I) Output.Pose[At(I)] = FinLocal[I];
    MeetMoved[0] = (Fin[KFootL].GetLocation() - Fin[KPelvis].GetLocation()) - (Shown[KFootL].GetLocation() - Shown[KPelvis].GetLocation());
    MeetMoved[1] = (Fin[KFootR].GetLocation() - Fin[KPelvis].GetLocation()) - (Shown[KFootR].GetLocation() - Shown[KPelvis].GetLocation());
}
