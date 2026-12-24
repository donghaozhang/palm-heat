#include "PalmStreetMusic.h"

#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PalmCitySound.h"
#include "PalmCityState.h"
#include "PalmLife.h"
#include "PalmMapBeachMM.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmSettings.h"
#include "PalmSound.h"
#include "PalmTone.h"
#include "PalmVehicle.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Sound/SoundAttenuation.h"
#include "Tasks/Task.h"

CSV_DEFINE_CATEGORY(PalmStreetMusic, true);

namespace
{
TAutoConsoleVariable<int32> CVarMusic(TEXT("palm.City.Music"), 1, TEXT("Music out of the doors of bars, shops and hotels, from the man with the guitar and from a car that goes by; 0 none, as before"));
TAutoConsoleVariable<float> CVarMusicLevel(TEXT("palm.City.MusicLevel"), 1.f, TEXT("How loud the music of the city is; 1 as made"));
TAutoConsoleVariable<int32> CVarMusicLead(TEXT("palm.City.MusicLead"), 1, TEXT("Of several pieces that are near, one is heard and the others step back; 0 all as loud as they are near, as before"));
TAutoConsoleVariable<int32> CVarMusicLong(TEXT("palm.City.MusicLong"), 1, TEXT("Read once, when the first piece is written: 1 pieces of a minute with a quiet part and two melodies, 0 half as long, as before"));
TAutoConsoleVariable<int32> CVarMusicSay(TEXT("palm.City.MusicSay"), 0, TEXT("1 writes the line PALM_MUSIC every second instead of every twenty"));

constexpr double Carries = 4400.;           // a door is not heard farther than this
constexpr int32 ActorsAFrame = 220;

// Which of the signs has music behind it, and what is played there. Neighbours never play the same.
struct FSign { const TCHAR* Name; EPalmTune Tune; };
constexpr FSign Signs[] = {
    {TEXT("Lanthorn"), EPalmTune::Lobby}, {TEXT("BarCoralA"), EPalmTune::Cafe}, {TEXT("CoralinaDoor"), EPalmTune::Lobby}, {TEXT("FiestaBurger"), EPalmTune::Neon},
    {TEXT("Regent"), EPalmTune::Cafe}, {TEXT("SeaglassDoor"), EPalmTune::Club}, {TEXT("Palmera"), EPalmTune::Latin}, {TEXT("Eventide"), EPalmTune::Neon},
    {TEXT("Laguna"), EPalmTune::Lobby}, {TEXT("MarisolA"), EPalmTune::Latin}, {TEXT("Alcazar"), EPalmTune::Club}};

// The same car has the same radio in every run.
uint32 Radio(const AActor& Car) { return FCrc::StrCrc32(*Car.GetName()); }

// Written once for as long as the program runs, by another thread. A place asks whether its piece is ready.
struct FShelf
{
    TSharedPtr<const FPalmReel, ESPMode::ThreadSafe> Reels[int32(EPalmTune::Num)];
    std::atomic<bool> bReady[int32(EPalmTune::Num)] = {};
};

const TSharedPtr<FShelf, ESPMode::ThreadSafe>& Shelf()
{
    static TSharedPtr<FShelf, ESPMode::ThreadSafe> Made;
    if (!Made)
    {
        Made = MakeShared<FShelf, ESPMode::ThreadSafe>();
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [To = Made, bLong = CVarMusicLong.GetValueOnGameThread() != 0]
        {
            for (int32 I = 0; I < int32(EPalmTune::Num); ++I)
            {
                const double From = FPlatformTime::Seconds();
                const TSharedRef<FPalmReel, ESPMode::ThreadSafe> Reel = MakeShared<FPalmReel, ESPMode::ThreadSafe>();
                PalmTunes::Write(EPalmTune(I), *Reel, bLong);
                To->Reels[I] = Reel;
                To->bReady[I].store(true, std::memory_order_release);
                UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC written name=%s seconds=%.1f kb=%d ms=%.0f"), PalmTunes::Name(EPalmTune(I)), Reel->Seconds(), Reel->Pcm.Num() / 512, 1000. * (FPlatformTime::Seconds() - From));
            }
        }, UE::Tasks::ETaskPriority::BackgroundLow);
    }
    return Made;
}
}

void UPalmStreetMusic::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bDevice = World.GetNetMode() != NM_DedicatedServer && World.GetAudioDeviceRaw() != nullptr;
}

void UPalmStreetMusic::Deinitialize()
{
    bDevice = bRuns = false;
    Found.Reset();
    Unread.Reset();
    Super::Deinitialize();
}

void UPalmStreetMusic::Begin()
{
    if (Booth) return;
    Shelf();
    Placed = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Side = Placed->Attenuation;
    Side.bAttenuate = false;
    Side.bSpatialize = true;
    Side.bEnableReverbSend = false;
    Booth = GetWorld()->SpawnActor<AActor>();
    if (!Booth) { bDevice = false; return; }
    USceneComponent* const Root = NewObject<USceneComponent>(Booth);
    Booth->SetRootComponent(Root);
    Root->RegisterComponent();
    for (FPlace& Place : Places)
    {
        USceneComponent* const At = NewObject<USceneComponent>(Booth);
        At->SetupAttachment(Root);
        At->RegisterComponent();
        Place.At = At;
        Place.Tone = UPalmTone::Make(At, EPalmTone::Music, Placed, UPalmSound::Outside());
    }
}

void UPalmStreetMusic::Quiet()
{
    for (FPlace& Place : Places)
    {
        Place.Now = Place.Want = 0.f;
        if (UPalmTone* const Tone = Place.Tone.Get()) { Tone->Set(0.f); Tone->Stop(); }
    }
    for (int32 I = 0; I < 2; ++I)
    {
        TalkNow[I] = TalkGiven[I] = 0.f;
        if (UAudioComponent* const Its = Talk[I].Get()) Its->Stop();
    }
}

void UPalmStreetMusic::ReadSigns()
{
    bRead = true;
    TArray<FString> Lines;
    if (!FFileHelper::LoadFileToStringArray(Lines, *(FPaths::ProjectConfigDir() / TEXT("DefaultPalmBeachOursSigns.ini"))))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC no list of signs: only the guitar and the cars play"));
        return;
    }
    int32 Which = INDEX_NONE;
    for (const FString& Raw : Lines)
    {
        const FString Line = Raw.TrimStartAndEnd();
        if (Line.StartsWith(TEXT("[")))
        {
            Which = INDEX_NONE;
            for (int32 I = 0; I < UE_ARRAY_COUNT(Signs); ++I) if (Line == FString::Printf(TEXT("[Sign.%s]"), Signs[I].Name)) Which = I;
        }
        else if (Which != INDEX_NONE && Line.StartsWith(TEXT("Mesh="))) Wanted.Add(FName(*Line.Mid(5).TrimStartAndEnd()), Which);
    }
}

// The map comes in hundreds of pieces, some of them a minute late. Each is looked through once, a few of its things in a frame.
void UPalmStreetMusic::LookForDoors(double Time)
{
    if (Wanted.IsEmpty()) return;
    if (Time - LevelsAt > 3.)
    {
        LevelsAt = Time;
        for (ULevel* const Level : GetWorld()->GetLevels())
        {
            if (!Level || !Level->bIsVisible) continue;
            bool bKnown = false;
            Seen.Add(Level, &bKnown);
            if (!bKnown) Unread.Add(Level);
        }
    }
    for (int32 Left = ActorsAFrame; Left > 0 && !Unread.IsEmpty();)
    {
        const ULevel* const Level = Unread[0].Get();
        if (!Level || Next >= Level->Actors.Num()) { Unread.RemoveAtSwap(0, EAllowShrinking::No); Next = 0; --Left; continue; }
        const AActor* const Actor = Level->Actors[Next++];
        --Left;
        if (!Actor || Actor == Booth) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts;
        Actor->GetComponents(Parts);
        for (const UStaticMeshComponent* const Part : Parts)
        {
            const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
            if (!Mesh) continue;
            const FName Model = Mesh->GetFName();
            for (auto It = Wanted.CreateConstKeyIterator(Model); It; ++It)
            {
                FDoor New;
                New.At = Part->Bounds.Origin;
                New.At.Z = FMath::Min(New.At.Z, 260.);          // the sign hangs over the door
                New.Tune = Signs[It.Value()].Tune;
                New.Sign = Signs[It.Value()].Name;
                if (Found.Num() >= 24 || Found.ContainsByPredicate([&New](const FDoor& Each) { return FVector::DistSquared2D(Each.At, New.At) < FMath::Square(1300.); })) continue;
                Found.Add(New);
                UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC door sign=%s plays=%s doors=%d t=%.1f"), New.Sign, PalmTunes::Name(New.Tune), Found.Num(), Time);
            }
        }
    }
}

// The two nearest doors. A voice changes its door only while it is silent, and only for one that is clearly nearer.
void UPalmStreetMusic::Doors()
{
    int32 Best[2] = {INDEX_NONE, INDEX_NONE};
    double Near[2] = {FMath::Square(Carries), FMath::Square(Carries)};
    for (int32 I = 0; I < Found.Num(); ++I)
    {
        const double Is = FVector::DistSquared(Found[I].At, Ear);
        if (Is < Near[0]) { Near[1] = Near[0]; Best[1] = Best[0]; Near[0] = Is; Best[0] = I; }
        else if (Is < Near[1]) { Near[1] = Is; Best[1] = I; }
    }
    for (int32 I = 0; I < 2; ++I)
    {
        FPlace& Mine = Places[I];
        const FPlace& Other = Places[1 - I];
        const auto Away = [this](int32 Door) { return Door == INDEX_NONE ? 1.e6 : FVector::Dist(Found[Door].At, Ear); };
        const bool bOneOfThem = Mine.Door != INDEX_NONE && (Mine.Door == Best[0] || Mine.Door == Best[1]);
        const int32 Free = Best[0] != Other.Door ? Best[0] : Best[1];
        const bool bLeave = !bOneOfThem && Free != INDEX_NONE && Free != Mine.Door && Away(Free) + 400. < Away(Mine.Door);
        if ((bLeave || Mine.Door == INDEX_NONE) && Mine.Now < .001f && Free != INDEX_NONE && Free != Other.Door)
        {
            Mine.Door = Free;
            Mine.Tune = Found[Free].Tune;
            Mine.Behind = 0.f;
            if (USceneComponent* const At = Mine.At.Get()) At->SetWorldLocation(Found[Free].At);
        }
        if (Mine.Door == INDEX_NONE) { Mine.Want = 0.f; continue; }
        const float Far = float(FMath::Clamp((Away(Mine.Door) - 600.) / (Carries - 600.), 0., 1.));
        // By day the doors are half shut and the street is loud; at night the music is out on the pavement.
        Mine.Want = bLeave ? 0.f : FMath::Lerp(.085f, .15f, Dark) * FMath::Pow(1.f - Far, 1.7f) * (1.f - .5f * Mine.Behind);
        Mine.Shade = FMath::Min(.95f, FMath::Lerp(.22f, .12f, Dark) + .35f * Far + .4f * Mine.Behind);
    }

    // Is there a house between? One look in turn.
    FPlace& One = Places[LookNext++ % 2];
    if (One.Door == INDEX_NONE || One.Want + One.Now <= 0.f) return;
    const FVector Door = Found[One.Door].At, Way = (Ear - Door).GetSafeNormal2D();
    FHitResult Hit;
    // From two metres before the wall the sign is on, or that wall would always be in the way.
    One.bBehind = GetWorld()->LineTraceSingleByObjectType(Hit, Ear, Door + 200. * Way, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmStreetMusic), false));
}

// The man with the guitar plays while he stands there, and stops when he runs or lies.
void UPalmStreetMusic::Player()
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time - ManAt > .6)
    {
        ManAt = Time;
        ACharacter* Best = nullptr;
        double Near = FMath::Square(3800.);
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->GetRole() != EPalmRole::Musician || Ped->IsHidden() || !Ped->IsAvailable() || Ped->GetVelocity().SizeSquared2D() > 900.) continue;
            // He stays with one he hears, or two of them would take turns.
            const double Is = FVector::DistSquared(Ped->GetActorLocation(), Ear) * (Man == Ped ? .5 : 1.);
            if (Is < Near) { Near = Is; Best = Each.Get(); }
        }
        if (Best) { if (Places[Strings].Now < .001f || Man == Best) Man = Best; }
        else Man.Reset();
    }
    FPlace& Mine = Places[Strings];
    const APalmPed* const Ped = Cast<APalmPed>(Man.Get());
    if (!Ped || !Ped->IsAvailable() || Ped->GetVelocity().SizeSquared2D() > 900.) { Mine.Want = 0.f; return; }
    // Between two songs he rests and is clapped for.
    FVector Stage;
    bool bPlays = true;
    if (const UPalmLife* const Life = UPalmLife::Of(GetWorld()); Life && Life->Busker(Stage, bPlays) && !bPlays && FVector::DistSquared2D(Stage, Ped->GetActorLocation()) < FMath::Square(300.)) { Mine.Want = 0.f; return; }
    const FVector At = Ped->GetActorLocation() + FVector(0., 0., 20.);
    if (USceneComponent* const Where = Mine.At.Get()) Where->SetWorldLocation(At);
    const float Far = float(FMath::Clamp((FVector::Dist(At, Ear) - 400.) / 3200., 0., 1.));
    Mine.Tune = EPalmTune::Guitar;
    Mine.Want = .17f * FMath::Pow(1.f - Far, 1.8f);
    Mine.Shade = .04f + .3f * Far;
}

// One car in six has the radio on, and one at a time is heard: mostly its bass.
void UPalmStreetMusic::Car()
{
    const double Time = GetWorld()->GetTimeSeconds();
    FPlace& Mine = Places[Passing];
    if (Time - CarAt > .5)
    {
        CarAt = Time;
        const APalmVehicle* const Its = Drives.Get();
        if (Its && (!Its->IsInTraffic() || FVector::DistSquared(Its->GetActorLocation(), Ear) > FMath::Square(5500.))) { Drives.Reset(); CarNotBefore = Time + 6.; }
        if (!Drives.IsValid() && Mine.Now < .001f && Time > CarNotBefore)
        {
            TArray<UAudioComponent*, TInlineAllocator<8>> Sirens;
            if (UPalmSound* const Sound = GetWorld()->GetSubsystem<UPalmSound>()) Sound->Sirens(Sirens);
            double Near = FMath::Square(4500.);
            for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
            {
                APalmVehicle* const One = Each.Get();
                if (!One || !One->IsInTraffic()) continue;
                const double Is = FVector::DistSquared(One->GetActorLocation(), Ear);
                if (Is >= Near || Radio(*One) % 6 != 1 || One->GetDisplayName().Contains(TEXT("Polic")) || One->GetDisplayName().Contains(TEXT("SWAT")) || Sirens.ContainsByPredicate([One](const UAudioComponent* Siren) { return Siren->GetOwner() == One; })) continue;
                Near = Is;
                Drives = One;
            }
            if (const APalmVehicle* const New = Drives.Get())
            {
                constexpr EPalmTune Plays[] = {EPalmTune::Club, EPalmTune::Neon, EPalmTune::Latin};
                Mine.Tune = Plays[(Radio(*New) / 6) % UE_ARRAY_COUNT(Plays)];
            }
        }
    }
    const APalmVehicle* const Its = Drives.Get();
    if (!Its) { Mine.Want = 0.f; return; }
    const float Far = float(FMath::Clamp((FVector::Dist(Its->GetActorLocation(), Ear) - 500.) / 4000., 0., 1.));
    Mine.Want = .13f * FMath::Square(1.f - Far);
    Mine.Shade = FMath::Min(.9f, .62f + .3f * Far);
}

// The talk of the guests, with the glasses, at the nearest door. There is only a recording of it; without one it stays away.
void UPalmStreetMusic::Guests(float Dt)
{
    if (!bTalkMade)
    {
        bTalkMade = true;
        constexpr const TCHAR* Names[] = {TEXT("amb_cafe"), TEXT("amb_terrace")};
        for (int32 I = 0; I < 2; ++I)
        {
            UAudioComponent* const Its = UPalmSound::Loop(Booth->GetRootComponent(), Names[I]);
            if (!Its) continue;
            Its->AttenuationSettings = Placed;
            Its->bAllowSpatialization = true;
            Its->bOverridePriority = true;
            Its->Priority = .2f;
            Talk[I] = Its;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC guests cafe=%d bar=%d"), Talk[0].IsValid() ? 1 : 0, Talk[1].IsValid() ? 1 : 0);
    }
    const double Time = GetWorld()->GetTimeSeconds();
    const FPlace& At = Places[DoorA].Want >= Places[DoorB].Want ? Places[DoorA] : Places[DoorB];
    // They move to another door only after they have fallen silent at this one.
    if (TalkDoor != At.Door && TalkNow[0] < .002f && TalkNow[1] < .002f)
    {
        TalkDoor = At.Door;
        if (At.Door != INDEX_NONE) for (const TWeakObjectPtr<UAudioComponent>& Each : Talk) if (Each.IsValid()) Each->SetWorldLocation(Found[At.Door].At);
    }
    // After a shot nobody talks for a while, though the music goes on.
    const FPalmCityState& State = PalmCity::Now(this);
    const float Calm = FVector::DistSquared(State.BangWhere, Ear) > FMath::Square(25000.) ? 1.f : float(FMath::Clamp((Time - State.BangAt - 14.) / 8., 0., 1.));
    for (int32 I = 0; I < 2; ++I)
    {
        UAudioComponent* const Its = Talk[I].Get();
        if (!Its) continue;
        const bool bCafe = At.Tune == EPalmTune::Cafe || At.Tune == EPalmTune::Lobby;
        const float Want = At.Door == INDEX_NONE || At.Door != TalkDoor || bCafe != (I == 0) ? 0.f : At.Want * Calm * (bCafe ? .75f : FMath::Lerp(.35f, .85f, Dark)) * (1.f - .7f * State.Rain);
        TalkNow[I] += (Want - TalkNow[I]) * (1.f - FMath::Exp(-Dt / (Calm <= 0.f ? .25f : 1.2f)));
        const float Loud = TalkNow[I] * UPalmCitySound::Lift() * PalmSettings::Ambience() * FMath::Clamp(CVarMusicLevel.GetValueOnGameThread(), 0.f, 4.f);
        if (Loud < (TalkGiven[I] > 0.f ? .0012f : .002f)) { if (TalkGiven[I] > 0.f) { TalkGiven[I] = 0.f; TalkAsked[I] = -10.; Its->Stop(); } continue; }
        if (FMath::Abs(Loud - TalkGiven[I]) > .03f * Loud) { TalkGiven[I] = Loud; Its->SetVolumeMultiplier(Loud); }
        if (!Its->IsPlaying() && Time - TalkAsked[I] > .7) { TalkAsked[I] = Time; Its->Play(FMath::FRandRange(0.f, 25.f)); }
    }
}

// Two pieces at once, each in its own key and its own time, are only noise. The one that is clearly the loudest leads and the others make room for it.
void UPalmStreetMusic::Choose(float Dt)
{
    int32 Best = INDEX_NONE;
    for (int32 I = 0; I < PlaceNum; ++I) if (Places[I].Want > 0.f && (Best == INDEX_NONE || Places[I].Want > Places[Best].Want)) Best = I;
    if (Leads == INDEX_NONE || Places[Leads].Want <= .004f || (Best != INDEX_NONE && Places[Best].Want > 1.35f * Places[Leads].Want)) Leads = Best;
    const float Room = CVarMusicLead.GetValueOnGameThread() != 0 && Leads != INDEX_NONE ? FMath::Clamp(Places[Leads].Want / .04f, 0.f, 1.f) : 0.f;
    for (int32 I = 0; I < PlaceNum; ++I) Places[I].Yields = FMath::FInterpConstantTo(Places[I].Yields, I == Leads ? 0.f : Room, Dt, .8f);
}

void UPalmStreetMusic::Voice(FPlace& Place, float Dt)
{
    UPalmTone* const Tone = Place.Tone.Get();
    if (!Tone) return;
    Place.Behind = FMath::FInterpConstantTo(Place.Behind, Place.bBehind ? 1.f : 0.f, Dt, 1.6f);
    float Want = Place.Want * (1.f - .78f * Place.Yields);
    if (Want > 0.f)
    {
        const TSharedPtr<FShelf, ESPMode::ThreadSafe>& All = Shelf();
        const int32 Which = int32(Place.Tune);
        // Another piece than the last: it has to be silent for a second first.
        if (!All->bReady[Which].load(std::memory_order_acquire) || !Tone->Load(All->Reels[Which])) Want = 0.f;
    }
    Place.Now += (Want - Place.Now) * (1.f - FMath::Exp(-Dt / .45f));
    if (Want <= 0.f && Place.Now < .0008f) Place.Now = 0.f;
    Tone->Set(Place.Now * UPalmCitySound::Lift() * PalmSettings::Ambience() * FMath::Clamp(CVarMusicLevel.GetValueOnGameThread(), 0.f, 4.f), Place.Shade);
}

void UPalmStreetMusic::Say(double Time)
{
    if (Time - SaidAt < (CVarMusicSay.GetValueOnGameThread() != 0 ? 1. : 20.)) return;
    SaidAt = Time;
    const auto Door = [this](const FPlace& Place) { return Place.Door == INDEX_NONE ? TEXT("-") : Found[Place.Door].Sign; };
    UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC doors=%d unread=%d a=%s(%s %.3f behind %.1f) b=%s(%s %.3f behind %.1f) guitar=%.3f car=%.3f(%s) guests=%.3f/%.3f night=%.2f sounding=%d ms=%.4f"),
        Found.Num(), Unread.Num(), Door(Places[DoorA]), PalmTunes::Name(Places[DoorA].Tune), Places[DoorA].Now, Places[DoorA].Behind,
        Door(Places[DoorB]), PalmTunes::Name(Places[DoorB].Tune), Places[DoorB].Now, Places[DoorB].Behind, Places[Strings].Now, Places[Passing].Now, PalmTunes::Name(Places[Passing].Tune),
        TalkNow[0], TalkNow[1], Dark, int32(Places[DoorA].Now > 0.f) + int32(Places[DoorB].Now > 0.f) + int32(Places[Strings].Now > 0.f) + int32(Places[Passing].Now > 0.f), Frames ? 1000. * Cost / Frames : 0.);
    Cost = 0.;
    Frames = 0;
}

void UPalmStreetMusic::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!bDevice) return;
    const bool bWant = CVarMusic.GetValueOnGameThread() != 0 && PalmMapBeachMM::On(this);
    if (bWant != bRuns)
    {
        bRuns = bWant;
        if (bWant) Begin(); else Quiet();
        UE_LOG(LogTemp, Display, TEXT("PALM_MUSIC %s"), bWant ? TEXT("on") : TEXT("off"));
    }
    const APlayerController* const PC = bRuns ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager || !Booth) return;
    CSV_SCOPED_TIMING_STAT(PalmStreetMusic, Tick);
    const double From = FPlatformTime::Seconds(), Time = GetWorld()->GetTimeSeconds();
    if (Began < 0.) Began = Time;
    Ear = PC->PlayerCameraManager->GetCameraLocation();
    if (!bRead) ReadSigns();
    if (Time - Began > 4.) LookForDoors(Time);

    // Cars move, so that voice is moved in every frame; the rest thinks fifteen times a second.
    if (const APalmVehicle* const Its = Drives.Get()) if (USceneComponent* const At = Places[Passing].At.Get()) At->SetWorldLocation(Its->GetActorLocation());
    if ((StepIn += Dt) >= 1.f / 15.f)
    {
        const float Step = FMath::Min(StepIn, .25f);
        StepIn = 0.f;
        Dark = PalmCity::Dark(this);
        switch (Slot)
        {
        case 0: Doors(); break;
        case 1: Player(); break;
        default: Car(); break;
        }
        Slot = (Slot + 1) % 3;
        Choose(Step);
        for (FPlace& Place : Places) Voice(Place, Step);
        Guests(Step);
    }
    Cost += FPlatformTime::Seconds() - From;
    ++Frames;
    Say(Time);
}
