// The first picture after a cut has no black in the wet street. No header: nothing else needs to know.
//
// Lumen looks for what a reflection shows in the picture before this one. At a cut there is none, and the renderer then takes the picture it is just
// making (SetupHZBScreenTraceParameters), in which nothing is lit yet. So all that the street mirrors and the lens sees as well came out black, for one
// frame: a look back over the shoulder in the rain, a cut of the film camera, a visit to the gun rack.
//
// In that one frame the reflections do not ask the picture: every ray goes through the scene itself and is lit where it hits, as those already are that
// leave the picture. The next frame has a picture before it. The diffuse light has this rule in the engine already. palm.FirstFrame 0 is as before, at once.

#include "Engine/Engine.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "SceneViewExtension.h"

namespace PalmFirstFrame
{
TAutoConsoleVariable<int32> CVarOn(TEXT("palm.FirstFrame"), 1, TEXT("1 = the first picture after a cut takes its reflections from the scene and not from a picture that is not there yet; 0 = as before: what a wet street mirrors is black for one frame."));

class FView final : public FSceneViewExtensionBase
{
public:
    explicit FView(const FAutoRegister& Auto) : FSceneViewExtensionBase(Auto) {}

    virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override
    {
        if (!InView.State || InView.bIsSceneCapture) return;
        const FMatrix& Now = InView.ViewMatrices.GetWorldToView();
        const FVector At = InView.ViewMatrices.GetViewOrigin();
        if (Seen.Num() > 16) Seen.Reset();              // views of worlds that are gone
        FSeen& Each = Seen.FindOrAdd(InView.State->GetViewKey());
        if (Each.Frame != GFrameCounter)                // a view can be set up more than once in a frame
        {
            Each.bHad = Each.Frame != 0;
            Each.Was = Each.Now;
            Each.WasAt = Each.At;
        }
        const bool bTold = Each.Frame == GFrameCounter && Each.bTold;
        Each.Frame = GFrameCounter;
        Each.Now = Now;
        Each.At = At;
        // The same three reasons for which the renderer lets the last picture go.
        static const IConsoleVariable* const Test = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Test.CameraCut"));
        const bool bAsked = InView.bCameraCut || InView.bForceCameraVisibilityReset || (Test && Test->GetInt() != 0);
        Each.bTold = bAsked || !Each.bHad || Far(Each);
        if (!Each.bTold || CVarOn.GetValueOnGameThread() == 0) return;
        InView.FinalPostProcessSettings.LumenReflectionsScreenTraces = false;
        if (!bTold && Said < 200)
        {
            ++Said;
            UE_LOG(LogTemp, Display, TEXT("PALM_FIRSTFRAME n=%d asked=%d first=%d frame=%llu"), Said, bAsked ? 1 : 0, Each.bHad ? 0 : 1, static_cast<unsigned long long>(GFrameCounter));
        }
    }

private:
    struct FSeen
    {
        FMatrix Now = FMatrix::Identity, Was = FMatrix::Identity;
        FVector At = FVector::ZeroVector, WasAt = FVector::ZeroVector;
        uint64 Frame = 0;
        bool bHad = false, bTold = false;
    };

    // IsLargeCameraMovement in SceneVisibility.cpp: 75 degrees about any axis, or this many centimetres.
    static bool Far(const FSeen& Each)
    {
        static const IConsoleVariable* const Way = IConsoleManager::Get().FindConsoleVariable(TEXT("r.CameraCutTranslationThreshold"));
        const double Most = Way ? Way->GetFloat() : 10000., Turn = FMath::Cos(FMath::DegreesToRadians(75.));
        for (int32 Axis = 0; Axis < 3; ++Axis) if ((Each.Now.GetColumn(Axis) | Each.Was.GetColumn(Axis)) < Turn) return true;
        return FVector::DistSquared(Each.At, Each.WasAt) > Most * Most;
    }

    TMap<uint32, FSeen> Seen;
    int32 Said = 0;
};

#if IS_MONOLITHIC && !IS_PROGRAM
TSharedPtr<FView, ESPMode::ThreadSafe> View;

FDelayedAutoRegisterHelper Begin(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (!GEngine || IsRunningCommandlet()) return;
    View = FSceneViewExtensions::NewExtension<FView>();
    FCoreDelegates::OnEnginePreExit.AddLambda([] { View.Reset(); });
});
#endif
}
