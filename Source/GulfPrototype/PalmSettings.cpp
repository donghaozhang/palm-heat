#include "PalmSettings.h"

#include "PalmClips.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmText.h"

#include "AudioDevice.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
enum ERow { Sharpness, FrameRate, Films, Volume, PlaceSounds, Mouse, Police, TimeOfDay, Language, RowCount };
static_assert(RowCount == PalmSettings::Rows);

const TCHAR* const VideoPart = TEXT("PalmHeat.Video");
const TCHAR* const AudioPart = TEXT("PalmHeat.Audio");
const TCHAR* const InputPart = TEXT("PalmHeat.Input");
const TCHAR* const GamePart = TEXT("PalmHeat.Game");

constexpr int32 NoLimit = 1000;                 // of the frame rate; the engine calls it 0
constexpr int32 LineSteps[] = {450, 540, 600, 660, 720, 900, 1080, 1440, 2160};
constexpr int32 RateSteps[] = {30, 45, 60, NoLimit};

int32 Lines = 0;                                // 0: never chosen, so the project's own share of the window stays
int32 LinesFor = 0;                             // the height of the window they were last worked out for
int32 VolumePercent = 100, AmbiencePercent = 100, MousePercent = 100;
float MouseBase = 0.f;                          // what the project's files say

bool Keeps()
{
    static const bool bKeeps = []
    {
        FString Script;
        return !FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytest="), Script) || FParse::Param(FCommandLine::Get(), TEXT("PalmKeepSettings"));
    }();
    return bKeeps;
}

bool Read(const TCHAR* Part, const TCHAR* Key, int32 Low, int32 High, int32& Value)
{
    if (!Keeps() || !GConfig->GetInt(Part, Key, Value, GGameUserSettingsIni)) return false;
    Value = FMath::Clamp(Value, Low, High);
    return true;
}

void Keep(const TCHAR* Part, const TCHAR* Key, int32 Value)
{
    if (!Keeps()) return;
    GConfig->SetInt(Part, Key, Value, GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

/** The next step up or down; at the end of the row it stays where it is. */
template<int32 Count>
int32 Next(const int32 (&Steps)[Count], int32 Now, int32 Direction)
{
    if (Direction > 0)
    {
        for (const int32 Step : Steps) if (Step > Now) return Step;
        return Now;
    }
    for (int32 I = Count - 1; I >= 0; --I) if (Steps[I] < Now) return Steps[I];
    return Now;
}

IConsoleVariable* Share()
{
    static IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    return Variable;
}

int32 WindowLines(const APalmController& Controller)
{
    int32 Width = 0, Height = 0;
    Controller.GetViewportSize(Width, Height);
    return Height;
}

int32 LinesNow(const APalmController& Controller)
{
    const float Percent = Share() ? Share()->GetFloat() : 0.f;
    return FMath::RoundToInt32(WindowLines(Controller) * (Percent > 0.f ? Percent : 100.f) / 100.f);
}

void ApplyLines(const APalmController& Controller)
{
    const int32 Height = WindowLines(Controller);
    if (!Lines || Height <= 0 || !Share()) return;
    LinesFor = Height;
    Share()->Set(FMath::Clamp(100.f * Lines / Height, 25.f, 100.f), ECVF_SetByCode);       // less than a quarter cannot be drawn up to the window
}

int32 RateNow()
{
    const float Limit = GEngine ? GEngine->GetMaxFPS() : 0.f;
    return Limit > 0.f ? FMath::RoundToInt32(Limit) : NoLimit;
}

void ApplyRate(int32 Rate)
{
    if (GEngine) GEngine->SetMaxFPS(Rate >= NoLimit ? 0.f : Rate);
}

void ApplyVolume(const APalmController& Controller)
{
    if (FAudioDeviceHandle Device = Controller.GetWorld()->GetAudioDevice()) Device->SetTransientPrimaryVolume(VolumePercent * .01f);
}

void ApplyMouse(APalmController& Controller)
{
    if (Controller.PlayerInput && MouseBase > 0.f) Controller.PlayerInput->SetMouseSensitivity(MouseBase * MousePercent * .01f);
}

IConsoleVariable* Shoots()
{
    static IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.PoliceShoot"));
    return Variable;
}

void Report(const TCHAR* Why, const APalmController& Controller)
{
    UE_LOG(LogTemp, Display, TEXT("PALM_SETTINGS %s lines=%d of=%d share=%.1f rate=%d volume=%d ambience=%d mouse=%d police=%d films=%d kept=%d"), Why,
        LinesNow(Controller), WindowLines(Controller), Share() ? Share()->GetFloat() : 0.f, RateNow(), VolumePercent, AmbiencePercent, MousePercent,
        Shoots() ? Shoots()->GetInt() : -1, PalmClips::IsOn() ? 1 : 0, Keeps() ? 1 : 0);
}
}

float PalmSettings::Ambience()
{
    return AmbiencePercent * .01f;
}

const TCHAR* PalmSettings::Name(int32 Row)
{
    static const TCHAR* const Names[] = {TEXT("Sharpness"), TEXT("Frame rate"), TEXT("Films"), TEXT("Volume"), TEXT("Ambience"), TEXT("Mouse speed"),
        TEXT("Police"), TEXT("Time of day"), TEXT("Language")};
    static_assert(UE_ARRAY_COUNT(Names) == Rows);
    return Names[FMath::Clamp(Row, 0, Rows - 1)];
}

const TCHAR* PalmSettings::Hint(int32 Row)
{
    static const TCHAR* const Hints[] = {
        TEXT("Lines of the picture. More are sharper and slower."),
        TEXT("An even 30 looks smoother than an uneven 40."),
        TEXT("Crashes, blasts and chases are filmed. F9 films this moment."),
        TEXT("Everything there is to hear."),
        TEXT("Traffic, sea and wind."),
        TEXT("How fast the view turns with the mouse."),
        TEXT("What they do from two stars on while you are on foot."),
        TEXT("L does the same while playing."),
        TEXT("中文  /  English")};
    static_assert(UE_ARRAY_COUNT(Hints) == Rows);
    return Hints[FMath::Clamp(Row, 0, Rows - 1)];
}

FString PalmSettings::Value(int32 Row, const APalmController& Controller)
{
    auto Percent = [](int32 Number) { return FString::Printf(TEXT("%d%%"), Number); };
    switch (Row)
    {
    case Sharpness: return FString::Printf(TEXT("%dp"), LinesNow(Controller));
    case FrameRate: return RateNow() >= NoLimit ? FString(TEXT("Unlimited")) : FString::FromInt(RateNow());
    case Films: return PalmClips::IsOn() ? TEXT("On") : TEXT("Off");
    case Volume: return Percent(VolumePercent);
    case PlaceSounds: return Percent(AmbiencePercent);
    case Mouse: return Percent(MousePercent);
    case Police: return Shoots() && Shoots()->GetInt() != 0 ? TEXT("Open fire") : TEXT("Only chase");
    case TimeOfDay:
        if (FPalmBeachLook::IsReferenceNight(Controller.GetWorld())) return TEXT("Night");
        if (PalmMap::Of(Controller.GetWorld()).NightLevel) return UPalmMapStage::NightAsked(&Controller) ? TEXT("Sunset") : TEXT("Day");
        return Controller.GetLightPhase() == 0 ? TEXT("Day") : Controller.GetLightPhase() == 1 ? TEXT("Sunset") : TEXT("Night");
    case Language: return PalmText::Chinese() ? TEXT("中文") : TEXT("English");
    default: return {};
    }
}

void PalmSettings::Step(int32 Row, int32 Direction, APalmController& Controller)
{
    switch (Row)
    {
    case Sharpness:
        Lines = FMath::Min(Next(LineSteps, LinesNow(Controller), Direction), WindowLines(Controller));
        ApplyLines(Controller);
        Keep(VideoPart, TEXT("Lines"), Lines);
        break;
    case FrameRate:
    {
        const int32 Rate = Next(RateSteps, RateNow(), Direction);
        ApplyRate(Rate);
        Keep(VideoPart, TEXT("FrameRate"), Rate);
        break;
    }
    case Films:
        PalmClips::Set(!PalmClips::IsOn());
        Keep(VideoPart, TEXT("Films"), PalmClips::IsOn() ? 1 : 0);
        break;
    case Volume:
        VolumePercent = FMath::Clamp(VolumePercent + Direction * 10, 0, 100);
        ApplyVolume(Controller);
        Keep(AudioPart, TEXT("Volume"), VolumePercent);
        break;
    case PlaceSounds:
        AmbiencePercent = FMath::Clamp(AmbiencePercent + Direction * 10, 0, 100);
        Keep(AudioPart, TEXT("AmbiencePercent"), AmbiencePercent);
        break;
    case Mouse:
        MousePercent = FMath::Clamp(MousePercent + Direction * 10, 20, 300);
        ApplyMouse(Controller);
        Keep(InputPart, TEXT("MouseSpeed"), MousePercent);
        break;
    case Police:
        if (IConsoleVariable* const Variable = Shoots())
        {
            Variable->Set(Variable->GetInt() != 0 ? 0 : 1, ECVF_SetByCode);
            Keep(GamePart, TEXT("PoliceShoot"), Variable->GetInt());
        }
        break;
    case TimeOfDay: Controller.StepLight(Direction); break;
    case Language: PalmText::SetChinese(!PalmText::Chinese()); break;
    default: return;
    }
    Report(TEXT("changed"), Controller);
}

void PalmSettings::Begin(APalmController& Controller)
{
    if (Controller.PlayerInput) MouseBase = Controller.PlayerInput->GetMouseSensitivityX();
    int32 Rate = 0, Police01 = 0, Films01 = 0, Given = 0;
    LinesFor = 0;
    Read(VideoPart, TEXT("Lines"), LineSteps[0], LineSteps[UE_ARRAY_COUNT(LineSteps) - 1], Lines);
    if (Read(VideoPart, TEXT("FrameRate"), RateSteps[0], NoLimit, Rate)) ApplyRate(Rate);
    if (Read(VideoPart, TEXT("Films"), 0, 1, Films01) && !FParse::Value(FCommandLine::Get(), TEXT("-PalmClips="), Given)) PalmClips::Set(Films01 != 0);
    Read(AudioPart, TEXT("Volume"), 0, 100, VolumePercent);
    Read(AudioPart, TEXT("AmbiencePercent"), 0, 100, AmbiencePercent);
    Read(InputPart, TEXT("MouseSpeed"), 20, 300, MousePercent);
    if (Read(GamePart, TEXT("PoliceShoot"), 0, 1, Police01) && Shoots()) Shoots()->Set(Police01, ECVF_SetByCode);
    ApplyLines(Controller);
    ApplyVolume(Controller);         // loading a map sets it back to full
    ApplyMouse(Controller);
    Report(TEXT("begin"), Controller);
}

void PalmSettings::Watch(const APalmController& Controller)
{
    if (Lines && WindowLines(Controller) != LinesFor) ApplyLines(Controller);
}
