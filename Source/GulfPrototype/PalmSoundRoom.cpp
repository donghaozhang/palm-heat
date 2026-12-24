#include "PalmSoundRoom.h"

#include "AudioDevice.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioThread.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "PalmSound.h"
#include "PalmTone.h"
#include "PalmVehicle.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Sound/ReverbEffect.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundConcurrency.h"
#include "Sound/SoundMix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"

CSV_DEFINE_CATEGORY(PalmRoom, true);

namespace
{
TAutoConsoleVariable<int32> CVarRoom(TEXT("palm.Sound.Room"), 1, TEXT("Shots and blasts come back from the walls, streets ring, and what is far away is heard later than it is seen; 0 as before"));
TAutoConsoleVariable<int32> CVarEars(TEXT("palm.Sound.Ears"), 1, TEXT("After a blast close by it rings in the ears and the world is dull for some seconds; 0 as before"));
TAutoConsoleVariable<int32> CVarCabin(TEXT("palm.Sound.Cabin"), 1, TEXT("In a closed car the street is quieter and duller; 0 as before"));
TAutoConsoleVariable<int32> CVarSiren(TEXT("palm.Sound.Siren"), 1, TEXT("Sirens change their note as they come and go, and are dull behind houses; 0 as before"));
TAutoConsoleVariable<int32> CVarSlow(TEXT("palm.Sound.Slow"), 1, TEXT("While the time runs slowly the world sounds dull and far; 0 as before"));
TAutoConsoleVariable<int32> CVarBoom(TEXT("palm.Sound.Boom"), 1, TEXT("A low push under the recording of a blast; 0 the recording alone, as before"));
TAutoConsoleVariable<int32> CVarLimit(TEXT("palm.Sound.Limit"), 1, TEXT("Many loud sounds at once are held below the loudest the device can play; 0 as before, they are cut off there"));

constexpr double Speed = 34300.;            // of sound, in centimetres a second
constexpr double Far = 6000.;               // walls farther away give no echo
constexpr double SeenFirst = 3400.;         // beyond this one can notice that the sound comes later
constexpr float Open = 20000.f;             // hertz: nothing is taken away
enum { OpenAir, Street, Roofed, RoomNum };

// One for as long as the program runs, as the two classes it turns down.
USoundMix* Mix()
{
    static USoundMix* Made = nullptr;
    if (!Made)
    {
        Made = NewObject<USoundMix>(GetTransientPackage(), TEXT("PalmMuffled"), RF_Transient);
        Made->AddToRoot();
        Made->bApplyEQ = false;
        Made->InitialDelay = Made->FadeInTime = Made->FadeOutTime = 0.f;
        Made->Duration = -1.f;
        for (USoundClass* Class : {UPalmSound::Outside(), UPalmSound::Inside()}) Made->SoundClassEffects.AddDefaulted_GetRef().SoundClassObject = Class;
    }
    return Made;
}

// Also of no world: the sound device holds on to the last one it was given.
UReverbEffect* Room(int32 Which)
{
    struct FRoom { float Decay, Late, LateDelay, High, Early, EarlyDelay; };
    constexpr FRoom Of[RoomNum] = {{.8f, .9f, .03f, .6f, .03f, .02f}, {1.9f, 1.26f, .05f, .62f, .12f, .04f}, {1.1f, 1.3f, .015f, .7f, .2f, .012f}};
    static UReverbEffect* Made[RoomNum] = {};
    UReverbEffect*& Its = Made[Which];
    if (!Its)
    {
        Its = NewObject<UReverbEffect>(GetTransientPackage(), NAME_None, RF_Transient);
        Its->AddToRoot();
        Its->DecayTime = Of[Which].Decay;
        Its->LateGain = Of[Which].Late;
        Its->LateDelay = Of[Which].LateDelay;
        Its->DecayHFRatio = Of[Which].High;
        Its->bBypassEarlyReflections = false;
        Its->ReflectionsGain = Of[Which].Early;
        Its->ReflectionsDelay = Of[Which].EarlyDelay;
    }
    return Its;
}

// The mix is read by the thread of the sound, so it is also changed there.
void Turn(const float (&To)[4])
{
    FAudioThread::RunCommandOnAudioThread([M = Mix(), Cut = To[0], Gain = To[1], OwnCut = To[2], OwnGain = To[3]]
    {
        if (M->SoundClassEffects.Num() < 2) return;
        M->SoundClassEffects[0].LowPassFilterFrequency = Cut;
        M->SoundClassEffects[0].VolumeAdjuster = Gain;
        M->SoundClassEffects[1].LowPassFilterFrequency = OwnCut;
        M->SoundClassEffects[1].VolumeAdjuster = OwnGain;
    });
}

float Between(float From, float To, float Share) { return FMath::Exp(FMath::Lerp(FMath::Loge(From), FMath::Loge(To), Share)); }

bool Sees(const UWorld& World, const FVector& From, const FVector& To, FHitResult& Hit)
{
    return !World.LineTraceSingleByObjectType(Hit, From, To, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmSoundRoom), false));
}
}

UPalmSoundRoom* UPalmSoundRoom::Of(const UObject* World)
{
    const UWorld* const In = World ? World->GetWorld() : nullptr;
    return In ? In->GetSubsystem<UPalmSoundRoom>() : nullptr;
}

void UPalmSoundRoom::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    for (int32 I = 0; I < Ways; ++I) { Wall[I] = float(Far); WallAt[I] = FVector::ZeroVector; }
    FAudioDevice* const Device = World.GetAudioDeviceRaw();
    UPalmSound* const Sound = World.GetSubsystem<UPalmSound>();
    if (!Device || !Sound || World.GetNetMode() == NM_DedicatedServer) return;
    bOn = true;

    EchoFall = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Fall = EchoFall->Attenuation;
    Fall.bAttenuate = Fall.bSpatialize = true;
    Fall.DistanceAlgorithm = EAttenuationDistanceModel::NaturalSound;
    Fall.AttenuationShape = EAttenuationShape::Sphere;
    Fall.AttenuationShapeExtents = FVector(1500.f, 0.f, 0.f);
    Fall.FalloffDistance = 32000.f;
    Fall.bAttenuateWithLPF = true;                  // a wall gives back less of the high part
    Fall.LPFRadiusMin = 0.f;
    Fall.LPFRadiusMax = 15000.f;
    Fall.LPFFrequencyAtMin = 2600.f;
    Fall.LPFFrequencyAtMax = 700.f;
    Fall.bEnableReverbSend = false;
    EchoFew = NewObject<USoundConcurrency>(this);
    EchoFew->Concurrency.MaxCount = 5;              // of their own: an echo must not end a shot
    EchoFew->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
    EchoFew->Concurrency.VoiceStealReleaseTime = .08f;

    for (USoundClass* Class : {UPalmSound::Outside(), UPalmSound::Inside()}) Device->RegisterSoundClass(Class);
    Turn(Sent);
    Device->PushSoundMixModifier(Mix());
    Sound->Before = [Self = TWeakObjectPtr<UPalmSoundRoom>(this)](const FPalmHeard& What) { return Self.IsValid() && Self->Heard(What); };

    Booth = World.SpawnActor<AActor>();
    if (!Booth) return;
    USceneComponent* const Root = NewObject<USceneComponent>(Booth);
    Booth->SetRootComponent(Root);
    Root->RegisterComponent();
    Ring = UPalmTone::Make(Root, EPalmTone::Ring, nullptr, nullptr);       // of neither class, or it would be dulled with the rest
}

void UPalmSoundRoom::Deinitialize()
{
    UWorld* const World = GetWorld();
    if (bOn && World)
    {
        if (UPalmSound* const Sound = World->GetSubsystem<UPalmSound>()) Sound->Before = nullptr;
        if (FAudioDevice* const Device = World->GetAudioDeviceRaw())
        {
            if (bLid && Lid) UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(World, Lid);
            Turn({Open, 1.f, Open, 1.f});
            Device->PopSoundMixModifier(Mix());
            Device->DeactivateReverbEffect(TEXT("PalmRoom"));
        }
    }
    bOn = bLid = false;
    Late.Reset();
    Wails.Reset();
    Super::Deinitialize();
}

// True: it comes later, from here.
bool UPalmSoundRoom::Heard(const FPalmHeard& What)
{
    if (!bOn || (What.Reach != UPalmSound::Shot && What.Reach != UPalmSound::Blast)) return false;
    const UWorld* const World = GetWorld();
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return false;
    Ear = PC->PlayerCameraManager->GetCameraLocation();
    const double Away = FVector::Dist(Ear, What.At), Now = World->GetTimeSeconds();

    // A house that comes down is the recording of a blast, slowed down: that one does not hurt.
    const bool bBlast = What.Reach == UPalmSound::Blast && What.Volume >= .5f && What.Pitch > .6f;
    if (bBlast && CVarEars.GetValueOnGameThread() != 0)
    {
        // His own ears count while the camera is with him, those of the camera when it stands somewhere else.
        const APawn* const Me = PC->GetPawn();
        const double Close = Me && PC->GetViewTarget() == Me ? FMath::Min(Away, FVector::Dist(Me->GetActorLocation(), What.At)) : Away;
        const float Hit = float(FMath::Clamp(1. - (Close - 400.) / 1600., 0., 1.)) * (1.f - .5f * Cabin);
        if (Hit > .05f && Hit > Deaf)
        {
            Deaf = Hit;
            DeafHold = .5f;
            DeafFor = 4.5f * Hit;
            if (Dull <= 0.f) DullIn = .45f;             // the bang itself is still heard with good ears: after less, one close by was fainter than one across the street
            UE_LOG(LogTemp, Display, TEXT("PALM_EARS deaf=%.2f away=%.1f cabin=%.2f t=%.2f"), Deaf, Close / 100., Cabin, Now);
        }
    }
    const double Delay = Away > SeenFirst && CVarRoom.GetValueOnGameThread() != 0 ? FMath::Min(1., Away / Speed) : 0.;
    if (const float Near = float(FMath::Clamp(1. - Away / 16000., 0., 1.)); bBlast && Near > .05f && CVarBoom.GetValueOnGameThread() != 0)
    {
        // There is one voice for it: a fainter one does not take it from a louder one that is about to be heard or has only just begun.
        const float Loud = .5f * FMath::Min(1.f, What.Volume) * Near * FMath::Sqrt(Near);
        if (Loud >= PushLoud || (PushAt < 0. && Now + Delay > PushUntil - 3.4))
        {
            PushAt = Now + Delay;
            PushLoud = Loud;
            PushFar = float(FMath::Clamp((Away - 1500.) / 9000., 0., 1.));
        }
    }
    if (CVarRoom.GetValueOnGameThread() == 0) return false;
    if (bBlast || What.Reach == UPalmSound::Shot) Echo(What, Delay);
    if (Delay <= 0.) return false;
    FLate New;
    New.Due = Now + Delay;
    New.Sound = What.Sound;
    New.At = What.At;
    New.Volume = What.Volume;
    New.Pitch = What.Pitch;
    New.Reach = uint8(What.Reach);
    Keep(New);
    return true;
}

void UPalmSoundRoom::Keep(const FLate& New)
{
    if (Late.Num() < MostLate) { Late.Add(New); return; }
    // Full: the faintest echo goes, and if there is none, the new one is heard at once when it is no echo itself.
    int32 Least = INDEX_NONE;
    for (int32 I = 0; I < Late.Num(); ++I) if (Late[I].bEcho && (Least == INDEX_NONE || Late[I].Volume < Late[Least].Volume)) Least = I;
    if (Least != INDEX_NONE) Late[Least] = New;
    else if (!New.bEcho) { Late.RemoveAt(0); Late.Add(New); }
}

void UPalmSoundRoom::Echo(const FPalmHeard& What, double Delay)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bGun = What.Reach == UPalmSound::Shot;
    if (What.Volume < .3f || (bGun && Now - GunEchoAt < .16)) return;          // a burst would become one long noise
    const double Straight = FVector::Dist(What.At, Ear);
    const float Left = float(FMath::Clamp(1. - Straight / 30000., 0., 1.));
    if (Left < .05f) return;
    int32 Taken = 0, First = INDEX_NONE;
    double Least = 0.;
    for (int32 Which = 0; Which < (bGun ? 1 : 2); ++Which)
    {
        int32 Best = INDEX_NONE;
        double Longer = 0.;
        for (int32 I = 0; I < Ways; ++I)
        {
            // Two echoes from the same wall are one: the second comes from another side.
            const int32 Apart = First == INDEX_NONE ? Ways : FMath::Min(FMath::Abs(I - First), Ways - FMath::Abs(I - First));
            if (Apart < 2 || Wall[I] < 600.f || Wall[I] >= Far) continue;
            const double More = FVector::Dist(What.At, WallAt[I]) + FVector::Dist(WallAt[I], Ear) - Straight;
            if (More < .05 * Speed || (Best != INDEX_NONE && More >= Longer)) continue;
            Best = I;
            Longer = More;
        }
        if (Best == INDEX_NONE) break;
        First = Best;
        FLate New;
        New.Due = Now + Delay + Longer / Speed;
        New.Sound = What.Sound;
        New.At = WallAt[Best];
        New.Volume = What.Volume * Left * (bGun ? .28f : .38f);
        New.Pitch = What.Pitch * .97f;
        New.Reach = uint8(What.Reach);
        New.bEcho = true;
        Keep(New);
        if (!Taken++) Least = Longer / Speed;
    }
    if (!Taken) return;
    if (bGun) GunEchoAt = Now;
    if (Now - SaidAt < 1.) return;
    SaidAt = Now;
    UE_LOG(LogTemp, Display, TEXT("PALM_ECHO name=%s away=%.0f late=%.2f delay=%.2f walls=%d t=%.2f"), *What.Name.ToString(), Straight / 100., Delay, Least, Taken, Now);
}

// One ray in every second frame: eight around and one up.
void UPalmSoundRoom::Probe()
{
    if ((bSkip = !bSkip)) return;
    const UWorld& World = *GetWorld();
    FHitResult Hit;
    if (Ray == Ways) bRoof = !Sees(World, Ear, Ear + FVector(0., 0., 2500.), Hit);
    else
    {
        const float Turn = UE_TWO_PI * Ray / Ways;
        const FVector To = Ear + Far * FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.);
        const bool bFree = Sees(World, Ear, To, Hit);
        Wall[Ray] = bFree ? float(Far) : float(FVector::Dist(Ear, Hit.Location));
        WallAt[Ray] = bFree ? To : FVector(Hit.Location);
    }
    Ray = (Ray + 1) % (Ways + 1);
    float Sum = 0.f;
    for (const float Each : Wall) Sum += 1.f - Each / float(Far);
    Closed = Sum / Ways;
}

void UPalmSoundRoom::Reverb(float Dt)
{
    const bool bWant = CVarRoom.GetValueOnGameThread() != 0;
    const int32 Now = !bWant ? -1 : bRoof ? Roofed : Closed > (Room == Street ? .25f : .32f) ? Street : OpenAir;
    RoomFor = Now == RoomNext ? RoomFor + Dt : 0.f;
    RoomNext = Now;
    if (Now == Room || (bWant && RoomFor < 1.f)) return;
    Room = Now;
    FAudioDevice* const Device = GetWorld()->GetAudioDeviceRaw();
    if (!Device) return;
    constexpr float Loud[RoomNum] = {.08f, .28f, .38f};
    static const TCHAR* const Names[RoomNum] = {TEXT("open"), TEXT("street"), TEXT("roofed")};
    if (Room < 0) Device->DeactivateReverbEffect(TEXT("PalmRoom"));
    else Device->ActivateReverbEffect(::Room(Room), TEXT("PalmRoom"), 1.f, Loud[Room], 1.5f);
    UE_LOG(LogTemp, Display, TEXT("PALM_ROOM kind=%s closed=%.2f roof=%d"), Room < 0 ? TEXT("off") : Names[Room], Closed, bRoof ? 1 : 0);
}

void UPalmSoundRoom::Muffle(float Dt)
{
    // In a car: only while you hear with its ears, not when a camera at the roadside looks at it.
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APalmVehicle* const Car = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    bool bCar = CVarCabin.GetValueOnGameThread() != 0 && Car && Car->GetVehicleKind() == EPalmVehicleKind::Car && PC->GetViewTarget() == Car, bIn = false;
    if (bCar)
    {
        const FVector At = Car->GetActorTransform().InverseTransformPosition(Ear), Half = Car->GetHullExtentOld();
        bIn = FMath::Abs(At.X) < Half.X + 20. && FMath::Abs(At.Y) < Half.Y && FMath::Abs(At.Z) < Half.Z + 120.;
    }
    Cabin = FMath::FInterpConstantTo(Cabin, bCar ? 1.f : 0.f, Dt, 1.f / .35f);
    InCar = FMath::FInterpConstantTo(InCar, bIn ? 1.f : 0.f, Dt, 1.f / .35f);
    if (bCar != bInCarWas)
    {
        bInCarWas = bCar;
        UE_LOG(LogTemp, Display, TEXT("PALM_CABIN %d inside=%d"), bCar ? 1 : 0, bIn ? 1 : 0);
    }

    if (CVarEars.GetValueOnGameThread() == 0) Deaf = 0.f;
    else if (DeafHold > 0.f) DeafHold -= Dt;
    else if (Deaf > 0.f) Deaf = FMath::Max(0.f, Deaf - Dt / FMath::Max(.5f, DeafFor));
    // Most of the time it is nearly gone, and the end is quick.
    const float DullTo = FMath::Sqrt(Deaf);
    if (DullIn > 0.f && Deaf > 0.f) DullIn -= Dt;
    else Dull = FMath::Min(DullTo, Dull + Dt / .25f);
    // The step is one of the slowed time; this one goes by the clock on the wall.
    const float Pace = CVarSlow.GetValueOnGameThread() != 0 ? GetWorld()->GetWorldSettings()->GetEffectiveTimeDilation() : 1.f;
    Slowly = FMath::FInterpConstantTo(Slowly, FMath::Clamp((.8f - Pace) / .35f, 0.f, 1.f), Dt / FMath::Max(.05f, Pace), 1.f / .3f);
    if (Ring) Ring->Set(Deaf > 0.f ? .05f * Deaf * FMath::Sqrt(Deaf) : 0.f);

    if ((SendIn -= Dt) > 0.f) return;
    SendIn = .05f * FMath::Clamp(Pace, .05f, 1.f);
    const float To[4] = {
        Between(Between(Between(Between(Open, 6500.f, Cabin), 1500.f, InCar), 1400.f, .85f * Slowly), 450.f, Dull),
        FMath::Lerp(FMath::Lerp(FMath::Lerp(1.f, .85f, Cabin), .6f, InCar), .4f, Dull) * (1.f - .2f * Slowly),
        Between(Between(Open, 1800.f, .85f * Slowly), 700.f, Dull),
        FMath::Lerp(1.f, .5f, Dull) };
    bool bNew = false;
    for (int32 I = 0; I < 4; ++I) bNew |= FMath::Abs(To[I] - Sent[I]) > .02f * Sent[I] || (To[I] != Sent[I] && To[I] == (I % 2 ? 1.f : Open));
    if (!bNew) return;
    FMemory::Memcpy(Sent, To, sizeof(Sent));
    Turn(Sent);
}

// The engine adds up all voices and cuts off what is too much, which crackles. This looks five thousandths of a second ahead and turns down in time.
void UPalmSoundRoom::Limit()
{
    const bool bWant = CVarLimit.GetValueOnGameThread() != 0;
    if (bWant == bLid) return;
    bLid = bWant;
    if (!bWant) { if (Lid) UAudioMixerBlueprintLibrary::RemoveMasterSubmixEffect(GetWorld(), Lid); }
    else
    {
        if (!Lid)
        {
            USubmixEffectDynamicsProcessorPreset* const New = NewObject<USubmixEffectDynamicsProcessorPreset>(this);
            FSubmixEffectDynamicsProcessorSettings How;
            How.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Limiter;
            How.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
            How.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;          // both ears together, or a shot at the left would move the sea to the right
            How.ThresholdDb = -3.f;
            How.KneeBandwidthDb = 5.f;
            How.LookAheadMsec = 5.f;
            How.AttackTimeMsec = 1.5f;
            How.ReleaseTimeMsec = 160.f;
            How.bAnalogMode = false;
            New->SetSettings(How);
            Lid = New;
        }
        UAudioMixerBlueprintLibrary::AddMasterSubmixEffect(GetWorld(), Lid);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_LIMIT %d"), bLid ? 1 : 0);
}

void UPalmSoundRoom::Boom(double Now)
{
    if (PushAt >= 0. && Now >= PushAt)
    {
        PushAt = -1.;
        if (!Push && Booth) Push = UPalmTone::Make(Booth->GetRootComponent(), EPalmTone::Boom, nullptr, nullptr);
        if (!Push) return;
        PushUntil = Now + 4.4;
        Push->Set(PushLoud, PushFar);
        Push->Strike();
        UE_LOG(LogTemp, Display, TEXT("PALM_BOOM loud=%.2f far=%.2f t=%.2f"), PushLoud, PushFar, Now);
    }
    if (Push && PushUntil > 0.)
    {
        Push->Set(Now < PushUntil ? PushLoud : 0.f, PushFar);
        if (Now > PushUntil + 1.5) PushUntil = -1.;
    }
}

void UPalmSoundRoom::Sirens(float Dt)
{
    UPalmSound* const Sound = GetWorld()->GetSubsystem<UPalmSound>();
    if (!Sound || Dt <= 0.f) return;
    const bool bWant = CVarSiren.GetValueOnGameThread() != 0;
    TArray<UAudioComponent*, TInlineAllocator<8>> All;
    Sound->Sirens(All);
    Wails.RemoveAllSwap([](const FSiren& Each) { return !Each.Voice.IsValid(); });
    for (UAudioComponent* Voice : All)
        if (Voice->IsPlaying() && !Wails.ContainsByPredicate([Voice](const FSiren& Each) { return Each.Voice.Get() == Voice; }))
        {
            FSiren& New = Wails.AddDefaulted_GetRef();
            New.Voice = Voice;
            New.Base = .97f + .06f * float(GetTypeHash(Voice->GetUniqueID()) % 101) / 100.f;       // no two wail in step
        }
    if ((LookIn -= Dt) <= 0.f && !Wails.IsEmpty())
    {
        LookIn = .3f / Wails.Num();
        FSiren& One = Wails[NextLook++ % Wails.Num()];
        FHitResult Hit;
        One.bBehind = bWant && One.bHeard && !Sees(*GetWorld(), Ear, One.Voice->GetComponentLocation() + FVector(0., 0., 120.), Hit);
    }
    for (FSiren& One : Wails)
    {
        UAudioComponent* const Voice = One.Voice.Get();
        const bool bPlays = Voice->IsPlaying();
        if (!bPlays || !bWant)
        {
            if (One.bHeard) UE_LOG(LogTemp, Display, TEXT("PALM_DOPPLER lowest=%.2f highest=%.2f"), One.Lowest, One.Highest);
            One.bHeard = false;
            if (!bWant && One.bTuned)
            {
                One.bTuned = false;
                Voice->SetPitchMultiplier(One.Base);
                Voice->SetVolumeMultiplier(1.f);
                Voice->SetLowPassFilterEnabled(false);
            }
            continue;
        }
        const FVector At = Voice->GetComponentLocation();
        if (!One.bHeard) { One.bHeard = true; One.Was = At; One.Moves = FVector::ZeroVector; One.Lowest = One.Highest = 1.f; One.Clear = One.bBehind ? 0.f : 1.f; One.bTuned = false; }
        const FVector Moved = (At - One.Was) / Dt;
        One.Was = At;
        // More than eighty metres a second: it was put somewhere else.
        One.Moves = FMath::Lerp(One.Moves, Moved.SizeSquared() > FMath::Square(8000.) ? FVector::ZeroVector : Moved, FMath::Min(1.f, Dt / .12f));
        const FVector Way = At - Ear;
        // A third more than in life: the ear is used to films.
        const double Leaves = 1.3 * FVector::DotProduct(One.Moves - EarMoves, Way.GetSafeNormal()) * FMath::Min(1., Way.Size() / 300.);
        const float Tone = float(Speed / (Speed + FMath::Clamp(Leaves, -.35 * Speed, .35 * Speed)));
        One.Lowest = FMath::Min(One.Lowest, Tone);
        One.Highest = FMath::Max(One.Highest, Tone);
        if (FMath::Abs(Voice->PitchMultiplier - One.Base * Tone) > .003f) Voice->SetPitchMultiplier(One.Base * Tone);

        const float Was = One.Clear;
        One.Clear = FMath::FInterpConstantTo(One.Clear, One.bBehind ? 0.f : 1.f, Dt, 2.5f);
        if (One.bTuned && Was == One.Clear) continue;
        One.bTuned = true;
        Voice->SetLowPassFilterEnabled(One.Clear < 1.f);
        Voice->SetLowPassFilterFrequency(Between(1800.f, Open, One.Clear));
        Voice->SetVolumeMultiplier(FMath::Lerp(.65f, 1.f, One.Clear));
    }
}

void UPalmSoundRoom::Tick(float Dt)
{
    Super::Tick(Dt);
    const APlayerController* const PC = bOn ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return;
    CSV_SCOPED_TIMING_STAT(PalmRoom, Tick);
    Ear = PC->PlayerCameraManager->GetCameraLocation();
    const FVector Moved = Dt > 0.f ? (Ear - EarWas) / Dt : FVector::ZeroVector;
    const bool bCut = FVector::DistSquared(Ear, EarWas) > FMath::Square(1000.);
    EarWas = Ear;
    EarMoves = FMath::Lerp(EarMoves, bCut || Moved.SizeSquared() > FMath::Square(8000.) ? FVector::ZeroVector : Moved, FMath::Min(1.f, Dt / .12f));

    const double Now = GetWorld()->GetTimeSeconds();
    if (!Late.IsEmpty())
    {
        UPalmSound* const Sound = GetWorld()->GetSubsystem<UPalmSound>();
        for (int32 I = Late.Num() - 1; I >= 0; --I)
        {
            if (Late[I].Due > Now) continue;
            const FLate One = Late[I];
            Late.RemoveAtSwap(I);
            FPalmHeard What;
            What.Sound = One.Sound.Get();
            What.At = One.At;
            What.Volume = One.Volume;
            What.Pitch = One.Pitch;
            What.Reach = UPalmSound::EReach(One.Reach);
            if (Sound) Sound->Emit(What, One.bEcho ? EchoFall.Get() : nullptr, One.bEcho ? EchoFew.Get() : nullptr);
        }
    }
    Boom(Now);
    if (bCut) { for (float& Each : Wall) Each = float(Far); Ray = 0; }          // the walls of the place before
    if (CVarRoom.GetValueOnGameThread() != 0) Probe();
    else { bRoof = false; Closed = 0.f; }
    Limit();
    Reverb(Dt);
    Muffle(Dt);
    Sirens(Dt);
}
