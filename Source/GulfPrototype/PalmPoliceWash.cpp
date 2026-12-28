// The red and the blue of a police car on what stands round it at night: the bar's own two lamps reach walls, people and the road (Throw). Before that two wide beams went round
// over the houses alone (Shine).
// Neither had shadows, and what they threw went through every wall into the rooms and the next street, as bright on a wall beside the car as five metres off. With palm.Police.Local the lamps of the
// nearest cars have shadows, those of the others end at the walls round them, and beside a wall they are weaker (PalmPoliceLocal.h has the numbers).
#include "PalmPoliceWash.h"
#include "PalmCityState.h"
#include "PalmPoliceLocal.h"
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

TAutoConsoleVariable<int32> CVarPoliceLocal(TEXT("palm.Police.Local"), 1, TEXT("1: the light of a police bar stays in the street it is in. The lamps of the nearest cars have shadows, those of the others end at the walls round them, beside a wall they are weaker, so that red stays red and blue stays blue, and the paint of cars within six metres shows them going over it. 0: no shadows, and the light goes through every wall (as before)"));
TAutoConsoleVariable<int32> CVarPoliceLocalShadows(TEXT("palm.Police.Local.Shadows"), 2, TEXT("So many police cars at the most, the nearest ones, have lamps with shadows; one less while the frames come late. 0: all of them end at the walls instead"));
TAutoConsoleVariable<float> CVarPoliceLocalPaint(TEXT("palm.Police.Local.Paint"), 1.f, TEXT("Times how bright the paint of cars shows the lamps of a police bar. 0: only as before"));
TAutoConsoleVariable<int32> CVarPoliceLocalHold(TEXT("palm.Police.Local.Hold"), 0, TEXT("For a look only. 1: the bars of all police cars stay red, as bright as they get. 2: they stay blue. 0: they flash"));
constexpr double ShadesFar = 5000.;                         // from here on nobody sees what is in whose shadow
constexpr double LookFar = 2000.;                           // so far it looks for walls round the car
constexpr double PaintNear = 3500., PaintCars = 700.;       // from the camera, and from the middle of the police car to the nearest part of another one, which is six metres from its flank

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

    // The rest is for palm.Police.Local.
    TWeakObjectPtr<USpotLightComponent> Open;               // to the side without a wall, while its own two have no shadows
    TWeakObjectPtr<UPointLightComponent> Paint;             // nothing but the paint of cars shows this one
    double Hits[PalmPoliceLocal::Ways][2] = {};             // metres to the first wall. Each way twice, a little apart, and the longer one counts: a palm or a post is in the way of one of them only, and the light goes by it
    double Wall = 0., OpenReach = 0., NearReach = 0.;       // metres: the nearest wall as the light follows it, and where the two without shadows end
    PalmPoliceLocal::FFan Fan;
    int32 LookAt = 0, Shone = -1;                           // the ray that is next, and the side that shone last
    double WishSince = 0., CarsAt = 0.;
    float Most = 0.f;                                       // lux, the most on the nearest wall since the log had it
    bool bLooked = false, bShades = false, bWish = false;
};
TArray<FWash> Washes;

// Red and blue are at their brightest a little before the middle of their half of a turn.
double WashTurns(double Turns)
{
    const int32 Hold = CVarPoliceLocalHold.GetValueOnGameThread();
    return Hold == 1 ? .18 : Hold == 2 ? .68 : Turns;
}

// What a lamp of the bar is now: as it was before, with shadows, or without them and ending at the walls.
enum class EWashFit : uint8 { Before, Shades, Walls };
EWashFit WashFitOf(const UPointLightComponent& Lamp)
{
    return Lamp.CastShadows ? EWashFit::Shades : Lamp.LightFalloffExponent == float(PalmPoliceLocal::NearFalls) ? EWashFit::Walls : EWashFit::Before;
}

// Makes the lamp anew, so only while it is dark.
void WashFit(UPointLightComponent& Lamp, EWashFit Wants)
{
    if (WashFitOf(Lamp) == Wants) return;
    if (Wants != EWashFit::Shades) Lamp.SetCastShadows(false);
    Lamp.SetLightFalloffExponent(Wants == EWashFit::Before ? ThrowFalls : Wants == EWashFit::Walls ? float(PalmPoliceLocal::NearFalls) : float(PalmPoliceLocal::Falls(PalmPoliceLocal::Far)));
    if (Wants != EWashFit::Walls) Lamp.SetAttenuationRadius(Wants == EWashFit::Before ? ThrowReach : float(PalmPoliceLocal::Far * 100.));
    if (Wants == EWashFit::Shades) Lamp.SetCastShadows(true);
}

// The walls round the lamps: all ways when they come on, and after that two rays in a frame, which is once round in less than half a second.
void WashLook(const UWorld& World, const APalmVehicle& V, const FVector& From, FWash& W)
{
    constexpr int32 All = PalmPoliceLocal::Ways * 2;
    const double Yaw = V.GetActorRotation().Yaw;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceLocal), false, &V);
    for (int32 Left = W.bLooked ? 2 : All; Left > 0; --Left, W.LookAt = (W.LookAt + 1) % All)
    {
        const int32 Way = W.LookAt / 2, Turn = W.LookAt % 2;
        const FVector To = From + FRotator(0., Yaw + Way * 360. / PalmPoliceLocal::Ways + (Turn ? 5. : -5.), 0.).Vector() * LookFar;
        FHitResult Hit;
        const bool bHit = World.LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating;
        W.Hits[Way][Turn] = (bHit ? double(Hit.Distance) : LookFar) * .01;
    }
}

// The cars whose paint shows the lamps that are there for it: on a channel of their own, or the wet road would have its white ball again.
struct FWashPainted
{
    TWeakObjectPtr<APalmVehicle> Car;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;
    double Seen = 0.;
};
TArray<FWashPainted> WashPaints;

// True: it was not one of them until now.
bool WashPaint(APalmVehicle& Car, double Now)
{
    if (FWashPainted* const Known = WashPaints.FindByPredicate([&Car](const FWashPainted& Each) { return Each.Car.Get() == &Car; })) { Known->Seen = Now; return false; }
    FWashPainted& New = WashPaints.AddDefaulted_GetRef();
    New.Car = &Car;
    New.Seen = Now;
    TInlineComponentArray<UStaticMeshComponent*> Parts(&Car);
    for (UStaticMeshComponent* const Part : Parts)
    {
        if (!Part || !Part->IsRegistered() || !Part->IsVisible() || !Part->GetStaticMesh() || Part->LightingChannels.bChannel2) continue;
        Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, true);
        New.Parts.Add(Part);
    }
    return true;
}

void WashUnpaint(bool bAll)
{
    for (int32 I = WashPaints.Num() - 1; I >= 0; --I)
    {
        const APalmVehicle* const Car = WashPaints[I].Car.Get();
        const UWorld* const World = Car ? Car->GetWorld() : nullptr;
        if (World && !bAll && FMath::Abs(World->GetTimeSeconds() - WashPaints[I].Seen) < 4.) continue;
        for (const TWeakObjectPtr<UPrimitiveComponent>& Each : WashPaints[I].Parts)
            if (UPrimitiveComponent* const Part = Each.Get()) Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
        WashPaints.RemoveAtSwap(I);
    }
}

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

// The two that a car has only with palm.Police.Local, beside those of its bar.
template <typename TLamp>
TLamp* WashMore(APalmVehicle& V, USceneComponent* Parent)
{
    TLamp* const Lamp = NewObject<TLamp>(&V, NAME_None, RF_Transient);
    Lamp->SetMobility(EComponentMobility::Movable);
    Lamp->SetupAttachment(Parent);
    Lamp->SetUsingAbsoluteRotation(true);
    Lamp->SetUseInverseSquaredFalloff(false);
    Lamp->SetIntensity(0.f);
    Lamp->SetCastShadows(false);
    Lamp->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Lamp->SetVolumetricScatteringIntensity(0.f);
    Lamp->SetIndirectLightingIntensity(0.f);
    Lamp->SetAffectTranslucentLighting(false);
    Lamp->SetVisibility(false);
    return Lamp;
}

void WashHide(FWash& W)
{
    if (USpotLightComponent* const Lamp = W.Open.Get(); Lamp && Lamp->IsVisible()) Lamp->SetVisibility(false);
    if (UPointLightComponent* const Lamp = W.Paint.Get(); Lamp && Lamp->IsVisible()) Lamp->SetVisibility(false);
    W.bLooked = false;
    W.Shone = -1;
}

void WashOff(FWash& W)
{
    WashHide(W);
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

// Where the walls are and what follows from it: how strong its lamps may be, in lux, and whether they have shadows or end at the walls. Turn: how many cars that throw light are nearer to the camera.
float WashRoom(const UWorld& World, const APalmVehicle& V, const USceneComponent& Holder, const FVector& Middle, int32 Turn, bool bCut, FWash& W)
{
    const double Now = World.GetTimeSeconds(), Dt = World.GetDeltaSeconds();
    const bool bFirst = !W.bLooked;
    WashLook(World, V, Holder.GetComponentTransform().TransformPosition(Middle), W);
    double Nearest = LookFar * .01;
    for (const auto& Way : W.Hits) Nearest = FMath::Min(Nearest, FMath::Max(Way[0], Way[1]));
    W.Wall = bFirst || bCut ? Nearest : FMath::FInterpTo(W.Wall, Nearest, Dt, Nearest < W.Wall ? 8. : 3.);
    // Shorter at once, or it shines through the wall; longer by and by, or one sees the edge jump.
    const double Ends = FMath::Min(PalmPoliceLocal::Reach(Nearest), PalmPoliceLocal::NearFar);
    W.NearReach = bFirst || Ends < W.NearReach ? Ends : FMath::FInterpTo(W.NearReach, Ends, Dt, 4.);
    const bool bWish = Turn < CVarPoliceLocalShadows.GetValueOnGameThread() - (PalmCity::Now(&World).Late > .2f ? 1 : 0) && W.Away < ShadesFar;
    if (bWish != W.bWish) { W.bWish = bWish; W.WishSince = Now; }
    // Two cars that are as far off as each other must not take them from one another all the time.
    if (bFirst || bCut || FMath::Abs(Now - W.WishSince) > .8) W.bShades = W.bWish;
    W.bLooked = true;
    return float(PalmPoliceLocal::Strength(W.Wall));
}

// The two lamps beside those of the bar: one for the open side of a car without shadows, and one that only the paint of cars shows. Both are red and blue in turn, for no more than one side of the bar shines at a time.
void WashAlso(const UWorld& World, APalmVehicle& V, USceneComponent& Holder, const FVector (&Lens)[2], const FVector& Along, const FVector& Eye, double Turns, int32 Turn, float Gain, float Strong, FWash& W)
{
    const double Now = World.GetTimeSeconds(), Dt = World.GetDeltaSeconds(), Yaw = V.GetActorRotation().Yaw;
    const int32 Side = FMath::Frac(Turns) < .5 ? 0 : 1;
    const bool bTurned = Side != W.Shone;
    W.Shone = Side;
    const float Swell = FPalmPoliceWash::Beat(Turns, Side) * ThrowShares[Side] * Gain;
    const FVector Middle = (Lens[0] + Lens[1]) * .5;
    const double Swing = FMath::Cos(UE_DOUBLE_TWO_PI * (Turns - .5 * Side));

    USpotLightComponent* Open = W.Open.Get();
    const bool bOpen = W.Bar[Side].IsValid() && WashFitOf(*W.Bar[Side]) == EWashFit::Walls;
    if (bOpen)
    {
        if (!Open)
        {
            W.Open = Open = WashMore<USpotLightComponent>(V, &Holder);
            Open->SetSourceRadius(16.f);
            Open->SetSoftSourceRadius(40.f);
            Open->SetSpecularScale(.05f);           // the wet road has the streaks for that
            Open->RegisterComponent();
        }
        double Free[PalmPoliceLocal::Ways];
        for (int32 I = 0; I < PalmPoliceLocal::Ways; ++I) Free[I] = FMath::Max(W.Hits[I][0], W.Hits[I][1]);
        const double ToEye = FMath::FindDeltaAngleDegrees(Yaw, (Eye - V.GetActorLocation()).Rotation().Yaw);
        const bool bNew = bTurned || !Open->IsVisible();
        PalmPoliceLocal::FFan Fan = W.Fan.Half > 0. ? PalmPoliceLocal::Fan(Free, FMath::RoundToInt32(W.Fan.Yaw * PalmPoliceLocal::Ways / 360.), W.Fan.Half, ToEye) : PalmPoliceLocal::FFan();
        if (const PalmPoliceLocal::FFan Best = bNew ? PalmPoliceLocal::Open(Free, ToEye) : PalmPoliceLocal::FFan(); Best.Worth > Fan.Worth * 1.25) { Fan = Best; W.OpenReach = Best.Reach; }
        W.Fan = Fan;
        W.OpenReach = Fan.Reach < W.OpenReach ? Fan.Reach : FMath::FInterpTo(W.OpenReach, Fan.Reach, Dt, 4.);
        if (bNew)
        {
            const float Falls = float(PalmPoliceLocal::Falls(Fan.Reach));
            if (FMath::Abs(Open->LightFalloffExponent - Falls) > .3f) Open->SetLightFalloffExponent(Falls);
            Open->SetInnerConeAngle(float(Fan.Half * .5));
            Open->SetOuterConeAngle(float(Fan.Half));
            Open->SetLightColor(ThrowTints[Side]);
        }
        Open->SetAttenuationRadius(float(W.OpenReach * 100.));
        Open->SetRelativeLocation(Middle + Along * (70. * Swing) + FVector(0., 0., 70.));
        Open->SetWorldRotation(FRotator(4., Yaw + Fan.Yaw, 0.));
        Open->SetIntensity(Strong * Swell * float(PalmPoliceLocal::OpenShare));
    }
    if (Open && Open->IsVisible() != bOpen) Open->SetVisibility(bOpen);

    // The bar's own lamps hardly show on paint, for the wet road would show them as white balls (above). This one the road never sees: it lights a channel that only people and these cars have, and nothing of it but the glint.
    UPointLightComponent* Paint = W.Paint.Get();
    const float Shows = FMath::Clamp(CVarPoliceLocalPaint.GetValueOnGameThread(), 0.f, 4.f);
    const bool bPaint = Shows > 0.f && Turn < 2 && W.Away < PaintNear;
    if (bPaint)
    {
        if (!Paint)
        {
            W.Paint = Paint = WashMore<UPointLightComponent>(V, &Holder);
            Paint->LightingChannels.bChannel0 = Paint->LightingChannels.bChannel1 = false;
            Paint->LightingChannels.bChannel2 = true;
            Paint->SetAttenuationRadius(float(PalmPoliceLocal::PaintFar * 100.));
            Paint->SetLightFalloffExponent(float(PalmPoliceLocal::PaintFalls));
            Paint->SetSourceRadius(float(PalmPoliceLocal::PaintBall * 100.));
            Paint->DiffuseScale = 0.f;
            Paint->SpecularScale = 1.f;
            Paint->bAffectReflection = false;
            Paint->RegisterComponent();
        }
        if (bTurned || !Paint->IsVisible()) Paint->SetLightColor(ThrowTints[Side]);
        Paint->SetRelativeLocation(Middle + Along * (100. * Swing) + FVector(0., 0., 45.));
        Paint->SetIntensity(float(PalmPoliceLocal::Paint) * Shows * Swell);
        if (FMath::Abs(Now - W.CarsAt) > .5)
        {
            W.CarsAt = Now;
            if (!WashPaint(V, Now))
            {
                TArray<FOverlapResult> Round;
                World.OverlapMultiByObjectType(Round, V.GetActorLocation(), FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(PaintCars));
                for (const FOverlapResult& Each : Round) if (APalmVehicle* const Car = Cast<APalmVehicle>(Each.GetActor()); Car && Car != &V && !Car->IsHidden() && WashPaint(*Car, Now)) break;      // one more each time, for all its parts are made anew
            }
        }
    }
    if (Paint && Paint->IsVisible() != bPaint) Paint->SetVisibility(bPaint);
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
    Turns = WashTurns(Turns);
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
    Lamp.SetCastShadows(false);                                     // those of palm.Police.Local get theirs in Throw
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
    FVector Eye = V.GetActorLocation();
    PalmViews::FPicture Seen[2];
    for (int32 I = World ? PalmViews::Of(*World, Seen) : 0; I-- > 0;)
    {
        const double Away = FVector::Dist(Seen[I].At, V.GetActorLocation());
        if (Away < W.Away) { W.Away = Away; Eye = Seen[I].At; }
        if (((V.GetActorLocation() - Seen[I].At) | Seen[I].Ahead) > 0.) Mirrors = FMath::Min(Mirrors, Away < 1500. && Seen[I].At.Z - GroundZ < 120. ? .04f : Away < 800. ? .12f : .05f);
    }
    const bool bCut = FMath::Abs(W.Away - AwayWas) > 400.;         // from another place all at once: nobody sees what changes in this frame
    const int32 Turn = WashNearer(W);
    const bool bNear = bShines && Dusk > 0.f && Turn < (PalmCity::Now(World).Late > .2f ? 2 : ThrowMost);
    W.Share = FMath::FInterpConstantTo(W.Share, bNear ? float(1. - FMath::SmoothStep(ThrowFull, ThrowFrom, W.Away)) * ThrowTurn[Turn] : 0.f, World ? World->GetDeltaSeconds() : 0.f, 3.f);
    const bool bOn = W.Share > .01f;
    const FVector Along = (Lens[1] - Lens[0]).GetSafeNormal();
    Turns = WashTurns(Turns);
    const bool bHeld = CVarPoliceLocalHold.GetValueOnGameThread() != 0;
    USceneComponent* const Holder = Lamps[0].IsValid() ? Lamps[0]->GetAttachParent() : nullptr;
    const bool bLocal = bOn && Holder && CVarPoliceLocal.GetValueOnGameThread() != 0;
    const float Strong = bLocal ? WashRoom(*World, V, *Holder, (Lens[0] + Lens[1]) * .5 + FVector(0., 0., 70.), Turn, bCut, W) : ThrowLux;
    if (!bLocal) WashHide(W);
    for (int32 K = 0; K < 2; ++K)
    {
        W.Flash[K] = 0.f;
        UPointLightComponent* const Lamp = Lamps[K].Get();
        if (!Lamp) continue;
        W.Bar[K] = Lamp;
        if (Lamp->IsVisible() != bOn) Lamp->SetVisibility(bOn);
        if (!bOn) continue;
        const float Swell = Beat(Turns, K);
        // Whatever makes the lamp anew waits for the dark between two flashes.
        const bool bDark = bCut || bHeld || Swell <= 0.f || W.Share < .15f;
        if (bDark) WashFit(*Lamp, !bLocal ? EWashFit::Before : W.bShades ? EWashFit::Shades : EWashFit::Walls);
        if (bDark && FMath::Abs(Lamp->SpecularScale - Mirrors) > .01f) Lamp->SetSpecularScale(Mirrors);
        const EWashFit Fit = WashFitOf(*Lamp);
        const float Lit = Strong * ThrowShares[K] * Gain * W.Share * Swell;
        if (Fit == EWashFit::Walls) Lamp->SetAttenuationRadius(float(W.NearReach * 100.));
        Lamp->SetIntensity(Fit == EWashFit::Walls ? Lit * float(PalmPoliceLocal::NearShare) : Lit);      // at nothing the renderer leaves it out
        // While it shines the lamp goes from one side of the car to the other, as the mirror in such a bar throws it, so the light wanders over a face and over the wet road. One with shadows stays at its
        // end of the bar: beside a car that stands the shadows of the houses are then drawn once for each flash and not in every frame, and from red to blue they jump to the other side anyway.
        const FVector Place = Lens[K] + Along * (Fit == EWashFit::Shades ? (K == 0 ? -25. : 25.) : 70. * FMath::Cos(UE_DOUBLE_TWO_PI * (Turns - .5 * K))) + FVector(0., 0., 70.);
        if (Swell > 0.f && !Lamp->GetRelativeLocation().Equals(Place, .1)) Lamp->SetRelativeLocation(Place);
        W.Flash[K] = Swell * W.Share * Gain;
        if (const USceneComponent* const Parent = Lamp->GetAttachParent()) W.Lens[K] = Parent->GetComponentTransform().TransformPosition(Lens[K]);
        if (bLocal) W.Most = FMath::Max(W.Most, Lit * float(Fit == EWashFit::Walls ? PalmPoliceLocal::NearShare * PalmPoliceLocal::Share(W.Wall, FMath::Max(W.NearReach, .1), PalmPoliceLocal::NearFalls)
            : PalmPoliceLocal::Share(W.Wall, PalmPoliceLocal::Far, PalmPoliceLocal::Falls(PalmPoliceLocal::Far))));
    }
    if (bLocal) WashAlso(*World, V, *Holder, Lens, Along, Eye, Turns, Turn, Gain * W.Share, Strong, W);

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
    const auto LuxAt = [bLocal, Strong](double Away) { return bLocal ? Strong * float(PalmPoliceLocal::Share(Away * .01, PalmPoliceLocal::Far, PalmPoliceLocal::Falls(PalmPoliceLocal::Far))) : ThrowAt(Away); };
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELIGHT units=%d lamps=%d unit=%s night=%.2f share=%.2f red=%.2f blue=%.2f him=%.0f lux=%.2f people12=%d cars12=%d wall5=%.1f wall10=%.1f wall15=%.1f t=%.2f"), Units, Units * 2, *V.GetName(), Dusk, W.Share,
        Lamps[0].IsValid() ? Lamps[0]->Intensity : 0.f, Lamps[1].IsValid() ? Lamps[1]->Intensity : 0.f, Off, LuxAt(Off) * Gain * W.Share, People.Num(), Cars.Num(), LuxAt(500.) * Gain, LuxAt(1000.) * Gain, LuxAt(1500.) * Gain, Now);
    if (!bLocal) return;
    int32 Shaded = 0, Ended = 0;
    for (const FWash& Each : Washes) if (Each.Frame + 2 > GFrameCounter && Each.Share > .01f && Each.bLooked) ++(Each.bShades ? Shaded : Ended);
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOCAL shadows=%d end_at_walls=%d paint_cars=%d unit=%s fit=%s wall=%.1f lamp=%.2f most_on_wall=%.2f before=%.2f near_reach=%.1f open=%.0f+-%.0f reach=%.1f rays=2 t=%.2f"), Shaded, Ended, WashPaints.Num(), *V.GetName(),
        W.bShades ? TEXT("shadows") : TEXT("walls"), W.Wall, Strong, W.Most, ThrowAt(W.Wall * 100.) * ThrowShares[1] * Gain * W.Share, W.bShades ? PalmPoliceLocal::Far : W.NearReach, W.Fan.Yaw, W.bShades ? 0. : W.Fan.Half, W.bShades ? 0. : W.OpenReach, Now);
    W.Most = 0.f;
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
    if (!WashPaints.IsEmpty()) WashUnpaint(CVarPoliceLocal.GetValueOnGameThread() == 0);
}

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs CmdPoliceLocalTry(TEXT("palm.Police.Local.Try"), TEXT("palm.Police.Local.Try CM: the car he sits in goes sideways until there are so many centimetres between its flank and the nearest wall beside it. For a look only"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
        APalmVehicle* const V = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
        if (!V || Args.IsEmpty()) { UE_LOG(LogTemp, Warning, TEXT("PALM_POLICELOCAL try: he sits in no car, or no distance was given")); return; }
        const FBox Box = V->CalculateComponentsBoundingBoxInLocalSpace(false);
        const FVector Right = V->GetActorRightVector().GetSafeNormal2D(), At = V->GetActorLocation(), From = At + FVector(0., 0., 120.);
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceLocalTry), false, V);
        FHitResult Wall;
        double Side = 0.;
        for (const double Each : { -1., 1. })
            if (FHitResult Hit; World->LineTraceSingleByObjectType(Hit, From, From + Right * (Each * 2500.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating && (Side == 0. || Hit.Distance < Wall.Distance)) { Wall = Hit; Side = Each; }
        if (Side == 0.) { UE_LOG(LogTemp, Warning, TEXT("PALM_POLICELOCAL try: no wall beside the car")); return; }
        const double Gap = FCString::Atod(*Args[0]), Moves = Wall.Distance - (Side > 0. ? Box.Max.Y : -Box.Min.Y) - Gap;
        const bool bWent = V->TeleportTo(At + Right * (Side * Moves) + FVector(0., 0., 10.), V->GetActorRotation(), false, true);
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICELOCAL try gap=%.0f went=%d moved=%.0f side=%s wall=(%.0f,%.0f,%.0f) faces=(%.2f,%.2f) car=(%.0f,%.0f,%.0f)"), Gap, bWent ? 1 : 0, Side * Moves, Side > 0. ? TEXT("right") : TEXT("left"),
            Wall.ImpactPoint.X, Wall.ImpactPoint.Y, Wall.ImpactPoint.Z, Wall.ImpactNormal.X, Wall.ImpactNormal.Y, V->GetActorLocation().X, V->GetActorLocation().Y, V->GetActorLocation().Z);
    }));
#endif
