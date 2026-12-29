#include "PalmMapBeachCarLamps.h"
#include "PalmCityState.h"
#include "PalmMapBeachLook.h"
#include "PalmCarCloseUp.h"
#include "PalmLampPlaces.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PalmViews.h"
#if __has_include("PalmDent.h")
#include "PalmDent.h"
#endif

#include "Camera/PlayerCameraManager.h"

#include "Components/PrimitiveComponent.h"
#include "Engine/Level.h"
#include "GameFramework/Character.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "UObject/UObjectIterator.h"

#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Streaming/LevelStreamingDelegates.h"

namespace
{

TMap<FString, FString> GLampValues;
bool GLampRead = false;
int32 GLampSerial = 0;
int32 GLampBase = 0;

void LoadLampValues()
{
    FString Ini;
    FConfigCacheIni::LoadGlobalIniFile(Ini, TEXT("PalmCarLamps"));
    GLampValues.Reset();
    TArray<FString> Lines;
    if (GConfig) GConfig->GetSection(TEXT("PalmCarLamps"), Lines, Ini);
    for (const FString& Line : Lines)
    {
        FString Key, Value;
        if (Line.Split(TEXT("="), &Key, &Value)) GLampValues.Add(Key.TrimStartAndEnd(), Value.TrimStartAndEnd());
    }

    GLampBase = GLampValues.Num();
    Lines.Reset();
    if (GConfig) GConfig->GetSection(TEXT("PalmCarLampsBeam"), Lines, Ini);
    for (const FString& Line : Lines)
    {
        FString Key, Value;
        if (Line.Split(TEXT("="), &Key, &Value)) GLampValues.Add(Key.TrimStartAndEnd(), Value.TrimStartAndEnd());
    }

    GLampRead = true;
    ++GLampSerial;
}

float LampNum(const TCHAR* Key, float Default)
{
    if (!GLampRead) LoadLampValues();
    const FString* Found = GLampValues.Find(Key);
    return Found && !Found->IsEmpty() ? FCString::Atof(**Found) : Default;
}

FLinearColor LampColour(const TCHAR* Key, const FLinearColor& Default)
{
    if (!GLampRead) LoadLampValues();
    const FString* Found = GLampValues.Find(Key);
    TArray<FString> Parts;
    if (Found && Found->ParseIntoArray(Parts, TEXT(","), true) == 3) return FLinearColor(FCString::Atof(*Parts[0]), FCString::Atof(*Parts[1]), FCString::Atof(*Parts[2]));
    return Default;
}

FAutoConsoleCommand CmdLampSet(TEXT("palm.CarLamps.Set"), TEXT("The cars' lamps in the night: palm.CarLamps.Set <Key> <value or r,g,b> changes one number of [PalmCarLamps] while playing."),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        if (!GLampRead) LoadLampValues();
        if (Args.Num() < 2) { UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS set: palm.CarLamps.Set <Key> <value or r,g,b>")); return; }
        GLampValues.Add(Args[0], Args[1]);
        ++GLampSerial;
        UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS set key=%s value=%s"), *Args[0], *Args[1]);
    }));
FAutoConsoleCommand CmdLampReload(TEXT("palm.CarLamps.Reload"), TEXT("The cars' lamps in the night: reads Config/DefaultPalmCarLamps.ini again."),
    FConsoleCommandDelegate::CreateLambda([]
    {
        LoadLampValues();
        UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS reload values=%d"), GLampBase  );
    }));

TAutoConsoleVariable<int32> CVarLampBeam(TEXT("palm.Map.CarLamps.Beam"), 0,
    TEXT("The cars' dipped beam on the Beach City map (one soft raised spot per driven car, no shadow, no inverse square): 0 = as build 49 (the lenses glow, no beam); 1 = the road only (lighting channel 1, which the map's static pieces get in the running game: no car and no man is lit); 2 = everything, softly (the default channel); 3 = the road and people (channels 1 and 2; characters get channel 2; no car is lit). The default is the key Beam of [PalmCarLampsBeam] in Config/DefaultPalmCarLamps.ini."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarLampFolk(TEXT("palm.Map.CarLamps.Folk"), 1, TEXT("1 = while it is day the dipped beams that burn because of the rain shine on the road only, as bright as before; from dusk on people and his car have them, too. 0 = they always have them, as before. Followed while playing."));

int32 LampBeamMode() { return FMath::Clamp(CVarLampBeam.GetValueOnGameThread(), 0, 3); }

// A piece that is drawn already and gets one more lighting channel is built anew by the engine. At the start those were all fifty-seven thousand of the map: most of a second, and
// just when the picture was to come up. Before its level is shown the same costs nothing.
TAutoConsoleVariable<int32> CVarLampEarly(TEXT("palm.Map.CarLamps.Early"), 1,
    TEXT("1 = the map's pieces get the dipped beams' channel before they are drawn for the first time, when the weather is going to ask for it. 0 = all at once when the weather starts. Read when the map begins."));

FAutoConsoleCommandWithWorldAndArgs CmdLampStatus(TEXT("palm.CarLamps.Status"), TEXT("The cars' lamps in the night: one line of their state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS status %s"), *UPalmCarLamps::Status(World));
    }));
}

namespace
{
/** Which of its four lamps a crash has put out, and what the two in front still give together. */
uint8 BrokenOf(const APalmVehicle& Car)
{
#if __has_include("PalmDent.h")
    return UPalmDents::Dark(Car);
#else
    return 0;
#endif
}
float LeftOver(uint8 Broken) { return (Broken & 3) == 3 ? 0.f : (Broken & 3) ? .55f : 1.f; }
double ToWhole(uint8 Broken, double Side) { return (Broken & 3) == 1 ? Side : (Broken & 3) == 2 ? -Side : 0.; }
}

bool UPalmCarLamps::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmCarLamps::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCarLamps, STATGROUP_Tickables);
}

void UPalmCarLamps::PostInitialize()
{
    Super::PostInitialize();
    UWorld* const World = GetWorld();
    const auto Is = [](const TCHAR* Name) { const IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(Name); return Var && Var->GetInt() != 0; };
    int32 Wanted = 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmCarLamps="), Wanted);
    if (!World || Wanted == 0 || !PalmMap::Of(World).bCarLamps || CVarLampEarly.GetValueOnGameThread() == 0 || !Is(TEXT("palm.Weather")) || !Is(TEXT("palm.Weather.PrepareLamps"))) return;

    LoadLampValues();
    if (const FString* Names = GLampValues.Find(TEXT("WorldSkip"))) Names->ParseIntoArray(WorldSkip, TEXT(","), true);
    const auto Mark = [this](const ULevel& Level)
    {
        for (AActor* const Actor : Level.Actors)
        {
            if (!Actor) continue;
            TInlineComponentArray<UPrimitiveComponent*> Pieces(Actor);
            for (UPrimitiveComponent* const Piece : Pieces) WorldMarked += Piece && MarkOne(*Piece) ? 1 : 0;
        }
    };
    const double From = FPlatformTime::Seconds();
    if (World->PersistentLevel) Mark(*World->PersistentLevel);
    FLevelStreamingDelegates::OnLevelBeginMakingVisible.AddWeakLambda(this, [this, Mark](UWorld* In, const ULevelStreaming*, ULevel* Level) { if (Level && In == GetWorld()) Mark(*Level); });
    UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS early pieces=%d ms=%.1f (the first level's have the beams' channel before they are drawn; every later level's get it as it comes)"), WorldMarked, (FPlatformTime::Seconds() - From) * 1000.);
}

void UPalmCarLamps::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const FPalmMapRecord& Map = PalmMap::Of(&InWorld);
    int32 Wanted = 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmCarLamps="), Wanted);
    bOn = Map.bCarLamps && Wanted != 0;
    if (!bOn) return;
    LoadLampValues();
    Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    if (GlowMaterial) GlowMaterial->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Glow"))), GlowOwn);
    UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS start on=1 night_of=map_stage values=%d beams=%d beam_shadows=%d beam_candelas=%.0f lens_glow=%.1f head_card=%.1f tail_card=%.1f glow_material=%d glow_own=%.2f (a car burns its lamps in the map's night while it is driven and %.0f s after)"),
        GLampBase  , int32(LampNum(TEXT("Beams"), 6.f)), int32(LampNum(TEXT("BeamShadows"), 0.f)), LampNum(TEXT("BeamCandelas"), 40000.f), LampNum(TEXT("LensGlow"), 24.f),
        LampNum(TEXT("HeadCard"), 60.f), LampNum(TEXT("TailCard"), 25.f), GlowMaterial && Plane ? 1 : 0, GlowOwn, LampNum(TEXT("HoldSeconds"), 20.f));

    {
        int32 StartBeam = -1;
        FParse::Value(FCommandLine::Get(), TEXT("-PalmCarLampsBeam="), StartBeam);
        const int32 IniBeam = FMath::Clamp(int32(LampNum(TEXT("Beam"), 0.f)), 0, 3);
        if (StartBeam >= 0) CVarLampBeam.AsVariable()->Set(FMath::Clamp(StartBeam, 0, 3), ECVF_SetByCode);
        else if (IniBeam != 0) CVarLampBeam.AsVariable()->Set(IniBeam, ECVF_SetByCode);
        if (LampBeamMode() != 0) UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS beam at the start: mode=%d (start switch=%d ini=%d)"), LampBeamMode(), StartBeam, IniBeam);
    }

}

bool UPalmCarLamps::IsTickableWhenPaused() const
{
    return bOn && (bPauseWork || ModeNow() != ModeShown || (ModeShown != 0 && Serial != GLampSerial));
}

float UPalmCarLamps::Share() const
{
    return Told < 0.f ? (bReferenceDay ? 0.f : 1.f) : Told;
}

int32 UPalmCarLamps::ModeNow() const
{
    return Told > 0.f && LampBeamMode() == 0 ? 3 : LampBeamMode();
}

void UPalmCarLamps::SetDark(UWorld& World, float Dark)
{
    if (UPalmCarLamps* Self = World.GetSubsystem<UPalmCarLamps>()) Self->Told = Dark < 0.f ? -1.f : Dark < .02f ? 0.f : FMath::Min(Dark, 1.f);
}

bool UPalmCarLamps::OnFolk(const UWorld& World, const AActor& Whom)
{
    const UPalmCarLamps* const Self = World.GetSubsystem<UPalmCarLamps>();
    if (!Self || Self->ModeShown < 2) return false;
    const FVector At = Whom.GetActorLocation();
    for (const FCar& Car : Self->Cars)
    {
        const USpotLightComponent* const Dip = Car.Dip.Get();
        if (!Dip || !Dip->GetVisibleFlag() || !Dip->LightingChannels.bChannel2) continue;
        const FVector To = At - Dip->GetComponentLocation();
        const double Far = To.Size();
        if (Far > Dip->AttenuationRadius + 400.) continue;
        if (Far < 800. || FMath::Acos(FMath::Clamp(FVector::DotProduct(To / Far, Dip->GetForwardVector()), -1., 1.)) < FMath::DegreesToRadians(double(Dip->OuterConeAngle)) + FMath::Asin(400. / Far)) return true;       // a tank is eight metres long
    }
    return false;
}

void UPalmCarLamps::Prepare(UWorld& World)
{
    UPalmCarLamps* Self = World.GetSubsystem<UPalmCarLamps>();
    if (Self && Self->bOn && !Self->bWorldDone) Self->MarkWorld(World);
}

TArray<int32, TInlineAllocator<64>> UPalmCarLamps::Nearest(const FVector& From, double Reach, int32 MaxCars) const
{
    TArray<int32, TInlineAllocator<64>> Out;
    if (!bOn || Share() <= 0.f) return Out;
    TArray<TPair<double, int32>, TInlineAllocator<64>> Order;
    for (int32 I = 0; I < Cars.Num(); ++I)
        if (const FCar& Car = Cars[I]; Car.bLit && Car.Vehicle.IsValid())
            if (const double Away = FVector::DistSquared(From, Car.Vehicle->GetActorLocation()); Away < FMath::Square(Reach)) Order.Emplace(Away, I);
    Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    for (int32 K = 0; K < FMath::Min(Order.Num(), MaxCars); ++K) Out.Add(Order[K].Value);
    return Out;
}

void UPalmCarLamps::Lit(const UWorld& World, const FVector& From, double Reach, int32 MaxCars, TArray<FPalmLitCar>& Out)
{
    Out.Reset();
    const UPalmCarLamps* Self = World.GetSubsystem<UPalmCarLamps>();
    if (!Self) return;
    for (const int32 I : Self->Nearest(From, Reach, MaxCars))
    {
        const FCar& Car = Self->Cars[I];
        const UStaticMeshComponent* const Lamp = Car.Card[0].Get();
        const USceneComponent* const Model = Lamp ? Lamp->GetAttachParent() : nullptr;
        if (!Model) continue;
        FPalmLitCar& One = Out.AddDefaulted_GetRef();
        for (int32 K = 0; K < 4; ++K) One.At[K] = Model->GetComponentTransform().TransformPosition(Car.bInLens ? Car.AtLens[K] : Car.AtBox[K]);
        One.Ahead = Car.Vehicle->GetActorForwardVector();
        One.Car = Car.Vehicle;
        One.Broken = Car.Broken;
    }
}

void UPalmCarLamps::Shown(const UWorld& World, const FVector& From, int32 MaxCars, TArray<FPalmLampSpot>& Out)
{
    Out.Reset();
    const UPalmCarLamps* Self = World.GetSubsystem<UPalmCarLamps>();
    if (!Self) return;
    for (const int32 I : Self->Nearest(From, 6000., MaxCars))
    {
        const FCar& Car = Self->Cars[I];
        const FVector Ahead = Car.Vehicle->GetActorForwardVector();
        for (int32 Card = 0; Card < 4; ++Card)
        {
            const UStaticMeshComponent* Lamp = Car.Card[Card].Get();
            if (!Lamp || (Car.Broken & (1 << Card))) continue;
            FPalmLampSpot Spot;
            Spot.At = Lamp->GetComponentLocation();
            Spot.bHead = Card < 2;
            Spot.Which = Card;
            if (FVector::DotProduct(From - Spot.At, Spot.bHead ? Ahead : -Ahead) <= 0.) continue;
            Spot.GroundZ = float(Spot.At.Z - Lamp->GetRelativeLocation().Z);
            Spot.Car = Car.Vehicle;
            Out.Add(Spot);
        }
    }
}

void UPalmCarLamps::Deinitialize()
{
    FLevelStreamingDelegates::OnLevelBeginMakingVisible.RemoveAll(this);
    if (LevelAdded.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(LevelAdded);
    LevelAdded.Reset();

    if (ActorSpawned.IsValid()) { if (UWorld* World = GetWorld()) World->RemoveOnActorSpawnedHandler(ActorSpawned); }
    ActorSpawned.Reset();

    Super::Deinitialize();
}

void UPalmCarLamps::MakeDip(APalmVehicle& V, FCar& Car)
{
    Car.bDipMade = true;
    USpotLightComponent* Old = Car.Beam.Get();
    USceneComponent* Model = Old && Old->GetAttachParent() ? Old->GetAttachParent() : V.GetRootComponent();
    if (!Model) return;
    USpotLightComponent* Dip = NewObject<USpotLightComponent>(&V, NAME_None, RF_Transient);
    Dip->SetMobility(EComponentMobility::Movable);
    Dip->SetupAttachment(Model);
    Dip->SetRelativeLocation(Old ? Old->GetRelativeLocation() : FVector(Car.Front + 14., 0., Car.Height));
    Dip->SetUseInverseSquaredFalloff(false);
    Dip->SetIntensity(0.f);
    Dip->SetCastShadows(false);
    Dip->SetVisibility(false);
    Dip->RegisterComponent();
    Car.Dip = Dip;
}

void UPalmCarLamps::DipNumbers(FCar& Car, int32 Mode)
{
    Car.DipMode = Mode;
    Car.DipShown = -1.f;
    USpotLightComponent* Dip = Car.Dip.Get();
    if (!Dip) return;
    const FVector Base = Car.Beam.IsValid() ? Car.Beam->GetRelativeLocation() : FVector(Car.Front + 14., 0., Car.Height);
    Dip->SetRelativeLocation(Base + FVector(double(LampNum(TEXT("DipAhead"), 0.f)), 0., double(LampNum(TEXT("DipLift"), 285.f))));
    Dip->SetRelativeRotation(FRotator(-LampNum(TEXT("DipPitch"), 14.f), 0., 0.));
    Dip->SetAttenuationRadius(LampNum(TEXT("DipReach"), 6000.f));
    Dip->SetLightFalloffExponent(FMath::Clamp(LampNum(TEXT("DipExponent"), 2.f), .1f, 16.f));
    Dip->SetOuterConeAngle(LampNum(TEXT("DipOuter"), 12.f));
    Dip->SetInnerConeAngle(LampNum(TEXT("DipInner"), 4.f));

    Dip->SetSourceRadius(FMath::Max(LampNum(TEXT("DipSourceRadius"), 0.f), 0.f));
    Dip->SetSoftSourceRadius(FMath::Max(LampNum(TEXT("DipSoftRadius"), 0.f), 0.f));

    Dip->SetUseTemperature(true);
    Dip->SetTemperature(LampNum(TEXT("DipTemperature"), 3400.f));
    Dip->SetVolumetricScatteringIntensity(0.f);
    Dip->SetSpecularScale(FMath::Clamp(LampNum(TEXT("DipSpecular"), .15f), 0.f, 1.f));
    Dip->SetIndirectLightingIntensity(FMath::Max(LampNum(TEXT("DipIndirect"), 0.f), 0.f));
    Dip->SetAffectTranslucentLighting(false);
    Dip->SetLightingChannels(Mode == 2, Mode == 1 || Mode == 3, Mode == 3 && Car.bDipFolk);
    Car.DipUnits = FMath::Max(LampNum(Mode == 3 ? TEXT("DipUnits3") : Mode == 2 ? TEXT("DipUnits2") : TEXT("DipUnits1"), 6.f), 0.f);
}

bool UPalmCarLamps::MarkOne(UPrimitiveComponent& Piece)
{
    if (Piece.Mobility != EComponentMobility::Static || Piece.LightingChannels.bChannel1) return false;
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(&Piece);
    if (!Mesh && !Piece.GetClass()->GetName().Contains(TEXT("Landscape"))) return false;
    const AActor* Owner = Piece.GetOwner();
    if (!Owner || Owner->IsA<APawn>() || Owner->IsA<APalmVehicle>()) return false;
    if (Mesh && WorldSkip.Num() && Mesh->GetStaticMesh())
    {
        const FString Name = Mesh->GetStaticMesh()->GetName();
        for (const FString& Skip : WorldSkip) { if (Name.Contains(Skip)) return false; }
    }
    Piece.SetLightingChannels(Piece.LightingChannels.bChannel0, true, Piece.LightingChannels.bChannel2);
    return true;
}

void UPalmCarLamps::MarkWorld(UWorld& World)
{
    const double T0 = FPlatformTime::Seconds();
    WorldSkip.Reset();
    if (const FString* Names = GLampValues.Find(TEXT("WorldSkip"))) Names->ParseIntoArray(WorldSkip, TEXT(","), true);
    int32 Seen = 0, Marked = 0;
    for (TObjectIterator<UPrimitiveComponent> It; It; ++It)
    {
        UPrimitiveComponent* Piece = *It;
        if (!Piece || Piece->GetWorld() != &World || !Piece->IsRegistered()) continue;
        ++Seen;
        if (MarkOne(*Piece)) ++Marked;
    }
    WorldMarked += Marked;
    if (!LevelAdded.IsValid()) LevelAdded = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmCarLamps::OnLevelAdded);
    bWorldDone = true;
    UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS world: lighting channel 1 added to %d static pieces of %d registered primitive components in %.1f ms (all so far %d; skip names %d; nothing saved; a level added later is marked as it comes)"),
        Marked, Seen, (FPlatformTime::Seconds() - T0) * 1000., WorldMarked, WorldSkip.Num());
}

void UPalmCarLamps::OnLevelAdded(ULevel* Level, UWorld* World)
{
    if (!bWorldDone || !Level || World != GetWorld()) return;
    int32 Marked = 0;
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        TInlineComponentArray<UPrimitiveComponent*> Pieces(Actor);
        for (UPrimitiveComponent* Piece : Pieces) { if (Piece && MarkOne(*Piece)) ++Marked; }
    }
    WorldMarked += Marked;
    if (Marked && LampNum(TEXT("Log"), 0.f) > .5f) UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS world: level added, %d pieces marked (all so far %d)"), Marked, WorldMarked);
}

int32 UPalmCarLamps::MarkPerson(ACharacter& Who)
{
    int32 Marked = 0;
    TInlineComponentArray<UPrimitiveComponent*> Pieces(&Who);
    for (UPrimitiveComponent* Piece : Pieces)
    {
        if (!Piece || Piece->LightingChannels.bChannel2) continue;
        Piece->SetLightingChannels(Piece->LightingChannels.bChannel0, Piece->LightingChannels.bChannel1, true);
        ++Marked;
    }
    return Marked;
}

void UPalmCarLamps::OnActorSpawned(AActor* Actor)
{
    if (ModeShown != 3) return;
    if (ACharacter* Who = Cast<ACharacter>(Actor))
    {
        const int32 Marked = MarkPerson(*Who);
        PeopleMarked += Marked;
        PeopleAtSpawn += Marked;
    }
}

int32 UPalmCarLamps::MarkPeople(UWorld& World)
{
    if (!ActorSpawned.IsValid()) ActorSpawned = World.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UPalmCarLamps::OnActorSpawned));
    int32 Marked = 0;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(&World))
        if (ACharacter* Who = Each.Get()) Marked += MarkPerson(*Who);
    PeopleMarked += Marked;
    return Marked;
}

// Whoever is made is marked as he comes. This is for what they are given later, a hat or a weapon.
int32 UPalmCarLamps::MarkSome(UWorld& World)
{
    int32 Marked = 0;
    const TArray<TWeakObjectPtr<ACharacter>>& People = UPalmRoster::People(&World);
    for (int32 Left = FMath::DivideAndRoundUp(People.Num(), 10); Left > 0; --Left)
    {
        MarkNext = (MarkNext + 1) % People.Num();
        if (ACharacter* Who = People[MarkNext].Get()) Marked += MarkPerson(*Who);
    }
    PeopleMarked += Marked;
    return Marked;
}

void UPalmCarLamps::Make(APalmVehicle& V, FCar& Car)
{
    Car.bMade = true;
    UStaticMeshComponent* Body = nullptr;
    TInlineComponentArray<UStaticMeshComponent*> Pieces(&V);
    for (UStaticMeshComponent* Piece : Pieces) { if (Piece && Piece->GetFName() == FName(TEXT("Body"))) { Body = Piece; break; } }
    USceneComponent* Model = Body && Body->GetAttachParent() ? Body->GetAttachParent() : V.GetRootComponent();
    if (!Model) return;

    double CentreY = 0., Top = 140.;
    if (Body && Body->GetStaticMesh())
    {
        const FBox Box = Body->GetStaticMesh()->GetBounds().GetBox().TransformBy(Body->GetRelativeTransform());
        if (Box.IsValid && Box.GetSize().X > 150. && Box.GetSize().Y > 80.)
        {
            Car.Front = float(Box.Max.X);
            Car.Rear = float(Box.Min.X);
            Car.Side = float(Box.GetSize().Y * .5 * LampNum(TEXT("LampSpread"), .70f));
            CentreY = (Box.Min.Y + Box.Max.Y) * .5;
            Top = Box.Max.Z;
        }
    }
    Car.Height = FMath::Clamp(float(Top) * LampNum(TEXT("LampHeight"), .46f), 42.f, 90.f);

    if (Body)
    {
        TMap<UMaterialInterface*, UMaterialInstanceDynamic*> Reuse;
        for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
        {
            UMaterialInterface* Original = Body->GetMaterial(Slot);
            float Own = 0.f;
            if (!Original || !Original->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Lights"))), Own)) continue;
            UMaterialInstanceDynamic* Copy = Cast<UMaterialInstanceDynamic>(Original);
            // On a patrol car with its lights on it holds what they have just written, not what the car had.
            if (Copy && Copy->Parent) Copy->Parent->GetScalarParameterValue(FHashedMaterialParameterInfo(FName(TEXT("Lights"))), Own);
            if (!Copy)
            {
                if (UMaterialInstanceDynamic** Found = Reuse.Find(Original)) Copy = *Found;
                else { Copy = UMaterialInstanceDynamic::Create(Original, Body); Reuse.Add(Original, Copy); }
                Body->SetMaterial(Slot, Copy);
            }
            bool bHave = false;
            for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Had : Car.Lenses) bHave |= Had.Get() == Copy;
            if (!bHave) { Car.Lenses.Add(Copy); Car.LensesWas.Add(Own); }
        }
    }

    USpotLightComponent* Beam = NewObject<USpotLightComponent>(&V, NAME_None, RF_Transient);
    Beam->SetMobility(EComponentMobility::Movable);
    Beam->SetupAttachment(Model);
    Beam->SetRelativeLocation(FVector(Car.Front + 14., CentreY, Car.Height));
    Beam->SetIntensityUnits(ELightUnits::Candelas);
    Beam->SetUseInverseSquaredFalloff(true);
    Beam->SetIntensity(0.f);
    Beam->SetVisibility(false);
    Beam->RegisterComponent();
    Car.Beam = Beam;

    int32 CardsMade = 0;
    if (Plane && GlowMaterial)
    {
        const double TailHeight = FMath::Clamp(Top * double(LampNum(TEXT("TailHeight"), .50f)), 42., 95.);
        const FVector Places[4] = {
            FVector(Car.Front + 3., CentreY - Car.Side, Car.Height), FVector(Car.Front + 3., CentreY + Car.Side, Car.Height),
            FVector(Car.Rear - 3., CentreY - Car.Side, TailHeight), FVector(Car.Rear - 3., CentreY + Car.Side, TailHeight)};
        const FPalmLampPlaces* const Lens = FPalmLampPlaces::Of(V.GetBodyKey());
        Car.bMeasured = Lens != nullptr;
        for (int32 K = 0; K < 4; ++K)
        {
            Car.AtBox[K] = Places[K];
            if (Lens) Car.AtLens[K] = FVector(0., CentreY, 0.) + (K < 2 ? Lens->Head : Lens->Tail) * FVector(1., K % 2 ? 1. : -1., 1.);
        }
        const FLinearColor Tints[2] = {LampColour(TEXT("HeadTint"), FLinearColor(1.f, .84f, .58f)), LampColour(TEXT("TailTint"), FLinearColor(1.f, .03f, .015f))};
        for (int32 K = 0; K < 4; ++K)
        {
            UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(&V, NAME_None, RF_Transient);
            Card->SetMobility(EComponentMobility::Movable);
            Card->SetupAttachment(Model);
            Card->SetRelativeLocation(Places[K]);
            Card->SetUsingAbsoluteRotation(true);
            Card->SetUsingAbsoluteScale(true);
            Card->SetStaticMesh(Plane);
            Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Card->SetCastShadow(false);
            Card->SetCanEverAffectNavigation(false);
            Card->bAffectDistanceFieldLighting = false;
            Card->bAffectDynamicIndirectLighting = false;
            Card->SetVisibleInRayTracing(false);
            UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(GlowMaterial, Card);
            Copy->SetVectorParameterValue(TEXT("Tint"), Tints[K < 2 ? 0 : 1]);
            for (int32 I = 0; I < FMath::Max(1, Card->GetNumMaterials()); ++I) Card->SetMaterial(I, Copy);
            Card->SetVisibility(false);
            Card->RegisterComponent();
            Car.Card[K] = Card;
            Car.Glow[K] = Copy;
            ++CardsMade;
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS made car=%s body=%s body_piece=%d lens_materials=%d lens_own=%.2f front=%.0f rear=%.0f side=%.0f height=%.0f cards=%d"),
        *V.GetName(), *V.GetBodyKey(), Body ? 1 : 0, Car.Lenses.Num(), Car.LensesWas.Num() ? Car.LensesWas[0] : -1.f, Car.Front, Car.Rear, Car.Side, Car.Height, CardsMade);
}

void UPalmCarLamps::Light(FCar& Car, bool bLit)
{
    const float Part = Share(), Lens = Part <= 0.f ? 0.f : LampNum(TEXT("LensGlow"), 24.f);
    for (int32 I = 0; I < Car.Lenses.Num(); ++I)
    {
        if (UMaterialInstanceDynamic* Copy = Car.Lenses[I].Get()) Copy->SetScalarParameterValue(TEXT("Lights"), bLit && Lens > 0.f ? FMath::Lerp(Car.LensesWas[I], Lens, Part) : Car.LensesWas[I]);
    }
    if (!bLit)
    {
        for (int32 K = 0; K < 4; ++K) { if (UStaticMeshComponent* Card = Car.Card[K].Get()) Card->SetVisibility(false); }
    }
    else if (USpotLightComponent* Beam = Car.Beam.Get())
    {
        Beam->SetRelativeRotation(FRotator(-LampNum(TEXT("BeamPitch"), 5.f), 0., 0.));
        Beam->SetAttenuationRadius(LampNum(TEXT("BeamReach"), 4500.f));
        Beam->SetOuterConeAngle(LampNum(TEXT("BeamOuter"), 36.f));
        Beam->SetInnerConeAngle(LampNum(TEXT("BeamInner"), 14.f));
        Beam->SetSourceRadius(LampNum(TEXT("BeamSourceRadius"), 9.f));
        Beam->SetUseTemperature(true);
        Beam->SetTemperature(LampNum(TEXT("BeamTemperature"), 3400.f));
        Beam->SetVolumetricScatteringIntensity(LampNum(TEXT("BeamVolumetric"), 1.f));

        Beam->SetSpecularScale(FMath::Clamp(LampNum(TEXT("BeamSpecular"), 1.f), 0.f, 1.f));

        Beam->SetCastShadows(LampNum(TEXT("BeamShadows"), 1.f) > .5f);
        Car.BeamShown = -1.f;
    }
    if (bLit != Car.bLit && LampNum(TEXT("Log"), 0.f) > .5f)
        UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS car=%s lit=%d lens_materials=%d"), Car.Vehicle.IsValid() ? *Car.Vehicle->GetName() : TEXT("-"), bLit ? 1 : 0, Car.Lenses.Num());
    Car.bLit = bLit;
}

void UPalmCarLamps::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World || !bOn) return;
    ++Ticks;
    APalmController* PC = Cast<APalmController>(World->GetFirstPlayerController());
    if (!PC) return;

    {
        const bool bWas = bNight;
        bNight = UPalmMapStage::NightShown(World);
        if (bNight != bWas) UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS night=%d (the lamps follow the map stage's night: %s)"), bNight ? 1 : 0, bNight ? TEXT("driven cars burn them") : TEXT("every lamp goes out"));
    }

    const bool bWant = bNight && LampNum(TEXT("Enabled"), 1.f) > .5f;
    if (!bWant && LitNow == 0 && BeamsNow == 0 && DipNow == 0  ) return;

    const double Now = World->GetTimeSeconds();
    if (Ticks % 30 == 2 || Cars.Num() == 0)
    {
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        {
            APalmVehicle* V = Each.Get();
            if (!V || V->GetVehicleKind() != EPalmVehicleKind::Car) continue;
            const TWeakObjectPtr<APalmVehicle> Key(V);
            if (Known.Contains(Key)) continue;
            Known.Add(Key);
            Cars.AddDefaulted_GetRef().Vehicle = V;
        }
    }
    Cars.RemoveAll([](const FCar& Car) { return !Car.Vehicle.IsValid(); });
    const FVector Cam = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const APawn* His = PC->GetPawn();
    const float Hold = LampNum(TEXT("HoldSeconds"), 20.f);
    const bool bWaiting = FPalmLampPlaces::On() && LampNum(TEXT("BurnWaiting"), 1.f) > .5f;       // at a light or in a queue its driver sits in it and leaves them on, however long it takes
    const int32 MaxBeams = FMath::Clamp(int32(LampNum(TEXT("Beams"), 6.f)), 0, 64);
    const bool bDay = Told < 0.f && FPalmBeachLook::IsReferenceDay(World);
    const float LensWas = LensShare;
    bReferenceDay = bDay;
    const float Part = Share();
    if (FMath::Abs(Part - LensShare) > .05f || (Part != LensShare && (Part == 0.f || Part == 1.f))) LensShare = Part;
    const bool bAgain = Serial != GLampSerial || LensShare != LensWas;
    Serial = GLampSerial;
    TArray<TPair<double, int32>, TInlineAllocator<64>> Order;
    int32 Lit = 0;
    for (int32 I = 0; I < Cars.Num(); ++I)
    {
        FCar& Car = Cars[I];
        APalmVehicle* V = Car.Vehicle.Get();
        if (V->GetDriverCharacter() || V->GetSpeedKmh() > 3.f || (bWaiting && V->IsInTraffic())) Car.MovedAt = Now;
        const bool bBurn = bWant && Now - Car.MovedAt < double(Hold) && V->GetPowerFactor() > .02f;
        if (bBurn && !Car.bMade) Make(*V, Car);
        if (bBurn != Car.bLit || (bBurn && bAgain)) Light(Car, bBurn);
        Car.bWantBeam = false;
        if (bBurn)
        {
            ++Lit;
            Order.Emplace(V == His ? -1. : FVector::DistSquared(Cam, V->GetActorLocation()), I);
        }
    }
    Order.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
    for (int32 K = 0; K < Order.Num() && K < MaxBeams; ++K) Cars[Order[K].Value].bWantBeam = true;

    const float Candelas = LampNum(TEXT("BeamCandelas"), 60000.f);
    const float HeadCard = LampNum(TEXT("HeadCard"), 60.f);
    const float TailCard = Part <= 0.f ? 0.f : LampNum(TEXT("TailCard"), 25.f) * Part;
    const float HeadSize = LampNum(TEXT("HeadCardSize"), 46.f), TailSize = LampNum(TEXT("TailCardSize"), 34.f);
    const float GrowFrom = FMath::Max(LampNum(TEXT("CardGrowFrom"), 2500.f), 1.f), GrowMax = FMath::Max(LampNum(TEXT("CardGrowMax"), 3.f), 1.f);
    const float CardFar = LampNum(TEXT("CardFar"), 40000.f);
    const bool bLenses = FPalmLampPlaces::On();
    const UPalmCarCloseUp* const CloseUp = World->GetSubsystem<UPalmCarCloseUp>();
    PalmViews::FPicture Seen[2];            // a glow faces one eye: his, or that of a film camera beside his picture which looks at the lamp from before
    const int32 Views = PalmViews::Of(*World, Seen);
    int32 Beams = 0;
    for (FCar& Car : Cars)
    {
        // A lamp that a crash has broken is out in the same frame: no ball before it, no spot on the road, and the light of the car comes from the one that is left.
        Car.Broken = Car.bMade ? BrokenOf(*Car.Vehicle) : 0;
        const bool bBroke = Car.Broken != Car.BrokenWas;
        const double Moves = bBroke ? ToWhole(Car.Broken, Car.Side) - ToWhole(Car.BrokenWas, Car.Side) : 0.;
        Car.BrokenWas = Car.Broken;
        const float Left = LeftOver(Car.Broken);
        // A retractable headlight must clear the bonnet before its light
        // reaches the road. The rear lights remain independent throughout.
        static const FName FoldedPods(TEXT("PalmPodsFolded"));
        const bool bOpen = Car.bLit && Car.Vehicle.IsValid() && !Car.Vehicle->ActorHasTag(FoldedPods);
        Car.BeamGain = FMath::FInterpConstantTo(Car.BeamGain, bOpen && Car.bWantBeam ? 1.f : 0.f, DeltaTime, 2.5f);
        if (USpotLightComponent* const Dip = Car.Dip.Get(); Dip && bBroke)
        {
            Dip->SetRelativeLocation(Dip->GetRelativeLocation() + FVector(0., Moves, 0.));
            Car.DipShown = -1.f;
        }
        if (USpotLightComponent* Beam = Car.Beam.Get())
        {
            if (bBroke) Beam->SetRelativeLocation(Beam->GetRelativeLocation() + FVector(0., Moves, 0.));
            if (!FMath::IsNearlyEqual(Car.BeamGain, Car.BeamShown, .004f) || bAgain || bBroke)
            {
                Car.BeamShown = Car.BeamGain;
                Beam->SetVisibility(Car.BeamGain * Left > .004f);
                if (Car.BeamGain * Left > .004f) Beam->SetIntensity(Candelas * Car.BeamGain * Left);
            }
            if (Car.BeamGain > .004f) ++Beams;
        }
        if (!Car.bLit) continue;
        static const FName Integrated(TEXT("PalmIntegratedOptics"));
        const bool bGuides = Car.Vehicle->ActorHasTag(Integrated);
        static const FName Electric(TEXT("PalmEV"));
        const bool bFormed = Car.bMeasured && bLenses && Car.Vehicle->ActorHasTag(Electric);
        const FVector Ahead = Car.Vehicle->GetActorForwardVector();
        const float Outside = CloseUp ? CloseUp->Outside(*Car.Vehicle, Cam) : 1.f;          // from close by the lamps shine from within, and a white ball before them would hide that
        if (Car.bInLens != (bLenses && Car.bMeasured))
        {
            Car.bInLens = !Car.bInLens;
            for (int32 K = 0; K < 4; ++K) if (UStaticMeshComponent* const Card = Car.Card[K].Get()) Card->SetRelativeLocation(Car.bInLens ? Car.AtLens[K] : Car.AtBox[K]);
        }
        for (int32 K = 0; K < 4; ++K)
        {
            UStaticMeshComponent* Card = Car.Card[K].Get();
            if (!Card) continue;
            const FVector At = Car.bInLens && Card->GetAttachParent() ? Card->GetAttachParent()->GetComponentTransform().TransformPosition(Car.AtLens[K]) : Card->GetComponentLocation();
            const FVector To = PalmViews::EyeOn(Seen, Views, At, K < 2 ? Ahead : -Ahead, Cam) - At;
            const float Away = float(To.Size());
            // Use the formed lens and stop ring at portrait distances. Preserve
            // the longer-range sprite for distant and conventional vehicles.
            // The electric lamps have an emissive strip and individual chips.
            // Keep distant glows, fading them in only past the close-up range.
            const float Halo = bFormed ? FMath::SmoothStep(1000.f, 2570.f, Away) :
                bGuides ? FMath::Lerp(K < 2 ? .36f : 0.f, 1.f, FMath::SmoothStep(750.f, 1900.f, Away)) : 1.f;
            const float Value = (K < 2 ? HeadCard : TailCard) * Outside * Halo;
            const float Facing = Away > 1.f ? float(FVector::DotProduct(To / double(Away), K < 2 ? Ahead : -Ahead)) : 0.f;
            const bool bShow = (K >= 2 || bOpen) && Value > 0.f && Facing > .04f && Away < CardFar && !(Car.Broken & (1 << K));
            Card->SetVisibility(bShow);
            if (!bShow) continue;
            const float Size = (K < 2 ? HeadSize : TailSize) * FMath::Clamp(Away / GrowFrom, 1.f, GrowMax);
            if (Car.bInLens)        // a little out of the glass towards the eye: from anywhere it is seen over its lens, and the glass does not cut it
                Card->SetWorldTransform(FTransform(FRotationMatrix::MakeFromZ(To).ToQuat(), At + To * (FMath::Min(7., Away * .1) / Away), FVector(Size / 100.f)));
            else
            {
                Card->SetWorldScale3D(FVector(Size / 100.f));
                Card->SetWorldRotation(FRotationMatrix::MakeFromZ(To).Rotator());
            }
            if (UMaterialInstanceDynamic* Glow = Car.Glow[K].Get()) Glow->SetScalarParameterValue(TEXT("Glow"), GlowOwn * Value * FMath::Clamp(Facing * 4.f, 0.f, 1.f));
        }
    }

    const int32 Mode = ModeNow();
    if (Mode != 0) DipPart = Told > 0.f ? Part : 1.f;
    const float DipShare = DipPart;
    if (Mode != 0 || ModeShown != 0 || DipNow != 0)
    {
        const TCHAR* UnitsKey = Mode == 3 ? TEXT("DipUnits3") : Mode == 2 ? TEXT("DipUnits2") : TEXT("DipUnits1");
        const float Units = FMath::Max(LampNum(UnitsKey, 6.f), 0.f);
        if (Mode != ModeShown)
        {
            if ((Mode == 1 || Mode == 3) && !bWorldDone) MarkWorld(*World);
            const int32 People = Mode == 3 ? MarkPeople(*World) : 0;
            UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS beam=%d was=%d (0 as build 49 | 1 the road only: channel 1 | 2 everything, softly: the default channel | 3 the road and people: channels 1 and 2) cars_lit=%d dip_cars=%d his_only=%d world_pieces=%d people_pieces=%d(+%d) units=%.1f lift=%.0f pitch=%.1f outer=%.1f inner=%.1f reach=%.0f"),
                Mode, ModeShown, Lit, int32(LampNum(TEXT("DipCars"), 64.f)), int32(LampNum(TEXT("DipHisOnly"), 0.f)), WorldMarked, PeopleMarked, People,
                Units, LampNum(TEXT("DipLift"), 285.f), LampNum(TEXT("DipPitch"), 14.f), LampNum(TEXT("DipOuter"), 12.f), LampNum(TEXT("DipInner"), 4.f), LampNum(TEXT("DipReach"), 6000.f));
            ModeShown = Mode;
        }
        else if (Mode == 3 && Ticks % FMath::Clamp(int32(LampNum(TEXT("DipPeopleTicks"), 6.f)), 1, 600) == 0) MarkSome(*World);
        if (APalmVehicle* Mine = Cast<APalmVehicle>(PC->GetPawn())) LastHis = Mine;
        const int32 MaxDip = Mode != 0 ? FMath::Clamp(int32(LampNum(TEXT("DipCars"), 64.f)), 0, 64) : 0;
        const bool bHisOnly = LampNum(TEXT("DipHisOnly"), 0.f) > .5f;

        TArray<TPair<double, int32>, TInlineAllocator<64>> DipOrder;
        {
            const double Keep = FMath::Clamp(double(LampNum(TEXT("DipKeep"), .8f)), .25, 1.);
            for (const TPair<double, int32>& Entry : Order)
            {
                const FCar& Car = Cars[Entry.Value];
                double Key = Entry.Key;
                if (LastHis.IsValid() && Car.Vehicle.Get() == LastHis.Get()) Key = -1.;
                else if (Car.bWantDip && Key > 0.) Key *= Keep * Keep;
                DipOrder.Emplace(Key, Entry.Value);
            }
            DipOrder.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
        }
        for (FCar& Car : Cars) Car.bWantDip = false;
        for (int32 K = 0, Given = 0; K < DipOrder.Num() && Given < MaxDip; ++K)
        {
            FCar& Car = Cars[DipOrder[K].Value];
            if (bHisOnly && Car.Vehicle.Get() != LastHis.Get()) continue;
            Car.bWantDip = true;
            ++Given;
        }

        // Told < 0: no weather here, the look alone says it is night. The line is the one below which UPalmRim lets his car forget these lights.
        const float Dusk = PalmCity::Dark(World);
        const bool bTo = Told < 0.f || CVarLampFolk.GetValueOnGameThread() == 0 || Dusk > (bFolk ? .19f : .21f);
        if (bTo != bFolk) UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS folk=%d dark=%.2f part=%.2f t=%.1f"), bTo ? 1 : 0, Dusk, Part, Now);
        bFolk = bTo;
        bool bTurns = false;            // one car after the other goes out, is told and comes on again, or the whole street would be dark for that moment
        const float Step = World->IsPaused() ? float(FApp::GetDeltaTime()) : DeltaTime;
        int32 Dips = 0;
        bool bMoving = false;
        for (FCar& Car : Cars)
        {
            float Target = Car.bLit && Car.bWantDip && Car.Vehicle.IsValid()
                && !Car.Vehicle->ActorHasTag(TEXT("PalmPodsFolded")) ? 1.f : 0.f;
            if (Target > 0.f && !Car.bDipMade) MakeDip(*Car.Vehicle, Car);
            USpotLightComponent* Dip = Car.Dip.Get();
            if (!Dip) continue;
            if (Car.bDipFolk != bFolk)
            {
                if (Mode != 3 || Car.DipGain * DipShare <= .004f) { Car.bDipFolk = bFolk; Car.DipMode = 0; }
                else if (!bTurns) { Target = 0.f; bTurns = true; }
            }
            if (Mode != 0 && (Car.DipMode != Mode || bAgain) && (Target > 0.f || Car.DipGain > .004f)) DipNumbers(Car, Mode);
            Car.DipGain = FMath::FInterpConstantTo(Car.DipGain, Target, Step, 2.5f);
            if (const float Gain = Car.DipGain * DipShare * LeftOver(Car.Broken); !FMath::IsNearlyEqual(Gain, Car.DipShown, .004f))
            {
                Car.DipShown = Gain;
                const bool bShow = Gain > .004f && Car.DipUnits > 0.f;
                Dip->SetVisibility(bShow);
                if (bShow) Dip->SetIntensity(Car.DipUnits * Gain);
            }
            if (Car.DipGain > .004f) ++Dips;
            bMoving |= !FMath::IsNearlyEqual(Car.DipGain, Target, .004f);
        }
        DipNow = Dips;
        bPauseWork = bMoving;
    }

    LitNow = Lit;
    BeamsNow = Beams;
}

namespace
{
FAutoConsoleCommandWithWorldAndArgs CmdLampBeamStatus(TEXT("palm.Map.CarLamps.Beam.Status"), TEXT("The cars' dipped beam: one line of its state (the variant, how many cars carry a beam, how many pieces of the map and of people carry its channels)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_CARLAMPS beam status %s"), *UPalmCarLamps::BeamStatus(World));
    }));
}

FString UPalmCarLamps::BeamStatus(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmCarLamps* Self = World ? World->GetSubsystem<UPalmCarLamps>() : nullptr;
    if (!Self || !Self->bOn) return TEXT("off");
    int32 Shown = 0, Made = 0;
    for (const FCar& Car : Self->Cars)
    {
        Made += Car.bDipMade ? 1 : 0;
        Shown += Car.Dip.IsValid() && Car.Dip->IsVisible() ? 1 : 0;
    }
    return FString::Printf(TEXT("mode=%d shown=%d lit=%d beam_cars=%d lights_on=%d made=%d world_pieces=%d people_pieces=%d dip_cars=%d his_only=%d people_at_spawn=%d source_radius=%.0f soft_radius=%.0f specular=%.3f units3=%.1f"),
        LampBeamMode(), Self->ModeShown, Self->LitNow, Self->DipNow, Shown, Made, Self->WorldMarked, Self->PeopleMarked, int32(LampNum(TEXT("DipCars"), 64.f)), int32(LampNum(TEXT("DipHisOnly"), 0.f)),
        Self->PeopleAtSpawn  , LampNum(TEXT("DipSourceRadius"), 0.f), LampNum(TEXT("DipSoftRadius"), 0.f), LampNum(TEXT("DipSpecular"), .15f), LampNum(TEXT("DipUnits3"), 6.f));
}

FString UPalmCarLamps::BeamCarriers(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmCarLamps* Self = World ? World->GetSubsystem<UPalmCarLamps>() : nullptr;
    if (!Self || !Self->bOn) return TEXT("off");
    FString Out;
    for (const FCar& Car : Self->Cars)
    {
        if (!Car.Vehicle.IsValid() || (Car.DipGain <= 0.f && !Car.bWantDip)) continue;
        Out += FString::Printf(TEXT("%s%s:%.3f:%d"), Out.IsEmpty() ? TEXT("") : TEXT(","), *Car.Vehicle->GetName(), Car.DipGain, Car.bWantDip ? 1 : 0);
    }
    return Out;
}

FString UPalmCarLamps::Status(const UObject* WorldContext)
{
    const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmCarLamps* Self = World ? World->GetSubsystem<UPalmCarLamps>() : nullptr;
    if (!Self || !Self->bOn) return TEXT("off (this map's record has no car lamps, or -PalmCarLamps=0)");
    int32 Made = 0, Lenses = 0;
    for (const FCar& Car : Self->Cars) { Made += Car.bMade ? 1 : 0; Lenses += Car.bLit ? Car.Lenses.Num() : 0; }
    return FString::Printf(TEXT("on night=%d enabled=%d cars=%d made=%d lit=%d lens_materials_lit=%d beams=%d of_max=%d beam_shadows=%d beam_candelas=%.0f lens_glow=%.1f head_card=%.1f tail_card=%.1f hold_s=%.0f"),
        Self->bNight ? 1 : 0, LampNum(TEXT("Enabled"), 1.f) > .5f ? 1 : 0, Self->Cars.Num(), Made, Self->LitNow, Lenses, Self->BeamsNow, int32(LampNum(TEXT("Beams"), 6.f)), int32(LampNum(TEXT("BeamShadows"), 1.f)),
        LampNum(TEXT("BeamCandelas"), 60000.f), LampNum(TEXT("LensGlow"), 24.f), LampNum(TEXT("HeadCard"), 60.f), LampNum(TEXT("TailCard"), 25.f), LampNum(TEXT("HoldSeconds"), 20.f));
}
