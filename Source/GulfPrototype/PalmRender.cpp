// What holds up the thread that prepares the picture. No header: nothing else needs to know.
//
// 1. Whether something that is not Nanite is hidden behind a house is asked of the graphics chip, and the answer is read a frame later. By default the
//    engine reads the answers of the frame just before, so the rendering thread stands still until the chip has got that far, and only then prepares the
//    next picture. For that long the chip has nothing to do. Read one frame later still, the answers are there already.
//    The price: something that comes out from behind a corner may be drawn one frame later. After a cut the old answers are not used at all.
// 2. A development build checks every step of every picture for mistakes of the person who wrote the step. This game writes no steps of its own.

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"

namespace
{
void Apply();
void Changed(IConsoleVariable*) { Apply(); }

TAutoConsoleVariable<int32> CVarAnswers(TEXT("palm.Render.Answers"), 2,
    TEXT("How many frames after the question the rendering thread reads what is hidden behind something: 2 = without waiting for the graphics chip, 3 = one more, 0 = as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));
TAutoConsoleVariable<int32> CVarChecks(TEXT("palm.Render.Checks"), 0,
    TEXT("0 = a development build leaves out the engine's checks of every step of the picture, 1 = as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

/** A setting of the engine, and what it was before this file touched it. */
struct FKept
{
    const TCHAR* Name;
    FString Was;
    bool bKept = false;
};
FKept Frames{TEXT("r.NumBufferedOcclusionQueries")}, Holds{TEXT("r.Occlusion.ResetHoldsBufferedFrames")}, Checks{TEXT("r.RDG.Validation")};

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
}

FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (!GIsEditor) Apply(); });
}
