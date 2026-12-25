#include "PalmQuality.h"

#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmFps.h"
#include "PalmMap.h"

#include "Components/SkeletalMeshComponent.h"
#include "DeviceProfiles/DeviceProfileManager.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "LegacyScreenPercentageDriver.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "RHIGlobals.h"
#include "RenderingThread.h"
#include "SceneView.h"
#include "SkeletalRenderPublic.h"

namespace
{
TAutoConsoleVariable<int32> CVarQuality(TEXT("palm.Quality"), -1, TEXT("The quality of the picture: -1 = as chosen in the settings, 0 = only what the project's files say, as before, 1 = saver, 2 = balanced, 3 = sharp."));
TAutoConsoleVariable<int32> CVarQualityAuto(TEXT("palm.Quality.Auto"), 1, TEXT("1 = the share of the picture that is drawn follows the frame times, 0 = it stays at r.ScreenPercentage."));
TAutoConsoleVariable<int32> CVarQualityRelief(TEXT("palm.Quality.Relief"), 0, TEXT("How many steps of finer things the balanced picture may give up while the frames are late although as few pixels as it allows are drawn already, 0 to 3. 0 = none, only the pixels. 1 = everybody but the hero a form coarser, measured: .9 ms, but not yet looked at from near by. The other steps did not measure as a gain."));
TAutoConsoleVariable<int32> CVarQualityJudge(TEXT("palm.Quality.Judge"), 1, TEXT("When fewer pixels are drawn. 0: the frames are late and the engine's own time of the graphics chip is long (as before). 1: also where none of the processor's threads can be the reason, because the engine now and then leaves a part of the chip's time out; and the frames are held closer to the limit."));
TAutoConsoleVariable<int32> CVarQualityGroups(TEXT("palm.Quality.Groups"), 1, TEXT("Read once, at the start. 1: the engine's quality groups (sg.) are those of the device profile, whatever an earlier run left in GameUserSettings.ini. 0: what it left there wins, as before."));
TAutoConsoleVariable<float> CVarQualityShare(TEXT("palm.Quality.Share"), 0.f, TEXT("For tests: draw this share of the picture's width and height, 0.25 to 1. 0 = off."));

// What a quality changes besides the share. nullptr: stays as the project's files say. Balanced changes nothing by itself, only by the relief.
// Not in here: r.MinScreenRadiusForLights, r.Lumen.Reflections.MaxRoughnessToTrace, r.Tonemapper.Sharpen and r.LensFlareQuality. The look of the hour sets those.
// Relief: in balanced, the step at which its value of the saver is taken while the frames are late, what is measured best first. 0: never.
struct FLine { const TCHAR* Name; const TCHAR* Saver; const TCHAR* Sharp; int32 Relief = 0; };
constexpr FLine Lines[] = {
    {TEXT("r.SkeletalMeshLODBias"), TEXT("1"), nullptr, 1},                              // everybody one form coarser, but see SpareHero
    {TEXT("r.Shadow.Virtual.SMRT.RayCountDirectional"), TEXT("2"), TEXT("8")},
    {TEXT("r.Shadow.Virtual.SMRT.SamplesPerRayDirectional"), TEXT("2"), TEXT("4")},
    {TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"), TEXT("1"), nullptr},
    {TEXT("r.Shadow.Virtual.Clipmap.MinCameraViewportWidth"), nullptr, TEXT("1280")},
    {TEXT("r.Lumen.TranslucencyReflections.FrontLayer.Allow"), TEXT("0"), nullptr, 2},     // the street in the shop windows
    {TEXT("r.RayTracing.Culling.Radius"), TEXT("15000"), nullptr, 3},
    {TEXT("r.RayTracing.Culling.Angle"), TEXT("2"), nullptr, 3},
    {TEXT("r.Nanite.MaxPixelsPerEdge"), TEXT("2"), nullptr, 3},
    {TEXT("grass.DensityScale"), TEXT("0.6"), nullptr},                                 // sows the grass anew
    {TEXT("palm.Map.Wind.Palms"), TEXT("40"), nullptr},                                 // metres; hands every palm in again
};

struct FKept { IConsoleVariable* Variable; FString Was; };
struct FRange { float Low = .5f, High = .5f, Start = .5f; };

int32 Chosen = PalmQuality::Off, InForce = PalmQuality::Off;
bool bByProfile = true;             // nobody asked for a quality by hand, so a profile for stills keeps its own
bool bLinesHeld = false, bDriving = false, bBroken = false;
TArray<FKept> Kept;
constexpr int32 MostRelief = 3;
TArray<FKept> KeptBy[MostRelief];   // what each step of the relief has changed
int32 Relief = 0;                   // steps taken
double RelievedAt = -100., GivenBackAt = -100.;
float ReliefHold = 30.f;            // seconds a step stays at least
TWeakObjectPtr<USkeletalMeshComponent> Spared;      // what the hero wears, while the others are a form coarser because of us

FRange Range;
FIntPoint RangeFor = FIntPoint::ZeroValue;
float Now01 = 0.f;                  // the share now; 0: begin where the range says
uint64 DrivenSince = 0;             // GFrameCounter
bool bLookedOnce = false;

uint64 ChangedCount = 0;            // PalmFps::Counted() when the share last changed
double ChangedAt = 0., FellAt = -100., RoseAt = -100.;
float Patience = 4.f;               // seconds from a fall to the next try upwards

bool IsAtConsole(const IConsoleVariable& Variable)
{
    return (Variable.GetFlags() & ECVF_SetByMask) == ECVF_SetByConsole;
}

/** Hands the renderer our share. The engine's own judge takes the whole time of a frame to go with the pixels, but here most of it does not, and it would
 *  fall much too far. Only the drawing into a part of the picture is the engine's: another share needs no new memory while the largest one stays. */
class FShareState : public IDynamicResolutionState
{
public:
    float Share = .5f, Most = 1.f;

    void ResetHistory() override {}
    bool IsSupported() const override { return GRHISupportsDynamicResolution; }
    void SetupMainViewFamily(FSceneViewFamily& Family) override
    {
        if (bOn && Family.EngineShowFlags.ScreenPercentage)
            Family.SetScreenPercentageInterface(new FLegacyScreenPercentageDriver(Family, FMath::Min(Share, Most), Most));     // the family deletes it
    }
    void SetTemporalUpscaler(const UE::Renderer::Private::ITemporalUpscaler*) override {}      // the rendering thread calls this

protected:
    DynamicRenderScaling::TMap<float> GetResolutionFractionsApproximation() const override { return Only(FMath::Min(Share, Most)); }
    DynamicRenderScaling::TMap<float> GetResolutionFractionsUpperBound() const override { return Only(Most); }
    void SetEnabled(bool bEnable) override { bOn = bEnable; }
    bool IsEnabled() const override { return bOn; }
    void ProcessEvent(EDynamicResolutionStateEvent) override {}

private:
    bool bOn = false;

    static DynamicRenderScaling::TMap<float> Only(float Primary)
    {
        DynamicRenderScaling::TMap<float> All;
        All.SetAll(1.f);
        All[GDynamicPrimaryResolutionFraction] = Primary;
        return All;
    }
};
TSharedPtr<FShareState> State;

IConsoleVariable* Mode()
{
    static IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicRes.OperationMode"));
    return Variable;
}

int32 Wanted()
{
    const int32 Asked = CVarQuality.GetValueOnGameThread();
    if (Asked >= 0) return FMath::Min<int32>(Asked, PalmQuality::Sharp);
    if (Chosen == PalmQuality::Off || !bByProfile) return Chosen;
    static const bool bUsual = []
    {
        const FString Profile = UDeviceProfileManager::Get().GetActiveDeviceProfileName();
        return Profile == TEXT("Mac") || Profile == TEXT("MacEditor");
    }();
    return bUsual ? Chosen : int32(PalmQuality::Off);
}

/** At every orderly exit the engine writes its quality groups into GameUserSettings.ini, and at the next start they win over the device profile. After a single
 *  scripted film at full quality everybody played at half the frame rate, and nothing said why. Here the profile has the last word again. */
void TakeGroups()
{
    if (GIsEditor || !GConfig || !CVarQualityGroups.GetValueOnGameThread()) return;
    TMap<FString, int32> Said;
    FString Profile = UDeviceProfileManager::Get().GetActiveDeviceProfileName();
    for (int32 Up = 0; Up < 8 && !Profile.IsEmpty(); ++Up)      // the profile first, then what it builds on, as the engine reads them
    {
        const FString Part = Profile + TEXT(" DeviceProfile");
        TArray<FString> All;
        GConfig->GetArray(*Part, TEXT("CVars"), All, GDeviceProfilesIni);
        for (int32 I = All.Num() - 1; I >= 0; --I)
        {
            FString Name, Value;
            if (All[I].Split(TEXT("="), &Name, &Value) && Name.StartsWith(TEXT("sg.")) && !Said.Contains(Name)) Said.Add(Name, FCString::Atoi(*Value));
        }
        FString Next;
        GConfig->GetString(*Part, TEXT("BaseProfileName"), Next, GDeviceProfilesIni);
        Profile = MoveTemp(Next);
    }
    int32 Back = 0;
    FString What;
    if (!Said.IsEmpty())
        for (const TCHAR* const Name : {TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"),
            TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("sg.LandscapeQuality")})
        {
            IConsoleVariable* const Group = IConsoleManager::Get().FindConsoleVariable(Name);
            if (!Group || IsAtConsole(*Group)) continue;
            const int32* const Asked = Said.Find(Name);
            const int32 Goal = Asked ? *Asked : 3, Was = Group->GetInt();       // 3: what the engine begins with
            if (Goal == Was) continue;
            Group->Set(Goal, ECVF_SetByScalability);                            // the variables of the group follow at once
            What += FString::Printf(TEXT(" %s=%d>%d"), Name + 3, Was, Group->GetInt());
            ++Back;
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY groups said=%d put_back=%d%s"), Said.Num(), Back, *What);
}

/** Percent alone would ask too much of a large screen, and lines alone too little of it. */
FRange RangeOf(int32 Tier, int32 Height)
{
    const float One = 1.f / FMath::Max(Height, 1);
    FRange R;
    if (Tier == PalmQuality::Saver) R = {FMath::Min(.40f, 432.f * One), FMath::Max(.50f, 540.f * One), .45f};
    else if (Tier == PalmQuality::Sharp) R = {FMath::Min(.60f, 648.f * One), 1.f, .67f};
    else R = {FMath::Min(.45f, 486.f * One), FMath::Max(.60f, 648.f * One), .50f};
    R.Low = FMath::Max(R.Low, .30f);            // the upscaler wants a quarter at least
    R.High = FMath::Clamp(R.High, R.Low, 1.f);
    R.Start = FMath::Clamp(R.Start, R.Low, R.High);
    return R;
}

void PutBack(TArray<FKept>& From)
{
    for (const FKept& Each : From) if (!IsAtConsole(*Each.Variable)) Each.Variable->Set(*Each.Was, ECVF_SetByCode);
    From.Reset();
}

/** Takes the next step of the relief or gives the last one back. */
void Relieve(bool bMore, const PalmFps::FSpan* Span, const TCHAR* Why)
{
    if (bMore ? Relief >= MostRelief : Relief <= 0) return;
    const int32 Was = Relief;
    if (bMore)
    {
        ++Relief;
        for (const FLine& Line : Lines)
        {
            IConsoleVariable* const Variable = Line.Relief == Relief && Line.Saver ? IConsoleManager::Get().FindConsoleVariable(Line.Name) : nullptr;
            if (!Variable || IsAtConsole(*Variable)) continue;
            KeptBy[Relief - 1].Add({Variable, Variable->GetString()});
            Variable->Set(Line.Saver, ECVF_SetByCode);
        }
    }
    else
    {
        PutBack(KeptBy[--Relief]);
        GivenBackAt = FPlatformTime::Seconds();
    }
    RelievedAt = ChangedAt = FPlatformTime::Seconds();
    ChangedCount = PalmFps::Counted();
    PalmCity::Did(TEXT("relief"));
    UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY relief=%d was=%d share=%.2f gpu=%.1f steady=%.1f late=%.0f%% why=%s hold=%.0f"), Relief, Was, Now01, Span ? Span->Gpu : 0.f, Span ? Span->Steady : 0.f, Span ? 100.f * Span->Late : 0.f, Why, ReliefHold);
}

/** The hero is right in front of the camera all the time: he keeps the form that his size in the picture asks for. */
void SpareHero(const APalmController& Controller)
{
    static const IConsoleVariable* const Bias = IConsoleManager::Get().FindConsoleVariable(TEXT("r.SkeletalMeshLODBias"));
    const auto IsIn = [](const TArray<FKept>& Changed) { return Changed.ContainsByPredicate([](const FKept& Each) { return Each.Variable == Bias; }); };
    const AGulfCharacter* const Hero = IsIn(Kept) || IsIn(KeptBy[0]) ? Controller.GetHero() : nullptr;
    USkeletalMeshComponent* Worn = Spared.Get();
    if (Worn && Worn->GetOwner() != Hero)
    {
        static_cast<ILODSyncInterface*>(Worn)->SetForceRenderedLOD(INDEX_NONE);
        Spared.Reset();
        Worn = nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY hero=as the others"));
    }
    if (!Hero) return;
    if (!Worn)
    {
        TInlineComponentArray<USkeletalMeshComponent*> Parts(Hero);
        for (USkeletalMeshComponent* Part : Parts) if (Part && Part->GetFName() == TEXT("Outfit")) Worn = Part;
        if (!Worn) return;
        Spared = Worn;
        UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY hero=spared"));
    }
    // Only what is drawn, and nothing is built anew for it. The engine adds the bias to this number for everybody else.
    if (Worn->MeshObject) static_cast<ILODSyncInterface*>(Worn)->SetForceRenderedLOD(Worn->MeshObject->MinDesiredLODLevel);
}

void Apply()
{
    const int32 Want = Wanted();
    if (Want == InForce) return;
    while (Relief > 0) Relieve(false, nullptr, TEXT("quality"));
    ReliefHold = 30.f;
    PutBack(Kept);
    int32 Skipped = 0;
    if (Want == PalmQuality::Saver || Want == PalmQuality::Sharp)
        for (const FLine& Line : Lines)
        {
            const TCHAR* const Value = Want == PalmQuality::Saver ? Line.Saver : Line.Sharp;
            if (!Value) continue;
            IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(Line.Name);
            if (!Variable || IsAtConsole(*Variable))
            {
                ++Skipped;
                UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY skips %s: %s"), Line.Name, Variable ? TEXT("set at the console") : TEXT("not there"));
                continue;
            }
            Kept.Add({Variable, Variable->GetString()});
            Variable->Set(Value, ECVF_SetByCode);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY tier=%d was=%d set=%d skipped=%d"), Want, InForce, Kept.Num(), Skipped);
    InForce = Want;
    RangeFor = FIntPoint::ZeroValue;
    Now01 = 0.f;
    Patience = 4.f;
    PalmCity::Did(TEXT("quality"));
}

void StartDriving()
{
    if (!State)
    {
        // The rendering thread asks the engine for the present one, so it has to be done with it before that is let go.
        State = MakeShared<FShareState>();
        FlushRenderingCommands();
        GEngine->ChangeDynamicResolutionStateAtNextFrame(State);
    }
    Mode()->Set(2, ECVF_SetByCode);
    bDriving = true;
    bLookedOnce = false;
    DrivenSince = GFrameCounter;
    PalmCity::Did(TEXT("share on"));
}

void StopDriving(const TCHAR* Why)
{
    if (Mode()) Mode()->Set(0, ECVF_SetByCode);
    bDriving = false;
    while (Relief > 0) Relieve(false, nullptr, Why);
    PalmCity::Did(TEXT("share off"));
    UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY share=fixed why=%s"), Why);
}

void Change(float To, const PalmFps::FSpan& Span, const TCHAR* Why)
{
    UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY share=%.2f was=%.2f gpu=%.1f ms=%.1f steady=%.1f late=%.0f%% why=%s patience=%.0f"), To, Now01, Span.Gpu, Span.Ms, Span.Steady, 100.f * Span.Late, Why, Patience);
    Now01 = To;
    ChangedCount = PalmFps::Counted();
    ChangedAt = FPlatformTime::Seconds();
}

/** The time of the graphics chip is a fixed part and one that goes with the pixels: about 20 ms for all of 1920x1080 on an M4 Pro. */
void Steer(const FIntPoint& Size)
{
    const uint64 Counted = PalmFps::Counted();
    if (Counted < ChangedCount) ChangedCount = Counted;         // the meter was off for a while
    const uint64 Fresh = Counted - ChangedCount;
    if (Fresh < 24 || Fresh % 6) return;

    const PalmFps::FSpan Span = PalmFps::Last(int32(FMath::Min<uint64>(Fresh - 4, 60)));      // the first ones after a change were begun before it
    const double Now = FPlatformTime::Seconds();
    const float Budget = PalmFps::Budget(), Target = .86f * Budget, Slope = 20.f * float(Size.X) * float(Size.Y) / (1920.f * 1080.f);
    const float Square = Now01 * Now01;
    // A frame that is late while the chip has time to spare waits for the processor: fewer pixels would not help it.
    // The time of the chip alone says little: where the rate has a limit it slows itself down until the frame is nearly full.
    // Late frames alone are not enough to go by: all of them can take a millisecond or two too long, 55 a second, without one of them being called late.
    // The engine's time of the chip leaves out what one batch of work still does after a later one is through. By the sea it said 13.2 ms of a frame of 17.4,
    // the picture stayed as it was, and the rate at 57. With no thread of the processor busy for that long it can only be the chip.
    const bool bJudge = CVarQualityJudge.GetValueOnGameThread() != 0, bLate = Span.Late > .2f;
    const bool bChip = Span.Gpu > .8f * Budget || bJudge && Span.Busy < .75f * Budget;
    if ((bLate || Span.Steady > (bJudge ? 1.012f : 1.03f) * Budget) && bChip)
    {
        // Only where the picture cannot get any softer. It begins at a share above that, so nothing is given up at the start of a game.
        const int32 May = InForce == PalmQuality::Balanced ? FMath::Min(CVarQualityRelief.GetValueOnGameThread(), MostRelief) : 0;
        if (Relief < May && Now01 <= Range.Low + .005f)
        {
            if (Now - GivenBackAt < 10.) ReliefHold = FMath::Min(ReliefHold * 2.f, 240.f);       // it was given back too early
            Relieve(true, &Span, bLate ? TEXT("late") : TEXT("slow"));
            return;
        }
        if (Now01 <= Range.Low + .005f) return;
        const float Over = bJudge ? FMath::Min(Target - Span.Gpu, Budget - Span.Steady) : Target - Span.Gpu;
        const float Want = FMath::Sqrt(FMath::Max(Square + Over / Slope, 0.f));
        const float To = FMath::Max(Range.Low, FMath::FloorToFloat(100.f * FMath::Clamp(Want, Now01 - .05f, Now01 - .01f) + .01f) * .01f);
        if (Now - RoseAt < 6.) Patience = FMath::Min(Patience * 2.f, 60.f);     // the last step up was one too many
        FellAt = Now;
        Change(To, Span, bLate ? TEXT("late") : TEXT("slow"));
        return;
    }
    const float Well = (bJudge ? 1.005f : 1.015f) * Budget;      // so long at most, on average, where a little more may be drawn again
    if (Relief > 0 && Span.Late <= .02f && Span.Steady <= Well && Now01 >= Range.Start + .03f && Now - RelievedAt > ReliefHold && Now - FellAt > ReliefHold)
    {
        Relieve(false, &Span, TEXT("room"));
        return;
    }
    if (Span.Late > .02f || Span.Steady > Well || Now01 >= Range.High - .005f || Now - ChangedAt < 1.5 || Now - FellAt < Patience) return;
    if (Now - FellAt > 90.) Patience = 4.f;
    const bool bRoom = Span.Gpu < Target - .7f;
    if (!bRoom && Now - ChangedAt < 10.) return;                // may be only the slowed chip: try one step now and then
    const float Want = bRoom ? FMath::Sqrt(Square + (Target - Span.Gpu) / Slope) : Now01 + .01f;
    const float To = FMath::Min(Range.High, FMath::RoundToFloat(100.f * FMath::Clamp(Want, Now01 + .01f, Now01 + .02f)) * .01f);
    RoseAt = Now;
    Change(To, Span, bRoom ? TEXT("room") : TEXT("try"));
}
}

void PalmQuality::Begin(int32 KeptTier, bool bPlayer)
{
    int32 Given = -1;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmQuality="), Given)) bByProfile = false;
    else Given = bPlayer ? (KeptTier > 0 ? KeptTier : int32(Balanced)) : int32(Off);
    Chosen = FMath::Clamp<int32>(Given, Off, Sharp);
    TakeGroups();
    Apply();
}

void PalmQuality::Tick(const APalmController& Controller)
{
    if (!Controller.IsLocalController()) return;
    ON_SCOPE_EXIT { SpareHero(Controller); };       // after whatever happens to the others in this frame
    Apply();
    PalmCity::Write(&Controller).Tier = InForce;
    if (!Drives())
    {
        if (bDriving) StopDriving(InForce == Off ? TEXT("off") : TEXT("held"));
        return;
    }
    FIntPoint Size = FIntPoint::ZeroValue;
    Controller.GetViewportSize(Size.X, Size.Y);
    if (Size.X <= 0 || Size.Y <= 0) return;
    if (Size != RangeFor)
    {
        RangeFor = Size;
        Range = RangeOf(InForce, Size.Y);
        Now01 = Now01 > 0.f ? FMath::Clamp(Now01, Range.Low, Range.High) : Range.Start;
        ChangedCount = PalmFps::Counted();
        ChangedAt = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY range=%.2f..%.2f share=%.2f window=%dx%d tier=%d"), Range.Low, Range.High, Now01, Size.X, Size.Y, InForce);
    }
    if (!bDriving) StartDriving();
    while (Relief > FMath::Max(CVarQualityRelief.GetValueOnGameThread(), 0)) Relieve(false, nullptr, TEXT("asked"));

    const float Forced = CVarQualityShare.GetValueOnGameThread();
    const UWorld* const World = Controller.GetWorld();
    if (Forced > 0.f) Now01 = FMath::Clamp(Forced, .25f, 1.f);
    else
    {
        Now01 = FMath::Clamp(Now01, Range.Low, Range.High);         // a test may have left it outside
        if (World && !World->IsPaused() && UPalmMapStage::Cover(World) <= 0.f) Steer(Size);
    }
    State->Share = Now01;
    State->Most = FMath::Max(Range.High, Now01);        // another one of these needs new memory, so it stays while the quality and the window do

    if (!bLookedOnce && GFrameCounter > DrivenSince + 120)
    {
        bLookedOnce = true;
        FDynamicResolutionStateInfos Infos;
        GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
        if (Infos.Status == EDynamicResolutionStatus::Unsupported || Infos.Status == EDynamicResolutionStatus::Disabled)
        {
            bBroken = true;
            StopDriving(TEXT("the engine does not do it"));
        }
        else UE_LOG(LogTemp, Display, TEXT("PALM_QUALITY share=%.2f drawn=%.2f most=%.2f by itself"), Now01,
            Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction], Infos.ResolutionFractionUpperBounds[GDynamicPrimaryResolutionFraction]);
    }
}

void PalmQuality::Choose(int32 Tier)
{
    Chosen = FMath::Clamp<int32>(Tier, Off, Sharp);
    bByProfile = false;
    if (CVarQuality.GetValueOnGameThread() >= 0) CVarQuality->Set(-1, ECVF_SetByConsole);       // the page has the last word
    Apply();
}

int32 PalmQuality::Tier()
{
    return InForce;
}

int32 PalmQuality::RateOf(int32 Tier)
{
    return Tier == Balanced ? 60 : 30;
}

void PalmQuality::HoldLines(bool bHold)
{
    bLinesHeld = bHold;
}

bool PalmQuality::CanDrive()
{
    return InForce != Off && !bBroken && Mode() && GEngine && GRHISupportsDynamicResolution;
}

bool PalmQuality::MayFollow()
{
    // With a fixed step, for films, the frame times say nothing.
    return CanDrive() && CVarQualityAuto.GetValueOnGameThread() != 0 && !FApp::UseFixedTimeStep();
}

bool PalmQuality::Drives()
{
    if (CVarQualityShare.GetValueOnGameThread() > 0.f) return CanDrive();
    return !bLinesHeld && MayFollow();
}

float PalmQuality::Share()
{
    return Now01 > 0.f ? Now01 : RangeOf(InForce, FMath::Max(RangeFor.Y, 1080)).Start;
}
