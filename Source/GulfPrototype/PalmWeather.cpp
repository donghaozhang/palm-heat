#include "PalmWeather.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmMapBeachLook.h"

#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
TAutoConsoleVariable<int32> CVarWeather(TEXT("palm.Weather"), 1,
    TEXT("The hours that go by and the weather: 0 = the evening of the start for ever, and L goes through the black to the night and the day, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherClock(TEXT("palm.Weather.Clock"), -1,
    TEXT("Whether the hours go by of themselves: 1 yes, 0 no (L and palm.Weather.Go still work), -1 yes, a minute after the start, but not in a playtest."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherSpeed(TEXT("palm.Weather.Speed"), 1.f, TEXT("How fast the hours go by: 1 = a day in 25 minutes."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherSunStep(TEXT("palm.Weather.SunStep"), .1f,
    TEXT("By how many degrees the sun turns at once, once a second at most. Every turn has all its shadows drawn anew; larger steps are cheaper and jump more."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherLamps(TEXT("palm.Weather.PrepareLamps"), 1,
    TEXT("1 = what the cars' beams need of the map's pieces is done under the black of the start; 0 = when the first lamps come up, which jolts. Read at the start."), ECVF_Default);

// The presets of DefaultPalmBeachLook.ini by the hour, and the real seconds from each to the next.
struct FHourKey { const TCHAR* Preset; double Hour; float Seconds; };
constexpr FHourKey Keys[] = {
    {TEXT("RefDay"), 17.6, 240.f},
    {TEXT("Sunset"), 18.9, 150.f},
    {TEXT("Dusk"), 19.8, 120.f},
    {TEXT("Night"), 21.5, 300.f},
    {TEXT("Night"), 28.8, 90.f},
    {TEXT("FirstLight"), 29.3, 60.f},
    {TEXT("Dawn"), 30.2, 150.f},
    {TEXT("Noon"), 32.5, 240.f},
    {TEXT("Noon"), 39.5, 170.f},
    {TEXT("RefDay"), 41.6, 0.f}};
constexpr double DayFrom = 17.6, DayTo = 41.6;

// Name: what palm.Weather.Go takes. Label: for the settings page, which has the Chinese for it. Until: the hour the next one begins.
struct FPhase { const TCHAR* Name; const TCHAR* Label; double Until; double Middle; };
constexpr FPhase Phases[] = {
    {TEXT("golden"), TEXT("Sunset"), 18.4, 17.6},
    {TEXT("sunset"), TEXT("Sundown"), 19.35, 18.9},
    {TEXT("dusk"), TEXT("Dusk"), 20.6, 19.8},
    {TEXT("night"), TEXT("Night"), 29., 22.},
    {TEXT("dawn"), TEXT("Dawn"), 31.3, 30.2},
    {TEXT("day"), TEXT("Day"), 40.6, 34.},
    {TEXT("golden"), TEXT("Sunset"), 1.e9, 41.6}};

constexpr float RushSeconds = 4.f, QuietStart = 60.f;

// A rush may run on into the next day; the tables know one.
double OneDay(double Hour) { return Hour >= DayTo ? Hour - (DayTo - DayFrom) : Hour; }

int32 PhaseAt(double Hour)
{
    Hour = OneDay(Hour);
    int32 I = 0;
    while (Hour >= Phases[I].Until) ++I;
    return I;
}

int32 KeyAt(double Hour)
{
    int32 I = 0;
    while (I + 2 < int32(UE_ARRAY_COUNT(Keys)) && Hour >= Keys[I + 1].Hour) ++I;
    return I;
}
}

bool UPalmWeather::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmWeather::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmWeather, STATGROUP_Tickables);
}

void UPalmWeather::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    bBegun = PalmMap::Of(&InWorld).bBeachLook;
    FString Script;
    bPlaytest = FParse::Value(FCommandLine::Get(), TEXT("PalmPlaytest="), Script);
    At = DayFrom;
}

void UPalmWeather::Deinitialize()
{
    bBegun = false;
    Super::Deinitialize();
}

void UPalmWeather::Prepare(UWorld& World)
{
    bPrepared = true;
    const double From = FPlatformTime::Seconds();
    if (CVarWeatherLamps.GetValueOnGameThread() != 0) UPalmCarLamps::Prepare(World);
    PalmCity::Did(TEXT("weather prepared"));
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER start hour=%.2f clock=%d playtest=%d covered=%d ms=%.1f"), At, CVarWeatherClock.GetValueOnGameThread(), bPlaytest ? 1 : 0,
        UPalmMapStage::Cover(&World) > 0.f ? 1 : 0, (FPlatformTime::Seconds() - From) * 1000.);
}

void UPalmWeather::LetGo(UWorld& World, const TCHAR* Why)
{
    // The look that was mixed goes; the evening's own comes back as it was laid on at the start.
    const bool bAnew = bMoved && FPalmBeachLook::Follows(&World) && FPalmBeachLook::Settle(World);
    bActive = bMoved = false;
    At = DayFrom;
    RushLeft = Tail = Held = Cloud = Rain = Wet = 0.f;
    Phase = -1;
    UPalmCarLamps::SetDark(World, -1.f);
    FPalmCityState& Sky = PalmCity::Write(&World);
    Sky.bWeather = Sky.bRoof = false;
    Sky.HourName = nullptr;
    Sky.Rain = Sky.Wet = Sky.Cloud = Sky.Darkness = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER off why=%s laid_anew=%d"), Why, bAnew ? 1 : 0);
}

void UPalmWeather::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    const double Seconds = FPlatformTime::Seconds();
    const float FrameMs = LastSeconds > 0. ? float((Seconds - LastSeconds) * 1000.) : 0.f;
    LastSeconds = Seconds;

    const bool bOn = CVarWeather.GetValueOnGameThread() != 0;
    if (!bOn || !FPalmBeachLook::Follows(World))
    {
        if (bActive) LetGo(*World, bOn ? TEXT("another look is on") : TEXT("palm.Weather 0"));
        return;
    }
    if (!bPrepared) Prepare(*World);
    bActive = true;

    const bool bPaused = World->IsPaused();
    const float Dt = bPaused ? FMath::Min(float(FApp::GetDeltaTime()), .1f) : DeltaTime;
    if (RushLeft > 0.f)
    {
        RushMs = FMath::Max(RushMs, FrameMs);
        RushLeft = FMath::Max(0.f, RushLeft - Dt);
        const double T = 1. - double(RushLeft) / RushSeconds;
        At = FMath::Lerp(RushFrom, RushTo, T * T * (3. - 2. * T));
        if (RushLeft <= 0.f)
        {
            Tail = 1.5f;
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER jump from=%.2f to=%.2f worst_ms=%.1f %s"), RushFrom, RushTo, RushMs, *FPalmBeachLook::BlendStatus(World));
        }
    }
    else if (!bPaused)
    {
        Tail = FMath::Max(0.f, Tail - Dt);
        const int32 Clock = CVarWeatherClock.GetValueOnGameThread();
        if (UPalmMapStage::Cover(World) <= 0.f) Held += Dt;
        if (Clock > 0 || (Clock < 0 && !bPlaytest && Held > QuietStart))
        {
            const int32 I = KeyAt(At);
            At += (Keys[I + 1].Hour - Keys[I].Hour) / Keys[I].Seconds * FMath::Clamp(CVarWeatherSpeed.GetValueOnGameThread(), 0.f, 100.f) * Dt;
        }
    }
    if (At >= DayTo && RushLeft <= 0.f) At -= DayTo - DayFrom;

    // Until something differs from the evening of the start, nothing at all is touched.
    if (bMoved || At > DayFrom || Cloud > 0.f)
    {
        Unshown += Dt;
        if (RushLeft > 0.f || Tail > 0.f || ++Ticks % 3 == 0) Show(*World, Unshown, false);
    }
    Tell(*World);
}

void UPalmWeather::Show(UWorld& World, float DeltaTime, bool bAtOnce)
{
    FPalmLookMods Mods;
    Mods.Cloud = Cloud;
    Mods.bRush = RushLeft > 0.f || Tail > 0.f;
    Mods.bNow = bAtOnce;
    Mods.bRoof = PalmCity::Now(&World).bRoof;
    Mods.SunStep = FMath::Clamp(CVarWeatherSunStep.GetValueOnGameThread(), .02f, 10.f) * (PalmCity::Now(&World).Late > .2f ? 2.f : 1.f);
    const double Hour = OneDay(At);
    const int32 I = KeyAt(Hour);
    const double Share = (Hour - Keys[I].Hour) / (Keys[I + 1].Hour - Keys[I].Hour);
    if (FPalmBeachLook::Blend(World, Keys[I].Preset, Keys[I + 1].Preset, float(FMath::Clamp(Share, 0., 1.)), Mods, DeltaTime)) bMoved = true;
    Unshown = 0.f;
}

void UPalmWeather::Tell(UWorld& World)
{
    const float Dark = bMoved ? FMath::Clamp(1.f - FPalmBeachLook::Daylight(&World), 0.f, 1.f) : 0.f;
    const int32 Now = PhaseAt(At);
    FPalmCityState& Sky = PalmCity::Write(&World);
    Sky.bWeather = true;
    Sky.Hour = float(FMath::Fmod(At, 24.));
    Sky.HourName = Phases[Now].Label;
    Sky.Darkness = Dark;
    Sky.Rain = Rain;
    Sky.Wet = Wet;
    Sky.Cloud = Cloud;
    UPalmCarLamps::SetDark(World, FMath::Max(Dark, Cloud * .6f));       // in the rain they drive with their lamps on
    if (Now == Phase) return;
    if (Phase >= 0) UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER phase=%s hour=%.2f dark=%.2f"), Phases[Now].Name, Sky.Hour, Dark);
    Phase = Now;
}

UPalmWeather* UPalmWeather::Of(UWorld& World, bool bTake)
{
    UPalmWeather* const Self = World.GetSubsystem<UPalmWeather>();
    if (!Self || !Self->bBegun || CVarWeather.GetValueOnGameThread() == 0) return nullptr;
    if (!FPalmBeachLook::Follows(&World))
    {
        if (!bTake || !FPalmBeachLook::Settle(World)) return nullptr;
        Self->bMoved = false;
        Self->At = DayFrom;
        Self->RushLeft = 0.f;
    }
    return Self;
}

void UPalmWeather::Hurry(double ToHour)
{
    At = OneDay(At);
    // A few hours back in the same evening go back. Anything else goes on, through the end of the day when it must.
    if (ToHour < At - 5.) ToHour += DayTo - DayFrom;
    RushFrom = At;
    RushTo = ToHour;
    RushLeft = RushSeconds;
    RushMs = 0.f;
}

bool UPalmWeather::Next(UWorld& World)
{
    UPalmWeather* const Self = Of(World, false);
    if (!Self) return false;
    if (Self->RushLeft > 0.f) return true;      // one thing after the other
    const TCHAR* const Now = Phases[PhaseAt(Self->At)].Name;
    const auto Is = [Now](const TCHAR* Name) { return FCString::Strcmp(Now, Name) == 0; };
    const TCHAR* const Then = Is(TEXT("night")) ? TEXT("dawn") : Is(TEXT("dawn")) ? TEXT("day") : Is(TEXT("day")) ? TEXT("golden") : TEXT("night");
    return Go(World, Then);
}

bool UPalmWeather::Go(UWorld& World, const FString& Name)
{
    for (const FPhase& Each : Phases)
        if (Name.Equals(Each.Name, ESearchCase::IgnoreCase))
        {
            UPalmWeather* const Self = Of(World, true);
            if (!Self) return false;
            if (!Name.Equals(Phases[PhaseAt(Self->At)].Name, ESearchCase::IgnoreCase) || Self->RushLeft > 0.f) Self->Hurry(Each.Middle);
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER go to=%s from_hour=%.2f"), Each.Name, Self->At);
            return true;
        }
    return false;
}

bool UPalmWeather::SetHour(UWorld& World, float Hour)
{
    UPalmWeather* const Self = Of(World, true);
    if (!Self) return false;
    double To = FMath::Fmod(FMath::Max(double(Hour), 0.), 24.);
    if (To < DayFrom) To += 24.;
    Self->At = To;
    Self->RushLeft = 0.f;
    Self->Show(World, 0.f, true);
    PalmCity::Did(TEXT("hour set"));
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER set %s"), *Status(&World));
    return true;
}

FString UPalmWeather::Status(const UWorld* World)
{
    const UPalmWeather* const Self = World ? World->GetSubsystem<UPalmWeather>() : nullptr;
    if (!Self || !Self->bBegun) return TEXT("this map has no weather");
    return FString::Printf(TEXT("on=%d active=%d hour=%.2f phase=%s rush=%.1f held=%.0f cloud=%.2f rain=%.2f wet=%.2f %s"), CVarWeather.GetValueOnGameThread(), Self->bActive ? 1 : 0,
        FMath::Fmod(Self->At, 24.), Phases[PhaseAt(Self->At)].Name, Self->RushLeft, Self->Held, Self->Cloud, Self->Rain, Self->Wet, *FPalmBeachLook::BlendStatus(World));
}

static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherGo(TEXT("palm.Weather.Go"),
    TEXT("palm.Weather.Go golden|sunset|dusk|night|dawn|day: the hours fly by to there in four seconds."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || Args.Num() < 1 || !UPalmWeather::Go(*World, Args[0]))
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER go: golden|sunset|dusk|night|dawn|day; not while palm.Weather is 0 or the map shows its own day (%s)"), World ? *UPalmWeather::Status(World) : TEXT("no world"));
    }));
static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherSet(TEXT("palm.Weather.Set"),
    TEXT("palm.Weather.Set 19.4: that hour at once, for pictures."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || Args.Num() < 1 || !UPalmWeather::SetHour(*World, FCString::Atof(*Args[0])))
            UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER set: an hour, 0 to 24; not while palm.Weather is 0 or the map shows its own day (%s)"), World ? *UPalmWeather::Status(World) : TEXT("no world"));
    }));
static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherLook(TEXT("palm.Weather.Look"),
    TEXT("palm.Weather.Look <preset> <Key> <value>: one number of a preset the clock goes through (Sunset, Dusk, Night, FirstLight, Dawn, Noon), until the game ends. No file is written."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        const bool bDone = World && Args.Num() >= 3 && FPalmBeachLook::SetNumber(*World, Args[0], Args[1], Args[2]);
        UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER look %s"), bDone ? *FString::Join(Args, TEXT(" ")) : TEXT("<preset> <Key> <value>, a colour as 1,0.5,0.2"));
    }));
static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherStatus(TEXT("palm.Weather.Status"), TEXT("palm.Weather.Status: one line of its state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER status %s"), *UPalmWeather::Status(World));
    }));
