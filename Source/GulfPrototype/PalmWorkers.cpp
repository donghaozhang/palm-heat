// How many threads share the work of a frame. No header: nothing else needs to know.
//
// On a Mac the engine starts a packaged game with four of them, however many cores the machine has (MaxGameThreads in GenericPlatformMisc.cpp). The
// editor starts one for nearly every core. Here it is the number of fast cores without two: eight on an M4 Pro.
//
// Measured there, the same round with four and with eight: the game thread needs up to 1.2 ms less a frame, and 4 ms less in the five seconds of a big
// explosion. The picture comes no sooner where everybody waits for the graphics card, and that is nearly everywhere: the average stays what it was.
// Ten and thirteen were no better than eight.
//
// They are started again, more of them, as soon as the engine has started its own: there is no work for them yet, so nothing can be waiting for them.
// -PalmWorkers=4 -PalmWorkersKeen=0 leaves it as the engine does it. palm.Workers tries another number while the game runs, to compare them in one place.
//
// The engine asks for them at 30 on a Mac, one step below what every ordinary program gets (31). So whatever else was busy, a browser or a download, came
// first, and the picture waited for its workers. Measured on an M4 Pro with a small program that hands out the same work sixty times a second, while others
// computed at 31: 5.1 ms a frame when none did; with four of them 6.5, the longest 10; with ten of them 14, the longest 61. At 37 it was 5.5 at most on
// average, and none took more than 7. Keeping the system from lowering whoever works hard (SCHED_RR) added nothing.
// The threads of the game, of the picture and of the graphics card ask for 45 and more, they are not in it. palm.Workers.Keen 0 is as before.
// A run in fixed steps is a film being made: nobody waits for its frames, and it leaves the machine to the others.

#include "Async/Fundamental/Scheduler.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformAffinity.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"
#include "RenderingThread.h"

#if PLATFORM_MAC
#include <sys/sysctl.h>
#endif

namespace PalmWorkers
{
/** The fast cores without two: the game and the picture have a thread each that never rests. Never fewer than the engine would start. */
int32 Usual()
{
    int32 Fast = FPlatformMisc::NumberOfCores();
#if PLATFORM_MAC
    int32 Said = 0;
    size_t Size = sizeof(Said);
    if (sysctlbyname("hw.perflevel0.logicalcpu", &Said, &Size, nullptr, 0) == 0 && Said > 0) Fast = Said;      // not on the older ones: all cores are alike there
#endif
    return FMath::Clamp(Fast - 2, 4, 12);
}

int32 KeenWanted = 1;
bool bKeen = false;             // how the workers there are were started

bool Keen()
{
    static const bool bMac = PLATFORM_MAC != 0, bFilm = FParse::Param(FCommandLine::Get(), TEXT("UseFixedTimeStep")) || FParse::Param(FCommandLine::Get(), TEXT("Benchmark"));
    return bMac && !bFilm && KeenWanted != 0;
}

/** On the game thread only. */
void Start(int32 Wanted, const TCHAR* Why)
{
    LowLevelTasks::FScheduler& Scheduler = LowLevelTasks::FScheduler::Get();
    const int32 Was = int32(Scheduler.GetNumWorkers()), Count = FMath::Clamp(Wanted, 3, 32);
    if (Was == 0 || (Was == Count && bKeen == Keen())) return;       // 0: a run without threads of its own
    constexpr int32 Front = 2;                  // these take only what a frame waits for, the others take everything. The engine divides them like this too
    bKeen = Keen();
    Scheduler.RestartWorkers(Front, Count - Front, FThread::NonForkable, bKeen ? TPri_AboveNormal : FPlatformAffinity::GetTaskThreadPriority(), FPlatformAffinity::GetTaskBPThreadPriority());
    UE_LOG(LogTemp, Display, TEXT("PALM_WORKERS now=%d was=%d cores=%d keen=%d why=%s"), int32(Scheduler.GetNumWorkers()), Was, FPlatformMisc::NumberOfCores(), bKeen ? 1 : 0, Why);
}

FAutoConsoleVariableRef CVarKeen(TEXT("palm.Workers.Keen"), KeenWanted, TEXT("1 = on a Mac the threads that share the work of a frame come before those of ordinary programs. 0 = as before, one step behind them. At the start: -PalmWorkersKeen=0."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*)
    {
        if (!GIsRunning || bKeen == Keen()) return;
        FlushRenderingCommands();
        Start(int32(LowLevelTasks::FScheduler::Get().GetNumWorkers()), TEXT("keen"));
    }));

FAutoConsoleCommand Try(TEXT("palm.Workers"), TEXT("For tests: how many threads share the work of a frame, 3 to 32. Without a number: as many as the game starts with."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        FlushRenderingCommands();       // nothing of the picture is under way while they change
        Start(Args.Num() ? FCString::Atoi(*Args[0]) : Usual(), TEXT("asked"));
    }));

#if IS_MONOLITHIC && !IS_PROGRAM
FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::TaskGraphSystemReady, []
{
    int32 Asked = 0;
    const bool bAsked = FParse::Value(FCommandLine::Get(), TEXT("-PalmWorkers="), Asked) && Asked > 0;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmWorkersKeen="), KeenWanted);
    Start(bAsked ? Asked : Usual(), bAsked ? TEXT("command line") : TEXT("start"));
});
#endif
}
