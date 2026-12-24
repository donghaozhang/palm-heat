#include "PalmCitySound.h"

#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "PalmCityState.h"
#include "PalmMapBeachMM.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmSettings.h"
#include "PalmSound.h"
#include "PalmSoundRoom.h"
#include "PalmTone.h"
#include "PalmVehicle.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "Sound/SoundAttenuation.h"

CSV_DEFINE_CATEGORY(PalmCitySound, true);

namespace
{
TAutoConsoleVariable<int32> CVarCity(TEXT("palm.City.Sound"), 1, TEXT("The sound of the city around the camera: surf, traffic, people, gulls, palms, crickets, rain; 0 the two loops as before"));
TAutoConsoleVariable<float> CVarLevel(TEXT("palm.City.Level"), 1.f, TEXT("How loud the sound of the city is; 1 as made"));
TAutoConsoleVariable<int32> CVarLively(TEXT("palm.City.Lively"), 1, TEXT("Streets, people, leaves and the far surf loud enough to be noticed between two shots; 0 fainter, as before"));
TAutoConsoleVariable<float> CVarRain(TEXT("palm.City.Rain"), -1.f, TEXT("0 to 1: this much rain is heard, to try it; -1 as much as falls"));
TAutoConsoleVariable<int32> CVarRecorded(TEXT("palm.City.Recorded"), 1, TEXT("Long recordings of surf, gulls, streets and people where there are any; 0 the short loops as before"));
TAutoConsoleVariable<int32> CVarSay(TEXT("palm.City.Say"), 0, TEXT("1 writes the line PALM_CITY every second instead of every twenty"));

constexpr double Reach = 52000., RowGap = 2000., SearchTo = 64000.;     // of the search for the water: along the coast, and from the middle of the map out to sea
constexpr double SeaLevel = -500.;
constexpr float Loudest = .42f, LoudestLively = .56f;                                         // all together, however much there is to hear

struct FTree { double X, Y, Z; float Scale; };
const FTree Trees[] = {
#define PALM_PALMS_KIND(Mesh, Rings, Placed, Top)
#define PALM_PALMS_RING(Mesh, H, X, Y, Reach, Hidden, ...)
#define PALM_PALMS_AT(Mesh, X, Y, Z, Yaw, Scale, Tilt) {X, Y, Z, Scale},
#include "PalmMapBeach_Palms.inl"
#undef PALM_PALMS_KIND
#undef PALM_PALMS_RING
#undef PALM_PALMS_AT
    {0., 0., 0., 0.f}};
constexpr int32 TreeNum = UE_ARRAY_COUNT(Trees) - 1;

struct FKnee { float At, Is; };
float Curve(TConstArrayView<FKnee> Knees, float At)
{
    if (At <= Knees[0].At) return Knees[0].Is;
    for (int32 I = 1; I < Knees.Num(); ++I)
        if (At < Knees[I].At) return FMath::Lerp(Knees[I - 1].Is, Knees[I].Is, (At - Knees[I - 1].At) / (Knees[I].At - Knees[I - 1].At));
    return Knees.Last().Is;
}

float Wave(double Time, double Seconds, double From = 0.) { return float(FMath::Sin(UE_DOUBLE_TWO_PI * (Time / Seconds + From))); }
}

float UPalmCitySound::Lift() { return CVarLively.GetValueOnGameThread() != 0 ? 1.5f : 1.f; }

void UPalmCitySound::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bDevice = World.GetNetMode() != NM_DedicatedServer && World.GetAudioDeviceRaw() != nullptr;
    if (!bDevice) return;
    Placed = NewObject<USoundAttenuation>(this);
    FSoundAttenuationSettings& Side = Placed->Attenuation;
    Side.bAttenuate = false;
    Side.bSpatialize = true;
    Side.StereoSpread = 3000.f;
    Side.bEnableReverbSend = false;
    Booth = World.SpawnActor<AActor>();
    if (!Booth) { bDevice = false; return; }
    USceneComponent* const Root = NewObject<USceneComponent>(Booth);
    Booth->SetRootComponent(Root);
    Root->RegisterComponent();
}

void UPalmCitySound::Deinitialize()
{
    if (bRuns) Run(false);
    bDevice = false;
    Super::Deinitialize();
}

void UPalmCitySound::Run(bool bRun)
{
    bRuns = bRun;
    // The controller asks this map for a district to choose its two loops by: without an answer it lets them fade.
    if (IConsoleVariable* const Loops = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.BeachMap.Sound")))
    {
        if (bRun) SoundBefore = Loops->GetInt();
        Loops->Set(bRun ? 0 : SoundBefore, ECVF_SetByConsole);
    }
    if (!bRun)
        for (FBed& Bed : Beds)
        {
            if (UAudioComponent* const Voice = Bed.Voice.Get()) Voice->Stop();
            if (UPalmTone* const Tone = Bed.Tone.Get()) { Tone->Set(0.f); Tone->Stop(); }
            Bed.Now = Bed.Want = Bed.Given = 0.f;
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_CITY %s trees=%d"), bRun ? TEXT("on") : TEXT("off"), TreeNum);
}

void UPalmCitySound::Forget(EBed Which)
{
    FBed& Bed = Beds[Which];
    if (UAudioComponent* const Voice = Bed.Voice.Get()) { Voice->Stop(); Voice->DestroyComponent(); }
    Bed.Voice.Reset();
    Bed.Given = 0.f;
    Bed.GivenCut = 20000.f;
    Bed.AskedAt = -10.;
    Bed.bMade = false;
}

void UPalmCitySound::Make(EBed Which)
{
    struct FRow { const TCHAR* Name; float Pitch; bool bPlaced; const TCHAR* Long = nullptr; };
    static constexpr FRow Rows[BedNum] = {
        {TEXT("amb_ocean_waves"), 1.f, true, TEXT("amb_surf")}, {TEXT("amb_ocean_waves"), .83f, true, TEXT("amb_surf_b")},
        {TEXT("amb_city_traffic"), 1.f, false, TEXT("amb_street")}, {TEXT("amb_city_traffic"), .6f, false, TEXT("amb_street_far")},
        {TEXT("amb_alley_hum"), 1.f, false}, {TEXT("amb_park"), 1.f, false}, {TEXT("amb_beach_crowd"), 1.f, true}, {TEXT("amb_seagulls"), 1.f, true, TEXT("amb_gulls")},
        {TEXT("amb_palm_wind"), 1.f, true}, {TEXT("amb_palm_wind"), .88f, true}, {TEXT("amb_rain"), 1.f, false}, {TEXT("amb_rain_roof"), 1.f, false},
        {TEXT("amb_crickets"), 1.f, true}, {TEXT("amb_beach_crowd"), 1.f, true, TEXT("amb_terrace")}};
    FBed& Bed = Beds[Which];
    const FRow& Row = Rows[Which];
    Bed.bMade = true;
    USceneComponent* On = Booth->GetRootComponent();
    if (Row.bPlaced)
    {
        USceneComponent* const At = Bed.At.IsValid() ? Bed.At.Get() : NewObject<USceneComponent>(Booth);
        if (!At->IsRegistered()) { At->SetupAttachment(On); At->RegisterComponent(); }
        Bed.At = On = At;
    }
    // The rain on the roof is heard inside; everything else is dulled by the windows.
    const bool bRain = Which == RainOpen || Which == RainRoof;
    UAudioComponent* Voice = Row.Long && CVarRecorded.GetValueOnGameThread() != 0 ? UPalmSound::Loop(On, Row.Long) : nullptr;
    Bed.bRecorded = Voice != nullptr;
    Bed.Long = Bed.bRecorded ? 30.f : 6.f;
    if (!Voice) Voice = UPalmSound::Loop(On, Row.Name);
    if (Voice)
    {
        Voice->AttenuationSettings = Row.bPlaced ? Placed.Get() : nullptr;
        Voice->bAllowSpatialization = Row.bPlaced;
        Voice->bOverridePriority = true;
        Voice->Priority = .2f;                          // a shot goes before the surf
        if (bRain) Voice->SoundClassOverride = UPalmSound::Inside();
        Voice->SetPitchMultiplier(Bed.bRecorded ? 1.f : Row.Pitch);
        Bed.Voice = Voice;
    }
    else if (Which == RainOpen) Bed.Tone = UPalmTone::Make(On, EPalmTone::Rain, nullptr, UPalmSound::Inside());
    else if (Which == Bugs) Bed.Tone = UPalmTone::Make(On, EPalmTone::Crickets, Placed, UPalmSound::Outside());
    UE_LOG(LogTemp, Display, TEXT("PALM_CITY voice name=%s from=%s"), Bed.bRecorded ? Row.Long : Row.Name, Bed.Voice.IsValid() ? TEXT("recording") : Bed.Tone.IsValid() ? TEXT("made") : TEXT("nowhere"));
}

void UPalmCitySound::Tune(EBed Which, double Time)
{
    FBed& Bed = Beds[Which];
    const float Step = float(FMath::Clamp(Time - Bed.TunedAt, 0., .5));
    Bed.TunedAt = Time;
    Bed.Now += (Bed.Want - Bed.Now) * (1.f - FMath::Exp(-Step / FMath::Max(.05f, Bed.Slow)));
    if (Bed.Want <= 0.f && Bed.Now < .0008f) Bed.Now = 0.f;
    if (!Bed.bMade) { if (Bed.Now <= 0.f) return; Make(Which); }
    const float Loud = Bed.Now * Bed.Gain * Master;
    if (UPalmTone* const Tone = Bed.Tone.Get()) { Tone->Set(Loud, Bed.Shade); return; }
    UAudioComponent* const Voice = Bed.Voice.Get();
    if (!Voice) return;
    // There are only so many voices: one that nobody hears is given back.
    if (Loud < (Bed.Given > 0.f ? .0012f : .002f)) { if (Bed.Given > 0.f) { Bed.Given = 0.f; Bed.AskedAt = -10.; Voice->Stop(); } return; }
    if (FMath::Abs(Loud - Bed.Given) > .03f * Loud) { Bed.Given = Loud; Voice->SetVolumeMultiplier(Loud); }
    // The engine may have given the voice to something louder: ask again, but not in every frame.
    // It begins without a filter each time, whatever it was told before.
    if (!Voice->IsPlaying() && Time - Bed.AskedAt > .7) { Bed.AskedAt = Time; Bed.GivenCut = 20000.f; Voice->Play(FMath::FRandRange(0.f, Bed.Long)); }
    if (FMath::Abs(Bed.Cut - Bed.GivenCut) > .04f * Bed.GivenCut)
    {
        Bed.GivenCut = Bed.Cut;
        Voice->SetLowPassFilterEnabled(Bed.Cut < 19000.f);
        Voice->SetLowPassFilterFrequency(Bed.Cut);
    }
}

// One row in a frame, until the whole coast is known: a second after the start.
void UPalmCitySound::Survey()
{
    const double Y = -Reach + Shore.Num() * RowGap;
    const auto bWet = [Y](double X) { return PalmMapBeachMM::District(FVector(X, Y, 0.)) == TEXT("ATLANTIC OCEAN"); };
    double Dry = 0., Wet = SearchTo;
    if (!bWet(Wet) || bWet(Dry)) { Shore.Add(-1.f); return; }
    for (int32 I = 0; I < 9; ++I) { const double Middle = .5 * (Dry + Wet); (bWet(Middle) ? Wet : Dry) = Middle; }
    Shore.Add(float(Wet));
}

double UPalmCitySound::ShoreAt(double Y) const
{
    if (Shore.IsEmpty()) return -1.;
    const double Row = FMath::Clamp((Y + Reach) / RowGap, 0., double(Shore.Num() - 1));
    const int32 One = int32(Row), Two = FMath::Min(One + 1, Shore.Num() - 1);
    return Shore[One] < 0.f || Shore[Two] < 0.f ? -1. : FMath::Lerp(double(Shore[One]), double(Shore[Two]), Row - One);
}

void UPalmCitySound::Water(double Time)
{
    Zone = PalmMapBeachMM::District(Ear);
    const double Edge = ShoreAt(Ear.Y);
    const double Over = FMath::Max(0., Ear.Z - SeaLevel);
    Low = float(FMath::Clamp(1. - (Over - 3500.) / 16000., .12, 1.));       // from high above the streets are far away
    Away = Edge < 0. ? 1.e6 : FMath::Sqrt(FMath::Square(Ear.X > Edge ? .5 * (Ear.X - Edge) : Edge - Ear.X) + FMath::Square(FMath::Max(0., Over - 400.))) / 100.;
    constexpr FKnee Loud[] = {{0.f, .46f}, {25.f, .40f}, {80.f, .22f}, {180.f, .09f}, {350.f, .028f}, {600.f, 0.f}};
    constexpr FKnee Bright[] = {{40.f, 20000.f}, {80.f, 6000.f}, {180.f, 2200.f}, {350.f, 900.f}};
    for (const EBed Which : {SurfA, SurfB})
    {
        FBed& Bed = Beds[Which];
        const bool bFirst = Which == SurfA;
        Bed.Want = .75f * Curve(Loud, float(Away)) * (1.f + .25f * (bFirst ? Wave(Time, 9.) : Wave(Time, 13., .4)));
        Bed.Cut = Curve(Bright, float(Away));
        if (Edge < 0. || !Bed.At.IsValid()) continue;
        const double Y = Ear.Y + (bFirst ? -6000. : 6000.), X = ShoreAt(Y);
        Bed.At->SetWorldLocation(FVector(X < 0. ? Edge : X, Y, SeaLevel + 50.));
    }
}

void UPalmCitySound::Cars()
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time - CarsAt > .5)
    {
        CarsAt = Time;
        Driving = 0;
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
            if (const APalmVehicle* const Car = Each.Get(); Car && !Car->IsHidden() && Car->GetSpeedKmh() > 5.f && FVector::DistSquared2D(Car->GetActorLocation(), Ear) < FMath::Square(12000.)) ++Driving;
    }
    Busy = .5f + .5f * FMath::Min(1.f, Driving / 10.f);
    const bool bSand = Zone == TEXT("SOUTH BEACH") || Zone.Contains(TEXT("PARK")), bSea = Zone == TEXT("ATLANTIC OCEAN");
    // On the sand the street grows fainter toward the water.
    const float Near = float(FMath::Clamp((Away - 130.) / 200., 0., 1.));
    float Loud = Zone == TEXT("COLLINS AVENUE") ? .30f : Zone == TEXT("BACK ALLEY") ? .10f : bSea ? .015f : bSand && Away < 1.e5 ? FMath::Lerp(.03f, .17f, Near) : Zone == TEXT("OCEAN DRIVE") ? .20f : .22f;
    Loud *= Busy * FMath::Lerp(1.f, .6f, Dark) * Low;
    Beds[Traffic].Want = Loud;
    Beds[Traffic].Cut = bSea ? 1500.f : bSand && Away < 1.e5 ? FMath::Lerp(1800.f, 9000.f, Near) : Zone == TEXT("BACK ALLEY") ? 2500.f : 20000.f;
    Beds[Hum].Want = FMath::Lerp(.05f, .08f, Dark) * FMath::Max(.4f, Low);
    Beds[Hum].Cut = Beds[Hum].bRecorded ? 1100.f : 500.f;
    Beds[Alley].Want = Zone == TEXT("BACK ALLEY") ? .28f * Low : 0.f;
    Beds[Park].Want = Zone.Contains(TEXT("PARK")) ? .24f * Low * FMath::Lerp(1.f, .3f, Dark) : 0.f;
}

void UPalmCitySound::People()
{
    const double Time = GetWorld()->GetTimeSeconds();
    if (Time - FolkAt > .5)
    {
        FolkAt = Time;
        Around = 0;
        FVector Sum = FVector::ZeroVector;
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
        {
            const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
            if (!Ped || Ped->IsHidden() || !Ped->IsAvailable() || FVector::DistSquared(Ped->GetActorLocation(), Ear) > FMath::Square(4500.)) continue;
            Sum += Ped->GetActorLocation();
            ++Around;
        }
        if (Around) Folk = Sum / Around;
    }
    FBed& Bed = Beds[Crowd];
    FBed& Street = Beds[Walkers];
    const float Many = .20f * FMath::Clamp((Around - 2) / 13.f, 0.f, 1.f) * Calm * (1.f - .8f * Rain) * Low;
    // Children in the water belong to the beach; in the streets people talk and laugh, most of all in the evening.
    const bool bStreet = bLong && !(Zone == TEXT("SOUTH BEACH") || Zone == TEXT("ATLANTIC OCEAN") || Zone.Contains(TEXT("PARK")));
    Bed.Want = bStreet ? 0.f : Many * FMath::Lerp(1.f, .35f, Dark);
    Street.Want = bStreet ? Many * FMath::Lerp(.8f, 1.f, Dark) : 0.f;
    Bed.Slow = Street.Slow = Calm <= 0.f ? .3f : 1.5f;
    // Many around you are on every side; put to one side they would jump as you turn between them.
    if (Around)
        for (const FBed* const Each : {&Bed, &Street})
            if (Each->At.IsValid()) Each->At->SetWorldLocation(FMath::VInterpTo(Each->At->GetComponentLocation(), Folk, .1f, 2.f));
}

void UPalmCitySound::Birds(double Time)
{
    FBed& Bed = Beds[Gulls];
    const bool bStartled = Time < StartledTill;
    const float Day = FMath::Clamp(1.f - 1.6f * Dark, 0.f, 1.f) * FMath::Clamp(1.f - 2.5f * Rain, 0.f, 1.f);
    Bed.Want = .16f * float(FMath::Clamp(1. - (Away - 60.) / 190., 0., 1.)) * Day * (bStartled ? 2.f : Calm);
    Bed.Slow = bStartled ? .15f : Calm <= 0.f ? .3f : 2.5f;
    if (const double Edge = ShoreAt(Ear.Y); Edge > 0. && Bed.At.IsValid())
        Bed.At->SetWorldLocation(FVector(Edge + 1500. * Wave(Time, 41.), Ear.Y + 5000. * Wave(Time, 67., .25), SeaLevel + 2500.));
}

void UPalmCitySound::Leaves(double Time)
{
    // The nearest three. A voice changes to another tree only while it is silent.
    int32 Best[3] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
    double Near[3] = {1.e12, 1.e12, 1.e12};
    const auto From = [this](int32 I, double Up) { const FTree& T = Trees[I]; return FVector::DistSquared(Ear, FVector(T.X, T.Y, T.Z + Up * T.Scale)); };
    for (int32 I = 0; I < TreeNum; ++I)
    {
        const double Is = From(I, 700.);
        for (int32 K = 0; K < 3; ++K)
            if (Is < Near[K])
            {
                for (int32 M = 2; M > K; --M) { Near[M] = Near[M - 1]; Best[M] = Best[M - 1]; }
                Near[K] = Is;
                Best[K] = I;
                break;
            }
    }
    const float Wind = (.72f + .28f * Wave(Time, 17.) * Wave(Time, 7.3, .2)) * (1.f + .7f * Rain);
    for (const EBed Which : {PalmA, PalmB})
    {
        FBed& Bed = Beds[Which];
        const int32 Other = Beds[Which == PalmA ? PalmB : PalmA].Tree;
        if (Bed.Now < .004f || Bed.Tree == INDEX_NONE)
        {
            Bed.Tree = INDEX_NONE;
            for (const int32 Each : Best) if (Each != INDEX_NONE && Each != Other) { Bed.Tree = Each; break; }
        }
        Bed.Slow = .8f;
        Bed.Want = Bed.Tree == INDEX_NONE ? 0.f : .15f * Wind * float(FMath::Clamp(1.2 - FMath::Sqrt(From(Bed.Tree, 700.)) / 2330., 0., 1.));
        if (Bed.Tree != INDEX_NONE && Bed.At.IsValid()) Bed.At->SetWorldLocation(FVector(Trees[Bed.Tree].X, Trees[Bed.Tree].Y, Trees[Bed.Tree].Z + 700. * Trees[Bed.Tree].Scale));
    }

    FBed& Bed = Beds[Bugs];
    if ((Bed.Now < .002f || Bed.Tree == INDEX_NONE) && Best[0] != INDEX_NONE) Bed.Tree = Best[0];
    Bed.Slow = Calm <= 0.f ? .3f : 2.f;
    if (Bed.Tree == INDEX_NONE) return;
    const bool bGreen = Zone.Contains(TEXT("PARK"));
    Bed.Want = (bGreen ? .07f : .035f) * FMath::Clamp(2.f * Dark - 1.f, 0.f, 1.f) * Calm * (1.f - Rain) * float(FMath::Clamp(1.1 - FMath::Sqrt(From(Bed.Tree, 100.)) / 5500., 0., 1.));
    if (Bed.At.IsValid()) Bed.At->SetWorldLocation(FVector(Trees[Bed.Tree].X, Trees[Bed.Tree].Y, Trees[Bed.Tree].Z + 100.));
}

// What is true for all of them, and how loud they may be together.
void UPalmCitySound::Weigh(double Time)
{
    const FPalmCityState& State = PalmCity::Now(this);
    Dark = PalmCity::Dark(this);
    const float Asked = CVarRain.GetValueOnGameThread();
    Rain = FMath::Clamp(Asked >= 0.f ? Asked : State.Rain, 0.f, 1.f);

    if (State.BangAt != BangSeen)
    {
        BangSeen = State.BangAt;
        // What happens many streets away does not silence these.
        if (Time - BangSeen < 2. && FVector::DistSquared(State.BangWhere, Ear) < FMath::Square(25000.))
        {
            if (Calm > .9f) StartledTill = Time + 1.2;
            HushAt = BangSeen;
        }
    }
    const double Quiet = Time - HushAt;
    Calm = float(FMath::Clamp((Quiet - 12.) / 8., 0., 1.));

    const UPalmSoundRoom* const Room = UPalmSoundRoom::Of(this);
    const float Roof = FMath::Max(Room ? Room->Covered() : 0.f, State.bRoof ? 1.f : 0.f);
    const float Pour = Rain > .01f ? .34f * FMath::Pow(Rain, .7f) : 0.f;
    FBed& Down = Beds[RainOpen];
    const bool bRecorded = Down.Voice.IsValid();
    Down.Shade = Roof;
    Down.Want = Pour * (bRecorded ? 1.f - .8f * Roof : FMath::Lerp(1.f, .7f, Roof));
    Down.Slow = .5f;
    Beds[RainRoof].Want = bRecorded ? .8f * Pour * Roof : 0.f;
    Beds[RainRoof].Slow = .5f;

    float Sum = 0.f;
    // Recorded in a film of the evening street all this was twenty-five decibels under a pistol, and a player heard an empty town. The water nearby and the rain were right.
    const bool bLively = CVarLively.GetValueOnGameThread() != 0;
    for (int32 I = 0; I < BedNum; ++I)
    {
        const bool bWater = I == SurfA || I == SurfB, bAsIs = I == RainOpen || I == RainRoof || I == Bugs;
        Beds[I].Gain = !bLively || bAsIs ? 1.f : bWater ? FMath::Lerp(1.15f, 2.f, float(FMath::Clamp((Away - 100.) / 200., 0., 1.))) : I == Traffic ? FMath::Lerp(1.6f, 2.f, Dark) : 1.65f;
        // The long recordings are four to six decibels louder than the loops they take the place of, and all this was weighed with those. Not the sea: its recordings are as loud as its loops.
        if (Beds[I].bRecorded && !bWater) Beds[I].Gain *= I == Traffic || I == Hum ? .58f : .65f;
        Sum += FMath::Square(Beds[I].Now * Beds[I].Gain);
    }
    Total = FMath::Sqrt(Sum);
    const float Most = bLively ? LoudestLively : Loudest;
    float To = Total > Most ? Most / Total : 1.f;
    To *= FMath::Lerp(1.f, .7f, Room ? Room->InCabin() : 0.f) * (Quiet < 2. ? .6f : 1.f);
    To *= PalmSettings::Ambience() * FMath::Clamp(CVarLevel.GetValueOnGameThread(), 0.f, 4.f);
    Master += (To - Master) * .35f;                     // ten times a second
}

void UPalmCitySound::Say(double Time)
{
    if (Time - SaidAt < (CVarSay.GetValueOnGameThread() != 0 ? 1. : 20.)) return;
    SaidAt = Time;
    int32 Voices = 0;
    for (const FBed& Bed : Beds) Voices += (Bed.Voice.IsValid() && Bed.Voice->IsPlaying()) || (Bed.Tone.IsValid() && Bed.Tone->IsPlaying()) ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_CITY ear=(%.0f,%.0f,%.0f) zone=\"%s\" water_m=%.0f surf=%.3f traffic=%.3f(cars %d) crowd=%.3f(people %d) gulls=%.3f palms=%.3f bugs=%.3f rain=%.3f(%.2f roof %.1f) alley=%.2f park=%.2f night=%.2f calm=%.2f total=%.3f master=%.2f voices=%d ms=%.4f"),
        Ear.X, Ear.Y, Ear.Z, *Zone, FMath::Min(Away, 9999.), FMath::Max(Beds[SurfA].Now, Beds[SurfB].Now), Beds[Traffic].Now, Driving, FMath::Max(Beds[Crowd].Now, Beds[Walkers].Now), Around, Beds[Gulls].Now,
        FMath::Max(Beds[PalmA].Now, Beds[PalmB].Now), Beds[Bugs].Now, FMath::Max(Beds[RainOpen].Now, Beds[RainRoof].Now), Rain, Beds[RainOpen].Shade, Beds[Alley].Now, Beds[Park].Now, Dark, Calm,
        FMath::Min(Total, CVarLively.GetValueOnGameThread() != 0 ? LoudestLively : Loudest), Master, Voices, Frames ? 1000. * Cost / Frames : 0.);
    Cost = 0.;
    Frames = 0;
}

void UPalmCitySound::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!bDevice || !Booth) return;
    const bool bWant = CVarCity.GetValueOnGameThread() != 0 && PalmMapBeachMM::On(this);
    if (bWant != bRuns) Run(bWant);
    const APlayerController* const PC = bRuns ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return;
    CSV_SCOPED_TIMING_STAT(PalmCitySound, Tick);
    const double Began = FPlatformTime::Seconds(), Time = GetWorld()->GetTimeSeconds();
    Ear = PC->PlayerCameraManager->GetCameraLocation();
    if (Shore.Num() * RowGap <= 2. * Reach) Survey();
    if (const bool bAsked = CVarRecorded.GetValueOnGameThread() != 0; bAsked != bLong)
    {
        bLong = bAsked;
        for (const EBed Which : {SurfA, SurfB, Traffic, Hum, Gulls, Walkers}) Forget(Which);
    }
    switch (Slot)
    {
    case 0: Water(Time); break;
    case 1: Cars(); break;
    case 2: People(); break;
    case 3: Birds(Time); break;
    case 4: Leaves(Time); break;
    default: Weigh(Time); break;
    }
    // Every bed is moved a step in every fourth frame.
    for (int32 I = Frames % 4; I < BedNum; I += 4) Tune(EBed(I), Time);
    Slot = (Slot + 1) % 6;
    Cost += FPlatformTime::Seconds() - Began;
    ++Frames;
    Say(Time);
}
