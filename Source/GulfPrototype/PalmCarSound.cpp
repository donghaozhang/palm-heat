#include "PalmCarSound.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "PalmCitySound.h"
#include "PalmCityState.h"
#include "PalmRide.h"
#include "PalmRoster.h"
#include "PalmSound.h"
#include "PalmVehicle.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
TAutoConsoleVariable<int32> CVarCarSound(TEXT("palm.Car.Sound"), 1, TEXT("0 silences engines, tyres and wind, to compare the frame time"));

TAutoConsoleVariable<int32> CVarWetTyres(TEXT("palm.Car.WetTyres"), 1, TEXT("On a wet road tyres hiss, louder and brighter than on a dry one; 0 always dry, as before"));

constexpr double EarShot = 4500.;           // centimetres; nothing is left of a car farther away
constexpr double SoundSpeed = 34300.;
constexpr float OwnLevel = .26f, PassingLevel = .22f;

// The motor follows axle speed without a simulated gear change. Integer
// shaft and inverter orders make the sample join phase continuous. Only
// immutable PCM is read by the mixer, never an actor or the vehicle state.
constexpr auto ElectricLoop=TEXT("palm_ev_motor");
UAudioComponent* Inverter(AActor& Booth)
{
    auto* Voice=NewObject<UAudioComponent>(&Booth,NAME_None,RF_Transient);
    Voice->bAutoActivate=false;
    Voice->SetupAttachment(Booth.GetRootComponent());
    auto* Wave=NewObject<USoundWaveProcedural>(Voice,NAME_None,RF_Transient);
    constexpr int32 Rate=48000;
    Wave->SetSampleRate(Rate);
    Wave->NumChannels=1;
    Wave->Duration=INDEFINITELY_LOOPING_DURATION;
    Wave->bLooping=false;
    Wave->SoundClassObject=UPalmSound::Inside();
    TSharedRef<TArray<int16>,ESPMode::ThreadSafe> Loop=MakeShared<TArray<int16>,ESPMode::ThreadSafe>();
    Loop->SetNumUninitialized(Rate);
    for (int32 I=0; I<Rate; ++I)
    {
        const double P=2.*UE_DOUBLE_PI*I/Rate;
        const double Shaft=163.*P+.14*FMath::Sin(7.*P)+.049*FMath::Sin(39.*P);
        const double Drive=.46*FMath::Sin(Shaft)+.17*FMath::Sin(Shaft*2.)+.065*FMath::Sin(887.*P+.4*FMath::Sin(23.*P));
        const double Whirr=.15*FMath::Sin(81.*P+.2*FMath::Sin(5.*P))+.095*FMath::Sin(396.*P+.42*FMath::Sin(11.*P));
        (*Loop)[I]=int16((Drive+Whirr)*23200.);
    }
    Wave->OnSoundWaveProceduralUnderflow.BindLambda([Loop](USoundWaveProcedural* Target,int32 Samples)
    {
        for (int32 Left=Samples; Left>0; Left-=Loop->Num())
            Target->QueueAudio(reinterpret_cast<const uint8*>(Loop->GetData()),Loop->Num()*sizeof(int16));
    });
    Wave->QueueAudio(reinterpret_cast<const uint8*>(Loop->GetData()),Loop->Num()*sizeof(int16));
    Voice->SetSound(Wave);
    Voice->RegisterComponent();
    return Voice;
}

// A recording of an engine: the note it was made at, and what brings it to the loudness it should have beside the others.
struct FTake { const TCHAR* Name; float Hz, Gain; };
struct FEngine { TArray<FTake, TInlineAllocator<4>> Takes; float Idle, Red; bool bGears = true; };

const FEngine& EngineOf(const APalmVehicle& V, const FString& Id, float MassKg)
{
    static const FEngine Family = { { { TEXT("car_engine_idle"), 49.f, 1.25f }, { TEXT("car_engine_low"), 100.f, 1.f }, { TEXT("car_engine_mid"), 190.f, .8f },
        { TEXT("car_engine_high"), 297.f, .62f } }, 49.f, 320.f };
    static const FEngine Muscle = { { { TEXT("car_engine_idle"), 49.f, 1.25f }, { TEXT("car_engine_muscle_low"), 82.f, 1.1f },
        { TEXT("car_engine_muscle_high"), 207.f, .75f } }, 44.f, 245.f };
    static const FEngine Truck = { { { TEXT("truck_engine_low"), 42.f, 1.15f }, { TEXT("truck_engine_high"), 106.f, .85f } }, 30.f, 118.f };
    static const FEngine Bus = { { { TEXT("bus_engine_loop"), 90.f, .9f } }, 56.f, 128.f };
    static const FEngine Bike = { { { TEXT("bike_engine_low"), 64.f, 1.f }, { TEXT("bike_engine_high"), 155.f, .85f } }, 45.f, 195.f };
    static const FEngine Scooter = { { { TEXT("scooter_engine"), 110.f, .5f } }, 66.f, 170.f, false };
    static const TSet<FString> Strong = { TEXT("Cabana"), TEXT("Meteora"), TEXT("Ronin"), TEXT("Scythe"), TEXT("ThresherGT"), TEXT("VantaGT"), TEXT("Vespera") };
    if (V.GetVehicleKind() == EPalmVehicleKind::Bike) return Id == TEXT("Scooter") ? Scooter : Bike;
    if (Id == TEXT("IslandBus")) return Bus;
    return MassKg > 4000.f ? Truck : Strong.Contains(Id) ? Muscle : Family;
}

// From 0 at the lower recording to 1 at the upper one. Each is only bent halfway to the other: farther, an engine sounds like a toy.
float Between(float Lower, float Upper, float Hz)
{
    return FMath::SmoothStep(.3f, .7f, FMath::Loge(Hz / Lower) / FMath::Loge(Upper / Lower));
}

// A voice nobody hears is stopped, there are only 32; and one that has not changed is left alone.
void Set(UAudioComponent* Voice, float Volume, float Pitch)
{
    if (!Voice) return;
    const bool bHeard = Volume > .004f;
    if (bHeard && FMath::Abs(Voice->VolumeMultiplier - Volume) > .003f) Voice->SetVolumeMultiplier(Volume);
    if (bHeard && FMath::Abs(Voice->PitchMultiplier - Pitch) > .003f) Voice->SetPitchMultiplier(Pitch);
    if (bHeard == Voice->IsPlaying()) return;
    if (bHeard) Voice->Play(Voice->Sound && Voice->Sound->IsA<USoundWaveProcedural>() ? 0.f : FMath::FRandRange(0.f, .6f));
    else Voice->Stop();
}
}

// An automatic with four gears: it changes early when you roll along and late when you keep your foot down.
float UPalmCarSound::FGears::Turn(const APalmVehicle& V, bool bGears, float Dt)
{
    static constexpr float Reach[] = { .30f, .52f, .78f, 1.15f };           // the speed at the end of each gear, in parts of the top speed
    const float Speed = FMath::Abs(V.Speed) / FMath::Max(1.f, V.Road.TopSpeed), Push = FMath::Min(1.f, FMath::Abs(V.Road.Power));
    Since += Dt;
    if (!bGears) Gear = UE_ARRAY_COUNT(Reach) - 1;
    else if (Since > .45f)
    {
        const int32 Was = Gear;
        if (Gear + 1 < UE_ARRAY_COUNT(Reach) && V.Speed > 0.f && Speed > Reach[Gear] * FMath::Lerp(.56f, .88f, Push)) ++Gear;
        else if (Gear > 0 && Speed < Reach[Gear - 1] * FMath::Lerp(.40f, .62f, Push)) --Gear;
        if (Gear != Was) Since = 0.f;
    }
    // It turns with the driven wheels, the gears go by the car: wheels that spin on water let the engine race ahead, and when they stand it falls back to idling.
    const float Rolls = Speed / Reach[Gear], Spins = FMath::Min(FMath::Abs(V.Road.Tyres.Rolls[1]) / FMath::Max(1.f, V.Road.TopSpeed) / Reach[Gear], FMath::Max(Rolls, .94f));
    const float Turns = V.Road.Tyres.bOn ? FMath::Lerp(Rolls, Spins, FMath::Min(1.f, V.Road.Tyres.Loose[1] * 2.5f)) : Rolls;
    // Before the car moves, the engine already answers the pedal.
    Rev = FMath::FInterpTo(Rev, FMath::Clamp(FMath::Max(Turns, Push * (bGears ? .22f : .55f)), 0.f, 1.f), Dt, 9.f);
    return Rev;
}

void UPalmCarSound::Run(APalmVehicle& V, bool bRuns)
{
    UPalmCarSound* Self = V.GetWorld() ? V.GetWorld()->GetSubsystem<UPalmCarSound>() : nullptr;
    if (!Self || (!bRuns && Self->Car.Get() != &V)) return;
    if (bRuns)
    {
        if (Self->Car.Get()!=&V)
            for (const auto& [Name, Voice] : Self->Voices) Set(Voice,0.f,1.f);
        Self->Car=&V;
        Self->Gears=FGears();
    }
    Self->bOn = bRuns;
    UE_LOG(LogTemp, Display, TEXT("PALM_CARSOUND engine=%d car=%s first=%s"), bRuns ? 1 : 0, *V.ModelId, V.ActorHasTag(TEXT("PalmEV")) ? ElectricLoop : EngineOf(V, V.ModelId, V.Road.MassKg).Takes[0].Name);
}

void UPalmCarSound::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    Booth = World.SpawnActor<AActor>();
    if (!Booth) return;
    USceneComponent* Root = NewObject<USceneComponent>(Booth);
    Booth->SetRootComponent(Root);
    Root->RegisterComponent();
    for (FPassing& P : Others)
    {
        USceneComponent* At = NewObject<USceneComponent>(Booth);
        At->SetupAttachment(Root);
        At->RegisterComponent();
        P.At = At;
    }
}

UAudioComponent* UPalmCarSound::Own(FName Name)
{
    if (const TObjectPtr<UAudioComponent>* Found = Voices.Find(Name)) return *Found;
    UAudioComponent* Voice = !Booth ? nullptr : Name==ElectricLoop ? Inverter(*Booth) :
        UPalmSound::Loop(Booth->GetRootComponent(), Name);
    // Around you and not at the car: the camera changes its distance to it with the view you have chosen.
    if (Voice)
    {
        Voice->bAllowSpatialization = false;
        Voice->SoundClassOverride = UPalmSound::Inside();       // stays as it is when the world outside the car is muffled
    }
    return Voices.Add(Name, Voice);
}

// How much the tyres slide, 0 to 1. A rear axle that goes sideways at more than two metres a second has no grip left; an ordinary bend stays below.
float UPalmCarSound::Slide(const APalmVehicle& V)
{
    const FPalmRoadDynamics& R = V.Road;
    const float Fast = R.Velocity.Size2D();
    const bool bGround = V.RoadWheels.ContainsByPredicate([](const APalmVehicle::FRoadWheel& Wheel) { return Wheel.SupportNormal.Z > .5f; });
    // Braking with all your might squeals from some speed on, and then until the car is slow.
    bLocked = R.Tyres.Loose[0] > .5f ? Fast > 120.f : R.LongAcceleration * FMath::Sign(V.Speed) < -700.f && Fast > (bLocked ? 500.f : 1100.f);
    if (!bGround || Fast < 300.f) return bGround ? .75f * FPalmRide::Burns(V) : 0.f;
    const float Aside = FMath::Abs(float(FVector::DotProduct(R.Velocity, V.GetActorRightVector())) - R.YawRate * R.RearAxle);
    return FMath::Max3(FMath::Clamp((Aside - 220.f) / 500.f, 0.f, 1.f), R.Handbrake > .5f && Fast > 500.f ? .6f : 0.f, bLocked ? .4f : 0.f);
}

void UPalmCarSound::TuneOwn(float Dt)
{
    APalmVehicle* V = Car.Get();
    const bool bRuns = V && bOn && V->Driver && CVarCarSound.GetValueOnGameThread() != 0;
    Running = !V ? 0.f : FMath::FInterpConstantTo(Running, bRuns ? 1.f : 0.f, Dt, bRuns ? 1.6f : 6.f);         // the starter is heard first
    if (Running <= 0.f)
    {
        for (const auto& [Name, Voice] : Voices) Set(Voice, 0.f, 1.f);
        if (!bOn) Car = nullptr;
        return;
    }

    const float Kmh = V->GetSpeedKmh();
    if (V->ActorHasTag(TEXT("PalmEV")))
    {
        const float Ratio=V->ModelId==TEXT("Cybertruck") ? .83f : V->ModelId==TEXT("SU7") ? 1.065f : .966f;
        const float Load=FMath::Clamp(FMath::Abs(V->Road.Power),0.f,1.f);
        const float Motion=FMath::SmoothStep(.26f,6.f,Kmh);
        const float Fade=1.f-.56f*FMath::SmoothStep(36.f,94.f,Kmh);
        Set(Own(ElectricLoop),Running*Motion*Fade*UPalmCitySound::Lift()*(.043f+.096f*Load),
            Ratio*FMath::Clamp(.54f+.0195f*Kmh,.54f,2.56f));
    }
    else
    {
        const FEngine& E = EngineOf(*V, V->ModelId, V->Road.MassKg);
        const float Burns = FPalmRide::Burns(*V);          // held by the hand brake with the foot down: the engine howls, though the car stands
        const float Hz = FMath::Lerp(E.Idle, E.Red, FMath::Max(Gears.Turn(*V, E.bGears, Dt), .78f * Burns));
        // Louder with the foot down, and off the gas for the moment of a gear change. As much louder as the streets are now, or one drives and hears only them.
        const float Level = Running * OwnLevel * UPalmCitySound::Lift() * (Gears.Since < .16f ? .6f : FMath::Lerp(.65f, 1.f, FMath::Min(1.f, FMath::Max(Burns, FMath::Abs(V->Road.Power)))));
        for (int32 I = 0; I < E.Takes.Num(); ++I)
        {
            const FTake& T = E.Takes[I];
            float Share = 1.f;
            if (Hz < T.Hz && I > 0) Share = FMath::Sin(UE_HALF_PI * Between(E.Takes[I - 1].Hz, T.Hz, Hz));
            else if (Hz > T.Hz && I + 1 < E.Takes.Num()) Share = FMath::Cos(UE_HALF_PI * Between(T.Hz, E.Takes[I + 1].Hz, Hz));
            Set(Own(T.Name), Level * T.Gain * Share, Hz / T.Hz);
        }
    }
    Squeal = FMath::FInterpConstantTo(Squeal, Slide(*V), Dt, 8.f);
    // On water rubber does not scream: it rushes, lower and wider, for as long as the wheels stand, spin or go sideways. So does a pool under them.
    const FPalmRoadDynamics::FTyres& Tyres = V->Road.Tyres;
    const float Rain = Tyres.bOn ? Tyres.Wet * Wet : 0.f, Rush = Tyres.bOn ? FMath::Clamp(FMath::Max3(Rain * Squeal, Rain * FMath::Max(Tyres.Loose[0], Tyres.Loose[1]) * .8f, Wet > 0.f ? 1.2f * FMath::Max(Tyres.Pool[0], Tyres.Pool[1]) : 0.f), 0.f, 1.f) * FMath::Min(1.f, Kmh / 28.f) : 0.f;
    Rushes = FMath::FInterpConstantTo(Rushes, Rush, Dt, Rush > Rushes ? 9.f : 4.f);
    Set(Own(TEXT("tire_skid_loop")), Running * .35f * Squeal * (1.f - .72f * Rain), (.9f + .25f * Squeal) * (1.f - .22f * Rain));
    Set(Own(TEXT("tire_roll_loop")), Running * (.5f * FMath::Clamp(Kmh / 90.f, 0.f, 1.f) * (1.f + .5f * Wet) + .62f * Rushes), (.8f + Kmh * .004f) * (1.f + .22f * Wet) * (1.f + .3f * Rushes));
    const float Wind = FMath::Clamp((Kmh - 55.f) / 65.f, 0.f, 1.f);
    Set(Own(TEXT("wind_speed_loop")), Running * .5f * Wind * FMath::Sqrt(Wind), .85f + .3f * Wind);

    const double Now = GetWorld()->GetTimeSeconds();
    if (Squeal > .3f && SquealMost <= 0.f) { SquealAt = Now; SquealFrom = Kmh; }
    if (Squeal > .3f) SquealMost = FMath::Max(SquealMost, Squeal);
    else if (Squeal <= 0.f && SquealMost > 0.f)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_SKID car=%s most=%.2f secs=%.2f kmh=%.0f..%.0f"), *V->ModelId, SquealMost, Now - SquealAt, SquealFrom, Kmh);
        SquealMost = 0.f;
    }
}

void UPalmCarSound::Choose(const FVector& Ear)
{
    TArray<TPair<double, APalmVehicle*>, TInlineAllocator<32>> Near;
    for (const TWeakObjectPtr<APalmVehicle>& Entry : UPalmRoster::Cars(GetWorld()))
    {
        APalmVehicle* V = Entry.Get();
        const double Away = V ? FVector::DistSquared(Ear, V->GetActorLocation()) : 0.;
        if (!V || V->Driver || !V->IsRoadVehicle() || V->IsHidden() || Away > EarShot * EarShot) continue;
        if (!V->Route.IsEmpty() || V->bResponding || V->GetSpeedKmh() > 3.f) Near.Emplace(Away, V);
    }
    Near.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
    if (Near.Num() > UE_ARRAY_COUNT(Others)) Near.SetNum(UE_ARRAY_COUNT(Others));
    for (FPassing& P : Others) P.bNear = P.Car.IsValid() && Near.RemoveAll([&P](const auto& N) { return N.Value == P.Car.Get(); }) > 0;
    for (FPassing& P : Others)
    {
        if (P.Car.IsValid() || P.Gain > 0.f || Near.IsEmpty() || !P.At.IsValid()) continue;
        APalmVehicle* V = Near[0].Value;
        Near.RemoveAt(0);
        P.Car = V;
        P.bNear = true;
        P.Gears = FGears();
        const FEngine& E = EngineOf(*V, V->ModelId, V->Road.MassKg);
        const TCHAR* Name = E.Takes[E.Takes.Num() > 2 ? 1 : 0].Name;
        // An unoccupied EV coasting to a stop has tyre noise, no engine.
        if (V->ActorHasTag(TEXT("PalmEV"))) Set(P.Engine.Get(),0.f,1.f);
        else if (!P.Engine.IsValid()) P.Engine = UPalmSound::Loop(P.At.Get(), Name);
        else P.Engine->SetSound(UPalmSound::Find(this, Name));
        if (!P.Tyres.IsValid()) P.Tyres = UPalmSound::Loop(P.At.Get(), TEXT("tire_roll_loop"));
    }
}

void UPalmCarSound::TunePassing(const FVector& Ear, const FVector& EarMoves, float Dt)
{
    const bool bAudible = CVarCarSound.GetValueOnGameThread() != 0;
    if ((NextChoice -= Dt) <= 0.f) { NextChoice = .25f; Choose(Ear); }
    for (FPassing& P : Others)
    {
        APalmVehicle* V = P.Car.Get();
        P.Gain = V ? FMath::FInterpConstantTo(P.Gain, P.bNear && bAudible ? 1.f : 0.f, Dt, 5.f) : 0.f;
        if (!V || (P.Gain <= 0.f && !P.bNear))
        {
            P.Car = nullptr;
            Set(P.Engine.Get(), 0.f, 1.f);
            Set(P.Tyres.Get(), 0.f, 1.f);
            continue;
        }
        const FVector At = V->GetActorLocation();
        P.At->SetWorldLocation(At);
        const FEngine& E = EngineOf(*V, V->ModelId, V->Road.MassKg);
        const FTake& T = E.Takes[E.Takes.Num() > 2 ? 1 : 0];
        const float Hz = FMath::Lerp(E.Idle, E.Red, P.Gears.Turn(*V, E.bGears, Dt)), Kmh = V->GetSpeedKmh();
        // The tone drops as a car goes by.
        const float Tone = float(SoundSpeed / (SoundSpeed + FVector::DotProduct(V->Road.Velocity - EarMoves, (At - Ear).GetSafeNormal())));
        Set(P.Engine.Get(), V->ActorHasTag(TEXT("PalmEV")) ? 0.f : P.Gain * PassingLevel * T.Gain * FMath::Lerp(.6f, 1.f, FMath::Min(1.f, FMath::Abs(V->Road.Power))), FMath::Clamp(Hz / T.Hz, .6f, 1.7f) * Tone);
        Set(P.Tyres.Get(), P.Gain * .65f * FMath::Clamp(Kmh / 60.f, 0.f, 1.f) * (1.f + .8f * Wet), (.85f + Kmh * .004f) * Tone * (1.f + .3f * Wet));
    }
}

void UPalmCarSound::Tick(float Dt)
{
    Super::Tick(Dt);
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Booth || !PC || !PC->PlayerCameraManager) return;
    Wet = CVarWetTyres.GetValueOnGameThread() != 0 ? FMath::Clamp(PalmCity::Now(this).Wet, 0.f, 1.f) : 0.f;
    TuneOwn(Dt);
    const APawn* Me = PC->GetPawn();
    TunePassing(PC->PlayerCameraManager->GetCameraLocation(), Car.IsValid() ? Car->Road.Velocity : Me ? Me->GetVelocity() : FVector::ZeroVector, Dt);
}
