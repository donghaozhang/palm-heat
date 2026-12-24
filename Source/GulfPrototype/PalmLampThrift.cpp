#include "PalmLampThrift.h"

#include "PalmCityState.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/LocalLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarThrift(TEXT("palm.Map.LampThrift"), 1,
    TEXT("1 = each lamp the map brought is drawn as far as its light can be seen and fades out before that; 0 = as the map made them. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarThriftFar(TEXT("palm.Map.LampThrift.Far"), 16.f,
    TEXT("How far a lamp is drawn at night, in times the reach of its light."), ECVF_Default);
TAutoConsoleVariable<float> CVarThriftDay(TEXT("palm.Map.LampThrift.Day"), .5f,
    TEXT("By daylight the distances are this share of the night's; between the two they move with the dark."), ECVF_Default);
TAutoConsoleVariable<int32> CVarThriftGlass(TEXT("palm.Map.LampThrift.Glass"), 1,
    TEXT("1 = the map's lamps also light glass, smoke and rain, as the map made them; 0 = they do not. Read when palm.Map.LampThrift is switched on."), ECVF_Default);
TAutoConsoleVariable<int32> CVarThriftTogether(TEXT("palm.Map.LampThrift.Together"), 1,
    TEXT("1 = all lamps without shadows are drawn in one pass over the picture, the light is the same; 0 = one after the other, as before. Followed while playing."), ECVF_Default);

constexpr float Nearest = 5000.f, Farthest = 20000.f, FadeShare = .3f;
const TCHAR* const ScaleName = TEXT("r.LightMaxDrawDistanceScale");
const TCHAR* const TogetherName = TEXT("r.UseClusteredDeferredShading_ToBeRemoved");
}

bool UPalmLampThrift::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmLampThrift::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLampThrift, STATGROUP_Tickables);
}

void UPalmLampThrift::Take(UWorld& World, ULocalLightComponent& Light)
{
    UPalmLampThrift* const Self = World.GetSubsystem<UPalmLampThrift>();
    if (!Self) return;
    FLamp Lamp;
    Lamp.Light = &Light;
    Lamp.Own = Light.MaxDrawDistance;
    Lamp.OwnFade = Light.MaxDistanceFadeRange;
    Lamp.OwnContact = Light.ContactShadowLength;
    Lamp.bOwnGlass = Light.bAffectTranslucentLighting;
    Self->bOn = CVarThrift.GetValueOnGameThread() != 0;
    if (Self->bOn) Self->Set(Lamp, true);
    Self->Lamps.Add(MoveTemp(Lamp));
    Self->Quiet = 0.f;
    Self->bSaid = false;
}

// The fields are written straight, as a lamp that is not movable refuses the setters; the renderer takes the lamp in anew at the end of the frame.
void UPalmLampThrift::Set(FLamp& Lamp, bool bThrifty) const
{
    ULocalLightComponent* const Light = Lamp.Light.Get();
    if (!Light) return;
    if (bThrifty)
    {
        Lamp.Far = FMath::Clamp(Light->AttenuationRadius * FMath::Max(CVarThriftFar.GetValueOnGameThread(), 1.f), Nearest, Farthest);
        if (Lamp.Own > 0.f) Lamp.Far = FMath::Min(Lamp.Far, Lamp.Own);
    }
    Light->MaxDrawDistance = bThrifty ? Lamp.Far : Lamp.Own;
    Light->MaxDistanceFadeRange = bThrifty ? Lamp.Far * FadeShare : Lamp.OwnFade;
    Light->bAffectTranslucentLighting = Lamp.bOwnGlass && (!bThrifty || CVarThriftGlass.GetValueOnGameThread() != 0);
    // A contact shadow would keep a lamp out of the common pass.
    if (!Light->CastShadows || !bThrifty) Light->ContactShadowLength = bThrifty ? 0.f : Lamp.OwnContact;
    Lamp.bThrifty = bThrifty;
    Light->MarkRenderStateDirty();
}

void UPalmLampThrift::Scale(float Share)
{
    IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(ScaleName);
    if (!Var) return;
    // The quality of the picture writes it, too: then that is what the share is taken of.
    if (Shown < 0.f || !FMath::IsNearlyEqual(Var->GetFloat(), Own * Shown, .001f)) Own = Var->GetFloat();
    Shown = Share;
    if (!FMath::IsNearlyEqual(Var->GetFloat(), Own * Share, .001f)) Var->SetWithCurrentPriority(Own * Share);
}

void UPalmLampThrift::Together(bool bWanted)
{
    IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(TogetherName);
    if (!Var) return;
    if (OwnTogether < 0) OwnTogether = Var->GetInt();
    const int32 Want = bWanted ? 1 : OwnTogether;
    if (Var->GetInt() != Want) Var->SetWithCurrentPriority(Want);
}

void UPalmLampThrift::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    const bool bWant = CVarThrift.GetValueOnGameThread() != 0;
    if (bWant != bOn)
    {
        bOn = bWant;
        for (FLamp& Lamp : Lamps) Set(Lamp, bOn);
        PalmCity::Did(TEXT("lamp thrift"), Lamps.Num());
        bSaid = false;
        Quiet = 0.f;
        Wait = 0.f;
    }
    if ((Wait -= DeltaTime) <= 0.f)
    {
        Wait = .2f;
        const float Dark = PalmCity::Dark(World);
        const float Share = bOn ? FMath::Lerp(FMath::Clamp(CVarThriftDay.GetValueOnGameThread(), .05f, 1.f), 1.f, FMath::SmoothStep(0.f, .9f, Dark)) : 1.f;
        if (bOn || Shown >= 0.f) Scale(FMath::Abs(Share - Shown) > .01f ? Share : Shown);
        if (bOn || OwnTogether >= 0) Together(bOn && CVarThriftTogether.GetValueOnGameThread() != 0);
    }
    if (!bSaid && (Quiet += DeltaTime) > 2.f)
    {
        bSaid = true;
        Lamps.RemoveAllSwap([](const FLamp& Lamp) { return !Lamp.Light.IsValid(); });
        UE_LOG(LogTemp, Display, TEXT("%s"), *Status());
    }
}

void UPalmLampThrift::Deinitialize()
{
    // What was written to the renderer does not outlive the world.
    if (Shown >= 0.f) Scale(1.f);
    Together(false);
    Lamps.Empty();
    Super::Deinitialize();
}

FString UPalmLampThrift::Status() const
{
    const APlayerController* const PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    const FVector Camera = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    int32 Alive = 0, Lit = 0, Thrifty = 0, Drawn = 0, Contact = 0, Glass = 0, Reach[4] = {};
    for (const FLamp& Lamp : Lamps)
    {
        const ULocalLightComponent* const Light = Lamp.Light.Get();
        if (!Light) continue;
        ++Alive;
        Thrifty += Lamp.bThrifty ? 1 : 0;
        Contact += Lamp.OwnContact > 0.f ? 1 : 0;
        Glass += Lamp.bOwnGlass ? 1 : 0;
        ++Reach[Light->AttenuationRadius < 500.f ? 0 : Light->AttenuationRadius < 1001.f ? 1 : Light->AttenuationRadius < 2001.f ? 2 : 3];
        if (!Light->GetVisibleFlag() || Light->Intensity <= 0.f) continue;
        ++Lit;
        const double Away = FVector::Dist(Light->GetComponentLocation(), Camera);
        Drawn += Light->MaxDrawDistance <= 0.f || Away < Light->MaxDrawDistance * (Shown < 0.f ? 1.f : Shown) * Own ? 1 : 0;
    }
    return FString::Printf(TEXT("PALM_LAMPTHRIFT on=%d lamps=%d thrifty=%d lit=%d in_reach=%d scale=%.2f own_scale=%.2f together=%d reach_5m=%d reach_10m=%d reach_20m=%d reach_more=%d had_contact=%d had_glass=%d"),
        bOn ? 1 : 0, Alive, Thrifty, Lit, Drawn, Shown, Own, bOn && CVarThriftTogether.GetValueOnGameThread() != 0 ? 1 : 0, Reach[0], Reach[1], Reach[2], Reach[3], Contact, Glass);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmLampThriftSay(TEXT("palm.Map.LampThrift.Status"), TEXT("palm.Map.LampThrift.Status: one line on the lamps the map brought."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmLampThrift* const Self = World ? World->GetSubsystem<UPalmLampThrift>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("%s"), Self ? *Self->Status() : TEXT("PALM_LAMPTHRIFT none"));
    }));
