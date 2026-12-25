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
// The engine asks for them at 30 on a Mac, a step below what any program gets (31), and the system lowers whoever works hard: at work they stood between 9
// and 15, the thread of the picture at 27 where it had asked for 47. So anything else that was busy, a browser or a download, came first, and the picture
// waited. Measured with a small program that hands out the same work sixty times a second, on this machine while others kept it busy: 96 of 1,800 frames
// took more than 8 ms where 5 are usual, the longest 67. With the workers at 37 none did, the longest 7. palm.Workers.Keen 0 is as before.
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
#include <mach/mach.h>
#include <pthread.h>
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

/** Whoever a frame waits for keeps the priority it was given; or, not held, is lowered while it works, as the system does with every thread. */
void Hold(bool bHeld)
{
#if PLATFORM_MAC
    thread_act_array_t All = nullptr;
    mach_msg_type_number_t Count = 0;
    if (task_threads(mach_task_self(), &All, &Count) != KERN_SUCCESS) return;
    int32 Workers = 0, Picture = 0;
    for (mach_msg_type_number_t I = 0; I < Count; ++I)
    {
        char Name[64] = {};
        if (pthread_t Thread = pthread_from_mach_thread_np(All[I]); Thread && pthread_getname_np(Thread, Name, sizeof(Name)) == 0)
        {
            const FString Is(ANSI_TO_TCHAR(Name));
            const bool bWorker = Is.StartsWith(TEXT("Foreground Worker")) || Is.StartsWith(TEXT("Background Worker"));
            sched_param Now = {};
            int Policy = 0;
            if ((bWorker || Is.StartsWith(TEXT("RenderThread")) || Is == TEXT("RHIThread")) && pthread_getschedparam(Thread, &Policy, &Now) == 0
                && pthread_setschedparam(Thread, bHeld ? SCHED_RR : SCHED_OTHER, &Now) == 0) ++(bWorker ? Workers : Picture);
        }
        mach_port_deallocate(mach_task_self(), All[I]);
    }
    vm_deallocate(mach_task_self(), vm_address_t(All), Count * sizeof(thread_act_t));
    UE_LOG(LogTemp, Display, TEXT("PALM_WORKERS keen=%d workers=%d picture=%d (threads that %s the priority they were given)"), bHeld ? 1 : 0, Workers, Picture, bHeld ? TEXT("keep") : TEXT("may lose"));
#endif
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
    UE_LOG(LogTemp, Display, TEXT("PALM_WORKERS now=%d was=%d cores=%d why=%s"), int32(Scheduler.GetNumWorkers()), Was, FPlatformMisc::NumberOfCores(), Why);
}

FAutoConsoleVariableRef CVarKeen(TEXT("palm.Workers.Keen"), KeenWanted, TEXT("1 = on a Mac the threads that share the work of a frame come before those of other programs, and none that the picture waits for is lowered while it works. 0 = as before. At the start: -PalmWorkersKeen=0."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*)
    {
        if (!GIsRunning || bKeen == Keen()) return;
        FlushRenderingCommands();
        Start(int32(LowLevelTasks::FScheduler::Get().GetNumWorkers()), TEXT("keen"));
        Hold(bKeen);
    }));

FAutoConsoleCommand Try(TEXT("palm.Workers"), TEXT("For tests: how many threads share the work of a frame, 3 to 32. Without a number: as many as the game starts with."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        FlushRenderingCommands();       // nothing of the picture is under way while they change
        Start(Args.Num() ? FCString::Atoi(*Args[0]) : Usual(), TEXT("asked"));
        if (bKeen) Hold(true);
    }));

#if IS_MONOLITHIC && !IS_PROGRAM
FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::TaskGraphSystemReady, []
{
    int32 Asked = 0;
    const bool bAsked = FParse::Value(FCommandLine::Get(), TEXT("-PalmWorkers="), Asked) && Asked > 0;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmWorkersKeen="), KeenWanted);
    Start(bAsked ? Asked : Usual(), bAsked ? TEXT("command line") : TEXT("start"));
});
FDelayedAutoRegisterHelper Settle(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (bKeen) Hold(true); });      // the threads of the picture are there by now
#endif
}
