// The helicopter of the police: how it flies, its light, and what is seen from it.
#include "PalmPoliceHeli.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmBelief.h"
#include "PalmBlastFx.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmImpactFeedback.h"
#include "PalmPackBlast.h"
#include "PalmPoliceBeam.h"
#include "PalmPopulation.h"
#include "PalmPuffs.h"
#include "PalmSound.h"
#include "PalmSquad.h"
#include "PalmText.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundAttenuation.h"

namespace
{
TAutoConsoleVariable<int32> CVarPoliceHeli(TEXT("palm.Police.Heli"), 1, TEXT("0: no helicopter of the police comes (as before). 1: from four stars on one comes, in the dark with a light"));
TAutoConsoleVariable<int32> CVarPoliceHeliStars(TEXT("palm.Police.Heli.Stars"), 4, TEXT("From so many stars on the helicopter of the police comes"));
TAutoConsoleVariable<int32> CVarPoliceHeliEyes(TEXT("palm.Police.Heli.Eyes"), 1, TEXT("0: those in the helicopter only light the street. 1: they see him from above, and all the others know it from them"));
TAutoConsoleVariable<float> CVarPoliceHeliGlow(TEXT("palm.Police.Heli.Glow"), 1.f, TEXT("Times how bright the light of the police helicopter is"));
TAutoConsoleVariable<int32> CVarPoliceHeliFall(TEXT("palm.Police.Heli.Fall"), 0, TEXT("1: the police helicopter that is in the air now falls, as if a rocket had hit it. For films"));
TAutoConsoleVariable<float> CVarPoliceHeliHigh(TEXT("palm.Police.Heli.High"), 1900.f, TEXT("How high over the street the police helicopter flies where no house is in its way, in centimetres"));

constexpr double HeliFrom = 26000., HeliGone = 25000.;          // so far off it appears, and so far off it is gone, in centimetres
constexpr double HeliRound = 7400., HeliSeeks = 4000.;          // so far from him it stays, or from the place where they look for him
constexpr double HeliOver = 1000.;                              // and so far over every roof
constexpr double HeliTop = 6000., HeliPush = 620.;              // how fast it is, and how hard it speeds up and slows down
constexpr double HeliCalls = 5., HeliFuel = 120., HeliTires = 50., HeliRests = 45., HeliTurns = 7.;     // seconds: until it comes, stays at the most, looks in vain, is away, and is away when there was nobody left to look for
constexpr double HeliBlast = 750.;                              // a blast so near brings it down
constexpr double HeliSeen = 14000.;                             // from so far off they know him
constexpr double HeliLux = 9., HeliMost = 75000.;                // so bright where it falls, and the most candelas for it
constexpr float HeliInner = 2.6f, HeliOuter = 5.6f, HeliHolds = .35f;     // how wide it is, and how little it loses on its way
constexpr int32 HeliPlaces = 8, HeliCards = 5;
const FVector HeliMiddle(0., 0., 170.), HeliLamp(373., 0., 42.), HeliMast(147., 0., 315.), HeliBoom(-462., -24.91, 255.);       // on the model, from the ground under its middle

const TCHAR* const HeliAssets[] = { TEXT("/Game/PalmVehicles/HeliPolice/SM_HeliPolice.SM_HeliPolice"), TEXT("/Game/PalmVehicles/HeliPolice/SM_HeliPolice_MainRotor.SM_HeliPolice_MainRotor"),
    TEXT("/Game/PalmVehicles/HeliPolice/SM_HeliPolice_TailRotor.SM_HeliPolice_TailRotor") };

enum class EHeliDoes : uint8 { Nothing, Flies, Leaves, Falls, Burns };
enum EHeliCard : int32 { HeliGlass, HeliBeacon, HeliStrobe, HeliSide, HeliHalo };

struct FHeliPlace { double Roof = 0.; bool bClear = false, bKnown = false; };

struct FPoliceHeli
{
    TWeakObjectPtr<UWorld> World;
    TSharedPtr<FStreamableHandle> Loads;
    TWeakObjectPtr<AActor> Holder;
    TWeakObjectPtr<UBoxComponent> Hull;
    TWeakObjectPtr<UStaticMeshComponent> Body, Main, Tail, Disc, Cards[HeliCards];
    TWeakObjectPtr<UMaterialInstanceDynamic> DiscLook, Glows[HeliCards];
    float Shown[HeliCards] = {};        // as bright as each of them has been told to be
    TWeakObjectPtr<USpotLightComponent> Light;
    TWeakObjectPtr<UPointLightComponent> Red;
    TWeakObjectPtr<UAudioComponent> Blades, Whine;
    FPalmPoliceShaft Shaft;

    EHeliDoes Does = EHeliDoes::Nothing;
    FVector At = FVector::ZeroVector, Goes = FVector::ZeroVector, Push = FVector::ZeroVector;       // its middle
    double Yaw = 0., YawRate = 0., Pitch = 0., Roll = 0., Turn = 0., Floor = 0.;
    FHeliPlace Places[HeliPlaces];
    double Under[4] = {};               // the roofs under it and before it
    int32 Place = 0, Ask = 0, Look = 0;
    double SwapAt = 0., HidSince = -1.;

    FVector Aim = FVector::ZeroVector, Way = FVector::ForwardVector;
    double Free = 0., Reach = 0., Sweep = 0.;
    float Share = 0.f, Power = 0.f;

    double CalledAt = -1., CameAt = 0., OverAt = -1., NextAt = 0., LookAt = 0., SaidAt = -100.;
    double FellAt = 0., FireAt = 0., SmokeDue = 0., Spin = 0.;
    FVector Clear = FVector::ZeroVector;                    // where there is room for it on the ground, and when it will be there
    double DownAt = 0.;
    bool bClears = false;
    uint32 Heard = 0;
    int32 Cloud = 0;
    float Aware = 0.f;
    bool bHas = false, bNone = false, bSaidHas = false;
} HeliSet;

UStaticMeshComponent* HeliPart(AActor& Holder, UStaticMesh* Mesh, const FVector& At)
{
    UStaticMeshComponent* const Part = NewObject<UStaticMeshComponent>(&Holder, NAME_None, RF_Transient);
    Part->SetMobility(EComponentMobility::Movable);
    Part->SetStaticMesh(Mesh);
    Part->SetRelativeLocation(At);
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetGenerateOverlapEvents(false);
    Part->SetCanEverAffectNavigation(false);
    Part->SetCastShadow(false);
    Part->SetReceivesDecals(false);
    Part->bAffectDistanceFieldLighting = false;
    Part->bAffectDynamicIndirectLighting = false;
    Part->SetVisibleInRayTracing(false);
    Part->SetupAttachment(Holder.GetRootComponent());
    return Part;
}

void HeliVoice(TWeakObjectPtr<UAudioComponent>& Out, USceneComponent& On, FName Name)
{
    UAudioComponent* const Voice = UPalmSound::Loop(&On, Name);
    Out = Voice;
    if (!Voice) return;
    // One hears it long before one sees it.
    if (Voice->AttenuationSettings)
    {
        Voice->bOverrideAttenuation = true;
        Voice->AttenuationOverrides = Voice->AttenuationSettings->Attenuation;
        Voice->AttenuationOverrides.AttenuationShapeExtents = FVector(3000., 0., 0.);
        Voice->AttenuationOverrides.FalloffDistance = 32000.f;
        Voice->AttenuationOverrides.LPFRadiusMin = 7000.f;
        Voice->AttenuationOverrides.LPFRadiusMax = 28000.f;
    }
    Voice->SetVolumeMultiplier(.01f);
}

// The blades go too fast to be seen as blades: over them lies the disc that the other helicopter has.
void HeliDisc(FPoliceHeli& H, AActor& Holder)
{
    UStaticMesh* const Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    UMaterialInterface* const Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_RotorDisc.M_PalmHeli_RotorDisc"));
    if (!Cone || !Look) return;
    const FBoxSphereBounds Shape = Cone->GetBounds();
    const double Top = Shape.Origin.Z + Shape.BoxExtent.Z, High = FMath::Max(Shape.BoxExtent.Z * 2., 1.), Radius = 547., Rise = 16.;
    UStaticMeshComponent* const Disc = HeliPart(Holder, Cone, HeliMast - HeliMiddle);
    UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Look, Disc);
    Own->SetScalarParameterValue(TEXT("Blades"), 4.f);
    Own->SetScalarParameterValue(TEXT("Floor"), .015f);
    Own->SetScalarParameterValue(TEXT("ViewGain"), 4.5f);
    Own->SetScalarParameterValue(TEXT("Fade"), .9f);
    Own->SetScalarParameterValue(TEXT("TipWeight"), .35f);
    Own->SetScalarParameterValue(TEXT("ShapeRadius"), float(FMath::Max(Shape.BoxExtent.X, Shape.BoxExtent.Y)));
    Own->SetScalarParameterValue(TEXT("ShapeTop"), float(Top));
    Own->SetScalarParameterValue(TEXT("ShapeBottom"), float(Shape.Origin.Z - Shape.BoxExtent.Z));
    Own->SetVectorParameterValue(TEXT("DiscColor"), FLinearColor(.003f, .003f, .003f));
    Disc->SetMaterial(0, Own);
    // Its tip points down: blades that carry bend up.
    Disc->SetRelativeScale3D(FVector(Radius / 50., Radius / 50., -Rise / High));
    Disc->SetRelativeLocation(HeliMast - HeliMiddle + FVector(0., 0., Top * Rise / High));
    Disc->RegisterComponent();
    H.Disc = Disc;
    H.DiscLook = Own;
}

bool HeliMake(FPoliceHeli& H, UWorld& World)
{
    UStaticMesh* Meshes[3] = {};
    for (int32 I = 0; I < 3; ++I) Meshes[I] = LoadObject<UStaticMesh>(nullptr, HeliAssets[I]);
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* const Holder = Meshes[0] ? World.SpawnActor<AActor>(Params) : nullptr;
    if (!Holder)
    {
        H.bNone = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI none: model=%d"), Meshes[0] ? 1 : 0);
        return false;
    }
    USceneComponent* const Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Root->SetMobility(EComponentMobility::Movable);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    H.Holder = Holder;

    // The model looks back over its tail, as all vehicles of the game do. By day its shadow runs over the street.
    UStaticMeshComponent* const Body = HeliPart(*Holder, Meshes[0], -HeliMiddle);
    Body->SetRelativeRotation(FRotator(0., 180., 0.));
    Body->SetCastShadow(PalmCity::Now(&World).Late <= .2f);
    Body->RegisterComponent();
    H.Body = Body;
    // Only rockets and bullets meet it in the air.
    UBoxComponent* const Hull = NewObject<UBoxComponent>(Holder, NAME_None, RF_Transient);
    Hull->SetMobility(EComponentMobility::Movable);
    Hull->SetBoxExtent(FVector(430., 130., 150.));
    Hull->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Hull->SetCollisionObjectType(ECC_WorldDynamic);
    Hull->SetCollisionResponseToAllChannels(ECR_Ignore);
    Hull->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
    Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Hull->SetGenerateOverlapEvents(false);
    Hull->SetCanEverAffectNavigation(false);
    Hull->SetupAttachment(Root);
    Hull->RegisterComponent();
    H.Hull = Hull;
    if (Meshes[1]) { UStaticMeshComponent* const Part = HeliPart(*Holder, Meshes[1], HeliMast - HeliMiddle); Part->RegisterComponent(); H.Main = Part; }
    if (Meshes[2]) { UStaticMeshComponent* const Part = HeliPart(*Holder, Meshes[2], HeliBoom - HeliMiddle); Part->RegisterComponent(); H.Tail = Part; }
    HeliDisc(H, *Holder);

    USpotLightComponent* const Light = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetUseInverseSquaredFalloff(false);
    Light->SetLightFalloffExponent(HeliHolds);
    Light->SetIntensity(0.f);
    Light->SetLightColor(FLinearColor(.9f, .95f, 1.f));
    Light->SetInnerConeAngle(HeliInner);
    Light->SetOuterConeAngle(HeliOuter);
    Light->SetAttenuationRadius(8000.f);
    Light->SetCastShadows(false);
    Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Light->SetVolumetricScatteringIntensity(0.f);
    Light->SetIndirectLightingIntensity(0.f);
    Light->SetAffectTranslucentLighting(false);
    Light->SetSpecularScale(.002f);        // a wet road threw it back as one white patch as wide as the road, and with twenty times this still as a white egg behind his car
    Light->SetVisibility(false);
    Light->SetupAttachment(Root);
    Light->RegisterComponent();
    H.Light = Light;

    // The red one under its belly throws a little on its own skids and its tail, or nobody would see at night what flies there.
    UPointLightComponent* const Red = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
    Red->SetMobility(EComponentMobility::Movable);
    Red->SetIntensityUnits(ELightUnits::Candelas);
    Red->SetUseInverseSquaredFalloff(true);
    Red->SetIntensity(28.f);
    Red->SetLightColor(FLinearColor(1.f, .06f, .03f));
    Red->SetAttenuationRadius(750.f);
    Red->SetSourceRadius(8.f);
    Red->SetCastShadows(false);
    Red->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
    Red->SetVolumetricScatteringIntensity(0.f);
    Red->SetIndirectLightingIntensity(0.f);
    Red->SetAffectTranslucentLighting(false);
    Red->SetRelativeLocation(FVector(-90., 0., -40.) - HeliMiddle);
    Red->SetVisibility(false);
    Red->SetupAttachment(Root);
    Red->RegisterComponent();
    H.Red = Red;

    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    for (int32 I = 0; I < HeliCards && Plane && Glow; ++I)
    {
        UStaticMeshComponent* const Card = HeliPart(*Holder, Plane, FVector::ZeroVector);
        UMaterialInstanceDynamic* const Own = UMaterialInstanceDynamic::Create(Glow, Card);
        // Its heart is white and goes by Glow alone: much tint and little glow, or a red lamp is a white one.
        Own->SetVectorParameterValue(TEXT("Tint"), I == HeliGlass || I == HeliHalo ? FLinearColor(.9f, .95f, 1.f) : I == HeliBeacon ? FLinearColor(12.f, .4f, .2f) : FLinearColor(3.f, 3.2f, 3.5f));
        Card->SetMaterial(0, Own);
        Card->SetUsingAbsoluteLocation(true);
        Card->SetUsingAbsoluteRotation(true);
        Card->SetUsingAbsoluteScale(true);
        Card->SetVisibility(false);
        Card->RegisterComponent();
        H.Cards[I] = Card;
        H.Glows[I] = Own;
    }
    H.Shaft.Make(*Holder, 600.f);
    HeliVoice(H.Blades, *Root, TEXT("heli_rotor_loop"));
    HeliVoice(H.Whine, *Root, TEXT("heli_turbine_loop"));
    PalmCity::Did(TEXT("police helicopter"));
    return true;
}

// Off the sky. What has been read from the disk stays.
void HeliAway(FPoliceHeli& H)
{
    if (AActor* const Holder = H.Holder.Get()) Holder->Destroy();
    const TSharedPtr<FStreamableHandle> Loads = H.Loads;
    const TWeakObjectPtr<UWorld> World = H.World;
    const double NextAt = H.NextAt;
    H = FPoliceHeli();
    H.Loads = Loads;
    H.World = World;
    H.NextAt = NextAt;
}

void HeliSays(FPoliceHeli& H, AGulfCharacter& Hero, const TCHAR* Words, double Now)
{
    // In Chinese only what the table of words has.
    if (Now < H.SaidAt + 12. || (PalmText::Chinese() && PalmText::T(Words) == Words)) return;
    H.SaidAt = Now;
    Hero.Feedback(Words, 2.4f);
}

double HeliRoof(const UWorld& World, const FVector& Where, double Floor)
{
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceHeliRoof), false);
    const bool bHit = World.LineTraceSingleByObjectType(Hit, FVector(Where.X, Where.Y, Floor + 9000.), FVector(Where.X, Where.Y, Floor - 300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query);
    return !bHit || Hit.bStartPenetrating ? 0. : FMath::Max(Hit.ImpactPoint.Z - Floor, 0.);        // nothing here is so high: what it starts in is no house
}

FVector HeliBearing(int32 Place) { return FVector::ForwardVector.RotateAngleAxis(360. * Place / HeliPlaces, FVector::UpVector); }

// One question to the city in each frame: how high the roofs are at one of the places round him, or whether he can be seen from there. And the best of them is taken: with him in view, over low
// houses, and before whoever looks.
void HeliChooses(FPoliceHeli& H, const UWorld& World, const FVector& Middle, double Round, double High, const FVector& Camera, double ViewYaw, const FCollisionQueryParams& Query, double Now, bool bSpare, bool bLost)
{
    if (!bSpare || (GFrameCounter & 1))
    {
        const int32 K = H.Ask >> 1;
        FHeliPlace& Its = H.Places[K];
        const FVector There = Middle + Round * HeliBearing(K);
        if (!(H.Ask & 1)) Its.Roof = HeliRoof(World, There, H.Floor);
        else
        {
            const FVector From(There.X, There.Y, H.Floor + FMath::Max(High, Its.Roof + HeliOver));
            Its.bClear = !World.LineTraceTestByChannel(From, FVector(Middle.X, Middle.Y, H.Floor + 130.), ECC_Visibility, Query);
            Its.bKnown = true;
        }
        H.Ask = (H.Ask + 1) % (2 * HeliPlaces);
    }
    // Not before it has asked about them all: when it came it took the first that was free, and stayed there for seven seconds though that was out of the picture.
    if (!H.Places[HeliPlaces - 1].bKnown) return;
    int32 Best = H.Place;
    double Most = -1.e9;
    for (int32 K = 0; K < HeliPlaces; ++K)
    {
        const FHeliPlace& Its = H.Places[K];
        const FVector There = Middle + Round * HeliBearing(K);
        const double Aside = FMath::Abs(FMath::FindDeltaAngleDegrees(ViewYaw, (There - Camera).Rotation().Yaw));
        const double Worth = (Its.bClear ? 0. : -2.) - (Its.bKnown ? FMath::Max(Its.Roof + HeliOver - High, 0.) / 1500. : 1.) - 1.3 * FMath::SmoothStep(14., 80., Aside)
            - .5 * FVector::Dist2D(There, H.At) * 1.e-4 + (K != H.Place ? 0. : bLost && Its.bClear ? -.6 : .45);       // while it looks for him it does not stay: it hung behind one palm for ten seconds
        if (Worth > Most) { Most = Worth; Best = K; }
    }
    if (H.Places[H.Place].bClear) H.HidSince = -1.;
    else if (H.HidSince < 0.) H.HidSince = Now;
    if (Best == H.Place || (Now < H.SwapAt && (H.HidSince < 0. || Now - H.HidSince < .8))) return;
    H.Place = Best;
    H.SwapAt = Now + 7.;
    H.HidSince = -1.;
}

// It leans to go somewhere, and leans back to stop there.
void HeliFlies(FPoliceHeli& H, const FVector& Goal, const FVector& With, const FVector& Faces, double Now, double Dt)
{
    const FVector To(Goal.X - H.At.X, Goal.Y - H.At.Y, 0.);
    const double Far = To.Size();
    const FVector Want = (To.GetSafeNormal() * FMath::Min3(.6 * Far, FMath::Sqrt(1.4 * HeliPush * Far), HeliTop) + FVector(With.X, With.Y, 0.)).GetClampedToMaxSize(HeliTop);
    const FVector Level(H.Goes.X, H.Goes.Y, 0.);
    H.Push = FMath::VInterpTo(H.Push, ((Want - Level) * 1.5).GetClampedToMaxSize(HeliPush), Dt, 3.);
    H.Goes = FVector(H.Goes.X + H.Push.X * Dt, H.Goes.Y + H.Push.Y * Dt, FMath::FInterpConstantTo(H.Goes.Z, FMath::Clamp((Goal.Z - H.At.Z) * .7, -650., 1100.), Dt, 560.));
    H.At += H.Goes * Dt;

    const double Pace = Level.Size(), Along = FMath::SmoothStep(900., 2600., Pace);
    const FVector Looks = Faces.RotateAngleAxis(34., FVector::UpVector) * (1. - Along) + (Pace > 1. ? Level / Pace : FVector::ZeroVector) * Along;
    if (Looks.SizeSquared2D() > .01) H.YawRate = FMath::FInterpTo(H.YawRate, FMath::Clamp(1.3 * FMath::FindDeltaAngleDegrees(H.Yaw, Looks.Rotation().Yaw), -52., 52.), Dt, 2.2);
    H.Yaw = FRotator::NormalizeAxis(H.Yaw + H.YawRate * Dt);
    const FVector Fwd = FRotator(0., H.Yaw, 0.).Vector(), Right(-Fwd.Y, Fwd.X, 0.);
    const auto Leans = [](double Pushes) { return .85 * FMath::RadiansToDegrees(FMath::Atan2(Pushes, 981.)); };
    H.Pitch = FMath::FInterpTo(H.Pitch, FMath::Clamp(1.5 - Leans(H.Push | Fwd) - 9. * (H.Goes | Fwd) / HeliTop, -30., 20.) + .6 * FMath::Sin(Now * 1.1), Dt, 2.6);
    H.Roll = FMath::FInterpTo(H.Roll, FMath::Clamp(Leans(H.Push | Right) + 7. * (H.Goes | Right) / HeliTop, -30., 30.) + .8 * FMath::Sin(Now * .83 + 1.), Dt, 2.6);
}

// What the two in it see, four times a second. True: they have him before them.
void HeliLooks(FPoliceHeli& H, UWorld& World, AGulfCharacter& Hero, const APawn& Pawn, const FVector& Lamp, float Dark, const FCollisionQueryParams& Query, double Now)
{
    if (Now < H.LookAt && Now > H.LookAt - 2.) return;
    H.LookAt = Now + .25;
    H.bHas = false;
    const UPalmSquad* const Squad = UPalmSquad::Of(&World);
    if (CVarPoliceHeliEyes.GetValueOnGameThread() == 0 || (Squad && Squad->IsBlind())) return;
    const FVector Him = Pawn.GetActorLocation(), To = Him - Lamp;
    const double Away = To.Size(), Speed = Pawn.GetVelocity().Size2D();
    const bool bOnFoot = &Pawn == &Hero, bLit = Dark < .5f || (To.GetSafeNormal() | H.Way) > .9914;       // seven and a half degrees: the light and its rim
    bool bClear = false;
    if (Away < HeliSeen)
    {
        // His head, and past a trunk or a post beside him.
        const FVector Up(0., 0., bOnFoot ? 60. : 95.), Side = FVector(-To.Y, To.X, 0.).GetSafeNormal() * 65.;
        bClear = !World.LineTraceTestByChannel(Lamp, Him + Up, ECC_Visibility, Query) || !World.LineTraceTestByChannel(Lamp, Him + Up + Side, ECC_Visibility, Query);
    }
    if (!Hero.IsSearching())
    {
        H.Aware = 0.f;
        if (!bClear || !(bLit || (!bOnFoot && Speed > 300. && Away < 9000.))) return;
        H.bHas = true;
        Hero.WitnessedByPolice();
        return;
    }
    // They look for him: in the light he is found at once, by day whoever runs or drives fast is, and one who stands still under them is not.
    const float Quick = Speed < 40. ? .12f : Speed < 300. ? .3f : 1.f;
    const float Gains = !bClear ? -.3f : Dark >= .5f ? (bLit ? 1.7f : !bOnFoot && Speed > 900. ? .4f : -.3f) : Away < 8000. ? .7f * Quick * (bOnFoot && Hero.IsCrouched() ? .5f : 1.f) : -.3f;
    H.Aware = FMath::Clamp(H.Aware + .25f * Gains, 0.f, 1.f);
    if (H.Aware < 1.f) return;
    H.Aware = 0.f;
    H.bHas = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI found dist=%.0f lit=%d foot=%d speed=%.0f dark=%.2f t=%.2f"), Away, bLit ? 1 : 0, bOnFoot ? 1 : 0, Speed, Dark, Now);
    Hero.WitnessedByPolice();
}

void HeliCard(FPoliceHeli& H, int32 I, const FVector& At, const FVector& Camera, double Size, float Glow, double Before = 60.)
{
    UStaticMeshComponent* const Card = H.Cards[I].Get();
    UMaterialInstanceDynamic* const Own = H.Glows[I].Get();
    if (!Card || !Own) return;
    const bool bShow = Glow > .004f;
    if (Card->IsVisible() != bShow) Card->SetVisibility(bShow);
    if (!bShow) return;
    const FVector To = Camera - At;
    if (FMath::Abs(Glow - H.Shown[I]) > .02f * Glow) { H.Shown[I] = Glow; Own->SetScalarParameterValue(TEXT("Glow"), Glow); }       // not every frame
    Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(To).ToQuat(), At + To.GetSafeNormal() * FMath::Min(Before, .2 * To.Size()), FVector(Size * FMath::Clamp(To.Size() / 4500., 1., 2.6) / 100.)));
}

// The light, its beam in the air, and the small lamps that say from afar what it is.
void HeliShines(FPoliceHeli& H, const UWorld& World, const FTransform& Its, const FPalmBelief& B, const FVector& Camera, float Dark, double Now, float Dt)
{
    const FVector Lamp = Its.TransformPosition(HeliLamp - HeliMiddle);
    FVector Want = B.At + .3 * B.Goes - FVector(0., 0., 40.);
    if (B.Lost())
    {
        // Wider and wider, always as fast as an eye can follow.
        const double Wide = FMath::Min(350. + 70. * B.Since, 2500.) * (.8 + .2 * FMath::Sin(.37 * Now));
        H.Sweep = FMath::Fmod(H.Sweep + Dt * FMath::Clamp(850. / Wide, .3, 1.5), 2. * UE_DOUBLE_PI);
        Want = B.Last + FVector(FMath::Cos(H.Sweep), FMath::Sin(H.Sweep), 0.) * Wide - FVector(0., 0., 60.);
    }
    if (H.Does == EHeliDoes::Leaves) Want = Lamp + H.Goes.GetSafeNormal2D() * 3000. - FVector(0., 0., 1500.);
    if (H.Does == EHeliDoes::Falls) H.Aim = Want = Its.TransformPosition(FVector(3000., 0., -1300.));       // nobody holds it any more
    H.Aim = H.Aim.IsNearlyZero() ? Want : FMath::VInterpTo(H.Aim, Want, Dt, B.Lost() ? 1.8f : 3.4f);
    const FVector To = H.Aim - Lamp;
    const double Away = FMath::Max(To.Size(), 100.);
    H.Way = To / Away;

    USpotLightComponent* const Light = H.Light.Get();
    H.Share = FMath::FInterpConstantTo(H.Share, H.Does == EHeliDoes::Flies && Away < 13000. ? 1.f : 0.f, Dt, .9f);
    const float On = H.Share * FMath::Clamp((Dark - .3f) / .4f, 0.f, 1.f) * FMath::Max(CVarPoliceHeliGlow.GetValueOnGameThread(), 0.f);
    if (Light && On > .004f)
    {
        // As with the lamps of the cars: as bright on the first thing in its way as if it went on, and nothing behind that.
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceHeliLight), false);
        const double Most = Away + 1500.;
        const double Free = World.LineTraceSingleByObjectType(Hit, Lamp, Lamp + H.Way * Most, FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating ? FMath::Max(double(Hit.Distance), 300.) : Most;
        H.Free = H.Free <= 0. ? Free : FMath::FInterpTo(H.Free, Free, double(Dt), Free < H.Free ? 16. : 7.);
        H.Reach = H.Free * 1.12 + 350.;
        // It is as bright on the street as a lamp of so many candelas, but holds together on its way there: by the square of the way a palm right under it got a hundred times as much, and was a
        // blot of yellow.
        const double Fades = FMath::Square(1. - FMath::Pow(FMath::Min(H.Free / H.Reach, 1.), 4.)), Square = FMath::Square(H.Free * .01);
        const double Candelas = FMath::Min(HeliLux * Square, HeliMost) * FMath::Clamp(1. / FMath::Max(Fades, .05), 1., 3.);
        float Power = float(Candelas / Square * Fades / FMath::Pow(1. - FMath::Square(H.Free / H.Reach), double(HeliHolds)));
        Power *= FPalmPoliceGlare::Share(&H, Lamp, H.Way, Lamp + H.Way * H.Free, Candelas * On, H.Reach, HeliInner, HeliOuter, .6f);       // its round patch on the street is what one sees of it: it gives way least
        H.Power = H.Power <= 0.f ? Power : FMath::FInterpTo(H.Power, Power, Dt, 6.f);
        Light->SetAttenuationRadius(float(H.Reach));
        Light->SetIntensity(H.Power * On);
        Light->SetWorldLocationAndRotation(Lamp + H.Way * 12., H.Way.Rotation());
        if (!Light->IsVisible()) Light->SetVisibility(true);
        const float Rain = PalmCity::Now(&World).Rain;
        H.Shaft.Show(World, Camera, Lamp + H.Way * 10., H.Way, H.Free * 1.03, H.Free * .078, On * (.3f + .25f * Rain));
        // Whoever stands in the light looks into it.
        const double Aside = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp((Camera - Lamp).GetSafeNormal() | H.Way, -1., 1.)));
        const float Blinds = float(1. - FMath::SmoothStep(3., 17., Aside)), Faces = float(1. - FMath::SmoothStep(80., 125., Aside));
        // A small heart, before everything on its nose, and a faint glow round it: one big card was a white ball that hung under it.
        const double Before = FMath::Lerp(60., 170., double(Blinds));
        HeliCard(H, HeliGlass, Lamp + H.Way * 20., Camera, FMath::Lerp(48., 95., double(Blinds)), On * Faces * FMath::Lerp(.55f, 3.2f, Blinds), Before);
        HeliCard(H, HeliHalo, Lamp + H.Way * 20., Camera, 380., .08f * On * Blinds, Before);
    }
    else
    {
        if (Light && Light->IsVisible()) Light->SetVisibility(false);
        H.Shaft.Hide();
        for (const int32 I : { HeliGlass, HeliHalo }) HeliCard(H, I, Lamp, Camera, 1., 0.f);
    }

    const float Lamps = FMath::Lerp(.75f, 1.f, Dark);
    const double Beat = FMath::Fmod(Now, 1.1), Pulse = FMath::Fmod(Now + .4, 1.3);
    const bool bRed = Beat < .12, bWhite = Pulse < .05 || (Pulse > .15 && Pulse < .2);
    HeliCard(H, HeliBeacon, Its.TransformPosition(FVector(-90., 0., -12.) - HeliMiddle), Camera, 95., bRed ? .9f * Lamps : 0.f);
    if (UPointLightComponent* const Red = H.Red.Get()) if (const bool bOn = bRed && Dark > .3f; Red->IsVisible() != bOn) Red->SetVisibility(bOn);
    HeliCard(H, HeliStrobe, Its.TransformPosition(FVector(-500., 0., 345.) - HeliMiddle), Camera, 85., bWhite ? .8f * Lamps : 0.f);
    // Red on its left, green on its right: whoever looks sees one of the two.
    const bool bLeft = (Its.InverseTransformPosition(Camera)).Y < 0.;
    if (UMaterialInstanceDynamic* const Own = H.Glows[HeliSide].Get()) Own->SetVectorParameterValue(TEXT("Tint"), bLeft ? FLinearColor(8.f, .3f, .15f) : FLinearColor(.3f, 7.f, 1.2f));
    HeliCard(H, HeliSide, Its.TransformPosition(FVector(-400., bLeft ? -128. : 128., 205.) - HeliMiddle), Camera, 34., .45f * Lamps);
}

// Everything on it goes where it has flown to, with its lamps and its noise.
FTransform HeliMoves(FPoliceHeli& H, const UWorld& World, const FPalmBelief& B, const FVector& Camera, float Dark, double Now, float Dt)
{
    const FTransform Its(FRotator(H.Pitch, H.Yaw, H.Roll).Quaternion(), H.At);
    const bool bFalls = H.Does == EHeliDoes::Falls;
    H.Holder->GetRootComponent()->SetWorldLocationAndRotation(H.At, Its.GetRotation());
    H.Turn = FMath::Fmod(H.Turn + (bFalls ? 640. : 990.) * Dt, 360.);
    const FQuat Back = FRotator(0., 180., 0.).Quaternion();
    if (UStaticMeshComponent* const Main = H.Main.Get()) Main->SetRelativeRotation(FRotator(0., H.Turn, 0.).Quaternion() * Back);
    if (UStaticMeshComponent* const Tail = H.Tail.Get(); Tail && !bFalls) Tail->SetRelativeRotation(FRotator(H.Turn * 2.2, 0., 0.).Quaternion() * Back);
    if (UStaticMeshComponent* const Disc = H.Disc.Get()) Disc->SetRelativeRotation(FRotator(0., .08 * H.Turn + FMath::FRandRange(-2., 2.), 0.));
    if (UMaterialInstanceDynamic* const Look = H.DiscLook.Get()) Look->SetScalarParameterValue(TEXT("Phase2"), FMath::FRandRange(0.f, 2.f * UE_PI));
    HeliShines(H, World, Its, B, Camera, Dark, Now, Dt);

    // Louder when it leans into the air, higher when it comes and lower when it goes. When it falls it howls.
    const FVector To = Camera - H.At;
    const float Tone = (1.f + float(FMath::Clamp((H.Goes | To.GetSafeNormal()) / 34300., -.12, .12))) * (bFalls ? .78f + .16f * FMath::Sin(9.f * float(Now - H.FellAt)) : 1.f);
    const float Works = float(H.Push.Size() / HeliPush);
    if (UAudioComponent* const Voice = H.Blades.Get()) { Voice->SetVolumeMultiplier(.36f + .08f * Works); Voice->SetPitchMultiplier(Tone * (.97f + .05f * Works)); }
    if (UAudioComponent* const Voice = H.Whine.Get()) { Voice->SetVolumeMultiplier(bFalls ? .2f : .09f); Voice->SetPitchMultiplier(Tone); }
    return Its;
}

// What the blasts and the fires of cars are made of, for it.
void HeliEffect(UWorld& World, const FVector& At, FName Rows, float Seconds, AActor* Rides, float Ground, const FVector& Camera)
{
    if (!UPalmBlastFx::Enabled(&World)) return;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    if (APalmBlastFxActor* const Fx = World.SpawnActor<APalmBlastFxActor>(At, FRotator::ZeroRotator, Params))
    {
        Fx->CameraAway = float(FVector::Dist(Camera, At));
        Fx->Begin(Rows, { Rows }, Seconds, Rides, FVector::ForwardVector, Ground);
    }
}

void HeliSmokes(FPoliceHeli& H, UWorld& World, const FTransform& Its, double Many, float Size, float Dt)
{
    UPalmPuffs* const Puffs = UPalmPuffs::In(&World);
    if (!Puffs) return;
    if (H.Cloud == 0) H.Cloud = Puffs->NewCloud();
    for (H.SmokeDue = FMath::Min(H.SmokeDue + Many * Dt, 4.); H.SmokeDue >= 1.; H.SmokeDue -= 1.)
    {
        FPalmPuff P;
        P.Cloud = H.Cloud;
        P.At = Its.TransformPosition(FVector(FMath::FRandRange(-130., 40.), FMath::FRandRange(-60., 60.), FMath::FRandRange(60., 130.)));
        P.V = H.Goes * .3 + FVector(FMath::FRandRange(-60., 60.), FMath::FRandRange(-60., 60.), FMath::FRandRange(120., 260.));
        P.Width = Size * FMath::FRandRange(.8f, 1.3f); P.Grow = Size * FMath::FRandRange(1.3f, 2.f);
        P.Life = FMath::FRandRange(2.6f, 4.6f);
        P.Opacity = FMath::FRandRange(.55f, .85f);
        P.Dark = 1.f; P.DarkTo = .62f; P.Shade = .34f;
        P.Rise = FMath::FRandRange(150.f, 260.f); P.Drag = 1.5f;
        Puffs->Add(P);
    }
}

// So far it has come down after so many seconds, by the rule of HeliFalls, and so many it needs for so far.
double HeliDrop(double Up, double Past) { return Past < .9 ? 165. * Past * Past - Up * Past : 133.65 - .9 * Up + (297. - Up) * (Past - .9) + 360. * FMath::Square(Past - .9); }
double HeliDrops(double Up, double Far)
{
    const double V = Up - 297.;
    return .9 + (V + FMath::Sqrt(V * V + 1440. * FMath::Max(Far - 133.65 + .9 * Up, 0.))) / 720.;
}

// It fell on the edge of a canopy and hung over the pavement, burning in the air. So it looks where there is room for the whole of it on the ground, as near as can be to where it would come down
// by itself, with no roof before that on its way and no car on the spot, and falls there. Over a wide roof there is no such place, and there it lies well.
bool HeliClear(const UWorld& World, const FPoliceHeli& H, double Lasts, FVector& Spot)
{
    const FVector From(H.At.X, H.At.Y, H.Floor), Own = From + FVector(H.Goes.X, H.Goes.Y, 0.) * (1. - FMath::Exp(-.25 * Lasts)) / .25;
    const FVector2D Sides[5] = { { 0., 0. }, { 430., 0. }, { -430., 0. }, { 0., 430. }, { 0., -430. } }, Steps[3] = { { .35, .28 }, { .55, .6 }, { .8, .88 } };       // when, and how far it is then
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceHeliClear), false, H.Holder.Get());
    for (const double Away : { 0., 500., 900., 1300., 1700., 2100. })
        for (int32 K = 0; K < (Away > 0. ? 12 : 1); ++K)
        {
            Spot = Own + Away * FVector::ForwardVector.RotateAngleAxis(30. * K, FVector::UpVector);
            bool bFree = true;
            for (const FVector2D& Side : Sides) if (bFree) bFree = HeliRoof(World, Spot + FVector(Side, 0.), H.Floor) < 60.;
            for (const FVector2D& Step : Steps) if (bFree) bFree = HeliRoof(World, FMath::Lerp(From, Spot, Step.Y), H.Floor) < H.At.Z - H.Floor - HeliDrop(H.Goes.Z, Step.X * Lasts) - 250.;
            if (bFree && !World.OverlapAnyTestByObjectType(Spot + FVector(0., 0., 120.), FQuat::Identity, FCollisionObjectQueryParams(ECC_Vehicle), FCollisionShape::MakeSphere(380.f), Query)) return true;
        }
    return false;
}

void HeliHit(FPoliceHeli& H, UWorld& World, AGulfCharacter& Hero, const FVector& Camera, double Now)
{
    H.Does = EHeliDoes::Falls;
    H.FellAt = H.FireAt = Now;
    H.Spin = (H.Roll >= 0. ? 1. : -1.) * FMath::FRandRange(190., 260.);
    H.Goes.Z = FMath::Max(H.Goes.Z, 0.) + 120.;
    const double Lasts = HeliDrops(H.Goes.Z, FMath::Max(H.At.Z - H.Floor - 182., 0.));
    H.DownAt = Now + Lasts;
    H.bClears = HeliClear(World, H, Lasts, H.Clear);
    HeliEffect(World, H.At + FVector(0., 0., 60.), TEXT("GrenadeBurst"), 5.f, nullptr, -1.f, Camera);
    HeliEffect(World, H.At, TEXT("CarFire"), 9.f, H.Holder.Get(), -1.f, Camera);
    UPalmSound::Play(H.Holder.Get(), TEXT("explosion_small"), H.At, 1.f);
    H.SaidAt = -100.;
    HeliSays(H, Hero, TEXT("Radio: Air unit is hit! It's going down!"), Now);
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI falls from=(%.0f,%.0f,%.0f) high=%.0f clear=%d to=(%.0f,%.0f) lasts=%.1f t=%.2f"), H.At.X, H.At.Y, H.At.Z, H.At.Z - H.Floor, H.bClears ? 1 : 0, H.Clear.X, H.Clear.Y, Lasts, Now);
}

void HeliCrashes(FPoliceHeli& H, UWorld& World, const FHitResult& Hit, const FVector& Camera, double Now)
{
    AActor* const Holder = H.Holder.Get();
    const FVector Foot = Hit.ImpactPoint, At = Foot + FVector(0., 0., 90.);
    H.Does = EHeliDoes::Burns;
    H.FellAt = Now;
    H.FireAt = Now + .5;
    H.Goes = FVector::ZeroVector;
    H.At = Foot + FVector(0., 0., 182.);            // the ground has given way a little, or its skids
    H.Pitch = -8.;
    H.Roll = H.Roll >= 0. ? 27. : -27.;
    if (UMaterialInterface* const Black = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_Soot.M_PalmHeli_Soot")))
        for (const TWeakObjectPtr<UStaticMeshComponent>& Each : { H.Body, H.Main, H.Tail })
            if (UStaticMeshComponent* const Part = Each.Get()) for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot) Part->SetMaterial(Slot, Black);
    if (UStaticMeshComponent* const Disc = H.Disc.Get()) Disc->SetVisibility(false);
    for (const TWeakObjectPtr<UStaticMeshComponent>& Each : H.Cards) if (UStaticMeshComponent* const Card = Each.Get()) Card->SetVisibility(false);
    if (USpotLightComponent* const Light = H.Light.Get()) Light->SetVisibility(false);
    if (UPointLightComponent* const Red = H.Red.Get()) Red->SetVisibility(false);
    H.Shaft.Hide();
    for (UAudioComponent* const Voice : { H.Blades.Get(), H.Whine.Get() }) if (Voice) Voice->FadeOut(.25f, 0.f);
    // Now it is as much in the way as a wrecked car.
    if (UBoxComponent* const Hull = H.Hull.Get()) Hull->SetCollisionResponseToAllChannels(ECR_Block);
    Holder->GetRootComponent()->SetWorldLocationAndRotation(H.At, FRotator(H.Pitch, H.Yaw, H.Roll));

    HeliEffect(World, At, TEXT("TruckBurst"), 8.f, nullptr, 90.f, Camera);
    if (UPalmPackBlast::Enabled(&World)) UPalmPackBlast::Blast(&World, At, 620.f, true);
    PalmAction::BlastDamage(&World, At, { Holder }, Holder, nullptr);
    if (UPalmImpactFeedback* const Feedback = World.GetSubsystem<UPalmImpactFeedback>()) Feedback->Blast(At, &Hit);
    UPalmSound::Play(Holder, TEXT("explosion_big"), At, 1.f);
    if (APalmPopulation* const People = APalmPopulation::Find(&World)) People->BroadcastAlarm(At);
    UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI down at=(%.0f,%.0f,%.0f) on=%s t=%.2f"), Foot.X, Foot.Y, Foot.Z, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"), Now);
}

// Without its tail rotor it turns faster and faster under its own blades, and what it lies on burns for half a minute.
void HeliFalls(FPoliceHeli& H, UWorld& World, const FVector& Camera, const FVector& View, double Now, float Dt)
{
    const double Past = Now - H.FellAt;
    const bool bSpare = PalmCity::Now(&World).Late > .2f;
    AActor* const Holder = H.Holder.Get();
    if (H.Does == EHeliDoes::Burns)
    {
        if (Past < 27. && Now >= H.FireAt) { H.FireAt = Now + 6.; HeliEffect(World, H.At + FVector(0., 0., 30.), TEXT("CarFire"), 9.f, nullptr, 180.f, Camera); }
        if (Past < 45.) HeliSmokes(H, World, Holder->GetActorTransform(), (bSpare ? 5. : 9.) * (1. - FMath::SmoothStep(25., 45., Past)), 90.f, Dt);
        // It is cleared away when nobody looks.
        const FVector To = H.At - Camera;
        if (Past > 50. && (To.Size() > 15000. || (To.GetSafeNormal() | View) < .2)) { H.NextAt = Now + HeliRests; HeliAway(H); }
        return;
    }
    FVector Level(H.Goes.X * (1. - .25 * Dt), H.Goes.Y * (1. - .25 * Dt), 0.);
    if (H.bClears) Level = FMath::VInterpTo(Level, (FVector(H.Clear.X - H.At.X, H.Clear.Y - H.At.Y, 0.) / FMath::Max(.75 * (H.DownAt - Now), .3)).GetClampedToMaxSize(HeliTop), double(Dt), 2.5);
    H.Goes = FVector(Level.X, Level.Y, FMath::Max(H.Goes.Z - (Past < .9 ? 330. : 720.) * Dt, -2800.));
    H.YawRate = FMath::FInterpConstantTo(H.YawRate, H.Spin, double(Dt), 130.);
    H.Yaw = FRotator::NormalizeAxis(H.Yaw + H.YawRate * Dt);
    H.Pitch = FMath::FInterpTo(H.Pitch, -13. + 9. * FMath::Sin(2.3 * Past), double(Dt), 2.2);
    H.Roll = FMath::FInterpTo(H.Roll, (H.Spin > 0. ? 1. : -1.) * (12. + 13. * FMath::Sin(1.9 * Past)), double(Dt), 2.2);
    const FVector Next = H.At + H.Goes * Dt;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceHeliFall), false, Holder);
    const FVector Reach = H.Goes.GetSafeNormal() * 60. - FVector(0., 0., 130.);
    if (World.LineTraceSingleByObjectType(Hit, H.At, Next + Reach, FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating) { HeliCrashes(H, World, Hit, Camera, Now); return; }
    H.At = Next;
    if (Past > 12.) { H.NextAt = Now + HeliRests; HeliAway(H); return; }            // into the sea, or out of the world
    HeliSmokes(H, World, Holder->GetActorTransform(), bSpare ? 14. : 24., 120.f, Dt);
}
}

bool FPalmPoliceHeli::Blows(const UWorld& World, FVector& Under, float& Hard)
{
    const FPoliceHeli& H = HeliSet;
    if (H.World.Get() != &World || !H.Holder.IsValid() || H.Does == EHeliDoes::Nothing || H.Does == EHeliDoes::Burns) return false;
    // It has flown on by the time the air is down there.
    Under = FVector(H.At.X - .4 * H.Goes.X, H.At.Y - .4 * H.Goes.Y, H.Floor);
    Hard = float(1. - FMath::SmoothStep(1800., 4800., H.At.Z - H.Floor));
    return Hard > .02f;
}

void FPalmPoliceHeli::Tick(UWorld& World, bool bLaw)
{
    FPoliceHeli& H = HeliSet;
    if (H.World.Get() != &World) { H = FPoliceHeli(); H.World = &World; }
    if (H.Does != EHeliDoes::Nothing && !H.Holder.IsValid()) HeliAway(H);
    bool bHit = CVarPoliceHeliFall.GetValueOnGameThread() != 0;
    if (bHit) CVarPoliceHeliFall->Set(0, ECVF_SetByConsole);
    const APalmController* const PC = Cast<APalmController>(World.GetFirstPlayerController());
    AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    const double Now = World.GetTimeSeconds();
    if (CVarPoliceHeli.GetValueOnGameThread() == 0 || H.bNone || !bLaw || !Hero || !Pawn || !PC->PlayerCameraManager)
    {
        if (H.Does != EHeliDoes::Nothing) HeliAway(H);
        return;
    }
    const int32 Level = Hero->IsDead() ? 0 : Hero->GetWantedLevel(), From = FMath::Max(CVarPoliceHeliStars.GetValueOnGameThread(), 1);
    const bool bWanted = Level >= From;
    if (H.Does == EHeliDoes::Nothing && !bWanted && Level < From - 1) { H.CalledAt = -1.; return; }

    // One star before it is needed it is read from the disk, so that no frame waits for it.
    if (!H.Loads.IsValid())
    {
        TArray<FSoftObjectPath> Paths;
        for (const TCHAR* const Each : HeliAssets) Paths.Emplace(Each);
        Paths.Emplace(TEXT("/Game/PalmHeat/Heli/M_PalmHeli_RotorDisc.M_PalmHeli_RotorDisc"));
        H.Loads = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
    }
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    const FRotator View = PC->PlayerCameraManager->GetCameraRotation();
    const FPalmBelief& B = FPalmBelief::Of(World);
    const float Dt = FMath::Min(World.GetDeltaSeconds(), .1f);
    if (H.Does == EHeliDoes::Nothing)
    {
        if (!bWanted) { H.CalledAt = -1.; return; }
        if (H.CalledAt < 0. || Now < H.CalledAt) H.CalledAt = Now;
        if (Now - H.CalledAt < HeliCalls || Now < H.NextAt || (H.Loads.IsValid() && !H.Loads->HasLoadCompleted()) || !HeliMake(H, World)) return;
        H.Does = EHeliDoes::Flies;
        H.CameAt = Now;
        H.Floor = B.At.Z - 90.;
        const FVector Back = -FRotator(0., View.Yaw + (FMath::RandBool() ? 24. : -24.), 0.).Vector();
        H.At = FVector(Camera.X, Camera.Y, H.Floor + 5200.) + Back * HeliFrom;
        H.Goes = -Back * .9 * HeliTop;
        H.Yaw = (-Back).Rotation().Yaw;
        H.Place = FMath::RoundToInt(FRotator::ClampAxis(View.Yaw) * HeliPlaces / 360.) % HeliPlaces;
        for (UAudioComponent* const Voice : { H.Blades.Get(), H.Whine.Get() }) if (Voice) Voice->Play(FMath::FRandRange(0.f, 1.5f));
        HeliSays(H, *Hero, TEXT("Radio: Air unit is on its way."), Now);
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI comes level=%d from=(%.0f,%.0f,%.0f) shaft=%d disc=%d voice=%d dark=%.2f t=%.2f"), Level, H.At.X, H.At.Y, H.At.Z, H.Shaft.IsMade() ? 1 : 0, H.Disc.IsValid() ? 1 : 0,
            H.Blades.IsValid() ? 1 : 0, PalmCity::Dark(&World), Now);
    }

    PalmCity::Since(&World, H.Heard, [&](const FPalmEvent& Event) { bHit |= Event.Kind == EPalmEvent::Blast && FVector::DistSquared(Event.Where, H.At) < FMath::Square(HeliBlast); });
    if (bHit && H.Does <= EHeliDoes::Leaves) HeliHit(H, World, *Hero, Camera, Now);
    if (H.Does > EHeliDoes::Leaves)
    {
        const bool bFell = H.Does == EHeliDoes::Falls;
        HeliFalls(H, World, Camera, View.Vector(), Now, Dt);
        if (bFell && H.Does == EHeliDoes::Falls) HeliMoves(H, World, B, Camera, PalmCity::Dark(&World), Now, Dt);
        return;
    }

    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmPoliceHeli), false, Hero);
    Query.AddIgnoredActor(Pawn);
    Query.AddIgnoredActor(H.Holder.Get());
    const bool bLost = B.Lost();
    if (H.Does == EHeliDoes::Flies)
    {
        // Once it is here it looks for him to the end: his stars go one by one while he hides, and with the first of them it flew home.
        if (Level > 0) H.OverAt = -1.;
        else if (H.OverAt < 0.) H.OverAt = Now;
        const TCHAR* const Why = H.OverAt >= 0. && Now - H.OverAt > 2.5 ? TEXT("over") : bLost && B.Since > HeliTires ? TEXT("in-vain") : Now - H.CameAt > HeliFuel ? TEXT("fuel") : nullptr;
        if (Why)
        {
            H.Does = EHeliDoes::Leaves;
            H.NextAt = Now + (Level > 0 ? HeliRests : HeliTurns);
            H.Push = FVector::ZeroVector;
            if (Level > 0) HeliSays(H, *Hero, TEXT("Radio: Air unit is low on fuel and heads home."), Now);
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI leaves why=%s after=%.1f since=%.1f t=%.2f"), Why, Now - H.CameAt, B.Since, Now);
        }
    }
    else if (bWanted && Now >= H.NextAt)
    {
        H.Does = EHeliDoes::Flies;
        H.CameAt = Now;
        H.OverAt = -1.;
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI turns back away=%.0f t=%.2f"), FVector::Dist(H.At, B.At), Now);
    }

    FVector Goal, With = FVector::ZeroVector, Faces = (B.At - H.At).GetSafeNormal2D();
    const double High = FMath::Max(double(CVarPoliceHeliHigh.GetValueOnGameThread()), 1200.) + (bLost ? 300. : 0.);
    if (H.Does == EHeliDoes::Flies)
    {
        H.Floor = FMath::FInterpTo(H.Floor, B.At.Z - 90., double(Dt), .8);
        // Ahead of a car, or it would always be behind it.
        With = bLost ? FVector::ZeroVector : B.Goes.GetClampedToMaxSize2D(4800.);
        const FVector Middle = B.At + (1.3 * With).GetClampedToMaxSize2D(4200.);
        const double Round = bLost ? HeliSeeks : HeliRound;
        HeliChooses(H, World, Middle, Round, High, Camera, View.Yaw, Query, Now, PalmCity::Now(&World).Late > .2f, bLost);
        const FHeliPlace& Its = H.Places[H.Place];
        Goal = Middle + Round * HeliBearing(H.Place).RotateAngleAxis(13. * FMath::Sin(.13 * Now), FVector::UpVector);
        Goal.Z = H.Floor + FMath::Max(High, Its.Roof + HeliOver) + FMath::Clamp((FVector::Dist2D(Goal, H.At) - 7000.) * .12, 0., 2200.) + 45. * FMath::Sin(.5 * Now);
    }
    else
    {
        const FVector Off = H.Goes.SizeSquared2D() > FMath::Square(500.) ? H.Goes.GetSafeNormal2D() : (H.At - Camera).GetSafeNormal2D();
        Goal = H.At + Off * HeliFrom;
        Goal.Z = H.Floor + 6000.;
        Faces = Off;
        if (FVector::Dist2D(H.At, Camera) > HeliGone)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI gone t=%.2f"), Now);
            HeliAway(H);
            return;
        }
    }
    // Over whatever stands in its way: under it, and where it will be in a moment.
    constexpr double Ahead[4] = { 0., .8, 1.6, 2.6 };
    H.Look = (H.Look + 1) & 3;
    H.Under[H.Look] = HeliRoof(World, H.At + H.Goes * Ahead[H.Look], H.Floor);
    Goal.Z = FMath::Max(Goal.Z, H.Floor + FMath::Max(FMath::Max(H.Under[0], H.Under[1]), FMath::Max(H.Under[2], H.Under[3])) + .9 * HeliOver);
    HeliFlies(H, Goal, With, Faces, Now, Dt);

    const float Dark = PalmCity::Dark(&World);
    const FTransform Its = HeliMoves(H, World, B, Camera, Dark, Now, Dt);
    const bool bHad = H.bHas;
    if (H.Does == EHeliDoes::Flies) HeliLooks(H, World, *Hero, *Pawn, Its.TransformPosition(HeliLamp - HeliMiddle), Dark, Query, Now);
    if (H.bHas && !H.bSaidHas) { H.bSaidHas = true; HeliSays(H, *Hero, TEXT("Radio: Air unit has eyes on him."), Now); }
    if (bLost) H.bSaidHas = false;
    if (H.bHas != bHad)
        UE_LOG(LogTemp, Display, TEXT("PALM_POLICEHELI sees=%d how=%d away=%.0f high=%.0f place=%d pace=%.0f t=%.2f"), H.bHas ? 1 : 0, int32(B.How), FVector::Dist(H.At, B.At), H.At.Z - H.Floor, H.Place, H.Goes.Size2D(), Now);
}
