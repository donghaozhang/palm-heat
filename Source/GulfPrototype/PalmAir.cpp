#include "PalmAir.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmMapBeachLook.h"
#include "PalmMapBeachTraffic.h"
#include "PalmMist.h"
#include "PalmWeather.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarAir(TEXT("palm.Air"), 1,
    TEXT("1 = things get paler down the street, a low mist lies there before sunrise, and in the rain the far houses are outlines. 0 = the fog as the look has it."));
TAutoConsoleVariable<float> CVarAirMuch(TEXT("palm.Air.Much"), 1.f, TEXT("How thick the air is, times this: 0.6 a clear day, 1 as built, 1.5 a hazy one."));
TAutoConsoleVariable<float> CVarAirMist(TEXT("palm.Air.Mist"), 1.f, TEXT("How thick the low mist before sunrise is, times this; 0 = none."));

// One hour of the day. Veil: how much of a thing four hundred metres down the street the air hides at the height of the street, 0 to 1. Fall: by what power of two it
// gets thinner with every ten metres of height. Near: centimetres that stay clean. Most: more than this it hides nowhere, or the painted sky over the sea would go, too.
// The colour is that of the look's fog times this, which makes it what the sky is low over the roofs: a tower fades into that and not into grey. In the evening the look's
// is twice as bright as that sky, which a thin fog may be; as much of it as here took the colour out of the whole sky. Before sunrise it is cool, for the warm light to stand out.
struct FAirHour { float Hour, Veil, Fall, Near, Most, Mist, Red, Green, Blue, Sun; };
constexpr FAirHour Hours[] = {
    {0.f, .42f, .35f, 4000.f, .64f, 0.f, 2.2f, 1.15f, 1.35f, 1.f},
    {4.4f, .42f, .35f, 4000.f, .64f, 0.f, 2.2f, 1.15f, 1.35f, 1.f},
    {5.2f, .36f, .5f, 3500.f, .8f, .9f, 1.1f, 1.05f, .95f, 1.f},
    {5.7f, .32f, .6f, 3500.f, .88f, 1.25f, .5f, .72f, .9f, 3.f},
    {6.4f, .3f, .6f, 3500.f, .88f, 1.05f, .46f, .54f, .68f, 3.6f},
    {7.8f, .38f, .55f, 6500.f, .56f, .1f, .88f, .88f, .9f, 1.5f},
    {9.2f, .36f, .55f, 7000.f, .54f, 0.f, 1.1f, 1.05f, 1.f, 1.f},
    {14.6f, .36f, .55f, 7000.f, .54f, 0.f, 1.1f, 1.05f, 1.f, 1.f},
    {16.6f, .44f, .65f, 6500.f, .58f, 0.f, 1.02f, 1.f, .95f, 1.3f},
    {17.6f, .58f, .8f, 6000.f, .58f, 0.f, .52f, .58f, .58f, 1.7f},
    {18.9f, .6f, .8f, 5500.f, .58f, 0.f, .52f, .62f, .55f, 1.7f},
    {19.4f, .58f, .7f, 5000.f, .6f, 0.f, .62f, .65f, .65f, 1.4f},
    {19.85f, .5f, .5f, 4500.f, .66f, 0.f, 1.3f, .95f, .9f, 1.f},
    {21.5f, .42f, .35f, 4000.f, .64f, 0.f, 2.2f, 1.15f, 1.35f, 1.f},
    {24.f, .42f, .35f, 4000.f, .64f, 0.f, 2.2f, 1.15f, 1.35f, 1.f}};
// While it pours. The look has made its fog grey by then, more than twice as bright as the cloud above it: here it is as dark as that, and the lamps of the cars stand
// out. The house one stands at keeps its colours, or it is mist and not rain. At night the cloud over a town has the light of its lamps.
constexpr FAirHour Pouring = {0.f, .78f, .12f, 4300.f, .95f, 0.f, .45f, .48f, .5f, 1.f}, PouringLate = {0.f, .78f, .12f, 4300.f, .95f, 0.f, 1.5f, 1.08f, 1.15f, 1.f};

constexpr double Yard = 40000.;                         // where Veil is measured
constexpr float MistFall = 5.f, MistDeep = 300.f;       // the mist halves with every two metres, and is thickest three metres below the street, on the beach: roofs and crowns stand out of it
constexpr float MistThick = .26f, MistRest = .18f;      // there, in the fog's own unit; and what is left of it everywhere when the rest lies in banks

FAirHour AirAt(float Hour)
{
    int32 I = 0;
    while (I + 2 < UE_ARRAY_COUNT(Hours) && Hours[I + 1].Hour <= Hour) ++I;
    const FAirHour &A = Hours[I], &B = Hours[I + 1];
    const float T = FMath::SmoothStep(0.f, 1.f, FMath::Clamp((Hour - A.Hour) / (B.Hour - A.Hour), 0.f, 1.f));
    const auto Mix = [&](float FAirHour::* Part) { return FMath::Lerp(A.*Part, B.*Part, T); };
    return {Hour, Mix(&FAirHour::Veil), Mix(&FAirHour::Fall), Mix(&FAirHour::Near), Mix(&FAirHour::Most), Mix(&FAirHour::Mist),
        Mix(&FAirHour::Red), Mix(&FAirHour::Green), Mix(&FAirHour::Blue), Mix(&FAirHour::Sun)};
}

// The rain itself, and the clouds before and after it: under them the air is not clear either.
float Pours(const FPalmCityState& City) { return FMath::Clamp(FMath::Max(City.Rain, .5f * City.Cloud), 0.f, 1.f); }

FAutoConsoleCommandWithWorldAndArgs CmdAirStatus(TEXT("palm.Air.Status"), TEXT("The air down the street: one line with the numbers the fog has now and those of the look."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const UPalmAir* const Air = World ? World->GetSubsystem<UPalmAir>() : nullptr;
        UE_LOG(LogTemp, Display, TEXT("PALM_HAZE status %s"), Air ? *Air->Status() : TEXT("none"));
    }));
}

bool UPalmAir::FNumbers::Is(const FNumbers& Other, float Off) const
{
    const float Mine[] = {Fog.R, Fog.G, Fog.B, Sun.R, Sun.G, Sun.B, Low, LowFall, High, HighFall, HighUp, Most, Near, Ring, Begins};
    const float Its[] = {Other.Fog.R, Other.Fog.G, Other.Fog.B, Other.Sun.R, Other.Sun.G, Other.Sun.B, Other.Low, Other.LowFall, Other.High, Other.HighFall, Other.HighUp, Other.Most, Other.Near, Other.Ring, Other.Begins};
    for (int32 I = 0; I < UE_ARRAY_COUNT(Mine); ++I)
        if (FMath::Abs(Mine[I] - Its[I]) > Off * FMath::Max(FMath::Abs(Mine[I]), FMath::Abs(Its[I]))) return false;
    return true;
}

void UPalmAir::FNumbers::Mend(const FNumbers& Shown, const FNumbers& Look)
{
    for (float FNumbers::* const Part : {&FNumbers::LowFall, &FNumbers::HighUp, &FNumbers::Ring, &FNumbers::Begins})
        if (this->*Part == Shown.*Part) this->*Part = Look.*Part;
}

UPalmAir::FNumbers UPalmAir::Read(const UExponentialHeightFogComponent& Fog)
{
    return {Fog.FogInscatteringLuminance, Fog.DirectionalInscatteringLuminance, Fog.FogDensity, Fog.FogHeightFalloff,
        Fog.SecondFogData.FogDensity, Fog.SecondFogData.FogHeightFalloff, Fog.SecondFogData.FogHeightOffset, Fog.FogMaxOpacity, Fog.StartDistance,
        Fog.DirectionalInscatteringExponent, Fog.DirectionalInscatteringStartDistance};
}

// All at once: every setter of the engine's would have the fog made anew.
void UPalmAir::Write(UExponentialHeightFogComponent& Fog, const FNumbers& Numbers)
{
    Fog.FogInscatteringLuminance = Numbers.Fog;
    Fog.DirectionalInscatteringLuminance = Numbers.Sun;
    Fog.FogDensity = Numbers.Low;
    Fog.FogHeightFalloff = Numbers.LowFall;
    Fog.SecondFogData.FogDensity = Numbers.High;
    Fog.SecondFogData.FogHeightFalloff = Numbers.HighFall;
    Fog.SecondFogData.FogHeightOffset = Numbers.HighUp;
    Fog.FogMaxOpacity = Numbers.Most;
    Fog.StartDistance = Numbers.Near;
    Fog.DirectionalInscatteringExponent = Numbers.Ring;
    Fog.DirectionalInscatteringStartDistance = Numbers.Begins;
    Fog.MarkRenderStateDirty();
}

void UPalmAir::Initialize(FSubsystemCollectionBase& Collection)
{
    // Those who are made first have their turn first in every frame: the look's numbers of this frame are there when they are asked for here.
    Collection.InitializeDependency<UPalmWeather>();
    Super::Initialize(Collection);
}

void UPalmAir::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    After = FWorldDelegates::OnWorldPostActorTick.AddUObject(this, &UPalmAir::AfterAll);
}

void UPalmAir::Deinitialize()
{
    FWorldDelegates::OnWorldPostActorTick.Remove(After);
    Hazes.Reset();
    Super::Deinitialize();
}

float UPalmAir::Damp(const UWorld* World)
{
    const FPalmCityState& City = PalmCity::Now(World);
    const float Mist = CVarAir.GetValueOnGameThread() != 0 ? .55f * AirAt(City.Hour).Mist * FMath::Min(CVarAirMist.GetValueOnGameThread(), 1.f) : 0.f;
    return City.bWeather ? FMath::Clamp(FMath::Max3(City.Rain, .5f * City.Cloud * City.Wet, Mist), 0.f, 1.f) : 0.f;
}

UPalmAir::FNumbers UPalmAir::Want(const FNumbers& Look, double Stands) const
{
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    const FAirHour Air = AirAt(City.Hour);
    const float Rain = Pours(City), Street = PalmBeachTraffic::RoadZ();
    const auto Mix = [&](float FAirHour::* Part, float Share) { return FMath::Lerp(Air.*Part, Pouring.*Part, Share); };
    FNumbers Out = Look;
    Out.Near = Mix(&FAirHour::Near, Rain);
    // In the rain it thickens by stops, as an eye counts them: half way there half of the houses are not gone yet.
    const auto Stops = [](float Veil) { return -FMath::Log2(1.f - FMath::Min(Veil, .99f)); };
    Out.High = float(1000. * FMath::Clamp(CVarAirMuch.GetValueOnGameThread(), 0.f, 4.f) * FMath::Lerp(Stops(Air.Veil), Stops(Pouring.Veil), Rain) / (Yard - Out.Near));
    Out.HighFall = Mix(&FAirHour::Fall, Rain);
    Out.HighUp = float(Street - Stands);
    Out.Most = Mix(&FAirHour::Most, Rain);
    // The first layer cannot be moved up or down, so it gets what it would have at the height where the fog itself stands.
    const float Up = float(Stands - (Street - MistDeep)) / 1000.f;
    Out.LowFall = MistFall;
    Out.Low = Air.Mist * FMath::Clamp(CVarAirMist.GetValueOnGameThread(), 0.f, 4.f) * (1.f - .7f * Rain) * (UPalmMist::InBanks() ? MistRest : MistThick) * FMath::Pow(2.f, FMath::Clamp(-MistFall * Up, -40.f, 40.f));
    const auto Tint = [](const FAirHour& Of) { return FLinearColor(Of.Red, Of.Green, Of.Blue); };
    Out.Fog = Look.Fog * FMath::Lerp(Tint(Air), FMath::Lerp(Tint(Pouring), Tint(PouringLate), City.Darkness), City.Cloud);
    Out.Sun = Look.Sun * Air.Sun;
    // The map lets the sun into its fog from two hundred metres on and in a narrow ring. The mist of the morning is gold from the next palm on.
    const float Gold = FMath::Clamp(Air.Mist * CVarAirMist.GetValueOnGameThread(), 0.f, 1.f) * (1.f - Rain);
    Out.Ring = FMath::Lerp(Look.Ring, FMath::Min(Look.Ring, 9.f), Gold);
    Out.Begins = FMath::Lerp(Look.Begins, FMath::Min(Look.Begins, Out.Near), Gold);
    return Out;
}

void UPalmAir::Find()
{
    UWorld* const World = GetWorld();
    Hazes.RemoveAll([](const FHaze& Each) { return !Each.Fog.IsValid(); });
    for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
        if (UExponentialHeightFogComponent* const Fog = It->GetComponent(); Fog && Fog->IsRegistered() && Fog->IsVisible() && !Hazes.ContainsByPredicate([Fog](const FHaze& Each) { return Each.Fog == Fog; }))
            Hazes.Add({Fog, Read(*Fog), FNumbers(), -1.});
}

void UPalmAir::Lay()
{
    const double Now = FPlatformTime::Seconds();
    for (FHaze& Each : Hazes)
    {
        UExponentialHeightFogComponent* const Fog = Each.Fog.Get();
        if (!Fog) continue;
        FNumbers Has = Read(*Fog);
        const bool bFirst = Each.At < 0., bWritten = !bFirst && !Has.Is(Each.Shown, 0.f);
        if (bWritten)
        {
            Has.Mend(Each.Shown, Each.Look);        // the look has other numbers
            Each.Look = Has;
        }
        const FNumbers Goal = Want(Each.Look, Fog->GetComponentLocation().Z);
        // A change of its own, as the mist that comes with the hour, is slow: five steps a second do.
        if (!bFirst && !bWritten && (Now - Each.At < .2 || Goal.Is(Each.Shown, .004f))) continue;
        Each.Shown = Goal;
        Each.At = Now;
        Write(*Fog, Goal);
    }
}

void UPalmAir::GiveBack(const TCHAR* Why)
{
    if (!bOn) return;
    bOn = false;
    for (const FHaze& Each : Hazes)
        if (UExponentialHeightFogComponent* const Fog = Each.At >= 0. ? Each.Fog.Get() : nullptr)
        {
            // Another look may have been laid on already. Then its numbers stay, and only what it did not write goes back.
            FNumbers Has = Read(*Fog);
            if (Has.Is(Each.Shown, 0.f)) Has = Each.Look;
            Has.Mend(Each.Shown, Each.Look);
            Write(*Fog, Has);
        }
    Hazes.Reset();
    NextFind = 0.;
    Told = -1;
    UE_LOG(LogTemp, Display, TEXT("PALM_HAZE off: %s"), Why);
}

// Somebody may have set the hour after our turn, a console line or a test: without this that one picture would have the look's thin air.
void UPalmAir::AfterAll(UWorld* World, ELevelTick TickType, float DeltaSeconds)
{
    if (bOn && World == GetWorld() && FPalmBeachLook::Follows(World)) Lay();
}

void UPalmAir::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (CVarAir.GetValueOnGameThread() == 0) { GiveBack(TEXT("palm.Air 0")); return; }
    if (!PalmMap::Of(World).bBeachLook || !PalmCity::Now(World).bWeather || UPalmMapStage::DayRaised(World) || !FPalmBeachLook::Follows(World)) { GiveBack(TEXT("the clock's look is not on")); return; }
    if (const double Now = FPlatformTime::Seconds(); Now >= NextFind || Hazes.Num() == 0)
    {
        NextFind = Now + 2.;
        Find();
    }
    if (Hazes.Num() == 0) return;
    Lay();
    // Once at the start, and whenever it begins or stops to pour.
    const int32 Tell = Pours(PalmCity::Now(World)) > .7f ? 1 : 0;
    if (bOn && Tell == Told) return;
    bOn = true;
    Told = Tell;
    UE_LOG(LogTemp, Display, TEXT("PALM_HAZE on fogs=%d pours=%d %s"), Hazes.Num(), Tell, *Status());
}

UPalmAir::FMist UPalmAir::Mist() const
{
    if (!bOn || Hazes.Num() == 0) return FMist();
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    const FNumbers& Is = Hazes[0].Shown;
    return {AirAt(City.Hour).Mist * FMath::Clamp(CVarAirMist.GetValueOnGameThread(), 0.f, 4.f) * (1.f - Pours(City)), Is.Ring, Is.Fog, Is.Sun};
}

FString UPalmAir::Status() const
{
    const FPalmCityState& City = PalmCity::Now(GetWorld());
    if (Hazes.Num() == 0) return FString::Printf(TEXT("on=0 hour=%.2f"), City.Hour);
    const FNumbers &Is = Hazes[0].Shown, &Was = Hazes[0].Look;
    const UExponentialHeightFogComponent* const Fog = Hazes[0].Fog.Get();
    return FString::Printf(TEXT("hour=%.2f rain=%.2f damp=%.2f air=%.4f/%.2f mist=%.5f most=%.2f near_m=%.0f colour=%.2f,%.2f,%.2f sun=%.2f,%.2f,%.2f ring=%.0f from_m=%.0f look: %.4f/%.3f %.4f/%.3f most=%.2f near_m=%.0f stands=%.0f"),
        City.Hour, City.Rain, Damp(GetWorld()), Is.High, Is.HighFall, Is.Low, Is.Most, Is.Near / 100.f, Is.Fog.R, Is.Fog.G, Is.Fog.B,
        Is.Sun.R, Is.Sun.G, Is.Sun.B, Is.Ring, Is.Begins / 100.f,
        Was.Low, Was.LowFall, Was.High, Was.HighFall, Was.Most, Was.Near / 100.f, Fog ? Fog->GetComponentLocation().Z : 0.);
}
