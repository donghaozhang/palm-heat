// What holds up the thread that prepares the picture, and the graphics chip. No header: nothing else needs to know.
//
// Two switches to try things with. Both are off, that is, as the engine does it: measured side by side in the same game, neither made a picture faster.
//
// 1. Whether something that is not Nanite is hidden behind a house is asked of the graphics chip, and the answer is read a frame later. By default the
//    engine reads the answers of the frame just before and may wait for them. Read one frame later still, that wait is gone, but the thread then waits
//    just as long somewhere else. The price: something that comes out from behind a corner may be drawn one frame later. After a cut the old answers
//    are not used at all.
// 2. A development build checks every step of every picture for mistakes of the person who wrote the step.
//
// And two that are on:
//
// 3. For every material that a Nanite mesh anywhere in the city wears, the graphics chip gets a piece of work in every frame, and an empty piece takes about
//    4 microseconds. At a crossing 508 of 621 had not one pixel: 2.2 ms of 18.6 for nothing, because the houses are painted one by one and each paint counts.
//    The engine can leave out those that no camera looks at. It compares boxes with the edges of the picture, so nothing that would be seen is lost.
//    It only knows who wears what from the moment its main switch is on, and that one cannot be changed later: it has to be on before the first mesh comes in.
//    What it does with it can be changed at any time. -PalmUnseen=0 on the command line leaves the main switch alone.
// 4. Palms, hedges, cars and all else that is not Nanite: the engine asks of a whole batch whether a house hides it, but not of the single copies in it.
//    Now the chip looks at every copy with the depth of the frame before and leaves out those that stood wholly behind something: 1.1 ms at a crossing.
//    What comes out from behind a corner is drawn one frame later; what comes in from the edge of the picture, or after a cut, at once.

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/DelayedAutoRegister.h"
#include "Misc/Parse.h"

namespace
{
void Apply();
void Changed(IConsoleVariable*) { Apply(); }

TAutoConsoleVariable<int32> CVarAnswers(TEXT("palm.Render.Answers"), 0,
    TEXT("How many frames after the question the rendering thread reads what is hidden behind something: 2 = without waiting for the graphics chip, 3 = one more, 0 = as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));
TAutoConsoleVariable<int32> CVarChecks(TEXT("palm.Render.Checks"), 1,
    TEXT("0 = a development build leaves out the engine's checks of every step of the picture, 1 = as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

TAutoConsoleVariable<int32> CVarUnseen(TEXT("palm.Render.Unseen"), 1,
    TEXT("What the graphics chip is given of the materials and shapes of Nanite: 0 = those of the whole city in every frame, as before, 1 = only of what stands inside the picture, a batch of copies counting as one, 2 = looks at every copy of a batch."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

TAutoConsoleVariable<int32> CVarHidden(TEXT("palm.Render.Hidden"), 1,
    TEXT("1 = of palms, hedges and other batches only the copies are drawn that stood not wholly behind something in the frame before, 0 = the whole batch, as before."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

/** A setting of the engine, and what it was before this file touched it. */
struct FKept
{
    const TCHAR* Name;
    FString Was;
    bool bKept = false;
};
FKept Frames{TEXT("r.NumBufferedOcclusionQueries")}, Holds{TEXT("r.Occlusion.ResetHoldsBufferedFrames")}, Checks{TEXT("r.RDG.Validation")};
FKept Paints{TEXT("r.Nanite.MaterialVisibility.ShadingBins")}, Shapes{TEXT("r.Nanite.MaterialVisibility.RasterBins")}, Copies{TEXT("r.Nanite.MaterialVisibility.Instances")};
FKept Behind{TEXT("r.InstanceCulling.OcclusionCull")};
const TCHAR* const Main = TEXT("r.Nanite.MaterialVisibility");

/** Sets it, or with nullptr puts back what was there. Says what it is now and what it was: somebody at the console may have had the last word. */
FString Put(FKept& Setting, const TCHAR* Value)
{
    IConsoleVariable* const Variable = IConsoleManager::Get().FindConsoleVariable(Setting.Name);
    if (!Variable) return TEXT("none");
    if (Value && !Setting.bKept)
    {
        Setting.Was = Variable->GetString();
        Setting.bKept = true;
    }
    if (Setting.bKept) Variable->Set(Value ? Value : *Setting.Was, ECVF_SetByCode);
    const FString Now = Variable->GetString();
    return Now + TEXT("/") + (Setting.bKept ? Setting.Was : Now);
}

void Apply()
{
    if (!FApp::CanEverRender()) return;
    const int32 Wanted = FMath::Clamp(CVarAnswers.GetValueOnGameThread(), 0, 3);
    const FString Count = FString::FromInt(Wanted);
    const FString Now = Put(Frames, Wanted ? *Count : nullptr);
    const FString Held = Put(Holds, Wanted ? TEXT("1") : nullptr);
    const FString Checked = Put(Checks, CVarChecks.GetValueOnGameThread() ? nullptr : TEXT("0"));
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER answers=%d now/was: queries=%s holds=%s checks=%s"), Wanted, *Now, *Held, *Checked);

    // Without the main switch these three are read by nobody.
    const int32 Unseen = FMath::Clamp(CVarUnseen.GetValueOnGameThread(), 0, 2);
    const FString Painted = Put(Paints, Unseen ? TEXT("1") : TEXT("0")), Shaped = Put(Shapes, Unseen ? TEXT("1") : TEXT("0")), Copied = Put(Copies, Unseen > 1 ? TEXT("1") : TEXT("0"));
    const IConsoleVariable* const On = IConsoleManager::Get().FindConsoleVariable(Main);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER unseen=%d main=%d now/was: paints=%s shapes=%s copies=%s"), Unseen, On ? On->GetInt() : -1, *Painted, *Shaped, *Copied);

    const int32 Hidden = CVarHidden.GetValueOnGameThread();
    const FString Left = Put(Behind, Hidden ? TEXT("1") : nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER hidden=%d now/was: copies_behind=%s"), Hidden ? 1 : 0, *Left);
}

FDelayedAutoRegisterHelper Early(EDelayedRegisterRunPhase::ObjectSystemReady, []
{
    int32 Asked = 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmUnseen="), Asked);
    IConsoleVariable* const On = IConsoleManager::Get().FindConsoleVariable(Main);
    if (On && Asked && !GIsEditor && FApp::CanEverRender()) On->Set(1, ECVF_SetByCode);
});
FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (!GIsEditor) Apply(); });
}
