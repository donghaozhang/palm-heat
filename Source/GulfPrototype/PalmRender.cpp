// What holds up the thread that prepares the picture, and the graphics chip. No header: nothing else needs to know.
//
// Five switches, each with its own way back to what the engine does.
//
// 1. Whether something that is not Nanite is hidden behind a house is asked of the graphics chip. By default the engine reads the answers of the frame just
//    before, and waits for them when the chip is late. Read one frame later still, a picture takes as long as before on average, but the slow ones come
//    sooner: the slowest of a hundred took 1.2 to 2 ms less, at a crossing, from above and at night, in seven pairs out of seven. The price: something that
//    comes out from behind a corner may be drawn one frame later. After a cut the old answers are not used at all. A film recorded in fixed steps has all
//    the time it needs, so there it stays as the engine does it.
// 2. A development build checks every step of every picture for mistakes of the person who wrote the step. With or without, a picture took as long: left on.
// 3. Palms, hedges, cars and all else that is not Nanite: the engine asks of a whole batch whether a house hides it, but not of the single copies in it.
//    Now the chip looks at every copy with the depth of the frame before and leaves out those that stood wholly behind something: 1.1 ms at a crossing.
//    What comes out from behind a corner is drawn one frame later; what comes in from the edge of the picture, or after a cut, at once. In a film of thirty
//    pictures a second that one frame could be seen: panes and lamps were missing just behind a post that went by the lens. So not there either.
// 4. What moves is smeared with at most 16 samples a point, shifted by a pattern that never changes, so a net of slanting dots lay on every pole, wall
//    and wheel as soon as the camera moved. The engine can go over the picture a second time, and that averages the dots away. Two times smear further
//    than one, therefore each is .72 as long: together they are as long as the one was. What stands still is only copied.
//    The samples must be free to lie between two dots. The engine rounds them to whole dots, and then every upright edge came out in steps, one row to the
//    left and the next to the right, worst when the camera moves slowly. A shipping build cannot switch that off: there the smear stays the engine's.
// 5. Depth, motion, colour and glass of all that is not Nanite: the engine cuts each into six to eight pieces, to be put into the chip's own words side
//    by side. On a Mac every piece waits for all that went before it, its sisters too, so they go one behind the other: 8 ms of a picture at a crossing,
//    and in the middle of the picture the chip stands idle until they are through. In one piece each, they go beside the rest. The same is drawn, in the
//    same order. While other programs kept the machine busy, a picture of a crossing with a crowd took 22.1 ms and takes 18.6, from high up 21.3 and
//    18.4, on the avenue at night 20.3 and 18.4. On a quiet machine it should be less. Colour alone saves nothing.

#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"

namespace
{
void Apply();
void Changed(IConsoleVariable*) { Apply(); }

TAutoConsoleVariable<int32> CVarAnswers(TEXT("palm.Render.Answers"), 2,
    TEXT("How many frames after the question the rendering thread reads what is hidden behind something: 2 = without waiting for the graphics chip, 3 = one more, 0 = as the engine does it. With fixed time steps always as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));
TAutoConsoleVariable<int32> CVarChecks(TEXT("palm.Render.Checks"), 1,
    TEXT("0 = a development build leaves out the engine's checks of every step of the picture, 1 = as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

TAutoConsoleVariable<int32> CVarHidden(TEXT("palm.Render.Hidden"), 1,
    TEXT("1 = of palms, hedges and other batches only the copies are drawn that stood not wholly behind something in the frame before, 0 = the whole batch, as before. With fixed time steps always the whole batch."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

TAutoConsoleVariable<int32> CVarBlur(TEXT("palm.Render.Blur"), 1,
    TEXT("1 = motion is smeared twice over, which takes the net of dots out of it; as long as before. 0 = once, as the engine does it."),
    FConsoleVariableDelegate::CreateStatic(&Changed));

TAutoConsoleVariable<int32> CVarLists(TEXT("palm.Render.Lists"), 1,
    TEXT("1 = depth, motion, colour and glass of what is not Nanite go to the graphics chip in one piece each, because on a Mac the pieces wait for one another. 0 = cut into pieces, as the engine does it. The picture is the same."),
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
FKept Depth{TEXT("r.ParallelPrePass")}, Motion{TEXT("r.ParallelVelocity")}, Colour{TEXT("r.ParallelBasePass")}, Glass{TEXT("r.ParallelTranslucency")};
FKept Twice{TEXT("r.MotionBlurSeparable")}, Long{TEXT("r.MotionBlur.Scale")}, Between{TEXT("r.MotionBlurFiltering")};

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
    const bool bFilm = FApp::UseFixedTimeStep();
    const int32 Wanted = bFilm ? 0 : FMath::Clamp(CVarAnswers.GetValueOnGameThread(), 0, 3);
    const FString Count = FString::FromInt(Wanted);
    const FString Now = Put(Frames, Wanted ? *Count : nullptr);
    const FString Held = Put(Holds, Wanted ? TEXT("1") : nullptr);
    const FString Checked = Put(Checks, CVarChecks.GetValueOnGameThread() ? nullptr : TEXT("0"));
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER answers=%d film=%d now/was: queries=%s holds=%s checks=%s"), Wanted, bFilm ? 1 : 0, *Now, *Held, *Checked);

    const int32 Hidden = bFilm ? 0 : CVarHidden.GetValueOnGameThread();
    const FString Left = Put(Behind, Hidden ? TEXT("1") : nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER hidden=%d film=%d now/was: copies=%s"), Hidden ? 1 : 0, bFilm ? 1 : 0, *Left);

    const bool bWhole = CVarLists.GetValueOnGameThread() != 0;
    const TCHAR* const Cut = bWhole ? TEXT("0") : nullptr;
    const FString First = Put(Depth, Cut), Second = Put(Motion, Cut), Third = Put(Colour, Cut), Fourth = Put(Glass, Cut);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER lists=%d now/was: depth=%s motion=%s colour=%s glass=%s"), bWhole ? 1 : 0, *First, *Second, *Third, *Fourth);

    const bool bBlur = CVarBlur.GetValueOnGameThread() != 0 && IConsoleManager::Get().FindConsoleVariable(Between.Name) != nullptr;
    const FString Over = Put(Twice, bBlur ? TEXT("1") : nullptr);
    const FString Reach = Put(Long, bBlur ? TEXT("0.72") : nullptr);
    const FString Fine = Put(Between, bBlur ? TEXT("1") : nullptr);
    UE_LOG(LogTemp, Display, TEXT("PALM_RENDER blur=%d now/was: twice=%s scale=%s between=%s"), bBlur ? 1 : 0, *Over, *Reach, *Fine);
}

FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::EndOfEngineInit, [] { if (!GIsEditor) Apply(); });
}
