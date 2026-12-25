#include "PalmFps.h"

#include "PalmCityState.h"
#include "PalmMap.h"

#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "DynamicResolutionState.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "UObject/UObjectArray.h"
#include "UObject/UObjectGlobals.h"

#if PLATFORM_MAC
#include <objc/message.h>
#endif

namespace
{
TAutoConsoleVariable<int32> CVarFps(TEXT("palm.Fps"), 1, TEXT("The frame meter: 1 = long frames and a summary every 20 seconds go to the log, 0 = nothing is measured."));
TAutoConsoleVariable<int32> CVarFpsShow(TEXT("palm.Fps.Show"), 0, TEXT("1 = frames a second, milliseconds and the share of the picture that is drawn, in the upper right corner."));
TAutoConsoleVariable<float> CVarFpsLong(TEXT("palm.Fps.Long"), 45.f, TEXT("From how many milliseconds on the log says what a frame was busy with."));

constexpr int32 Kept = 240;                 // frames
constexpr int32 LinesASecond = 4;           // of long frames, at most
constexpr double SummaryEvery = 20.;

struct FRow { float Ms = 0.f, Gpu = 0.f, Busy = 0.f; bool bLate = false; };

struct FMeter
{
    FRow Rows[Kept];                        // only the frames that count
    uint64 Count = 0;

    double LastAt = 0.;                     // by the clock on the wall
    uint64 LastMetalMb = 0;
    int32 LastObjects = 0;
    double LongAt = 0., CurtainAt = 0.;

    double LineSecond = 0.;                 // the second the lines below belong to
    int32 LinesInIt = 0, Hidden = 0;

    double GcBegan = 0.;
    int32 GcObjects = 0;

    // Since the last summary.
    double SumFrom = 0., SumMs = 0., SumGpu = 0., SumGame = 0., SumRender = 0.;
    int32 SumFrames = 0, SumLate = 0, SumLong = 0;
    TArray<float> All;                      // for the slowest twentieth

    FString Shown;
    double ShownAt = 0.;
};
FMeter Meter;

float Ms(uint32 Cycles) { return FPlatformTime::ToMilliseconds(Cycles); }

UWorld* GameWorld()
{
    if (GEngine)
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::Game && Context.World()) return Context.World();
    return nullptr;
}

/** Megabytes the graphics chip has given to this game. */
uint64 MetalMb()
{
#if PLATFORM_MAC
    if (!GDynamicRHI || RHIGetInterfaceType() != ERHIInterfaceType::Metal) return 0;
    void* const Device = GDynamicRHI->RHIGetNativeDevice();
    return Device ? reinterpret_cast<uint64 (*)(void*, SEL)>(objc_msgSend)(Device, sel_registerName("currentAllocatedSize")) >> 20 : 0;
#else
    return 0;
#endif
}

/** Percent of the picture's width and height that is really drawn. */
float Drawn()
{
    static const IConsoleVariable* const Asked = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
    FDynamicResolutionStateInfos Infos;
    GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
    if (Infos.Status == EDynamicResolutionStatus::Enabled) return 100.f * Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction];
    return Asked && Asked->GetFloat() > 0.f ? Asked->GetFloat() : 100.f;
}

/** What was done in the last two frames, by name. The frame before counts too, because the drawing comes a frame later than the game. */
FString Notes()
{
    FString Line;
    for (const PalmCity::FCost& Cost : PalmCity::Costs())
    {
        if (!Cost.Name || Cost.Frame + 2 < GFrameCounter) continue;
        if (!Line.IsEmpty()) Line += TEXT(",");
        Line += Cost.Count > 1 ? FString::Printf(TEXT("%s*%d"), Cost.Name, Cost.Count) : FString(Cost.Name);
    }
    return Line.IsEmpty() ? FString(TEXT("none")) : Line;
}

void Summary(double Now)
{
    FMeter& M = Meter;
    if (M.SumFrames > 0)
    {
        M.All.Sort();
        const float Slow = M.All[FMath::Min(M.All.Num() - 1, int32(M.All.Num() * .95f))];
        const float N = float(M.SumFrames), Mean = float(M.SumMs) / N;
        UE_LOG(LogTemp, Display, TEXT("PALM_FPS fps=%.1f ms=%.1f ms95=%.1f late=%.0f%% long=%d gpu=%.1f game=%.1f render=%.1f share=%.0f tier=%d limit=%.0f metal_mb=%llu fixed=%d"),
            1000.f / FMath::Max(Mean, .01f), Mean, Slow, 100.f * M.SumLate / N, M.SumLong, float(M.SumGpu) / N, float(M.SumGame) / N, float(M.SumRender) / N,
            Drawn(), PalmCity::Now(GameWorld()).Tier, GEngine->GetMaxFPS(), M.LastMetalMb, FApp::UseFixedTimeStep() ? 1 : 0);
    }
    M.SumFrom = Now;
    M.SumMs = M.SumGpu = M.SumGame = M.SumRender = 0.;
    M.SumFrames = M.SumLate = M.SumLong = 0;
    M.All.Reset();
}

bool Tick(float)
{
    FMeter& M = Meter;
    const double Now = FPlatformTime::Seconds();
    UWorld* const World = GameWorld();
    if (!CVarFps.GetValueOnGameThread() || !World || !World->HasBegunPlay())
    {
        if (M.LastAt > 0. && World) PalmCity::Write(World).Late = 0.f;
        M.LastAt = 0.;
        M.Count = 0;
        return true;
    }
    const bool bFirst = M.LastAt <= 0.;
    const float Took = bFirst ? 0.f : float((Now - M.LastAt) * 1000.);
    M.LastAt = Now;
    const uint64 Metal = MetalMb();
    const int32 Objects = GUObjectArray.GetObjectArrayNumMinusAvailable();
    const bool bCurtain = UPalmMapStage::Cover(World) > 0.f, bFixed = FApp::UseFixedTimeStep();
    if (bCurtain || bFirst) M.CurtainAt = Now;
    if (bFirst)
    {
        M.SumFrom = Now;
        M.LongAt = Now;
    }
    else
    {
        // The engine's own times are those of the frame before this one, as is what was done.
        const float Gpu = Ms(RHIGetGPUFrameCycles()), Game = Ms(GGameThreadTime), Render = Ms(GRenderThreadTime);
        const bool bCounts = !bCurtain && !World->IsPaused() && Took < 100.f;
        const bool bLate = Took > PalmFps::Budget() * 1.12f + .3f;
        if (bCounts)
        {
            M.Rows[M.Count++ % Kept] = {Took, Gpu, FMath::Max3(Game, Render, Ms(GRHIThreadTime)), bLate};
            M.SumMs += Took;
            M.SumGpu += Gpu;
            M.SumGame += Game;
            M.SumRender += Render;
            M.SumLate += bLate ? 1 : 0;
            ++M.SumFrames;
            M.All.Add(Took);
        }
        // With a fixed step the picture may take as long as it likes: that is for films, and nobody waits for it.
        if (Took >= CVarFpsLong.GetValueOnGameThread() && !bFixed && !bCurtain)
        {
            ++M.SumLong;
            if (Now - M.LineSecond >= 1.) { M.LineSecond = Now; M.LinesInIt = 0; }
            if (M.LinesInIt < LinesASecond)
            {
                ++M.LinesInIt;
                UE_LOG(LogTemp, Display, TEXT("PALM_FPS long ms=%.1f game=%.1f game_wait=%.1f render=%.1f render_wait=%.1f rhi=%.1f swap=%.1f gpu=%.1f metal_mb=%llu>%llu objects=%d>%d since_long_s=%.2f since_curtain_s=%.1f paused=%d unsaid=%d notes=%s"),
                    Took, Game, Ms(GGameThreadWaitTime), Render, Ms(GRenderThreadWaitTime), Ms(GRHIThreadTime), Ms(GSwapBufferTime), Gpu, M.LastMetalMb, Metal,
                    M.LastObjects, Objects, Now - M.LongAt, Now - M.CurtainAt, World->IsPaused() ? 1 : 0, M.Hidden, *Notes());
                M.Hidden = 0;
            }
            else ++M.Hidden;
            M.LongAt = Now;
        }
    }
    M.LastMetalMb = Metal;
    M.LastObjects = Objects;

    // Whoever asks does less while frames are late. A film made with a fixed step wants everything.
    PalmCity::Write(World).Late = bFixed ? 0.f : PalmFps::Last(FMath::Clamp(FMath::RoundToInt32(1000.f / PalmFps::Budget()), 20, Kept)).Late;
    if (Now - M.SumFrom >= SummaryEvery) Summary(Now);
    return true;
}

void DrawCorner(AHUD* Hud, UCanvas*)
{
    if (!Hud || !CVarFpsShow.GetValueOnGameThread() || !CVarFps.GetValueOnGameThread() || FApp::UseFixedTimeStep() || !GEngine) return;
    const APlayerController* const PC = Hud->GetOwningPlayerController();
    int32 Width = 0, Height = 0;
    if (PC) PC->GetViewportSize(Width, Height);
    if (Height <= 0) return;
    FMeter& M = Meter;
    const double Now = FPlatformTime::Seconds();
    if (Now - M.ShownAt > .5)
    {
        M.ShownAt = Now;
        const PalmFps::FSpan Span = PalmFps::Last(FMath::Clamp(FMath::RoundToInt32(500.f / PalmFps::Budget()), 15, Kept));
        const float Share = Drawn();
        if (Span.Frames) M.Shown = FString::Printf(TEXT("%.0f FPS    %.1f ms    %.0fp"), 1000.f / FMath::Max(Span.Ms, .01f), Span.Ms, Share * .01f * Height);
    }
    if (M.Shown.IsEmpty()) return;
    UFont* const Font = GEngine->GetMediumFont();
    const float Scale = 1.4f * Height / 1080.f;
    float TextWidth = 0.f, TextHeight = 0.f;
    Hud->GetTextSize(M.Shown, TextWidth, TextHeight, Font, Scale);
    const float Edge = 10.f * Scale, X = Width - TextWidth - 3.f * Edge, Y = 2.f * Edge;
    Hud->DrawRect(FLinearColor(0.f, 0.f, 0.f, .55f), X - Edge, Y - .5f * Edge, TextWidth + 2.f * Edge, TextHeight + Edge);
    Hud->DrawText(M.Shown, FLinearColor(.75f, 1.f, .85f), X, Y, Font, Scale);
}

void GcBegins()
{
    if (!CVarFps.GetValueOnGameThread() || !IsInGameThread()) return;
    Meter.GcBegan = FPlatformTime::Seconds();
    Meter.GcObjects = GUObjectArray.GetObjectArrayNumMinusAvailable();
}

void GcEnds()
{
    if (Meter.GcBegan <= 0. || !IsInGameThread()) return;
    const float Took = float((FPlatformTime::Seconds() - Meter.GcBegan) * 1000.);
    Meter.GcBegan = 0.;
    PalmCity::Did(TEXT("gc"));
    UE_LOG(LogTemp, Display, TEXT("PALM_FPS gc ms=%.1f objects=%d>%d"), Took, Meter.GcObjects, GUObjectArray.GetObjectArrayNumMinusAvailable());
}

FDelayedAutoRegisterHelper GPalmFpsStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (!IsRunningGame() || !FApp::CanEverRender()) return;
    Meter.All.Reserve(4096);
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tick));
    FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddStatic(&GcBegins);
    FCoreUObjectDelegates::GetPostGarbageCollect().AddStatic(&GcEnds);
    AHUD::OnHUDPostRender.AddStatic(&DrawCorner);
});
}

PalmFps::FSpan PalmFps::Last(int32 Frames)
{
    const FMeter& M = Meter;
    FSpan Span;
    Span.Frames = int32(FMath::Min<uint64>(uint64(FMath::Clamp(Frames, 0, Kept)), M.Count));
    if (Span.Frames <= 0) return Span;
    TArray<float, TInlineAllocator<Kept>> Gpu, Took, Busy;
    for (int32 I = 1; I <= Span.Frames; ++I)
    {
        const FRow& Row = M.Rows[(M.Count - I) % Kept];
        Span.Ms += Row.Ms;
        Span.Late += Row.bLate ? 1.f : 0.f;
        Gpu.Add(Row.Gpu);
        Took.Add(Row.Ms);
        Busy.Add(Row.Busy);
    }
    Span.Ms /= Span.Frames;
    Span.Late /= Span.Frames;
    Gpu.Sort();
    Span.Gpu = Gpu[Gpu.Num() / 2];
    Busy.Sort();
    Span.Busy = Busy[Busy.Num() / 2];
    Took.Sort();
    const int32 Usual = Took.Num() - Took.Num() / 10;
    for (int32 I = 0; I < Usual; ++I) Span.Steady += Took[I];
    Span.Steady /= Usual;
    return Span;
}

uint64 PalmFps::Counted()
{
    return Meter.Count;
}

float PalmFps::Budget()
{
    const float Limit = GEngine ? GEngine->GetMaxFPS() : 0.f;
    return 1000.f / (Limit > 0.f ? FMath::Clamp(Limit, 15.f, 240.f) : 60.f);
}
