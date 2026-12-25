// The red and the blue of a police car on what stands round it at night: the bar's own two lamps reach walls, people and the road (Throw). Before that two wide beams went round
// over the houses alone (Shine).
#include "PalmPoliceWash.h"
#include "PalmCityState.h"
#include "PalmVehicle.h"
#include "PalmViews.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<float> CVarPoliceWash(TEXT("palm.Police.Wash"), 1.f, TEXT("0: the bar of a police car lights only the street beside it (as before). 1: from dusk on its red and its blue go round over the houses, the palms and whoever stands there. Also times how bright they are"));

TAutoConsoleVariable<float> CVarPoliceThrow(TEXT("palm.Police.Throw"), 1.f, TEXT("1: from dusk on the bar of a police car lights walls, people, other cars, its own roof and the wet road, red and blue in turn, strong beside it and faint at twenty metres, and its lenses are red and blue and not white. 0: small lamps for the street beside it and two beams for the houses (as before). Also times how bright it is"));

// One lamp of these shines at a time where there were three, and a car more has them for that.
constexpr int32 ThrowMost = 3;
constexpr double ThrowFull = 6000., ThrowFrom = 8500.;
// Five at five metres, three and a half at eight, a little over one at twelve and next to nothing at fifteen, so that a wall is deep in colour by the car and its own colour at the far end; a street lamp gives one
// or two below it. With a quarter more of it the whole street was blue and then red, down to the spray of the wheels.
constexpr float ThrowLux = 7.f, ThrowReach = 2600.f, ThrowFalls = 7.f;
constexpr float ThrowTurn[3] = { 1.f, .8f, .65f };          // the nearest, the next and the third: when they stand round him, each of them adds to the others
const FLinearColor ThrowTints[2] = { FLinearColor(1.f, .03f, .015f), FLinearColor(.05f, .24f, 1.f) };
constexpr float ThrowShares[2] = { 1.f, 1.15f };            // the eye takes so deep a blue for darker

constexpr int32 WashMost = 2;                               // only the nearest cars, for each beam costs a little
constexpr double WashFull = 6500., WashFrom = 9000.;        // whole so near to the camera, and gone so far from it, in centimetres
constexpr float WashLux = 6.f, WashReach = 2700.f;          // on a house at twelve metres three are left: a third as much as the searchlight throws there, and it is red and not white
const FLinearColor WashTints[2] = { FLinearColor(1.f, .02f, .01f), FLinearColor(.02f, .13f, 1.f) };

struct FWash
{
    TWeakObjectPtr<APalmVehicle> Of;
    TWeakObjectPtr<USpotLightComponent> Lamp[2];
    TWeakObjectPtr<UPointLightComponent> Bar[2];            // its own two lamps, while they throw light
    FVector Lens[2] = { FVector::ZeroVector, FVector::ZeroVector };
    float Flash[2] = { 0.f, 0.f }, GroundZ = 0.f;
    double Away = 0.;
    float Share = 0.f;
    uint64 Frame = 0;
};
TArray<FWash> Washes;

FWash& WashOf(APalmVehicle& V)
{
    if (FWash* const Known = Washes.FindByPredicate([&V](const FWash& Each) { return Each.Of.Get() == &V; })) return *Known;
    Washes.RemoveAll([](const FWash& Each) { return !Each.Of.IsValid(); });
    FWash& W = Washes.AddDefaulted_GetRef();
    W.Of = &V;
    return W;
}

// So many cars that light the street now are nearer to the camera.
int32 WashNearer(const FWash& W)
{
    int32 Nearer = 0;
    for (const FWash& Each : Washes) Nearer += &Each != &W && Each.Frame + 2 > GFrameCounter && Each.Away < W.Away ? 1 : 0;
    return Nearer;
}

float ThrowAt(double Away) { return ThrowLux * FMath::Pow(float(FMath::Max(1. - FMath::Square(Away / ThrowReach), 0.)), ThrowFalls); }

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
    for (int32 K = 0; K < 2; ++K)
    {
        if (UPointLightComponent* const Lamp = W.Bar[K].Get()) Lamp->SetIntensity(0.f);
        W.Bar[K].Reset();
        W.Flash[K] = 0.f;
    }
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
    W = &WashOf(V);
    W->Frame = GFrameCounter;
    W->Away = FVector::Dist(PC->PlayerCameraManager->GetCameraLocation(), V.GetActorLocation());
    const int32 Most = PalmCity::Now(World).Late > .2f ? 1 : WashMost;
    const float Wants = WashNearer(*W) < Most ? Night * float(1. - FMath::SmoothStep(WashFull, WashFrom, W->Away)) : 0.f;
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

float FPalmPoliceWash::Night(const UWorld* World)
{
    return World && CVarPoliceThrow.GetValueOnGameThread() > 0.f ? FMath::Clamp((PalmCity::Dark(World) - .15f) / .2f, 0.f, 1.f) : 0.f;      // whole at a quarter past seven, while there is still colour in the sky
}

// Half a turn for each side, with a dip in the middle: the double beat of such a bar, and yet the wall goes dark no more than three times a second.
float FPalmPoliceWash::Beat(double Turns, int32 Side)
{
    const double Phase = 2. * FMath::Frac(Turns - .5 * Side);
    return Phase <= 0. || Phase >= 1. ? 0.f : float(FMath::Pow(FMath::Sin(UE_DOUBLE_PI * Phase), .65) * (1. - .45 * FMath::Exp(-FMath::Square((Phase - .5) / .09))));       // so that between the two colours one sees the street's own
}

void FPalmPoliceWash::Dress(UPointLightComponent& Lamp, int32 Side, bool bThrows, float RadiusWas, const FLinearColor& TintWas)
{
    // Not with the square of the way: the roof under it would be white long before a wall across the street showed anything.
    Lamp.SetUseInverseSquaredFalloff(!bThrows);
    if (bThrows) Lamp.SetLightFalloffExponent(ThrowFalls);
    Lamp.SetAttenuationRadius(bThrows ? ThrowReach : RadiusWas);
    Lamp.SetLightColor(bThrows ? ThrowTints[Side] : TintWas);
    // Wide and soft, or every stone in the asphalt has a spark of its own that comes and goes.
    Lamp.SetSourceRadius(bThrows ? 16.f : 12.f);
    Lamp.SetSoftSourceRadius(bThrows ? 40.f : 0.f);
    Lamp.SetSpecularScale(bThrows ? .6f : 1.f);
    Lamp.SetIndirectLightingIntensity(bThrows ? 0.f : 1.f);         // bounced light comes a quarter of a second late, and that is the other colour
    Lamp.SetIntensity(0.f);
}

void FPalmPoliceWash::Throw(APalmVehicle& V, const TWeakObjectPtr<UPointLightComponent> (&Lamps)[2], const FVector (&Lens)[2], const float (&Shines)[2], bool bShines, double Turns, double GroundZ)
{
    const UWorld* const World = V.GetWorld();
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    const float Dusk = Night(World), Gain = FMath::Clamp(CVarPoliceThrow.GetValueOnGameThread(), 0.f, 8.f) * (.25f + .75f * Dusk);
    FWash& W = WashOf(V);
    W.Frame = GFrameCounter;
    W.GroundZ = float(GroundZ);
    // Seen from low down and close by, the mirror image of this lamp on a wet road was one white ball, fifty times as bright as a wall, and from a street away a smooth white egg, brighter than
    // the lamp over it. The streaks draw it (PalmWetGlow.cpp), broken by the water; the lamp itself adds only a soft red and blue under them. Of two pictures in the window the one that needs it least decides.
    const double AwayWas = W.Away;
    W.Away = ThrowFrom;
    float Mirrors = .12f;
    PalmViews::FPicture Seen[2];
    for (int32 I = World ? PalmViews::Of(*World, Seen) : 0; I-- > 0;)
    {
        const double Away = FVector::Dist(Seen[I].At, V.GetActorLocation());
        W.Away = FMath::Min(W.Away, Away);
        if (((V.GetActorLocation() - Seen[I].At) | Seen[I].Ahead) > 0.) Mirrors = FMath::Min(Mirrors, Away < 1500. && Seen[I].At.Z - GroundZ < 120. ? .04f : Away < 800. ? .12f : .05f);
    }
    const bool bCut = FMath::Abs(W.Away - AwayWas) > 400.;         // from another place all at once: nobody sees what changes in this frame
    const int32 Turn = WashNearer(W);
    const bool bNear = bShines && Dusk > 0.f && Turn < (PalmCity::Now(World).Late > .2f ? 2 : ThrowMost);
    W.Share = FMath::FInterpConstantTo(W.Share, bNear ? float(1. - FMath::SmoothStep(ThrowFull, ThrowFrom, W.Away)) * ThrowTurn[Turn] : 0.f, World ? World->GetDeltaSeconds() : 0.f, 3.f);
    const bool bOn = W.Share > .01f;
    const FVector Along = (Lens[1] - Lens[0]).GetSafeNormal();
    for (int32 K = 0; K < 2; ++K)
    {
        W.Flash[K] = 0.f;
        UPointLightComponent* const Lamp = Lamps[K].Get();
        if (!Lamp) continue;
        W.Bar[K] = Lamp;
        if (Lamp->IsVisible() != bOn) Lamp->SetVisibility(bOn);
        if (!bOn) continue;
        // While it shines the lamp goes from one side of the car to the other, as the mirror in such a bar throws it, so the light wanders over a face and over the wet road.
        const double Way = UE_DOUBLE_TWO_PI * (Turns - .5 * K);
        const float Swell = Beat(Turns, K);
        if ((bCut || Swell <= 0.f || W.Share < .15f) && FMath::Abs(Lamp->SpecularScale - Mirrors) > .01f) Lamp->SetSpecularScale(Mirrors);     // makes the lamp anew, so in the dark between two flashes
        Lamp->SetIntensity(ThrowLux * ThrowShares[K] * Gain * W.Share * Swell);      // at nothing the renderer leaves it out
        if (Swell > 0.f) Lamp->SetRelativeLocation(Lens[K] + Along * (70. * FMath::Cos(Way)) + FVector(0., 0., 70.));
        W.Flash[K] = Swell * W.Share * Gain;
        if (const USceneComponent* const Parent = Lamp->GetAttachParent()) W.Lens[K] = Parent->GetComponentTransform().TransformPosition(Lens[K]);
    }

    static double NextSay = 0.;
    const double Now = World ? World->GetTimeSeconds() : 0.;
    if (!bOn || (Now < NextSay && NextSay < Now + 5.)) return;
    NextSay = Now + 2.;
    // Whom it reaches, for the log alone.
    TArray<FOverlapResult> Round;
    World->OverlapMultiByObjectType(Round, V.GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(1200.f));
    TSet<const AActor*> People, Cars;
    for (const FOverlapResult& Each : Round) if (const AActor* const Who = Each.GetActor(); Who && Who != &V) (Who->IsA<ACharacter>() ? People : Cars).Add(Who);
    int32 Units = 0;
    for (const FWash& Each : Washes) Units += Each.Frame + 2 > GFrameCounter && Each.Share > .01f ? 1 : 0;
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    const double Off = Him ? FVector::Dist(Him->GetActorLocation(), V.GetActorLocation()) : 0.;
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELIGHT units=%d lamps=%d unit=%s night=%.2f share=%.2f red=%.2f blue=%.2f him=%.0f lux=%.2f people12=%d cars12=%d wall5=%.1f wall10=%.1f wall15=%.1f t=%.2f"), Units, Units * 2, *V.GetName(), Dusk, W.Share,
        Lamps[0].IsValid() ? Lamps[0]->Intensity : 0.f, Lamps[1].IsValid() ? Lamps[1]->Intensity : 0.f, Off, ThrowAt(Off) * Gain * W.Share, People.Num(), Cars.Num(), ThrowAt(500.) * Gain, ThrowAt(1000.) * Gain, ThrowAt(1500.) * Gain, Now);
}

void FPalmPoliceWash::Flashes(int32 Cars, TArray<FPalmPoliceFlash>& Out)
{
    Out.Reset();
    TArray<const FWash*, TInlineAllocator<8>> Lit;
    for (const FWash& Each : Washes) if (Each.Frame + 2 > GFrameCounter && Each.Share > .01f && Each.Bar[0].IsValid() && Each.Of.IsValid()) Lit.Add(&Each);
    Lit.Sort([](const FWash& A, const FWash& B) { return A.Away < B.Away; });
    for (int32 I = 0; I < FMath::Min(Lit.Num(), Cars); ++I)
        for (int32 K = 0; K < 2; ++K)
            Out.Add({Lit[I]->Of, Lit[I]->Lens[K], ThrowTints[K], Lit[I]->Flash[K] * ThrowShares[K], Lit[I]->GroundZ, K, Lit[I]->Away});
}

void FPalmPoliceWash::Rest()
{
    for (FWash& Each : Washes) if (Each.Frame + 2 < GFrameCounter) WashOff(Each);
}
