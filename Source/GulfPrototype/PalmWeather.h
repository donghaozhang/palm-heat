#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmWeather.generated.h"

struct FPalmLookMods;

// The hours of the day. The evening of the start goes on to the sunset, the dusk, the night, the dawn and the day, and round again in 25 minutes,
// without a black picture: PalmMapBeachLook mixes two presets of its ini, this says which two and how much of each. L goes to the next of them in
// four seconds. What it knows (the hour, how dark it is, the rain) stands in PalmCityState for everybody else.
// Showers come every six to ten minutes, make everything wet, and it dries slowly (PalmRain shows the drops).
// palm.Weather 0 gives the look of the start back, and L its old way through the black. In a playtest the clock stands until palm.Weather.Clock 1.
UCLASS()
class GULFPROTOTYPE_API UPalmWeather : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return bBegun && RushLeft + Tail > 0.f; }
    virtual TStatId GetStatId() const override;

    /** The L key: the night, the dawn, the day, the evening. False when the weather has no say, and the key does what it did without it. */
    static bool Next(UWorld& World);
    /** golden, sunset, dusk, night, dawn or day, in four seconds. False as Next; a word it does not know is no hour either. */
    static bool Go(UWorld& World, const FString& Phase);
    /** At once: 0 to 24. */
    static bool SetHour(UWorld& World, float Hour);
    static FString Status(const UWorld* World);

private:
    static UPalmWeather* Of(UWorld& World, bool bTake);     // bTake: lay the evening on again when somebody chose another look by name
    void Hurry(double ToHour);
    void Prepare(UWorld& World);
    void LetGo(UWorld& World, const TCHAR* Why);
    void Show(UWorld& World, float DeltaTime, bool bAtOnce);
    int32 GoldenWay();              // which evening: 0 the look of the start, 1 the golden one, 2 the deeper, 3 the golden one with its first sky, and 4 more with the finer hours; 0 when the ini has none of it
    void Tell(UWorld& World);
    void Brew(UWorld& World, float DeltaTime, bool bClockRuns);
    void Soak(UWorld& World, float Share);

    enum class ESky : uint8 { Dry, Gathering, Raining, Easing };
    ESky Sky = ESky::Dry;
    float SkyLeft = 0.f, NextShower = 0.f;
    float SoakShown = 0.f, TraceShown = -1.f, TraceWas = 0.f;
    int32 RainAsked = -1;
    struct FMultiplier { const TCHAR* Name; float Was; float Shown; };
    FMultiplier Multipliers[5] = {{TEXT("r.Roughness.Max"), -1.f, -1.f}, {TEXT("r.DiffuseColor.Max"), -1.f, -1.f},
        {TEXT("r.LumenScene.DirectLighting.UpdateFactor"), -1.f, -1.f}, {TEXT("r.LumenScene.Radiosity.UpdateFactor"), -1.f, -1.f}, {TEXT("r.Lumen.IrradianceFieldGather.NumProbesToTraceBudget"), -1.f, -1.f}};
    void Multiply(int32 Which, float Share);        // of what the renderer had before; 1 gives it back
    static void RushShade(bool bOn);                // coarser shadows while the sun runs after L
    void Hasten(bool bFast);                        // the light that has bounced keeps up with hours that fly by for a film
    float HastyLeft = 0.f;

    bool bBegun = false, bPrepared = false, bActive = false, bMoved = false, bPlaytest = false;
    double At = 0.;                 // hours, from 17.6 of one day to 17.6 of the next, which is 41.6
    double RushFrom = 0., RushTo = 0., LastSeconds = 0.;
    float RushLeft = 0.f, RushMs = 0.f, Tail = 0.f, Held = 0.f, Unshown = 0.f;
    int32 Ticks = 0, Phase = -1, WayShown = 0, Golden = -1;
    bool bFine = false;             // the ini has the presets of the finer hours
    float Flash = 0.f, FlashShown = 0.f;

    void Thrift(UWorld& World, float DeltaTime);        // half of the rain while the frames come late
    bool bSpare = false;
    float LateFor = 0.f, CalmFor = 0.f, SpareFor = 8.f;

    // What a turn of the sun costs: the longest of the four frames after it, beside what a frame takes otherwise.
    void Clocked(float FrameMs);
    int32 TurnsSeen = 0, TurnWatch = 0, TurnsTimed = 0;
    float TurnMost = 0.f, TurnSum = 0.f, TurnWorst = 0.f, UsualMs = 0.f;

    float Cloud = 0.f, Rain = 0.f, Wet = 0.f;
};
