#include "PalmSound.h"
#include "PalmCityState.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundWave.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmSound, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarRecorded(TEXT("palm.Sound.Recorded"), 1, TEXT("Horns, breaking glass and screams from real recordings where there are any; 0 the made ones, as before"));
TAutoConsoleVariable<int32> CVarStarts(TEXT("palm.Sound.Starts"), 1, TEXT("1 = a crash, a crunch and breaking glass begin with the bang itself and not with the breath before it; 0 = from the start of the recording, as before"));
TAutoConsoleVariable<int32> CVarFlat(TEXT("palm.Sound.Flat"), 0, TEXT("1 plays the sounds of the world equally loud everywhere, as before"));

// Seconds before the thing itself is heard. One take of a light crash has its bang after a whole second: by then the car has long stopped.
float StartOf(const USoundBase& Sound)
{
    static const TMap<FName, float> Starts = { { TEXT("car_crash_heavy"), .02f }, { TEXT("car_crash_light_2"), .85f }, { TEXT("metal_crunch_2"), .4f }, { TEXT("glass_break_2"), .1f } };
    const float* const Known = CVarStarts.GetValueOnGameThread() != 0 ? Starts.Find(Sound.GetFName()) : nullptr;
    return Known ? *Known : 0.f;
}

// Full: as loud as at the source up to here, in centimetres. The camera follows five to seven metres behind, so your own sounds lie inside.
// Fade: how much further it is until nothing is left. Most: so many at a time, then the farthest one stops.
struct FCarry { float Full, Fade; int32 Most; };
constexpr FCarry Carry[] = { { 900.f, 2600.f, 10 }, { 900.f, 5000.f, 8 }, { 300.f, 6500.f, 12 }, { 1200.f, 12000.f, 10 }, { 1500.f, 32000.f, 10 },
    { 2500.f, 60000.f, 6 } };

const TCHAR* const Often[] = {
    TEXT("explosion_small"),
    TEXT("pistol_shot"), TEXT("pistol_reload"), TEXT("smg_shot"), TEXT("smg_reload"), TEXT("shotgun_shot"), TEXT("shotgun_reload"),
    TEXT("rifle_shot"), TEXT("rifle_reload"), TEXT("revolver_shot"), TEXT("revolver_reload"), TEXT("rocket_launch"), TEXT("grenade_throw"),
    TEXT("shot_tail"), TEXT("shell_drop"), TEXT("shotgun_pump"), TEXT("dry_fire"), TEXT("weapon_switch"), TEXT("ricochet"), TEXT("impact_concrete"),
    TEXT("impact_asphalt"), TEXT("impact_sand"), TEXT("impact_wood"), TEXT("impact_metal"), TEXT("impact_glass"), TEXT("impact_water"), TEXT("impact_flesh"),
    TEXT("glass_break"), TEXT("metal_crunch"), TEXT("car_crash_light"), TEXT("car_crash_heavy"), TEXT("ped_scream_m"), TEXT("ped_scream_f"),
    TEXT("ped_panic"), TEXT("ped_death"), TEXT("swat_shout"), TEXT("jump_land"), TEXT("mag_drop"), TEXT("shotgun_shell_insert"),
    TEXT("footstep_asphalt"), TEXT("footstep_grass"), TEXT("footstep_wood"), TEXT("footstep_metal"), TEXT("footstep_water"), TEXT("punch_swing"),
    TEXT("amb_ocean_waves"), TEXT("amb_beach_crowd"), TEXT("amb_seagulls"), TEXT("amb_palm_wind"), TEXT("amb_city_traffic"), TEXT("amb_park"),
    TEXT("amb_marina"), TEXT("amb_pier_fair"), TEXT("amb_alley_hum"), TEXT("amb_rain"), TEXT("amb_rain_roof"), TEXT("amb_crickets"),
    TEXT("explosion_big"), TEXT("body_fall"), TEXT("punch_hit"), TEXT("pain_m"), TEXT("pain_f"), TEXT("greet_m"), TEXT("greet_f"), TEXT("insult_m"), TEXT("insult_f"),
    TEXT("hero_taunt"), TEXT("cop_shout"), TEXT("pickup"), TEXT("cash"), TEXT("chute_open"), TEXT("splash_big"),
    TEXT("footstep_concrete"), TEXT("footstep_sand"), TEXT("car_horn_short"), TEXT("car_door_open"), TEXT("car_door_close"), TEXT("car_start"),
    TEXT("car_engine_idle"), TEXT("car_engine_low"), TEXT("car_engine_mid"), TEXT("car_engine_high"), TEXT("car_engine_muscle_low"),
    TEXT("car_engine_muscle_high"), TEXT("truck_engine_low"), TEXT("tire_roll_loop"), TEXT("tire_skid_loop"), TEXT("wind_speed_loop"),
    TEXT("bike_engine_low"), TEXT("bike_engine_high"), TEXT("scooter_engine"), TEXT("bus_engine_loop"), TEXT("boat_engine_loop"),
    TEXT("jetski_engine_loop"), TEXT("heli_start"), TEXT("heli_rotor_loop"), TEXT("heli_turbine_loop"), TEXT("heli_alarm"), TEXT("police_siren_loop"), TEXT("car_scrape"),
    TEXT("amb_surf"), TEXT("amb_surf_b"), TEXT("amb_gulls"), TEXT("amb_street"), TEXT("amb_street_far"), TEXT("amb_terrace"), TEXT("amb_cafe"),
    TEXT("thunder_near"), TEXT("thunder_far"), TEXT("street_horn"), TEXT("street_dog"), TEXT("street_bell"), TEXT("street_bus"), TEXT("street_laugh"),
    TEXT("sea_speedboat"), TEXT("car_alarm"), TEXT("car_horn_short_real"), TEXT("glass_break_real"), TEXT("ped_scream_f_real"),
    TEXT("volleyball_hit"), TEXT("crowd_cheer") };
}

UPalmSound* UPalmSound::Of(const UObject* World)
{
    const UWorld* In = GEngine ? GEngine->GetWorldFromContextObject(World, EGetWorldErrorMode::ReturnNull) : nullptr;
    return In ? In->GetSubsystem<UPalmSound>() : nullptr;
}

UPalmSound::EReach UPalmSound::ReachOf(const FString& Name)
{
    const auto Is = [&Name](std::initializer_list<const TCHAR*> Words)
    {
        for (const TCHAR* Word : Words) if (Name.StartsWith(Word)) return true;
        return false;
    };
    if (Is({ TEXT("explosion") })) return Blast;
    if (Name.Contains(TEXT("_shot")) || Is({ TEXT("rocket_launch"), TEXT("shot_tail"), TEXT("police_siren") })) return Shot;
    if (Is({ TEXT("car_door"), TEXT("car_start"), TEXT("pain_"), TEXT("greet_"), TEXT("insult_"), TEXT("ped_"), TEXT("hero_"), TEXT("cop_"), TEXT("swat_"),
        TEXT("crowd_"), TEXT("body_fall"), TEXT("splash_"), TEXT("chute_"), TEXT("ricochet"), TEXT("impact_"), TEXT("glass_"), TEXT("street_laugh"), TEXT("street_bell") })) return Voice;
    if (Name.Contains(TEXT("_engine")) || Is({ TEXT("tire_") })) return Passing;
    if (Is({ TEXT("car_"), TEXT("heli_"), TEXT("bus_"), TEXT("boat_"), TEXT("bike_"), TEXT("truck_"), TEXT("jetski_"), TEXT("scooter_"),
        TEXT("metal_crunch"), TEXT("air_brake"), TEXT("street_"), TEXT("volleyball_") })) return Street;
    return Near;
}

TArray<FSoftObjectPath> UPalmSound::Recordings(const FString& Name)
{
    // The second folder holds the city's own recordings. It may be missing: then those names are silent, or somebody makes the sound himself.
    TArray<FSoftObjectPath> Out;
    for (const TCHAR* const Folder : { TEXT("/Game/PalmHeat/Audio/"), TEXT("/Game/PalmNightSound/") })
    {
        for (int32 N = 1;; ++N)
        {
            const FString Id = N == 1 ? Name : FString::Printf(TEXT("%s_%d"), *Name, N);
            const FString Package = Folder + Id;
            if (!FPackageName::DoesPackageExist(Package)) break;
            Out.Emplace(Package + TEXT(".") + Id);
        }
        if (!Out.IsEmpty()) break;
    }
    return Out;
}

UPalmSound::FTakes& UPalmSound::Takes(FName Name)
{
    // These three had been made by a program and one could hear it.
    static const FName Better[][2] = { { TEXT("car_horn_short"), TEXT("car_horn_short_real") }, { TEXT("glass_break"), TEXT("glass_break_real") }, { TEXT("ped_scream_f"), TEXT("ped_scream_f_real") } };
    if (CVarRecorded.GetValueOnGameThread() != 0)
        for (const FName (&Each)[2] : Better)
            if (Name == Each[0])
                if (FTakes& Real = Takes(Each[1]); !Real.Sounds.IsEmpty()) return Real;
    if (FTakes* Found = Known.Find(Name)) return *Found;
    FTakes& New = Known.Add(Name);
    const FString Id = Name.ToString();
    New.Reach = ReachOf(Id);
    New.bGun = Id.Contains(TEXT("_shot"));
    for (const FSoftObjectPath& Path : Recordings(Id))
        if (USoundBase* Sound = Cast<USoundBase>(Path.TryLoad()))
        {
            Sound->SoundClassObject = Outside();
            New.Sounds.Add(Sound);
            Kept.Add(Sound);
        }
    return New;
}

// One of each for as long as the program runs. They belong to no world: a recording that stays in memory would hold on to the world before.
static USoundClass* MakeClass(const TCHAR* Name)
{
    USoundClass* Made = NewObject<USoundClass>(GetTransientPackage(), Name, RF_Transient);
    Made->AddToRoot();
    return Made;
}

USoundClass* UPalmSound::Outside()
{
    static USoundClass* const Made = MakeClass(TEXT("PalmOutside"));
    return Made;
}

USoundClass* UPalmSound::Inside()
{
    static USoundClass* const Made = MakeClass(TEXT("PalmInside"));
    return Made;
}

void UPalmSound::Sirens(TArray<UAudioComponent*, TInlineAllocator<8>>& Out)
{
    Wailing.RemoveAllSwap([](const TWeakObjectPtr<UAudioComponent>& Each) { return !Each.IsValid(); });
    for (const TWeakObjectPtr<UAudioComponent>& Each : Wailing) Out.Add(Each.Get());
}

USoundBase* UPalmSound::Find(const UObject* World, FName Name)
{
    UPalmSound* Self = Name.IsNone() ? nullptr : Of(World);
    if (!Self) return nullptr;
    const FTakes& Its = Self->Takes(Name);
    USoundBase* First = Its.Sounds.IsEmpty() ? nullptr : Its.Sounds[0];
    // The recordings are cut to be repeated but do not say so: played again each time they end, an engine would fall silent every two seconds.
    if (USoundWave* Wave = Cast<USoundWave>(First)) Wave->bLooping = true;
    return First;
}

USoundBase* UPalmSound::Take(const UObject* World, FName Name)
{
    UPalmSound* Self = Name.IsNone() ? nullptr : Of(World);
    if (!Self) return nullptr;
    const FTakes& Its = Self->Takes(Name);
    return Its.Sounds.IsEmpty() ? nullptr : Its.Sounds[FMath::RandHelper(Its.Sounds.Num())];
}

UAudioComponent* UPalmSound::Loop(USceneComponent* On, FName Name)
{
    USoundBase* Sound = On && On->GetOwner() ? Find(On, Name) : nullptr;
    if (!Sound) return nullptr;
    UPalmSound* Self = Of(On);
    UAudioComponent* Voice = NewObject<UAudioComponent>(On->GetOwner(), NAME_None, RF_Transient);
    Voice->bAutoActivate = false;
    Voice->SetupAttachment(On);
    Voice->SetSound(Sound);
    if (CVarFlat.GetValueOnGameThread() == 0) Voice->AttenuationSettings = Self->Falloff[Self->Takes(Name).Reach];
    Voice->RegisterComponent();
    if (Name.ToString().StartsWith(TEXT("police_siren"))) Self->Wailing.Add(Voice);
    return Voice;
}

void UPalmSound::Play(const UObject* World, FName Name, const FVector& At, float Volume, float Pitch)
{
    Play(World, Name, At, Volume, Pitch, ReachNum);
}

void UPalmSound::Play(const UObject* World, FName Name, const FVector& At, float Volume, float Pitch, EReach Reach)
{
    UPalmSound* Self = Name.IsNone() ? nullptr : Of(World);
    if (!Self) return;
    FTakes& Its = Self->Takes(Name);
    // Every shot of the hero and of the police comes by here, and only here. It is told also where there is nothing to hear it with.
    if (Its.bGun) PalmCity::Happened(World, EPalmEvent::Shot, At, 1.f, const_cast<AActor*>(Cast<AActor>(World)));
    const int32 Num = Its.Sounds.Num();
    if (!Num) return;
    Its.Last = Num == 1 ? 0 : Its.Last < 0 ? FMath::RandHelper(Num) : (Its.Last + 1 + FMath::RandHelper(Num - 1)) % Num;
    FPalmHeard Heard;
    Heard.Sound = Its.Sounds[Its.Last];
    Heard.Name = Name;
    Heard.At = At;
    // In films of the street a rocket twenty metres away was no louder than a pistol at half of that. A house that comes down is the same recording, slowed down, and loud enough.
    static const FName Big(TEXT("explosion_big"));
    Heard.Volume = Name == Big && Pitch > .6f ? 1.4f * Volume : Volume;
    Heard.Pitch = Pitch;
    Heard.Reach = Reach == ReachNum ? Its.Reach : Reach;
    if (Self->Before && CVarFlat.GetValueOnGameThread() == 0 && Self->Before(Heard)) return;
    Self->Emit(Heard);
}

void UPalmSound::Emit(const FPalmHeard& What, USoundAttenuation* Fall, USoundConcurrency* Few)
{
    if (!What.Sound || What.Reach >= ReachNum) return;
    const bool bFlat = CVarFlat.GetValueOnGameThread() != 0;
    UGameplayStatics::PlaySoundAtLocation(this, What.Sound, What.At, What.Volume, What.Pitch, StartOf(*What.Sound), bFlat ? nullptr : Fall ? Fall : Falloff[What.Reach].Get(),
        bFlat ? nullptr : Few ? Few : Limit[What.Reach].Get());
}

void UPalmSound::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    static_assert(UE_ARRAY_COUNT(Carry) == ReachNum);
    for (const FCarry& C : Carry)
    {
        FSoundAttenuationSettings& Fall = Falloff.Add_GetRef(NewObject<USoundAttenuation>(this))->Attenuation;
        Fall.bAttenuate = Fall.bSpatialize = true;
        Fall.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
        Fall.AttenuationShape = EAttenuationShape::Sphere;
        Fall.AttenuationShapeExtents = FVector(C.Full, 0.f, 0.f);
        Fall.FalloffDistance = C.Fade;
        Fall.bAttenuateWithLPF = true;                                  // far away only the low part is left
        Fall.LPFRadiusMin = C.Full * 2.f;
        Fall.LPFRadiusMax = C.Full + C.Fade * .7f;
        Fall.LPFFrequencyAtMax = 1600.f;

        FSoundConcurrencySettings& Few = Limit.Add_GetRef(NewObject<USoundConcurrency>(this))->Concurrency;
        Few.MaxCount = C.Most;
        Few.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenOldest;
        Few.VoiceStealReleaseTime = .08f;
    }
    Limit[Voice]->Concurrency.MaxCount += 8;        // bullets strike among the voices, and a burst of fire alone has eight strikes sounding at once
}

void UPalmSound::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    if (World.GetNetMode() == NM_DedicatedServer) return;
    if (FAudioDeviceHandle Device = World.GetAudioDevice())
        for (USoundClass* Class : { Outside(), Inside() }) Device->RegisterSoundClass(Class);
    TArray<FSoftObjectPath> Paths;
    for (const TCHAR* Name : Often) Paths.Append(Recordings(Name));
    Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths), FStreamableDelegate::CreateWeakLambda(this, [this, Began = FPlatformTime::Seconds()]
    {
        for (const TCHAR* Name : Often)
            for (USoundBase* Sound : Takes(Name).Sounds) UGameplayStatics::PrimeSound(Sound);
        UE_LOG(LogPalmSound, Display, TEXT("PALM_SOUND ready: %d names, %d recordings, %.0f ms after the start"), Known.Num(), Kept.Num(), 1000. * (FPlatformTime::Seconds() - Began));
        Loading.Reset();
    }));
}

void UPalmSound::Deinitialize()
{
    if (Loading) Loading->CancelHandle();
    Loading.Reset();
    Before = nullptr;
    Known.Reset();
    Super::Deinitialize();
}
