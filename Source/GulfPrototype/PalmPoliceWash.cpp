// The red and the blue of a police car on the houses at night: two wide beams that go round, as the lamps of such a bar do.
#include "PalmPoliceWash.h"
#include "PalmCityState.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<float> CVarPoliceWash(TEXT("palm.Police.Wash"), 1.f, TEXT("0: the bar of a police car lights only the street beside it (as before). 1: from dusk on its red and its blue go round over the houses, the palms and whoever stands there. Also times how bright they are"));

constexpr int32 WashMost = 2;                               // only the nearest cars, for each beam costs a little
constexpr double WashFull = 6500., WashFrom = 9000.;        // whole so near to the camera, and gone so far from it, in centimetres
constexpr float WashLux = 6.f, WashReach = 2700.f;          // on a house at twelve metres three are left: a third as much as the searchlight throws there, and it is red and not white
const FLinearColor WashTints[2] = { FLinearColor(1.f, .02f, .01f), FLinearColor(.02f, .13f, 1.f) };

struct FWash
{
    TWeakObjectPtr<const APalmVehicle> Of;
    TWeakObjectPtr<USpotLightComponent> Lamp[2];
    double Away = 0.;
    float Share = 0.f;
    uint64 Frame = 0;
};
TArray<FWash> Washes;

USpotLightComponent* WashLamp(APalmVehicle& V, USceneComponent& Parent, const FVector& At, int32 Side)
{
    USpotLightComponent* const Lamp = NewObject<USpotLightComponent>(&V, NAME_None, RF_Transient);
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetupAttachment(&Parent);
    Lamp->SetRelativeLocation(At + FVector(0., 0., 40.));
    Lamp->SetUsingAbsoluteRotation(true);
    // It does not fall off with the square of the way: a house at twelve metres shows it, and an officer at the door of the car is no red blot.
    Lamp->SetUseInverseSquaredFalloff(false);
    Lamp->SetLightFalloffExponent(1.6f);
    Lamp->SetAttenuationRadius(WashReach);
    Lamp->SetInnerConeAngle(6.f);
    Lamp->SetOuterConeAngle(44.f);
    Lamp->SetSourceRadius(10.f);
    Lamp->SetLightColor(WashTints[Side]);
    Lamp->SetIntensity(0.f);
    Lamp->SetCastShadows(false);
    Lamp->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Lamp->SetVolumetricScatteringIntensity(0.f);
    Lamp->SetIndirectLightingIntensity(0.f);
    Lamp->SetAffectTranslucentLighting(false);
    Lamp->SetSpecularScale(.15f);
    Lamp->SetVisibility(false);
    Lamp->RegisterComponent();
    return Lamp;
}

void WashOff(FWash& W)
{
    if (W.Share <= 0.f) return;
    W.Share = 0.f;
    for (const TWeakObjectPtr<USpotLightComponent>& Each : W.Lamp) if (USpotLightComponent* const Lamp = Each.Get()) Lamp->SetVisibility(false);
}
}

void FPalmPoliceWash::Shine(APalmVehicle& V, USceneComponent* Parent, const FVector& At, bool bShines, double Turns)
{
    UWorld* const World = V.GetWorld();
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    const float Gain = FMath::Clamp(CVarPoliceWash.GetValueOnGameThread(), 0.f, 8.f);
    // From dusk on, before the torches: against the last light of the sky it looks best.
    const float Night = bShines && Gain > 0.f && Parent && PC && PC->PlayerCameraManager ? FMath::Clamp((PalmCity::Dark(World) - .15f) / .35f, 0.f, 1.f) : 0.f;
    FWash* W = Washes.FindByPredicate([&V](const FWash& Each) { return Each.Of.Get() == &V; });
    if (Night <= 0.f) { if (W) WashOff(*W); return; }
    if (!W)
    {
        Washes.RemoveAll([](const FWash& Each) { return !Each.Of.IsValid(); });
        W = &Washes.AddDefaulted_GetRef();
        W->Of = &V;
    }
    W->Frame = GFrameCounter;
    W->Away = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), V.GetActorLocation());
    int32 Nearer = 0;
    for (const FWash& Each : Washes) Nearer += &Each != W && Each.Frame + 2 > GFrameCounter && Each.Away < W->Away ? 1 : 0;
    const int32 Most = PalmCity::Now(World).Late > .2f ? 1 : WashMost;
    const float Wants = Nearer < Most ? Night * float(1. - FMath::SmoothStep(WashFull, WashFrom, W->Away)) : 0.f;
    const float Was = W->Share;
    W->Share = FMath::FInterpConstantTo(W->Share, Wants, World->GetDeltaSeconds(), 2.f);
    const bool bOn = W->Share > .01f;
    if (bOn && Was <= .01f) UE_LOG(LogTemp, Display, TEXT("PALM_WASH lit unit=%s away=%.0f dark=%.2f t=%.2f"), *V.GetName(), W->Away, PalmCity::Dark(World), World->GetTimeSeconds());
    for (int32 K = 0; K < 2; ++K)
    {
        USpotLightComponent* Lamp = W->Lamp[K].Get();
        if (!Lamp && bOn) W->Lamp[K] = Lamp = WashLamp(V, *Parent, At, K);
        if (!Lamp) continue;
        if (Lamp->IsVisible() != bOn) Lamp->SetVisibility(bOn);
        if (!bOn) continue;
        Lamp->SetIntensity(WashLux * Gain * W->Share);
        // Once round in two turns of the flashes: every wall is red once in a second and blue once, slow enough to be seen as something that goes over it. A little upwards, or most of it would lie on the road.
        Lamp->SetWorldRotation(FRotator(7., 360. * FMath::Frac(.5 * Turns + .5 * K), 0.));
    }
}

void FPalmPoliceWash::Rest()
{
    for (FWash& Each : Washes) if (Each.Frame + 2 < GFrameCounter) WashOff(Each);
}
