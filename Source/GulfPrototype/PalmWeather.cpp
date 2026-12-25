#include "PalmWeather.h"
#include "PalmCityState.h"
#include "PalmEngineSetting.h"
#include "PalmEye.h"
#include "PalmMap.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmMapBeachLook.h"
#include "PalmRain.h"
#include "PalmSkyGlow.h"
#include "PalmWetGlow.h"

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
TAutoConsoleVariable<int32> CVarWeatherHasty(TEXT("palm.Weather.HastyLight"), 1,
    TEXT("1 = while palm.Weather.Clock is 1 and palm.Weather.Speed 5 or more, for a film of the hours, the light that has bounced is worked out eight times as fast, so that it does not stay behind and then jump; 0 = never."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherSunStep(TEXT("palm.Weather.SunStep"), .1f,
    TEXT("By how many degrees the sun turns at least; palm.Weather.SunWait says how often. Every turn has all its shadows drawn anew; larger steps are cheaper and jump more."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherSunWait(TEXT("palm.Weather.SunWait"), 8.f,
    TEXT("Seconds the sun stands still at least while its shadows are in sight, because every turn is a long frame; it catches up with a cut or under a roof. 1 = once a second, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherSunPans(TEXT("palm.Weather.SunPans"), 1,
    TEXT("1 = the sun also turns, four seconds after the last time at the earliest, while the camera turns fast and nobody sees a shadow move; 0 = it does not look at that."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherRushShade(TEXT("palm.Weather.RushShade"), 1.5f,
    TEXT("While the hours fly by after L the sun turns ten times a second and every turn has all its shadows drawn anew: by so many steps they are coarser for those seconds, each step half as fine, 0 to 3. 0 = as fine as ever, and those frames are long, as before."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherSpare(TEXT("palm.Weather.Spare"), 1,
    TEXT("1 = while more than a fifth of the frames come late, half of the rain's streaks and puddles and of the lights on the wet road are left out; 0 = never."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherLamps(TEXT("palm.Weather.PrepareLamps"), 1,
    TEXT("1 = what the cars' beams need of the map's pieces is done under the black of the start; 0 = when the first lamps come up, which jolts. Read at the start."), ECVF_Default);

TAutoConsoleVariable<int32> CVarWeatherRain(TEXT("palm.Weather.Rain"), -1,
    TEXT("1 = it begins to rain now and goes on, 0 = no rain, -1 = a shower every six to ten minutes while the clock runs."), ECVF_Default);
TAutoConsoleVariable<float> CVarWeatherWet(TEXT("palm.Weather.Wet"), -1.f, TEXT("0 to 1 = the ground is so wet, for pictures; below 0 = the rain decides."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherWetWay(TEXT("palm.Weather.WetWay"), 3,
    TEXT("What makes things wet: 1 = the renderer's own multipliers for the roughness and colour of everything (not in Shipping builds), 2 = the roads and walks alone, which get smooth pictures of their own, 3 = the multipliers and darker walks, 0 = the puddles alone."), ECVF_Default);

TAutoConsoleVariable<int32> CVarWeatherGolden(TEXT("palm.Weather.Golden"), 1,
    TEXT("1 = from the first picture on a low golden sun from the side, thin warm fog and more contrast, a red sunset, an afterglow and a blue hour; 2 = the sun lower still; 3 = as 1 with the browner sky it had at first; 0 = the look of the start as it was, and the plainer hours after it."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherHours(TEXT("palm.Weather.Hours"), 1,
    TEXT("1 = the finer hours: a last red minute of the sun, dusks and nights in which faces and streets are seen, a morning whose sun comes from the other side, a warm noon with blue shade, and light that changes by stops; 0 = the hours as they were. It goes with palm.Weather.Golden 1 to 3."), ECVF_Default);
TAutoConsoleVariable<int32> CVarWeatherOneByOne(TEXT("palm.Weather.OneByOne"), 1,
    TEXT("1 = in the dusk every street lamp and sign comes on at a moment of its own; 0 = all of them get brighter together."), ECVF_Default);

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
// The same hours in the clock's own looks. The first and the last are GoldenDeep for palm.Weather.Golden 2 and GoldenPlain for 3.
constexpr FHourKey GoldenKeys[] = {
    {TEXT("Golden"), 17.6, 240.f},
    {TEXT("SunsetGold"), 18.9, 100.f},
    {TEXT("Afterglow"), 19.35, 110.f},
    {TEXT("BlueHour"), 19.8, 120.f},
    {TEXT("NightCity"), 21.5, 300.f},
    {TEXT("NightCity"), 28.8, 90.f},
    {TEXT("FirstRose"), 29.3, 60.f},
    {TEXT("DawnGold"), 30.2, 150.f},
    {TEXT("NoonClear"), 32.5, 240.f},
    {TEXT("NoonClear"), 39.5, 170.f},
    {TEXT("Golden"), 41.6, 0.f}};
// The finer ones. The evening of the start is the same. Every hour the clock or L stops at (Phases) lies on a key or beside one, not half way between two.
constexpr FHourKey FineKeys[] = {
    {TEXT("Golden"), 17.6, 240.f},
    {TEXT("SunsetGold"), 18.9, 50.f},
    {TEXT("LastLight"), 19.12, 55.f},
    {TEXT("Embers"), 19.4, 105.f},
    {TEXT("BlueAir"), 19.85, 115.f},
    {TEXT("MoonNight"), 21.5, 270.f},
    {TEXT("LateNight"), 28.6, 80.f},
    {TEXT("FirstBlue"), 29.2, 55.f},
    {TEXT("FirstSun"), 29.7, 60.f},
    {TEXT("MorningGold"), 30.2, 130.f},
    {TEXT("Forenoon"), 31.8, 100.f},
    {TEXT("NoonSun"), 33.2, 100.f},
    {TEXT("NoonSun"), 38.6, 130.f},
    {TEXT("Afternoon"), 40.6, 100.f},
    {TEXT("Golden"), 41.6, 0.f}};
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

constexpr int32 Finer = 4;       // added to the way of the evening, 1 to 3

TConstArrayView<FHourKey> KeysOf(int32 Way) { return Way & Finer ? TConstArrayView<FHourKey>(FineKeys) : Way > 0 ? TConstArrayView<FHourKey>(GoldenKeys) : TConstArrayView<FHourKey>(Keys); }

const TCHAR* PresetOf(TConstArrayView<FHourKey> Hours, int32 I, int32 Way)
{
    const int32 Evening = Way & ~Finer;
    return Evening >= 2 && (I == 0 || I == Hours.Num() - 1) ? (Evening == 2 ? TEXT("GoldenDeep") : TEXT("GoldenPlain")) : Hours[I].Preset;
}

int32 KeyAt(TConstArrayView<FHourKey> Hours, double Hour)
{
    int32 I = 0;
    while (I + 2 < Hours.Num() && Hour >= Hours[I + 1].Hour) ++I;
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
    NextShower = FMath::FRandRange(300.f, 480.f);
}

void UPalmWeather::Deinitialize()
{
    // These belong to the program and not to the world.
    RushShade(false);
    for (int32 I = 0; I < UE_ARRAY_COUNT(Multipliers); ++I) Multiply(I, 1.f);
    bBegun = false;
    Super::Deinitialize();
}

int32 UPalmWeather::GoldenWay()
{
    const int32 Way = FMath::Clamp(CVarWeatherGolden.GetValueOnGameThread(), 0, 3);
    if (Way == 0) return 0;
    if (Golden < 0)
    {
        const auto All = [](TConstArrayView<FHourKey> Hours) { for (const FHourKey& Each : Hours) if (!FPalmBeachLook::Knows(Each.Preset)) return false; return true; };
        Golden = All(GoldenKeys) ? 1 : 0;
        bFine = Golden == 1 && All(FineKeys);
    }
    if (Golden == 0) return 0;
    return (Way == 1 || FPalmBeachLook::Knows(Way == 2 ? TEXT("GoldenDeep") : TEXT("GoldenPlain")) ? Way : 1) + (bFine && CVarWeatherHours.GetValueOnGameThread() != 0 ? Finer : 0);
}

void UPalmWeather::Prepare(UWorld& World)
{
    bPrepared = true;
    const double From = FPlatformTime::Seconds();
    if (CVarWeatherLamps.GetValueOnGameThread() != 0) UPalmCarLamps::Prepare(World);
    const double Lamps = FPlatformTime::Seconds();
    if (UPalmRain* Drops = World.GetSubsystem<UPalmRain>()) Drops->Prepare(World);
    if (UPalmWetGlow* Streaks = World.GetSubsystem<UPalmWetGlow>()) Streaks->Prepare(World);
    if (UPalmSkyGlow* Glow = World.GetSubsystem<UPalmSkyGlow>()) Glow->Prepare(World);
    PalmCity::Did(TEXT("weather prepared"));
    const int32 Way = GoldenWay();
    float Day = 0.f;
    for (const FHourKey& Each : KeysOf(Way)) Day += Each.Seconds;
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER golden=%d wanted=%d hours=%d keys=%d day_s=%.0f"), Way & ~Finer, CVarWeatherGolden.GetValueOnGameThread(), Way & Finer ? 1 : 0, KeysOf(Way).Num(), Day);
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER start hour=%.2f clock=%d playtest=%d covered=%d ms=%.1f lamps_ms=%.1f"), At, CVarWeatherClock.GetValueOnGameThread(), bPlaytest ? 1 : 0,
        UPalmMapStage::Cover(&World) > 0.f ? 1 : 0, (FPlatformTime::Seconds() - From) * 1000., (Lamps - From) * 1000.);
}

void UPalmWeather::Hasten(bool bFast)
{
    Multiply(2, bFast ? .125f : 1.f);
    Multiply(3, bFast ? .125f : 1.f);
    Multiply(4, bFast ? 8.f : 1.f);
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER hasty_light=%d"), bFast ? 1 : 0);
}

// The engine has a number of its own for the shadows of a sun that moves, and goes back from it by itself, bit by bit, once the sun stands.
void UPalmWeather::RushShade(bool bOn)
{
    static FPalmEngineSetting Moving{TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving")};
    static bool bIs = false;
    const float Steps = bOn ? FMath::Clamp(CVarWeatherRushShade.GetValueOnGameThread(), 0.f, 3.f) : 0.f;
    if (bIs == (Steps > 0.f)) return;
    bIs = !bIs;
    const IConsoleVariable* const Still = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.ResolutionLodBiasDirectional"));
    Moving.Put(bIs ? *FString::SanitizeFloat((Still ? Still->GetFloat() : 0.f) + Steps) : nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUSHSHADE on=%d bias=%s"), bIs ? 1 : 0, *Moving.Has());
}

void UPalmWeather::LetGo(UWorld& World, const TCHAR* Why)
{
    RushShade(false);
    Soak(World, 0.f);
    if (HastyLeft > 0.f) { HastyLeft = 0.f; Hasten(false); }
    if (UPalmRain* Drops = World.GetSubsystem<UPalmRain>()) Drops->Hide();
    if (UPalmWetGlow* Streaks = World.GetSubsystem<UPalmWetGlow>()) Streaks->Hide();
    if (UPalmSkyGlow* Glow = World.GetSubsystem<UPalmSkyGlow>()) Glow->Hide();
    Flash = FlashShown = 0.f;
    WayShown = 0;
    Sky = ESky::Dry;
    RainAsked = -1;
    TraceShown = -1.f;
    // The look that was mixed goes; the evening's own comes back as it was laid on at the start.
    const bool bAnew = bMoved && FPalmBeachLook::Follows(&World) && FPalmBeachLook::Settle(World);
    bActive = bMoved = false;
    At = DayFrom;
    RushLeft = Tail = Held = Cloud = Rain = Wet = 0.f;
    Phase = -1;
    UPalmCarLamps::SetDark(World, -1.f);
    FPalmCityState& City = PalmCity::Write(&World);
    City.bWeather = City.bRoof = false;
    City.HourName = nullptr;
    City.Hour = float(DayFrom);
    City.Rain = City.Wet = City.Cloud = City.Darkness = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER off why=%s laid_anew=%d"), Why, bAnew ? 1 : 0);
}

void UPalmWeather::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    const double Seconds = FPlatformTime::Seconds();
    const float FrameMs = LastSeconds > 0. ? float((Seconds - LastSeconds) * 1000.) : 0.f;
    LastSeconds = Seconds;
    Clocked(FrameMs);

    const bool bOn = CVarWeather.GetValueOnGameThread() != 0;
    if (!bOn || !FPalmBeachLook::Follows(World))
    {
        if (bActive) LetGo(*World, bOn ? TEXT("another look is on") : TEXT("palm.Weather 0"));
        return;
    }
    if (!bPrepared) Prepare(*World);
    bActive = true;
    const int32 Way = GoldenWay();

    const bool bPaused = World->IsPaused();
    const float Dt = bPaused ? FMath::Min(float(FApp::GetDeltaTime()), .1f) : DeltaTime;
    const int32 Clock = CVarWeatherClock.GetValueOnGameThread();
    const bool bClockRuns = Clock > 0 || (Clock < 0 && !bPlaytest && Held > QuietStart);
    const bool bFilm = Clock > 0 && CVarWeatherSpeed.GetValueOnGameThread() >= 5.f && CVarWeatherHasty.GetValueOnGameThread() != 0, bWasHasty = HastyLeft > 0.f;
    HastyLeft = bFilm ? 4.f : FMath::Max(0.f, HastyLeft - Dt);
    if (bWasHasty != (HastyLeft > 0.f)) Hasten(!bWasHasty);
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
    else
    {
        Tail = FMath::Max(0.f, Tail - Dt);      // the lamps are not all through when the hours stand, and the pause must not leave them so
        if (UPalmMapStage::Cover(World) <= 0.f && !bPaused) Held += Dt;
        if (bClockRuns && !bPaused)
        {
            const TConstArrayView<FHourKey> Hours = KeysOf(Way);
            const int32 I = KeyAt(Hours, At);
            At += (Hours[I + 1].Hour - Hours[I].Hour) / Hours[I].Seconds * FMath::Clamp(CVarWeatherSpeed.GetValueOnGameThread(), 0.f, 100.f) * Dt;
        }
    }
    if (At >= DayTo && RushLeft <= 0.f) At -= DayTo - DayFrom;
    RushShade(RushLeft > 0.f || Tail > 0.f);

    if (!bPaused) Brew(*World, Dt, bClockRuns);

    // Until something differs from the evening of the start, nothing at all is touched.
    if (bMoved || At > DayFrom || Cloud > 0.f || Way > 0)
    {
        Unshown += Dt;
        const bool bOther = Way != WayShown, bFlash = Flash > 0.f || FlashShown > 0.f;       // the other evening is there at once, the first time under the start's black
        if (bOther || bFlash || RushLeft > 0.f || Tail > 0.f || ++Ticks % 3 == 0) Show(*World, Unshown, bOther);
        if (const int32 Turns = FPalmBeachLook::SunTurns(World); Turns != TurnsSeen)
        {
            TurnsSeen = Turns;
            if (!bOther && RushLeft <= 0.f && Tail <= 0.f) { TurnWatch = 4; TurnMost = 0.f; }
        }
    }
    if (UPalmSkyGlow* Glow = World->GetSubsystem<UPalmSkyGlow>()) Glow->Step(*World);
    Tell(*World);
}

void UPalmWeather::Clocked(float FrameMs)
{
    if (TurnWatch <= 0) { UsualMs = UsualMs <= 0.f ? FrameMs : FMath::Lerp(UsualMs, FrameMs, .02f); return; }
    TurnMost = FMath::Max(TurnMost, FrameMs);
    if (--TurnWatch > 0) return;
    ++TurnsTimed;
    TurnSum += TurnMost;
    TurnWorst = FMath::Max(TurnWorst, TurnMost);
}

// Late frames for a second: half of the rain goes. It comes back after some seconds without any, and every time it had to go again it waits twice as long.
void UPalmWeather::Thrift(UWorld& World, float DeltaTime)
{
    const float Late = PalmCity::Now(&World).Late;
    const bool bMay = CVarWeatherSpare.GetValueOnGameThread() != 0;
    LateFor = Late > .2f ? LateFor + DeltaTime : 0.f;
    CalmFor = Late < .08f ? CalmFor + DeltaTime : 0.f;
    const bool bWas = bSpare;
    if (!bSpare && bMay && LateFor > 1.f && (Rain > 0.f || Wet > 0.f)) bSpare = true;
    else if (bSpare && (!bMay || CalmFor > SpareFor))
    {
        bSpare = false;
        SpareFor = FMath::Min(SpareFor * 2.f, 120.f);
    }
    if (bSpare == bWas) return;
    if (UPalmRain* Drops = World.GetSubsystem<UPalmRain>()) Drops->Spare(bSpare);
    if (UPalmWetGlow* Streaks = World.GetSubsystem<UPalmWetGlow>()) Streaks->Spare(bSpare);
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER spare=%d late=%.2f rain=%.2f wet=%.2f"), bSpare ? 1 : 0, Late, Rain, Wet);
}

// The clouds, the shower and the ground that dries.
void UPalmWeather::Brew(UWorld& World, float DeltaTime, bool bClockRuns)
{
    const int32 Asked = FMath::Clamp(CVarWeatherRain.GetValueOnGameThread(), -1, 1);
    const ESky Was = Sky;
    if (Asked != RainAsked)
    {
        RainAsked = Asked;
        if (Asked == 1 && Sky != ESky::Raining) { Sky = ESky::Gathering; SkyLeft = 3.f; }
        if (Asked != 1 && Sky != ESky::Dry) { Sky = ESky::Easing; SkyLeft = 15.f; }
    }
    if (Asked < 0 && Sky == ESky::Dry && bClockRuns && (NextShower -= DeltaTime) <= 0.f) { Sky = ESky::Gathering; SkyLeft = 25.f; }
    if (Sky != ESky::Dry && !(Sky == ESky::Raining && Asked == 1) && (SkyLeft -= DeltaTime) <= 0.f)
        switch (Sky)
        {
        case ESky::Gathering: Sky = ESky::Raining; SkyLeft = FMath::FRandRange(70.f, 130.f); break;
        case ESky::Raining: Sky = ESky::Easing; SkyLeft = 15.f; break;
        default: Sky = ESky::Dry; NextShower = FMath::FRandRange(360.f, 600.f); break;
        }
    if (Sky != Was)
    {
        static const TCHAR* const Names[] = {TEXT("dry"), TEXT("gathering"), TEXT("raining"), TEXT("easing")};
        UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER sky=%s was=%s asked=%d cloud=%.2f wet=%.2f"), Names[int32(Sky)], Names[int32(Was)], Asked, Cloud, Wet);
    }
    const bool bCloudy = Sky != ESky::Dry;
    Cloud = FMath::FInterpConstantTo(Cloud, bCloudy ? 1.f : 0.f, DeltaTime, bCloudy ? (Asked == 1 ? 1.f / 5.f : 1.f / 25.f) : 1.f / 30.f);
    Rain = FMath::FInterpConstantTo(Rain, Sky == ESky::Raining ? 1.f : 0.f, DeltaTime, Sky == ESky::Raining ? 1.f / 8.f : 1.f / 15.f);
    Wet = FMath::Clamp(Wet + DeltaTime * (Rain > .1f ? Rain / 20.f : -1.f / 100.f), 0.f, 1.f);
    if (const float Set = CVarWeatherWet.GetValueOnGameThread(); Set >= 0.f) Wet = FMath::Min(Set, 1.f);

    Thrift(World, DeltaTime);
    UPalmRain* const Drops = World.GetSubsystem<UPalmRain>();
    if (Drops) Drops->Step(World, Rain, Wet, PalmCity::Dark(&World), DeltaTime);
    UPalmSkyGlow* const Glow = World.GetSubsystem<UPalmSkyGlow>();
    Flash = Glow ? Glow->Storm(World, Rain, PalmCity::Dark(&World), DeltaTime) : 0.f;
    PalmCity::Write(&World).bRoof = Drops && Drops->UnderRoof();
    const float Outside = Drops ? 1.f - Drops->InsideShare() : 1.f;
    Soak(World, Wet * Outside);
    if (UPalmWetGlow* Streaks = World.GetSubsystem<UPalmWetGlow>()) Streaks->Step(World, Wet * Outside, PalmCity::Dark(&World), DeltaTime);
}

void UPalmWeather::Multiply(int32 Which, float Share)
{
    FMultiplier& M = Multipliers[Which];
    const bool bOwn = FMath::Abs(Share - 1.f) < .005f;
    if (bOwn && M.Shown < 0.f) return;              // never touched
    IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(M.Name);
    if (!Var) return;
    if (M.Shown < 0.f) M.Was = Var->GetFloat();
    const float Goal = bOwn ? M.Was : M.Was * Share;
    if (FMath::Abs(Goal - M.Shown) >= .01f || (bOwn && M.Shown != Goal)) { M.Shown = Goal; Var->Set(Goal, ECVF_SetByConsole); }
    if (bOwn) M.Shown = -1.f;
}

void UPalmWeather::Soak(UWorld& World, float Share)
{
    if (Share <= 0.f && SoakShown <= 0.f) return;
    SoakShown = Share;
    const int32 Way = CVarWeatherWetWay.GetValueOnGameThread();
    const float All = (Way & 1) ? Share : 0.f;
    Multiply(0, FMath::Lerp(1.f, .45f, All));
    Multiply(1, FMath::Lerp(1.f, .78f, All));       // a wet street is darker, and its lights are longer
    FPalmBeachLook::Wet(World, Share, (Way & 2) != 0);
    FPalmBeachLook::Smooth(World, Way == 2 ? Share : 0.f);      // with the multipliers on top the road would be a mirror
    // What is smoother has more reflections traced for it. Leave the rougher half of them out while it is wet.
    static const TCHAR* const Trace = TEXT("r.Lumen.Reflections.MaxRoughnessToTrace");
    if (!FPalmBeachLook::Follows(&World)) { TraceShown = -1.f; return; }        // another look has its own
    if (TraceShown < 0.f)
    {
        const IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(Trace);
        if (!Var) return;
        TraceShown = TraceWas = Var->GetFloat();
    }
    const float Goal = Share <= 0.f ? TraceWas : FMath::Lerp(TraceWas, FMath::Min(TraceWas, .35f), (Way & 3) ? Share : 0.f);
    if (FMath::Abs(Goal - TraceShown) < .05f && !(Share <= 0.f && Goal != TraceShown)) return;
    TraceShown = Goal;
    FPalmBeachLook::Console(World, Trace, FString::SanitizeFloat(Goal));
}

void UPalmWeather::Show(UWorld& World, float DeltaTime, bool bAtOnce)
{
    FPalmLookMods Mods;
    Mods.Cloud = Cloud;
    // Hours that run for a film, too, must not turn the sun once a second only: its shadows would jump.
    Mods.bRush = RushLeft > 0.f || Tail > 0.f || (CVarWeatherSpeed.GetValueOnGameThread() >= 5.f && CVarWeatherClock.GetValueOnGameThread() > 0);
    Mods.bGentle = HastyLeft > 0.f;
    Mods.bNow = bAtOnce;
    Mods.bRoof = PalmCity::Now(&World).bRoof;
    Mods.SunStep = FMath::Clamp(CVarWeatherSunStep.GetValueOnGameThread(), .02f, 10.f) * (PalmCity::Now(&World).Late > .2f ? 2.f : 1.f);
    Mods.SunWait = FMath::Clamp(CVarWeatherSunWait.GetValueOnGameThread(), .1f, 60.f);
    Mods.bPanHides = CVarWeatherSunPans.GetValueOnGameThread() != 0;
    Mods.Flash = FlashShown = Flash;
    Mods.bOneByOne = CVarWeatherOneByOne.GetValueOnGameThread() != 0;
    const int32 Way = WayShown = GoldenWay();
    Mods.bGolden = Way > 0;
    Mods.bHours = (Way & Finer) != 0;
    // The sun of the finer hours goes a longer way. A little rarer, it turns as often in a day as before.
    if (Mods.bHours) Mods.SunWait *= 1.25f;
    Mods.bVeil = Mods.bHours && UPalmSkyGlow::Paints(&World);
    if (bAtOnce) UPalmEye::Blink(&World);
    const TConstArrayView<FHourKey> Hours = KeysOf(Way);
    const double Hour = OneDay(At);
    const int32 I = KeyAt(Hours, Hour);
    const double Share = (Hour - Hours[I].Hour) / (Hours[I + 1].Hour - Hours[I].Hour);
    if (FPalmBeachLook::Blend(World, PresetOf(Hours, I, Way), PresetOf(Hours, I + 1, Way), float(FMath::Clamp(Share, 0., 1.)), Mods, DeltaTime)) bMoved = true;
    Unshown = 0.f;
}

void UPalmWeather::Tell(UWorld& World)
{
    const float Dark = bMoved ? FMath::Clamp(1.f - FPalmBeachLook::Daylight(&World), 0.f, 1.f) : 0.f;
    const int32 Now = PhaseAt(At);
    FPalmCityState& City = PalmCity::Write(&World);
    City.bWeather = true;
    City.Hour = float(FMath::Fmod(At, 24.));
    City.HourName = Phases[Now].Label;
    City.Darkness = Dark;
    City.Rain = Rain;
    City.Wet = Wet;
    City.Cloud = Cloud;
    UPalmCarLamps::SetDark(World, FMath::Max(Dark, Cloud * .6f));       // in the rain they drive with their lamps on
    if (Now == Phase) return;
    if (Phase >= 0) UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER phase=%s hour=%.2f dark=%.2f"), Phases[Now].Name, City.Hour, Dark);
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
        Self->WayShown = 0;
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
            // Its first hours are not yet what the name promises: a dawn that has only begun is still a night.
            if (!Name.Equals(Phases[PhaseAt(Self->At)].Name, ESearchCase::IgnoreCase) || Self->RushLeft > 0.f || Each.Middle - OneDay(Self->At) > .3) Self->Hurry(Each.Middle);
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
    Self->TurnsSeen = FPalmBeachLook::SunTurns(&World);     // the count of what the turns cost begins anew
    Self->TurnWatch = Self->TurnsTimed = 0;
    Self->TurnSum = Self->TurnWorst = Self->UsualMs = 0.f;
    PalmCity::Did(TEXT("hour set"));
    UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER set %s"), *Status(&World));
    return true;
}

FString UPalmWeather::Status(const UWorld* World)
{
    const UPalmWeather* const Self = World ? World->GetSubsystem<UPalmWeather>() : nullptr;
    if (!Self || !Self->bBegun) return TEXT("this map has no weather");
    const UPalmRain* const Drops = World->GetSubsystem<UPalmRain>();
    const UPalmWetGlow* const Streaks = World->GetSubsystem<UPalmWetGlow>();
    const UPalmSkyGlow* const Glow = World->GetSubsystem<UPalmSkyGlow>();
    return FString::Printf(TEXT("golden=%d hours=%d sky: %s on=%d active=%d hour=%.2f phase=%s rush=%.1f held=%.0f cloud=%.2f rain=%.2f wet=%.2f sun_turns=%d turn_ms=%.1f turn_worst_ms=%.1f usual_ms=%.1f spare=%d %s drops: %s %s"), Self->WayShown & ~Finer, Self->WayShown & Finer ? 1 : 0, Glow ? *Glow->Status() : TEXT("none"), CVarWeather.GetValueOnGameThread(), Self->bActive ? 1 : 0,
        FMath::Fmod(Self->At, 24.), Phases[PhaseAt(Self->At)].Name, Self->RushLeft, Self->Held, Self->Cloud, Self->Rain, Self->Wet, Self->TurnsTimed, Self->TurnSum / FMath::Max(Self->TurnsTimed, 1), Self->TurnWorst, Self->UsualMs, Self->bSpare ? 1 : 0,
        *FPalmBeachLook::BlendStatus(World), Drops ? *Drops->Status() : TEXT("none"), Streaks ? *Streaks->Status() : TEXT(""));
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
static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherStrike(TEXT("palm.Weather.Strike"), TEXT("palm.Weather.Strike: one bolt of lightning now, in front of the camera."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        // Only the running weather takes a bolt off the sky again.
        UPalmSkyGlow* Glow = World && CVarWeather.GetValueOnGameThread() != 0 && FPalmBeachLook::Follows(World) ? World->GetSubsystem<UPalmSkyGlow>() : nullptr;
        if (Glow) Glow->Strike(*World);
        else UE_LOG(LogTemp, Display, TEXT("PALM_WEATHER strike: not while palm.Weather is 0 or the map shows another look"));
    }));
static FAutoConsoleCommandWithWorldAndArgs GPalmWeatherLook(TEXT("palm.Weather.Look"),
    TEXT("palm.Weather.Look <preset> <Key> <value>: one number of a preset the clock goes through (Golden, SunsetGold, LastLight, Embers, BlueAir, MoonNight, LateNight, FirstBlue, FirstSun, MorningGold, Forenoon, NoonSun, Afternoon; with palm.Weather.Hours 0 Afterglow, BlueHour, NightCity, FirstRose, DawnGold, NoonClear), until the game ends. No file is written."),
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
