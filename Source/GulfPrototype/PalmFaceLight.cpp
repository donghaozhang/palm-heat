#include "PalmFaceLight.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmMapBeachWk.h"
#include "PalmPed.h"
#include "PalmRim.h"
#include "PalmRoster.h"
#include "PalmTiny.h"

#include "Camera/CameraActor.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<float> CVarFaceLight(TEXT("palm.FaceLight"), .5f, TEXT("How strong the weak light is that goes with the camera and shines on people within fifteen metres only, so that their faces are not black against the sun. 0 = none."));
TAutoConsoleVariable<float> CVarFaceNight(TEXT("palm.FaceLight.Night"), .5f, TEXT("How much of it is left at night, 0 to 1. 0: it is out then, which saves drawing one lamp."));
TAutoConsoleVariable<int32> CVarFaceNear(TEXT("palm.FaceLight.Near"), 1, TEXT("1 = this light has a size and leaves a spark in the eyes and a little shine on the skin, is a quarter stronger at night, and the player gets it too while a film camera shows him. 0 = as before: a point without shine, for the others only."));

constexpr float FaceReach = 1700.f;
constexpr float FaceShine[2] = { .1f, .32f }, FaceSize[2] = { 0.f, 16.f }, FaceNight[2] = { 1.f, 1.25f };      // before and now
}

/** He is lit by the film light as the others are. When he plays and sees his own back it would only make him flat, so it is for the cuts of a film camera. */
void UPalmFaceLight::MindHero(bool bMinds)
{
    if (bHero == bMinds) return;
    const APalmController* const PC = Cast<APalmController>(GetWorld()->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    if (bMinds && !Hero) return;
    bHero = bMinds;
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : HeroMarked)
        if (UPrimitiveComponent* const Part = Each.Get()) Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
    HeroMarked.Reset();
    if (!bMinds) return;
    TInlineComponentArray<UPrimitiveComponent*> Parts(Hero);
    for (UPrimitiveComponent* const Part : Parts)
    {
        if (!Part->IsRegistered() || !Part->IsVisible() || Part->LightingChannels.bChannel2) continue;
        Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, true);
        HeroMarked.Add(Part);
    }
}

void UPalmFaceLight::HandOver(TArray<TWeakObjectPtr<UPrimitiveComponent>>& To)
{
    To.Append(HeroMarked);
    HeroMarked.Reset();
    bHero = false;
}

void UPalmFaceLight::Shape(bool bForCar)
{
    bCar = bForCar;
    Light->SetSpecularScale(bCar ? .3f : FaceShine[bNear]);     // paint is a mirror: more than this and the lamp lies over the town in it
    Light->SetSourceRadius(bCar ? 60.f : FaceSize[bNear]);
    Light->SetSoftSourceRadius(bCar ? 220.f : 0.f);
}

void UPalmFaceLight::Off()
{
    MindHero(false);
    // The third channel of the lights is the people's; whoever else uses it marks them himself.
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Marked)
        if (UPrimitiveComponent* const Part = Each.Get()) Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
    Marked.Reset();
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Light = nullptr;
    Shines = 0.f;
    bAnybody = bCar = false;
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
        bNear = CVarFaceNear.GetValueOnGameThread() != 0;
        Light->SpecularScale = FaceShine[bNear];
        Light->SourceRadius = FaceSize[bNear];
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
        UE_LOG(LogTemp, Display, TEXT("PALM_FACELIGHT on strength=%.2f near=%d"), Want, bNear ? 1 : 0);
    }
    if (!Light) return;
    const UPalmRim* const Rim = UPalmRim::Of(World);
    const bool bRim = Rim && Rim->HoldsHim(), bWheels = Rim && Rim->HoldsCar();
    if (const bool bWant = CVarFaceNear.GetValueOnGameThread() != 0; bWant != bNear || bWheels != bCar)
    {
        if (bWant != bNear) UE_LOG(LogTemp, Display, TEXT("PALM_FACELIGHT switch near=%d"), bWant ? 1 : 0);
        bNear = bWant;
        Shape(bWheels);
    }
    // At the very cut, not a quarter of a second after it: no light may come on while one looks.
    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(600.) || FMath::Abs(FRotator::NormalizeAxis(Looking.Yaw - LookedWas.Yaw)) > 50.;
    EyeWas = Eye;
    LookedWas = Looking;
    Fresh = bCut ? .15f : FMath::Max(0.f, Fresh - DeltaSeconds);        // the edge light may hear of the cut a frame later
    const AActor* const Seen = PC->GetViewTarget();
    const AGulfCharacter* const Hero = bNear && Seen && Seen->IsA<ACameraActor>() && Cast<APalmController>(PC) ? Cast<APalmController>(PC)->GetHero() : nullptr;
    const bool bFilm = Hero && !Hero->IsHidden() && FVector::DistSquared(Hero->GetActorLocation(), Eye) < FMath::Square(bHero ? FaceReach + 400. : FaceReach);
    MindHero(bFilm && !bRim);
    const bool bShown = bHero || (bFilm && bRim);

    const double Now = World->GetTimeSeconds();
    if (Now >= NextLook || bCut)
    {
        NextLook = Now + .25;
        bAnybody = false;
        Marked.RemoveAllSwap([](const TWeakObjectPtr<UPrimitiveComponent>& Each) { return !Each.IsValid(); });
        int32 Left = bCut ? 8 : 1;      // one of them at a time, but not where it shows
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        {
            APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->IsHidden() || FVector::DistSquared(Ped->GetActorLocation(), Eye) > FMath::Square(FaceReach + 400.)) continue;
            bAnybody = true;
            if (Left <= 0) continue;
            bool bMade = false;
            TInlineComponentArray<UPrimitiveComponent*> Parts(Ped);
            for (UPrimitiveComponent* const Part : Parts)
            {
                if (!Part->IsRegistered() || Part->LightingChannels.bChannel2) continue;
                Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, true);
                Marked.Add(Part);
                bMade = true;
            }
            Left -= bMade;
        }
    }
    // Most when the sun is low or down; in broad daylight the sky does it.
    const FPalmCityState& City = PalmCity::Now(World);
    const bool bDay = City.bWeather && City.Hour > 8.f && City.Hour < 16.f;
    const float Night = FMath::Clamp(CVarFaceNight.GetValueOnGameThread() * FaceNight[bNear], 0.f, 1.f);
    // Alone in the dark he had none of it, and neither had his car. A car's side needs twice as much as a face, and already while the sun goes down: before a wall in the sun it is all shade.
    const float Share = bCar ? FMath::Max(bAnybody ? 1.f : 0.f, FMath::Min(2.1f, 5.f * Rim->Fill())) : bAnybody || bShown ? 1.f : bRim ? Rim->Fill() : 0.f;
    const float Aim = Share * (Rim ? Rim->Lift() : 1.f) * Want * (bDay ? .4f : 1.f) * FMath::Lerp(1.f, Night, FMath::SmoothStep(.45f, .85f, PalmCity::Dark(World)));
    // Nobody was lit and now he is, at a cut: there is nothing to fade in from.
    Shines = Fresh > 0.f || (bShown && Shines < .01f) ? Aim : FMath::FInterpTo(Shines, Aim, DeltaSeconds, 2.5f);
    const bool bOn = Shines > .01f;
    if (Light->GetVisibleFlag() != bOn) Light->SetVisibility(bOn);
    if (!bOn) return;
    if (!FMath::IsNearlyEqual(Light->Intensity, Shines, .004f)) Light->SetIntensity(Shines);
    // A light at the camera is a flash: it takes the shape out of him. So the further away he is, the further it goes to the side and up, some thirty degrees as he sees it.
    // And through a long lens, where he is a street away, it stands eight metres before him.
    double Aside = 110., Over = 70.;
    if (FVector At; Rim && Rim->Where(At))
    {
        const double Far = FVector::Dist(At, Eye);
        Eye += (At - Eye).GetSafeNormal() * FMath::Max(0., Far - 800.);
        Aside = FMath::Clamp(.55 * Far, Aside, 300.);
        Over = FMath::Clamp(.42 * Far, Over, 230.);
    }
    Light->SetWorldLocation(Eye + Looking.RotateVector(FVector(0., bCar ? -220. : -Aside, 0.)) + FVector(0., 0., bCar ? 240. : Over));
}
