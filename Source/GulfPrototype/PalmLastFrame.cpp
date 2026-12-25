// The render thread does not begin a frame before the last one is put away. No header: nothing else needs to know.
//
// When the engine is through with a frame, a worker takes its render graph down (FRDGBuilder::FAsyncDeleter), whenever it comes to it. On the way the
// updater of the Nanite materials waits for its tasks, and it finds them in a list that belongs to the scene and not to the frame
// (FMaterialsSceneExtension::TaskHandles): the next frame puts its own tasks there. If the worker is late, the render thread lets go of a task in the very
// moment the worker enters itself as waiting for it. The memory of that task is something else by then, and the worker writes into it.
//
// Seen on 25 December 2026, in a film that was made while other things kept the machine busy: it was the table of the scene culling, made a moment later in
// the same place, and the game ended with "UploadDataProxy == nullptr". Where nothing checks, it goes wrong later and says nothing. It is in the engine,
// 5.9, whatever the project draws.
//
// So the render thread has a look first. Nearly always the worker is done long since, and that costs nothing; if not, the render thread helps, or waits for
// the rest. palm.LastFrame 0 is as before, at once.

#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "RenderGraphBuilder.h"
#include "RenderingThread.h"

namespace PalmLastFrame
{
TAutoConsoleVariable<int32> CVarOn(TEXT("palm.LastFrame"), 1, TEXT("1 = the picture does not begin a frame before the engine has put the last one away; the two could write into each other's memory. 0 = as before."), ECVF_RenderThreadSafe);

/** The first thing of every frame on the render thread. */
void Look()
{
    static int32 Frames = 0, Late = 0, Every = 600;
    static double Waited = 0., Most = 0.;
    if (!CVarOn.GetValueOnRenderThread()) return;
    const UE::Tasks::FTask& Rest = FRDGBuilder::GetAsyncDeleteTask();
    if (Rest.IsValid() && !Rest.IsCompleted())
    {
        const double From = FPlatformTime::Seconds();
        FRDGBuilder::WaitForAsyncDeleteTask();
        const double Took = 1000. * (FPlatformTime::Seconds() - From);
        ++Late;
        Waited += Took;
        Most = FMath::Max(Most, Took);
    }
    if (++Frames < Every) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_LASTFRAME frames=%d late=%d waited_ms=%.2f most_ms=%.2f"), Frames, Late, Waited, Most);
    Frames = Late = 0;
    Every = 3600;
    Waited = Most = 0.;
}

#if IS_MONOLITHIC && !IS_PROGRAM
FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    ENQUEUE_RENDER_COMMAND(PalmLastFrame)([](FRHICommandListImmediate&) { FCoreDelegates::OnBeginFrameRT.AddStatic(&Look); });     // added on the thread that calls it
});
#endif
}
