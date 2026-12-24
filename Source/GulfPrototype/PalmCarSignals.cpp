#include "PalmCarSignals.h"
#include "PalmCityState.h"
#include "PalmPortSeams.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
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

constexpr int32 MostCars = 20, MostAmbers = 16, MostReds = 24;
constexpr double Nearby = 9000., HaloNearby = 7000.;       // cm from the camera
constexpr double Signals = 3000.;                           // cm before the corner the indicator goes on

const FName NameStop(TEXT("Light_stop")), NameBack(TEXT("Light_reverse"));

FAutoConsoleCommandWithWorldAndArgs CmdSignals(TEXT("palm.CarSignals.Status"), TEXT("One line in the log: how many cars show brake lamps and indicators now."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (const UPalmCarSignals* S = World ? World->GetSubsystem<UPalmCarSignals>() : nullptr) S->Tell(); }));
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
    Box = nullptr;
    Super::Deinitialize();
}

bool UPalmCarSignals::OpenBox()
{
    if (IsValid(Box)) return true;
    Ambers.Reset();
    Reds.Reset();
    AmbersOut = RedsOut = 0;
    AmberShown = RedShown = -1.f;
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
    Amber->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .30f, .015f));
    Red = UMaterialInstanceDynamic::Create(Glow, this);
    Red->SetVectorParameterValue(TEXT("Tint"), FLinearColor(1.f, .02f, .01f));
    for (int32 I = 0; I < MostAmbers + MostReds; ++I)
    {
        UStaticMeshComponent* const Card = NewObject<UStaticMeshComponent>(Box);
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetupAttachment(Root);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, I < MostAmbers ? Amber : Red);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCastShadow(false);
        Card->SetCanEverAffectNavigation(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->SetVisibility(false);
        Card->RegisterComponent();
        (I < MostAmbers ? Ambers : Reds).Add(Card);
    }
    return true;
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
    for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* const Worn = Body->GetMaterial(Slot);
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
    const FString Key = V.GetBodyKey();
    if (!Said.Contains(Key))
    {
        Said.Add(Key);
        UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS_CAR start lamps=%d body=%s front=%.0f rear=%.0f side=%.0f tail_up=%.0f"), Entry.Lamps.Num(), *Key, Entry.Front, Entry.Rear, Entry.Side, Entry.TailUp);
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
        else Meet(Entry, *Each.Car);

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
    for (FCar& Gone : Was) Light(Gone, 0.f, 0.f);
}

void UPalmCarSignals::Put(TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Used, const APalmVehicle& V, const FVector& Place, bool bAhead, const FVector& Eye, float Size)
{
    if (Used >= Cards.Num() || !V.ModelRoot) return;
    const FVector At = V.ModelRoot->GetComponentTransform().TransformPosition(Place), To = Eye - At;
    const double Away = To.Size();
    if (Away < 30. || FVector::DotProduct(To, V.GetActorForwardVector()) * (bAhead ? 1. : -1.) < Away * .05) return;       // one looks at its other end
    UStaticMeshComponent* const Card = Cards[Used++];
    const double Scale = Size * FMath::Clamp(Away / 2200., 1., 2.8) / 100.;         // far off a lamp looks larger than it is
    Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(To).ToQuat(), At, FVector(Scale)));
}

void UPalmCarSignals::Off()
{
    for (FCar& Each : Near) Light(Each, 0.f, 0.f);
    Near.Reset();
    for (UStaticMeshComponent* const Card : Ambers) if (Card) Card->SetVisibility(false);
    for (UStaticMeshComponent* const Card : Reds) if (Card) Card->SetVisibility(false);
    AmbersOut = RedsOut = 0;
}

void UPalmCarSignals::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (CVarSignals.GetValueOnGameThread() == 0)
    {
        if (Near.Num() > 0 || AmbersOut > 0 || RedsOut > 0) Off();
        return;
    }
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const APalmVehicle* const His = Cast<APalmVehicle>(PC->GetPawn());
    const double Now = World->GetTimeSeconds();
    if (Now >= LookAt)
    {
        LookAt = Now + .2;
        if (!OpenBox()) return;
        Choose(Eye, His, Now);
    }

    const float Eve = FMath::Lerp(1.f, .66f, PalmCity::Dark(World));
    const float Stop = CVarSignalsStop.GetValueOnGameThread() * Eve;
    const auto Shine = [this](UMaterialInstanceDynamic* Glow, float& Shown, float Value)
    {
        if (!Glow || FMath::IsNearlyEqual(Shown, Value, .02f)) return;
        Shown = Value;
        Glow->SetScalarParameterValue(TEXT("Glow"), GlowOwn * Value);
    };
    const float Halo = CVarSignalsHalo.GetValueOnGameThread() * Eve;
    Shine(Amber, AmberShown, CVarSignalsBlink.GetValueOnGameThread() * Eve);
    Shine(Red, RedShown, Halo);

    int32 AmbersIn = 0, RedsIn = 0;
    for (FCar& Entry : Near)
    {
        const APalmVehicle* const V = Entry.Car.Get();
        if (!V || V->IsHidden()) continue;
        const bool bHasPower = V->GetPowerFactor() > .02f;
        const bool bTraffic = V->IsInTraffic(), bOwn = V->Driver != nullptr;
        // Somebody's foot: on the pedal while it rolls, and on it still while it stands.
        const bool bBacks = V->Speed < -15.f || (bOwn && V->Throttle < -.08f && V->Speed < 15.f);
        const bool bSlows = V->Speed > 15.f ? V->Throttle < (bOwn ? -.08f : -.12f) : V->Speed < -15.f ? V->Throttle > .12f : !bBacks && V->Throttle < .05f;
        if ((bTraffic || bOwn || (V->bPatrolUnit && V->bResponding)) && (bSlows || (bOwn && V->bBrake))) Entry.BrakeUntil = Now + .2;
        Entry.bBrakes = bHasPower && Now < Entry.BrakeUntil;
        Entry.bBacks = bHasPower && bBacks && (bTraffic || bOwn);
        Light(Entry, Entry.bBrakes ? Stop : 0.f, Entry.bBacks ? Stop * .7f : 0.f);

        if (Entry.bBrakes && Halo > 0.f && FVector::DistSquared(V->GetActorLocation(), Eye) < HaloNearby * HaloNearby)
            for (const float Side : {-1.f, 1.f}) Put(Reds, RedsIn, *V, FVector(Entry.Rear, Entry.Middle + Side * Entry.Side, Entry.TailUp), false, Eye, 34.f);
        if (Entry.Turn != 0 && bHasPower && FMath::Frac((Now - Entry.BlinkFrom) * 1.5) < .55)
            for (const int32 Side : {-1, 1})
            {
                if (Entry.Turn != 2 && Entry.Turn != Side) continue;
                const double Y = Entry.Middle + Side * (Entry.Side + 9.f);
                Put(Ambers, AmbersIn, *V, FVector(Entry.Front, Y, Entry.HeadUp - 6.), true, Eye, 26.f);
                Put(Ambers, AmbersIn, *V, FVector(Entry.Rear, Y, Entry.TailUp - 4.), false, Eye, 26.f);
            }
    }
    const auto Turn = [](TArray<TObjectPtr<UStaticMeshComponent>>& Cards, int32& Out, int32 In)
    {
        for (int32 I = FMath::Min(Out, In); I < FMath::Max(Out, In); ++I) if (Cards.IsValidIndex(I) && Cards[I]) Cards[I]->SetVisibility(I < In);
        Out = In;
    };
    Turn(Ambers, AmbersOut, AmbersIn);
    Turn(Reds, RedsOut, RedsIn);
}

void UPalmCarSignals::Tell() const
{
    int32 Brakes = 0, Backs = 0, Turns = 0, Hazards = 0;
    for (const FCar& Each : Near) { Brakes += Each.bBrakes; Backs += Each.bBacks; Turns += Each.Turn == 1 || Each.Turn == -1; Hazards += Each.Turn == 2; }
    UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS on=%d cars=%d brakes=%d backs=%d turns=%d hazards=%d ambers=%d reds=%d"), CVarSignals.GetValueOnGameThread(), Near.Num(), Brakes, Backs, Turns, Hazards, AmbersOut, RedsOut);
}
