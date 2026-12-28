#include "PalmTyre.h"

#include "PalmCityState.h"
#include "PalmImpactFeedback.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRide.h"
#include "PalmRoster.h"
#include "PalmSkid.h"
#include "PalmStreetWater.h"
#include "PalmTiny.h"
#include "PalmVehicle.h"
#include "PalmWheels.h"

#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tasks/Task.h"
#include "TextureResource.h"
#include <atomic>

namespace PalmTyre
{
int32 GOn = 1;
FAutoConsoleVariableRef CVarOn(TEXT("palm.Tyre"), GOn,
    TEXT("1 = a wet road holds the tyres less than a dry one: a stop takes twice as far, the wheels lock, the tail comes out on the gas, and in a pool the car floats. 0 = every road holds like a dry one, as before."), ECVF_Default);
float GOthers = .5f;
FAutoConsoleVariableRef CVarOthers(TEXT("palm.Tyre.Others"), GOthers,
    TEXT("How much of the rain the cars feel that somebody else drives, 0 to 1. They brake and turn by rules made for a dry road: with 1 they would slide through the crossings."), ECVF_Default);
int32 GWater = 1;
FAutoConsoleVariableRef CVarWater(TEXT("palm.Tyre.Water"), GWater,
    TEXT("1 = the tyres throw real water: wings from the front wheels, a haze behind the car, a burst where they run into a pool, and it falls back on the road. 0 = the mist and the sheets as before. Counts only while palm.Weather.Spray is not 0."), ECVF_Default);

int32 GDepth = 1;
FAutoConsoleVariableRef CVarDepth(TEXT("palm.TyreWater.Depth"), GDepth,
    TEXT("1 = what a tyre throws up follows from whether it touches the road, how fast it rolls and how deep the water is: a fine mist off a film above some forty km/h, a low lip and a track that closes again in shallow water, wings only in a pool. 0 = as before. Counts only while palm.Tyre.Water is 1."), ECVF_Default);

/** The switch for all that wheels throw up, old or new. */
float Spray()
{
    static const IConsoleVariable* const Much = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Weather.Spray"));
    return Much ? Much->GetFloat() : 1.f;
}

constexpr double Reach = 7000.;         // cm from the camera: further off nobody sees a splash
bool bRuns = false;                     // the new water is there and flies

/** On a lawn or on sand there is nothing to press aside. */
bool IsRoad(const APawn& Car, const FVector& Ground)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTyreWake), true, &Car);
    Query.bReturnFaceIndex = true;
    FHitResult Hit;
    if (!Car.GetWorld()->LineTraceSingleByObjectType(Hit, Ground + FVector(0., 0., 14.), Ground - FVector(0., 0., 14.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return true;        // it does stand on something
    const EPalmGround Kind = UPalmImpactFeedback::GroundOf(Hit);
    return Kind == EPalmGround::Asphalt || Kind == EPalmGround::Concrete;
}
}

struct FPalmTyrePicture
{
    int32 Cell = 0, Rows = 0;
    TArray<TArray<FColor>> Levels;      // the picture and its smaller ones
    FPalmTyreWake::FPictures Wake;
    std::atomic<bool> bDone{ false };
};

bool UPalmTyres::IsOn()
{
    return PalmTyre::GOn != 0;
}

float UPalmTyres::Wet(const UWorld* World)
{
    return PalmTyre::GOn != 0 && World ? FMath::SmoothStep(.12f, .62f, PalmCity::Now(World).Wet) : 0.f;
}

bool UPalmTyres::Throws()
{
    return PalmTyre::bRuns;
}

bool UPalmTyres::Deep()
{
    return PalmTyre::bRuns && PalmTyre::GDepth != 0;
}

bool UPalmTyres::Track(const APawn& Pawn, int32 Corner, const FVector& Ground, const FVector& Normal, const FVector& Speed, float Dt)
{
    UWorld* const World = Pawn.GetWorld();
    UPalmTyres* const Self = World && Deep() ? World->GetSubsystem<UPalmTyres>() : nullptr;
    if (!Self || !Self->Wake.IsReady()) return false;
    const APalmVehicle* const Car = Cast<APalmVehicle>(&Pawn);
    const FCar* const Entry = Self->Known.FindByPredicate([Car](const FCar& Is) { return Car && Is.Car.Get() == Car; });
    const UPalmStreetWater* const Street = World->GetSubsystem<UPalmStreetWater>();
    const FPalmCityState& City = PalmCity::Now(World);
    FPalmTyreDepth::FFoot Foot;
    Foot.bDown = true;
    Foot.Along = Foot.Tread = float(Speed.Size2D());
    Foot.Wet = FMath::SmoothStep(.12f, .62f, City.Wet);
    Foot.Cover = Entry ? Entry->Cover[Corner & 3] : Street ? Street->CoverAt(Ground) : 0.f;
    const FPalmTyreDepth::FWater Does = FPalmTyreDepth::Of(Foot);
    Self->Wake.Roll((uint64(Pawn.GetUniqueID()) << 2) | uint64(Corner & 3), Ground, Normal, Speed, Does.Track, Does.Ridge, FPalmTyreDepth::Closes(Foot.Cover, City.Rain),
        Car && Car->GetDriverCharacter() != nullptr, World->GetTimeSeconds(), Dt, [&Pawn, &Ground]() { return PalmTyre::IsRoad(Pawn, Ground); });
    return true;
}

void UPalmTyres::Deinitialize()
{
    PalmTyre::bRuns = false;
    Super::Deinitialize();
}

void UPalmTyres::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!World || World->IsPaused() || DeltaSeconds <= 0.f) return;
    // The picture and the cloud are made as soon as the world is there, dry or wet: they take one to two thousandths of a second, and in the first shower that would be felt.
    const bool bReady = PalmTyre::GOn != 0 && PalmTyre::GWater != 0 && PalmTyre::Spray() > 0.f && Ready();
    const double Began = FPlatformTime::Seconds();
    const FPalmCityState& City = PalmCity::Now(World);
    const float Dt = FMath::Min(DeltaSeconds, .05f), Wet = FMath::SmoothStep(.12f, .62f, City.Wet);
    const bool bOn = PalmTyre::GOn != 0, bWater = bReady && Wet > 0.f;
    PalmTyre::bRuns = bWater;
    const APlayerController* const PC = World->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    const UPalmStreetWater* const Street = Wet > 0.f ? World->GetSubsystem<UPalmStreetWater>() : nullptr;
    const bool bDeep = Deep();
    if (!bDeep && Wake.Open > 0) Wake.Sweep();
    if (bDeep && (NextSun -= Dt) <= 0.f)
    {
        NextSun = 1.5f; ToSun = FVector::ZeroVector;
        float Best = .05f;
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (const auto* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent()); Light && Light->IsVisible() && Light->Intensity > Best) { Best = Light->Intensity; ToSun = -Light->GetDirection().GetSafeNormal2D(); }
    }

    Known.RemoveAllSwap([](const FCar& Entry) { return !Entry.Car.IsValid(); }, EAllowShrinking::No);
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
    {
        APalmVehicle* const Car = Each.Get();
        if (!Car || (Car->GetVehicleKind() != EPalmVehicleKind::Car && Car->GetVehicleKind() != EPalmVehicleKind::Bike)) continue;
        FPalmRoadDynamics::FTyres& Tyres = UPalmWheels::RoadOf(*Car).Tyres;
        const bool bHis = Car->GetDriverCharacter() != nullptr;
        if (!bOn) { if (Tyres.bOn) Tyres = FPalmRoadDynamics::FTyres(); }
        else { Tyres.bOn = true; Tyres.Wet = Wet * (bHis ? 1.f : FMath::Clamp(PalmTyre::GOthers, 0.f, 1.f)); }
        if (bHis) Measure(*Car, Dt);
        const double Away = FVector::Dist(Eye, Car->GetActorLocation());
        const bool bNear = Wet > 0.f && !Car->IsHidden() && (bHis || Away < PalmTyre::Reach) && FMath::Abs(Car->GetSpeedKmh()) > 5.f;
        FCar* Entry = Known.FindByPredicate([Car](const FCar& Is) { return Is.Car.Get() == Car; });
        if (!bNear) { if (Entry) Entry->Car = nullptr; Tyres.Pool[0] = Tyres.Pool[1] = Tyres.Leans = 0.f; if (bHis && bDeep) Tell(*Car, nullptr, Wet, Dt); continue; }
        if (!Entry) { Entry = &Known.AddDefaulted_GetRef(); Entry->Car = Car; }

        // Where is it deep? His own wheels are asked every frame, those of the others now and then.
        Entry->Look -= Dt;
        if (Entry->Look <= 0.f && Street)
        {
            Entry->Look = bHis ? 0.f : .05f;
            for (int32 I = 0; I < 4; ++I)
            {
                FPalmRideStand Stand;
                const bool bStands = FPalmRide::Stands(*Car, I, Stand);
                Entry->Cover[I] = bStands && Stand.bDown ? Street->CoverAt(Stand.Where) : 0.f;
                Entry->Pool[I] = FMath::SmoothStep(.8f, .97f, Entry->Cover[I]);
            }
        }
        if (bOn)
        {
            const float* const P = Entry->Pool;
            Tyres.Pool[0] = .5f * (P[0] + P[1]); Tyres.Pool[1] = .5f * (P[2] + P[3]);
            Tyres.Leans = .5f * (P[1] + P[3] - P[0] - P[2]);
        }
        // Wheels that stand while the car goes on wipe the water off the road in front, too, not only in the lane of the rear ones.
        if (bOn && bHis && City.Wet >= .4f && Tyres.Loose[0] > .35f)
            for (int32 I = 0; I < 2; ++I)
                if (FPalmRideStand Stand; FPalmRide::Stands(*Car, I, Stand) && Stand.bDown) FPalmSkid::Roll(*Car, I, Stand.Where, Stand.Up, UPalmWheels::RoadOf(*Car).Velocity, false, Dt);
        if (bWater) Throw(*Entry, *Car, Wet, float(1. - (bDeep ? FMath::SmoothStep(Thins, Gone, Away) : FMath::SmoothStep(1800., PalmTyre::Reach, Away))) * (City.Late > .2f ? .5f : 1.f), Dt);
        if (bHis && bDeep) Tell(*Car, Entry, Wet, Dt);
    }
    if (Wake.Open > 0 || bDeep) Wake.Close(World->GetTimeSeconds(), Dt);
    if (Cloud)
    {
        Water.Fly(Dt, 1.f);
        if (Water.Alive > 0 || bShown) Draw(PalmCity::Dark(World));
    }

    const double Ms = (FPlatformTime::Seconds() - Began) * 1000.;
    SumMs += Ms; MostMs = FMath::Max(MostMs, Ms); MostBits = FMath::Max(MostBits, Water.Alive);
    if (++Frames >= 1800)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_TYRE cost ms=%.3f most=%.2f bits=%d wet=%.2f thrown=%d own=%d"), SumMs / Frames, MostMs, MostBits, Wet, Water.Thrown, bOwn ? 1 : 0);
        SumMs = MostMs = 0.; Frames = 0; MostBits = 0;
    }
}

// How far it takes to stand, and how wide the tail comes out: two lines in the log to compare a dry road with a wet one.
void UPalmTyres::Measure(const APalmVehicle& Car, float Dt)
{
    const FPalmRoadDynamics& Road = UPalmWheels::RoadOf(Car);
    const FVector Forward = Car.GetActorForwardVector(), Right = Car.GetActorRightVector();
    const float U = float(FVector::DotProduct(Road.Velocity, Forward)), V = float(FVector::DotProduct(Road.Velocity, Right)), Pace = float(Road.Velocity.Size2D()), Kmh = Pace * .036f;
    const bool bBrakes = Road.Tyres.bOn ? Road.Tyres.Asks > .5f : Road.LongAcceleration * FMath::Sign(U) < -400.f;
    if (!Trial.bStops && bBrakes && Kmh > 30.f && U > 0.f)
    {
        Trial.bStops = true; Trial.Kmh = Kmh; Trial.Secs = Trial.Locked = 0.f; Trial.Metres = 0.; Trial.Wet = Road.Tyres.Wet;
    }
    if (Trial.bStops)
    {
        Trial.Secs += Dt; Trial.Metres += Pace * Dt * .01;
        if (Road.Tyres.Loose[0] > .6f) Trial.Locked += Dt;
        if (Kmh < 2.f || Trial.Secs > 9.f || (!bBrakes && Road.Power > .3f))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_TYRE stop car=%s on=%d wet=%.2f from_kmh=%.0f metres=%.1f secs=%.2f locked=%.2f stood=%d"), *Car.GetBodyKey(), Road.Tyres.bOn ? 1 : 0, Trial.Wet, Trial.Kmh, Trial.Metres, Trial.Secs, Trial.Locked / FMath::Max(.01f, Trial.Secs), Kmh < 2.f ? 1 : 0);
            Trial.bStops = false;
        }
    }
    const float Beta = Pace > 150.f ? FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(V, FMath::Abs(U)))) : 0.f;
    if (!Trial.bSlides && Beta > 12.f && Kmh > 15.f) { Trial.bSlides = true; Trial.SlideKmh = Kmh; Trial.SlideSecs = Trial.Widest = 0.f; Trial.SlideWet = Road.Tyres.Wet; }
    if (!Trial.bSlides) return;
    Trial.SlideSecs += Dt; Trial.Widest = FMath::Max(Trial.Widest, Beta);
    if (Beta > 4.f && Trial.SlideSecs < 12.f) return;
    Trial.bSlides = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_TYRE slide car=%s on=%d wet=%.2f from_kmh=%.0f to_kmh=%.0f widest_deg=%.0f secs=%.2f caught=%d"), *Car.GetBodyKey(), Road.Tyres.bOn ? 1 : 0, Trial.SlideWet, Trial.SlideKmh, Kmh, Trial.Widest, Trial.SlideSecs, Kmh > 12.f ? 1 : 0);
}

float UPalmTyres::Shone(const APalmVehicle& Car) const
{
    float Is = 0.f;
    const FVector Tail = Car.GetActorLocation() - Car.GetActorForwardVector() * 260.;
    for (const FCar& Each : Known)
    {
        const APalmVehicle* const Other = Each.Car.Get();
        if (!Other || Other == &Car) continue;
        const FVector To = Tail - Other->GetActorLocation();
        const double Far = To.Size2D();
        if (Far > 150. && Far < 2600.) Is = FMath::Max(Is, float(FMath::SmoothStep(.86, .98, FVector::DotProduct(Other->GetActorForwardVector(), To) / Far) * (1. - FMath::SmoothStep(900., 2600., Far))));
    }
    return Is;
}

// One line for his four wheels, front left, front right, rear left, rear right: at once when one of them comes off the road or into other water, and else every two seconds.
void UPalmTyres::Tell(const APalmVehicle& Car, const FCar* Entry, float Wet, float Dt)
{
    if ((Told.Since += Dt) < .2f) return;
    const UPalmStreetWater* const Street = GetWorld()->GetSubsystem<UPalmStreetWater>();
    static const TCHAR Letters[] = TEXT("DFSP");
    TCHAR Down[5] = TEXT("0000"), Steps[5] = TEXT("----");
    uint32 State = 0;
    for (int32 I = 0; I < 4; ++I)
    {
        FPalmRideStand Stand;
        if (!FPalmRide::Stands(Car, I, Stand) || !Stand.bDown) continue;
        const float Damp = PalmBeachTraffic::OnCarriageway(Stand.Where.X, Stand.Where.Y) ? Wet : Wet * .3f;
        Told.Deep[I] = FPalmTyreDepth::Step(Entry ? Entry->Cover[I] : Street ? Street->CoverAt(Stand.Where) : 0.f, Damp, Told.Deep[I]);
        Down[I] = TEXT('1'); Steps[I] = Letters[Told.Deep[I]];
        State |= (1u + Told.Deep[I]) << (I * 3);
    }
    if (State == Told.State && Told.Since < 2.f) return;
    const TCHAR* const Why = State == Told.State ? TEXT("time") : TEXT("change");
    Told.Since = 0.f; Told.State = State;
    const FCar None;
    const FCar& Is = Entry ? *Entry : None;
    const FPalmTyreDepth::FWater* const D = Is.Does;
    UE_LOG(LogTemp, Display, TEXT("PALM_TYREWATER kmh=%.0f down=%s deep=%s mist=%.2f/%.2f/%.2f/%.2f lip=%.2f wing=%.2f slush=%.2f load=%.1f/%.1f/%.1f/%.1f fly=%d tracks=%d wet=%.2f rain=%.2f why=%s"), Car.GetSpeedKmh(), Down, Steps,
        D[0].Mist, D[1].Mist, D[2].Mist, D[3].Mist, FMath::Max(FMath::Max(D[0].Lip, D[1].Lip), FMath::Max(D[2].Lip, D[3].Lip)), FMath::Max(FMath::Max(D[0].Wing, D[1].Wing), FMath::Max(D[2].Wing, D[3].Wing)),
        FMath::Max(FMath::Max(D[0].Slush, D[1].Slush), FMath::Max(D[2].Slush, D[3].Slush)), Is.Load[0], Is.Load[1], Is.Load[2], Is.Load[3], Water.Alive, Wake.Open, Wet, PalmCity::Now(GetWorld()).Rain, Why);
}

void UPalmTyres::Throw(FCar& Entry, const APalmVehicle& Car, float Wet, float Much, float Dt)
{
    const bool bDeep = Deep(), bHis = Car.GetDriverCharacter() != nullptr;
    if (bDeep) for (int32 I = 0; I < 4; ++I) { Entry.Does[I] = FPalmTyreDepth::FWater(); Entry.Load[I] = 0.f; }
    if (Much <= .02f) return;
    const FPalmRoadDynamics& Road = UPalmWheels::RoadOf(Car);
    const FVector Forward = Car.GetActorForwardVector().GetSafeNormal2D(), Right(-Forward.Y, Forward.X, 0.);
    const float Lamps = FMath::SmoothStep(.25f, .75f, PalmCity::Dark(GetWorld())), Behind = bDeep && Lamps > 0.f ? .7f * Shone(Car) : 0.f;
    for (int32 I = 0; I < 4; ++I)
    {
        FPalmRideStand Stand;
        if (!FPalmRide::Stands(Car, I, Stand) || !Stand.bDown) { Entry.bIn[I] = false; continue; }
        const FVector2D Arm(Stand.Where - Car.GetActorLocation());
        FPalmTyreWater::FTyre T;
        T.bFront = FVector::DotProduct(Stand.Hub - Car.GetActorLocation(), Forward) > 0.;
        const double Aside = FVector::DotProduct(Stand.Hub - Car.GetActorLocation(), Right);
        T.Side = FMath::Abs(Aside) > 20. ? (Aside > 0. ? 1.f : -1.f) : (Water.Thrown & 1 ? 1.f : -1.f);        // under a motorcycle it goes both ways
        T.At = Stand.Where;
        T.Moves = FVector(Road.Velocity.X - Road.YawRate * Arm.Y, Road.Velocity.Y + Road.YawRate * Arm.X, 0.);
        T.Ahead = T.bFront ? Forward.RotateAngleAxis(FMath::RadiansToDegrees(Road.SteerAngle), FVector::UpVector) : Forward;
        T.Rolls = Road.Tyres.bOn ? Road.Tyres.Rolls[T.bFront ? 0 : 1] : float(FVector::DotProduct(T.Moves, T.Ahead));
        T.Loose = Road.Tyres.bOn ? Road.Tyres.Loose[T.bFront ? 0 : 1] : 0.f;
        T.Wet = PalmBeachTraffic::OnCarriageway(T.At.X, T.At.Y) ? Wet : Wet * .3f;
        T.Pool = Entry.Pool[I];
        T.Much = Much;
        T.Lamp = Lamps * (T.bFront ? .25f : Road.Tyres.Asks > .3f ? -.6f : -.2f);
        T.bHit = T.Pool > .5f && !Entry.bIn[I];
        Entry.bIn[I] = T.Pool > (Entry.bIn[I] ? .25f : .5f);
        if (!bDeep) { Water.Throw(T, Dt); continue; }
        FPalmTyreDepth::FFoot Foot;
        Foot.bDown = true; Foot.Load = Entry.Load[I] = Stand.Load;
        Foot.Along = float(FVector::DotProduct(T.Moves, T.Ahead)); Foot.Aside = float(T.Moves.X * T.Ahead.Y - T.Moves.Y * T.Ahead.X);
        Foot.Loose = T.Loose; Foot.Tread = FMath::Lerp(Foot.Along, T.Rolls, FMath::SmoothStep(0.f, .15f, T.Loose));         // as long as it grips it goes round as fast as the road goes by
        Foot.Wet = T.Wet; Foot.Cover = Entry.Cover[I];
        T.Does = Entry.Does[I] = FPalmTyreDepth::Of(Foot);
        T.bHis = bHis;
        if (!T.bFront && Behind > FMath::Abs(T.Lamp)) T.Lamp = Behind;
        Water.ThrowDeep(T, Dt);
    }
}

// The picture is painted on another thread; until it is ready the old spray goes on.
bool UPalmTyres::Ready()
{
    if (Cloud) return true;
    if (bTried && !Paints.IsValid()) return false;
    if (!bTried)
    {
        bTried = true;
        UMaterialInterface* Of = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmTyreWater.M_PalmTyreWater"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        bOwn = Of != nullptr;
        if (!Of) Of = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmDetail/M_PalmTyreSmoke.M_PalmTyreSmoke"), nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!Of) { UE_LOG(LogTemp, Display, TEXT("PALM_TYRE no material for the water, the old spray stays")); return false; }
        Skin = UMaterialInstanceDynamic::Create(Of, this);
        Paints = MakeShared<FPalmTyrePicture>();
        Paints->Cell = bOwn ? 256 : 128;
        Paints->Rows = bOwn ? 4 : 8;            // the material of the smoke counts eight rows
        UE::Tasks::Launch(UE_SOURCE_LOCATION, [To = Paints]()
        {
            FIntPoint Size(To->Cell * 8, To->Cell * To->Rows);
            FPalmTyreWater::Paint(To->Cell, To->Rows, To->Levels.AddDefaulted_GetRef());
            FPalmTyreWake::Paint(To->Wake);
            while (Size.X > 8 && Size.Y > 8)
            {
                const TArray<FColor>& Big = To->Levels.Last();
                const FIntPoint Half(Size.X / 2, Size.Y / 2);
                TArray<FColor> Less;
                Less.SetNumUninitialized(Half.X * Half.Y);
                for (int32 Y = 0; Y < Half.Y; ++Y)
                {
                    const int32 Keeps = Y * To->Rows < 3 * Half.Y ? 16 : 13;           // drops would be gone from the smaller pictures, and with them from every splash a little way off
                    for (int32 X = 0; X < Half.X; ++X)
                    {
                        FIntVector4 Sum(2, 2, 2, 2);
                        for (int32 K = 0; K < 4; ++K) { const FColor& C = Big[(Y * 2 + K / 2) * Size.X + X * 2 + K % 2]; Sum += FIntVector4(C.R, C.G, C.B, C.A); }
                        Less[Y * Half.X + X] = FColor(uint8(Sum.X / 4), uint8(Sum.Y / 4), uint8(Sum.Z / 4), uint8(FMath::Min(255, Sum.W * Keeps / 52)));
                    }
                }
                To->Levels.Add(MoveTemp(Less));
                Size = Half;
            }
            To->bDone = true;
        }, UE::Tasks::ETaskPriority::BackgroundNormal);
        return false;
    }
    if (!Paints->bDone) return false;
    const double Began = FPlatformTime::Seconds();
    const TSharedPtr<FPalmTyrePicture> Done = MoveTemp(Paints);
    Paints.Reset();
    FIntPoint Size(Done->Cell * 8, Done->Cell * Done->Rows);
    Picture = UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8);
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    Holder = PalmTinyHolder(*GetWorld());
    if (!Picture || !Picture->GetPlatformData() || !Plane || !Holder) return false;
    Picture->SRGB = false;              // the grey of it is meant as it is written: read as a colour the water would be three times darker
    Picture->NeverStream = true;
    Picture->AddressX = Picture->AddressY = TextureAddress::TA_Clamp;
    for (int32 Level = 0; Level < Done->Levels.Num(); ++Level, Size = Size / 2)
    {
        if (Level > 0) Picture->GetPlatformData()->Mips.Add(new FTexture2DMipMap(Size.X, Size.Y, 1));
        FTexture2DMipMap& Mip = Picture->GetPlatformData()->Mips[Level];
        const int64 Bytes = Done->Levels[Level].Num() * sizeof(FColor);
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (Level > 0) Data = Mip.BulkData.Realloc(Bytes);
        FMemory::Memcpy(Data, Done->Levels[Level].GetData(), Bytes);
        Mip.BulkData.Unlock();
    }
    Picture->UpdateResource();
    Skin->SetTextureParameterValue(TEXT("Smoke"), Picture);
    UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Plane, false, false);
    if (!Many) return false;
    Many->SetMaterial(0, Skin);
    Many->SetNumCustomDataFloats(4);
    Many->TranslucencySortPriority = 3;
    At.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(.001)), FPalmTyreWater::Most);
    Many->AddInstances(At, false, true);
    Many->SetVisibility(false);
    Many->RegisterComponent();
    Cloud = Many;
    const bool bTracks = Wake.Hang(*GetWorld(), Done->Wake);
    UE_LOG(LogTemp, Display, TEXT("PALM_TYREWATER ready depth=%d tracks=%d ridges=%d most=%d theirs=%d"), PalmTyre::GDepth, bTracks ? FPalmTyreWake::Most : 0, Wake.HasRidges() ? 1 : 0, FPalmTyreWater::MostDeep, FPalmTyreWater::Theirs);
    UE_LOG(LogTemp, Display, TEXT("PALM_TYRE water ready own=%d picture=%dx%d bits=%d ms=%.2f at=%.1f"), bOwn ? 1 : 0, Done->Cell * 8, Done->Cell * Done->Rows, FPalmTyreWater::Most, (FPlatformTime::Seconds() - Began) * 1000., GetWorld()->GetTimeSeconds());
    return true;
}

// From the far ones to the near ones, each stretched along the way it flies.
void UPalmTyres::Draw(float Dark)
{
    if (!Cloud) return;
    const APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const FVector Eye = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector;
    TArray<TPair<float, int32>, TInlineAllocator<FPalmTyreWater::Most>> Order;
    for (int32 I = 0; I < Water.Bits.Num(); ++I) if (Water.Bits[I].Life > 0.f) Order.Emplace(-float(FVector::DistSquared(Eye, Water.Bits[I].At)) - (Water.Bits[I].Look == FPalmTyreWater::Foam ? 1.e9f : 0.f), I);        // what lies on the road is under all the rest
    // It stays in the scene for a quarter of a minute after the last drop: to take it out and put it back at every stop costs more than to leave it.
    Idle = Order.IsEmpty() ? Idle + 1 : 0;
    if (Idle > 0 && (!bShown || (Before == 0 && Idle < 900))) return;
    Order.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
    // Drops catch every lamp of the street: at night they shine about as much as the rain does (UPalmRoadSpray). The smoke's material cannot do that.
    const float Shines = bOwn ? FMath::Lerp(.10f, .40f, Dark) : 0.f;
    const float Veil = 1.f - .5f * FMath::Clamp(PalmCity::Now(GetWorld()).Cloud, 0.f, 1.f);
    FVector Rest = Eye;
    // Only those that fly, and those that did a frame ago. Now and then all of them, so that the ones at rest do not stay miles behind.
    const int32 Used = ++Drawn % 64 == 0 ? At.Num() : FMath::Min(At.Num(), FMath::Max(Order.Num(), Before));
    for (int32 I = 0; I < Used; ++I)
    {
        if (I >= Order.Num()) { At[I] = FTransform(FQuat::Identity, Rest, FVector(.001)); continue; }
        const FPalmTyreWater::FBit& B = Water.Bits[Order[I].Value];
        const double Size = B.Size * (1. + B.Grows * FMath::Sqrt(B.Age)) * .01;
        const FVector To = (Eye - B.At).GetSafeNormal();
        const bool bHaze = B.Look == FPalmTyreWater::Haze, bFoam = B.Look == FPalmTyreWater::Foam, bTrail = bHaze && B.Trail > 0.f;
        const float Comes = bFoam ? 1.f - B.Age * B.Age : bTrail ? 1.15f * FMath::Min(1.f, B.Age * 5.f) * FMath::Pow(1.f - B.Age, 1.35f) : bHaze ? 1.2f * FMath::Min(1.f, B.Age * 3.2f) * (1.f - B.Age) : B.Look == FPalmTyreWater::Ring ? 1.f - B.Age : FMath::Min(1.f, .5f + B.Age * 9.f) * (1.f - FMath::SmoothStep(.22f, 1.f, B.Age));
        // The camera follows his car through all this: what hangs before the lens is left out, the haze from further off. One that fills a quarter of the picture would show its drops as big as soap bubbles.
        const float Room = float(FVector::Dist(Eye, B.At)), Clear = bHaze ? FMath::SmoothStep(140.f, 620.f, Room) : FMath::SmoothStep(55.f, 240.f, Room) * (bFoam ? 1.f : 1.f - FMath::SmoothStep(.24f, .5f, float(Size) * 100.f / FMath::Max(1.f, Room))), Whole = B.Thick * Comes * Clear;
        // Water as fine as mist is seen against the light: pale with the sun behind one, and by night only where a lamp shines into it.
        const float Lamp = bOwn ? B.Lamp * FMath::Square(1.f - B.Age) * (bTrail ? .8f : bHaze ? .5f : 1.f) : 0.f, Against = bTrail ? Veil * (1.f - Dark) * float(FMath::SmoothStep(.1, .9, -FVector::DotProduct(To.GetSafeNormal2D(), ToSun))) : 0.f;
        const float Is = bTrail ? Whole * FMath::Lerp(FMath::Lerp(.70f, 1.25f, Against), FMath::Lerp(.55f, 1.2f, FMath::Min(1.f, 4.f * FMath::Abs(Lamp))), Dark) : Whole;
        if (Is < .012f) { At[I] = FTransform(FQuat::Identity, B.At, FVector(.001)); continue; }        // nobody sees it, and it would still cost its place on the screen
        FQuat Lies;
        FVector Wide(Size, Size, 1.);
        const FVector Across = B.V - To * FVector::DotProduct(B.V, To);
        const double Goes = Across.Size();
        if (bFoam) { Lies = FRotationMatrix::MakeFromXZ(B.V, FVector::UpVector).ToQuat(); Wide.X *= 7.; }
        else if (B.Look == FPalmTyreWater::Ring) Lies = FQuat(FVector::UpVector, B.Seed * UE_DOUBLE_TWO_PI);
        else if (bTrail)        // from the side it is drawn out along the road, from behind it is only as wide as the wheel has left it. Its line turns with the eye and never jumps
        {
            const FVector Way(B.Way), Level = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal() * (B.Seed > .5f ? 1. : -1.);
            FVector Runs = (Way - To * FVector::DotProduct(Way, To)).GetSafeNormal();
            if (FVector::DotProduct(Runs, Level) < 0.) Runs = -Runs;
            const double Beside = FMath::Abs(FVector::DotProduct(Way, Level));
            Lies = FRotationMatrix::MakeFromZX(To, FMath::Lerp(Level, Runs, FMath::SmoothStep(.35, .8, Beside))).ToQuat();
            Wide = FVector(Size * (1.12 + (.9 + .9 * B.Age) * B.Trail * Beside), Size * (.52 + .24 * B.Stands), 1.);
        }
        else if (bHaze)         // low banks that lie along the road, not balls
        {
            Lies = FRotationMatrix::MakeFromZX(To, FVector::CrossProduct(FVector::UpVector, To) * (B.Seed > .5f ? 1. : -1.)).ToQuat();
            Wide = FVector(Size * 1.5, Size * .78, 1.);
        }
        else if (Goes < 1.) Lies = FRotationMatrix::MakeFromZX(To, FVector::UpVector.RotateAngleAxis(B.Seed * 360.f, To)).ToQuat();
        else
        {
            Lies = FRotationMatrix::MakeFromZX(To, Across).ToQuat();
            const double Long = 1. + FMath::Min(1.6, Goes * .0011) + .8 * B.Age;          // the wind draws it out
            Wide = FVector(Size * Long, Size / FMath::Sqrt(Long), 1.);
        }
        At[I] = FTransform(Lies, bTrail ? B.At + FVector(0., 0., 16. * Wide.Y) : B.At, Wide);
        Rest = B.At;
        // The lamps of the car light it only as long as it is close by. How much of its light is red goes along in fifteenths, in front of the point of the seed.
        const float Glows = Shines * (bTrail ? FMath::Lerp(.28f, .14f, Dark) : bHaze ? .28f : bFoam ? .4f : 1.f) + .09f * Against + FMath::Abs(Lamp);
        const float Seed = B.Seed + (Lamp < 0.f ? FMath::RoundToFloat(-15.f * Lamp / Glows) : 0.f);
        const float Data[4] = { Is, Glows, Seed, 32.f + (bFoam ? 1.5f + 5.4f * B.Age : B.Look * 8 + FMath::Min(B.Age, .99f) * 6.99f) - Seed * 32.f };
        Cloud->SetCustomData(I, MakeArrayView(Data, 4), false);
    }
    const bool bShow = Idle < 900;
    if (bShow != bShown) { bShown = bShow; Cloud->SetVisibility(bShow); }
    if (bShow) { Cloud->BatchUpdateInstancesTransforms(0, TArrayView<const FTransform>(At.GetData(), Used), !Cloud->GetComponentTransform().Equals(FTransform::Identity, 0.), false, false); Before = Order.Num(); }
    if (bShow && !bSaid) { bSaid = true; UE_LOG(LogTemp, Display, TEXT("PALM_TYRE first water bits=%d own=%d"), Order.Num(), bOwn ? 1 : 0); }
}
