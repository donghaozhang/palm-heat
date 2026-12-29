#include "PalmCarSignals.h"
#include "PalmCarCloseUp.h"
#include "PalmCityState.h"
#include "PalmLampPlaces.h"
#include "PalmPortSeams.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmViews.h"
#if __has_include("PalmDent.h")
#include "PalmDent.h"
#endif

#include "Camera/PlayerCameraManager.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarSignals(TEXT("palm.CarSignals"), 1,
    TEXT("1: the cars near the camera and his own show brake lamps, reversing lamps and indicators. 0: none, as before."));
TAutoConsoleVariable<float> CVarSignalsStop(TEXT("palm.CarSignals.Stop"), 3.f, TEXT("How bright the brake lamps are in the evening; at night two thirds of it."));
TAutoConsoleVariable<float> CVarSignalsHalo(TEXT("palm.CarSignals.Halo"), 5.f, TEXT("How bright the glow round the brake lamps is in the evening; at night two thirds of it. 0: the lamps alone."));
TAutoConsoleVariable<float> CVarSignalsBlink(TEXT("palm.CarSignals.Blink"), 8.f, TEXT("How bright the indicators are in the evening; at night two thirds of it."));

TAutoConsoleVariable<int32> CVarSignalsFine(TEXT("palm.CarSignals.Fine"), 1,
    TEXT("1: an indicator seen from afar is a lens that shines, as wide as the lamp is, with a faint haze about it, and it comes and goes as a bulb does. 0: a ball of light, as before."));
TAutoConsoleVariable<float> CVarSignalsRoad(TEXT("palm.CarSignals.Road"), 1.f,
    TEXT("How bright the light is that the lamps of the cars near the camera and of his own throw on the road after dark: white before them, red behind when they brake. 0: none, as before."));
TAutoConsoleVariable<int32> CVarSignalsOwn(TEXT("palm.CarSignals.Own"), 1,
    TEXT("1: his own car shows an indicator, too, when he goes slowly and holds the wheel over to a side. 0: never, as before."));
TAutoConsoleVariable<float> CVarSignalsCabs(TEXT("palm.CarSignals.CabSign"), 2.5f, TEXT("How bright the sign on the roof of a cab is after dark. 0: dark, as before."));

constexpr int32 MostCars = 20, MostAmbers = 16, MostReds = 24, MostPools = 10, MostBlushes = 6;
constexpr double PoolNearby = 8000.;                        // cm from the camera
constexpr float PoolGlow = .065f, BlushGlow = .05f;         // of the whole glow of the material, which is as bright as a lamp
constexpr float Deep = 8.f;                                 // much tint and little glow: the material's own heart is white
constexpr float OwnDeep = 4.f, OwnGlow = .3f, OwnSize = .75f;      // his own brake lamps from close by, against those of the others
constexpr float Rich = 3.f;                                 // the same for the cards that sit in a lens: red and yellow to the heart, no white ball
constexpr float LensAhead = 5.f, LensBehind = 5.5f;         // half of the lens of an indicator, cm
constexpr float LensPart = .125f, LensHaze = .22f;          // that as a part of half of its card, and how bright the haze is against it
constexpr float LensGlow = .56f;                            // of what the ball had, which was a white one for it
constexpr double Nearby = 9000., HaloNearby = 7000.;       // cm from the camera
constexpr double Signals = 3000.;                           // cm before the corner the indicator goes on

const FName NameStop(TEXT("Light_stop")), NameBack(TEXT("Light_reverse")), NameLights(TEXT("Lights"));

FAutoConsoleCommandWithWorldAndArgs CmdSignals(TEXT("palm.CarSignals.Status"), TEXT("One line in the log: how many cars show brake lamps and indicators now."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (const UPalmCarSignals* S = World ? World->GetSubsystem<UPalmCarSignals>() : nullptr) S->Tell(); }));
}

FPalmCarLook UPalmCarSignals::LookOf(const APalmVehicle& V)
{
    FPalmCarLook Look;
    Look.Pieces[0] = V.Body;
    Look.Pieces[1] = V.LeftDoor;
    Look.Pieces[2] = V.RightDoor;
    Look.Root = V.ModelRoot;
    Look.Rider = V.Driver ? V.Rider.Get() : nullptr;
    Look.Steer = V.Road.SteerAngle;
    Look.Speed = V.Speed;
    Look.Throttle = V.Throttle;
    Look.bDriven = (V.Driver || V.IsInTraffic() || V.IsResponding()) && V.GetPowerFactor() > .02f;
    Look.bBoards = V.IsBoarding();
    Look.bDented = V.bDamageMaterialsReady;
    return Look;
}

bool UPalmCarSignals::ShowsBrake(const APalmVehicle& Car) const
{
    if (!CVarSignals.GetValueOnGameThread()) return false;
    for (const FCar& Entry : Near)
        if (Entry.Car.Get() == &Car) return Entry.bBrakes;
    return false;
}

void UPalmCarSignals::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    OpenBox();
}

void UPalmCarSignals::Deinitialize()
{
    Near.Reset();
    Ambers.Reset();
    Reds.Reset();
    Owns.Reset();
    Pools.Reset();
    Blushes.Reset();
    Box = nullptr;
    Super::Deinitialize();
}

bool UPalmCarSignals::OpenBox()
{
    if (IsValid(Box)) return true;
    Ambers.Reset();
    Reds.Reset();
    Owns.Reset();
    Pools.Reset();
    Blushes.Reset();
    AmbersOut = RedsOut = OwnsOut = PoolsOut = BlushesOut = 0;
    AmberShown = RedShown = OwnShown = PoolShown = BlushShown = -1.f;
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Glow = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    if (!Plane || !Glow) return false;
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Box = GetWorld()->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    if (!Box) return false;
    USceneComponent* const Root = NewObject<USceneComponent>(Box, TEXT("Box"));
    Root->SetMobility(EComponentMobility::Movable);
    Box->SetRootComponent(Root);
    Root->RegisterComponent();
    Glow->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Glow"))), GlowOwn);
    Amber = UMaterialInstanceDynamic::Create(Glow, this);
    Red = UMaterialInstanceDynamic::Create(Glow, this);
    Dye(FPalmLampPlaces::On());
    OwnRed = UMaterialInstanceDynamic::Create(Glow, this);
    OwnRed->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .02f, .01f) * OwnDeep);
    Pool = UMaterialInstanceDynamic::Create(Glow, this);
    Pool->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .84f, .58f) * Deep);
    Blush = UMaterialInstanceDynamic::Create(Glow, this);
    Blush->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .035f, .02f) * Deep);
    UMaterialInterface* const Lens = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmLampGlow.M_PalmLampGlow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    Fine = Lens ? UMaterialInstanceDynamic::Create(Lens, this) : nullptr;
    if (Fine)
    {
        Fine->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .24f, .015f));
        Fine->SetVectorParameterValue(TEXT("Heart"), FLinearColor(1.f, .17f, .012f));
    }
    FineShown = -1.f;
    bFine = Fine && CVarSignalsFine.GetValueOnGameThread() != 0;
    const auto Made = [this, Root, Plane](UMaterialInterface* Worn, TArray<TObjectPtr<UStaticMeshComponent>>& Into)
    {
        UStaticMeshComponent* const Card = NewObject<UStaticMeshComponent>(Box);
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetupAttachment(Root);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, Worn);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCastShadow(false);
        Card->SetCanEverAffectNavigation(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->SetVisibility(false);
        Card->RegisterComponent();
        Into.Add(Card);
    };
    for (int32 I = 0; I < MostAmbers; ++I) Made(bFine ? Fine : Amber, Ambers);
    for (int32 I = 0; I < MostReds; ++I) Made(Red, Reds);
    for (int32 I = 0; I < 2; ++I) Made(OwnRed, Owns);
    for (int32 I = 0; I < MostPools; ++I) Made(Pool, Pools);
    for (int32 I = 0; I < MostBlushes; ++I) Made(Blush, Blushes);
    return true;
}

void UPalmCarSignals::Dye(bool bInLenses)
{
    bLenses = bInLenses;
    AmberShown = RedShown = -1.f;
    if (Amber) Amber->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .30f, .015f) * (bLenses ? Rich : 1.f));
    if (Red) Red->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .02f, .01f) * (bLenses ? Rich : 1.f));
}

// Where its lamps are, and the materials that make them shine. The same places as the glow of the lamps in the evening has.
void UPalmCarSignals::Meet(FCar& Entry, APalmVehicle& V)
{
    Entry.Car = &V;
    UStaticMeshComponent* const Body = V.Body;
    if (!Body || !Body->GetStaticMesh()) return;
    const FBox Bounds = Body->GetStaticMesh()->GetBounds().GetBox().TransformBy(Body->GetRelativeTransform());
    if (Bounds.IsValid && Bounds.GetSize().X > 150. && Bounds.GetSize().Y > 80.)
    {
        Entry.Front = float(Bounds.Max.X) + 3.f;
        Entry.Rear = float(Bounds.Min.X) - 3.f;
        Entry.Middle = float(Bounds.Min.Y + Bounds.Max.Y) * .5f;
        Entry.Side = float(Bounds.GetSize().Y) * .5f * .66f;
        Entry.HeadUp = FMath::Clamp(float(Bounds.Max.Z) * .50f, 42.f, 90.f);
        Entry.TailUp = FMath::Clamp(float(Bounds.Max.Z) * .60f, 42.f, 95.f);
    }
    const FPalmLampPlaces* const Lens = bLenses ? FPalmLampPlaces::Of(V.GetBodyKey()) : nullptr;
    Entry.bLens = Lens != nullptr;
    Entry.Tail = Lens ? Lens->Tail : FVector(Entry.Rear, Entry.Side, Entry.TailUp);
    Entry.TurnAhead = Lens ? Lens->TurnAhead : FVector(Entry.Front, Entry.Side + 9.f, Entry.HeadUp - 6.);
    Entry.TurnBehind = Lens ? Lens->TurnBehind : FVector(Entry.Rear, Entry.Side + 15.f, Entry.TailUp - 3.);
    const UPalmCarCloseUp* const Close = GetWorld()->GetSubsystem<UPalmCarCloseUp>();
    for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* const Worn = Close ? Close->Under(Body, Slot, Body->GetMaterial(Slot)) : Body->GetMaterial(Slot);
        float Unused = 0.f;
        if (!Worn || !Worn->GetScalarParameterValue(FHashedMaterialParameterInfo(NameStop), Unused)) continue;
        // Whoever comes first makes it: the lamps of the evening and the dents write into the same one.
        UMaterialInstanceDynamic* Own = Cast<UMaterialInstanceDynamic>(Worn);
        if (!Own)
        {
            Own = UMaterialInstanceDynamic::Create(Worn, Body);
            if (!Own) continue;
            Body->SetMaterial(Slot, Own);
        }
        Entry.Lamps.AddUnique(Own);
    }
    if (V.ModelId == TEXT("PalmCab"))
        for (UStaticMeshComponent* const Extra : V.Extras)
        {
            if (!Extra || Extra->GetFName() != FName(TEXT("TaxiSign"))) continue;
            UMaterialInstanceDynamic* Own = Cast<UMaterialInstanceDynamic>(Extra->GetMaterial(0));
            if (!Own) Own = Extra->CreateDynamicMaterialInstance(0);
            Entry.Sign = Own;
            float Has = 0.f;
            if (Own && Own->GetScalarParameterValue(FHashedMaterialParameterInfo(NameLights), Has))
            {
                Entry.SignShown = Entry.SignOwn = Has;
                if (Own->Parent) Own->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(NameLights), Entry.SignOwn);        // it may be lit from the last time
            }
            else Entry.Sign = nullptr;
        }
    const FString Key = V.GetBodyKey();
    if (!Said.Contains(Key))
    {
        Said.Add(Key);
        UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS_CAR start lamps=%d body=%s front=%.0f rear=%.0f side=%.0f tail_up=%.0f lens=%d"), Entry.Lamps.Num(), *Key, Entry.Front, Entry.Rear, Entry.Side, Entry.TailUp, Entry.bLens ? 1 : 0);
    }
}

void UPalmCarSignals::Light(FCar& Entry, float Stop, float Back)
{
    const bool bStop = !FMath::IsNearlyEqual(Stop, Entry.Stop, .02f), bBack = !FMath::IsNearlyEqual(Back, Entry.Back, .02f);
    if (!bStop && !bBack) return;
    Entry.Stop = Stop;
    Entry.Back = Back;
    for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Lamp : Entry.Lamps)
        if (UMaterialInstanceDynamic* const Own = Lamp.Get())
        {
            if (bStop) Own->SetScalarParameterValue(NameStop, Stop);
            if (bBack) Own->SetScalarParameterValue(NameBack, Back);
        }
}

// Five times a second: which cars, and which way each of them is going to turn.
void UPalmCarSignals::Choose(const FVector& Eye, const APalmVehicle* His, double Now)
{
    struct FFound { APalmVehicle* Car; double Far; };
    TArray<FFound, TInlineAllocator<96>> Found;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* const V = Each.Get();
        if (!V || V->Kind != EPalmVehicleKind::Car || V->IsHidden()) continue;
        const double Far = V == His ? -1. : FVector::DistSquared(V->GetActorLocation(), Eye);
        if (Far >= Nearby * Nearby) continue;
        double Unused = 0.;
        if (V != His && V->Route.IsEmpty() && !V->Driver && !V->bResponding && FPalmTrafficPort::Turns(*V, Unused) == 0) continue;     // parked: it shows nothing
        Found.Add({V, Far});
    }
    Found.Sort([](const FFound& A, const FFound& B) { return A.Far < B.Far; });
    if (Found.Num() > MostCars) Found.SetNum(MostCars, EAllowShrinking::No);

    const bool bCut = FVector::DistSquared(Eye, EyeWas) > FMath::Square(1500.);      // another camera: the light lies there already
    EyeWas = Eye;
    const bool bRoad = CVarSignalsRoad.GetValueOnGameThread() > 0.f && PalmCity::Dark(GetWorld()) > .15f;
    TArray<FCar> Was = MoveTemp(Near);
    Near.Reset(MostCars);
    for (const FFound& Each : Found)
    {
        FCar& Entry = Near.AddDefaulted_GetRef();
        const int32 Old = Was.IndexOfByPredicate([&Each](const FCar& C) { return C.Car.Get() == Each.Car; });
        if (Old != INDEX_NONE)
        {
            Entry = MoveTemp(Was[Old]);
            Was.RemoveAtSwap(Old, EAllowShrinking::No);
        }
        else
        {
            Meet(Entry, *Each.Car);
            Entry.Beam = bCut ? 1.f : 0.f;
        }

        if (bRoad)
        {
            Entry.bOwnBeam = false;
            Each.Car->ForEachComponent<USpotLightComponent>(false, [&Entry, &Each](const USpotLightComponent* Its)
            {
                Entry.bOwnBeam |= Its->IsVisible() && Its->Intensity > 0.f && FVector::DotProduct(Its->GetForwardVector(), Each.Car->GetActorForwardVector()) > .8;
            });
            if (Old == INDEX_NONE && Entry.bOwnBeam) Entry.Beam = 0.f;
        }

        // The road before it is not always as high as the road under it.
        Entry.RiseTo = 0.f;
        if (bRoad && Each.Far < PoolNearby * PoolNearby && !Entry.bOwnBeam && Near.Num() <= MostPools + 4)
        {
            const APalmVehicle& V = *Each.Car;
            const double Floor = V.GetActorLocation().Z - V.GroundOffset;
            FVector Ahead = V.GetActorLocation() + V.GetActorForwardVector().GetSafeNormal2D() * double(Entry.Front + 600.f);
            Ahead.Z = Floor;
            FHitResult Hit;
            if (GetWorld()->LineTraceSingleByObjectType(Hit, Ahead + FVector(0., 0., 140.), Ahead - FVector(0., 0., 160.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmCarSignalsRoad), false, &V))
                && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .9) Entry.RiseTo = float(Hit.ImpactPoint.Z - Floor);
            if (Old == INDEX_NONE) Entry.Rise = Entry.RiseTo;
        }

        double Away = 0.;
        const int32 Turn = Each.Car->GetPowerFactor() > .02f ? FPalmTrafficPort::Turns(*Each.Car, Away) : 0;
        if (Turn != 0 && Away < Signals)
        {
            if (Entry.Turn != Turn) Entry.BlinkFrom = Now;
            Entry.Turn = int8(Turn);
            Entry.TurnUntil = Now + .5;
        }
        else if (Now > Entry.TurnUntil) Entry.Turn = 0;
    }
    for (FCar& Gone : Was)
    {
        Light(Gone, 0.f, 0.f);
        // Far off its sign burns on; where somebody has left it for good nobody would put it out.
        const APalmVehicle* const V = Gone.Car.Get();
        if (UMaterialInstanceDynamic* const Sign = Gone.Sign.Get(); Sign && V && !V->IsInTraffic() && !V->Driver) Sign->SetScalarParameterValue(NameLights, Gone.SignOwn);
    }
}

namespace
{
// Which lamps a crash has broken: 1 front left, 2 front right, 4 rear left, 8 rear right. They have no glow, and what the one beside it throws on the road is narrower and lies on its side.
uint8 LampsOut(const APalmVehicle& V)
{
#if __has_include("PalmDent.h")
    return UPalmDents::Dark(V);
#else
    return 0;
#endif
}
double ToGood(int32 Pair) { return Pair == 1 ? 60. : Pair == 2 ? -60. : 0.; }
}

void UPalmCarSignals::Put(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, const FVector& Place, bool bAhead, const FVector& Eye, float Size)
{
    if (Used >= Cards.Num() || !V.ModelRoot) return;
    FVector At = V.ModelRoot->GetComponentTransform().TransformPosition(Place);
    const FVector Out = V.GetActorForwardVector() * (bAhead ? 1. : -1.), To = PalmViews::EyeOn(*GetWorld(), At, Out, Eye) - At;
    const double Away = To.Size();
    if (Away < 30. || (To | Out) < Away * .05) return;       // one looks at its other end
    UStaticMeshComponent* const Card = Cards[Used++];
    const double Scale = Size * FMath::Clamp(Away / 2200., 1., 2.8) / 100.;         // far off a lamp looks larger than it is
    if (bLenses) At += To * (FMath::Min(9., Away * .1) / Away);                     // out of the glass towards the eye: seen from anywhere it stays over its lens
    Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(To).ToQuat(), At, FVector(Scale)));
}

// Flat on the road, from From (in the space of the model) on for Long; at its middle it is Rise higher than the ground under the car.
void UPalmCarSignals::Lay(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, double From, double Middle, double Rise, double Long, double Wide)
{
    if (Used >= Cards.Num() || !V.ModelRoot) return;
    const FVector Ahead = V.GetActorForwardVector().GetSafeNormal2D();
    FVector At = V.ModelRoot->GetComponentTransform().TransformPosition(FVector(From, Middle, 0.));
    At += Ahead * (Long * .5);
    At.Z = V.GetActorLocation().Z - V.GroundOffset + Rise + 5.;
    const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(Rise, FMath::Abs(From) + FMath::Abs(Long) * .5)) * (Long < 0. ? -1. : 1.);
    Cards[Used++]->SetWorldTransform(FTransform(FRotator(Pitch, Ahead.Rotation().Yaw, 0.), At, FVector(FMath::Abs(Long) / 100., Wide / 100., 1.)));
}

void UPalmCarSignals::Off()
{
    for (FCar& Each : Near)
    {
        Light(Each, 0.f, 0.f);
        if (UMaterialInstanceDynamic* const Sign = Each.Sign.Get()) Sign->SetScalarParameterValue(NameLights, Each.SignOwn);
    }
    Near.Reset();
    // The signs of the cabs far off still burn, and once this is off nobody would put them out.
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const V = Each.Get();
        if (!V || V->ModelId != TEXT("PalmCab")) continue;
        for (UStaticMeshComponent* const Extra : V->Extras)
        {
            if (!Extra || Extra->GetFName() != FName(TEXT("TaxiSign"))) continue;
            UMaterialInstanceDynamic* const Sign = Cast<UMaterialInstanceDynamic>(Extra->GetMaterial(0));
            float Own = 0.f;
            if (Sign && Sign->Parent && Sign->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(NameLights), Own)) Sign->SetScalarParameterValue(NameLights, Own);
        }
    }
    for (UStaticMeshComponent* const Card : Ambers) if (Card) Card->SetVisibility(false);
    for (UStaticMeshComponent* const Card : Reds) if (Card) Card->SetVisibility(false);
    for (UStaticMeshComponent* const Card : Owns) if (Card) Card->SetVisibility(false);
    for (UStaticMeshComponent* const Card : Pools) if (Card) Card->SetVisibility(false);
    for (UStaticMeshComponent* const Card : Blushes) if (Card) Card->SetVisibility(false);
    AmbersOut = RedsOut = OwnsOut = PoolsOut = BlushesOut = 0;
}

void UPalmCarSignals::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (CVarSignals.GetValueOnGameThread() == 0)
    {
        if (LookAt >= 0.) Off();
        LookAt = -1.;           // off already; switched on again it looks at once
        return;
    }
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const APalmVehicle* const His = Cast<APalmVehicle>(PC->GetPawn());
    const double Now = World->GetTimeSeconds();
    if (bLenses != FPalmLampPlaces::On())
    {
        Off();
        Dye(!bLenses);
        LookAt = 0.;
    }
    if (Now >= LookAt)
    {
        LookAt = Now + .2;
        if (!OpenBox()) return;
        Choose(Eye, His, Now);
    }

    if (const bool bWant = Fine && CVarSignalsFine.GetValueOnGameThread() != 0; bWant != bFine)
    {
        bFine = bWant;
        for (UStaticMeshComponent* const Card : Ambers) if (Card) Card->SetMaterial(0, bFine ? Fine : Amber);
    }

    const FPalmCityState& City = PalmCity::Now(World);
    // Under the sun a lamp is no more than red glass that is lit; in the evening it shines.
    const float Sun = City.bWeather ? FMath::SmoothStep(7.f, 8.5f, City.Hour) * (1.f - FMath::SmoothStep(15.5f, 17.f, City.Hour)) : 0.f;
    const float Dark = PalmCity::Dark(World), Eve = FMath::Lerp(1.f, .66f, Dark) * FMath::Lerp(1.f, .6f, Sun);
    bSpare = City.Late > (bSpare ? .1f : .2f);
    const float Road = FMath::Max(0.f, CVarSignalsRoad.GetValueOnGameThread()) * FMath::SmoothStep(.15f, .7f, Dark);
    const float CabSign = FMath::Max(0.f, CVarSignalsCabs.GetValueOnGameThread()) * FMath::SmoothStep(.1f, .5f, Dark);
    const float Stop = CVarSignalsStop.GetValueOnGameThread() * Eve;
    const auto Shine = [this](UMaterialInstanceDynamic* Glow, float& Shown, float Value)
    {
        if (!Glow || FMath::Abs(Shown - Value) <= .02f * FMath::Min(1.f, FMath::Abs(Shown))) return;
        Shown = Value;
        Glow->SetScalarParameterValue(TEXT("Glow"), GlowOwn * Value);
    };
    const float Halo = CVarSignalsHalo.GetValueOnGameThread() * Eve * FMath::Lerp(1.f, .6f, Sun);
    Shine(Amber, AmberShown, CVarSignalsBlink.GetValueOnGameThread() * Eve / (bLenses ? Rich : 1.f));
    if (const float Value = CVarSignalsBlink.GetValueOnGameThread() * LensGlow * FMath::Lerp(1.f, .66f, Dark) * FMath::Lerp(1.f, 1.6f, Sun); bFine && FMath::Abs(FineShown - Value) > .02f * FMath::Min(1.f, FMath::Abs(FineShown)))
    {
        FineShown = Value;
        Fine->SetScalarParameterValue(TEXT("Glow"), Value);
    }
    Shine(Red, RedShown, Halo / (bLenses ? Rich : 1.f));
    const float Far = His ? FMath::SmoothStep(600.f, 2000.f, float(FVector::Dist(His->GetActorLocation(), Eye))) : 1.f;
    Shine(OwnRed, OwnShown, Halo * FMath::Lerp(OwnGlow, 1.f, Far) / OwnDeep);
    Shine(Pool, PoolShown, Road * PoolGlow / Deep);
    Shine(Blush, BlushShown, Road * BlushGlow / Deep);

    int32 AmbersIn = 0, RedsIn = 0, OwnsIn = 0, PoolsIn = 0, BlushesIn = 0;
    UPalmCarCloseUp* const Close = World->GetSubsystem<UPalmCarCloseUp>();
    for (FCar& Entry : Near)
    {
        const APalmVehicle* const V = Entry.Car.Get();
        if (!V || V->IsHidden()) continue;
        const bool bHasPower = V->GetPowerFactor() > .02f;
        const uint8 Dead = LampsOut(*V);
        const int32 DeadAhead = Dead & 3, DeadBehind = (Dead >> 2) & 3;
        const bool bTraffic = V->IsInTraffic(), bOwn = V->Driver != nullptr;
        // Somebody's foot: on the pedal while it rolls, and on it still while it stands.
        const bool bBacks = V->Speed < -15.f || (bOwn && V->Throttle < -.08f && V->Speed < 15.f);
        const bool bSlows = bTraffic && !bOwn ? FPalmTrafficPort::Brakes(*V) : V->Speed > 15.f ? V->Throttle < (bOwn ? -.08f : -.25f) : V->Speed < -15.f ? V->Throttle > .12f : !bBacks && V->Throttle < .05f;
        if ((bTraffic || bOwn || (V->bPatrolUnit && V->bResponding)) && (bSlows || (bOwn && V->bBrake))) Entry.BrakeUntil = Now + .2;
        Entry.bBrakes = bHasPower && Now < Entry.BrakeUntil;
        Entry.bBacks = bHasPower && bBacks && (bTraffic || bOwn);
        Light(Entry, Entry.bBrakes ? Stop : 0.f, Entry.bBacks ? Stop * .7f : 0.f);

        const bool bLit = bHasPower && (bTraffic || bOwn || (V->bPatrolUnit && V->bResponding));
        const float Sign = bLit ? FMath::Max(CabSign, Entry.SignOwn) : Entry.SignOwn;
        if (UMaterialInstanceDynamic* const Its = Entry.Sign.Get(); Its && !FMath::IsNearlyEqual(Entry.SignShown, Sign, .03f))
        {
            Entry.SignShown = Sign;
            Its->SetScalarParameterValue(NameLights, Sign);
        }
        Entry.Rise = FMath::FInterpTo(Entry.Rise, Entry.RiseTo, DeltaSeconds, 6.f);
        const double Off2 = FVector::DistSquared(V->GetActorLocation(), Eye);
        const bool bThrows = Road > .02f && Off2 < PoolNearby * PoolNearby && FMath::Abs(Entry.Rise) < 130.f && V->GetActorUpVector().Z > .9;
        static const FName FoldedPods(TEXT("PalmPodsFolded"));
        const bool bEmit = bLit && bThrows && !Entry.bOwnBeam && !V->ActorHasTag(FoldedPods);
        Entry.Beam = FMath::FInterpConstantTo(Entry.Beam, bEmit ? 1.f : 0.f, DeltaSeconds, 2.5f);
        if (bThrows && Entry.Beam > .02f && DeadAhead != 3 && PoolsIn < (bSpare ? MostPools / 2 : MostPools))
            Lay(Pools, PoolsIn, *V, Entry.Front - 90., Entry.Middle + ToGood(DeadAhead), Entry.Rise, 1200. * Entry.Beam, (DeadAhead ? 300. : 500.) * FMath::Sqrt(Entry.Beam));
        if (bThrows && bLit && Entry.bBrakes && DeadBehind != 3 && Off2 < 5000. * 5000.)
            Lay(Blushes, BlushesIn, *V, Entry.Rear + 70., Entry.Middle + ToGood(DeadBehind), 0., -460., DeadBehind ? 200. : 330.);

        if (bOwn && CVarSignalsOwn.GetValueOnGameThread() != 0)
        {
            // He has no lever for it: whoever goes slowly and holds the wheel over means to turn off.
            const float Steer = V->Road.SteerAngle, Pace = FMath::Abs(V->Speed) * .036f;
            const int8 Means = Pace < 2.f || Pace > 45.f || FMath::Abs(Steer) < .14f ? 0 : Steer > 0.f ? 1 : -1;
            if (Means != Entry.Means) { Entry.Means = Means; Entry.MeansAt = Now; }
            else if (Means != 0 && Now - Entry.MeansAt > .3)
            {
                if (Entry.Turn != Means) Entry.BlinkFrom = Now;
                Entry.Turn = Means;
                Entry.TurnUntil = Now + 1.3;
            }
        }
        const bool bBlinks = Entry.Turn != 0 && bHasPower && FMath::Frac((Now - Entry.BlinkFrom) * 1.5) < .55;
        // The lamps from close by shine from within, and a glow before them would hide their cells: it comes with the distance.
        const bool bWithin = Close && Close->Signal(*V, Entry.bBrakes ? 1.f : 0.f, Entry.bBacks ? 1.f : 0.f, bBlinks && Entry.Turn != 1 ? 1.f : 0.f, bBlinks && Entry.Turn != -1 ? 1.f : 0.f);
        const float Outside = bWithin ? Close->Outside(*V, Eye) : 1.f;
        // Close by one sees the lamps of the others shine themselves; a glow there would be a white ball on their paint. It grows with the distance.
        static const FName Integrated(TEXT("PalmIntegratedOptics"));
        static const FName Electric(TEXT("PalmEV"));
        const float BrakeHalo = (V->ActorHasTag(Integrated) || V->ActorHasTag(Electric)) ? FMath::SmoothStep(820.f, 1980.f, float(FMath::Sqrt(Off2))) : 1.f;
        const float Grown = BrakeHalo * Outside * (V == His ? FMath::Lerp(OwnSize, 1.f, Far) : FMath::SmoothStep(700.f, 2200.f, float(FMath::Sqrt(Off2))));
        if (Entry.bBrakes && Halo > 0.f && Grown > .05f && Off2 < HaloNearby * HaloNearby)
            for (const float Side : {-1.f, 1.f})
                if (!(DeadBehind & (Side > 0.f ? 2 : 1)) && (!bBlinks || (Entry.Turn != 2 && Entry.Turn != int32(Side))))         // beside the red glow nobody would see the yellow one
                    Put(V == His ? Owns : Reds, V == His ? OwnsIn : RedsIn, *V, FVector(Entry.Tail.X, Entry.Middle + Side * Entry.Tail.Y, Entry.Tail.Z), false, Eye, (Entry.bLens ? 28.f : 34.f) * Grown);
        if (bFine)
        {
            // A bulb is not there at once, and it cools a little more slowly.
            if (bBlinks) Entry.Shone = Entry.Turn;
            Entry.Flash = FMath::FInterpConstantTo(Entry.Flash, bBlinks ? 1.f : 0.f, DeltaSeconds, bBlinks ? 16.f : 7.f);
            const float On = Entry.Flash * Outside, Away = float(FMath::Sqrt(Off2));
            if (On < .03f) continue;
            const float Card = 2.f / LensPart * FMath::Clamp(Away / 3500.f, 1.f, 2.2f) / FMath::Clamp(Away / 2200.f, 1.f, 2.8f);         // from there on it stays as large in the picture
            for (const int32 Side : {-1, 1})
            {
                if (Entry.Shone != 2 && Entry.Shone != Side) continue;
                const int32 First = AmbersIn;
                if (!(DeadAhead & (Side > 0 ? 2 : 1))) Put(Ambers, AmbersIn, *V, FVector(Entry.TurnAhead.X, Entry.Middle + Side * Entry.TurnAhead.Y, Entry.TurnAhead.Z), true, Eye, LensAhead * Card);
                if (!(DeadBehind & (Side > 0 ? 2 : 1))) Put(Ambers, AmbersIn, *V, FVector(Entry.TurnBehind.X, Entry.Middle + Side * Entry.TurnBehind.Y, Entry.TurnBehind.Z), false, Eye, LensBehind * Card);
                for (int32 I = First; I < AmbersIn; ++I) Ambers[I]->SetCustomPrimitiveDataVector4(0, FVector4(On, LensPart, LensHaze, 0.));
            }
            continue;
        }
        // In its lens it is as large as the lens close by, and a flash that carries from far off.
        const float Flash = Outside * (Entry.bLens ? FMath::Lerp(.7f, 1.f, FMath::SmoothStep(500.f, 2000.f, float(FMath::Sqrt(Off2)))) : 1.f);
        if (bBlinks && Flash > .05f)
            for (const int32 Side : {-1, 1})
            {
                if (Entry.Turn != 2 && Entry.Turn != Side) continue;
                if (!(DeadAhead & (Side > 0 ? 2 : 1))) Put(Ambers, AmbersIn, *V, FVector(Entry.TurnAhead.X, Entry.Middle + Side * Entry.TurnAhead.Y, Entry.TurnAhead.Z), true, Eye, 26.f * Flash);
                if (!(DeadBehind & (Side > 0 ? 2 : 1))) Put(Ambers, AmbersIn, *V, FVector(Entry.TurnBehind.X, Entry.Middle + Side * Entry.TurnBehind.Y, Entry.TurnBehind.Z), false, Eye, 32.f * Flash);
            }
    }
    const auto Turn = [](TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Out, int32 In)
    {
        for (int32 I = FMath::Min(Out, In); I < FMath::Max(Out, In); ++I) if (Cards.IsValidIndex(I) && Cards[I]) Cards[I]->SetVisibility(I < In);
        Out = In;
    };
    Turn(Ambers, AmbersOut, AmbersIn);
    Turn(Reds, RedsOut, RedsIn);
    Turn(Owns, OwnsOut, OwnsIn);
    Turn(Pools, PoolsOut, PoolsIn);
    Turn(Blushes, BlushesOut, BlushesIn);
}

void UPalmCarSignals::Tell() const
{
    int32 Brakes = 0, Backs = 0, Turns = 0, Hazards = 0;
    for (const FCar& Each : Near) { Brakes += Each.bBrakes; Backs += Each.bBacks; Turns += Each.Turn == 1 || Each.Turn == -1; Hazards += Each.Turn == 2; }
    UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS on=%d cars=%d brakes=%d backs=%d turns=%d hazards=%d ambers=%d fine=%d reds=%d pools=%d blushes=%d"), CVarSignals.GetValueOnGameThread(), Near.Num(), Brakes, Backs, Turns, Hazards, AmbersOut, bFine ? 1 : 0, RedsOut + OwnsOut, PoolsOut, BlushesOut);
}
