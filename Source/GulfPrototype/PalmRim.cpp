#include "PalmRim.h"

#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmFaceLight.h"
#include "PalmLampContact.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachWk.h"
#include "PalmRoster.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"

#include "Camera/CameraActor.h"
#include "Components/MeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"

namespace
{
TAutoConsoleVariable<float> CVarRim(TEXT("palm.Rim"), 1.f, TEXT("How strong the edge of light is that parts him and his car from the dark behind them, 0 to 3; it is there while the sun is low and at night. 0 = none, as before."));
TAutoConsoleVariable<int32> CVarRimCar(TEXT("palm.Rim.Car"), 1, TEXT("1 = his car has it, too, while he drives it or stands beside it. 0 = only people."));
TAutoConsoleVariable<float> CVarRimFill(TEXT("palm.Rim.Fill"), 1.f, TEXT("How much of the weak light at the camera (palm.FaceLight) he gets when nobody else is near, 0 to 1. 0 = none, as before."));

constexpr int32 RimEach = 64, RimParts = 8;     // lamps looked at, and parts told, in one frame
constexpr float RimReach[2] = { 760.f, 1350.f }, RimGain = 2.6f, RimDull[2] = { .45f, 1.f }, RimSize[2] = { 22.f, 40.f }, RimSoft[2] = { 90.f, 170.f };        // for a man and for a car. They reach no further than they must, or whoever walks behind him lights up
// Clear coat is a mirror. With all of the shine the bonnet was one pale sheet where the town should be seen in it, and a long lamp left a white patch with a hard edge at the foot of the windscreen. So a car gets the light and next to none of the shine.
// By day and by night: so much of the light, so much of the shine; and never more light than white paint can bear.
constexpr float CarGain[2] = { 2.4f, 1.15f }, CarShine[2] = { .02f, .08f }, CarMost = 1.5f;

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
                    return FMath::Lerp(1.f, .38f, FMath::SmoothStep(.06f, .5f, Paint.GetLuminance()));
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
    for (int32 I = 0; I < 2; ++I) { Lights[I] = nullptr; Sides[I] = FSide(); }
    Fills = Idle = 0.f;
    Lifts = 1.f;
    bHolds = bShaped = false;
}

bool UPalmRim::Make(UWorld& World)
{
    Holder = PalmTinyHolder(World);
    if (!Holder) return false;
    for (TObjectPtr<UPointLightComponent>& Light : Lights)
    {
        Light = NewObject<UPointLightComponent>(Holder, NAME_None, RF_Transient);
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
        Light->SetupAttachment(Holder->GetRootComponent());
        Light->RegisterComponent();
    }
    bShaped = false;
    return true;
}

void UPalmRim::Shape(bool bForCar, float Night)
{
    const float Shine = bForCar ? FMath::Lerp(CarShine[0], CarShine[1], Night) : 1.f;       // in a few steps from day to night, for each time the renderer takes the light in anew
    if (bShaped && bWheels == bForCar && FMath::Abs(Shine - Shone) < .018f) return;
    bShaped = true;
    bWheels = bForCar;
    Shone = Shine;
    for (UPointLightComponent* const Light : Lights)
    {
        Light->SetAttenuationRadius(RimReach[bForCar]);
        Light->SetSourceRadius(RimSize[bForCar]);
        Light->SetSoftSourceRadius(RimSoft[bForCar]);
        Light->SetDiffuseScale(RimDull[bForCar]);       // for a man more shine than light: black trousers get their edge, and a white shirt does not burn
        Light->SetSpecularScale(Shine);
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
        for (UPointLightComponent* const Light : Lights) if (Light && Light->GetVisibleFlag()) Light->SetVisibility(false);
        return;
    }
    const APalmVehicle* const Drives = Cast<APalmVehicle>(PC->GetPawn());
    const bool bDrives = Drives && (Drives->GetVehicleKind() == EPalmVehicleKind::Car || Drives->GetVehicleKind() == EPalmVehicleKind::Bike);

    // The hour: nothing in broad daylight.
    const FPalmCityState& City = PalmCity::Now(World);
    FPalmSkyPaint Sky;
    const bool bSky = FPalmBeachLook::SkyPaint(World, Sky);
    const float Dark = PalmCity::Dark(World), SunUp = bSky ? Sky.SunUp : FMath::Lerp(45.f, -8.f, Dark);
    const float Night = FMath::SmoothStep(.15f, .8f, Dark);
    const float Low = (1.f - FMath::SmoothStep(14.f, 27.f, SunUp)) * FMath::SmoothStep(-4.f, -.5f, SunUp) * (City.bRoof ? .35f : 1.f);
    const float Clear = 1.f - .85f * City.Cloud;
    const bool bHour = FMath::Max(Night, Low) > .02f;

    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(600.) || FMath::Abs(FRotator::NormalizeAxis(Looking.Yaw - LookedWas.Yaw)) > 50.;
    EyeWas = Eye;
    LookedWas = Looking;

    // Who is told. It stays so for a while after the hour, for the sky goes to and fro when the clock is set by hand.
    Idle = bHour ? 0.f : Idle + DeltaSeconds;
    if (Idle > 12.f)
    {
        if (Holder || His.Parts.Num() || Cars.Parts.Num())
        {
            bHolds = false;
            if (Mark(His, nullptr, RimParts) + Mark(Cars, nullptr, RimParts) > 0) return;
            Off();
            UE_LOG(LogTemp, Display, TEXT("PALM_RIM rests: day"));
        }
        return;
    }
    if (!Holder && (!bHour || !Make(*World))) return;
    const double Now = World->GetTimeSeconds();

    // Whom the picture is about: him or what he drives, and in a film whom it shows. From one to another without a cut the lights go out here and come on there.
    const AActor* Whom = bDrives ? static_cast<const AActor*>(Drives) : Hero;
    if (const AActor* const Seen = PC->GetViewTarget(); Seen && Seen->IsA<ACameraActor>())
    {
        if (Now >= NextFace || bCut)
        {
            const AActor* const Shown = InPicture(*World, *Whom, Eye, Looking, Fov);
            NextFace = Now + (Shown == Filmed.Get() ? .3 : 2.);      // cars that drive through the picture do not pass it on to each other all the time
            Filmed = Shown;
        }
        if (Filmed.IsValid()) Whom = Filmed.Get();
    }
    else Filmed = nullptr;
    const bool bLeaves = Stands.IsValid() && Stands.Get() != Whom && !bCut && Sides[0].Shines + Sides[1].Shines > .04f;
    if (bLeaves) Whom = Stands.Get(); else Stands = Whom;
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
    Shape(bRides && Rides->GetVehicleKind() == EPalmVehicleKind::Car, Night);
    const FVector Way = Centre - Eye, View = Way.GetSafeNormal2D(.01, Looking.Vector().GetSafeNormal2D()), Right(-View.Y, View.X, 0.);
    const FVector Nose = bRides ? Rides->GetActorForwardVector().GetSafeNormal2D() : View;
    const double Along = FMath::Abs(FVector::DotProduct(Nose, View)), Across = FMath::Abs(FVector::DotProduct(Nose, Right));
    const double Back = bRides ? Along * Half.X + Across * Half.Y + 230. : 200., Aside = bRides ? Across * Half.X * .55 + Along * Half.Y + 190. : 290., Over = bRides ? 270. : 190.;

    // How much of the picture he is. From inside the car, or with the eye at his ear, there is no edge to see.
    const double Far = Way.Size(), Wide = Far * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(double(Fov), 5., 170.) * .5));
    const bool bInside = Far < (bRides ? Half.X * .8 : 70.) || (bRides && FVector::DistSquared2D(Eye, Centre) < FMath::Square(Half.Y + 40.));
    const float Seen = Whom->IsHidden() ? 0.f : bInside || FVector::DotProduct(Way, Looking.Vector()) < -100. ? 0.f : 1.f - FMath::SmoothStep(1900.f, 2900.f, float(Wide));

    if (Night > 0.f) Count(*World, Centre, bCut || FVector::DistSquared(Centre, Counted) > FMath::Square(3000.));

    const FVector ToSun = FRotator(0., bSky ? Sky.SunYaw : -17., 0.).Vector(), ToMoon = FRotator(0., bSky ? Sky.MoonYaw : -17., 0.).Vector();
    const float Against = FMath::SmoothStep(-.2f, .65f, float(FVector::DotProduct(View, ToSun)));
    const float Room = 1.f - .7f * FPalmBeachLook::InLobby(World);
    FSide Goals[2];
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Hand = I ? Right : -Right, From = (View * .55 + Hand * .83).GetSafeNormal();
        const float Sun = Low * Clear * FMath::Lerp(.15f, 2.5f, Against) * (.5f + .5f * float(FVector::DotProduct(Hand, ToSun)));
        const float Air = .2f * Low * (1.f - Night) + Night * (.48f + .16f * float(FVector::DotProduct(Hand, ToMoon)));
        FLinearColor Lamps = FLinearColor::Black;
        for (int32 Wind = 0; Wind < Winds; ++Wind)
        {
            const double Angle = 2. * UE_DOUBLE_PI * Wind / Winds;
            const double Faces = FMath::Max(0., From.X * FMath::Cos(Angle) + From.Y * FMath::Sin(Angle));
            Lamps += Around[Wind] * float(Faces * Faces);
        }
        const float Most = Strongest(Lamps), Lamp = Night * .8f * Most / (Most + .35f);
        FLinearColor Sum = SunEdge(SunUp) * Sun + FMath::Lerp(DuskEdge, MoonEdge, Night) * Air;
        if (Most > 0.f) Sum += Lamps * (Lamp / Most);
        const float Full = Strongest(Sum);
        Goals[I].Shines = (bWheels ? FMath::Min(Full * FMath::Lerp(CarGain[0], CarGain[1], Night), CarMost) * Needs : Full * RimGain) * Strength * Seen * Room;
        if (Full > 0.f) Goals[I].Colour = Sum * (1.f / Full);
    }
    // When the frames come late the weaker one goes.
    Slow = FMath::Clamp(Slow + (City.Late > .2f ? DeltaSeconds : -.25f * DeltaSeconds), 0.f, 4.f);
    if (Goals[1 - Keeps].Shines > 1.5f * Goals[Keeps].Shines) Keeps = 1 - Keeps;
    if (Slow > 2.f) Goals[1 - Keeps].Shines = 0.f;
    if (bLeaves) Goals[0].Shines = Goals[1].Shines = 0.f;

    for (int32 I = 0; I < 2; ++I)
    {
        UPointLightComponent* const Light = Lights[I];
        if (!Light) continue;
        FSide& Side = Sides[I];
        Side.Shines = bCut ? Goals[I].Shines : FMath::FInterpTo(Side.Shines, Goals[I].Shines, DeltaSeconds, bLeaves ? 6.f : 2.f);
        Side.Colour = bCut || Side.Shines < .02f ? Goals[I].Colour : FMath::CInterpTo(Side.Colour, Goals[I].Colour, DeltaSeconds, 2.f);
        const bool bOn = Side.Shines > .01f;
        if (Light->GetVisibleFlag() != bOn) Light->SetVisibility(bOn);
        if (!bOn) continue;
        if (!FMath::IsNearlyEqual(Light->Intensity, Side.Shines, .004f)) Light->SetIntensity(Side.Shines);
        if (const FColor Tint = Side.Colour.ToFColorSRGB(); Tint != Light->LightColor) Light->SetLightColor(Side.Colour);
        const FVector Hand = I ? Right : -Right;
        Light->SetWorldLocation(Centre + View * Back + Hand * Aside + FVector(0., 0., Over));
    }
    // At night a face was as black as the trousers, also in front of a film camera: the light there gives more while this is at work.
    Lifts = FMath::Lerp(1.f, 1.55f, Night);
    Fills = FMath::FInterpTo(Fills, FMath::Clamp(CVarRimFill.GetValueOnGameThread(), 0.f, 1.f) * FMath::Max(Night, .6f * Low) * Seen * Room, DeltaSeconds, bCut ? 0.f : 3.f);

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
    return FString::Printf(TEXT("t=%.0f who=%s dark=%.2f left=%s right=%s lamps=%.2f fill=%.2f his_parts=%d car_parts=%d lights=%d"), GetWorld()->GetTimeSeconds(), bWheels ? TEXT("car") : Cast<AGulfCharacter>(Stands.Get()) ? TEXT("man") : TEXT("other"),
        PalmCity::Dark(GetWorld()), *Say(0), *Say(1), Lamps, Fills, His.Parts.Num(), Cars.Parts.Num(), int32(Lights[0] && Lights[0]->GetVisibleFlag()) + int32(Lights[1] && Lights[1]->GetVisibleFlag()));
}

static FAutoConsoleCommandWithWorld GPalmRimStatus(TEXT("palm.Rim.Status"), TEXT("The two lights behind him: how strong, what colour, what the lamps around give."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (const UPalmRim* const Self = UPalmRim::Of(World)) UE_LOG(LogTemp, Display, TEXT("PALM_RIM status %s"), *Self->Status());
    }));
