#include "PalmRim.h"

#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmFaceLight.h"
#include "PalmLampContact.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachWk.h"
#include "PalmRoster.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"
#include "PalmViews.h"

#include "Camera/CameraActor.h"
#include "Components/MeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

namespace
{
TAutoConsoleVariable<float> CVarRim(TEXT("palm.Rim"), 1.f, TEXT("How strong the edge of light is that parts him and his car from the dark behind them, 0 to 3; it is there while the sun is low and at night. 0 = none, as before."));
TAutoConsoleVariable<int32> CVarRimCar(TEXT("palm.Rim.Car"), 1, TEXT("1 = his car has it, too, while he drives it or stands beside it. 0 = only people."));
TAutoConsoleVariable<float> CVarRimShade(TEXT("palm.Rim.Shade"), 1.f, TEXT("How much of the light at the camera his car gets by day while the sun does not reach the side one sees, 0 to 2. 0 = none, as before."));
TAutoConsoleVariable<float> CVarRimFill(TEXT("palm.Rim.Fill"), 1.f, TEXT("How much of the weak light at the camera (palm.FaceLight) he gets when nobody else is near, 0 to 1. 0 = none, as before."));
TAutoConsoleVariable<int32> CVarRimTwin(TEXT("palm.Rim.Twin"), 1, TEXT("1 = with two pictures in the window (palm.Twin) each half has one of the two lights behind him. 0 = both are the player's, as before. Followed while playing."));
TAutoConsoleVariable<int32> CVarRimBlock(TEXT("palm.Rim.Block"), 1, TEXT("1 = a man's own head and arms stop the lights behind him, as far off as a hand is wide. 0 = they shine through him. Followed while playing."));

TAutoConsoleVariable<int32> CVarRimCalm(TEXT("palm.Rim.Calm"), 1, TEXT("1 = by day the light at the camera, which is there for the faces of the others, does not lie on his car, and it is out while he and his car are told of it or forget it. 0 = as before. Followed while playing."));

constexpr int32 RimEach = 64, RimParts = 8;     // lamps looked at, and parts told, in one frame
// For a man, a car and a bike. From four metres away and from the side a man's light lay over half of him and was no edge, and more of it would have burnt the roof of the car he stands before. So they are a metre behind
// him, one at each shoulder, and strong: a white shirt before the evening sky is bright by itself. A car between him and the camera would show them like a mirror; then there is no more of them than that bears.
// They have a fifth of their shine: a shirt keeps the whole of its edge without it, but close to a face it made both sides of a brown beard white.
constexpr float RimReach[3] = { 380.f, 1350.f, 760.f }, RimCone[3] = { 46.f, 40.f, 20.f }, RimEnds[3] = { 64.f, 58.f, 32.f }, RimDull[3] = { .8f, 1.f, .45f }, RimSize[3] = { 12.f, 40.f, 22.f }, RimSoft[3] = { 48.f, 170.f, 90.f }, RimShine[3] = { .2f, .1f, .4f };
constexpr float ManGain = 5.6f, ManMost = 9.f, ManByCar = 2.f, BikeGain = 2.6f;
// They shone through his head, too, and left a bright hook at each side of his nose, like a ring in it. So the renderer looks this far along the ray for what is in the way, on him alone and only in the picture: no shadow map is made.
// Enough for a nose, an ear and a collar. What it finds counts as half as thick as the way is long, so with a longer one a camera that looks up at him would lose the edge on his shoulders.
constexpr float ManStops = 12.f;
// Clear coat is a mirror. Two lamps two metres long lay in it as a pale sheet over the bonnet, where the town should be seen, and as a white patch with a hard edge at the foot of the windscreen. Round ones do so from few sides only,
// and with a tenth of their shine (RimShine) they leave a line there, and the bonnet stays purple under it. Not none of it: dark paint is half metal and shows its edges by nothing else. By day and by night, and never more than white paint can bear.
constexpr float CarGain[2] = { 3.1f, 1.5f }, CarMost = 1.95f;
// The light over the side of the car he stands before: so far out from it, so high over its middle, as large as a door, or its paint would show a white dot. It is nearly all shine: that is what dark paint is seen by, and a shirt that comes under it stays as it is.
// For two pictures. What of a light shines at the side of him that the other picture sees: for the player's back less than for the face in the film. Between two cameras that look at each other they stand at his sides, and there
// half of him has all of it: so much then, for a man and for a car.
constexpr float TwinSpare[2] = { .5f, .3f }, TwinAside[2] = { .5f, .75f }, TwinLeast = .05f;
constexpr float WashOut = 150.f, WashUp = 195.f, WashReach = 700.f, WashGain = 3.3f, WashMost = 4.6f;

const FLinearColor MoonEdge(.5f, .7f, 1.f), DuskEdge(.72f, .68f, 1.f);

// The colour of the sun's light by its height over the horizon.
FLinearColor SunEdge(float Up)
{
    const FLinearColor Red(1.f, .36f, .13f), Gold(1.f, .58f, .27f), Pale(1.f, .82f, .6f);
    return Up < 4.f ? FMath::Lerp(Red, Gold, FMath::Clamp((Up + 3.f) / 7.f, 0.f, 1.f)) : FMath::Lerp(Gold, Pale, FMath::Clamp((Up - 4.f) / 18.f, 0.f, 1.f));
}

float Strongest(const FLinearColor& Of) { return FMath::Max3(Of.R, Of.G, Of.B); }

/** How much of these lights its paint needs: dark blue all of it, white hardly any, for white is seen in the dark by itself and would look lit up. */
float PaintNeeds(const APalmVehicle& Ride)
{
    TInlineComponentArray<UMeshComponent*> Parts(&Ride);
    for (const UMeshComponent* const Part : Parts)
        for (int32 Slot = 0, Many = Part->GetNumMaterials(); Slot < Many; ++Slot)
            if (const UMaterialInterface* const Coat = Part->GetMaterial(Slot))
                if (FLinearColor Paint; Coat->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("Car Paint Color")), Paint))
                    return FMath::Lerp(1.f, .3f, FMath::SmoothStep(.06f, .5f, Paint.GetLuminance()));
    return .7f;
}
}

const UPalmRim* UPalmRim::Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmRim>() : nullptr; }

bool UPalmRim::Where(FVector& At) const
{
    const AActor* const One = bHolds ? Stands.Get() : nullptr;
    if (One) At = One->GetActorLocation();
    return One != nullptr;
}

void UPalmRim::Forget(FMarks& Its)
{
    for (const TWeakObjectPtr<UPrimitiveComponent>& Each : Its.Parts)
        if (UPrimitiveComponent* const Part = Each.Get()) Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
    Its.Parts.Reset();
    Its.Whose = nullptr;
}

/** A few parts in a frame, for the renderer takes every one in anew; those of another one before are told to forget it first. Returns 0 when all is done. */
int32 UPalmRim::Mark(FMarks& Its, const AActor* Whose, int32 Most)
{
    if (!Whose || Its.Whose.Get() != Whose)
    {
        for (int32 Left = Most; Left > 0 && Its.Parts.Num();)
            if (UPrimitiveComponent* const Part = Its.Parts.Pop(EAllowShrinking::No).Get())
            {
                Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, false);
                --Left;
            }
        if (Its.Parts.Num()) return 1;
        Its.Whose = Whose;
    }
    if (!Whose) return 0;
    Its.Parts.RemoveAllSwap([](const TWeakObjectPtr<UPrimitiveComponent>& Gone) { return !Gone.IsValid(); }, EAllowShrinking::No);       // the edges of a car's doors are made anew at every cut
    int32 Told = 0;
    TInlineComponentArray<UPrimitiveComponent*> Parts(Whose);
    // What somebody else has hung on him or on the car, a gun, a driver, a lamp's glass, is in the picture, too. He himself, when he sits in it, is on his own list.
    const AActor* const Else = &Its == &His ? nullptr : His.Whose.Get();
    TArray<USceneComponent*> Hung;
    if (const USceneComponent* const Root = Whose->GetRootComponent()) Root->GetChildrenComponents(true, Hung);
    for (USceneComponent* const Each : Hung)
        if (UPrimitiveComponent* const Part = Each && Each->GetOwner() != Whose && Each->GetOwner() != Else ? Cast<UPrimitiveComponent>(Each) : nullptr) Parts.Add(Part);
    for (UPrimitiveComponent* const Part : Parts)
    {
        if (!Part->IsRegistered()) continue;
        if (Part->LightingChannels.bChannel2)
        {
            if (&Its == &Cars && Part->GetOwner() == Whose) Its.Parts.AddUnique(Part);      // the edge of a door is made out of the door and has it from there: it is to forget it, too
            continue;
        }
        Part->SetLightingChannels(Part->LightingChannels.bChannel0, Part->LightingChannels.bChannel1, true);
        Its.Parts.AddUnique(Part);
        if (++Told >= Most) break;
    }
    return Told;
}

void UPalmRim::Off()
{
    Forget(His);
    Forget(Cars);
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    for (int32 I = 0; I < 2; ++I) { Lights[I] = nullptr; Sides[I] = FSide(); Places[I] = Hands[I] = I; Quick[I] = 0.f; }
    WashFor = 0;
    bWashGoes = false;
    Wash = nullptr;
    Washed = nullptr;
    Sheen = FSide();
    Fills = Lits = Idle = 0.f;
    Lifts = 1.f;
    bHolds = bClose = false;
    Shaped = -1;
}

bool UPalmRim::Make(UWorld& World)
{
    Holder = PalmTinyHolder(World);
    if (!Holder) return false;
    for (TObjectPtr<USpotLightComponent>* const Each : { &Lights[0], &Lights[1], &Wash })
    {
        TObjectPtr<USpotLightComponent>& Light = *Each;
        Light = NewObject<USpotLightComponent>(Holder, NAME_None, RF_Transient);
        Light->SetMobility(EComponentMobility::Movable);
        Light->bUseInverseSquaredFalloff = false;       // as strong on the far shoulder as on the near one, and no hot spot on the car it stands over
        Light->LightFalloffExponent = 1.5f;
        Light->InverseExposureBlend = 1.f;              // measured in the picture, not in the world: the same edge however wide the eye is open
        Light->Intensity = 0.f;
        Light->SpecularScale = 1.f;                     // black cloth has no edge but the shine
        Light->IndirectLightingIntensity = 0.f;
        Light->VolumetricScatteringIntensity = 0.f;
        Light->CastShadows = false;
        Light->bAffectReflection = false;
        Light->bAffectGlobalIllumination = false;
        Light->bAffectTranslucentLighting = false;
        Light->LightingChannels.bChannel0 = false;
        Light->LightingChannels.bChannel1 = false;
        Light->LightingChannels.bChannel2 = true;       // the people's; no wall and no road has it
        Light->SetVisibleFlag(false);
        if (Each == &Wash)
        {
            Light->AttenuationRadius = WashReach;
            Light->InnerConeAngle = 48.f;
            Light->OuterConeAngle = 74.f;
            Light->SourceRadius = 60.f;
            Light->SoftSourceRadius = 220.f;
            Light->DiffuseScale = .3f;
        }
        Light->SetupAttachment(Holder->GetRootComponent());
        Light->RegisterComponent();
    }
    Shaped = -1;
    return true;
}

void UPalmRim::Shape(int32 Kind)
{
    const bool bStops = Kind == 0 && CVarRimBlock.GetValueOnGameThread() != 0;
    const int32 Is = bStops ? 3 : Kind;
    if (Shaped == Is) return;
    Shaped = Is;
    bWheels = Kind == 1;
    for (USpotLightComponent* const Light : Lights)
    {
        Light->SetAttenuationRadius(RimReach[Kind]);
        Light->SetInnerConeAngle(RimCone[Kind]);
        Light->SetOuterConeAngle(RimEnds[Kind]);
        Light->SetSourceRadius(RimSize[Kind]);
        Light->SetSoftSourceRadius(RimSoft[Kind]);
        Light->SetDiffuseScale(RimDull[Kind]);
        Light->SetSpecularScale(RimShine[Kind]);
        Light->CastShadows = bStops;
        Light->ShadowResolutionScale = 0.f;             // that is: no shadow map, whatever the rest says
        Light->ContactShadowLength = bStops ? ManStops : 0.f;
        Light->ContactShadowLengthInWS = true;
        Light->MarkRenderStateDirty();
    }
}

// The map's lamps by where they stand round him: some 800, a few in a frame, so a round takes a fifth of a second; all of them at once with a cut.
void UPalmRim::Count(const UWorld& World, const FVector& At, bool bAtOnce)
{
    const int32 Many = FPalmBeachLook::LampCount(&World);
    if (bAtOnce) NextLamp = 0;
    if (NextLamp == 0)
    {
        Counted = At;
        for (FLinearColor& Sum : Sums) Sum = FLinearColor::Black;
    }
    for (const int32 End = bAtOnce ? Many : FMath::Min(Many, NextLamp + RimEach); NextLamp < End; ++NextLamp)
    {
        FPalmBeachLook::FLampSeen Seen;
        if (!FPalmBeachLook::LampAt(&World, NextLamp, Seen)) continue;
        const ULocalLightComponent* const Light = Seen.Light.Get();
        if (!Light || Light->Intensity <= 0.f || !Light->bAffectsWorld || !Light->IsVisible()) continue;
        const FVector Way = Light->GetComponentLocation() - Counted;
        if (Way.SizeSquared() > FMath::Square(double(Light->AttenuationRadius))) continue;
        const float Gives = PalmLampGives(*Light, Counted);
        if (Gives <= .002f) continue;
        FLinearColor Colour(Light->LightColor);
        if (Light->bUseTemperature) Colour *= FLinearColor::MakeFromColorTemperature(Light->Temperature);
        // Between two winds it counts for both.
        const double Wind = FMath::Atan2(Way.Y, Way.X) / (2. * UE_DOUBLE_PI) * Winds + Winds, Share = FMath::Frac(Wind);
        const int32 First = FMath::FloorToInt32(Wind) % Winds;
        Sums[First] += Colour * float(Gives * (1. - Share));
        Sums[(First + 1) % Winds] += Colour * float(Gives * Share);
    }
    if (NextLamp < Many) return;
    NextLamp = 0;
    for (int32 I = 0; I < Winds; ++I) Around[I] = Sums[I];
}

/** How much of the car's side that one sees the sun does not reach, 0 to 1: a house is in its way, or the car itself. */
float UPalmRim::InShade(const UWorld& World, const APalmVehicle& Ride, const FVector& Eye, float SunYaw, float SunUp) const
{
    const FVector To = FRotator(SunUp, SunYaw, 0.).Vector(), At = Ride.GetActorLocation(), Ahead = Ride.GetActorForwardVector() * Ride.GetHullExtentOld().X * .7;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRimShade), false, &Ride);
    if (const AActor* const Him = His.Whose.Get()) Query.AddIgnoredActor(Him);
    float Blocked = 0.f;
    for (int32 I = -1; I <= 1; ++I)
    {
        const FVector From = At + Ahead * I + FVector(0., 0., 70.);
        if (World.LineTraceTestByChannel(From, From + To * 22000., ECC_Visibility, Query)) Blocked += 1.f / 3.f;
    }
    return FMath::Max(Blocked, .8f * FMath::SmoothStep(.1f, .7f, float(FVector::DotProduct((At - Eye).GetSafeNormal2D(), To.GetSafeNormal2D()))));
}

/** The car he has just left, while it is near; else the next one that stands. One that drives by is not told: it would be gone before all its parts are. */
const APalmVehicle* UPalmRim::Beside(const UWorld& World, const AGulfCharacter& Hero) const
{
    const auto Fits = [](const APalmVehicle* One) { return One && !One->IsHidden() && !One->IsInTraffic() && One->GetSpeedKmh() < 3.f; };
    const FVector Here = Hero.GetActorLocation();
    if (const APalmVehicle* const Was = Car.Get(); Fits(Was) && FVector::DistSquared(Was->GetActorLocation(), Here) < FMath::Square(1900.)) return Was;
    const APalmVehicle* Best = nullptr;
    double Near = FMath::Square(1500.);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
        if (const APalmVehicle* const One = Each.Get(); Fits(One))
            if (const double Far = FVector::DistSquared(One->GetActorLocation(), Here); Far < Near) { Near = Far; Best = One; }
    return Best;
}

/** Whom a film camera's picture is about: who is next to its middle and large in it, he before the others, a man before a car. Nobody, when neither is near. */
const AActor* UPalmRim::InPicture(const UWorld& World, const AActor& Him, const FVector& Eye, const FRotator& Looking, float Fov) const
{
    const FVector Ahead = Looking.Vector();
    const double Open = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(double(Fov), 5., 150.) * .5));
    const AActor* Best = nullptr;
    double Least = 1.2;
    const auto Try = [&](const AActor& One, double Reach, double Handicap)
    {
        // Of a car the part counts that is next to the middle of the picture: a close view of its nose is about the car, too, although its middle is out of sight.
        FVector At = One.GetActorLocation();
        if (const APalmVehicle* const Ride = Cast<APalmVehicle>(&One))
        {
            const FTransform Frame(Ride->GetActorQuat(), At);
            const FVector From = Frame.InverseTransformPosition(Eye), To = Frame.InverseTransformVector(Ahead), Half = Ride->GetHullExtentOld();
            FVector Next = FVector::ZeroVector;
            for (int32 I = 0; I < 3; ++I) Next = (From + To * FMath::Max(60., FVector::DotProduct(Next - From, To))).BoundToBox(-Half, Half);      // to and fro between the line of sight and the box
            At = Frame.TransformPosition(Next);
        }
        // Neither is a view of his face about the car behind him, because his middle is far below the picture: both his lamps went out then, just as the camera had come near.
        else if (const double Level = Ahead.Size2D(); Level > .1) At.Z += FMath::Clamp(Eye.Z + Ahead.Z / Level * FVector::Dist2D(At, Eye) - At.Z, -85., 85.);
        const FVector Way = At - Eye;
        const double Along = FVector::DotProduct(Way, Ahead), Wide = Way.Size() * Open / .84;      // as far away as it looks: a long lens brings it near
        if (One.IsHidden() || Along < 40. || Wide > Reach) return;
        const double Beside = FMath::Max(0., Way.SizeSquared() - Along * Along) / FMath::Square(Along * Open);      // 0 in the middle of the picture, 1 at its edge
        const double So = 1.3 * Beside + Wide / 3000. + Handicap - (Filmed.Get() == &One ? .25 : 0.);
        if (So < Least) { Least = So; Best = &One; }
    };
    Try(Him, 3000., -.35);
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(&World))
        if (const ACharacter* const One = Each.Get(); One && One != &Him) Try(*One, 1500., 0.);
    if (CVarRimCar.GetValueOnGameThread() != 0)
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(&World))
            if (const APalmVehicle* const One = Each.Get(); One && One != &Him && One->GetVehicleKind() == EPalmVehicleKind::Car) Try(*One, 2600., .12);
    return Best;
}

void UPalmRim::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    bWaits = false;
    const float Strength = FMath::Clamp(CVarRim.GetValueOnGameThread(), 0.f, 3.f);
    if (Strength <= 0.f)
    {
        if (Holder || His.Parts.Num() || Cars.Parts.Num())
        {
            Off();
            UE_LOG(LogTemp, Display, TEXT("PALM_RIM off"));
        }
        return;
    }
    UWorld* const World = GetWorld();
    const APalmController* const PC = Cast<APalmController>(World->GetFirstPlayerController());
    const AGulfCharacter* const Hero = PC ? PC->GetHero() : nullptr;
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!Hero || !PalmBeachWalk::View(*PC, Eye, Looking, Fov))
    {
        for (USpotLightComponent* const Light : { Lights[0].Get(), Lights[1].Get(), Wash.Get() }) if (Light && Light->GetVisibleFlag()) Light->SetVisibility(false);
        return;
    }
    const APalmVehicle* const Drives = Cast<APalmVehicle>(PC->GetPawn());
    const bool bDrives = Drives && (Drives->GetVehicleKind() == EPalmVehicleKind::Car || Drives->GetVehicleKind() == EPalmVehicleKind::Bike);
    if (bDrives) Drove = Drives;

    // The hour: nothing in broad daylight.
    const FPalmCityState& City = PalmCity::Now(World);
    FPalmSkyPaint Sky;
    const bool bSky = FPalmBeachLook::SkyPaint(World, Sky);
    const float Dark = PalmCity::Dark(World), SunUp = bSky ? Sky.SunUp : FMath::Lerp(45.f, -8.f, Dark);
    const float Night = FMath::SmoothStep(.15f, .8f, Dark);
    const float Low = (1.f - FMath::SmoothStep(14.f, 27.f, SunUp)) * FMath::SmoothStep(-4.f, -.5f, SunUp) * (City.bRoof ? .35f : 1.f);
    const float Clear = 1.f - .85f * City.Cloud;
    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(600.) || FMath::Abs(FRotator::NormalizeAxis(Looking.Yaw - LookedWas.Yaw)) > 50.;
    EyeWas = Eye;
    LookedWas = Looking;
    // The film camera's half of the window, if there is one, and whether it has just shown something else.
    PalmViews::FPicture Pictures[2];
    const int32 Many = CVarRimTwin.GetValueOnGameThread() != 0 ? FMath::Clamp(PalmViews::Of(*World, Pictures), 1, 2) : 1;
    if (Many != Eyes) UE_LOG(LogTemp, Display, TEXT("PALM_RIM eyes=%d"), Many);
    Eyes = Many;
    const bool bFilmCut = Eyes > 1 && (FVector::DistSquared(Pictures[1].At, FilmAt) > FMath::Square(600.) || FVector::DotProduct(Pictures[1].Ahead, FilmAhead) < .64);
    FilmAt = Pictures[1].At;
    FilmAhead = Pictures[1].Ahead;

    const double Now = World->GetTimeSeconds();
    Haste = FMath::Max(0.f, Haste - DeltaSeconds);

    // Whom the picture is about: him or what he drives, and in a film whom it shows.
    const AActor* Whom = bDrives ? static_cast<const AActor*>(Drives) : Hero;
    if (const AActor* const Seen = PC->GetViewTarget(); Seen && Seen->IsA<ACameraActor>())
    {
        if (Now >= NextFace || bCut)
        {
            const AActor* const Shown = InPicture(*World, *Whom, Eye, Looking, Fov);
            NextFace = Now + (Shown == Filmed.Get() ? .15 : 2.);     // cars that drive through the picture do not pass it on to each other all the time
            // One that comes in at speed has its light at once: nobody sees it come on among the streaks. When the car stood already one did.
            const APalmVehicle* const Comes = Shown == Filmed.Get() ? nullptr : Cast<APalmVehicle>(Shown);
            if (Comes && Comes->GetSpeedKmh() > 12.f) { Haste = .8f; NextLook = 0.; }
            Filmed = Shown;
        }
        if (Filmed.IsValid()) Whom = Filmed.Get();
    }
    else Filmed = nullptr;

    // By day a car in the shade of a house, or seen against the sun.
    if (Now >= NextShade || bCut)
    {
        NextShade = Now + .25;
        const float Want = FMath::Clamp(CVarRimShade.GetValueOnGameThread(), 0.f, 2.f);
        const APalmVehicle* const Ride = Want > 0.f && CVarRimCar.GetValueOnGameThread() != 0 && Night < 1.f && SunUp > 1.f && Clear > .2f ? Cast<APalmVehicle>(Whom) : nullptr;
        Shades = Ride && Ride->GetVehicleKind() == EPalmVehicleKind::Car ? Want * Clear * (1.f - Night) * InShade(*World, *Ride, Eye, Sky.SunYaw, SunUp) : 0.f;
    }
    const bool bHour = FMath::Max3(Night, Low, Shades) > .02f;
    const bool bCalm = CVarRimCalm.GetValueOnGameThread() != 0;
    const float LowSeen = bCalm ? Low * (1.f - FMath::SmoothStep(.4f, .9f, City.Cloud)) : Low;              // a low sun behind a closed cloud puts no side of his car in the shade
    Crowds = bCalm ? FMath::Clamp(5.8f * FMath::Max3(Night, .6f * LowSeen, .4f * Shades), 0.f, 1.f) : 1.f;  // as CarFill, but however small he is in the picture
    // Nobody is told and nobody forgets while the light at the camera shines, but at a cut. A film camera's light stays on, for it is on a face: there it is left for the next cut.
    const UPalmFaceLight* const Glow = World->GetSubsystem<UPalmFaceLight>();
    const bool bGlows = bCalm && !bCut && Glow && Glow->Glows(), bFilmed = PC->GetViewTarget() && PC->GetViewTarget()->IsA<ACameraActor>();

    // Who is told. It stays so for a while after the hour, for the sky goes to and fro when the clock is set by hand, and a street has sun and shade by turns.
    Idle = bHour ? 0.f : Idle + DeltaSeconds;
    if (Idle > 30.f)
    {
        if (Holder || His.Parts.Num() || Cars.Parts.Num())
        {
            // The beams of the car behind, too: they cannot go out for this, so it waits until they are off his car, or for a cut.
            const auto Under = [World](const FMarks& Its) { return Its.Whose.IsValid() && UPalmCarLamps::OnFolk(*World, *Its.Whose.Get()); };
            if (bCalm && !bCut && (Under(Cars) || Under(His))) return;
            bWaits = bCalm && !bFilmed;
            if (bGlows) return;
            bHolds = false;
            const int32 Most = bCalm && bCut ? MAX_int32 : RimParts;
            if (Mark(His, nullptr, Most) + Mark(Cars, nullptr, Most) > 0) return;
            Off();
            bWaits = false;
            UE_LOG(LogTemp, Display, TEXT("PALM_RIM rests: day calm=%d glows=%d cut=%d"), bCalm ? 1 : 0, Glow && Glow->Glows() ? 1 : 0, bCut ? 1 : 0);
        }
        return;
    }
    if (!Holder && !bHour) return;
    if (!bHolds && bGlows && !bFilmed)
    {
        bWaits = true;
        return;
    }
    if (!Holder && !Make(*World)) return;
    // From one to another without a cut the lights go out here and come on there.
    const bool bLeaves = Stands.IsValid() && Stands.Get() != Whom && !bCut && Haste <= 0.f && Sides[0].Shines + Sides[1].Shines > .04f;
    if (bLeaves) Whom = Stands.Get();
    else if (Stands.Get() != Whom)
    {
        for (int32 I = 0; I < 2; ++I) if (Haste > 0.f || Places[I] > 1) Sides[I].Shines = 0.f;       // what a man had would be a flash on a car
        Stands = Whom;
    }
    const APalmVehicle* const Rides = Cast<APalmVehicle>(Whom);

    if (Now >= NextLook || bCut)
    {
        const APalmVehicle* const Own = CVarRimCar.GetValueOnGameThread() == 0 ? nullptr : Rides ? Rides : bDrives ? Drives : Beside(*World, *Hero);
        if (Own && (Car.Get() != Own || bCut)) Needs = PaintNeeds(*Own);
        Car = Own;
        // At a cut nobody sees how it is done; else a few parts in a frame until all are told, and then a look twice a second: he may have put on another shirt.
        const int32 Told = Mark(His, Hero, bCut ? MAX_int32 : RimParts) + Mark(Cars, Own, bCut ? MAX_int32 : RimParts);
        if (Told == 0) NextLook = Now + .5;
        else PalmCity::Did(TEXT("rim"), Told);
        if (UPalmFaceLight* const Face = World->GetSubsystem<UPalmFaceLight>()) Face->HandOver(His.Parts);
        bHolds = true;
    }

    // Where they stand: behind him as the camera sees him, so that nothing but his edges and what looks up is lit.
    const bool bRides = Rides != nullptr;
    const FVector Half = bRides ? Rides->GetHullExtentOld() : FVector(30., 30., 90.), Centre = Whom->GetActorLocation();
    Shape(!bRides ? 0 : Rides->GetVehicleKind() == EPalmVehicleKind::Car ? 1 : 2);
    const APalmVehicle* const Next = bRides ? nullptr : Car.Get();
    const bool bNear = Next && FVector::DistSquared(Next->GetActorLocation(), Centre) < FMath::Square(560.);

    if (Night > 0.f) Count(*World, Centre, bCut || FVector::DistSquared(Centre, Counted) > FMath::Square(3000.));

    const FVector ToSun = FRotator(0., bSky ? Sky.SunYaw : -17., 0.).Vector(), ToMoon = FRotator(0., bSky ? Sky.MoonYaw : -17., 0.).Vector();
    const float Room = 1.f - .7f * FPalmBeachLook::InLobby(World);
    // What the lamps give on one side of him.
    const auto From = [this](const FVector& Side)
    {
        FLinearColor Sum = FLinearColor::Black;
        for (int32 Wind = 0; Wind < Winds; ++Wind)
        {
            const double Angle = 2. * UE_DOUBLE_PI * Wind / Winds, Faces = FMath::Max(0., Side.X * FMath::Cos(Angle) + Side.Y * FMath::Sin(Angle));
            Sum += Around[Wind] * float(Faces * Faces);
        }
        return Sum;
    };
    // One picture: from where he is seen in it, how much of it he is, and what stands behind him for it, on its left and on its right.
    struct FPlace
    {
        FVector Eye, Ahead, View, Right, To[2];
        double Open = 0.;                       // half of the angle it is wide
        FSide Goals[2];
        FLinearColor Both = FLinearColor::Black;
        float Seen = 0.f;
        bool bInside = false;
    };
    // Turned: how far the lights come round from behind him to his sides.
    const auto Look = [&](const FVector& At, const FVector& Ahead, double Open, double Turned, bool bFilm)
    {
        FPlace P;
        P.Eye = At;
        P.Ahead = Ahead;
        P.Open = Open;
        const FVector Way = Centre - At;
        P.View = Way.GetSafeNormal2D(.01, Ahead.GetSafeNormal2D());
        P.Right = FVector(-P.View.Y, P.View.X, 0.);
        const FVector Nose = bRides ? Rides->GetActorForwardVector().GetSafeNormal2D() : P.View;
        const double Along = FMath::Abs(FVector::DotProduct(Nose, P.View)), Across = FMath::Abs(FVector::DotProduct(Nose, P.Right));
        const double Back = (bRides ? Along * Half.X + Across * Half.Y + 230. : 100.) * (1. - .9 * Turned), Aside = (bRides ? Across * Half.X * .55 + Along * Half.Y + 190. : 85.) * (1. + .5 * Turned), Over = bRides ? 270. : 70.;
        const bool bBefore = bNear && (Turned > .3 || FVector::DotProduct(Next->GetActorLocation() - Centre, P.View) < 60.);       // his car is beside him or between him and the camera

        // How much of the picture he is. From inside the car, or with the eye at his ear, there is no edge to see.
        const double Far = Way.Size(), Wide = Far * FMath::Tan(Open);
        P.bInside = Far < (bRides ? Half.X * .8 : 70.) || (bRides && FVector::DistSquared2D(At, Centre) < FMath::Square(Half.Y + 40.));
        P.Seen = Whom->IsHidden() ? 0.f : P.bInside || FVector::DotProduct(Way, Ahead) < -100. ? 0.f : 1.f - FMath::SmoothStep(1900.f, 2900.f, float(Wide));
        if (bFilm) P.Seen *= 1.f - FMath::SmoothStep(.35f, .6f, float(FMath::Acos(FMath::Clamp(FVector::DotProduct(Way.GetSafeNormal(), Ahead), -1., 1.)) - Open));        // it may show something else

        const float Against = FMath::SmoothStep(-.2f, .65f, float(FVector::DotProduct(P.View, ToSun)));
        for (int32 I = 0; I < 2; ++I)
        {
            const FVector Hand = I ? P.Right : -P.Right;
            P.To[I] = P.View * Back + Hand * Aside + FVector(0., 0., Over);
            const float Sun = Low * Clear * FMath::Lerp(.15f, 2.5f, Against) * (.5f + .5f * float(FVector::DotProduct(Hand, ToSun)));
            const float Moon = float(FVector::DotProduct(Hand, ToMoon));
            const float Air = .2f * Low * (1.f - Night) + Night * (bRides ? .48f + .16f * Moon : .5f + .4f * Moon);       // on the moon's side of a man much more than on the other
            const FLinearColor Lamps = From((P.View * .55 + Hand * .83).GetSafeNormal());
            const float Most = Strongest(Lamps), Lamp = Night * .8f * Most / (Most + .35f);
            FLinearColor Sum = SunEdge(SunUp) * Sun + FMath::Lerp(DuskEdge, MoonEdge, Night) * Air;
            if (Most > 0.f) Sum += Lamps * (Lamp / Most);
            P.Both += Sum * .5f;
            const float Full = Strongest(Sum);
            P.Goals[I].Shines = (bWheels ? FMath::Min(Full * FMath::Lerp(CarGain[0], CarGain[1], Night), CarMost) * Needs : bRides ? Full * BikeGain : FMath::Min(Full * ManGain, bBefore ? ManByCar : ManMost)) * Strength * P.Seen * Room;
            if (Full > 0.f) P.Goals[I].Colour = Sum * (1.f / Full);
        }
        return P;
    };
    const double Opens = FMath::DegreesToRadians(FMath::Clamp(double(Fov), 5., 170.) * .5);
    FPlace Seen[2];
    Seen[0] = Look(Eye, Looking.Vector(), Opens, 0., false);
    int32 Want[2] = { 0, 1 };
    float Gives[2] = { 1.f, 1.f };
    if (Eyes > 1)
    {
        const auto Most = [&Seen](int32 Of) { return FMath::Max(Seen[Of].Goals[0].Shines, Seen[Of].Goals[1].Shines); };
        Seen[1] = Look(Pictures[1].At, Pictures[1].Ahead, Pictures[1].Half, 0., true);
        if (Most(1) > TwinLeast && Most(0) <= TwinLeast) { Want[0] = 2; Want[1] = 3; }
        else if (Most(1) > TwinLeast)
        {
            // Two cameras that look at each other: what is behind him for one is before him for the other.
            const float Meets = FMath::SmoothStep(.2f, .9f, float(-FVector::DotProduct(Seen[0].View, Seen[1].View))) * FMath::Min(Seen[0].Seen, Seen[1].Seen);
            if (Meets > 0.f)
            {
                Seen[0] = Look(Eye, Looking.Vector(), Opens, Meets, false);
                Seen[1] = Look(Pictures[1].At, Pictures[1].Ahead, Pictures[1].Half, Meets, true);
            }
            // Of the two that a picture could have it gets the stronger one, and rather one that is an edge in the other picture, too; and never both from the same side.
            for (int32 Of = 0; Of < 2; ++Of)
            {
                const auto Worth = [&](int32 Hand)
                {
                    const FVector Way = Seen[Of].To[Hand].GetSafeNormal2D();
                    const bool bTaken = Of == 1 && FVector::DotProduct(Way, Seen[0].To[Hands[0]].GetSafeNormal2D()) > .6;
                    return (Seen[Of].Goals[Hand].Shines + .02f) * (1.f + .6f * float(FVector::DotProduct(Way, Seen[1 - Of].View))) * (bTaken ? .3f : 1.f);
                };
                if (Worth(1 - Hands[Of]) > 1.5f * Worth(Hands[Of])) Hands[Of] = 1 - Hands[Of];
                Want[Of] = 2 * Of + Hands[Of];
            }
            for (int32 Of = 0; Of < 2; ++Of)
            {
                const float Shone = FMath::SmoothStep(.1f, .8f, float(-FVector::DotProduct(Seen[Of].To[Hands[Of]].GetSafeNormal2D(), Seen[1 - Of].View))) * Seen[1 - Of].Seen;
                Gives[Of] = FMath::Lerp(1.f, TwinSpare[Of], Shone) * FMath::Lerp(1.f, TwinAside[bRides ? 1 : 0], Meets);
            }
        }
        // Whichever has such a place already keeps it.
        if (Places[0] == Want[1] || Places[1] == Want[0]) { Swap(Want[0], Want[1]); Swap(Gives[0], Gives[1]); }
    }
    bClose = bRides && Seen[0].bInside;
    const float Front = Strongest(From(-Seen[0].View));
    Lits = Night * Front / (Front + .7f);

    FSide Goals[2];
    for (int32 I = 0; I < 2; ++I)
    {
        // It goes out before it comes on elsewhere: at a cut in the film the player sees it, too, and nothing may jump in his half.
        if (Places[I] != Want[I] || (bFilmCut && Places[I] > 1)) Places[I] = Nowhere;
        if (Places[I] == Nowhere && (Sides[I].Shines < .04f || (bCut && Want[I] < 2)))
        {
            Places[I] = Want[I];
            Sides[I].Shines = 0.f;
            Quick[I] = .6f;
        }
        Quick[I] = FMath::Max(0.f, Quick[I] - DeltaSeconds);
        if (Places[I] == Nowhere) continue;
        const FPlace& Its = Seen[Places[I] / 2];
        Goals[I] = Its.Goals[Places[I] % 2];
        Goals[I].Shines *= Gives[I];
        Stood[I] = Its.To[Places[I] % 2];
    }
    // When the frames come late the weaker one goes.
    Slow = FMath::Clamp(Slow + (City.Late > .2f ? DeltaSeconds : -.25f * DeltaSeconds), 0.f, 4.f);
    if (Goals[1 - Keeps].Shines > 1.5f * Goals[Keeps].Shines) Keeps = 1 - Keeps;
    if (Slow > 2.f) Goals[1 - Keeps].Shines = 0.f;
    if (bLeaves) Goals[0].Shines = Goals[1].Shines = 0.f;

    for (int32 I = 0; I < 2; ++I)
    {
        USpotLightComponent* const Light = Lights[I];
        if (!Light) continue;
        FSide& Edge = Sides[I];
        const bool bAtOnce = bCut && Places[I] < 2, bGone = Places[I] == Nowhere;
        Edge.Shines = bAtOnce ? Goals[I].Shines : FMath::FInterpTo(Edge.Shines, Goals[I].Shines, DeltaSeconds, bGone ? 20.f : bLeaves ? 6.f : Haste > 0.f ? 9.f : Quick[I] > 0.f ? 6.f : 2.f);
        if (!bGone) Edge.Colour = bAtOnce || Edge.Shines < .02f ? Goals[I].Colour : FMath::CInterpTo(Edge.Colour, Goals[I].Colour, DeltaSeconds, Quick[I] > 0.f ? 6.f : 2.f);
        const bool bOn = Edge.Shines > .01f;
        if (Light->GetVisibleFlag() != bOn) Light->SetVisibility(bOn);
        if (!bOn) continue;
        if (!FMath::IsNearlyEqual(Light->Intensity, Edge.Shines, .004f)) Light->SetIntensity(Edge.Shines);
        if (const FColor Tint = Edge.Colour.ToFColorSRGB(); Tint != Light->LightColor) Light->SetLightColor(Edge.Colour);
        Light->SetWorldLocationAndRotation(Centre + Stood[I], (-Stood[I]).ToOrientationQuat());
    }
    // The car behind him, which has nothing of these two, was a dark shape again: one more light over its side. It hangs between him and the car, so that he turns his back to it; where it finds the side of him that one sees, it is weaker.
    if (Wash)
    {
        // In a film whichever stands by him. When he walks along a row of them himself they were not to light up one after the other: only the one he has driven.
        const APalmVehicle* const Which = Next && (Filmed.IsValid() || Next == Drove.Get()) ? Next : nullptr;
        const APalmVehicle* Under = Washed.Get();
        if (bCut || Sheen.Shines < .03f || !Under) Washed = Under = Which;
        float Goal = 0.f;
        bool bStays = false;
        if (Under)
        {
            const FVector At = Under->GetActorLocation();
            // How much of a picture the car is. Out of the picture it costs nothing.
            const auto Shows = [&At](const FPlace& In)
            {
                const FVector Off = At - In.Eye;
                const double Open = FMath::Min(In.Open, FMath::DegreesToRadians(75.)), Away = FMath::Acos(FMath::Clamp(FVector::DotProduct(Off.GetSafeNormal(), In.Ahead), -1., 1.));
                return (1.f - FMath::SmoothStep(1900.f, 2900.f, float(Off.Size() * FMath::Tan(Open)))) * (1.f - FMath::SmoothStep(.35f, .6f, float(Away - Open)));
            };
            // Of two pictures the one has it that shows more of the car, and there, too, it goes out before it hangs elsewhere.
            const int32 Rather = Eyes < 2 ? 0 : Shows(Seen[1]) > Shows(Seen[0]) + (WashFor == 1 ? -.2f : .2f) ? 1 : 0;
            if (Rather != WashFor || (bFilmCut && WashFor == 1)) bWashGoes = true;
            if (bWashGoes && (Sheen.Shines < .05f || (bCut && Rather == 0))) { WashFor = Rather; bWashGoes = false; }
            bStays = Under == Which && !bLeaves && Slow <= 2.f && !bWashGoes;
            if (!bWashGoes)
            {
                const FPlace& In = Seen[WashFor];
                const FVector Here = (In.Eye - At).GetSafeNormal2D(.01, -In.View), Its = Under->GetActorForwardVector().GetSafeNormal2D(), Size = Under->GetHullExtentOld();
                const double Skin = 1. / FMath::Sqrt(FMath::Square(FVector::DotProduct(Its, Here) / Size.X) + FMath::Square((Its.X * Here.Y - Its.Y * Here.X) / Size.Y));     // how far its side is from its middle on the way to the camera
                const double Before = FVector::DotProduct(Centre - At, Here), Past = FMath::Abs(FVector::DotProduct(Centre - At, FVector(-Here.Y, Here.X, 0.)));
                const double Between = FMath::SmoothStep(-40., 40., Before - Skin) * (1. - FMath::SmoothStep(110., 210., Past));       // he walks round the corner of the car, and the shine on it must not jump
                const double Out = Skin + FMath::Lerp(double(WashOut), FMath::Clamp(Before - Skin - 50., 55., double(WashOut)), Between);
                const FVector To = Here * Out + FVector(0., 0., WashUp), Him = (Centre + FVector(0., 0., 60.) - At - To).GetSafeNormal();
                if (bStays)
                {
                    const float Finds = FMath::SmoothStep(.28f, .6f, float(FVector::DotProduct(Him, -To.GetSafeNormal()))) * FMath::SmoothStep(-.3f, .3f, float(FVector::DotProduct(Him, In.View)));
                    Goal = FMath::Min(Strongest(In.Both) * WashGain, WashMost) * Needs * (1.f - .65f * Finds) * Shows(In) * Strength * Room;
                }
                Wash->SetWorldLocationAndRotation(At + To, (-To).ToOrientationQuat());
            }
        }
        const FLinearColor& Both = Seen[WashFor].Both;
        Sheen.Shines = !Under ? 0.f : bCut && WashFor == 0 ? Goal : FMath::FInterpTo(Sheen.Shines, Goal, DeltaSeconds, bWashGoes ? 20.f : bStays ? 2.f : 6.f);
        const FLinearColor Tint = Strongest(Both) > 0.f ? FMath::Lerp(Both * (1.f / Strongest(Both)), FLinearColor::White, .25f) : FLinearColor::White;
        Sheen.Colour = bCut || Sheen.Shines < .02f ? Tint : FMath::CInterpTo(Sheen.Colour, Tint, DeltaSeconds, 2.f);
        const bool bOn = Sheen.Shines > .01f;
        if (Wash->GetVisibleFlag() != bOn) Wash->SetVisibility(bOn);
        if (bOn && !FMath::IsNearlyEqual(Wash->Intensity, Sheen.Shines, .004f)) Wash->SetIntensity(Sheen.Shines);
        if (bOn && Sheen.Colour.ToFColorSRGB() != Wash->LightColor) Wash->SetLightColor(Sheen.Colour);
    }
    // At night a face was as black as the trousers, also in front of a film camera: the light there gives more while this is at work.
    Lifts = FMath::Lerp(1.f, 1.55f, Night);
    Fills = FMath::FInterpTo(Fills, FMath::Clamp(CVarRimFill.GetValueOnGameThread(), 0.f, 1.f) * FMath::Max3(Night, .6f * (bWheels ? LowSeen : Low), .4f * Shades) * Seen[0].Seen * Room, DeltaSeconds, bCut ? 0.f : Haste > 0.f ? 9.f : 3.f);

    if (Now >= NextLine)
    {
        NextLine = Now + 10.;
        UE_LOG(LogTemp, Display, TEXT("PALM_RIM %s"), *Status());
    }
}

FString UPalmRim::Status() const
{
    const auto Say = [this](int32 I) { return FString::Printf(TEXT("%.2f(%.2f,%.2f,%.2f)"), Sides[I].Shines, Sides[I].Colour.R, Sides[I].Colour.G, Sides[I].Colour.B); };
    float Lamps = 0.f;
    for (const FLinearColor& Each : Around) Lamps += Strongest(Each);
    return FString::Printf(TEXT("t=%.0f who=%s dark=%.2f left=%s right=%s lamps=%.2f front=%.2f shade=%.2f wash=%.2f fill=%.2f his_parts=%d car_parts=%d lights=%d block=%d eyes=%d places=%d,%d wash_for=%d"), GetWorld()->GetTimeSeconds(), bWheels ? TEXT("car") : Cast<AGulfCharacter>(Stands.Get()) ? TEXT("man") : TEXT("other"),
        PalmCity::Dark(GetWorld()), *Say(0), *Say(1), Lamps, Lits, Shades, Sheen.Shines, Fills, His.Parts.Num(), Cars.Parts.Num(), int32(Lights[0] && Lights[0]->GetVisibleFlag()) + int32(Lights[1] && Lights[1]->GetVisibleFlag()) + int32(Wash && Wash->GetVisibleFlag()), Shaped == 3 ? 1 : 0, Eyes, Places[0], Places[1], WashFor);
}

static FAutoConsoleCommandWithWorld GPalmRimStatus(TEXT("palm.Rim.Status"), TEXT("The two lights behind him: how strong, what colour, what the lamps around give."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (const UPalmRim* const Self = UPalmRim::Of(World)) UE_LOG(LogTemp, Display, TEXT("PALM_RIM status %s"), *Self->Status());
    }));
