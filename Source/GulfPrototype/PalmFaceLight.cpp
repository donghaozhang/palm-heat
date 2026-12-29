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
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<float> CVarFaceLight(TEXT("palm.FaceLight"), .5f, TEXT("How strong the weak light is that goes with the camera and shines on people within fifteen metres only, so that their faces are not black against the sun. 0 = none."));
TAutoConsoleVariable<float> CVarFaceNight(TEXT("palm.FaceLight.Night"), .5f, TEXT("How much of it is left at night, 0 to 1. 0: it is out then, which saves drawing one lamp."));
TAutoConsoleVariable<int32> CVarFaceNear(TEXT("palm.FaceLight.Near"), 1, TEXT("1 = this light has a size and leaves a spark in the eyes and a little shine on the skin, is a quarter stronger at night, and the player gets it too while a film camera shows him. 0 = as before: a point without shine, for the others only."));

TAutoConsoleVariable<float> CVarFaceKey(TEXT("palm.FaceLight.Key"), 1.f, TEXT("How strong the small lamp is that lights nothing but the face of whom a film camera shows, at dusk and at night, 0 to 3. 0 = none, as before."));

constexpr float FaceReach = 1700.f;
constexpr float KeyFar = 260.f, KeyFull = 11.f, KeyEnds = 33.f;      // it stands so far from his face, lights so much round the middle of it in full, and is out at the second button
constexpr float KeyDusk = 2.8f, KeyNight = 1.8f;                     // before the bright evening sky a face needs more of it than in the dark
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

void UPalmFaceLight::Shape(bool bForCar, bool bForHim)
{
    bCar = bForCar;
    bBroad = bForHim;
    Light->SetSpecularScale(bCar ? .45f : FaceShine[bNear]);     // paint is a mirror: more than this and the lamp lies over the town in it
    Light->SetSourceRadius(bCar ? 60.f : FaceSize[bNear]);
    Light->SetSoftSourceRadius(bCar ? 220.f : bBroad ? 170.f : 0.f);        // as small as a bulb it left a white bar and a white dot on the wing of the car he stands before
}

/** The lamp for the face of whom the picture is about. Returns how much of it he has, 0 to 1. */
float UPalmFaceLight::MindFace(const UPalmRim* Rim, const FVector& Eye, bool bFilm, float DeltaSeconds)
{
    const float Most = FMath::Clamp(CVarFaceKey.GetValueOnGameThread(), 0.f, 3.f);
    const ACharacter* Whom = Most > 0.f && bFilm && Rim && Rim->HoldsHim() ? Cast<ACharacter>(Rim->Whom()) : nullptr;
    const bool bAtOnce = Fresh > 0.f;
    if (bAtOnce || KeyShines < .03f) { if (Whom) KeyOn = Whom; }
    const ACharacter* const Lit = KeyOn.Get();
    const USkeletalMeshComponent* const Body = Lit ? Lit->GetMesh() : nullptr;
    float Aim = 0.f;
    bool bCrossed = false;
    if (Body && !Lit->IsHidden())
    {
        static const FName Head(TEXT("head"));
        const FVector Ahead = Lit->GetActorForwardVector().GetSafeNormal2D();
        const FVector At = (Body->DoesSocketExist(Head) ? Body->GetSocketLocation(Head) + FVector(0., 0., 8.) : Lit->GetActorLocation() + FVector(0., 0., 74.)) + Ahead * 4. + Lit->GetVelocity() * DeltaSeconds;
        const FVector Back = (Eye - At).GetSafeNormal2D(.01, -Ahead), Right(Back.Y, -Back.X, 0.);
        // Nobody needs it on the back of his head. It stands on the side he looks to, so that the cheek next to the camera keeps its shade.
        const float Faces = FMath::SmoothStep(-.35f, .35f, float(FVector::DotProduct(Ahead, Back))), Looks = float(FVector::DotProduct(Ahead, Right));
        const float Side = FMath::Abs(Looks) < .12f && !bAtOnce ? KeySide : Looks > 0.f ? 1.f : -1.f;
        KeySide = bAtOnce ? Side : FMath::FInterpTo(KeySide, Side, DeltaSeconds, 1.2f);
        if (Whom == Lit) Aim = Most * Faces * FMath::Min(1.f, Rim->Fill() / .6f) * FMath::Lerp(KeyDusk, KeyNight, FMath::SmoothStep(.15f, .8f, PalmCity::Dark(GetWorld()))) * (1.f - .7f * Rim->Lit());
        if (Aim > .01f && !Key)
        {
            Key = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
            Key->SetMobility(EComponentMobility::Movable);
            Key->bUseInverseSquaredFalloff = false;
            Key->LightFalloffExponent = .25f;
            Key->AttenuationRadius = KeyFar + 70.f;     // it ends behind his head, before the car or the man behind him
            Key->InnerConeAngle = FMath::RadiansToDegrees(FMath::Atan(KeyFull / KeyFar));
            Key->OuterConeAngle = FMath::RadiansToDegrees(FMath::Atan(KeyEnds / KeyFar));
            Key->InverseExposureBlend = 1.f;
            Key->Intensity = 0.f;
            Key->LightColor = FColor(255, 232, 212);
            Key->SpecularScale = .35f;
            Key->SourceRadius = 12.f;
            Key->SoftSourceRadius = 24.f;
            Key->IndirectLightingIntensity = 0.f;
            Key->VolumetricScatteringIntensity = 0.f;
            Key->CastShadows = false;
            Key->bAffectReflection = false;
            Key->bAffectTranslucentLighting = false;
            Key->LightingChannels.bChannel0 = false;
            Key->LightingChannels.bChannel1 = false;
            Key->LightingChannels.bChannel2 = true;
            Key->SetVisibleFlag(false);
            Key->SetupAttachment(Holder->GetRootComponent());
            Key->RegisterComponent();
        }
        const FVector From = (Back * .78 + Right * (.62 * KeySide) + FVector(0., 0., .5)).GetSafeNormal();
        if (Key) Key->SetWorldLocationAndRotation(At + From * KeyFar, (-From).ToOrientationQuat());
        // Who walks between the lamp and him would have a round spot of light on his back, as from a torch: it is out while he does.
        if (Aim > 0.f || KeyShines > .01f)
        {
            const FVector Beam = From.GetSafeNormal2D();
            for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
            {
                const ACharacter* const One = Each.Get();
                if (!One || One == Lit || One->IsHidden()) continue;
                const FVector Off = One->GetActorLocation() - At;
                if (Off.SizeSquared2D() > FMath::Square(KeyFar)) continue;
                const double Along = Off.X * Beam.X + Off.Y * Beam.Y;
                if (Along > 35. && FMath::Abs(Off.X * Beam.Y - Off.Y * Beam.X) < 62.) { bCrossed = true; Aim = 0.f; break; }
            }
        }
    }
    KeyShines = !Body ? 0.f : bAtOnce ? Aim : FMath::FInterpTo(KeyShines, Aim, DeltaSeconds, bCrossed ? 14.f : Whom == Lit ? 2.5f : 6.f);
    if (!Key) return 0.f;
    const bool bOn = KeyShines > .01f;
    if (Key->GetVisibleFlag() != bOn) Key->SetVisibility(bOn);
    if (bOn && !FMath::IsNearlyEqual(Key->Intensity, KeyShines, .004f)) Key->SetIntensity(KeyShines);
    return FMath::Min(1.f, KeyShines / KeyDusk);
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
    Key = nullptr;
    KeyOn = nullptr;
    Shines = KeyShines = 0.f;
    bAnybody = bCar = bBroad = false;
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
    if (const bool bWant = CVarFaceNear.GetValueOnGameThread() != 0; bWant != bNear || bWheels != bCar || bRim != bBroad)
    {
        if (bWant != bNear) UE_LOG(LogTemp, Display, TEXT("PALM_FACELIGHT switch near=%d"), bWant ? 1 : 0);
        bNear = bWant;
        Shape(bWheels, bRim);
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
    // Alone in the dark he had none of it, and neither had his car.
    // Close to a car a film camera shows the driver's face, which always needs it. In his own eyes at the wheel it would only lie on the dashboard, and come and go with whoever walks by.
    // One lamp for all who are told of it: what the others on the pavement get by day lay on his car, too, and a green tank in the rain was yellow as long as somebody stood near.
    const float Crowd = bRim || bWheels ? Rim->Crowd() : 1.f;
    const bool bWaits = Rim && Rim->Waits();
    const float Share = bCar && Rim->Close() ? (Seen && Seen->IsA<ACameraActor>() ? 1.f : 0.f)
        : bCar ? FMath::Max(bAnybody ? Crowd : 0.f, Rim->CarFill()) : bShown ? 1.f : FMath::Max(bAnybody ? Crowd : 0.f, bRim ? Rim->Fill() : 0.f);
    const float Face = MindFace(Rim, Eye, Seen && Seen->IsA<ACameraActor>(), DeltaSeconds);        // his face has a lamp of its own, so his shirt gets less of this one
    const float Aim = bWaits ? 0.f : (1.f - .45f * Face) * Share * (Rim ? Rim->Lift() : 1.f) * Want * (bDay ? FMath::Lerp(.4f, .8f, FMath::Min(1.f, bCar ? Rim->CarFill() : 0.f)) : 1.f) * FMath::Lerp(1.f, Night, FMath::SmoothStep(.45f, .85f, PalmCity::Dark(World)));
    // Nobody was lit and now he is, at a cut: there is nothing to fade in from.
    Shines = Fresh > 0.f || (bShown && Shines < .01f) ? Aim : FMath::FInterpTo(Shines, Aim, DeltaSeconds, bWaits ? 6.f : Rim && Rim->Hastes() ? 9.f : 2.5f);
    const bool bOn = Shines > .01f;
    if (Light->GetVisibleFlag() != bOn) Light->SetVisibility(bOn);
    if (!bOn) return;
    if (!FMath::IsNearlyEqual(Light->Intensity, Shines, .004f)) Light->SetIntensity(Shines);
    // A light at the camera is a flash: it takes the shape out of him. So the further away he is, the further it goes to the side and up, some thirty degrees as he sees it.
    // And through a long lens, where he is a street away, it stands eight metres before him.
    FVector To(110., 70., FaceReach);
    if (FVector At; Rim && Rim->Where(At))
    {
        const double Far = FVector::Dist(At, Eye), Near = FMath::Min(Far, 800.);
        Eye += (At - Eye).GetSafeNormal() * (Far - Near);
        // Dark paint gets twice as much as a face, and those on the pavement behind the car were not to look caught by a flash: it ends soon behind the car.
        if (bCar) To = FVector(220., 240., FMath::Min(double(FaceReach), FMath::Sqrt(Near * Near + 325. * 325.) + 600.));
        else To = FVector(FMath::Clamp(.55 * Far, 110., 300.), FMath::Clamp(.42 * Far, 70., 230.), FaceReach);
    }
    Arm = Fresh > 0.f || Arm.Z < 1. ? To : FMath::VInterpTo(Arm, To, DeltaSeconds, 5.f);       // from one to another without a cut it goes over there and does not jump
    if (FMath::Abs(Light->AttenuationRadius - float(Arm.Z)) > 5.f) Light->SetAttenuationRadius(float(Arm.Z));
    Light->SetWorldLocation(Eye + Looking.RotateVector(FVector(0., -Arm.X, 0.)) + FVector(0., 0., Arm.Y));
}
