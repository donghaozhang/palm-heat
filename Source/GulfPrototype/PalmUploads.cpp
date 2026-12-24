#include "PalmUploads.h"

#include "Containers/Ticker.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "RHICommandList.h"
#include "RHIResources.h"
#include "RenderingThread.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmUploads, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarRoom(TEXT("palm.Uploads.Room"), -1, TEXT("How many blocks of graphics memory, of half a gigabyte each, may be set aside one after the other so that a Mac finds a free piece at once. 0: none, as the engine does it. -1: by the memory of the computer."));
TAutoConsoleVariable<float> CVarSlow(TEXT("palm.Uploads.Slow"), 12.f, TEXT("From how many microseconds on finding a piece of graphics memory counts as slow."));

constexpr uint32 Half = 256u << 20;         // two of these fill one of the blocks the engine asks the system for, to the last byte
constexpr int32 Apart = 4;                  // frames from one step to the next: the graphics chip has done with it by then
constexpr int32 Sure = 2;                   // slow this many times in a row

using FList = FRHICommandListImmediate;

// All of this is the rendering thread's.
FBufferRHIRef Taken[3], Part;
TArray<TFunction<void(FList&)>> Steps;      // one every few frames, the first one first
int32 Rounds = 0, Slow = 0;

FBufferRHIRef Cut(FList& RHICmdList, uint32 Size)
{
    return RHICmdList.CreateBuffer(FRHIBufferCreateDesc::Create(TEXT("PalmUploads"), Size, 4, EBufferUsageFlags::Static | EBufferUsageFlags::VertexBuffer).DetermineInitialState());
}

/** Microseconds to find a piece of this size: the best of three, as another thread may be at the list too. */
double Find(FList& RHICmdList, uint32 Size)
{
    FBufferRHIRef Made[3];
    double Best = 1.;
    for (FBufferRHIRef& One : Made)
    {
        const double Began = FPlatformTime::Seconds();
        One = Cut(RHICmdList, Size);
        Best = FMath::Min(Best, FPlatformTime::Seconds() - Began);
    }
    return Best * 1.e6;
}

/** Half a block at the front is a lot: half of that is kept for later. */
void KeepPart(FList& RHICmdList)
{
    Part = Cut(RHICmdList, Half / 2);
}

void Round()
{
    ++Rounds;
    Steps = {
        // Together, so that two of the three come to lie side by side and fill a new block: the first may find a place in an old one.
        [](FList& RHICmdList) { for (FBufferRHIRef& One : Taken) One = Cut(RHICmdList, Half); },
        // The outer two go back. The one that is the neighbour of the middle one has nothing free behind it in its block, and goes to the
        // front of the list; the other one goes where it came from. The middle one holds the block until its own turn comes.
        [](FList&) { Taken[0].SafeRelease(); },
        [](FList&) { Taken[2].SafeRelease(); },
        KeepPart };
}

void Turn(FList& RHICmdList, float SlowAt, int32 Most)
{
    if (Steps.Num())
    {
        const TFunction<void(FList&)> Step = MoveTemp(Steps[0]);
        Steps.RemoveAt(0);
        Step(RHICmdList);
        return;
    }

    if (!Part.IsValid() && !Taken[1].IsValid() && Rounds >= Most) return;
    const double Small = Find(RHICmdList, 64u << 10), Large = Find(RHICmdList, 1u << 20);
    Slow = FMath::Max(Small, Large) > SlowAt ? Slow + 1 : 0;
    if (Rounds > 0 && Slow < Sure) return;

    Slow = 0;
    UE_LOG(LogPalmUploads, Display, TEXT("PALM_UPLOADS find_us=%.1f,%.1f next=%s blocks=%d of %d"), Small, Large,
        Part.IsValid() ? TEXT("part") : Taken[1].IsValid() ? TEXT("half") : TEXT("block"), Rounds, Most);
    if (Part.IsValid()) Part.SafeRelease();
    else if (Taken[1].IsValid())
    {
        Taken[1].SafeRelease();
        Steps = { KeepPart };
    }
    else Round();
}

/** A block for every eight gigabytes above sixteen: the game itself and the system take those. */
int32 Blocks()
{
    const int32 Asked = CVarRoom.GetValueOnGameThread();
    return Asked >= 0 ? Asked : FMath::Clamp((int32(FPlatformMemory::GetConstants().TotalPhysicalGB) - 16) / 8, 0, 6);
}

FAutoConsoleCommand ProbeCommand(TEXT("palm.Uploads.Probe"), TEXT("Writes to the log how many microseconds it takes to find graphics memory, by size."), FConsoleCommandDelegate::CreateLambda([]
{
    ENQUEUE_RENDER_COMMAND(PalmUploadsProbe)([](FList& RHICmdList)
    {
        FString Line;
        for (const uint32 Size : { 1u << 10, 16u << 10, 128u << 10, 1u << 20, 4u << 20, 16u << 20 }) Line += FString::Printf(TEXT(" %dKB=%.1f"), Size >> 10, Find(RHICmdList, Size));
        UE_LOG(LogPalmUploads, Display, TEXT("PALM_UPLOADS find_us%s"), *Line);
    });
}));
}

void PalmUploads::MakeRoom()
{
#if PLATFORM_MAC
    static bool bOn = false;
    if (bOn || !FApp::CanEverRender() || Blocks() == 0) return;
    bOn = true;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Frame = 0](float) mutable
    {
        if (++Frame % Apart) return true;
        ENQUEUE_RENDER_COMMAND(PalmUploadsTurn)([SlowAt = CVarSlow.GetValueOnGameThread(), Most = Blocks()](FList& RHICmdList) { Turn(RHICmdList, SlowAt, Most); });
        return true;
    }));
    FCoreDelegates::OnPreExit.AddLambda([]
    {
        ENQUEUE_RENDER_COMMAND(PalmUploadsDrop)([](FList&)
        {
            Steps.Empty();
            Part.SafeRelease();
            for (FBufferRHIRef& One : Taken) One.SafeRelease();
        });
    });
#endif
}
