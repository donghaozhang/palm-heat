#include "PalmLampContact.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarContact(TEXT("palm.LampContact"), 3,
    TEXT("At night so many of the map's lamps, the ones that light what the camera looks at, give people and cars a short shadow where they touch the ground; 0 = none, as before. Followed while playing."), ECVF_Default);
TAutoConsoleVariable<float> CVarContactLength(TEXT("palm.LampContact.Length"), 60.f, TEXT("How far from its cause such a shadow reaches, in centimetres."), ECVF_Default);
TAutoConsoleVariable<float> CVarContactDeep(TEXT("palm.LampContact.Deep"), .8f, TEXT("How much of the lamp's light it takes away, 0 to 1."), ECVF_Default);
TAutoConsoleVariable<float> CVarLanes(TEXT("palm.LaneLamps"), .45f,
    TEXT("How much of their blue green the strong lamps in the lanes behind the houses lose, 0 to 1, so that walls, gates and ground under them have colours of their own; 0 = none, as before. Followed while playing."), ECVF_Default);

constexpr int32 ContactMost = 6, ContactEach = 64;     // lamps at the most, and lamps looked at in one frame

// As bright as it was, but nearer to white.
FColor Paler(const FColor& Own, float Share)
{
    if (Share <= 0.f) return Own;
    const FLinearColor Full(Own);
    const float Bright = Full.GetLuminance();
    return FMath::Lerp(Full, FLinearColor(Bright, Bright, Bright), Share).ToFColorSRGB();
}
}

// What a lamp gives at a place, in the renderer's units and by its rules, but for a picture in the glass.
float PalmLampGives(const ULocalLightComponent& Light, const FVector& At)
{
    const FVector Way = At - Light.GetComponentLocation();
    const double Far = Way.Size(), Share = Far / FMath::Max(double(Light.AttenuationRadius), 1.);
    if (Share >= 1. || Far < 1.) return 0.f;
    const double Facing = FVector::DotProduct(Light.GetComponentTransform().GetUnitAxis(EAxis::X), Way) / Far;
    double Cone = 1.;
    if (const USpotLightComponent* Spot = Cast<USpotLightComponent>(&Light))
    {
        const double Edge = Spot->GetCosHalfConeAngle(), Full = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(double(Spot->InnerConeAngle), 0., 89.)));
        Cone = FMath::Square(FMath::Clamp((Facing - Edge) / FMath::Max(Full - Edge, .001), 0., 1.));
    }
    else if (Light.IsA<URectLightComponent>()) Cone = FMath::Max(Facing, 0.);
    if (Cone <= 0.) return 0.f;
    const UPointLightComponent* const Point = Cast<UPointLightComponent>(&Light);
    const double Fall = Point && !Point->bUseInverseSquaredFalloff ? FMath::Pow(1. - Share * Share, double(Point->LightFalloffExponent))
        : FMath::Square(1. - FMath::Square(Share * Share)) / (Far * Far + 1.);
    return float(Light.ComputeLightBrightness() * Cone * Fall);
}

bool UPalmLampContact::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmLampContact::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLampContact, STATGROUP_Tickables);
}

void UPalmLampContact::Deinitialize()
{
    Held.Reset();       // the lamps go with their world
    Super::Deinitialize();
}

// The fields are written straight, as a lamp that is not movable refuses the setters; the renderer takes the lamp in anew at the end of the frame.
void UPalmLampContact::Write(const FHeld& Lamp) const
{
    ULocalLightComponent* const Light = Lamp.Light.Get();
    if (!Light) return;
    Light->CastShadows = true;
    Light->CastDynamicShadows = true;
    Light->ShadowResolutionScale = 0.f;
    Light->ContactShadowLength = LengthWas;
    Light->ContactShadowLengthInWS = true;
    Light->ContactShadowCastingIntensity = Lamp.Deep;
    Light->MarkRenderStateDirty();
}

void UPalmLampContact::GiveBack(const FHeld& Lamp)
{
    ULocalLightComponent* const Light = Lamp.Light.Get();
    if (!Light) return;
    Light->CastShadows = Lamp.bOwnShadows;
    Light->CastDynamicShadows = Lamp.bOwnDynamic;
    Light->ShadowResolutionScale = Lamp.OwnResolution;
    Light->ContactShadowLength = Lamp.OwnLength;
    Light->ContactShadowLengthInWS = Lamp.bOwnInWorld;
    Light->ContactShadowCastingIntensity = Lamp.OwnDeep;
    Light->MarkRenderStateDirty();
}

// Behind the houses the map has lamps of mercury, six times as strong as any other and with next to no red in them: a white wall, a green gate and the ground all had the one colour. They stay the coldest lamps
// of the town, but half as deep. They are known by what they are, each is looked at once, and only a change of the switch writes to them again.
void UPalmLampContact::Pale(const UWorld& World)
{
    const float Want = FMath::Clamp(CVarLanes.GetValueOnGameThread(), 0.f, 1.f);
    if (Want != Paled)
    {
        for (const FLane& Lane : Lanes)
            if (ULocalLightComponent* const Light = Lane.Light.Get(); Light && Light->LightColor == Paler(Lane.Own, Paled)) Light->SetLightFColor(Paler(Lane.Own, Want));
        Paled = Want;
    }
    const int32 Count = FPalmBeachLook::LampCount(&World), Had = Lanes.Num();
    if (Count == PaledTo) return;
    if (Count < PaledTo) PaledTo = 0;           // the look was laid on anew
    for (; PaledTo < Count; ++PaledTo)
    {
        FPalmBeachLook::FLampSeen Seen;
        if (!FPalmBeachLook::LampAt(&World, PaledTo, Seen) || Seen.Own < 100.f) continue;
        USpotLightComponent* const Light = Cast<USpotLightComponent>(Seen.Light.Get());
        if (!Light || Lanes.ContainsByPredicate([Light](const FLane& One) { return One.Light == Light; })) continue;
        const FLinearColor Colour(Light->LightColor);
        if (FMath::Min(Colour.G, Colour.B) < 2.5f * Colour.R || FMath::Abs(Colour.G - Colour.B) > .3f * Colour.B) continue;
        Lanes.Add({Seen.Light, Light->LightColor});
        Light->SetLightFColor(Paler(Light->LightColor, Paled));
    }
    if (Lanes.Num() != Had) UE_LOG(LogTemp, Display, TEXT("PALM_LAMPCONTACT lanes=%d of=%d pale=%.2f"), Lanes.Num(), Count, Paled);
}

// Some 800 lamps are looked at a few in a frame, a round takes a fifth of a second; all of them at once with a cut.
void UPalmLampContact::Choose(UWorld& World, int32 Want, bool bAtOnce)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const int32 Count = Want > 0 && PC && PC->PlayerCameraManager ? FPalmBeachLook::LampCount(&World) : 0;
    if (bAtOnce) NextLamp = 0;
    if (NextLamp == 0 && Count > 0)
    {
        // Two places on the street: where the player stands, or a little before a camera that does not follow him, and ten metres on.
        Picks.Reset();
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const FVector Flat = PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D();
        Near = Eye + Flat * 900. - FVector(0., 0., 120.);
        if (const APawn* const Pawn = PC->GetPawn())
        {
            const FVector Him = Pawn->GetActorLocation(), Way = Him - Eye;
            if (Way.SizeSquared() < FMath::Square(1500.) && FVector::DotProduct(Way, Flat) > 0.) Near = Him;
            else if (FMath::Abs(Way.Z) < 3000.) Near.Z = Him.Z;
        }
        Further = Near + Flat * 1000.;
    }
    for (const int32 End = bAtOnce ? Count : FMath::Min(Count, NextLamp + ContactEach); NextLamp < End; ++NextLamp)
    {
        FPalmBeachLook::FLampSeen Seen;
        if (!FPalmBeachLook::LampAt(&World, NextLamp, Seen)) continue;
        const ULocalLightComponent* const Light = Seen.Light.Get();
        if (!Light || Light->Intensity <= 0.f || FVector::DistSquared(Light->GetComponentLocation(), Near) > FMath::Square(double(Light->AttenuationRadius) + 1000.)) continue;
        const bool bOurs = Held.ContainsByPredicate([Light](const FHeld& Lamp) { return Lamp.Light == Light; });
        // One with real shadows needs no other.
        if (!Light->bAffectsWorld || !Light->IsVisible() || (Light->CastShadows && !bOurs)) continue;
        // The one that has it keeps it until another is clearly the better: between two lamps they would change with every step.
        const float Gives = (PalmLampGives(*Light, Near) + .4f * PalmLampGives(*Light, Further)) * (bOurs ? 1.4f : 1.f);
        if (Gives <= 0.f) continue;
        int32 Place = Picks.Num();
        while (Place > 0 && Picks[Place - 1].Gives < Gives) --Place;
        if (Place >= Want) continue;
        Picks.Insert({Gives, Seen.Light}, Place);
        if (Picks.Num() > Want) Picks.SetNum(Want, EAllowShrinking::No);
    }
    if (NextLamp < Count) return;

    NextLamp = 0;
    if (Count == 0) Picks.Reset();
    for (FHeld& Lamp : Held) Lamp.Goal = 0.f;
    const float Deep = FMath::Clamp(CVarContactDeep.GetValueOnGameThread(), 0.f, 1.f);
    Best = Picks.IsEmpty() ? 0.f : Picks[0].Gives;
    for (const FPick& Pick : Picks)
    {
        if (Pick.Gives < .08f * Best) break;       // nobody would see what it takes away
        ULocalLightComponent* const Light = Pick.Light.Get();
        if (!Light) continue;
        FHeld* Lamp = Held.FindByPredicate([Light](const FHeld& One) { return One.Light == Light; });
        if (!Lamp)
        {
            Lamp = &Held.AddDefaulted_GetRef();
            Lamp->Light = Light;
            Lamp->bOwnShadows = Light->CastShadows;
            Lamp->bOwnDynamic = Light->CastDynamicShadows;
            Lamp->OwnResolution = Light->ShadowResolutionScale;
            Lamp->OwnLength = Light->ContactShadowLength;
            Lamp->bOwnInWorld = Light->ContactShadowLengthInWS;
            Lamp->OwnDeep = Light->ContactShadowCastingIntensity;
            ++Swaps;
        }
        Lamp->Goal = Deep;
    }
}

void UPalmLampContact::Tick(float DeltaTime)
{
    UWorld* const World = GetWorld();
    if (!World) return;
    Pale(*World);
    const int32 Asked = FMath::Clamp(CVarContact.GetValueOnGameThread(), 0, ContactMost);
    if (Asked == 0 && Held.IsEmpty() && !bOn) return;

    // Once under the black of the start as well: what the renderer does for the first time takes long.
    const float Dark = PalmCity::Dark(World), Late = PalmCity::Now(World).Late;
    const bool bBlack = UPalmMapStage::Cover(World) >= 1.f;
    const bool bWant = Asked > 0 && (bBlack || Dark > (bOn ? .15f : .25f));
    Slow = FMath::Clamp(Slow + (Late > .2f ? DeltaTime : -.25f * DeltaTime), 0.f, 4.f);

    FVector Eye = EyeWas;
    if (const APlayerController* const PC = World->GetFirstPlayerController(); PC && PC->PlayerCameraManager) Eye = PC->PlayerCameraManager->GetCameraLocation();
    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(600.);
    EyeWas = Eye;

    const float Length = FMath::Clamp(CVarContactLength.GetValueOnGameThread(), 5.f, 300.f);
    const bool bOther = Length != LengthWas;
    LengthWas = Length;
    if (bWant || bOn) Choose(*World, bWant ? FMath::Max(1, Asked - (Slow > 2.f ? 1 : 0)) : 0, bCut || bWant != bOn);

    // In and out in a few steps, each has the renderer take the lamp in anew. With a cut at once: the whole picture is another.
    StepWait -= DeltaTime;
    if (StepWait <= 0.f || bCut || bOther)
    {
        StepWait = .08f;
        for (int32 I = Held.Num() - 1; I >= 0; --I)
        {
            FHeld& Lamp = Held[I];
            if (!Lamp.Light.IsValid()) { Held.RemoveAtSwap(I); continue; }
            const float Was = Lamp.Deep;
            Lamp.Deep = bCut ? Lamp.Goal : FMath::FInterpConstantTo(Was, Lamp.Goal, 1.f, .2f);
            if (Lamp.Goal <= 0.f && Lamp.Deep <= .01f)
            {
                GiveBack(Lamp);
                Held.RemoveAtSwap(I);
            }
            else if (Lamp.Deep != Was || bOther) Write(Lamp);
        }
    }

    if (bWant != bOn)
    {
        bOn = bWant;
        if (!bOn && bSaid) UE_LOG(LogTemp, Display, TEXT("PALM_LAMPCONTACT off why=%s swaps=%d"), Asked == 0 ? TEXT("switch") : TEXT("day"), Swaps);
        if (!bOn) bSaid = false;
    }
    if (bOn && !bSaid && !bBlack && !Held.IsEmpty())
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_LAMPCONTACT on %s"), *Status());
    }
}

FString UPalmLampContact::Status() const
{
    FString Which;
    for (const FHeld& Lamp : Held)
        if (const ULocalLightComponent* const Light = Lamp.Light.Get())
            Which += FString::Printf(TEXT(" %s:%.0fm:%.2f"), Light->IsA<USpotLightComponent>() ? TEXT("spot") : Light->IsA<URectLightComponent>() ? TEXT("rect") : TEXT("point"),
                FVector::Dist(Light->GetComponentLocation(), EyeWas) / 100., Lamp.Deep);
    return FString::Printf(TEXT("lamps=%d held=%d asked=%d length=%.0f deep=%.2f dark=%.2f best=%.1f swaps=%d which=%s"), FPalmBeachLook::LampCount(GetWorld()), Held.Num(),
        CVarContact.GetValueOnGameThread(), LengthWas, CVarContactDeep.GetValueOnGameThread(), PalmCity::Dark(GetWorld()), Best, Swaps, Which.IsEmpty() ? TEXT(" none") : *Which);
}

static FAutoConsoleCommandWithWorld GPalmLampContactStatus(TEXT("palm.LampContact.Status"), TEXT("Which lamps give a short shadow where things touch the ground."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (const UPalmLampContact* const Self = World ? World->GetSubsystem<UPalmLampContact>() : nullptr) UE_LOG(LogTemp, Display, TEXT("PALM_LAMPCONTACT status %s"), *Self->Status());
    }));
