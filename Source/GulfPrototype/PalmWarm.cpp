// What stops the picture once, because the graphics card meets it for the first time, happens here while the picture is still black. On this system a compute
// pipeline is only made when something is first run with it, whatever the engine prepared before: the first film picture with a background out of focus cost two
// frames of up to 0.18 s, and another way to light the streets 0.44 s, where the second time cost nothing. So the lens is put before the black picture in the ways
// the film camera uses it, two frames each, and a few small lamps burn there, which a map that begins by day has not. PalmPreload does the same for things.
// And what the map brings in later while he plays: only so many textures may go up to the card in one frame. Under the black it all comes at once, as it always did.
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "PalmMap.h"
#include "UObject/Package.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmWarm, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarWarm(TEXT("palm.Warm"), 1, TEXT("1 = under the black of the start the lens of the film camera and a few lamps are tried once, so that their first picture does not stop the game. 0 = not. Read at the start of a map."));
TAutoConsoleVariable<int32> CVarStream(TEXT("palm.Warm.Stream"), 0, TEXT("So many textures may go up to the graphics card in one frame while he plays. 0 = as many as the engine likes."));

// In focus at so many cm, the f-stop, and how wide the sensor is in mm, which makes a wide view as soft as a long lens is.
// Below 1.2 the blades are open and the engine takes other shaders than above.
struct FLook { float Focus, Stop, Sensor; };
constexpr FLook Looks[] = { { 1300.f, .7f, 24.576f }, { 840.f, .9f, 36.f }, { 250.f, .7f, 60.f }, { 3000.f, 2.2f, 200.f }, { 500.f, 4.f, 200.f } };
constexpr int32 First = 12, Each = 2;       // the first frames of a map have no picture worth the name

struct FWarm
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<APostProcessVolume> Glass;
    TWeakObjectPtr<AActor> Lamps;
    int32 Frames = 0, Look = -1;
    int32 Late = 0;             // packages that were read while he played and everything waited for them
    double Last = 0., Worst = 0., Spent = 0.;
    bool bDone = false;
};
FWarm Warm;

struct FRation { bool bOn = false; int32 Most = 0, WasOn = 0, WasMost = 0; };
FRation Ration;

void Finish(const TCHAR* Why)
{
    if (APostProcessVolume* const Glass = Warm.Glass.Get()) Glass->Destroy();
    int32 Lamps = 0;
    if (AActor* const Show = Warm.Lamps.Get()) { Lamps = Show->GetComponents().Num() - 1; Show->Destroy(); }
    Warm.Glass.Reset();
    Warm.Lamps.Reset();
    Warm.bDone = true;
    UE_LOG(LogPalmWarm, Display, TEXT("PALM_WARM lens value=%d looks=%d of %d lamps=%d frame=%d ms=%.0f worst_ms=%.0f why=%s"),
        CVarWarm.GetValueOnGameThread(), Warm.Look + 1, int32(UE_ARRAY_COUNT(Looks)), Lamps, Warm.Frames, 1000. * Warm.Spent, 1000. * Warm.Worst, Why);
}

// With a shadow and without, round about the camera and before it: the engine draws a lamp from inside in another way than from outside.
void Light(UWorld& World, const APlayerCameraManager& Eye)
{
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    AActor* const Show = World.SpawnActor<AActor>(Params);
    if (!Show) return;
    USceneComponent* const Root = NewObject<USceneComponent>(Show);
    Show->SetRootComponent(Root);
    Root->RegisterComponent();
    Show->SetActorLocationAndRotation(Eye.GetCameraLocation(), Eye.GetCameraRotation());
    for (int32 K = 0; K < 8; ++K)
    {
        UPointLightComponent* const Lamp = NewObject<UPointLightComponent>(Show, K & 1 ? USpotLightComponent::StaticClass() : UPointLightComponent::StaticClass());
        Lamp->SetMobility(EComponentMobility::Movable);
        Lamp->SetupAttachment(Root);
        Lamp->SetRelativeLocation(FVector(K & 4 ? 900. : 60., 0., 0.));
        Lamp->SetIntensityUnits(ELightUnits::Candelas);
        Lamp->SetIntensity(1.f);
        Lamp->SetAttenuationRadius(400.f);
        Lamp->SetCastShadows((K & 2) != 0);
        Lamp->RegisterComponent();
    }
    Warm.Lamps = Show;
}

void Lens(UWorld& World, float Cover)
{
    if (Warm.bDone) return;
    if (CVarWarm.GetValueOnGameThread() == 0) return Finish(TEXT("off"));
    const double Now = FPlatformTime::Seconds(), Step = Warm.Last > 0. ? Now - Warm.Last : 0.;
    Warm.Last = Now;
    if (++Warm.Frames > 3000) return Finish(TEXT("no black"));      // this map begins with an open picture
    if (Cover < 1.f) { if (Warm.Look >= 0) Finish(TEXT("the black went")); return; }
    const APlayerController* const PC = World.GetFirstPlayerController();
    if (Warm.Frames < First || !PC || !PC->PlayerCameraManager) return;
    if (Warm.Look >= 0) { Warm.Spent += Step; Warm.Worst = FMath::Max(Warm.Worst, Step); }
    const int32 Want = (Warm.Frames - First) / Each;
    if (Want >= UE_ARRAY_COUNT(Looks)) return Finish(TEXT("done"));
    if (Want == Warm.Look) return;
    Warm.Look = Want;
    APostProcessVolume* Glass = Warm.Glass.Get();
    if (!Glass)
    {
        FActorSpawnParameters Params;
        Params.OverrideLevel = World.PersistentLevel;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Glass = World.SpawnActor<APostProcessVolume>(Params);
        if (!Glass) return Finish(TEXT("no volume"));
        Glass->bUnbound = true;
        Glass->Priority = 1000.f;
        if (World.RemovePostProcessVolume(Glass)) World.AddPostProcessVolume(Glass);        // they are sorted when they are added
        Warm.Glass = Glass;
        Light(World, *PC->PlayerCameraManager);
    }
    FPostProcessSettings& S = Glass->Settings;
    S.bOverride_DepthOfFieldEnabled = S.bOverride_DepthOfFieldFocalDistance = S.bOverride_DepthOfFieldFstop = S.bOverride_DepthOfFieldSensorWidth = true;
    S.DepthOfFieldEnabled = true;
    S.DepthOfFieldFocalDistance = Looks[Want].Focus;
    S.DepthOfFieldFstop = Looks[Want].Stop;
    S.DepthOfFieldSensorWidth = Looks[Want].Sensor;
}

// Weaker than what somebody types into the console: that stays as it is.
void Textures(int32 Most)
{
    IConsoleManager& Console = IConsoleManager::Get();
    static IConsoleVariable* const Slow = Console.FindConsoleVariable(TEXT("r.Streaming.AmortizeCPUToGPUCopy"));
    static IConsoleVariable* const Num = Console.FindConsoleVariable(TEXT("r.Streaming.MaxNumTexturesToStreamPerFrame"));
    if (!Slow || !Num || (Ration.bOn ? Ration.Most : 0) == Most) return;
    if (!Ration.bOn) { Ration.WasOn = Slow->GetInt(); Ration.WasMost = Num->GetInt(); }
    Ration.bOn = Most > 0;
    Ration.Most = Most;
    Slow->Set(Most > 0 ? 1 : Ration.WasOn, ECVF_SetByGameSetting);
    Num->Set(Most > 0 ? Most : Ration.WasMost, ECVF_SetByGameSetting);
    UE_LOG(LogPalmWarm, Display, TEXT("PALM_WARM stream value=%d amortize=%d most=%d"), Most, Slow->GetInt(), Num->GetInt());
}

FDelayedAutoRegisterHelper Register(EDelayedRegisterRunPhase::ObjectSystemReady, []
{
    FWorldDelegates::OnWorldInitializedActors.AddLambda([](const FActorsInitializedParams& In)
    {
        if (!In.World || !In.World->IsGameWorld() || In.World->GetNetMode() == NM_DedicatedServer) return;
        Warm = FWarm();
        Warm.World = In.World;
    });
    FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* World, ELevelTick, float)
    {
        if (!World || World != Warm.World.Get()) return;
        const float Cover = UPalmMapStage::Cover(World);
        Lens(*World, Cover);
        Textures(Cover > 0.f ? 0 : FMath::Clamp(CVarStream.GetValueOnGameThread(), 0, 1000));
    });
#if !UE_BUILD_SHIPPING
    // What still has to go into PalmPreload.
    FCoreDelegates::OnSyncLoadPackage.AddLambda([](const FString& Name)
    {
        const UWorld* const World = Warm.World.Get();
        if (!World || !Warm.bDone || Warm.Late >= 60 || UPalmMapStage::Cover(World) > 0.f || FindPackage(nullptr, *Name)) return;
        ++Warm.Late;
        UE_LOG(LogPalmWarm, Display, TEXT("PALM_WARM late package=%s t=%.1f"), *Name, World->GetTimeSeconds());
    });
#endif
    FWorldDelegates::OnWorldCleanup.AddLambda([](UWorld* World, bool, bool)
    {
        if (!World || World != Warm.World.Get()) return;
        Textures(0);
        Warm = FWarm();
    });
});
}
