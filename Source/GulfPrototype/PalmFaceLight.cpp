#include "PalmFaceLight.h"
#include "PalmCityState.h"
#include "PalmMapBeachWk.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmTiny.h"

#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<float> CVarFaceLight(TEXT("palm.FaceLight"), .35f, TEXT("How strong the weak light is that goes with the camera and shines on people within fifteen metres only, so that their faces are not black against the sun. 0 = none."));
TAutoConsoleVariable<float> CVarFaceNight(TEXT("palm.FaceLight.Night"), 0.f, TEXT("How much of it is left at night, 0 to 1. 0: it is out then, for the nights have lamps enough to draw."));

constexpr float FaceReach = 1700.f;
}

void UPalmFaceLight::Off()
{
    // The third channel of the lights is the people's; whoever else uses it marks them himself.
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Marked)
        if (UPrimitiveComponent* const Part = Each.Get()) Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
    Marked.Reset();
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Light = nullptr;
    Shines = 0.f;
    bAnybody = false;
}

void UPalmFaceLight::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const float Want = FMath::Clamp(CVarFaceLight.GetValueOnGameThread(), 0.f, 4.f);
    if (Want <= 0.f)
    {
        if (Holder || Marked.Num()) Off();
        return;
    }
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!PC || !PalmBeachWalk::View(*PC, Eye, Looking, Fov)) return;
    if (!Holder)
    {
        Holder = PalmTinyHolder(*World);
        if (!Holder) return;
        Light = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->bUseInverseSquaredFalloff = false;       // as strong at ten metres as at two
        Light->LightFalloffExponent = 1.5f;
        Light->AttenuationRadius = FaceReach;
        Light->InverseExposureBlend = 1.f;              // measured in the picture, not in the world
        Light->Intensity = 0.f;
        Light->LightColor = FColor(255, 238, 222);
        Light->SpecularScale = .1f;
        Light->IndirectLightingIntensity = 0.f;
        Light->VolumetricScatteringIntensity = 0.f;
        Light->CastShadows = false;
        Light->bAffectReflection = false;
        Light->bAffectTranslucentLighting = false;
        Light->LightingChannels.bChannel0 = false;
        Light->LightingChannels.bChannel1 = false;
        Light->LightingChannels.bChannel2 = true;
        Light->SetupAttachment(Holder->GetRootComponent());
        Light->RegisterComponent();
        UE_LOG(LogTemp, Display, TEXT("PALM_FACELIGHT on strength=%.2f"), Want);
    }
    if (!Light) return;

    const double Now = World->GetTimeSeconds();
    if (Now >= NextLook)
    {
        NextLook = Now + .25;
        bAnybody = false;
        Marked.RemoveAllSwap([](const TWeakObjectPtr<UPrimitiveComponent>& Each) { return !Each.IsValid(); });
        bool bMade = false;
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        {
            APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->IsHidden() || FVector::DistSquared(Ped->GetActorLocation(), Eye) > FMath::Square(FaceReach + 400.)) continue;
            bAnybody = true;
            if (bMade) continue;        // one of them at a time
            TInlineComponentArray<UPrimitiveComponent*> Parts(Ped);
            for (UPrimitiveComponent* const Part : Parts)
            {
                if (!Part->IsRegistered() || Part->LightingChannels.bChannel2) continue;
                Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, true);
                Marked.Add(Part);
                bMade = true;
            }
        }
    }
    // Most when the sun is low or down; in broad daylight the sky does it.
    const FPalmCityState& City = PalmCity::Now(World);
    const bool bDay = City.bWeather && City.Hour > 8.f && City.Hour < 16.f;
    Shines = FMath::FInterpTo(Shines, bAnybody ? Want * (bDay ? .4f : 1.f) * FMath::Lerp(1.f, FMath::Clamp(CVarFaceNight.GetValueOnGameThread(), 0.f, 1.f), FMath::SmoothStep(.45f, .85f, PalmCity::Dark(World))) : 0.f, DeltaSeconds, 2.5f);
    const bool bOn = Shines > .01f;
    if (Light->GetVisibleFlag() != bOn) Light->SetVisibility(bOn);
    if (!bOn) return;
    if (!FMath::IsNearlyEqual(Light->Intensity, Shines, .004f)) Light->SetIntensity(Shines);
    Light->SetWorldLocation(Eye + Looking.RotateVector(FVector(0., -110., 0.)) + FVector(0., 0., 70.));
}
