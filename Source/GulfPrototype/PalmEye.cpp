#include "PalmEye.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"

#include "Curves/CurveFloat.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "SceneViewExtension.h"

namespace
{
TAutoConsoleVariable<int32> CVarEye(TEXT("palm.Eye"), 1,
    TEXT("1 = the picture adapts as an eye does: dark places open up slowly, bright ones and flashes close it quickly, and what is as bright as the hour usually is stays as it was graded; 0 = the exposure of the level's volume alone, as before."), ECVF_Default);
TAutoConsoleVariable<float> CVarEyeOpen(TEXT("palm.Eye.Open"), 2.2f, TEXT("The most stops a dark place is opened."), ECVF_Default);
TAutoConsoleVariable<float> CVarEyeShut(TEXT("palm.Eye.Shut"), 1.2f, TEXT("The most stops a bright place or a flash is closed, beside what the level's volume does."), ECVF_Default);
TAutoConsoleVariable<float> CVarEyeSlow(TEXT("palm.Eye.Slow"), 1.1f, TEXT("Stops a second at which the picture opens in the dark. It closes three times as fast."), ECVF_Default);
TAutoConsoleVariable<int32> CVarEyeLog(TEXT("palm.Eye.Log"), 1, TEXT("1 = a line for every quarter of a stop the exposure moves, and one every ten seconds; 0 = only when it opens and closes."), ECVF_Default);

constexpr float EyePriority = 20.f;             // the level's is 1, the start of the map 30, a blast 40
constexpr float EvLow = -8.f, EvHigh = 12.f;    // the smoothed exposure is held between them: far outside of every picture, or it would jump there
constexpr float EvUnit = .18f * .78f;           // the luminance of a middle grey at 0 EV, by the renderer's own rule

float EvOf(float Luminance) { return FMath::Log2(FMath::Max(Luminance, 1.e-6f) / EvUnit); }

// 0 up to 0, then a bend as long as Bend, then a straight line.
float Knee(float X, float Bend) { return X <= 0.f ? 0.f : X < Bend ? X * X / (2.f * Bend) : X - .5f * Bend; }

// Starts as steep as Slope and never gets beyond Most.
float Soft(float X, float Slope, float Most) { return Most > .01f ? Most * (1.f - FMath::Exp(-Slope * X / Most)) : 0.f; }
}

// Reads what the renderer measured of the last pictures. It changes nothing.
class FPalmEyeWatch final : public FWorldSceneViewExtension
{
public:
    FPalmEyeWatch(const FAutoRegister& Auto, UWorld* InWorld) : FWorldSceneViewExtension(Auto, InWorld) {}
    virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override
    {
        if (!InView.State || InView.bIsSceneCapture) return;
        Scale = InView.State->GetLastEyeAdaptationExposure();
        Luminance = InView.State->GetLastAverageSceneLuminance();
        Where = InView.ViewLocation;
    }
    float Scale = 0.f, Luminance = 0.f;
    FVector Where = FVector::ZeroVector;
};

bool UPalmEye::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmEye::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmEye, STATGROUP_Tickables);
}

void UPalmEye::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    // The numbers are in EV only when the project says so; the other scale would make nonsense of them.
    const IConsoleVariable* const Wide = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"));
    bBegun = PalmMap::Of(&InWorld).bBeachLook && Wide && Wide->GetInt() != 0;
}

void UPalmEye::Deinitialize()
{
    bBegun = bOpen = false;
    Watch.Reset();
    Lid = nullptr;
    Curves.Reset();
    Super::Deinitialize();
}

void UPalmEye::Blink(const UObject* Context)
{
    const UWorld* const World = Context ? Context->GetWorld() : nullptr;
    if (UPalmEye* const Self = World ? World->GetSubsystem<UPalmEye>() : nullptr) Self->BlinkLeft = .4f;
}

bool UPalmEye::Below(const UWorld& World, float& Min, float& Max, float& Bias) const
{
    bool bFound = false;
    for (IInterface_PostProcessVolume& Each : World.GetPostProcessVolumeIterator())
    {
        const FPostProcessVolumeProperties P = Each.GetProperties();
        if (!P.Settings || !P.bIsEnabled || !P.bIsUnbound || P.BlendWeight < .5f || (Lid && P.Settings == &Lid->Settings)) continue;
        const bool bHolds = P.Settings->bOverride_AutoExposureMinBrightness && P.Settings->bOverride_AutoExposureMaxBrightness;
        if (P.Priority >= EyePriority)
        {
            if (bHolds) return false;
            continue;
        }
        if (bHolds)
        {
            Min = P.Settings->AutoExposureMinBrightness;
            Max = FMath::Max(Min, P.Settings->AutoExposureMaxBrightness);
            bFound = true;
        }
        if (P.Settings->bOverride_AutoExposureBias) Bias = P.Settings->AutoExposureBias;
    }
    return bFound;
}

bool UPalmEye::Open(UWorld& World)
{
    if (!Lid)
    {
        FActorSpawnParameters Spawn;
        Spawn.OverrideLevel = World.PersistentLevel;
        Spawn.ObjectFlags = RF_Transient;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Lid = World.SpawnActor<APostProcessVolume>(Spawn);
        if (!Lid) return false;
        Lid->bUnbound = true;
        Lid->Priority = EyePriority;
        Lid->BlendWeight = 1.f;
        if (World.RemovePostProcessVolume(Lid)) World.AddPostProcessVolume(Lid.Get());      // they are sorted when they are added
        FPostProcessSettings& S = Lid->Settings;
        S.bOverride_AutoExposureMinBrightness = S.bOverride_AutoExposureMaxBrightness = S.bOverride_AutoExposureBiasCurve = true;
        S.bOverride_AutoExposureSpeedUp = S.bOverride_AutoExposureSpeedDown = S.bOverride_HistogramLogMin = S.bOverride_HistogramLogMax = true;
        S.AutoExposureMinBrightness = EvLow;
        S.AutoExposureMaxBrightness = EvHigh;
        S.HistogramLogMin = EvLow - 1.f;            // finer steps than the thirty stops of the default, and lower than the level's: a lawn at night was below them
        S.HistogramLogMax = EvHigh + 2.f;
    }
    while (Curves.Num() < CurveCount) Curves.Add(NewObject<UCurveFloat>(this, NAME_None, RF_Transient));
    if (!Watch) Watch = FSceneViewExtensions::NewExtension<FPalmEyeWatch>(&World);
    Lid->bEnabled = true;
    bOpen = true;
    BlinkLeft = FMath::Max(BlinkLeft, .4f);
    HomeShown = -1.e6f;
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE on level=%.2f..%.2f bias=%.2f open=%.1f shut=%.1f slow=%.1f"), LevelMin, LevelMax, LevelBias,
        CVarEyeOpen.GetValueOnGameThread(), CVarEyeShut.GetValueOnGameThread(), CVarEyeSlow.GetValueOnGameThread());
    return true;
}

void UPalmEye::Close(const TCHAR* Why)
{
    if (!bOpen) return;
    bOpen = false;
    if (Lid) Lid->bEnabled = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE off why=%s jumps=%d bends=%d"), Why, Jumps, Bends);
}

// The curve says by how many stops the picture is moved beside the plain rule that every picture becomes a middle grey. Written here is that rule taken
// back, the level's two stops in its place, and what the eye adds to them.
void UPalmEye::Bend(float Home, float Share)
{
    const float Most = FMath::Clamp(CVarEyeOpen.GetValueOnGameThread(), 0.f, 4.f) * Share, Least = FMath::Clamp(CVarEyeShut.GetValueOnGameThread(), 0.f, 4.f) * Share;
    TArray<FRichCurveKey> Keys;
    Keys.Reserve(96);
    for (float Ev = -10.f; Ev <= 20.f; Ev += .4f)
    {
        // Between the level's two stops its own rule closes the picture already, stop for stop: nothing is added there.
        const float Dark = Knee(Home - .1f - Ev, .4f), From = Home + .8f;
        const float Bright = Knee(FMath::Min(Ev, FMath::Max(LevelMin, From)) - From, .6f) + Knee(Ev - FMath::Max(LevelMax, From), .6f);
        const float Stops = Soft(Dark, .85f, Most) - Soft(Bright, .4f, Least) - FMath::Clamp(Ev, LevelMin, LevelMax);
        Keys.Emplace(Ev, Stops + FMath::Clamp(Ev, EvLow, EvHigh));
    }
    UCurveFloat* const Curve = Curves[CurveNext];
    CurveNext = (CurveNext + 1) % Curves.Num();
    Curve->FloatCurve.SetKeys(Keys);
    Lid->Settings.AutoExposureBiasCurve = Curve;
    ++Bends;
}

void UPalmEye::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    const float Dt = FMath::Clamp(World->IsPaused() ? World->DeltaRealTimeSeconds : DeltaTime, 0.f, .25f);
    const bool bWant = CVarEye.GetValueOnGameThread() != 0;
    if ((LookLeft -= Dt) <= 0.f || !bWant)
    {
        LookLeft = .5f;
        float Min = 0.f, Max = 0.f, Bias = 0.f;
        const TCHAR* const Why = !bWant ? TEXT("palm.Eye 0") : !FPalmBeachLook::Follows(World) ? TEXT("another look is on") : !Below(*World, Min, Max, Bias) ? TEXT("another volume holds the exposure") : nullptr;
        if (Why) { Close(Why); return; }
        if (Min != LevelMin || Max != LevelMax) HomeShown = -1.e6f;
        LevelMin = Min;
        LevelMax = Max;
        LevelBias = Bias;
        if (!bOpen && !Open(*World)) return;
    }
    if (!bOpen || !Lid) return;

    const float Home = FPalmBeachLook::EyeHome(World), Share = 1.f - FPalmBeachLook::InLobby(World);      // the lobby has a grade of its own
    const float Knobs = CVarEyeOpen.GetValueOnGameThread() + 16.f * CVarEyeShut.GetValueOnGameThread();
    BendLeft -= Dt;
    if (BendLeft <= 0.f && (FMath::Abs(Home - HomeShown) > .04f || FMath::Abs(Share - ShareShown) > .04f || (Share != ShareShown && (Share == 0.f || Share == 1.f)) || Knobs != KnobsShown))
    {
        Bend(Home, Share);
        HomeShown = Home;
        ShareShown = Share;
        KnobsShown = Knobs;
        BendLeft = .1f;         // four of them take turns, so none is written while the renderer may still read it
    }

    BlinkLeft = FMath::Max(0.f, BlinkLeft - Dt);
    const float Slow = FMath::Clamp(CVarEyeSlow.GetValueOnGameThread(), .05f, 20.f);
    Lid->Settings.AutoExposureSpeedDown = BlinkLeft > 0.f ? 60.f : Slow;
    Lid->Settings.AutoExposureSpeedUp = BlinkLeft > 0.f ? 60.f : 3.f * Slow;
    Say(*World, Dt);
}

void UPalmEye::Say(UWorld& World, float DeltaTime)
{
    if (!Watch || Watch->Scale <= 0.f || Watch->Luminance <= 0.f) return;
    const float Ev = EvOf(Watch->Luminance), Gain = FMath::Log2(Watch->Scale * .78f), Step = FMath::Abs(Gain - GainWas);
    // After a cut the right exposure is there at once, as it should be. The renderer's numbers come some frames late.
    if (BlinkLeft > 0.f || FVector::DistSquared(Watch->Where, EyeWas) > FMath::Square(400.)) Hush = 12;
    EyeWas = Watch->Where;
    GainWas = Gain;
    const double Now = PalmCity::Clock(&World);
    if (Hush > 0) { --Hush; SaidGain = Gain; MostStep = 0.f; return; }
    MostStep = FMath::Max(MostStep, Step);
    if (Step > .3f)
    {
        ++Jumps;
        UE_LOG(LogTemp, Display, TEXT("PALM_EYE jump by=%.2f ev=%.2f gain=%.2f ms=%.0f"), Step, Ev, Gain, DeltaTime * 1000.f);
    }
    if (CVarEyeLog.GetValueOnGameThread() == 0) return;
    const bool bMoved = FMath::Abs(Gain - SaidGain) > .25f;
    if (Now - SaidAt < (bMoved ? .25 : 10.)) return;
    const FPalmCityState& City = PalmCity::Now(&World);
    // Mid: how far the average of the picture is from a middle grey after all of it, in stops. That is the line to watch over a day.
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE t=%.1f hour=%.2f ev=%.2f gain=%.2f mid=%.2f home=%.2f bias=%.2f most_step=%.3f cloud=%.2f lobby=%.2f why=%s"),
        Now, City.Hour, Ev, Gain, Ev + Gain, HomeShown, LevelBias, MostStep, City.Cloud, 1.f - ShareShown, bMoved ? TEXT("moved") : TEXT("clock"));
    SaidAt = Now;
    SaidGain = Gain;
    MostStep = 0.f;
}

FString UPalmEye::Status(const UWorld* World)
{
    const UPalmEye* const Self = World ? World->GetSubsystem<UPalmEye>() : nullptr;
    if (!Self || !Self->bBegun) return TEXT("this map has no eye");
    const float Lum = Self->Watch ? Self->Watch->Luminance : 0.f, Scale = Self->Watch ? Self->Watch->Scale : 0.f;
    return FString::Printf(TEXT("open=%d ev=%.2f gain=%.2f home=%.2f share=%.2f level=%.2f..%.2f bias=%.2f bends=%d jumps=%d"), Self->bOpen ? 1 : 0, EvOf(Lum), Scale > 0.f ? FMath::Log2(Scale * .78f) : 0.f,
        Self->HomeShown, Self->ShareShown, Self->LevelMin, Self->LevelMax, Self->LevelBias, Self->Bends, Self->Jumps);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmEyeStatus(TEXT("palm.Eye.Status"), TEXT("palm.Eye.Status: one line of its state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_EYE status %s"), *UPalmEye::Status(World));
    }));
