#include "PalmStreetSounds.h"

#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PalmCitySound.h"
#include "PalmCityState.h"
#include "PalmMapBeachMM.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmSettings.h"
#include "PalmSkyTraffic.h"
#include "PalmSound.h"
#include "PalmTone.h"
#include "PalmVehicle.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundConcurrency.h"

CSV_DEFINE_CATEGORY(PalmStreetSounds, true);

namespace
{
TAutoConsoleVariable<int32> CVarEvents(TEXT("palm.City.Events"), 1, TEXT("Now and then a horn, a dog, a laugh, a boat, a game on the sand; 0 none, as before"));
TAutoConsoleVariable<int32> CVarStorm(TEXT("palm.City.Storm"), 1, TEXT("Thunder after lightning, later and duller the farther it is away; 0 none, as before"));
TAutoConsoleVariable<int32> CVarAlarms(TEXT("palm.City.Alarms"), 1, TEXT("A blast sets off the alarms of parked cars, and dogs bark after shots; 0 none, as before"));

TAutoConsoleVariable<int32> CVarSkySound(TEXT("palm.City.SkySound"), 1, TEXT("The small plane over the beach and the airliners at night are heard; 0 silent, as before"));
TAutoConsoleVariable<int32> CVarFarSiren(TEXT("palm.City.FarSiren"), 1, TEXT("Now and then, mostly at night, a siren many streets away; 0 none, as before"));

constexpr double Speed = 34300.;            // of sound, in centimetres a second
constexpr double Rings = 9.;                // seconds an alarm lasts, at most

UPalmStreetSounds* Mine(const UWorld* World) { return World ? World->GetSubsystem<UPalmStreetSounds>() : nullptr; }

// The siren of a car that is really there.
bool RealSiren(UPalmSound& Sound)
{
    TArray<UAudioComponent*, TInlineAllocator<8>> All;
    Sound.Sirens(All);
    return All.ContainsByPredicate([](const UAudioComponent* Each) { return Each->IsPlaying(); });
}

FAutoConsoleCommandWithWorldAndArgs GStrike(TEXT("palm.City.Strike"), TEXT("A thunder now; the word after it: from how many metres away (800)"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmStreetSounds* const All = Mine(World);
        const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
        if (!All || !PC || !PC->PlayerCameraManager) return;
        const double Metres = Args.IsEmpty() ? 800. : FMath::Clamp(FCString::Atod(*Args[0]), 10., 9000.);
        All->Strike(PC->PlayerCameraManager->GetCameraLocation() + 100. * Metres * PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D(), 1.f);
    }));

FAutoConsoleCommandWithWorldAndArgs GEvent(TEXT("palm.City.Event"), TEXT("One sound of the street now: horn, dog, laugh, bell, bus, boat, game, alarm, siren"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateStatic([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmStreetSounds* const All = Mine(World);
        if (All && !Args.IsEmpty() && !All->Event(Args[0])) UE_LOG(LogTemp, Display, TEXT("PALM_EVENT name=%s not here, or there is no recording"), *Args[0]);
    }));
}

void UPalmStreetSounds::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bDevice = World.GetNetMode() != NM_DedicatedServer && World.GetAudioDeviceRaw() != nullptr;
    if (!bDevice) return;
    Sky = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Side = Sky->Attenuation;
    Side.bAttenuate = false;
    Side.bSpatialize = true;
    Side.StereoSpread = 3000.f;
    Side.bEnableReverbSend = false;
    Horns = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Fall = Horns->Attenuation;
    Fall.bAttenuate = Fall.bSpatialize = true;
    Fall.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
    Fall.AttenuationShape = EAttenuationShape::Sphere;
    Fall.AttenuationShapeExtents = FVector(1000.f, 0.f, 0.f);
    Fall.FalloffDistance = 14000.f;
    Fall.bAttenuateWithLPF = true;
    Fall.LPFRadiusMin = 2000.f;
    Fall.LPFRadiusMax = 10000.f;
    Fall.LPFFrequencyAtMax = 1600.f;
    Few = NewObject<USoundConcurrency>(this);
    Few->Concurrency.MaxCount = 3;
    Few->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
    Few->Concurrency.VoiceStealReleaseTime = .4f;
    Booth = World.SpawnActor<AActor>();
    if (!Booth) { bDevice = false; return; }
    USceneComponent* const Root = NewObject<USceneComponent>(Booth);
    Booth->SetRootComponent(Root);
    Root->RegisterComponent();
    NextAt = World.GetTimeSeconds() + 20.;
}

void UPalmStreetSounds::Deinitialize()
{
    bDevice = false;
    Later.Reset();
    Rolls.Reset();
    Super::Deinitialize();
}

bool UPalmStreetSounds::Has(const TCHAR* Name) const { return UPalmSound::Take(this, Name) != nullptr; }

void UPalmStreetSounds::Soon(const TCHAR* Name, const FVector& At, float Volume, float Pitch, double In)
{
    Soon(Name, At, Volume, Pitch, In, UPalmSound::ReachNum);
}

void UPalmStreetSounds::Soon(const TCHAR* Name, const FVector& At, float Volume, float Pitch, double In, UPalmSound::EReach Reach)
{
    if (Later.Num() >= 16) return;
    FSoon& New = Later.AddDefaulted_GetRef();
    New.Due = GetWorld()->GetTimeSeconds() + In;
    New.Name = Name;
    New.At = At;
    New.Volume = FMath::Min(1.f, Volume * UPalmCitySound::Lift()) * PalmSettings::Ambience();
    New.Pitch = Pitch;
    New.Reach = Reach;
}

// A place behind the camera or beside it, where nobody looks for what made the sound.
bool UPalmStreetSounds::There(double Near, double Far, FVector& Out)
{
    const double Turn = (FMath::RandBool() ? 1. : -1.) * FMath::FRandRange(75., 180.);
    Out = Ear + Look.GetSafeNormal2D().RotateAngleAxis(Turn, FVector::UpVector) * FMath::FRandRange(Near, Far);
    Out.Z = FMath::Min(Ear.Z, 300.);
    return PalmMapBeachMM::District(Out) != TEXT("ATLANTIC OCEAN");
}

void UPalmStreetSounds::Strike(const FVector& Where, float Power)
{
    if (!bDevice || CVarStorm.GetValueOnGameThread() == 0) return;
    const double Away = FVector::Dist2D(Where, Ear);
    FRoll New;
    // In life one waits three seconds for every kilometre. Here half of it, or nobody remembers the flash.
    const double Wait = FMath::Clamp(.5 * Away / Speed, .08, 4.);
    New.Due = GetWorld()->GetTimeSeconds() + Wait;
    New.Way = (Where - Ear).GetSafeNormal2D();
    if (New.Way.IsNearlyZero()) New.Way = FVector::ForwardVector;
    New.Far = float(FMath::Clamp((Away - 120000.) / 240000., 0., 1.));         // the sky strikes two to three and a half kilometres away
    New.Power = FMath::Clamp(Power, .2f, 1.5f);
    if (Rolls.Num() < 6) Rolls.Add(New);
    UE_LOG(LogTemp, Display, TEXT("PALM_THUNDER away=%.0f wait=%.2f far=%.2f"), Away / 100., Wait, New.Far);
}

void UPalmStreetSounds::Thunder(double Time)
{
    for (int32 I = Rolls.Num() - 1; I >= 0; --I)
    {
        if (Rolls[I].Due > Time) continue;
        const FRoll One = Rolls[I];
        Rolls.RemoveAtSwap(I);
        // The recordings of a near one are eight decibels louder than the one made here: both end up a little under a rifle.
        const float Loud = FMath::Lerp(Has(One.Far < .55f ? TEXT("thunder_near") : TEXT("thunder_far")) ? .7f : .95f, .45f, One.Far) * One.Power * FMath::Max(.35f, PalmSettings::Ambience());
        const TCHAR* const Name = One.Far < .55f ? TEXT("thunder_near") : TEXT("thunder_far");
        if (Has(Name))
        {
            // Play knows how far the names carry, and the sky carries farther: this goes by the ear, on the side of the flash.
            FPalmHeard What;
            What.Sound = UPalmSound::Take(this, Name);
            What.Name = Name;
            What.At = Ear + 3000. * One.Way + FVector(0., 0., 1500.);
            What.Volume = Loud;
            What.Pitch = FMath::FRandRange(.9f, 1.05f);
            What.Reach = UPalmSound::Blast;
            if (UPalmSound* const Sound = UPalmSound::Of(this)) Sound->Emit(What, Sky, Few);
        }
        else
        {
            if (!Made.IsValid()) Made = UPalmTone::Make(Booth->GetRootComponent(), EPalmTone::Thunder, nullptr, UPalmSound::Outside());
            if (!Made.IsValid()) continue;
            MadeLoud = .8f * Loud;
            MadeFar = One.Far;
            MadeUntil = Time + 13.;
            Made->Set(MadeLoud, MadeFar);
            Made->Strike();
        }
    }
    if (UPalmTone* const Tone = Made.Get(); Tone && MadeUntil > 0.)
    {
        Tone->Set(Time < MadeUntil ? MadeLoud : 0.f, MadeFar);
        if (Time > MadeUntil + 2.) MadeUntil = -1.;
    }
}

// The nearest cars that stand there with nobody in them.
void UPalmStreetSounds::Wake(const FVector& Where, double Within, int32 Most)
{
    Wake(Where, Within, Most, false);
}

void UPalmStreetSounds::Wake(const FVector& Where, double Within, int32 Most, bool bStruck)
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time - WokeAt < 4. || FVector::DistSquared(Where, Ear) > FMath::Square(16000.)) return;
    for (FAlarm& Each : Ringing)
    {
        if (Most <= 0) break;
        if (Time < Each.Until + .5) continue;
        APalmVehicle* Best = nullptr;
        double Near = FMath::Square(Within);
        for (const TWeakObjectPtr<APalmVehicle>& One : UPalmRoster::Cars(GetWorld()))
        {
            APalmVehicle* const Car = One.Get();
            if (!Car || Car->IsHidden() || Car->GetVehicleKind() != EPalmVehicleKind::Car || Car->IsInTraffic() || Car->GetDriverCharacter()) continue;
            // One that was struck is already being pushed away when this hears of it.
            if (!bStruck && Car->GetSpeedKmh() > 1.f) continue;
            const double Is = FVector::DistSquared(Car->GetActorLocation(), Where);
            // The police have no such alarm. Right beside the bang nothing is left that could ring.
            if ((!bStruck && Is < FMath::Square(450.)) || Is >= Near || Ringing[0].Car == Car || Ringing[1].Car == Car || Car->GetDisplayName().Contains(TEXT("Polic")) || Car->GetDisplayName().Contains(TEXT("SWAT"))) continue;
            Near = Is;
            Best = Car;
        }
        if (!Best) break;
        --Most;
        WokeAt = Time;
        Each.Car = Best;
        Each.From = Time + FMath::FRandRange(.35, .9);
        Each.Until = Each.From + FMath::FRandRange(.6, 1.) * Rings;
        Each.bBegun = false;
        UE_LOG(LogTemp, Display, TEXT("PALM_ALARM car=%s from_bang=%.0f away=%.0f from=%s t=%.2f"), *Best->GetName(), FMath::Sqrt(Near) / 100., FVector::Dist(Best->GetActorLocation(), Ear) / 100., Has(TEXT("car_alarm")) ? TEXT("recording") : TEXT("made"), Time);
    }
}

void UPalmStreetSounds::Alarms(double Time)
{
    for (FAlarm& Each : Ringing)
    {
        if (Each.Until <= 0.) continue;
        const APalmVehicle* const Car = Each.Car.Get();
        // Somebody got in, or it is gone: it falls silent.
        // In the film of a fight two of them ten metres away were as loud as the guns and hid the police: now they are about as loud as a siren, and less once they were noticed.
        const float Loud = FMath::Lerp(1.f, .7f, FMath::SmoothStep(2.f, 4.f, float(Time - Each.From))) * FMath::Max(.3f, PalmSettings::Ambience());
        const bool bOver = Time >= Each.Until || !Car || Car->IsHidden() || Car->GetDriverCharacter() != nullptr;
        if (!bOver && Time >= Each.From && !Each.bBegun)
        {
            Each.bBegun = true;
            // It sits on the car: when that is pushed away or driven off, so is the noise.
            if (UAudioComponent* const Voice = UPalmSound::Loop(Car->GetRootComponent(), TEXT("car_alarm")))
            {
                Voice->SetVolumeMultiplier(.21f * Loud);
                Voice->SetPitchMultiplier(&Each == &Ringing[0] ? 1.f : .93f);           // two of them never ring as one
                Voice->Play();
                Each.Voice = Voice;
            }
            else if (!Each.Tone.IsValid())
                if (USceneComponent* const At = NewObject<USceneComponent>(Booth))
                {
                    At->SetupAttachment(Booth->GetRootComponent());
                    At->RegisterComponent();
                    Each.Tone = UPalmTone::Make(At, EPalmTone::Alarm, Horns, UPalmSound::Outside());
                }
        }
        UPalmTone* const Tone = Each.Tone.Get();
        if (Tone && Car && Tone->GetAttachParent()) Tone->GetAttachParent()->SetWorldLocation(Car->GetActorLocation() + FVector(0., 0., 80.));
        if (Tone) Tone->Set(Each.bBegun && !bOver && !Each.Voice.IsValid() ? .11f * Loud : 0.f, &Each == &Ringing[0] ? 0.f : 1.f);
        if (UAudioComponent* const Voice = Each.Voice.Get(); Voice && !bOver) Voice->SetVolumeMultiplier(.21f * Loud);
        else if (Voice)
        {
            Voice->Stop();
            Voice->DestroyComponent();
            Each.Voice.Reset();
        }
        if (bOver && (!Tone || !Tone->IsPlaying())) { Each.Car.Reset(); Each.Until = 0.; }
    }
}

// A voice that is heard from the direction it is put in, as loud as it is told. Not by UPalmSound::Loop: that one would take a siren for a car that is here.
UAudioComponent* UPalmStreetSounds::Hang(USoundBase* Sound, float Priority)
{
    UAudioComponent* const New = NewObject<UAudioComponent>(Booth, NAME_None, RF_Transient);
    New->bAutoActivate = false;
    New->SetupAttachment(Booth->GetRootComponent());
    New->SetSound(Sound);
    New->AttenuationSettings = Sky;
    New->bAllowSpatialization = true;
    New->bOverridePriority = true;
    New->Priority = Priority;
    New->RegisterComponent();
    return New;
}

// A police car on its way to somebody else: it comes up behind the houses, moves along them and is gone. Never while a real one can be heard.
bool UPalmStreetSounds::FarSiren()
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (CVarFarSiren.GetValueOnGameThread() == 0 || Time < AfarUntil) return false;
    UPalmSound* const Sound = UPalmSound::Of(this);
    USoundBase* const Its = UPalmSound::Find(this, TEXT("police_siren_loop"));
    if (!Sound || !Its || RealSiren(*Sound)) return false;
    if (!Afar.IsValid()) Afar = Hang(Its, .15f);
    AfarFrom = Time;
    AfarUntil = AfarLast = Time + FMath::FRandRange(11., 17.);
    AfarTurn = FMath::FRandRange(0.f, 360.f);
    AfarBy = (FMath::RandBool() ? 1.f : -1.f) * FMath::FRandRange(35.f, 80.f);
    return true;
}

void UPalmStreetSounds::Wail(double Time)
{
    UAudioComponent* const Voice = Afar.Get();
    if (!Voice || AfarUntil <= 0.) return;
    const float Part = float((Time - AfarFrom) / FMath::Max(1., AfarUntil - AfarFrom));
    // A shot here is more important than whatever happens there.
    UPalmSound* const Sound = UPalmSound::Of(this);
    if (Part >= 1.f || PalmCity::QuietFor(this) < 1. || CVarFarSiren.GetValueOnGameThread() == 0 || (Sound && RealSiren(*Sound))) { AfarUntil = 0.; Voice->FadeOut(.4f, 0.f); return; }
    const float Swell = FMath::Sin(UE_PI * FMath::Clamp(Part, 0.f, 1.f));
    Voice->SetWorldLocation(Ear + 3000. * FVector::ForwardVector.RotateAngleAxis(AfarTurn + AfarBy * Part, FVector::UpVector));
    Voice->SetVolumeMultiplier(FMath::Max(.001f, .15f * Swell * Swell * PalmSettings::Ambience()));
    Voice->SetPitchMultiplier(FMath::Lerp(1.02f, .95f, FMath::SmoothStep(.35f, .65f, Part)));
    Voice->SetLowPassFilterEnabled(true);
    Voice->SetLowPassFilterFrequency(FMath::Lerp(700.f, 1500.f, Swell));
    if (!Voice->IsPlaying() && Part < .5f) Voice->Play(FMath::FRandRange(0.f, 2.f));
}

// The plane with the banner and the lamps of an airliner belong to another part of the program, which keeps them to itself; what can be seen of them is enough.
void UPalmStreetSounds::Overhead(double Time)
{
    const bool bWant = CVarSkySound.GetValueOnGameThread() != 0;
    if (Time - FliesAt > 2.)
    {
        FliesAt = Time;
        const UPalmSkyTraffic* const All = bWant ? GetWorld()->GetSubsystem<UPalmSkyTraffic>() : nullptr;
        static const FName Parts[] = {TEXT("PlaneRoot"), TEXT("JetSteady")};
        for (int32 I = 0; I < 2; ++I)
        {
            const FObjectPropertyBase* const Kept = All ? FindFProperty<FObjectPropertyBase>(All->GetClass(), Parts[I]) : nullptr;
            Flies[I].Seen = Kept ? Cast<USceneComponent>(Kept->GetObjectPropertyValue_InContainer(All)) : nullptr;
        }
    }
    for (int32 I = 0; I < 2; ++I)
    {
        FFlies& One = Flies[I];
        const bool bPlane = I == 0;
        const USceneComponent* const Seen = One.Seen.Get();
        // Of the plane the parts are hidden and not the frame they hang on.
        const USceneComponent* const Part = !Seen ? nullptr : !bPlane ? Seen : Seen->GetAttachChildren().IsEmpty() ? nullptr : Seen->GetAttachChildren()[0].Get();
        float Want = 0.f, Tone = 1.f, Far = 1.f;
        if (Part && Part->IsVisible())
        {
            const FVector At = Seen->GetComponentLocation(), Way = At - Ear;
            const double Away = Way.Size(), Dt = Time - One.WasAt;
            const FVector Moves = One.WasAt > 0. && Dt > 0. && Dt < .5 ? (At - One.Was) / Dt : FVector::ZeroVector;
            One.Was = At;
            One.WasAt = Time;
            // What stands still or jumps is only being built or sent off.
            if (Moves.SizeSquared() > FMath::Square(500.) && Moves.SizeSquared() < FMath::Square(20000.))
            {
                Far = float(FMath::Clamp(bPlane ? (Away - 12000.) / 36000. : (Away - 60000.) / 60000., 0., 1.));
                Want = (bPlane ? .55f : .34f) * FMath::Square(1.f - Far);
                Tone = float(Speed / (Speed + FMath::Clamp(FVector::DotProduct(Moves, Way.GetSafeNormal()), -.4 * Speed, .4 * Speed)));
            }
            if (Want > 0.f && !One.Voice.IsValid())
            {
                // The whine of a small turbine, slowed down, is what comes nearest to a propeller among the recordings.
                if (USoundBase* const Its = UPalmSound::Find(this, TEXT("heli_turbine_loop")))
                {
                    One.Voice = Hang(Its, .15f);
                    UE_LOG(LogTemp, Display, TEXT("PALM_SKYSOUND kind=%s away=%.0f from=recording t=%.1f"), bPlane ? TEXT("plane") : TEXT("jet"), Away / 100., Time);
                }
            }
            if (UAudioComponent* const Its = One.Voice.Get()) Its->SetWorldLocation(Ear + 3000. * Way.GetSafeNormal());
        }
        else One.WasAt = -1.;
        UAudioComponent* const Its = One.Voice.Get();
        if (!Its) continue;
        One.Loud = FMath::FInterpTo(One.Loud, Want, .05f, 1.5f);
        const float Loud = One.Loud * PalmSettings::Ambience();
        if (Loud < .003f) { if (Its->IsPlaying()) Its->Stop(); continue; }
        Its->SetVolumeMultiplier(Loud);
        Its->SetPitchMultiplier((bPlane ? .7f : .6f) * Tone);
        Its->SetLowPassFilterEnabled(true);
        Its->SetLowPassFilterFrequency(bPlane ? FMath::Lerp(1500.f, 450.f, Far) : FMath::Lerp(480.f, 260.f, Far));
        if (!Its->IsPlaying() && Time - One.AskedAt > 1.) { One.AskedAt = Time; Its->Play(FMath::FRandRange(0.f, 2.f)); }
    }
}

void UPalmStreetSounds::Bark(const FVector& Where, double Chance)
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time - BarkedAt < 14. || FMath::FRand() > Chance || FVector::DistSquared(Where, Ear) > FMath::Square(18000.) || !Has(TEXT("street_dog"))) return;
    FVector At;
    if (!There(2500., 4500., At)) return;
    BarkedAt = Time;
    const float Pitch = FMath::FRandRange(.88f, 1.1f);
    const double First = FMath::FRandRange(.8, 1.8);
    Soon(TEXT("street_dog"), At, .55f, Pitch, First);
    Soon(TEXT("street_dog"), At, .45f, Pitch, First + FMath::FRandRange(1.6, 2.6));
    UE_LOG(LogTemp, Display, TEXT("PALM_EVENT name=dog why=bang away=%.0f t=%.1f"), FVector::Dist(At, Ear) / 100., Time);
}

void UPalmStreetSounds::Listen()
{
    PalmCity::Since(this, Heard, [this](const FPalmEvent& E)
    {
        const bool bAlarms = CVarAlarms.GetValueOnGameThread() != 0;
        if (E.Kind == EPalmEvent::Lightning) Strike(E.Where, E.Power);
        else if (!bAlarms) return;
        else if (E.Kind == EPalmEvent::Blast) { Wake(E.Where, 3200., 2); Bark(E.Where, .8); }
        else if (E.Kind == EPalmEvent::Collapse) Wake(E.Where, 5000., 2);
        else if (E.Kind == EPalmEvent::Crash) Wake(E.Where, 700., 1, true);
        else if (E.Kind == EPalmEvent::Shot) Bark(E.Where, .12);
    });
}

bool UPalmStreetSounds::Event(const FString& What)
{
    if (!bDevice || !PalmMapBeachMM::On(this)) return false;
    const double Time = GetWorld()->GetTimeSeconds();
    const FString Zone = PalmMapBeachMM::District(Ear);
    const bool bSand = Zone == TEXT("SOUTH BEACH"), bSea = Zone == TEXT("ATLANTIC OCEAN");
    FVector At = Ear;
    if (What == TEXT("horn"))
    {
        const TCHAR* const Name = Has(TEXT("street_horn")) ? TEXT("street_horn") : TEXT("car_horn_short");
        if (bSea || !Has(Name) || !There(2500., 4500., At)) return false;
        const float Pitch = FMath::FRandRange(.93f, 1.06f);
        Soon(Name, At, .42f, Pitch, 0.);
        if (FMath::FRand() < .35f) Soon(Name, At + FVector(300., 900., 0.), .34f, Pitch * 1.07f, FMath::FRandRange(1.2, 2.4));       // another one answers
    }
    else if (What == TEXT("dog"))
    {
        if (bSea || !Has(TEXT("street_dog")) || !There(2500., 4500., At)) return false;
        Soon(TEXT("street_dog"), At, .34f, FMath::FRandRange(.88f, 1.1f), 0.);
    }
    else if (What == TEXT("bell"))
    {
        if (bSea || !Has(TEXT("street_bell")) || !There(1000., 1800., At)) return false;
        Soon(TEXT("street_bell"), At, .30f, FMath::FRandRange(.95f, 1.08f), 0.);
    }
    else if (What == TEXT("bus"))
    {
        if (bSea || bSand || !Has(TEXT("street_bus")) || !There(2500., 4000., At)) return false;
        Soon(TEXT("street_bus"), At, .5f, FMath::FRandRange(.92f, 1.02f), 0.);
    }
    else if (What == TEXT("laugh"))
    {
        // Only where people are, and from one of them.
        if (!Has(TEXT("street_laugh"))) return false;
        const APalmPed* Who = nullptr;
        int32 Num = 0;
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || Ped->IsOfficer() || Ped->GetVelocity().SizeSquared2D() > FMath::Square(200.)) continue;
            const double Is = FVector::DistSquared(Ped->GetActorLocation(), Ear);
            if (Is < FMath::Square(900.) || Is > FMath::Square(3500.)) continue;
            if (FMath::RandHelper(++Num) == 0) Who = Ped;
        }
        if (!Who || Num < 3) return false;
        At = Who->GetActorLocation() + FVector(0., 0., 60.);
        Soon(TEXT("street_laugh"), At, .40f, FMath::FRandRange(.94f, 1.05f), 0., UPalmSound::Street);
    }
    else if (What == TEXT("boat"))
    {
        // It goes by far out: heard from the side of the sea, as loud as the distance leaves it.
        if (!Has(TEXT("sea_speedboat")) || !(bSea || bSand || Zone == TEXT("OCEAN DRIVE"))) return false;
        FPalmHeard Boat;
        Boat.Sound = UPalmSound::Take(this, TEXT("sea_speedboat"));
        Boat.Name = TEXT("sea_speedboat");
        Boat.At = Ear + FVector(3000., FMath::FRandRange(-2500., 2500.), 0.);
        Boat.Volume = (bSea ? .22f : bSand ? .15f : .05f) * UPalmCitySound::Lift() * PalmSettings::Ambience();
        Boat.Pitch = FMath::FRandRange(.9f, 1.02f);
        Boat.Reach = UPalmSound::Street;
        if (UPalmSound* const Sound = UPalmSound::Of(this)) Sound->Emit(Boat, Sky, Few);
    }
    else if (What == TEXT("game"))
    {
        if (!bSand || !Has(TEXT("volleyball_hit")) || !There(2500., 4000., At)) return false;
        double In = 0.;
        const int32 Hits = 3 + FMath::RandHelper(4);
        for (int32 I = 0; I < Hits; ++I, In += FMath::FRandRange(.8, 1.5)) Soon(TEXT("volleyball_hit"), At + FVector(0., I % 2 ? 500. : -500., 0.), 1.f, FMath::FRandRange(.94f, 1.06f), In);
        Soon(TEXT("crowd_cheer"), At, .4f, 1.f, In + .3, UPalmSound::Street);
    }
    else if (What == TEXT("siren")) { if (!FarSiren()) return false; }
    else if (What == TEXT("alarm")) { WokeAt = -100.; Wake(Ear, 6000., 1); return Ringing[0].Until > Time || Ringing[1].Until > Time; }
    else return false;
    UE_LOG(LogTemp, Display, TEXT("PALM_EVENT name=%s away=%.0f zone=\"%s\" t=%.1f"), *What, FVector::Dist(At, Ear) / 100., *Zone, Time);
    return true;
}

// Every nine to twenty-five seconds something that can be here and now, and not the same thing twice.
void UPalmStreetSounds::Chance(double Time)
{
    if (Time < NextAt) return;
    NextAt = Time + FMath::FRandRange(9., 25.);
    const FPalmCityState& State = PalmCity::Now(this);
    if (CVarEvents.GetValueOnGameThread() == 0 || State.bSlow || PalmCity::QuietFor(this) < 20. || Ear.Z > 6000.) return;
    const bool bNight = PalmCity::IsNight(this), bWet = State.Rain > .4f;
    static const TCHAR* const Names[] = {TEXT("horn"), TEXT("bus"), TEXT("dog"), TEXT("laugh"), TEXT("bell"), TEXT("boat"), TEXT("game"), TEXT("siren")};
    const float Weights[] = {3.f, bNight ? 1.f : 1.6f, bNight ? 1.6f : .5f, bWet ? 0.f : bNight ? 3.f : 1.2f, bWet || bNight ? 0.f : 1.4f, bWet || bNight ? 0.f : 2.f, bWet || bNight ? 0.f : 2.5f, Time < AfarLast + 80. ? 0.f : bNight ? 1.8f : .5f};
    static_assert(UE_ARRAY_COUNT(Names) == UE_ARRAY_COUNT(Weights));
    for (int32 Try = 0; Try < 3; ++Try)
    {
        float Sum = 0.f;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Weights); ++I) if (I != Last) Sum += Weights[I];
        float At = FMath::FRand() * Sum;
        int32 Which = INDEX_NONE;
        for (int32 I = 0; I < UE_ARRAY_COUNT(Weights); ++I) if (I != Last && Weights[I] > 0.f) { Which = I; if ((At -= Weights[I]) <= 0.f) break; }
        if (Which == INDEX_NONE || !Event(Names[Which])) continue;
        Last = Which;
        return;
    }
}

void UPalmStreetSounds::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!bDevice || !Booth || (StepIn += Dt) < .05f) return;
    StepIn = 0.f;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    if (!PC || !PC->PlayerCameraManager) return;
    CSV_SCOPED_TIMING_STAT(PalmStreetSounds, Tick);
    const double Time = GetWorld()->GetTimeSeconds();
    Ear = PC->PlayerCameraManager->GetCameraLocation();
    Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
    if (Look.GetSafeNormal2D().IsNearlyZero()) Look = FVector::ForwardVector;
    Listen();
    Thunder(Time);
    Alarms(Time);
    Wail(Time);
    Overhead(Time);
    for (int32 I = Later.Num() - 1; I >= 0; --I)
        if (Later[I].Due <= Time)
        {
            const FSoon One = Later[I];
            Later.RemoveAtSwap(I);
            UPalmSound::Play(this, One.Name, One.At, One.Volume, One.Pitch, One.Reach);
        }
    if (PalmMapBeachMM::On(this)) Chance(Time);
}
