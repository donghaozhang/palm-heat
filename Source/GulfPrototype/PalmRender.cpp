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
// And one that is on:
//
// 3. Palms, hedges, cars and all else that is not Nanite: the engine asks of a whole batch whether a house hides it, but not of the single copies in it.
//    Now the chip looks at every copy with the depth of the frame before and leaves out those that stood wholly behind something: 1.1 ms at a crossing.
//    What comes out from behind a corner is drawn one frame later; what comes in from the edge of the picture, or after a cut, at once.

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"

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
FKept Behind{TEXT("r.InstanceCulling.OcclusionCull")};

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

    const int32 Hidden = CVarHidden.GetValueOnGameThread();
    const FString Left = Put(Behind, Hidden ? TEXT("1") : nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER hidden=%d now/was: copies=%s"), Hidden ? 1 : 0, *Left);
}

FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (!GIsEditor) Apply(); });
}
