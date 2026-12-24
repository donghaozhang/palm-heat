#include "PalmUploads.h"

#include "Containers/Ticker.h"
#include "DynamicRHI.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/CoreDelegates.h"
#include "RHICommandList.h"
#include "RHIResources.h"
#include "RenderingThread.h"

#if PLATFORM_MAC
#include <objc/message.h>
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPalmUploads, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarRoom(TEXT("palm.Uploads.Room"), -1, TEXT("How many blocks of graphics memory, of half a gigabyte each, may be set aside one after the other so that a Mac finds a free piece at once. 0: none, as the engine does it. -1: by the memory of the computer."));
TAutoConsoleVariable<float> CVarSlow(TEXT("palm.Uploads.Slow"), 12.f, TEXT("From how many microseconds on finding a piece of graphics memory counts as slow."));

constexpr uint32 Half = 256u << 20;         // two of these fill one of the blocks the engine asks the system for, to the last byte
constexpr int32 Apart = 4;                  // frames from one look to the next
constexpr int32 Sure = 5;                   // slow this many times in a row
constexpr int32 Settle = 10;                // looks that do not count yet: what is let go comes back only when the graphics chip has done with it

using FList = FRHICommandListImmediate;

// All of this is the rendering thread's.
FBufferRHIRef Upper;                        // the upper half of the newest block, as long as it is kept for later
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

/** Bytes the graphics chip has given to this game: jumps by a whole block when the engine asks for one. */
uint64 InUse()
{
#if PLATFORM_MAC
    return reinterpret_cast<uint64 (*)(void*, SEL)>(objc_msgSend)(GDynamicRHI->RHIGetNativeDevice(), sel_registerName("currentAllocatedSize"));
#else
    return 0;
#endif
}

/** Has the engine ask for a new block and fills it with two halves. The lower one goes back at once, the upper one is kept. What comes back
 *  goes to the front of the list if nothing behind it in its block is free, so the lower half has to be the first of the two. */
bool Round(FList& RHICmdList)
{
    TArray<FBufferRHIRef> Old;              // found room in a block that was there: these go back to where they came from
    for (int32 Try = 0; Try < 16; ++Try)
    {
        const uint64 Was = InUse();
        FBufferRHIRef Lower = Cut(RHICmdList, Half);
        if (InUse() >= Was + Half)
        {
            Upper = Cut(RHICmdList, Half);
            return true;
        }
        Old.Add(MoveTemp(Lower));
    }
    return false;
}

void Turn(FList& RHICmdList, float SlowAt, int32 Most)
{
    if (!Upper.IsValid() && Rounds >= Most) return;
    // Only large pieces walk past the crumbs. The time for a small one is mostly the wait for another thread.
    const double Took = Find(RHICmdList, 1u << 20);
    Slow = Took > SlowAt ? Slow + 1 : 0;
    if (Rounds > 0 && Slow < Sure) return;

    Slow = -Settle;
    const bool bHalf = Upper.IsValid();
    bool bNew = false;
    if (bHalf) Upper.SafeRelease();
    else
    {
        ++Rounds;
        bNew = Round(RHICmdList);
    }
    UE_LOG(LogPalmUploads, Display, TEXT("PALM_UPLOADS find_us=%.1f next=%s blocks=%d of %d in_use_mb=%llu"), Took,
        bHalf ? TEXT("half") : bNew ? TEXT("block") : TEXT("none"), Rounds, Most, InUse() >> 20);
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
    if (bOn || !FApp::CanEverRender() || RHIGetInterfaceType() != ERHIInterfaceType::Metal || Blocks() == 0) return;
    bOn = true;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Frame = 0](float) mutable
    {
        if (++Frame % Apart) return true;
        ENQUEUE_RENDER_COMMAND(PalmUploadsTurn)([SlowAt = CVarSlow.GetValueOnGameThread(), Most = Blocks()](FList& RHICmdList) { Turn(RHICmdList, SlowAt, Most); });
        return true;
    }));
    FCoreDelegates::OnPreExit.AddLambda([]
    {
        ENQUEUE_RENDER_COMMAND(PalmUploadsDrop)([](FList&) { Upper.SafeRelease(); });
    });
#endif
}
