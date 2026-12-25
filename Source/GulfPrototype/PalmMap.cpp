#include "PalmMap.h"

#include "PalmCityState.h"
#include "PalmController.h"

#include "PalmMapBeachLook.h"
#include "PalmUploads.h"
#include "PalmWeather.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkyLightComponent.h"

#include "Components/SkyAtmosphereComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace
{

FPalmMapRecord MakeNone()
{
    return FPalmMapRecord();
}

FPalmMapRecord MakeMiami()
{
    FPalmMapRecord R;
    R.Key = TEXT("Miami");
    R.bOurs = true;
    R.bFleet = R.bPeople = R.bLightRig = R.bGrade = R.bGround = true;
    R.bPropDamage = R.bImpact = R.bFracture = R.bParkRuin = R.bHotelLot = R.bPort = true;
    R.bBlock = R.bSeaRule = R.bIslandMaps = true;
    R.bOwnStart = false;
    R.Clinic = FVector(-17100., -9600., 15.);
    R.Police = FVector(17100., -9600., 15.);
    R.FallOutZ = -4000.f;
    R.bFallStop = false;
    return R;
}

FPalmMapRecord MakeBeach()
{
    FPalmMapRecord R;
    R.Key = TEXT("CityBeachStrip");
    R.bOurs = true;

    R.bBlock = false;

    R.bPeople = true;

    R.bOwnStart = true;
    R.Start = FVector(-980., 6200., 0.);
    R.StartYaw = -90.f;

    R.DayLevel = TEXT("/Game/CityBeachStrip/Maps/Lighting/Lighting_Sunny");
    R.HideLevel = TEXT("/Game/CityBeachStrip/Maps/Lighting/Lighting_Sunset_02");
    R.bHoldPicture = true;

    R.bSeaRule = false;

    R.Clinic = FVector(-820., -3000., 0.);
    R.Police = FVector(-830., 15800., 0.);

    R.FallOutZ = -6000.f;
    R.bFallStop = true;

    R.bIslandMaps = false;

    R.bBeachMaps = true;

    R.EffectsDay = .05f;

    R.ExposureMin = 2.25f;
    R.ExposureMax = 3.f;

    R.bFleet = true;
    R.FleetTable = 1;
    R.bIslandEdge = false;

    R.bPeriod = true;

    R.bLampRule = true;

    R.NightLevel = TEXT("/Game/CityBeachStrip/Maps/Lighting/Lighting_Sunset_03");

    R.NightLevel = TEXT("/Game/CityBeachStrip/Maps/Lighting/Lighting_Sunset_02");

    R.bLanes = true;

    R.bOursPeople = true;

    R.bOpenNight = true;
    R.bCarLamps = true;

    R.bCarStreet = true;
    R.bWantedRises = false;

    R.bEdges = true;
    R.bBeachSea = true;
    R.bCoverWord = true;

    R.bPalms = true;

    R.bPackProps = true;

    R.bCarCrash = true;

    R.bBeachLook = true;

    R.bBeachFlash = true;

    R.bOursPaint = true;

    R.bPockets = true;

    R.bTrafficStruck = true;

    R.bOursNames = true;

    R.bOursSigns = true;

    R.bOursHero = true;

    R.bOursStart = true;

    R.bOursShapes = true;

    return R;
}

const FPalmMapRecord GNone = MakeNone();
const FPalmMapRecord GMiami = MakeMiami();
FPalmMapRecord GBeach = MakeBeach();
const FPalmMapRecord* const GRecords[] = {&GMiami, &GBeach};
int32 GMovedBySwitch = 0;

bool GOpenNightGiven = false;

void TestSwitches()
{
    static bool bDone = false;
    if (bDone) return;
    bDone = true;
    FString Text;
    TArray<FString> P;
    const auto Three = [&Text, &P](const TCHAR* Key)
    {
        Text.Reset();
        P.Reset();
        return FParse::Value(FCommandLine::Get(), Key, Text, false) && Text.ParseIntoArray(P, TEXT(",")) >= 3;
    };
    if (Three(TEXT("-PalmStart="))) { GBeach.Start.X = FCString::Atod(*P[0]); GBeach.Start.Y = FCString::Atod(*P[1]); GBeach.StartYaw = FCString::Atof(*P[2]); GMovedBySwitch |= 1; }
    if (Three(TEXT("-PalmClinic="))) { GBeach.Clinic = FVector(FCString::Atod(*P[0]), FCString::Atod(*P[1]), FCString::Atod(*P[2])); GMovedBySwitch |= 2; }
    if (Three(TEXT("-PalmPolice="))) { GBeach.Police = FVector(FCString::Atod(*P[0]), FCString::Atod(*P[1]), FCString::Atod(*P[2])); GMovedBySwitch |= 4; }

    {
        int32 OpenNight = GBeach.bOpenNight ? 1 : 0;
        GOpenNightGiven = FParse::Value(FCommandLine::Get(), TEXT("-PalmNight="), OpenNight);
        GBeach.bOpenNight = OpenNight != 0;
    }

}

TAutoConsoleVariable<int32> CVarPalmMapLightWay(TEXT("palm.Map.LightWay"), 2,
    TEXT("How our own lights and effects meet a map lit in other units, such as the pack's (start switch -PalmMapLightWay=; followed while playing; the old map never looks at it): ")
    TEXT("0 nothing is done (build 44 there: a rocket whites the picture out), 1 our blast effects take the map record's day share, ")
    TEXT("2 (the default) the map's sun, sky, sky dome and fog are raised into our units and its exposure range is moved up: the map's own lamps and neon go dark."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarPalmMapEffectsDay(TEXT("palm.Map.EffectsDay"), -1.f,
    TEXT("Way 1, for a trial: the day share our blast effects take on a map whose record has one (0 = made for our night's moon, 1 = for our day's sun); below 0 = the record's own."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarPalmMapRaise(TEXT("palm.Map.Raise"), 9600.f,
    TEXT("Way 2: the factor by which the map's sun, sky light, sky dome and fog are raised (9600 = our day's sun of 38,400 lux over the pack's 4)."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarPalmMapExposureMin(TEXT("palm.Map.ExposureMin"), -1.f,
    TEXT("Ways 1 and 2: the lower end of the exposure range (EV100, in the map's own units) a volume of ours holds above the map's own; 0 = the map's own, below 0 = the map record's."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarPalmMapExposureMax(TEXT("palm.Map.ExposureMax"), -1.f,
    TEXT("Ways 1 and 2: the upper end of that range; 0 = the map's own, below 0 = the map record's. In way 2 both ends are moved up by log2 of palm.Map.Raise."),
    ECVF_Default);

int32 LightWayNow()
{
    static bool bSwitchRead = false;
    if (!bSwitchRead)
    {
        bSwitchRead = true;
        int32 Way = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmMapLightWay="), Way)) CVarPalmMapLightWay->Set(Way, ECVF_SetByCommandline);
    }
    return FMath::Clamp(CVarPalmMapLightWay.GetValueOnGameThread(), 0, 2);
}

const int32 CalmTicks = 30;
const double MaxHoldSeconds = 240.;
const float FadeSeconds = .7f;

// When the map has arrived, what waited for that begins all at once: the houses take their pieces, the people their skin, and for about a second a picture takes a
// tenth of one. The first picture faded in through exactly that. So the page before it stays, a hair less than whole (who waits for it to go begins at anything
// below one), until the frames are quick.
TAutoConsoleVariable<int32> CVarPalmMapFlow(TEXT("palm.Map.Flow"), 1, TEXT("1 = the evening is read with the city and waited for only a moment, and then the first picture waits until the last houses stand (eight seconds at most) and the frames are quick (two and a half at most). 0 = as before. Read when the map begins."));
const double FlowStep = .045, FlowMost = 2.5, SeenMost = 8.;
const int32 FlowWanted = 6;
double FlowFrom = -1.;      // since when it waits; below 0 = it does not
int32 FlowTicks = 0;
// A game that opens in the evening lights the lamps once the city is in, and the small level that brings the evening is one more arrival. The thirty quiet ticks after it
// began only when the lamps were lit; now they are counted meanwhile. The picture itself waits for more: whoever waits for the last of the map builds its houses, signs
// and roofs anew some forty-five ticks after an arrival, and nobody should see that. What the first ones leave behind, three thousand objects, is swept up right then: the
// engine did it a minute into the game, and in four games out of five one picture took fifty to a hundred milliseconds. (Not in a film of fixed steps, as in PalmTidy.cpp.)
const int32 CalmBeforeSweep = 48;
int32 FlowSwept = -1;       // how calm it was when that was done
double ArrivedAt = 0., LitAt = 0.;          // for the log: when the city was there, and when the evening was

// To be rid of the day's light, Lumen was put out for half a second and lit again. Each of the two makes the engine build the render state of every component of the
// map anew, fifty thousand of them: four seconds of a start, and most of the black after the L key when there is no weather. Emptying Lumen's own store of lit surfaces
// forgets the day just as well, for one frame's price. The engine takes that request once and drops it, so it is made twice: when the lights change, and when the last
// lamp is in.
TAutoConsoleVariable<int32> CVarPalmMapRelight(TEXT("palm.Map.Relight"), 0, TEXT("0 = when night falls Lumen is put out and lit again, as before. 1 = it stays on and only forgets what the day has lit: some three seconds sooner, but the walls and roads a street or two away keep the lamps as they burn before the weather dims them, and are glaring white for ten seconds when he gets there. Read at each switch."), ECVF_Default);
bool bLumenPutOut = false;          // what was put out is lit again, whatever the switch says by then

const int32 NightQuietTicks = 20;

TAutoConsoleVariable<FString> CVarPalmMapNightLevel(TEXT("palm.Map.NightLevel"), TEXT(""),
    TEXT("The short name of the lighting level that is the night on a map whose record has one (start switch -PalmNightLevel=; read when a switch to the night begins): ")
    TEXT("empty = the record's own (the Beach City map: Lighting_Sunset_02, the sunset with the sun: build 49); for example Lighting_Sunset_03 (the blue hour) or Lighting_Sunset_04."),
    ECVF_Default);

FString NightLevelNow(const FPalmMapRecord& Map)
{
    static bool bSwitchRead = false;
    if (!bSwitchRead)
    {
        bSwitchRead = true;
        FString Name;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmNightLevel="), Name, false) && !Name.IsEmpty()) CVarPalmMapNightLevel->Set(*Name, ECVF_SetByCommandline);
    }
    const FString Default(Map.NightLevel ? Map.NightLevel : TEXT(""));
    const FString Name = CVarPalmMapNightLevel.GetValueOnGameThread().TrimStartAndEnd();
    if (Name.IsEmpty() || Default.IsEmpty()) return Default;
    const FString Path = FPackageName::GetLongPackagePath(Default) / Name;

    const bool bTakenOut = false;

    static FString LastRefused;
    if (!Name.StartsWith(TEXT("Lighting_")) || Name.Contains(TEXT("/")) || Name.Contains(TEXT(".")) || bTakenOut || !FPackageName::DoesPackageExist(Path))
    {
        if (LastRefused != Name)
        {
            LastRefused = Name;
            UE_LOG(LogTemp, Warning, TEXT("PALM_MAP night level \"%s\" is not a lighting level this map can show as its night (%s): the record's own stays: %s"),
                *Name, bTakenOut ? TEXT("the level the map itself places and the game takes out") : TEXT("no such level in the map's lighting folder"), *Default);
        }
        return Default;
    }
    return Path;
}

bool NightAtStartSwitch()
{
    int32 Value = 0;
    return FParse::Value(FCommandLine::Get(), TEXT("-PalmNight="), Value) && Value != 0;
}

UPalmMapStage* StageOf(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    return World ? World->GetSubsystem<UPalmMapStage>() : nullptr;
}
}

const FPalmMapRecord& PalmMap::Of(const UWorld* World)
{
    static TWeakObjectPtr<const UWorld> LastWorld;
    static const FPalmMapRecord* Last = &GNone;
    if (!World) return GNone;
    if (LastWorld.Get() == World) return *Last;
    TestSwitches();
    const FString Name = World->GetMapName();
    const FPalmMapRecord* Found = &GNone;
    for (const FPalmMapRecord* Record : GRecords)
        if (Name.EndsWith(Record->Key)) { Found = Record; break; }
    LastWorld = World;
    Last = Found;
    return *Found;
}

const FPalmMapRecord& PalmMap::Of(const UObject* WorldContext)
{
    return Of(GEngine ? static_cast<const UWorld*>(GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull)) : nullptr);
}

bool UPalmMapStage::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapStage::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapStage, STATGROUP_Tickables);
}

void UPalmMapStage::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    const FPalmMapRecord& Map = PalmMap::Of(&InWorld);
    Began = FPlatformTime::Seconds();
    LightWay = LightWayNow();
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP start map=%s record=%s ours=%d fleet=%d people=%d light_rig=%d grade=%d ground=%d prop_damage=%d impact=%d fracture=%d park_ruin=%d hotel_lot=%d port=%d block=%d sea_rule=%d island_maps=%d own_start=%d start=(%.0f,%.0f,%.0f) yaw=%.0f clinic=(%.0f,%.0f,%.0f) police=(%.0f,%.0f,%.0f) fall_out_z=%.0f fall_stop=%d day_level=%s hide_level=%s hold=%d effects_day=%.3f light_way=%d moved_by_switch=%d"),
        *InWorld.GetMapName(), Map.bOurs ? Map.Key : TEXT("none"), Map.bOurs ? 1 : 0, Map.bFleet ? 1 : 0, Map.bPeople ? 1 : 0, Map.bLightRig ? 1 : 0, Map.bGrade ? 1 : 0,
        Map.bGround ? 1 : 0, Map.bPropDamage ? 1 : 0, Map.bImpact ? 1 : 0, Map.bFracture ? 1 : 0, Map.bParkRuin ? 1 : 0, Map.bHotelLot ? 1 : 0, Map.bPort ? 1 : 0,
        Map.bBlock ? 1 : 0, Map.bSeaRule ? 1 : 0, Map.bIslandMaps ? 1 : 0, Map.bOwnStart ? 1 : 0, Map.Start.X, Map.Start.Y, Map.Start.Z, Map.StartYaw,
        Map.Clinic.X, Map.Clinic.Y, Map.Clinic.Z, Map.Police.X, Map.Police.Y, Map.Police.Z, Map.FallOutZ, Map.bFallStop ? 1 : 0,
        Map.DayLevel ? Map.DayLevel : TEXT("none"), Map.HideLevel ? Map.HideLevel : TEXT("none"), Map.bHoldPicture ? 1 : 0, Map.EffectsDay, LightWay, Map.bOwnStart ? GMovedBySwitch : 0);
    if (!Map.DayLevel && !Map.HideLevel && !Map.bHoldPicture) return;

    bBegun = true;

    bNightAtStart = Map.NightLevel && Map.bHoldPicture && NightAtStartSwitch();
    if (bNightAtStart) UE_LOG(LogTemp, Display, TEXT("PALM_MAP night at the start: asked by -PalmNight=1 (switched in under the held picture, before it is freed)"));

    bNightAtStart = Map.NightLevel && Map.bHoldPicture && Map.bOpenNight;
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP night at the start: open_night=%d (record=%s; start switch -PalmNight=%s) night_level=%s hold=%d: %s"),
        Map.bOpenNight ? 1 : 0, Map.bOurs ? Map.Key : TEXT("none"), GOpenNightGiven ? (Map.bOpenNight ? TEXT("1") : TEXT("0")) : TEXT("not given"),
        Map.NightLevel ? *FPackageName::GetShortName(FString(Map.NightLevel)) : TEXT("none"), Map.bHoldPicture ? 1 : 0,
        bNightAtStart ? TEXT("the map's own night is switched in under the held picture, before it is freed") : TEXT("the game opens by day (L or palm.Map.Night 1 gives the night)"));

    if (Map.HideLevel) TakeOut(InWorld);
    if (Map.DayLevel)
    {
        bDayAsked = true;
        bool bOk = false;
        if (FPackageName::DoesPackageExist(Map.DayLevel))
            Day = ULevelStreamingDynamic::LoadLevelInstance(&InWorld, Map.DayLevel, FVector::ZeroVector, FRotator::ZeroRotator, bOk);
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP day level=%s asked=%d (loaded as a level instance at the origin in the running game; no file is changed)"), Map.DayLevel, Day ? 1 : 0);
    }
    if (bNightAtStart && Day && CVarPalmMapFlow.GetValueOnGameThread())
    {
        // Read with the rest of the city, and shown when its turn comes: NightBegin finds it here.
        const FString Wanted = NightLevelNow(Map);
        bool bOk = false;
        if (!Wanted.IsEmpty() && FPackageName::DoesPackageExist(Wanted)) Night = ULevelStreamingDynamic::LoadLevelInstance(&InWorld, Wanted, FVector::ZeroVector, FRotator::ZeroRotator, bOk);
        if (Night)
        {
            Night->SetShouldBeVisible(false);
            NightLevels.Add(Wanted, Night);
            NightPath = Wanted;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night level=%s asked=%d ahead=1 (read with the city, not shown before the switch)"), *Wanted, Night ? 1 : 0);
    }
    if (Map.bHoldPicture && (!bDayAsked || Day))
    {
        bHolding = true;
        CoverNow = 1.f;
        if (APlayerController* PC = InWorld.GetFirstPlayerController())
        {
            PC->SetIgnoreMoveInput(true);
            PC->SetIgnoreLookInput(true);
            bInputHeld = true;
        }
    }
}

void UPalmMapStage::TakeOut(UWorld& World)
{
    const FPalmMapRecord& Map = PalmMap::Of(&World);
    if (!Map.HideLevel) return;
    const FString Name = FPackageName::GetShortName(FString(Map.HideLevel));
    TArray<ALevelInstance*> Placed;
    for (TActorIterator<ALevelInstance> It(&World); It; ++It)
        if (FPackageName::GetShortName(It->GetWorldAssetPackage()) == Name) Placed.Add(*It);
    for (ALevelInstance* Actor : Placed)
    {
        const bool bWasLoaded = Actor->IsLoaded();
        const FVector At = Actor->GetActorLocation();
        Actor->Destroy();
        ++TakenOut;
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP took out level_instance=%s at=(%.0f,%.0f,%.0f) was_loaded=%d seconds=%.2f (destroyed in the running game; no file is changed)"),
            *Name, At.X, At.Y, At.Z, bWasLoaded ? 1 : 0, FPlatformTime::Seconds() - Began);
    }
    for (ULevel* Level : World.GetLevels())
    {
        if (!Level || Level == World.PersistentLevel || !Level->GetOuter() || Level->GetOuter()->GetName() != Name) continue;
        if (Day && Day->GetLoadedLevel() == Level) continue;

        bool bNightsOwn = false;
        for (const TPair<FString, TObjectPtr<ULevelStreamingDynamic>>& Known : NightLevels)
            if (Known.Value && Known.Value->GetLoadedLevel() == Level) { bNightsOwn = true; break; }
        if (bNightsOwn) continue;

        int32 Now = 0;
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor) continue;
            if (APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor))
            {
                if (!Volume->bEnabled) continue;
                Volume->bEnabled = false;
                ++Now;
                continue;
            }
            if (Actor->IsHidden()) continue;
            Actor->SetActorHiddenInGame(true);
            if (USceneComponent* Root = Actor->GetRootComponent()) Root->SetVisibility(false, true);
            ++Now;
        }
        if (Now > 0)
        {
            Hidden += Now;
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP hid level=%s actors=%d seconds=%.2f (that level came in although its instance was taken out)"), *Name, Now, FPlatformTime::Seconds() - Began);
        }
    }
}

bool UPalmMapStage::Settled(UWorld& World)
{
    int32 Levels = 0, Pending = 0;
    for (const ULevelStreaming* Streaming : World.GetStreamingLevels())
    {
        if (!Streaming) continue;
        ++Levels;
        if (Streaming->ShouldBeVisible() && !Streaming->IsLevelVisible()) ++Pending;
    }
    const bool bDayHere = !bDayAsked || (Day && Day->IsLevelVisible());
    Calm = Pending == 0 && Levels == LastLevels && bDayHere ? Calm + 1 : 0;
    LastLevels = Levels;
    return Calm >= CalmTicks;
}

void UPalmMapStage::Free(const TCHAR* Why)
{
    if (!bHolding) return;
    bHolding = false;
    FreedAt = FPlatformTime::Seconds();
    HeldSeconds = FreedAt - Began;
    UWorld* World = GetWorld();
    if (bInputHeld)
    {
        if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
        {
            PC->SetIgnoreMoveInput(false);
            PC->SetIgnoreLookInput(false);
        }
        bInputHeld = false;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP picture freed why=%s held_s=%.2f since_first_frame_s=%.2f ticks=%d levels=%d day_visible=%d taken_out=%d hidden=%d"),
        Why, HeldSeconds, FirstTick < 0. ? 0. : FreedAt - FirstTick, Ticks, LastLevels, Day && Day->IsLevelVisible() ? 1 : 0, TakenOut, Hidden);

    if (World)
    {
        const FPalmMapRecord& Map = PalmMap::Of(World);
        const auto Floor = [World](const FVector& At, double& OutZ)
        {
            FHitResult Hit;
            const bool bFound = World->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 220.), At - FVector(0., 0., 700.),
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmMapFloor), false));
            OutZ = bFound ? Hit.ImpactPoint.Z : 0.;
            return bFound;
        };
        double StartZ = 0., ClinicZ = 0., PoliceZ = 0.;
        const bool bStart = Floor(Map.Start, StartZ), bClinic = Floor(Map.Clinic, ClinicZ), bPolice = Floor(Map.Police, PoliceZ);
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP floors start=%d z=%.1f clinic=%d z=%.1f police=%d z=%.1f (0 = no floor within reach of that place: he would fall there)"),
            bStart ? 1 : 0, StartZ, bClinic ? 1 : 0, ClinicZ, bPolice ? 1 : 0, PoliceZ);
    }
}

void UPalmMapStage::RaiseLight(UWorld& World)
{
    ULevel* Level = Day ? Day->GetLoadedLevel() : nullptr;
    if (!Level || bRaised) return;
    const float K = FMath::Max(CVarPalmMapRaise.GetValueOnGameThread(), 1.f);
    int32 Suns = 0, Skies = 0, Fogs = 0, Domes = 0;
    static const FName IntensityName(TEXT("Intensity"));
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        if (ADirectionalLight* Sun = Cast<ADirectionalLight>(Actor))
        {
            if (ULightComponent* Light = Sun->GetLightComponent())
            {
                RaisedSun = Light;
                SunWas = Light->Intensity;
                Light->SetIntensity(SunWas * K);
                ++Suns;
            }
        }
        else if (ASkyLight* Sky = Cast<ASkyLight>(Actor))
        {
            if (USkyLightComponent* Light = Sky->GetLightComponent())
            {
                RaisedSky = Light;
                SkyWas = Light->Intensity;
                Light->SetIntensity(SkyWas * K);
                ++Skies;
            }
        }
        else if (AExponentialHeightFog* Fog = Cast<AExponentialHeightFog>(Actor))
        {
            if (UExponentialHeightFogComponent* Haze = Fog->GetComponent())
            {
                RaisedFog = Haze;
                FogWas = Haze->FogInscatteringLuminance;
                FogSunWas = Haze->DirectionalInscatteringLuminance;
                Haze->SetFogInscatteringColor(FogWas * K);
                Haze->SetDirectionalInscatteringColor(FogSunWas * K);
                ++Fogs;
            }
        }
        else if (AStaticMeshActor* Mesh = Cast<AStaticMeshActor>(Actor))
        {
            UStaticMeshComponent* Component = Mesh->GetStaticMeshComponent();
            for (int32 Slot = 0; Component && Slot < Component->GetNumMaterials(); ++Slot)
            {
                UMaterialInterface* Was = Component->GetMaterial(Slot);
                float Value = 0.f;
                if (!Was || !Was->GetScalarParameterValue(FHashedMaterialParameterInfo(IntensityName), Value)) continue;
                UMaterialInstanceDynamic* Copy = UMaterialInstanceDynamic::Create(Was, this);
                if (!Copy) continue;
                Copy->SetScalarParameterValue(IntensityName, Value * K);
                Component->SetMaterial(Slot, Copy);
                FDomeSlot& Row = RaisedDomes.AddDefaulted_GetRef();
                Row.Component = Component;
                Row.Slot = Slot;
                Row.Was = Was;
                ++Domes;
            }
        }
    }
    bRaised = true;
    RaisedBy = K;
    LightWayLine = FString::Printf(TEXT("raise=%.0f stops=%.2f suns=%d sun=%.2f>%.0f skies=%d sky=%.2f>%.0f fogs=%d domes=%d"),
        K, FMath::Log2(K), Suns, SunWas, SunWas * K, Skies, SkyWas, SkyWas * K, Fogs, Domes);
}

void UPalmMapStage::LowerLight()
{
    if (!bRaised) return;
    if (ULightComponent* Light = RaisedSun.Get()) Light->SetIntensity(SunWas);
    if (USkyLightComponent* Light = RaisedSky.Get()) Light->SetIntensity(SkyWas);
    if (UExponentialHeightFogComponent* Haze = RaisedFog.Get())
    {
        Haze->SetFogInscatteringColor(FogWas);
        Haze->SetDirectionalInscatteringColor(FogSunWas);
    }
    for (const FDomeSlot& Row : RaisedDomes)
        if (UStaticMeshComponent* Component = Row.Component.Get()) Component->SetMaterial(Row.Slot, Row.Was.Get());
    RaisedDomes.Reset();
    bRaised = false;
    RaisedBy = 0.f;
    LightWayLine.Reset();
}

bool UPalmMapStage::HoldExposure(UWorld& World, float Min, float Max)
{
    if (FMath::IsNearlyEqual(Min, ExposureMin) && FMath::IsNearlyEqual(Max, ExposureMax)) return false;
    ExposureMin = Min;
    ExposureMax = Max;
    if (Min <= 0.f && Max <= 0.f)
    {
        if (Exposure) Exposure->Destroy();
        Exposure = nullptr;
        return true;
    }
    if (!Exposure)
    {
        FActorSpawnParameters Spawn;
        Spawn.OverrideLevel = World.PersistentLevel;
        Spawn.ObjectFlags = RF_Transient;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Exposure = World.SpawnActor<APostProcessVolume>(Spawn);
        if (!Exposure) return true;
        Exposure->bUnbound = true;
        Exposure->Priority = 30.f;

        if (World.RemovePostProcessVolume(Exposure)) World.AddPostProcessVolume(Exposure.Get());
    }
    FPostProcessSettings& S = Exposure->Settings;
    S.bOverride_AutoExposureMinBrightness = S.bOverride_AutoExposureMaxBrightness = true;
    S.AutoExposureMinBrightness = Min;
    S.AutoExposureMaxBrightness = FMath::Max(Min, Max);
    S.bOverride_HistogramLogMin = S.bOverride_HistogramLogMax = true;
    S.HistogramLogMin = FMath::Min(-8.f, Min - 12.f);
    S.HistogramLogMax = FMath::Max(17.f, Max + 5.f);
    return true;
}

void UPalmMapStage::FollowLightWay(UWorld& World)
{
    if (bDayAsked && !(Day && Day->IsLevelVisible())) return;
    const FPalmMapRecord& Map = PalmMap::Of(&World);
    const int32 Want = Map.EffectsDay >= 0.f ? LightWayNow() : 0;
    const float K = FMath::Max(CVarPalmMapRaise.GetValueOnGameThread(), 1.f);
    bool bChanged = !bLightWayDone || Want != LightWay || (bRaised && !FMath::IsNearlyEqual(RaisedBy, K));
    const int32 Was = LightWay;
    if (bChanged)
    {
        if (bRaised) LowerLight();
        LightWay = Want;
        if (Want == 2) RaiseLight(World);
    }

    float Min = 0.f, Max = 0.f;
    if (Want != 0)
    {
        const float TryMin = CVarPalmMapExposureMin.GetValueOnGameThread(), TryMax = CVarPalmMapExposureMax.GetValueOnGameThread();
        Min = TryMin >= 0.f ? TryMin : Map.ExposureMin;
        Max = TryMax >= 0.f ? TryMax : Map.ExposureMax;
        if (Want == 2 || Min > 0.f || Max > 0.f)
        {
            if (MapExposureMin < 0.f)
            {
                MapExposureMin = 2.25f;
                MapExposureMax = 10.f;
                if (const ULevel* Level = Day ? Day->GetLoadedLevel() : nullptr)
                    for (const AActor* Actor : Level->Actors)
                        if (const APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor))
                        {
                            if (Volume->Settings.bOverride_AutoExposureMinBrightness) MapExposureMin = Volume->Settings.AutoExposureMinBrightness;
                            if (Volume->Settings.bOverride_AutoExposureMaxBrightness) MapExposureMax = Volume->Settings.AutoExposureMaxBrightness;
                        }
            }
            const float Stops = Want == 2 && bRaised ? FMath::Log2(RaisedBy) : 0.f;
            Min = (Min > 0.f ? Min : MapExposureMin) + Stops;
            Max = (Max > 0.f ? Max : MapExposureMax) + Stops;
        }
    }
    if (HoldExposure(World, Min, Max)) bChanged = true;
    if (!bChanged) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP light_way=%d was=%d first=%d effects_day=%.3f exposure=%.2f..%.2f (0..0 = the map's own %.2f..%.2f) %s"),
        Want, Was, bLightWayDone ? 0 : 1, UPalmMapStage::EffectsDay(&World), ExposureMin, ExposureMax, MapExposureMin, MapExposureMax, *LightWayLine);
    bLightWayDone = true;
}

void UPalmMapStage::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World) return;
    ++Ticks;
    const double Now = FPlatformTime::Seconds();
    if (FirstTick < 0.) FirstTick = TickedAt = Now;
    // A slow disk makes a single frame last ten seconds. That is the map on its way and not a map that never comes.
    const double Passed = FMath::Min(Now - TickedAt, .25);
    TickedAt = Now;
    Waited += Passed;
    NightWaited = NightStep == 1 || NightStep == 2 ? NightWaited + Passed : 0.;

    if (bHolding || (Ticks % 15 == 0 && Now - Began < 60.)) TakeOut(*World);
    FollowLightWay(*World);

    FollowNightLevel(*World);

    if (NightStep != 0) NightTick(*World);

    if (bHolding)
    {
        CoverNow = 1.f;

        if (NightAtStart(*World)) {}
        else

        if (Settled(*World))
        {
            Free(TEXT("arrived"));
            PalmUploads::MakeRoom();
            FlowFrom = CVarPalmMapFlow.GetValueOnGameThread() ? Now : -1.;
            FlowTicks = 0;
            FlowSwept = -1;
        }
        else if (Waited > MaxHoldSeconds || Now - FirstTick > 4. * MaxHoldSeconds)
        {
            UE_LOG(LogTemp, Warning, TEXT("PALM_MAP the map had not arrived after %.0f s (%.0f s of frames): the picture is freed as it is"), Now - FirstTick, Waited);
            Free(TEXT("timeout"));
            PalmUploads::MakeRoom();
        }
    }

    else if (bNightCover) CoverNow = 1.f;

    else if (CoverNow > 0.f && FlowFrom >= 0.)
    {
        CoverNow = .999f;
        Settled(*World);
        FlowTicks = Passed < FlowStep ? FlowTicks + 1 : 0;
        if (FlowSwept < 0 && Calm >= CalmBeforeSweep)
        {
            FlowSwept = Calm;
            FlowTicks = 0;
            if (GEngine && !FApp::UseFixedTimeStep()) GEngine->ForceGarbageCollection(true);
        }
        if ((FlowSwept >= 0 && Calm >= FlowSwept + FlowWanted && (FlowTicks >= FlowWanted || Now - FlowFrom > FlowMost)) || Now - FlowFrom > SeenMost)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP flow waited_s=%.2f quick_frames=%d calm=%d swept_at=%d (the first picture fades in now)"), Now - FlowFrom, FlowTicks, Calm, FlowSwept);
            const auto Since = [this](double T) { return T > Began ? T - Began : 0.; };
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP opened first_frame_s=%.2f city_s=%.2f evening_s=%.2f free_s=%.2f seen_s=%.2f (since the map began)"), Since(FirstTick), Since(ArrivedAt), Since(LitAt), Since(FreedAt), Since(Now));
            FlowFrom = -1.;
            FreedAt = Now;
        }
    }

    else if (CoverNow > 0.f) CoverNow = FreedAt < 0. ? 0.f : FMath::Clamp(1.f - float(Now - FreedAt) / FadeSeconds, 0.f, 1.f);
}

float UPalmMapStage::Cover(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    return Stage ? Stage->CoverNow : 0.f;
}

bool UPalmMapStage::DayRaised(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    return Stage && Stage->bRaised && Stage->Day && Stage->Day->IsLevelVisible();
}

int32 UPalmMapStage::ShowLighting(ULevel* Level, bool bShow)
{
    int32 Count = 0;
    if (!Level) return 0;
    TInlineComponentArray<USceneComponent*> Parts;
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        if (APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor))
        {
            Volume->bEnabled = bShow;
            ++Count;
            continue;
        }
        if (!Actor->IsA<ADirectionalLight>() && !Actor->IsA<ASkyLight>() && !Actor->IsA<AExponentialHeightFog>() && !Actor->IsA<ASkyAtmosphere>() && !Actor->IsA<AStaticMeshActor>()) continue;
        Actor->SetActorHiddenInGame(!bShow);
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (USceneComponent* Part : Parts)
            if (Part) Part->SetVisibility(bShow, true);
        ++Count;
    }
    return Count;
}

void UPalmMapStage::NightSwitch(UWorld& World, bool bToNight)
{
    ULevel* DayLevel = Day ? Day->GetLoadedLevel() : nullptr;
    ULevel* NightLevel = Night ? Night->GetLoadedLevel() : nullptr;
    int32 Shown = 0, Gone = 0;
    if (bToNight)
    {

        bLumenPutOut = CVarPalmMapRelight.GetValueOnGameThread() == 0;
        if (GEngine && bLumenPutOut) GEngine->Exec(&World, TEXT("r.Lumen.DiffuseIndirect.Allow 0"));
        Gone = ShowLighting(DayLevel, false);
        Shown = ShowLighting(NightLevel, true);
        CVarPalmMapLightWay->Set(1, ECVF_SetByConsole);
        if (GEngine)
        {
            GEngine->Exec(&World, TEXT("r.LumenScene.SurfaceCache.Reset 1"));
            GEngine->Exec(&World, TEXT("r.Lumen.ScreenProbeGather.Temporal.ClearHistoryEveryFrame 1"));
            GEngine->Exec(&World, TEXT("r.Lumen.RadianceCache.ForceFullUpdate 1"));
            GEngine->Exec(&World, TEXT("r.Test.CameraCut 1"));
        }
        NightStep = 3;
        NightStepAt = FPlatformTime::Seconds();
    }
    else
    {

        FPalmBeachLook::NightGone(World);

        Gone = ShowLighting(NightLevel, false);
        Shown = ShowLighting(DayLevel, true);
        CVarPalmMapLightWay->Set(2, ECVF_SetByConsole);
        NightStep = 0;
    }
    bNight = bToNight;
    ++NightSwitches;
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP night=%d switch=%d shown=%d hidden=%d light_way=%d seconds=%.2f (the L key: the map's own %s level is the light now; nothing is unloaded, no file is changed)"),
        bNight ? 1 : 0, NightSwitches, Shown, Gone, bToNight ? 1 : 2, FPlatformTime::Seconds() - Began, bToNight ? TEXT("night") : TEXT("day"));
}

void UPalmMapStage::NightTick(UWorld& World)
{
    const double Now = FPlatformTime::Seconds();
    const double SinceLastTick = Now - NightLastTick;
    NightLastTick = Now;
    if (NightStep == 5)
    {

        if (++NightDarkTicks < 3) return;
        NightStep = 1;
    }
    if (NightStep == 1)
    {

        if (Night && Night->IsLevelVisible()) NightStep = 2;
        else if (ULevel* Level = Night ? Night->GetLoadedLevel() : nullptr)
        {
            ShowLighting(Level, false);
            Night->SetShouldBeVisible(true);
            NightStep = 2;
        }
    }
    if (NightStep == 2)
    {
        if (Night && Night->IsLevelVisible()) NightSwitch(World, true);
    }
    else if (NightStep == 3)
    {
        if (Now - NightStepAt < .5) return;
        if (GEngine) GEngine->Exec(&World, bLumenPutOut ? TEXT("r.Lumen.DiffuseIndirect.Allow 1") : TEXT("r.LumenScene.SurfaceCache.Reset 1"));
        NightStep = 4;
        NightStepAt = Now;
        return;
    }
    else if (NightStep == 4)
    {
        if (Now - NightStepAt < .3) return;
        if (GEngine)
        {
            GEngine->Exec(&World, TEXT("r.Test.CameraCut 0"));
            GEngine->Exec(&World, TEXT("r.Lumen.ScreenProbeGather.Temporal.ClearHistoryEveryFrame 0"));
            GEngine->Exec(&World, TEXT("r.Lumen.RadianceCache.ForceFullUpdate 0"));
            GEngine->Exec(&World, TEXT("r.LumenScene.SurfaceCache.Reset 0"));
        }
        NightStep = 6;
        NightStepAt = Now;
        NightFlow = 0;
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night settled switch=%d seconds=%.2f since_key_s=%.2f put_out=%d (Lumen is on again and its cache switches are back at 0; the picture stays black until the frames flow again)"),
            NightSwitches, Now - Began, Now - NightKeyAt, bLumenPutOut ? 1 : 0);
        return;
    }
    else if (NightStep == 6)
    {

        NightFlow = SinceLastTick < .25 ? NightFlow + 1 : 0;
        if (NightFlow < 4 && Now - NightStepAt < 8.) return;
        bNightCover = false;
        FreedAt = Now;
        NightStep = 0;
        NightQuietUntil = Ticks + NightQuietTicks;
        NightResume(World);
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night shown switch=%d seconds=%.2f black_for_s=%.2f flow_ticks=%d (the black is lifted: the night fades in)"),
            NightSwitches, Now - Began, Now - NightKeyAt, NightFlow);

        FPalmBeachLook::NightShown(World, Night ? Night->GetLoadedLevel() : nullptr, NightPath);

        return;
    }
    // Under the held picture nobody sees the wait, and giving up would leave the whole game in the wrong light.
    if ((NightStep == 1 || NightStep == 2) && NightWaited > (bHolding ? MaxHoldSeconds : 30.))
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_MAP night: the night level had not come in after %.0f s (step %d): the day stays"), Now - NightStepAt, NightStep);
        NightStep = 0;
        bNightCover = false;
        FreedAt = Now;
        NightResume(World);
    }
}

void UPalmMapStage::NightResume(UWorld& World)
{
    if (!bNightPaused) return;
    bNightPaused = false;
    APlayerController* PC = World.GetFirstPlayerController();
    const APalmController* Palm = Cast<APalmController>(PC);
    if (PC && World.IsPaused() && (!Palm || Palm->GetScreen() == EPalmScreen::Playing)) PC->SetPause(false);
}

bool UPalmMapStage::ToggleNight(const UObject* WorldContext)
{
    UPalmMapStage* Stage = StageOf(WorldContext);
    UWorld* World = Stage ? Stage->GetWorld() : nullptr;
    if (!World) return false;
    const FPalmMapRecord& Map = PalmMap::Of(World);
    if (!Map.NightLevel) return false;

    if (!Stage->bBegun || Stage->bHolding || Stage->NightStep != 0 || Stage->Ticks < Stage->NightQuietUntil || !(Stage->Day && Stage->Day->IsLevelVisible()))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night: the key is not taken now (holding=%d step=%d quiet_ticks_left=%d day_visible=%d)"),
            Stage->bHolding ? 1 : 0, Stage->NightStep, FMath::Max(Stage->NightQuietUntil - Stage->Ticks, 0), Stage->Day && Stage->Day->IsLevelVisible() ? 1 : 0);
        return false;
    }
    if (Stage->bNight)
    {
        if (UPalmWeather::Next(*World)) return true;
        if (FPalmBeachLook::GoDark(*World)) return true;
        Stage->NightKeyAt = FPlatformTime::Seconds();
        Stage->NightSwitch(*World, false);
        Stage->NightQuietUntil = Stage->Ticks + NightQuietTicks;
        return true;
    }
    return Stage->NightBegin(*World, false);
}

bool UPalmMapStage::NightBegin(UWorld& World, bool bUnderTheStartsBlack)
{
    const FPalmMapRecord& Map = PalmMap::Of(&World);
    const FString Wanted = NightLevelNow(Map);
    if (Wanted.IsEmpty()) return false;
    const double Now = FPlatformTime::Seconds();
    NightKeyAt = Now;
    if (!Night || NightPath != Wanted)
    {

        Night = nullptr;
        if (const TObjectPtr<ULevelStreamingDynamic>* Known = NightLevels.Find(Wanted)) Night = *Known;
        if (!Night)
        {
            bool bOk = false;
            if (FPackageName::DoesPackageExist(Wanted))
                Night = ULevelStreamingDynamic::LoadLevelInstance(&World, Wanted, FVector::ZeroVector, FRotator::ZeroRotator, bOk);
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP night level=%s asked=%d record=%s (loaded as a level instance at the origin in the running game, its light hidden until the switch; no file is changed)"),
                *Wanted, Night ? 1 : 0, Map.NightLevel);
            if (!Night) return false;
            Night->SetShouldBeVisible(false);
            NightLevels.Add(Wanted, Night);
        }
        NightPath = Wanted;
    }
    if (!bUnderTheStartsBlack)
    {
        bNightCover = true;
        CoverNow = 1.f;
        if (APlayerController* PC = World.GetFirstPlayerController())
            if (!World.IsPaused() && PC->SetPause(true)) bNightPaused = true;
    }
    NightStep = 5;
    NightDarkTicks = 0;
    NightStepAt = Now;
    NightLastTick = Now;
    return true;
}

bool UPalmMapStage::NightAtStart(UWorld& World)
{
    if (!bNightAtStart) return false;
    if (NightAtStartStep == 0)
    {
        if (Calm < CalmTicks - 1 || !(Day && Day->IsLevelVisible())) return false;
        if (!NightBegin(World, true))
        {
            bNightAtStart = false;
            return false;
        }
        NightAtStartStep = 1;
        ArrivedAt = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night at the start: the switch begins under the held picture seconds=%.2f"), ArrivedAt - Began);
        return true;
    }
    if (NightStep != 0)
    {
        if (CVarPalmMapFlow.GetValueOnGameThread()) Settled(World);
        return true;
    }
    bNightAtStart = false;
    LitAt = FPlatformTime::Seconds();
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP night at the start: done night=%d seconds=%.2f (the picture is freed by the start's own rule now)"), bNight ? 1 : 0, FPlatformTime::Seconds() - Began);
    return false;
}

bool UPalmMapStage::SetNight(const UObject* WorldContext, bool bNightWanted)
{
    UPalmMapStage* Stage = StageOf(WorldContext);
    UWorld* World = Stage ? Stage->GetWorld() : nullptr;
    if (!World || !PalmMap::Of(World).NightLevel)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: this map has no night level of its own: nothing done"));
        return false;
    }
    if (Stage->bHolding && Stage->NightAtStartStep == 0)
    {

        Stage->bNightAtStart = bNightWanted;
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: want=%d kept for the start (the picture is still held: the switch is made under it)"), bNightWanted ? 1 : 0);
        return true;
    }
    // With the weather on, the map's lighting level stays the light, and its hours give the day and the evening.
    if (Stage->bNight && Stage->NightStep == 0 && !Stage->bHolding)
    {
        const FPalmCityState& Sky = PalmCity::Now(World);
        const bool bDayNow = Sky.bWeather && Sky.HourName && FCString::Strcmp(Sky.HourName, TEXT("Day")) == 0;
        if (Sky.bWeather && (bDayNow != bNightWanted || UPalmWeather::Go(*World, bNightWanted ? TEXT("golden") : TEXT("day")))) return true;
    }
    if (Stage->bNight == bNightWanted && Stage->NightStep == 0)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: want=%d: the map is there already: nothing done"), bNightWanted ? 1 : 0);
        return true;
    }

    {
        const APalmController* Palm = Cast<APalmController>(World->GetFirstPlayerController());
        if (!Palm || Palm->GetScreen() != EPalmScreen::Playing)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: want=%d taken=0: the game is not playing (screen=%d of 0 title, 1 playing, 2 pause, 3 controls, 4 settings, 5 map): the L key is dead there too"),
                bNightWanted ? 1 : 0, Palm ? int32(Palm->GetScreen()) : -1);
            return false;
        }
    }

    const bool bTaken = Stage->NightStep == 0 && ToggleNight(World);
    if (bTaken && !bNightWanted && Stage->bNight) ToggleNight(World);       // the key goes through the dark; who asks for the day gets the day
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: want=%d taken=%d (as the L key)"), bNightWanted ? 1 : 0, bTaken ? 1 : 0);
    return bTaken;
}

static FAutoConsoleCommandWithWorldAndArgs GPalmMapNightCommand(TEXT("palm.Map.Night"),
    TEXT("palm.Map.Night 0|1: the day (0) or the night (1) of a map whose record has a night level, exactly as the L key switches them; nothing when the map is there already. ")
    TEXT("Sent while the picture is still held at the start, it is done under that black (as -PalmNight=1)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (Args.Num() < 1 || !World)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_MAP night console: palm.Map.Night 0|1 (now: %s)"), World ? *UPalmMapStage::NightStatus(World) : TEXT("no world"));
            return;
        }
        UPalmMapStage::SetNight(World, FCString::Atoi(*Args[0]) != 0);
    }));

bool UPalmMapStage::NightShown(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    return Stage && Stage->bBegun && Stage->bNight;
}

bool UPalmMapStage::NightAsked(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    return Stage && Stage->bBegun && (Stage->bNight || Stage->NightStep != 0);
}
bool UPalmMapStage::NightHoldsPause(const UObject* WorldContext)
{
    UPalmMapStage* Stage = StageOf(WorldContext);
    if (!Stage || !Stage->bNightCover) return false;
    Stage->bNightPaused = true;
    return true;
}

FString UPalmMapStage::NightStatus(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    if (!Stage) return TEXT("no stage");
    const FPalmMapRecord& Map = PalmMap::Of(Stage->GetWorld());
    return FString::Printf(TEXT("night_level=%s night=%d step=%d switches=%d level_asked=%d level_visible=%d light_way=%d raised=%d cover=%.2f black=%d paused_by_it=%d"),
        !Stage->NightPath.IsEmpty() ? *FPackageName::GetShortName(Stage->NightPath) : Map.NightLevel ? *FPackageName::GetShortName(NightLevelNow(Map)) : TEXT("none"), Stage->bNight ? 1 : 0, Stage->NightStep, Stage->NightSwitches,
        Stage->Night ? 1 : 0, Stage->Night && Stage->Night->IsLevelVisible() ? 1 : 0, Stage->LightWay, Stage->bRaised ? 1 : 0, Stage->CoverNow, Stage->bNightCover ? 1 : 0, Stage->bNightPaused ? 1 : 0);
}

void UPalmMapStage::FollowNightLevel(UWorld& World)
{
    const FPalmMapRecord& Map = PalmMap::Of(&World);
    if (!Map.NightLevel) return;
    if (bNightLevelSeen && CVarPalmMapNightLevel.GetValueOnGameThread().Equals(NightLevelAsked, ESearchCase::CaseSensitive)) return;
    const FString Wanted = NightLevelNow(Map);
    const FString Raw = CVarPalmMapNightLevel.GetValueOnGameThread();
    const FString Asked = Raw.TrimStartAndEnd();
    const bool bFirst = !bNightLevelSeen;
    bNightLevelSeen = true;
    NightLevelAsked = Raw;
    if (!Asked.IsEmpty() && !FPackageName::GetShortName(Wanted).Equals(Asked, ESearchCase::IgnoreCase)) return;
    const bool bNightNow = bNight || NightStep != 0;
    const FString Hold = !bNightNow ? FString(TEXT("the next switch to the night shows it"))
        : NightPath == Wanted ? FString(TEXT("it is the night that is shown now"))
        : FString::Printf(TEXT("IT TAKES HOLD AT THE NEXT SWITCH TO THE NIGHT: the night shown now stays %s until the L key or palm.Map.Night has gone to the day and back"),
            *FPackageName::GetShortName(NightPath));
    UE_LOG(LogTemp, Display, TEXT("PALM_MAP night_level wanted=%s asked=%s record=%s first=%d night=%d step=%d (%s)"),
        *FPackageName::GetShortName(Wanted), Asked.IsEmpty() ? TEXT("nothing") : *Asked, *FPackageName::GetShortName(FString(Map.NightLevel)), bFirst ? 1 : 0, bNight ? 1 : 0, NightStep, *Hold);
}

float UPalmMapStage::EffectsDay(const UObject* WorldContext)
{

    const FPalmMapRecord& Map = PalmMap::Of(WorldContext);
    if (Map.EffectsDay < 0.f || LightWayNow() != 1) return -1.f;
    const float Trial = CVarPalmMapEffectsDay.GetValueOnGameThread();
    return Trial >= 0.f ? Trial : Map.EffectsDay;
}

FString UPalmMapStage::Status(const UObject* WorldContext)
{
    const UPalmMapStage* Stage = StageOf(WorldContext);
    if (!Stage) return TEXT("no stage");
    const UWorld* World = Stage->GetWorld();
    const FPalmMapRecord& Map = PalmMap::Of(World);
    return FString::Printf(TEXT("map=%s record=%s ours=%d holding=%d cover=%.2f held_s=%.2f ticks=%d day_asked=%d day_visible=%d taken_out=%d hidden=%d levels=%d light_way=%d light_way_done=%d %s"),
        World ? *World->GetMapName() : TEXT("?"), Map.bOurs ? Map.Key : TEXT("none"), Map.bOurs ? 1 : 0, Stage->bHolding ? 1 : 0, Stage->CoverNow,
        Stage->bHolding ? FPlatformTime::Seconds() - Stage->Began : Stage->HeldSeconds, Stage->Ticks, Stage->bDayAsked ? 1 : 0,
        Stage->Day && Stage->Day->IsLevelVisible() ? 1 : 0, Stage->TakenOut, Stage->Hidden, Stage->LastLevels, Stage->LightWay, Stage->bLightWayDone ? 1 : 0,
        *FString::Printf(TEXT("exposure=%.2f..%.2f %s"), Stage->ExposureMin, Stage->ExposureMax, *Stage->LightWayLine));
}
