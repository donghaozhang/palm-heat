#include "PalmRun2Seam.h"
#include "PalmRun2C.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNodeBase.h"
#include "Animation/AnimSequenceBase.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/MemStack.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace PalmRun2SeamDetail
{
int32 GSeam = 0;
FAutoConsoleVariableRef CVarSeam(TEXT("palm.Run2Seam"), GSeam,
    TEXT("Our own run's hand-overs, a sum of bits (nothing acts while palm.Run2C is 0). 0: the composition without this part. ")
    TEXT("1: the posture (trunk, chest's turn, neck, head) passes over a hand-over into our loop or out of it into another loop instead of jumping with the blend. ")
    TEXT("4: our loop is entered by its own feet after a clip that is not one of ours. 2: our jog <> our sprint by the incoming loop's own feet too. ")
    TEXT("Start value: Config/DefaultPalmRun2Seam.ini, start switch -PalmRun2Seam=."));
int32 GGaits = 3;
FAutoConsoleVariableRef CVarGaits(TEXT("palm.Run2C.Gaits"), GGaits,
    TEXT("Which of our own loops palm.Run2C draws: 1 = the jog only, 2 = the sprint only, 3 = both. ")
    TEXT("Start value: Run2CGaits of Config/DefaultPalmRun2Seam.ini, start switch -PalmRun2CGaits=."));
float GEaseIn = .8f, GEaseOut = .45f, GEaseStop = 0.f, GPlanted = 4.f;

FDelayedAutoRegisterHelper GSeamStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmRun2Seam.ini"));
    int32 Value = 0, Gaits = 3, Read = 0;
    const TCHAR* From = TEXT("default");
    const TCHAR* GaitsFrom = TEXT("default");
    if (Ini.GetInt(TEXT("PalmRun2Seam"), TEXT("Run2Seam"), Read)) { Value = Read; From = TEXT("config"); }
    if (Ini.GetInt(TEXT("PalmRun2Seam"), TEXT("Run2CGaits"), Read)) { Gaits = Read; GaitsFrom = TEXT("config"); }
    float Seconds = 0.f;
    if (Ini.GetFloat(TEXT("PalmRun2Seam"), TEXT("EaseIn"), Seconds)) GEaseIn = FMath::Clamp(Seconds, 0.f, 3.f);
    if (Ini.GetFloat(TEXT("PalmRun2Seam"), TEXT("EaseOut"), Seconds)) GEaseOut = FMath::Clamp(Seconds, 0.f, 3.f);
    if (Ini.GetFloat(TEXT("PalmRun2Seam"), TEXT("EaseStop"), Seconds)) GEaseStop = FMath::Clamp(Seconds, 0.f, 3.f);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2SeamEaseStop="), Seconds)) GEaseStop = FMath::Clamp(Seconds, 0.f, 3.f);
    if (Ini.GetFloat(TEXT("PalmRun2Seam"), TEXT("Planted"), Seconds)) GPlanted = FMath::Clamp(Seconds, 1.f, 50.f);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2SeamPlanted="), Seconds)) GPlanted = FMath::Clamp(Seconds, 1.f, 50.f);
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2Seam="), Read);
    if (bLine) { Value = Read; From = TEXT("command-line"); }
    const bool bGaitsLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmRun2CGaits="), Read);
    if (bGaitsLine) { Gaits = Read; GaitsFrom = TEXT("command-line"); }
    CVarSeam->Set(FMath::Clamp(Value, 0, 7), bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    CVarGaits->Set(FMath::Clamp(Gaits, 0, 3), bGaitsLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUN2SEAM start value=%d from=%s gaits=%d gaits_from=%s easein=%.2f easeout=%.2f easestop=%.2f planted=%.1f"),
        GSeam, From, GGaits, GaitsFrom, GEaseIn, GEaseOut, GEaseStop, GPlanted);
});

int32 Which(const UAnimSequenceBase* Sequence)
{
    static const FName JogLoop(TEXT("GS_Jog_F_Loop")), RunLoop(TEXT("GS_Run_F_Loop"));
    if (!Sequence) return INDEX_NONE;
    const FName Name = Sequence->GetFName();
    return Name == JogLoop ? 0 : Name == RunLoop ? 1 : INDEX_NONE;
}

thread_local const UAnimSequenceBase* GDrawn = nullptr;

int32 Find(const FBoneContainer& Bones, const FName& Name)
{
    const int32 Mesh = Bones.GetPoseBoneIndexForBoneName(Name);
    if (Mesh == INDEX_NONE) return INDEX_NONE;
    const FCompactPoseBoneIndex Found = Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh));
    return Found.IsValid() ? Found.GetInt() : INDEX_NONE;
}

FVector ComponentAt(const FCompactPose& Pose, int32 Bone)
{
    const FBoneContainer& Bones = Pose.GetBoneContainer();
    FTransform At = Pose[FCompactPoseBoneIndex(Bone)];
    for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone)); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up)) At = At * Pose[Up];
    return At.GetLocation();
}

int32 GSaid = 0;
}

using namespace PalmRun2SeamDetail;

bool FPalmRun2Seam::GaitOn(const UAnimSequenceBase* Sequence)
{
    const int32 Gait = Which(Sequence);
    if (Gait == INDEX_NONE) return true;
    const bool bOn = (GGaits & (1 << Gait)) != 0;
    GDrawn = bOn ? Sequence : nullptr;
    return bOn;
}

float FPalmRun2Seam::EntryPhase(FAnimInstanceProxy* Proxy, const UAnimSequenceBase* Before, float BeforeTime, const UAnimSequenceBase& Next,
    const FVector (&Ankles)[2], const FVector (&Velocity)[2], float Rate, float Phase, bool bSearched)
{
    const int32 Bits = GSeam;
    if (!(Bits & (2 | 4)) || !bSearched || !Proxy || Which(&Next) == INDEX_NONE) return Phase;
    const float Length = Next.GetPlayLength();
    if (Length <= KINDA_SMALL_NUMBER) return Phase;

    FMemMark Mark(FMemStack::Get());
    FPoseContext Scratch(Proxy);
    if (!FPalmRun2C::Pose(Scratch, &Next, 0.f, true))
    {
        GDrawn = nullptr;
        return Phase;
    }
    const bool bFromOurs = Which(Before) != INDEX_NONE && FPalmRun2C::Pose(Scratch, Before, BeforeTime, true);
    const FBoneContainer& Bones = Scratch.Pose.GetBoneContainer();
    static const FName PelvisName(TEXT("pelvis")), FootNames[2] = {TEXT("foot_l"), TEXT("foot_r")};
    const int32 Pelvis = Find(Bones, PelvisName), Foot[2] = {Find(Bones, FootNames[0]), Find(Bones, FootNames[1])};
    if (!(Bits & (bFromOurs ? 2 : 4)) || Pelvis == INDEX_NONE || Foot[0] == INDEX_NONE || Foot[1] == INDEX_NONE)
    {
        GDrawn = nullptr;
        return Phase;
    }
    const int32 Count = FMath::Clamp(FMath::RoundToInt32(Length / .0235f), 32, 160);
    TArray<FVector, TInlineAllocator<160>> Rel[2];
    Rel[0].SetNumUninitialized(Count);
    Rel[1].SetNumUninitialized(Count);
    for (int32 I = 0; I < Count; ++I)
    {
        FPalmRun2C::Pose(Scratch, &Next, Length * I / Count, true);
        const FVector Hip = ComponentAt(Scratch.Pose, Pelvis);
        Rel[0][I] = ComponentAt(Scratch.Pose, Foot[0]) - Hip;
        Rel[1][I] = ComponentAt(Scratch.Pose, Foot[1]) - Hip;
    }
    GDrawn = nullptr;

    const double PerSecond = .5 * Count * Rate / Length;
    const double Weight[2] = {Ankles[0].Z < Ankles[1].Z - 3. ? GPlanted : 1., Ankles[1].Z < Ankles[0].Z - 3. ? GPlanted : 1.};
    TArray<double, TInlineAllocator<160>> Costs;
    Costs.SetNumUninitialized(Count);
    double Least = TNumericLimits<double>::Max();
    for (int32 I = 0; I < Count; ++I)
    {
        double Cost = 0.;
        for (int32 S = 0; S < 2; ++S)
        {
            const FVector Difference = Rel[S][I] - Ankles[S];
            const FVector Speed = (Rel[S][(I + 1) % Count] - Rel[S][(I + Count - 1) % Count]) * PerSecond;
            const FVector SpeedError = (Speed - Velocity[S]).GetClampedToMaxSize(650.);

            Cost += Weight[S] * (Difference.SizeSquared() + .6 * Difference.Z * Difference.Z + .0009 * SpeedError.SizeSquared());
        }
        Costs[I] = Cost;
        Least = FMath::Min(Least, Cost);
    }

    double Best = Phase, Nearest = 2.;
    for (int32 I = 0; I < Count; ++I)
    {
        if (Costs[I] > Least * 1.03 + 1.) continue;
        const double At = double(I) / Count;
        double Away = FMath::Abs(At - double(Phase));
        Away = FMath::Min(Away, 1. - Away);
        if (Away < Nearest) { Nearest = Away; Best = At; }
    }
    if (GSaid < 12)
    {
        ++GSaid;
        UE_LOG(LogTemp, Display, TEXT("PALM_RUN2SEAM entry rule=%s from=%s to=%s clip_phase=%.4f driver=%.4f cost=%.1f rows=%d rate=%.3f"),
            bFromOurs ? TEXT("own-feet-ours") : TEXT("own-feet"), Before ? *Before->GetName() : TEXT("none"), *Next.GetName(), Best, Phase, Least, Count, Rate);
    }
    return float(Best);
}

void FPalmRun2SeamEase::Evaluate(FPoseContext& Output, const UAnimSequenceBase* Sequence, float DeltaSeconds, bool bLead)
{
    const bool bOurs = Sequence && GDrawn == Sequence;
    GDrawn = nullptr;
    if (!(GSeam & 1) || !Sequence)
    {
        bHave = bActive = false;
        return;
    }
    FCompactPose& Pose = Output.Pose;
    const FBoneContainer& Bones = Pose.GetBoneContainer();
    const uint16 Now = Bones.GetSerialNumber();
    if (!bResolved || Now != Serial)
    {
        const bool bSame = bResolved && Asset == Bones.GetAsset() && PalmPoseKeeps(SeenAt);
        Asset = Bones.GetAsset();
        static const FName Names[Tracked] = {TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_02"), TEXT("spine_03"), TEXT("spine_04"), TEXT("spine_05"),
            TEXT("neck_01"), TEXT("neck_02"), TEXT("head")};
        bUsable = true;
        for (int32 I = 0; I < Tracked; ++I)
        {
            Bone[I] = Find(Bones, Names[I]);
            if (Bone[I] == INDEX_NONE) bUsable = false;
        }
        if (bUsable)
        {
            const FCompactPoseBoneIndex Above = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone[1]));
            bUsable = Above.IsValid() && Above.GetInt() == Bone[0];
        }
        Serial = Now;
        bResolved = true;
        if (!bSame || !bUsable) bHave = bActive = false;
    }
    SeenAt = GFrameCounter;
    if (!bUsable) return;

    FQuat In[Tracked];
    for (int32 I = 0; I < Tracked; ++I) In[I] = Pose[FCompactPoseBoneIndex(Bone[I])].GetRotation();
    FQuat Hips = In[0];
    for (FCompactPoseBoneIndex Up = Bones.GetParentBoneIndex(FCompactPoseBoneIndex(Bone[0])); Up.IsValid(); Up = Bones.GetParentBoneIndex(Up))
        Hips = Pose[Up].GetRotation() * Hips;
    const FQuat InTrunk = Hips * In[1];

    const bool bSet = Sequence == LastSequence ? bLastSet : Sequence->GetName().StartsWith(TEXT("GS_"));
    if (!bHave || DeltaSeconds > .25f) bActive = false;
    else if (Sequence != LastSequence && (bOurs || bLastOurs) && !(bSet && bLastSet)) bActive = false;
    else if (Sequence != LastSequence && (bOurs || bLastOurs))
    {

        Offset[1] = (LastTrunk * InTrunk.Inverse()).GetNormalized();
        for (int32 I = 2; I < Tracked; ++I) Offset[I] = (Last[I] * In[I].Inverse()).GetNormalized();
        Age = 0.f;

        Duration = bOurs ? GEaseIn : bLead ? GEaseStop : GEaseOut;
        bActive = Duration > .01f;
    }
    else if (bActive) Age += DeltaSeconds;
    FQuat Trunk = InTrunk;
    if (bActive)
    {
        const float At = Age / Duration;
        if (At >= 1.f) bActive = false;
        else
        {

            const float Left = (1.f - At) * (1.f - At) * (1.f + At);
            Trunk = (FQuat::Slerp(FQuat::Identity, Offset[1], Left) * InTrunk).GetNormalized();
            Pose[FCompactPoseBoneIndex(Bone[1])].SetRotation((Hips.Inverse() * Trunk).GetNormalized());
            for (int32 I = 2; I < Tracked; ++I)
                Pose[FCompactPoseBoneIndex(Bone[I])].SetRotation((FQuat::Slerp(FQuat::Identity, Offset[I], Left) * In[I]).GetNormalized());
        }
    }
    for (int32 I = 0; I < Tracked; ++I) Last[I] = Pose[FCompactPoseBoneIndex(Bone[I])].GetRotation();
    LastTrunk = Trunk;
    LastSequence = Sequence;
    bLastOurs = bOurs;
    bLastSet = bSet;
    bHave = true;
}
