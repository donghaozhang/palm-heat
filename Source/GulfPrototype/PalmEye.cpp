#include "PalmEye.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"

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
TAutoConsoleVariable<float> CVarEyeHome(TEXT("palm.Eye.Home"), 0.f,
    TEXT("Added to EyeHome of every hour, in stops: to try how it looks when the eye takes brighter (+) or darker (-) pictures for the usual ones."), ECVF_Default);
TAutoConsoleVariable<float> CVarEyeSlow(TEXT("palm.Eye.Slow"), 1.1f, TEXT("Stops a second at which the picture opens in the dark. It closes four times as fast."), ECVF_Default);
TAutoConsoleVariable<int32> CVarEyeSmooth(TEXT("palm.Eye.Smooth"), 1,
    TEXT("1 = the picture leaves softly and arrives softly, is there in under two seconds, and is back at once after a blast or a headlight; 0 = as before: it set off with a jerk, took three seconds, and a flash left it dark for as long."), ECVF_Default);
TAutoConsoleVariable<int32> CVarEyeLog(TEXT("palm.Eye.Log"), 1, TEXT("1 = a line for every quarter of a stop the exposure moves, and one every ten seconds; 0 = only when it begins and ends."), ECVF_Default);

constexpr float EyePriority = 20.f;             // the level's is 1, the start of the map 30, a blast 40

// The luminance that comes out white at 0 EV, by the renderer's own rule: 1 with the lens the engine has.
float WhiteAtZero()
{
    static const IConsoleVariable* const Lens = IConsoleManager::Get().FindConsoleVariable(TEXT("r.EyeAdaptation.LensAttenuation"));
    return .78f / FMath::Max(Lens ? Lens->GetFloat() : .78f, .01f);
}

// The EV at which a picture with this average gets a middle grey, and the stops the renderer gives a picture with this scale.
float EvOf(float Luminance) { return FMath::Log2(FMath::Max(Luminance, 1.e-6f) / (.18f * WhiteAtZero())); }
float GainOf(float Scale) { return FMath::Log2(FMath::Max(Scale, 1.e-6f) * WhiteAtZero()); }

// 0 up to 0, then a bend as long as Bend, then a straight line.
float EyeKnee(float X, float Bend) { return X <= 0.f ? 0.f : X < Bend ? X * X / (2.f * Bend) : X - .5f * Bend; }

// Starts as steep as Slope and never gets beyond Most.
float EyeSoft(float X, float Slope, float Most) { return Most > .01f ? Most * (1.f - FMath::Exp(-Slope * X / Most)) : 0.f; }
}

// Reads what the renderer measured of the last pictures, two or three frames ago. It changes nothing.
class FPalmEyeWatch final : public FWorldSceneViewExtension
{
public:
    FPalmEyeWatch(const FAutoRegister& Auto, UWorld* InWorld) : FWorldSceneViewExtension(Auto, InWorld) {}
    virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override
    {
        if (!InView.State || InView.bIsSceneCapture || InView.PlayerIndex > 0) return;          // with palm.Twin 1 there is a second picture beside his; the light is set by what he sees
        // 0 = nothing has come back from the renderer, as after a view was made anew. That is not a black picture: the last number stands.
        if (const float Read = InView.State->GetLastEyeAdaptationExposure(); Read > 0.f) Scale = Read;
        if (const float Read = InView.State->GetLastAverageSceneLuminance(); Read > 0.f) Luminance = Read;
        Where = InView.ViewLocation;
        Ahead = InView.ViewRotation.Vector();
    }
    float Scale = 0.f, Luminance = 0.f;
    FVector Where = FVector::ZeroVector, Ahead = FVector::ForwardVector;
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
    // The numbers of a volume are EV only when the project says so; on the other scale they would be nonsense.
    const IConsoleVariable* const Wide = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"));
    bBegun = PalmMap::Of(&InWorld).bBeachLook && Wide && Wide->GetInt() != 0;
}

void UPalmEye::Deinitialize()
{
    bBegun = bOpen = false;
    Watch.Reset();
    Lid = nullptr;
    Super::Deinitialize();
}

void UPalmEye::Blink(const UObject* Context)
{
    const UWorld* const World = Context ? Context->GetWorld() : nullptr;
    if (UPalmEye* const Self = World ? World->GetSubsystem<UPalmEye>() : nullptr) Self->BlinkLeft = .5f;
}

bool UPalmEye::Below(const UWorld& World)
{
    bool bFound = false;
    for (const IInterface_PostProcessVolume& Each : World.GetPostProcessVolumeIterator())
    {
        const FPostProcessVolumeProperties P = Each.GetProperties();
        if (!P.Settings || !P.bIsEnabled || !P.bIsUnbound || P.BlendWeight < .5f || (Lid && P.Settings == &Lid->Settings)) continue;
        const bool bHolds = P.Settings->bOverride_AutoExposureMinBrightness && P.Settings->bOverride_AutoExposureMaxBrightness;
        if (P.Priority >= EyePriority)
        {
            if (bHolds) return false;
            continue;
        }
        if (P.Settings->bOverride_AutoExposureBias) LevelBias = P.Settings->AutoExposureBias;
        if (!bHolds) continue;
        LevelMin = P.Settings->AutoExposureMinBrightness;
        LevelMax = FMath::Max(LevelMin, P.Settings->AutoExposureMaxBrightness);
        bFound = true;
    }
    return bFound;
}

bool UPalmEye::Open(UWorld& World)
{
    if (!IsValid(Lid))
    {
        FActorSpawnParameters Spawn;
        Spawn.OverrideLevel = World.PersistentLevel;
        Spawn.ObjectFlags = RF_Transient;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Lid = World.SpawnActor<APostProcessVolume>(Spawn);
        if (!Lid) return false;
        Lid->bEnabled = false;
        Lid->bUnbound = true;
        Lid->Priority = EyePriority;
        Lid->BlendWeight = 1.f;
        if (World.RemovePostProcessVolume(Lid)) World.AddPostProcessVolume(Lid.Get());      // they are sorted when they are added
        FPostProcessSettings& S = Lid->Settings;
        S.bOverride_AutoExposureMinBrightness = S.bOverride_AutoExposureMaxBrightness = true;
    }
    if (!Watch) Watch = FSceneViewExtensions::NewExtension<FPalmEyeWatch>(&World);
    if (Watch->Scale <= 0.f || Watch->Luminance <= 0.f) return false;       // nothing measured yet
    bOpen = true;
    Now = -FMath::Clamp(EvOf(Watch->Luminance), LevelMin, LevelMax);        // from where the level's volume has it
    SaidNow = Rest = Now;
    Rate = Pressed = PressedFor = 0.f;
    BlinkLeft = FMath::Max(BlinkLeft, .5f);
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE on level=%.2f..%.2f bias=%.2f ev=%.2f open=%.1f shut=%.1f slow=%.1f"), LevelMin, LevelMax, LevelBias, EvOf(Watch->Luminance),
        CVarEyeOpen.GetValueOnGameThread(), CVarEyeShut.GetValueOnGameThread(), CVarEyeSlow.GetValueOnGameThread());
    return true;
}

void UPalmEye::Close(const TCHAR* Why)
{
    if (!bOpen) return;
    bOpen = false;
    if (IsValid(Lid)) Lid->bEnabled = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE off why=%s jumps=%d cuts=%d"), Why, Jumps, Cuts);
}

float UPalmEye::Goal(float Ev, float Home, float Share) const
{
    const float MostOpen = FMath::Clamp(CVarEyeOpen.GetValueOnGameThread(), 0.f, 4.f) * Share, MostShut = FMath::Clamp(CVarEyeShut.GetValueOnGameThread(), 0.f, 4.f) * Share;
    const float Dark = EyeKnee(Home - .1f - Ev, .4f), From = Home + 1.f;
    // Between the level's two stops its own rule closes the picture already, stop for stop: nothing is added there.
    const float Bright = EyeKnee(FMath::Min(Ev, FMath::Max(LevelMin, From)) - From, .6f) + EyeKnee(Ev - FMath::Max(LevelMax, From), .6f);
    return EyeSoft(Dark, .85f, MostOpen) - EyeSoft(Bright, .4f, MostShut) - FMath::Clamp(Ev, LevelMin, LevelMax);
}

void UPalmEye::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    const float Dt = FMath::Clamp(World->IsPaused() ? World->DeltaRealTimeSeconds : DeltaTime, 0.f, .25f);
    const bool bWant = CVarEye.GetValueOnGameThread() != 0;
    if ((LookLeft -= Dt) <= 0.f || !bWant || !bOpen)
    {
        LookLeft = .5f;
        const TCHAR* const Why = !bWant ? TEXT("palm.Eye 0") : !FPalmBeachLook::Follows(World) ? TEXT("another look is on") : !Below(*World) ? TEXT("another volume holds the exposure") : nullptr;
        if (Why) { Close(Why); return; }
        if (!bOpen && !Open(*World)) return;
    }
    if (!IsValid(Lid) || !Watch)
    {
        bOpen = false;
        return;
    }

    // A camera that is somewhere else at once is a cut. The new picture is measured two or three frames late, so it is not a leap but a very short way.
    if (FVector::DistSquared(Watch->Where, WhereWas) > FMath::Square(600.) || FVector::DotProduct(Watch->Ahead, AheadWas) < .7)
    {
        CutLeft = .45f;
        ++Cuts;
    }
    WhereWas = Watch->Where;
    AheadWas = Watch->Ahead;
    CutLeft = FMath::Max(0.f, CutLeft - Dt);
    BlinkLeft = FMath::Max(0.f, BlinkLeft - Dt);

    const float Ev = EvOf(Watch->Luminance), Home = FPalmBeachLook::EyeHome(World) + CVarEyeHome.GetValueOnGameThread();
    const float Share = 1.f - FPalmBeachLook::InLobby(World);           // the lobby has a grade of its own
    const float Slow = FMath::Clamp(CVarEyeSlow.GetValueOnGameThread(), .05f, 20.f), Way = Goal(Ev, Home, Share) - Now;
    // As the renderer does it: so many stops a second while it is far, slower and slower over the last one and a half.
    const float Speed = BlinkLeft > 0.f ? 60.f : CutLeft > 0.f ? 14.f : Way > 0.f ? Slow : 4.f * Slow;
    float Stops = FMath::Min(FMath::Abs(Way) * (1.f - FMath::Exp(-Dt * Speed / 1.5f)), Speed * Dt);
    if (CVarEyeSmooth.GetValueOnGameThread() != 0 && BlinkLeft <= 0.f && CutLeft <= 0.f) Stops = Glide(Way, Slow, Dt);
    else
    {
        Now += FMath::Sign(Way) * Stops;
        Rate = 0.f;
        Rest = Now;
        Pressed = PressedFor = 0.f;
    }
    Asked[AskedAt] = Stops;
    AskedAt = (AskedAt + 1) % int32(UE_ARRAY_COUNT(Asked));
    // The renderer holds its exposure between the two in the same picture, whatever its own speeds are, and goes on measuring.
    Lid->Settings.AutoExposureMinBrightness = -Now;
    Lid->Settings.AutoExposureMaxBrightness = -Now + .002f;         // with none between them it takes the two for a camera set by hand
    Lid->bEnabled = true;
    Say(*World, Dt, Ev, Home, Share);
}

// A spring that never swings: it is solved and not stepped, so a long frame takes it as far as three short ones do.
float UPalmEye::Glide(float Way, float Slow, float DeltaTime)
{
    // Rest is what the eye was used to for the last seconds. Below it, it has only been dazzled, and finds its way back much faster than into the dark.
    const float Below = Rest - Now, Back = FMath::Clamp((Below - .06f) / .5f, 0.f, 1.f);
    const float Pull = Way > 0.f ? FMath::Lerp(2.2f * Slow, 6.f, Back) : 5.f * Slow;
    const float Was = Now, Goal = Now + Way, Fall = FMath::Exp(-Pull * DeltaTime), Turn = (Rate - Pull * Way) * DeltaTime;
    Now = Goal + (Turn - Way) * Fall;
    Rate = (Rate - Pull * Turn) * Fall;
    if ((Goal - Was) * (Goal - Now) < 0.f)          // the goal came nearer while it was on its way: it stops there and does not come back
    {
        Now = Goal;
        Rate = 0.f;
    }
    Rest += (Now - Rest) * (1.f - FMath::Exp(-DeltaTime / 2.5f));
    if (Below > .35f)
    {
        Pressed = FMath::Max(Pressed, Below);
        PressedFor += DeltaTime;
    }
    else if (Pressed > 0.f)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_EYE flash by=%.2f for_s=%.2f"), Pressed, PressedFor);
        Pressed = PressedFor = 0.f;
    }
    return FMath::Abs(Now - Was);
}

void UPalmEye::Say(UWorld& World, float DeltaTime, float Ev, float Home, float Share)
{
    const float Gain = GainOf(Watch->Scale), Step = FMath::Abs(Gain - GainWas);
    GainWas = Gain;
    const double Time = PalmCity::Clock(&World);
    if (BlinkLeft > 0.f || CutLeft > 0.f) Hush = 8;
    if (Hush > 0) { --Hush; MostStep = 0.f; }
    else
    {
        MostStep = FMath::Max(MostStep, Step);
        // More than the eye asked for lately: in a long frame it closes a long way by itself.
        if (Step > .25f + FMath::Max(FMath::Max(Asked[0], Asked[1]), FMath::Max(Asked[2], Asked[3])))
        {
            ++Jumps;
            UE_LOG(LogTemp, Display, TEXT("PALM_EYE jump by=%.2f ev=%.2f gain=%.2f ms=%.0f"), Step, Ev, Gain, DeltaTime * 1000.f);
        }
    }
    if (CVarEyeLog.GetValueOnGameThread() == 0) return;
    const bool bMoved = FMath::Abs(Now - SaidNow) > .25f;
    if (FMath::Abs(Time - SaidAt) < (bMoved ? .25 : 10.)) return;
    const FPalmCityState& City = PalmCity::Now(&World);
    // Mid: how far the average of the picture is from a middle grey after all of it, in stops. That is the line to watch over a day.
    UE_LOG(LogTemp, Display, TEXT("PALM_EYE t=%.1f hour=%.2f ev=%.2f gain=%.2f mid=%.2f home=%.2f eye=%+.2f most_step=%.3f cloud=%.2f lobby=%.2f why=%s"),
        Time, City.Hour, Ev, Gain, Ev + Gain, Home, Now + FMath::Clamp(Ev, LevelMin, LevelMax), MostStep, City.Cloud, 1.f - Share, bMoved ? TEXT("moved") : TEXT("clock"));
    SaidAt = Time;
    SaidNow = Now;
    MostStep = 0.f;
}

FString UPalmEye::Status(const UWorld* World)
{
    const UPalmEye* const Self = World ? World->GetSubsystem<UPalmEye>() : nullptr;
    if (!Self || !Self->bBegun) return TEXT("this map has no eye");
    const float Lum = Self->Watch ? Self->Watch->Luminance : 0.f, Scale = Self->Watch ? Self->Watch->Scale : 0.f;
    return FString::Printf(TEXT("open=%d ev=%.2f gain=%.2f home=%.2f stops=%.2f level=%.2f..%.2f bias=%.2f cuts=%d jumps=%d"), Self->bOpen ? 1 : 0, EvOf(Lum), Scale > 0.f ? GainOf(Scale) : 0.f,
        FPalmBeachLook::EyeHome(World) + CVarEyeHome.GetValueOnGameThread(), Self->Now, Self->LevelMin, Self->LevelMax, Self->LevelBias, Self->Cuts, Self->Jumps);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmEyeStatus(TEXT("palm.Eye.Status"), TEXT("palm.Eye.Status: one line of its state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_EYE status %s"), *UPalmEye::Status(World));
    }));
