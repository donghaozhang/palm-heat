#include "PalmClips.h"

#include "AudioDevice.h"
#include "AudioMixerDevice.h"
#include "AudioMixerPlatformNonRealtime.h"
#include "AudioThread.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "PalmFilm.h"
#include "Tasks/Task.h"
#include "Widgets/SWindow.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmClips, Display, All);

namespace
{

int32 GClips = 1, GHigh = 1080, GRate = 30, GRoom = 3000;
float GMegabits = 10.f, GBefore = 9.f;
FAutoConsoleVariableRef CClips(TEXT("palm.Clips"), GClips, TEXT("Films of what happens: 1 keeps the last seconds in memory and writes a small file when something does. 0: off."));
FAutoConsoleVariableRef CHigh(TEXT("palm.Clips.High"), GHigh, TEXT("Lines of the pictures in the films, at most what the window has. A change empties the memory of the last seconds."));
FAutoConsoleVariableRef CRate(TEXT("palm.Clips.Rate"), GRate, TEXT("Pictures a second in the films. A change empties the memory of the last seconds."));
FAutoConsoleVariableRef CMegabits(TEXT("palm.Clips.Megabits"), GMegabits, TEXT("Megabits a second in the films. A change empties the memory of the last seconds."));
FAutoConsoleVariableRef CBefore(TEXT("palm.Clips.Before"), GBefore, TEXT("Seconds a film begins before what it is about."));
FAutoConsoleVariableRef CRoom(TEXT("palm.Clips.Room"), GRoom, TEXT("Megabytes the films may take on the disk; then the oldest go. What the player asked for stays."));

constexpr double Longest = 40.;         // seconds in one file, however much keeps happening
const TCHAR* const Asked = TEXT("kept");

/** The game's own time. It stands still within a frame, and goes evenly where a film is made slower than it is shown (-UseFixedTimeStep). */
double Clock() { return FApp::GetCurrentTime(); }

struct FClips
{
    TUniquePtr<FPalmFilm> Film;
    FPalmFilmLook Made;                 // as it was asked for
    FTSTicker::FDelegateHandle OnTick;
    FDelegateHandle OnFrame, OnExit;
    bool bPlays = false;                // somebody plays: things that happen are filmed
    bool bByName = false;               // a script's own film is running, or was asked for
    FString Name;                       // and has not begun yet
    FString Kept;                       // the file the player asked for, until it is whole
    double Began = 0., Until = 0., Ended = -1.e6, Written = -1.e6;
    double PausedAt = 0.;
    double FrameAt = 0.;

    bool Tick();
    void Frame();
    static void Sweep(const FString& Where, int32 Room);
};
TUniquePtr<FClips> GState;
int32 GLost = 0;

/**
 * Each frame, as soon as it has its time and before anything happens in it.
 *
 * With -NonRealtimeAudio, for a test that nobody is to hear, the engine mixes a thirtieth of a second of sound in every frame, however long the frame was: the
 * sound of a film would run away from its pictures. Here the sound of the frame before is made, as long as that was, beginning with what began in it.
 */
void FClips::Frame()
{
    const double Before = FrameAt, Now = Clock();
    FrameAt = Now;
    if (Film) Film->Frame(Now);
    static const bool bSilent = FParse::Param(FCommandLine::Get(), TEXT("NonRealtimeAudio"));
    const FAudioDeviceHandle Device = bSilent && GEngine ? GEngine->GetMainAudioDevice() : FAudioDeviceHandle();
    if (!Device.IsValid() || !Device->IsNonRealtime()) return;
    if (static bool bOnce = false; !bOnce)
        if (IConsoleVariable* const Every = IConsoleManager::Get().FindConsoleVariable(TEXT("au.nrt.RenderEveryTick"))) { Every->Set(0, ECVF_SetByCode); bOnce = true; }
    if (Before <= 0. || Now <= Before) return;
    FAudioThread::RunCommandOnAudioThread([Device, Before, Long = FMath::Min(Now - Before, 1.)]
    {
        FPalmFilm::SoundFrom(Before);
        static_cast<Audio::FMixerPlatformNonRealtime*>(static_cast<Audio::FMixerDevice*>(Device.GetAudioDevice())->GetAudioMixerPlatform())->RenderAudio(Long);
    });
}

bool FClips::Tick()
{
    UGameViewportClient* Viewport = GEngine ? GEngine->GameViewport : nullptr;
    const TSharedPtr<SWindow> Window = Viewport && !GIsEditor ? Viewport->GetWindow() : nullptr;
    const bool bWant = Window && !IsEngineExitRequested() && ((GClips && bPlays) || bByName);
    FPalmFilmLook Look;
    Look.High = FMath::Clamp(GHigh, 240, 2160); Look.Rate = FMath::Clamp(GRate, 10, 60); Look.Megabits = FMath::Clamp(GMegabits, 1.f, 60.f); Look.Keep = GBefore + 2.f;
    if (Film && !Film->IsBusy() && (!bWant || !Film->Fits() || !(Look == Made)))
    {
        UE_LOG(LogPalmClips, Display, TEXT("PALM_CLIPS off %s"), *Film->Describe());
        Film.Reset();
        Kept.Reset();
    }
    if (!Film && bWant)
    {
        Made = Look;
        Film = FPalmFilm::Make(Window.ToSharedRef(), Look);
        if (!Film) { GClips = 0; bByName = false; UE_LOG(LogPalmClips, Display, TEXT("PALM_CLIPS there is no way to film here")); return true; }
        Ended = Clock();
    }
    if (!Film) return true;
    if (!bWant && Film->IsOpen()) Film->Close();

    // Nobody wants to see the pages of the menu: a film ends there, and the next one begins no earlier than the play goes on. What was before the pause
    // can still be asked for in it.
    const double Now = Clock();
    const UWorld* const World = Viewport ? Viewport->GetWorld() : nullptr;
    const bool bPaused = World && World->IsPaused() && !bByName;
    Film->Rest(bPaused);
    if (!Name.IsEmpty()) { Film->Open(Name, 0.f); Name.Reset(); Began = Now; }
    if (Film->IsOpen() && !bByName && Now >= Until) { Film->Close(); Ended = Now; }
    if (bPaused)
    {
        if (Film->IsOpen()) Film->Close();
        if (PausedAt <= 0.) PausedAt = Now;
        Ended = Now;
    }
    else PausedAt = 0.;
    for (FPalmFilmDone Done; Film->Finished(Done);)
    {
        if (FPaths::IsSamePath(Done.Path, Kept)) Kept.Reset();
        if (!Done.bWell) ++GLost;
        UE_LOG(LogPalmClips, Display, TEXT("PALM_CLIPS %s seconds=%.1f pictures=%d sound=%d mb=%.1f %s"), Done.bWell ? TEXT("wrote") : TEXT("lost"), Done.Seconds, Done.Pictures, Done.bSound ? 1 : 0, Done.Megabytes, *FPaths::GetCleanFilename(Done.Path));
        if (Done.bWell && FPaths::IsSamePath(FPaths::GetPath(Done.Path), PalmClips::Folder()))
        {
            Written = Now;
            UE::Tasks::Launch(UE_SOURCE_LOCATION, [Where = PalmClips::Folder(), Room = GRoom] { Sweep(Where, Room); }, UE::Tasks::ETaskPriority::BackgroundLow);
        }
    }
    return true;
}

/** 2026-12-24_15-02-10_blast.mp4 */
bool IsOurs(const FString& Name)
{
    int32 Digits = 0;
    for (int32 I = 0; I < FMath::Min(19, Name.Len()); ++I) Digits += FChar::IsDigit(Name[I]) ? 1 : 0;
    return Digits == 14 && Name.Len() > 24 && Name[10] == TEXT('_') && Name[19] == TEXT('_');
}

/** Only files with a name of ours, the oldest first; the name begins with the time. Not on the game thread: the disk may be a slow one. */
void FClips::Sweep(const FString& Where, int32 Room)
{
    static FCriticalSection One;
    const FScopeLock Lock(&One);
    TArray<FString> Names;
    IFileManager::Get().FindFiles(Names, *(Where / TEXT("*.part")), true, false);       // what a game that did not get to its end has left
    for (const FString& Each : Names)
        if (const FString Path = Where / Each; IsOurs(Each.RightChop(1)) && IFileManager::Get().GetFileAgeSeconds(*Path) > 3600.) IFileManager::Get().Delete(*Path, false, false, true);
    Names.Reset();
    IFileManager::Get().FindFiles(Names, *(Where / TEXT("*.mp4")), true, false);
    Names.RemoveAll([](const FString& Each) { return !IsOurs(Each); });
    Names.Sort();
    int64 Sum = 0;
    for (const FString& Each : Names) Sum += FMath::Max<int64>(0, IFileManager::Get().FileSize(*(Where / Each)));
    for (int32 At = 0; At < Names.Num() - 1 && Sum > int64(Room) * 1048576; ++At)
    {
        if (Names[At].EndsWith(FString::Printf(TEXT("_%s.mp4"), Asked))) continue;
        const FString Path = Where / Names[At];
        Sum -= FMath::Max<int64>(0, IFileManager::Get().FileSize(*Path));
        IFileManager::Get().Delete(*Path, false, false, true);
    }
}

FAutoConsoleCommand CKeep(TEXT("palm.Clips.Keep"), TEXT("Writes the last seconds of the play to a film."), FConsoleCommandDelegate::CreateLambda([] { PalmClips::Keep(); }));

class FPalmClipsModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        FParse::Value(FCommandLine::Get(), TEXT("-PalmClips="), GClips);
        if (IsRunningCommandlet() || IsRunningDedicatedServer()) return;
        GState = MakeUnique<FClips>();
        GState->OnTick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) { return !GState || GState->Tick(); }));
        GState->OnFrame = FCoreDelegates::OnSamplingInput.AddLambda([] { if (GState) GState->Frame(); });
        // While there is still a graphics processor to give things back to. The film that is open is finished first.
        GState->OnExit = FCoreDelegates::OnPreExit.AddLambda([] { if (GState) { FTSTicker::RemoveTicker(GState->OnTick); FCoreDelegates::OnSamplingInput.Remove(GState->OnFrame); GState->Film.Reset(); } });
    }
    virtual void ShutdownModule() override
    {
        if (GState) { FCoreDelegates::OnPreExit.Remove(GState->OnExit); FCoreDelegates::OnSamplingInput.Remove(GState->OnFrame); FTSTicker::RemoveTicker(GState->OnTick); }
        GState.Reset();
    }
};

}

IMPLEMENT_MODULE(FPalmClipsModule, PalmClips)

namespace PalmClips
{

void Begin()
{
    // A script measures the game or looks at one thing in it; there the films come only when it asks for them, or the command line does.
    int32 Given = 0;
    const bool bScript = FCString::Strifind(FCommandLine::Get(), TEXT("-PalmPlaytest=")) != nullptr;
    if (GState) GState->bPlays = !bScript || (FParse::Value(FCommandLine::Get(), TEXT("-PalmClips="), Given) && Given);
}

void Mark(const TCHAR* What, float After)
{
    if (!GState || !GState->Film || GState->bByName || !GState->bPlays) return;
    FClips& Me = *GState;
    const double Now = Clock();
    if (Me.Film->IsOpen()) { Me.Until = FMath::Min(FMath::Max(Me.Until, Now + After), Me.Began + Longest); return; }
    const FString Path = Folder() / FString::Printf(TEXT("%s_%s.mp4"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d_%H-%M-%S")), What);
    if (FCString::Strcmp(What, Asked) == 0) Me.Kept = Path;
    else { Me.Film->Rest(false); Me.PausedAt = 0.; }        // something happens, so the play goes on: what was before a pause is no part of it
    Me.Film->Open(Path, float(FMath::Clamp(Now - Me.Ended, 0., double(GBefore) + (Me.PausedAt > 0. ? Now - Me.PausedAt : 0.))));        // the last film has shown what was before that
    Me.Began = Now; Me.Until = Now + After;
}

void Keep()
{
    // Not part of whatever is being filmed: a file of its own, under a name that stays.
    if (!GState || !GState->Film || GState->bByName) return;
    if (GState->Film->IsOpen()) { GState->Film->Close(); GState->Ended = -1.e6; }
    GState->Ended = FMath::Min(GState->Ended, (GState->PausedAt > 0. ? GState->PausedAt : Clock()) - GBefore);
    Mark(Asked, 1.f);
}

bool Start(const FString& Path)
{
    if (!GState) return false;
    if (GState->Film && GState->Film->IsOpen()) GState->Film->Close();
    GState->bByName = true; GState->Name = FPaths::ConvertRelativePathToFull(Path);
    return true;
}

void Stop()
{
    if (!GState || !GState->bByName) return;
    if (GState->Film && GState->Film->IsOpen()) GState->Film->Close();
    GState->Name.Reset(); GState->Ended = Clock();
    GState->bByName = false;
}

bool Rests()
{
    if (!GState) return true;
    GState->bPlays = GState->bByName = false;       // the next tick closes what is open, and lets the film go once the last file is done
    GState->Name.Reset();
    return !GState->Film;
}

int32 Lost() { return GLost; }

bool IsBusy() { return GState && GState->Film && GState->Film->IsBusy(); }

void Finish() { if (GState) GState->Film.Reset(); }

bool IsOn() { return GClips != 0 && GState != nullptr; }
void Set(bool bOn) { GClips = bOn ? 1 : 0; }
bool IsKeeping() { return GState && !GState->Kept.IsEmpty(); }
double SinceLast() { return GState ? Clock() - GState->Written : 1.e6; }

FString Folder()
{
    static const FString Where = []
    {
        FString Given;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmClipsOut="), Given)) return FPaths::ConvertRelativePathToFull(Given);
        // The packaged game keeps its settings on the system's disk. Films are large, so they lie beside the app, on whatever disk that is on.
        if (FPlatformProperties::RequiresCookedData())
        {
            const FString Runs = FPaths::ConvertRelativePathToFull(FPlatformProcess::BaseDir());
            const int32 App = Runs.Find(TEXT(".app/"), ESearchCase::IgnoreCase);
            const FString Beside = App == INDEX_NONE ? FString() : FPaths::GetPath(Runs.Left(App + 4)) / TEXT("Palm Heat Clips");
            if (!Beside.IsEmpty() && IFileManager::Get().MakeDirectory(*Beside, true)) return Beside;
        }
        return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Clips"));
    }();
    return Where;
}

}
