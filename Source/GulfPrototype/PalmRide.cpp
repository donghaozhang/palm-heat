#include "PalmRide.h"

#include "PalmDoorAjar.h"
#include "PalmMapBeachFleet.h"
#include "PalmRideSpring.h"
#include "PalmSkid.h"
#include "PalmSound.h"
#include "PalmVehicle.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "TimerManager.h"

static_assert(int32(FPalmRideWheel::Climbs) == 26, "PalmRide::Broad and the wheel mean the same kerb");

namespace PalmRide
{
int32 GOn = 1, GSlide = 1, GBumps = 2, GThuds = 1, GIdle = 1, GRebound = 1, GBroad = 1, GWeight = 1, GBurn = 1, GLeft = 1, GHeft = 1;
FAutoConsoleVariableRef CVarOn(TEXT("palm.Ride"), GOn,
    TEXT("1 = the body of a car moves on four springs and its wheels roll up a kerb; 0 = it turns with the car at once and never swings."),
    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*) { if (GOn == 0) FPalmSkid::Sweep(); }), ECVF_Default);
FAutoConsoleVariableRef CVarSlide(TEXT("palm.Ride.Slide"), GSlide,
    TEXT("1 = with the hand brake on the tail of the player's car comes round and is caught, and after a stop it stands for a moment before it backs up; ")
    TEXT("0 = the car spins on the spot and backs up at once. Counts only while palm.Ride is 1."), ECVF_Default);
FAutoConsoleVariableRef CVarBumps(TEXT("palm.Ride.Bumps"), GBumps,
    TEXT("2 = near by one sees in the body of a car that a street is not even, and here and there badly worn; 1 = one hardly sees it, as before; 0 = flat as a table."), ECVF_Default);
FAutoConsoleVariableRef CVarThuds(TEXT("palm.Ride.Thuds"), GThuds,
    TEXT("1 = one hears the wheels of a near car meet a kerb, and the car come down after a jump; 0 = neither, as before. Counts only while palm.Ride is 1."), ECVF_Default);
FAutoConsoleVariableRef CVarIdle(TEXT("palm.Ride.Idle"), GIdle,
    TEXT("1 = a near car that stands with its engine running shakes a little; 0 = it stands like a picture, as before. Counts only while palm.Ride is 1."), ECVF_Default);
FAutoConsoleVariableRef CVarRebound(TEXT("palm.Ride.Rebound"), GRebound,
    TEXT("1 = after a stop the nose comes up well past level and rocks once or twice; 0 = it is held as firmly as on the road, as before. Counts only while palm.Ride is 1."), ECVF_Default);
FAutoConsoleVariableRef CVarBroad(TEXT("palm.Ride.Broad"), GBroad,
    TEXT("1 = the tyres of the player's car, and of a near one that rolls over a kerb, feel the road under both of their sides as well; 0 = under their middle only, as before."), ECVF_Default);

FAutoConsoleVariableRef CVarWeight(TEXT("palm.Ride.Weight"), GWeight,
    TEXT("1 = the car gives on his side when the player drops into the seat, and comes up again when he leaves it; 0 = he weighs nothing, as before. Counts only while palm.Ride is 1."), ECVF_Default);

FAutoConsoleVariableRef CVarBurn(TEXT("palm.Ride.Burn"), GBurn,
    TEXT("1 = a sports car held by the hand brake with the foot down spins its rear wheels in white smoke, and leaves it behind when it is let go; 0 = it just stands there, as before. Counts only while palm.Ride is 1."), ECVF_Default);

FAutoConsoleVariableRef CVarLeft(TEXT("palm.Ride.Left"), GLeft,
    TEXT("1 = the front wheels of a car that nobody drives stand as they were left, and those of the parked cars are turned one way or the other when the map begins; 0 = they stand straight, as before. Counts only while palm.Ride is 1."), ECVF_Default);

FAutoConsoleVariableRef CVarHeft(TEXT("palm.Ride.Heft"), GHeft,
    TEXT("1 = a car sways slowly and far on soft springs, each build in its own way, and a kerb taken fast throws up the wheels and then the body, which comes down with a thump; ")
    TEXT("0 = firm springs that answer at once, as before. Counts only while palm.Ride is 1."), ECVF_Default);

// Metres are counted as the lens sees them: a long lens brings a car nearer.
constexpr float NearBy = 3200.f, FarOff = 11000.f, Closest = 1200.f;
constexpr float Strays = 16.f, Turns = 12.f;            // the body never gets further from the box of the car than this, in cm and degrees
constexpr float Tossed = 28.f;                          // nor than this when a kerb throws it up
const TCHAR* Corner[4] = { TEXT("FL"), TEXT("FR"), TEXT("RL"), TEXT("RR") };

struct FEye
{
    const UWorld* World = nullptr;
    uint64 Frame = 0;
    FVector At = FVector::ZeroVector;
    double Wide = 1.;
    bool bLooks = false;
};

const FEye& Look(const UWorld* World)
{
    static FEye Eye;
    if (Eye.World == World && Eye.Frame == GFrameCounter) return Eye;
    Eye = FEye();
    Eye.World = World; Eye.Frame = GFrameCounter;
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (PC && PC->PlayerCameraManager)
    {
        Eye.At = PC->PlayerCameraManager->GetCameraLocation();
        Eye.Wide = FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(double(PC->PlayerCameraManager->GetFOVAngle()), 5., 140.) * .5)) / FMath::Tan(FMath::DegreesToRadians(40.));
        Eye.bLooks = true;
    }
    return Eye;
}

float AwayOf(const APalmVehicle& Car)
{
    const FEye& Eye = Look(Car.GetWorld());
    return Eye.bLooks ? float(FVector::Dist(Eye.At, Car.GetActorLocation()) * Eye.Wide) : MAX_flt;
}

/** The picture is taken from inside the car, or from its bonnet. */
bool FromInside(const AActor& Car, const FVector& Size)
{
    const FVector In = Car.GetActorTransform().InverseTransformPosition(Look(Car.GetWorld()).At);
    return FMath::Abs(In.X) < Size.X * .5 + 60. && FMath::Abs(In.Y) < Size.Y * .5;
}

uint8 LevelOf(float Away, bool bDriven) { return bDriven || Away < NearBy ? 0 : Away < FarOff ? 1 : 2; }

/** No street is even: long waves that lift a corner by a centimetre, and by three where the road is worn, the same ones every time one comes along. The wheels are drawn on
    the road as it is, so all one sees of it is that the body works on its springs. */
float Uneven(const FVector& At)
{
    const float X = float(At.X), Y = float(At.Y);
    if (GBumps > 1)
    {
        const float Worn = FMath::Clamp(.5f + .5f * FMath::Sin(X * .00083f + .9f) * FMath::Sin(Y * .00121f + 2.2f) + .35f * FMath::Sin(X * .0019f - Y * .0023f + .6f), 0.f, 1.f);
        return (.8f + 1.1f * Worn) * (.55f * FMath::Sin(X * .0045f + Y * .0036f) + .62f * FMath::Sin(Y * .0079f - X * .0071f + 1.3f) + .3f * FMath::Sin(X * .0165f - Y * .019f + 4.1f));
    }
    return .5f * FMath::Sin(X * .0045f + Y * .0036f) + .42f * FMath::Sin(Y * .0095f - X * .0078f + 1.3f) + .24f * FMath::Sin(X * .0165f - Y * .019f + 4.1f);
}

/** On a slope a car feels its own weight pull along the road. */
float Slope(float Degrees) { return 980.f * FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Degrees, -35.f, 35.f))); }

/** The four gears one hears (UPalmCarSound): for a moment after a change the engine does not push, and the nose dips. */
struct FGears
{
    int32 Gear = 0;
    float Since = 1.f;

    /** Speed: in parts of what the engine can reach. True: it has changed just now. */
    bool Turn(float Speed, float Push, float Dt)
    {
        static constexpr float Reach[] = { .30f, .52f, .78f, 1.15f };
        Since += Dt;
        if (Since <= .45f) return false;
        const int32 Was = Gear;
        if (Gear < 3 && Speed > Reach[Gear] * FMath::Lerp(.56f, .88f, Push)) ++Gear;
        else if (Gear > 0 && FMath::Abs(Speed) < Reach[Gear - 1] * FMath::Lerp(.40f, .62f, Push)) --Gear;
        if (Gear == Was) return false;
        Since = 0.f;
        return true;
    }
};

/** What all of it takes of a frame. Said every half minute. */
struct FCost
{
    uint64 Frame = 0, Now = 0, All = 0, Worst = 0;
    int32 Frames = 0, Steps = 0, Near = 0, Rays = 0, Spared = 0, Thuds = 0, Sides = 0;
    double Said = -1.;
    const UWorld* World = nullptr;

    void Add(uint64 Took)
    {
        if (Frame != GFrameCounter) { Frame = GFrameCounter; ++Frames; Worst = FMath::Max(Worst, Now); Now = 0; }
        Now += Took; All += Took;
    }
    void Say(const UWorld* In)
    {
        const double Time = In->GetTimeSeconds();
        if (World != In || Time < Said) { *this = FCost(); World = In; Said = Time; return; }
        if (Time - Said < 30. || Frames < 1) return;
        UE_LOG(LogTemp, Display, TEXT("PALM_RIDE cost frames=%d cars=%.1f near=%.1f ms_per_frame=%.3f worst_ms=%.3f kerb_rays=%.1f ground_rays_spared=%.1f thuds=%d side_rays=%.1f"), Frames, float(Steps) / Frames,
            float(Near) / Frames, FPlatformTime::ToMilliseconds64(All) / Frames, FPlatformTime::ToMilliseconds64(Worst), float(Rays) / Frames, float(Spared) / Frames, Thuds, float(Sides) / Frames);
        *this = FCost(); World = In; Said = Time;
    }
};
FCost Cost;

struct FClock
{
    const uint64 Began = FPlatformTime::Cycles64();
    ~FClock() { Cost.Add(FPlatformTime::Cycles64() - Began); }
};

/** A tyre meets an edge, or the whole car comes down. The door of a car that shuts is the same short low knock, so slowed down it does for both; a heavy car sounds lower. */
void Thud(const UObject* In, const FVector& At, float Loud, float MassKg)
{
    if (GThuds == 0 || Loud < .05f) return;
    ++Cost.Thuds;
    UPalmSound::Play(In, TEXT("car_door_close"), At, Loud, .7f * FMath::Clamp(FMath::Pow(1450.f / FMath::Max(400.f, MassKg), .13f), .72f, 1.1f) * FMath::FRandRange(.95f, 1.05f));
}

/** What the log says of the car the player drives. */
struct FTold
{
    float Braked = -1.f, From = 0.f, Way = 1.f, Dive = 0.f, Back = 0.f, Side = -1.f, Stood = -1.f;
    int32 Swings = 0;
    float Leant = 0.f, Lean = 0.f, LeanG = 0.f, LeanKmh = 0.f;
    float Climbed = -1.f, Below = 0.f, Press = 0.f, Stretch = 0.f, Nod = 0.f, Side2 = 0.f, KerbKmh = 0.f;
    int32 First = 0;                        // the wheel that met the kerb first, and Below: how high it stood before
    FString Order;
    float Slid = -1.f, SlideKmh = 0.f, Turned = 0.f, Widest = 0.f;
    float Top = 0.f, Hop = 0.f;             // how high the body and a wheel went over the kerb
    float Left = -1.f, Sat = 0.f, Pull = 0.f;                   // since it pulled away, how far the nose came up, and how hard it pulled
    float Reach[4] = {};                    // how far each wheel went up into its arch and came down out of it again on that kerb
    float Struck = -1.f, StruckKmh = 0.f, LeftKmh = 0.f, Kmh = 0.f;     // since it ran into something, how fast it went before and after; Kmh: a step ago
    float Low = 0.f, High = 0.f, Tail = 0.f, Clear = 0.f, Hung = 0.f, Tips = 0.f;   // how far the nose went down and came up, how high the tail and the wheels under it flew and for how long
    int32 Rocked = 0;
};
}

struct FPalmRideState
{
    FPalmRideTune Tune;
    FPalmRideTune::EBuild Build = FPalmRideTune::EBuild::Plain;
    bool bHeft = false;                     // what the springs are like by now (palm.Ride.Heft)
    float Thrown = 0.f, Falls = 0.f;        // for so long after a kerb it still has to come down, and how fast it does, cm/s
    float Doors[2] = {}, DoorsWere[2] = {};                     // how far each of them stands open, now and a frame ago
    uint64 DoorsAt = 0;                     // the frame in which one was moved last
    FPalmRideBody Body;
    FPalmRideGround Ground;
    FPalmRideWheel Wheel[4];
    float Radius[4] = { 33.f, 33.f, 33.f, 33.f };
    float Hangs[4] = {};                    // how far each wheel is drawn from where it sits in the car
    float Met[4] = {};                      // the kerb each wheel met in the last step, cm
    bool bUp[4] = {};                       // one sees daylight under it: it hangs from the car, or a kerb has thrown it up
    bool bSide[4] = {};                     // each stands on its side only: on the edge of a kerb it runs along
    float Edgy = 0.f;                       // how long the tyres of a car nobody plays with still feel for an edge
    FVector At = FVector::ZeroVector, Speed = FVector::ZeroVector;      // after the last step
    float Hush = 0.f, Shake = 0.f, Idle = 0.f, Stood = 0.f;
    float Steer = 0.f;                      // how far the front wheels are drawn turned, radians
    float Takes = 0.f;                      // for so long at most he turns them from where they were left, with no more haste than one has at the wheel
    float Air = 0.f, Fell = 0.f;            // how long no wheel has touched the ground, and how fast it fell
    float Shiver = .18f, ShiverHz = 8.2f;   // degrees to either side, while the engine runs and the car stands
    float Pause = 0.f;                      // how long it still stands before it backs up
    PalmRide::FGears Gears;
    double Asked = -1.;                     // when he wanted to get out of it
    float Sat = 0.f, Rocks = 0.f;           // how much of him the seat carries, 0 to 1; how long the car still moves from it
    float Aside = 0.f;                      // on which side he sits, -1 to 1
    double SatAt = -1.;                     // when that was
    bool bBox = false;                      // parked since the map began: it stands as its box does, for nobody has looked for the road under it yet
    uint8 Level = 2, Blind = 0;
    bool bLaid = false;                     // it stands on its springs
    bool bFlat = false;
    bool bDraw = true, bDrawnStill = false;
    bool bSports = false, bLocked = false;
    float Lies = 0.f;                       // for how long it has lain on another car, no wheel on the ground
    FVector Kept = FVector::ZeroVector;     // where it was left standing without a driver,
    float Keeps = 0.f;                      // and how long it has been within 2 cm of that
    double Stepped = 0.;                    // when it was last awake
    struct FBears { TWeakObjectPtr<UPrimitiveComponent> What; FTransform At; };
    TArray<FBears> Bears;                   // the cars it lies on while it sleeps, and where they stood then
    FTimerHandle Wakes;                     // looks whether they still do
    bool bBorne = false;
    float Burn = 0.f, Burnt = 0.f;          // how hard the rear wheels spin on the spot, 0 to 1, and for how long
    float Hot = 0.f;                        // for so long the tyres still smoke from it
    float Looks = 0.f;                      // when it looks again whether it drives on sand
    bool bSand = false;
    PalmRide::FTold Told;

    /** While it brakes evenly the body does not move either, but it hangs by the nose: at rest it is only when the car has stood for a moment. */
    bool Rests() const { return Stood > .1f && Body.IsStill(); }
};

bool FPalmRide::On(const APalmVehicle& V)
{
    return PalmRide::GOn != 0 && V.Kind == EPalmVehicleKind::Car && V.RoadWheels.Num() == 4;
}

bool FPalmRide::Catches(const APalmVehicle& V)
{
    return PalmRide::GSlide != 0 && V.Driver && On(V);
}

float FPalmRide::Foot(APalmVehicle& V, float Pedal, float Along, float Dt)
{
    FPalmRideState* const S = V.Ride.Get();
    if (S && S->bLaid && V.Driver && On(V) && !V.IsBoarding())
    {
        // It lies on another car and no wheel has a road to pull at. What turns scrapes along what is under it, at a walking pace, and so it gets down again.
        const auto& Under = S->Ground.bUnder;
        S->Lies = !Under[0] && !Under[1] && !Under[2] && !Under[3] && FMath::Abs(V.VerticalSpeed) < 40.f ? S->Lies + Dt : 0.f;
        if (S->Lies > .3f && FMath::Abs(Pedal) > .1f && Along * FMath::Sign(Pedal) < 120.f)
            V.Road.Velocity += V.GetActorForwardVector().GetSafeNormal2D() * (Pedal * 200.f * Dt);
    }
    if (!S || !Catches(V)) return Pedal;
    if (Pedal > -.1f) S->Pause = 0.f;
    else if (Along > 60.f) S->Pause = .35f;         // he brakes: when the car stands it takes a moment to change into reverse, and in that moment the nose comes up
    else if (S->Pause > 0.f && Pedal * Along >= -5.f)
    {
        S->Pause -= Dt;
        return 0.f;
    }
    return Pedal;
}

void FPalmRide::Fit(const APalmVehicle& V, FPalmRideState& S)
{
    const auto& W = V.RoadWheels;
    const float Front = .5f * float(W[0].Rest.X + W[1].Rest.X), Rear = .5f * float(W[2].Rest.X + W[3].Rest.X);
    const float Track = .25f * float(FMath::Abs(W[0].Rest.Y) + FMath::Abs(W[1].Rest.Y) + FMath::Abs(W[2].Rest.Y) + FMath::Abs(W[3].Rest.Y));
    S.bHeft = PalmRide::GHeft != 0;
    S.Tune = (S.bHeft ? &FPalmRideTune::Hefty : &FPalmRideTune::Of)(S.Build, V.Road.MassKg, float(V.Dimensions.Z), S.Radius[0], Front, Rear, Track);
    if (V.ActorHasTag(TEXT("Calima")))
    {
        // The tyre crown has 8.5 cm of verified travel, including brake dive
        // and steering lock. Let the bump stops lift the shell, not the hub.
        // The simpler ride path has a different droop formula. Bound
        // both to 9 cm even on full steering lock (1.7 * 4.1 + 2).
        S.Tune.Travel = S.bHeft ? 6.4f : 4.1f;
        S.Tune.Droop = 9.f;
        S.Tune.BounceHz = 2.08f;
        S.Tune.NodHz = 2.02f;
        S.Tune.LeanHz = 2.36f;
        S.Tune.Damping = .52f;
        S.Tune.Rebound = .39f;
        S.Tune.Dive = 1.44f;
        S.Tune.Squat = 2.32f;
        S.Tune.Lean = 2.08f;
    }
    if (V.ActorHasTag(TEXT("PalmEV")))
    {
        // The damper stops and inner wheel housings leave 6 cm over
        // the crown, even with steering and the high-detail sidewall.
        const bool Pickup=V.Road.MassKg>2700.f;
        S.Tune.Travel = S.bHeft ? 4.4f : 2.9f;
        S.Tune.Droop = 6.8f;
        S.Tune.BounceHz = Pickup ? 1.71f : 2.01f;
        S.Tune.NodHz = Pickup ? 1.76f : 1.98f;
        S.Tune.LeanHz = Pickup ? 2.12f : 2.43f;
        S.Tune.Damping = .54f;
        S.Tune.Rebound = .43f;
        S.Tune.Dive = Pickup ? 1.26f : 1.10f;
        S.Tune.Squat = Pickup ? 1.60f : 1.46f;
        S.Tune.Lean = Pickup ? 1.93f : 1.67f;
    }
    // What sticks out far ahead of the front axle goes down with it, and what sticks out behind when it pulls away: either end of a bus would scrape along the road.
    if (S.bHeft)
    {
        const float Half = .5f * float(V.Dimensions.X);
        S.Tune.Dive = FMath::Min(S.Tune.Dive, 700.f / FMath::Max(100.f, Half - Front));
        S.Tune.Squat = FMath::Min(S.Tune.Squat, 1400.f / FMath::Max(100.f, Half + Rear));
        S.Tune.Nose = Half - S.Tune.Middle; S.Tune.Tail = Half + S.Tune.Middle;
    }
    S.Thrown = S.Falls = 0.f;
}

FPalmRideState& FPalmRide::Of(APalmVehicle& V)
{
    if (V.Ride.IsValid()) return *V.Ride;
    V.Ride = MakeShared<FPalmRideState>();
    FPalmRideState& S = *V.Ride;
    for (int32 I = 0; I < 4; ++I) S.Radius[I] = FMath::Clamp(float(V.RoadWheels[I].Rest.Z), V.WheelRadius * .65f, V.WheelRadius * 1.4f);
    const auto& W = V.RoadWheels;
    using EBuild = FPalmRideTune::EBuild;
    const bool bPolice = V.bPatrolUnit || V.ModelId.StartsWith(TEXT("Police"));
    const EBuild Build = S.Build = V.Road.TopSpeed >= 3400.f && !bPolice ? EBuild::Sports : V.Road.MassKg > 4500.f ? EBuild::Heavy : bPolice ? EBuild::Police : EBuild::Plain;
    Fit(V, S);
    S.bSports = Build == EBuild::Sports;
    if (S.bSports) { S.Shiver = .3f; S.ShiverHz = 6.2f; }
    else if (V.Road.MassKg > 2000.f) { S.Shiver = .22f; S.ShiverHz = 6.9f; }
    S.Level = PalmRide::LevelOf(PalmRide::AwayOf(V), V.Driver != nullptr);
    S.Blind = uint8(V.GetUniqueID() & 3);
    S.Steer = V.Road.SteerAngle;
    if (const USceneComponent* const Left = PalmRide::GLeft != 0 && S.Steer == 0.f && V.Parts.IsValidIndex(W[0].Part) ? V.Parts[W[0].Part].Get() : nullptr)
    {
        // How far it was left turned (Leave) one sees by the axle, for that does not go round with the wheel.
        const FVector Axle = -Left->GetRelativeRotation().Quaternion().GetRightVector();
        S.Steer = float(FMath::Atan2(-Axle.X, Axle.Y));
    }

    static TWeakObjectPtr<const UWorld> Where;
    static TSet<FString> Said;
    if (Where.Get() != V.GetWorld())
    {
        Where = V.GetWorld(); Said.Reset();
        FPalmSkid::Ready(V.GetWorld());         // while the picture is still black
        UE_LOG(LogTemp, Display, TEXT("PALM_RIDE start map=%s springs=%d slide=%d bumps=%d near_m=%.0f far_m=%.0f"), *V.GetWorld()->GetMapName(), PalmRide::GOn, PalmRide::GSlide, PalmRide::GBumps,
            PalmRide::NearBy * .01f, PalmRide::FarOff * .01f);
    }
    bool bTold = false;
    Said.Add(V.ModelId, &bTold);
    if (!bTold)
    {
        const TCHAR* Names[] = { TEXT("plain"), TEXT("sports"), TEXT("police"), TEXT("heavy") };
        UE_LOG(LogTemp, Display, TEXT("PALM_RIDE car id=%s build=%s kg=%.0f high_cm=%.0f base_cm=%.0f track_cm=%.0f bounce_hz=%.2f nod_hz=%.2f lean_hz=%.2f damping=%.2f dive_deg_g=%.2f squat_deg_g=%.2f lean_deg_g=%.2f travel_cm=%.1f heft=%d"),
            *V.ModelId, Names[int32(Build)], V.Road.MassKg, float(V.Dimensions.Z), 2.f * S.Tune.HalfBase, 2.f * S.Tune.HalfTrack, S.Tune.BounceHz, S.Tune.NodHz, S.Tune.LeanHz, S.Tune.Damping,
            S.Tune.Dive, S.Tune.Squat, S.Tune.Lean, S.Tune.Travel, S.bHeft ? 1 : 0);
    }
    return S;
}

void FPalmRide::Leave(APalmVehicle& V, float Turned)
{
    if (PalmRide::GLeft == 0 || !On(V) || V.Ride.IsValid()) return;
    for (const auto& Wheel : V.RoadWheels)
        if (Wheel.Rest.X > 0. && V.Parts.IsValidIndex(Wheel.Part) && V.Parts[Wheel.Part]) V.Parts[Wheel.Part]->SetRelativeRotation(FRotator(0., 180. + Turned, 0.));
}

bool FPalmRide::KnowsGround(APalmVehicle& V)
{
    FPalmRideState* S = V.Ride.Get();
    if (!S || !On(V)) return false;
    // Somebody may have set the car down elsewhere since: then it has to look.
    if (!S->bFlat || S->Level < 2 || V.Driver || ++S->Blind >= 4 || FVector::DistSquared(V.GetActorLocation(), S->At) > 4.) { S->Blind = 0; return false; }
    PalmRide::Cost.Spared += 4;
    return true;
}

void FPalmRide::Step(APalmVehicle& V, float Dt)
{
    if (Dt <= 0.f || !On(V)) return;
    UWorld* World = V.GetWorld();
    PalmRide::Cost.Say(World);
    const PalmRide::FClock Clock;
    FPalmRideState& S = Of(V);
    if (S.bHeft != (PalmRide::GHeft != 0)) Fit(V, S);
    Shut(V, S);
    const FTransform Car = V.GetActorTransform();
    const FRotator Box = V.GetActorRotation();
    const FVector P = Car.GetLocation(), Speed = V.Road.Velocity, Went = P - S.At;
    const FVector Forward = V.GetActorForwardVector().GetSafeNormal2D(), Right(-Forward.Y, Forward.X, 0.);
    const float U = float(FVector::DotProduct(Speed, Forward));
    const float Floor = float(P.Z - V.GroundOffset * Car.GetRotation().GetUpVector().Z);        // where the body would stand without springs
    const bool bFirst = !S.bLaid, bNew = bFirst || Went.SizeSquared() > FMath::Square(FMath::Max(Speed.Size(), S.Speed.Size()) * Dt + 120.);
    const bool bStruck = bFirst && !V.Driver && V.Route.IsEmpty() && !V.bPatrolUnit && !V.bResponding;          // parked since the map began: what moves it now ran into it
    const bool bNear = S.Level == 0;
    ++PalmRide::Cost.Steps;
    if (bNear) ++PalmRide::Cost.Near;
    if (bNew)
    {
        S.Body = FPalmRideBody();
        S.Body.Nod = float(Box.Pitch); S.Body.Lean = float(Box.Roll);
        S.Body.Z = Floor + S.Tune.Middle * FMath::Tan(FMath::DegreesToRadians(S.Body.Nod));
    }

    const float Bumps = bNear && PalmRide::GBumps != 0 ? FMath::Clamp((FMath::Abs(U) - 120.f) / 600.f, 0.f, 1.f) : 0.f;
    float Low = MAX_flt, High = -MAX_flt, Kerb = 0.f;
    int32 Meet = 0;
    FVector Where = FVector::ZeroVector;
    bool bFlat = FMath::Abs(V.VerticalSpeed) < 3.f && !V.Road.Crash.bActive;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmRideKerb), false, &V);
    if (V.Driver) Query.AddIgnoredActor(V.Driver);
    for (int32 I = 0; I < 4; ++I)
    {
        const auto& Wheel = V.RoadWheels[I];
        FPalmRideWheel& W = S.Wheel[I];
        const FVector Hub = Car.TransformPosition(Wheel.Rest - FVector(0, 0, V.GroundOffset));
        S.Met[I] = 0.f;
        S.Ground.bUnder[I] = Wheel.SupportNormal.Z > .58f;
        if (bNew || !bNear || !S.Ground.bUnder[I]) W.Forget();
        if (!S.Ground.bUnder[I]) { bFlat = false; S.Ground.Height[I] = W.Lift = W.Rides = S.Body.CornerZ(S.Tune, I) - 7.f; continue; }      // it hangs from the body
        const float Under = float(Wheel.SupportPoint.Z);
        Low = FMath::Min(Low, Under); High = FMath::Max(High, Under);
        bFlat = bFlat && Wheel.SupportNormal.Z > .9995f;
        S.Ground.Height[I] = W.Lift = Under;
        if (!bNear) { W.Rides = Under; continue; }

        // The tread meets a kerb before the middle of the wheel is over it, so it is looked for ahead as well.
        W.See(FVector2D(Hub), Under);
        if (FMath::Abs(U) > 40.f)
        {
            const float Reach = FPalmRideWheel::Reach(S.Radius[I]) * FMath::Sign(U);
            const FVector Ahead = Hub + Forward * Reach;
            FHitResult Edge;
            ++PalmRide::Cost.Rays;
            if (World->LineTraceSingleByObjectType(Edge, Ahead + FVector(0, 0, 24.), Ahead - FVector(0, 0, S.Radius[I] + 12.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) &&
                !Edge.bStartPenetrating && Edge.ImpactNormal.Z > .58f) W.See(FVector2D(Ahead), float(Edge.ImpactPoint.Z));
        }
        const float Upright = FMath::Min(1.f, float(Wheel.SupportNormal.Z));
        if (const float Met = W.Rest(FVector2D(Hub), FVector2D(Forward), S.Radius[I], Under, FMath::Sqrt(1.f - Upright * Upright) / Upright); Met > 0.f && Met < FPalmRideWheel::Climbs)
        {
            S.Met[I] = Met; Kerb = FMath::Max(Kerb, Met); Where += Wheel.SupportPoint; ++Meet;
            // At a walking pace a wheel only climbs it. From twenty on it is a blow that throws up the corner over it.
            if (const float Blow = S.Tune.Kick * FMath::Clamp((FMath::Abs(U) * .036f - 18.f) / 22.f, 0.f, 1.4f) * FMath::Clamp(Met / 16.f, .3f, 1.2f);
                S.bHeft && Blow > 5.f && FMath::Max(W.Lift, Under) > W.Level + 3.f)
            {
                S.Body.Throw(S.Tune, I, Blow);
                if (Blow > 45.f) { S.Thrown = 1.2f; S.Falls = 0.f; }
            }
        }
        const float Stands = S.bHeft ? W.Hop(Dt, W.Lift, S.Body.CornerZ(S.Tune, I) + .95f * S.Tune.Travel) : W.Lift;
        S.Ground.Height[I] = Stands + Bumps * PalmRide::Uneven(Hub);
    }
    S.bFlat = bFlat && High - Low < .6f;

    // An axle that meets a kerb, louder the faster it does, and the car that comes down after a jump.
    const float Mass = V.Road.MassKg, Ear = V.Driver ? 1.f : .8f;
    if (const float Fast = float(Speed.Size2D()); Meet > 0 && Fast > 110.f)
        PalmRide::Thud(World, Where / Meet, Ear * FMath::Clamp(Fast / 1300.f, .1f, .75f) * FMath::Clamp(Kerb / 12.f, .6f, 1.2f) * (Meet > 1 ? 1.f : .75f), Mass);
    S.Edgy = Meet > 0 || High - Low > 4.f ? 1.f : FMath::Max(0.f, S.Edgy - Dt);
    if (Low > High) { S.Air = bNew ? 0.f : S.Air + Dt; S.Fell = bNew ? 0.f : FMath::Min(S.Fell, V.VerticalSpeed); }
    else if (S.Air > 0.f)
    {
        if (bNear && S.Air > .12f && S.Fell < -200.f)
        {
            PalmRide::Thud(World, FVector(P.X, P.Y, Low), Ear * FMath::Clamp(-S.Fell / 700.f, .3f, 1.f), Mass * 2.f);
            if (V.Driver) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE landed id=%s air_s=%.2f fell_kmh=%.0f"), *V.ModelId, S.Air, -S.Fell * .036f);
        }
        S.Air = S.Fell = 0.f;
    }

    float Along = 0.f, Across = 0.f;
    if (bNew)
    {
        const FPalmRideBody Drawn = S.Body;
        S.Body.Rest(S.Tune, S.Ground);
        if (bFirst) { S.Body.Z = Drawn.Z; S.Body.Nod = Drawn.Nod; S.Body.Lean = Drawn.Lean; }           // it has been standing as its box does, and the springs take it from there
        S.Told = PalmRide::FTold();
        S.bLaid = true; S.bBox = S.bDrawnStill = false;
        FMemory::Memzero(S.Hangs);
    }
    if (S.bBox)             // now it has been looked for, a little higher or lower than the box says: the springs take the body there
    {
        FPalmRideBody Is;
        Is.Rest(S.Tune, S.Ground);
        S.Body.GroundZ = Is.GroundZ; S.Body.GroundNod = Is.GroundNod; S.Body.GroundLean = Is.GroundLean;
        S.bBox = false;
    }
    if (!bNew || bStruck)
    {
        // What it is given to feel is every change of its speed, a blow as well, and on a slope its own weight.
        const FVector Gain = (Speed - S.Speed) / Dt;
        Along = float(FVector::DotProduct(Gain, Forward)) + PalmRide::Slope(S.Body.GroundNod);
        Across = float(FVector::DotProduct(Gain, Right)) - PalmRide::Slope(S.Body.GroundLean);
        if (bStruck && Speed.SizeSquared() > 900.)
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE struck id=%s kmh=%.0f level=%d"), *V.ModelId, Speed.Size() * .036, int32(S.Level));
        if (V.Driver)
        {
            if (S.Gears.Turn(U / FMath::Max(1.f, V.Road.TopSpeed), FMath::Min(1.f, FMath::Abs(V.Road.Power)), Dt) && V.Road.LongAcceleration > 60.f)
                UE_LOG(LogTemp, Display, TEXT("PALM_RIDE gear id=%s gear=%d kmh=%.0f pull_g=%.2f"), *V.ModelId, S.Gears.Gear + 1, U * .036f, V.Road.LongAcceleration / 980.f);
            if (S.Gears.Since < (S.bHeft ? .22f : .16f)) Along -= (S.bHeft ? .8f : .55f) * FMath::Max(0.f, V.Road.LongAcceleration);       // a slow body needs a longer nudge
        }
        S.Body.bStands = PalmRide::GRebound != 0 && Speed.SizeSquared() < 900.;
        const float Shock = S.Body.Shock;
        if (S.bHeft) S.Body.Sway(Dt, S.Tune, S.Ground, Along, Across, S.Hush);
        else S.Body.Step(Dt, S.Tune, S.Ground, Along, Across, S.Hush);
        if (bNear && Shock < .4f && S.Body.Shock >= .4f) { S.Thrown = 1.2f; S.Falls = 0.f; }
    }
    if (S.Thrown > 0.f && !bNew)            // a kerb or a blow has thrown it up: one hears it when the springs are pressed together again
    {
        S.Thrown -= Dt;
        const float Rise = S.Body.Rise;
        S.Falls = FMath::Min(S.Falls, Rise);
        if (S.Falls < -32.f && Rise > .3f * S.Falls && S.Body.Z < S.Body.GroundZ + 2.f)
        {
            PalmRide::Thud(World, FVector(P.X, P.Y, Low), Ear * FMath::Clamp(-S.Falls / 130.f, .3f, .95f), Mass * 3.f);
            if (V.Driver) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE bottomed id=%s fell_cm_s=%.0f sunk_cm=%.1f kmh=%.0f"), *V.ModelId, -S.Falls, S.Body.GroundZ - S.Body.Z, FMath::Abs(U) * .036f);
            S.Thrown = S.Falls = 0.f;
        }
    }
    if (S.Shake > 0.f) { S.Body.NodRate -= 5.f * S.Shake; S.Body.LeanRate += 6.f * S.Shake; S.Shake = 0.f; S.bDrawnStill = false; if (S.bHeft) S.Stood = 0.f; }

    // The box may hang on an edge or lie in a ditch where the wheels find nothing: the body stays with it.
    const auto Within = [](float& Now, float& Rate, float Middle)
    {
        const float To = FMath::Clamp(Now, Middle - PalmRide::Turns, Middle + PalmRide::Turns);
        if (To != Now) { Now = To; Rate = 0.f; }
    };
    Within(S.Body.Nod, S.Body.NodRate, float(Box.Pitch));
    Within(S.Body.Lean, S.Body.LeanRate, float(Box.Roll));
    const float Off = S.Body.Z - S.Tune.Middle * FMath::Tan(FMath::DegreesToRadians(S.Body.Nod)) - Floor;
    const float Strays = S.bHeft ? PalmRide::Tossed : PalmRide::Strays;
    if (FMath::Abs(Off) > Strays) { S.Body.Z += FMath::Clamp(Off, -Strays, Strays) - Off; S.Body.Rise = V.VerticalSpeed; }

    S.Stood = Speed.SizeSquared() < 1. ? S.Stood + Dt : 0.f;
    // Jammed somewhere, held by its box and not by its springs: enough of it. It stays just as one has seen it all the while.
    const auto Stay = [](FPalmRideBody& B) { B.AimZ = B.Z; B.AimNod = B.Nod; B.AimLean = B.Lean; B.Rise = B.NodRate = B.LeanRate = 0.f; };
    if (S.Stood > 8.f && !S.Body.IsStill()) Stay(S.Body);
    // Left standing it goes to sleep twelve seconds after it last got anywhere, whatever still trembles in it. Woken up it has them all again:
    // a light push would otherwise be taken from it in the very next step.
    if (const double Now = World->GetTimeSeconds(); Now - S.Stepped > 1.5 * World->GetDeltaSeconds()) { S.Keeps = 0.f; }
    S.Stepped = World->GetTimeSeconds();
    if (V.Driver || V.IsBoarding() || !V.Route.IsEmpty() || V.bPatrolUnit || V.bResponding || V.Road.Crash.bActive || FVector::DistSquared(P, S.Kept) > 4.) { S.Kept = P; S.Keeps = 0.f; }
    else if ((S.Keeps += Dt) > 12.f)
    {
        const float Steer = V.Road.SteerAngle;
        V.Road.ResetMotion();
        V.Road.SteerAngle = Steer;
        V.VerticalSpeed = 0.f;
        if (!S.Body.IsStill()) Stay(S.Body);
        S.Stood = FMath::Max(S.Stood, 1.f);
    }
    // Asleep on another car it would stay up in the air when that one is driven off. While it sleeps somebody looks ten times a second whether what bears it is still there.
    const auto& Wheels = S.Ground.bUnder;
    const bool bBorne = !V.Driver && !V.IsBoarding() && !(Wheels[0] && Wheels[1] && Wheels[2] && Wheels[3]) && S.Rests();
    if (bBorne != S.bBorne)
    {
        S.bBorne = bBorne;
        S.Bears.Reset();
        World->GetTimerManager().ClearTimer(S.Wakes);
        if (bBorne)
        {
            FCollisionQueryParams Others(SCENE_QUERY_STAT(PalmRideBears), false, &V);
            TArray<FOverlapResult> Met;
            const FVector Boxed = V.Hull->GetScaledBoxExtent();
            World->OverlapMultiByChannel(Met, Car.TransformPosition(FVector(0., 0., -4.)), Car.GetRotation(), ECC_Pawn, FCollisionShape::MakeBox(FVector(Boxed.X - 2., Boxed.Y - 2., Boxed.Z)), Others);
            for (const FOverlapResult& One : Met)
                if (UPrimitiveComponent* What = One.GetComponent(); What && What->Mobility == EComponentMobility::Movable && !Cast<ACharacter>(What->GetOwner()))
                    S.Bears.Add({What, What->GetComponentTransform()});
        }
        if (S.Bears.Num() > 0)
            World->GetTimerManager().SetTimer(S.Wakes, FTimerDelegate::CreateWeakLambda(&V, [&V]
            {
                FPalmRideState* const Is = V.Ride.Get();
                if (!Is || V.IsActorTickEnabled()) return;          // awake it sees to itself
                bool bGone = false;
                for (const FPalmRideState::FBears& One : Is->Bears)
                {
                    const UPrimitiveComponent* const What = One.What.Get();
                    bGone |= !What || !What->IsCollisionEnabled() || FVector::DistSquared(What->GetComponentLocation(), One.At.GetLocation()) > 1. || What->GetComponentQuat().AngularDistance(One.At.GetRotation()) > .01;
                }
                const bool bTaken = V.IsHidden() || !V.GetActorEnableCollision() || FVector::DistSquared(V.GetActorLocation(), Is->At) > 4.;        // put away or put elsewhere: whoever did that wakes it
                if (!bGone && !bTaken) return;
                Is->bBorne = false;
                Is->Bears.Reset();
                if (!bTaken)
                {
                    Is->Stood = Is->Keeps = 0.f;
                    V.SetActorTickEnabled(true);
                    UE_LOG(LogTemp, Display, TEXT("PALM_RIDE wakes id=%s"), *V.ModelId);
                }
                V.GetWorldTimerManager().ClearTimer(Is->Wakes);
            }), .1f, true);
    }
    S.At = P; S.Speed = Speed;
    if (V.WantsOutUntil < 0.) { S.Hush = 0.f; S.Asked = -1.; }
    if (V.Driver) Tell(V, S, Dt, Along, Across);
}

void FPalmRide::Body(APalmVehicle& V, float Dt)
{
    FPalmRideState* S = V.Ride.Get();
    if (!S || !S->bLaid) return;
    const PalmRide::FClock Clock;
    const float Away = PalmRide::AwayOf(V);
    S->Level = PalmRide::LevelOf(Away, V.Driver != nullptr);
    S->Idle += Dt;

    // What holds the car also holds its power back (PalmRoadDynamics), so nothing moves but the wheels.
    const bool bBurns = PalmRide::GBurn != 0 && S->bSports && S->Level == 0 && V.Driver && !V.IsBoarding() && V.bBrake && V.Throttle > .85f && S->Speed.SizeSquared() < 3600.;
    S->Hot = bBurns ? 1.5f : FMath::Max(0.f, S->Hot - Dt);
    if (bBurns || S->Burn > 0.f)
    {
        S->Burn = FMath::FInterpConstantTo(S->Burn, bBurns ? 1.f : 0.f, Dt, bBurns ? 2.f : 3.5f);
        S->Burnt += Dt;
        if (S->Burn <= 0.f)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE burn id=%s secs=%.1f kmh=%.0f"), *V.ModelId, S->Burnt, S->Speed.Size() * .036);
            S->Burnt = 0.f;
        }
    }

    // Close by one sees that an engine runs: a row of cars at a red light is no photograph. Not from inside the car, for there it is the whole picture that would tremble.
    float Shakes = 0.f;
    if (PalmRide::GIdle != 0 && Away < PalmRide::Closest && (V.Driver ? !V.IsBoarding() && !PalmRide::FromInside(V, V.Dimensions) : !V.Route.IsEmpty() || V.bResponding))
        Shakes = (S->Shiver + .5f * S->Burn) * (1.f - FMath::Clamp(float(S->Speed.Size()) / 260.f, 0.f, 1.f));

    // Nothing to draw anew for a car that stands still, and far off every fourth frame will do.
    const bool bStill = !V.Driver && Shakes <= 0.f && S->Rests();
    S->bDraw = bStill ? !S->bDrawnStill : S->Level < 2 || ((uint32(GFrameCounter) + V.GetUniqueID()) & 3) == 0;
    if (!S->bDraw)
    {
        if (bStill) S->Idle = 0.f;
        return;
    }
    S->bDrawnStill = bStill;

    float Nod = S->Body.Nod, Lean = S->Body.Lean;
    if (Shakes > 0.f)
    {
        const float T = float(FMath::Fmod(V.GetWorld()->GetTimeSeconds() * S->ShiverHz + (V.GetUniqueID() & 63) * .37, 1000.)) * UE_TWO_PI;
        Lean += Shakes * (.7f * FMath::Sin(T) + .3f * FMath::Sin(T * 1.71f)) * (.8f + .2f * FMath::Sin(T * .07f));
        Nod += Shakes * .35f * FMath::Sin(T * .5f + 2.1f);
    }

    const FTransform Car = V.GetActorTransform();
    const FQuat Turn = Car.GetRotation().Inverse() * FRotator(Nod, V.GetActorRotation().Yaw, Lean).Quaternion();
    const double Z = S->Body.Z - S->Tune.Middle * FMath::Tan(FMath::DegreesToRadians(S->Body.Nod));
    const FVector Place(0., 0., (Z - Car.GetLocation().Z) / FMath::Max(.5, Car.GetRotation().GetUpVector().Z));
    // It turns about the height of the hubs, so that the wheels stay in the middle of their arches.
    V.ModelRoot->SetRelativeLocationAndRotation(Place + (FVector::UpVector - Turn.GetUpVector()) * S->Radius[0], Turn);
}

void FPalmRide::Wheels(APalmVehicle& V)
{
    FPalmRideState* S = V.Ride.Get();
    if (!S || !S->bLaid || !S->bDraw) return;
    const PalmRide::FClock Clock;
    const float Dt = FMath::Min(S->Idle, .25f);
    S->Idle = 0.f;
    const FTransform Car = V.GetActorTransform(), Frame = V.ModelRoot->GetComponentTransform();
    const FQuat Against = Frame.GetRotation().Inverse() * Car.GetRotation();            // the wheels stand as the road does, not as the body leans
    const FVector Forward = V.GetActorForwardVector().GetSafeNormal2D(), Right(-Forward.Y, Forward.X, 0.);
    const float U = float(FVector::DotProduct(V.Road.Velocity, Forward)), Aside = float(FVector::DotProduct(V.Road.Velocity, Right));
    // While he gets in or out the front wheels stay as they were left. Then they go round to where he holds them, and do not jump there.
    // When nobody holds them it is the road that turns them straight, as fast as the car rolls.
    const bool bAlone = PalmRide::GLeft != 0 && !V.Driver && V.Route.IsEmpty() && !V.bPatrolUnit && !V.bResponding;
    if (!V.IsBoarding())
    {
        S->Steer = FMath::FInterpConstantTo(S->Steer, V.Road.SteerAngle, Dt, bAlone ? FMath::Min(3.f, FMath::Abs(U) / 400.f) : S->Takes > 0.f ? .55f : 3.f);
        S->Takes = S->Steer == V.Road.SteerAngle ? 0.f : FMath::Max(0.f, S->Takes - Dt);
    }
    float SinSteer, CosSteer;
    FMath::SinCos(&SinSteer, &CosSteer, V.Road.SteerAngle);
    for (int32 I = 0; I < 4; ++I)
    {
        const auto& Wheel = V.RoadWheels[I];
        const FVector Hub = Car.TransformPosition(Wheel.Rest - FVector(0, 0, V.GroundOffset));
        const bool bFront = Wheel.Rest.X > 0.;
        FPalmRideWheel& W = S->Wheel[I];

        float Stands = S->bHeft ? W.Rides : W.Lift, Road = W.Lift;
        const FVector& N = Wheel.SupportNormal;
        if (N.Z > .9f)      // on a slope it leans on the ground beside the point straight under it; near by it has found that out by itself
        {
            const float Least = float(Wheel.SupportPoint.Z) + S->Radius[I] * (1.f / float(N.Z) - 1.f), Falls = float(((Hub.X - Wheel.SupportPoint.X) * N.X + (Hub.Y - Wheel.SupportPoint.Y) * N.Y) / N.Z);
            Stands = FMath::Max(Stands, Least) - Falls; Road = FMath::Max(Road, Least) - Falls;
        }
        float Hangs = FMath::Clamp(Stands + S->Radius[I] - float(Hub.Z), S->Hangs[I] - (S->bHeft ? 420.f : 260.f) * Dt, S->Hangs[I] + 900.f * Dt);
        const float Seat = S->Body.CornerZ(S->Tune, I) + S->Radius[I] - float(Hub.Z);           // never deeper into the arch or further out of it than the springs let it
        // In a hard stop the rear wheels still reach the road. When the tail flies up further than that they come along with it, and one sees daylight under the tyres.
        Hangs = S->bHeft ? FMath::Clamp(Hangs, Seat - S->Tune.Droop, Seat + 1.1f * S->Tune.Travel + .5f) : FMath::Clamp(Hangs, Seat - 1.7f * S->Tune.Travel - 2.f, Seat + 1.3f * S->Tune.Travel + 1.f);
        S->Hangs[I] = Hangs;
        S->bUp[I] = S->bHeft && S->Ground.bUnder[I] && float(Hub.Z) + Hangs - S->Radius[I] - Road > (S->bUp[I] ? .8f : 2.f);

        // Each rolls as far as its own piece of road, the outer ones further than the inner ones. The hand brake holds the rear ones.
        float Goes = U - V.Road.YawRate * float(Wheel.Rest.Y);
        if (bFront) Goes = Goes * CosSteer + (Aside + V.Road.YawRate * float(Wheel.Rest.X)) * SinSteer;
        const float Rolls = FMath::RadiansToDegrees(Goes / S->Radius[I]);
        const float Rate = bFront ? Rolls : S->Burn > 0.f ? FMath::Max(Rolls, 2400.f * S->Burn) : V.Road.Handbrake > .35f ? 0.f : Rolls;
        // A wheel that is locked stands though the car goes on, and one that spins is ahead of it.
        const auto& Tyres = V.Road.Tyres;
        const float Slips = !Tyres.bOn || S->Burn > 0.f ? 0.f : FMath::Clamp(FMath::Max(Tyres.Loose[bFront ? 0 : 1] * 4.f, FMath::Abs(Tyres.Rolls[bFront ? 0 : 1] - U) / 150.f - .4f), 0.f, 1.f);
        W.Rate = FMath::FInterpConstantTo(W.Rate, FMath::Lerp(Rate, FMath::RadiansToDegrees(Tyres.Rolls[bFront ? 0 : 1] / S->Radius[I]), Slips), Dt, FMath::Lerp(9500.f, 26000.f, Slips));
        W.Turn = FMath::Fmod(W.Turn + W.Rate * Dt, 360.f);

        const float Side = FMath::Sign(float(Wheel.Rest.Y));
        FQuat Spin = FRotator(-W.Turn, bFront ? FMath::RadiansToDegrees(S->Steer) : 0.f, 0.f).Quaternion() * FRotator(0, 180, 0).Quaternion();
        if (Wheel.Damage > 0.f) Spin = FRotator(0, Side * Wheel.Damage * 4.f, Side * Wheel.Damage * 10.f).Quaternion() * Spin;
        const FVector Misalignment(0, -Side * Wheel.Damage * 5.f, -Wheel.Damage * 4.f);
        V.Parts[Wheel.Part]->SetRelativeLocationAndRotation(Frame.InverseTransformPosition(Hub + FVector(0, 0, Hangs)) + Misalignment, Against * Spin);
    }
    if (S->Level == 0) Rub(V, *S, Dt);
}

bool FPalmRide::Broad(APalmVehicle& V, int32 I, const FVector& Hub, float Radius, const FCollisionQueryParams& Query, FHitResult& Floor, bool bHit)
{
    FPalmRideState* const S = V.Ride.Get();
    if (!S || I < 0 || I > 3 || PalmRide::GBroad == 0 || !On(V) || S->Level > 0 || !(V.Driver || S->Edgy > 0.f)) return bHit;
    // Up on an edge it stays there a little longer than it takes to get there, or it would tremble between the two.
    const FVector Aside = V.GetActorRightVector().GetSafeNormal2D() * (Radius * (S->bSide[I] ? .34 : .25));
    const float Middle = bHit && Floor.ImpactNormal.Z > .58f ? float(Floor.ImpactPoint.Z) : -MAX_flt;
    float Highest = Middle;
    bool bSide = false;
    for (const double Side : { -1., 1. })
    {
        FHitResult Hit;
        ++PalmRide::Cost.Sides;
        const FVector At = Hub + Aside * Side;
        if (!V.GetWorld()->LineTraceSingleByObjectType(Hit, At + FVector(0, 0, 32.), At - FVector(0, 0, Radius + 42.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) continue;
        const float Is = float(Hit.ImpactPoint.Z);
        if (Hit.bStartPenetrating || Hit.ImpactNormal.Z <= .58f || Is < Highest + 2.f || (Middle > -MAX_flt && Is > Middle + FPalmRideWheel::Climbs)) continue;
        Highest = Is; bSide = bHit = true;
        Floor = Hit;
        Floor.ImpactPoint = FVector(Hub.X, Hub.Y, Is);
    }
    S->bSide[I] = bSide;
    return bHit;
}

float FPalmRide::Away(const APalmVehicle& Car) { return PalmRide::AwayOf(Car); }

float FPalmRide::Burns(const APalmVehicle& V)
{
    const FPalmRideState* const S = V.Ride.Get();
    return S ? S->Burn : 0.f;
}

bool FPalmRide::Stands(const APalmVehicle& V, int32 I, FPalmRideStand& Is)
{
    if (!V.RoadWheels.IsValidIndex(I) || !V.Parts.IsValidIndex(V.RoadWheels[I].Part) || !V.Parts[V.RoadWheels[I].Part]) return false;
    const auto& Wheel = V.RoadWheels[I];
    Is = FPalmRideStand();
    Is.Hub = V.Parts[Wheel.Part]->GetComponentLocation();
    Is.bDown = Wheel.SupportNormal.Z > .58f;
    if (Is.bDown)
    {
        Is.Up = Wheel.SupportNormal;
        Is.Where = FVector(Is.Hub.X, Is.Hub.Y, Wheel.SupportPoint.Z - ((Is.Hub.X - Wheel.SupportPoint.X) * Is.Up.X + (Is.Hub.Y - Wheel.SupportPoint.Y) * Is.Up.Y) / Is.Up.Z);
    }
    Is.Load = Is.bDown ? 1.f : 0.f;
    const FVector Forward = V.GetActorForwardVector().GetSafeNormal2D();
    const float U = float(FVector::DotProduct(V.Road.Velocity, Forward));
    Is.Rate = FMath::RadiansToDegrees(U / FMath::Max(10.f, float(Wheel.Rest.Z)));
    Is.Brake = FMath::Abs(U) > 30.f ? FMath::Max(0.f, -V.Road.LongAcceleration * FMath::Sign(U) / 980.f) : 0.f;
    const FPalmRideState* const S = I < 4 && On(V) ? V.Ride.Get() : nullptr;
    if (!S || !S->bLaid) return true;
    Is.Rate = S->Wheel[I].Rate;
    if (S->bUp[I] || (S->bHeft && S->Wheel[I].Flies())) { Is.bDown = false; Is.Load = 0.f; }
    if (!Is.bDown) return true;
    // The springs give about eleven centimetres under the weight of the car itself. On the way out soft ones go further, until the wheel hangs from the car and nothing is left of it.
    const float Press = S->Ground.Height[I] - S->Body.CornerZ(S->Tune, I);
    Is.Load = FMath::Clamp(1.f + Press / (S->bHeft && Press < 0.f ? S->Tune.Droop : 11.f), 0.f, 2.4f);
    const float Off = S->Wheel[I].Leans, R = S->Radius[I];
    if (S->Level > 0 || S->Wheel[I].Lift < Wheel.SupportPoint.Z + .4f || FMath::Abs(Off) >= R) return true;
    const FVector Edge = Forward * Off + FVector(0., 0., S->Wheel[I].Lift + R - FMath::Sqrt(R * R - Off * Off) - Is.Hub.Z);       // from the middle of the wheel
    Is.Where = Is.Hub + Edge;
    Is.Up = (Forward * -Off + FVector(0., 0., FMath::Sqrt(R * R - Off * Off))) / R;
    return true;
}

void FPalmRide::Rub(const APalmVehicle& V, FPalmRideState& S, float Dt)
{
    const auto& R = V.Road;
    const float Fast = float(R.Velocity.Size2D()), U = float(FVector::DotProduct(R.Velocity, V.GetActorForwardVector()));
    // As the tyres squeal (PalmCarSound), so they smoke: the rear ones under the hand brake and when the tail comes round, the front ones in a hard stop.
    // The traffic stops hard at many a light, so of its cars only the one that stands on the brake for its life.
    // On a wet road nobody slows down that hard: there the wheels themselves say that they stand.
    S.bLocked = R.Tyres.Loose[0] > .5f ? Fast > 120.f : R.LongAcceleration * FMath::Sign(U) < (V.Driver ? -700.f : -880.f) && Fast > (S.bLocked ? 300.f : 900.f);
    const float Aside = FMath::Abs(float(FVector::DotProduct(R.Velocity, V.GetActorRightVector())) - R.YawRate * R.RearAxle);
    float Rear = Fast < 250.f ? 0.f : FMath::Max(FMath::Clamp((Aside - 220.f) / 450.f, 0.f, 1.f), R.Handbrake > .5f ? .8f : 0.f);
    // The whole cloud belongs to a real slide. Who drives off or stops in a hurry leaves a wisp, or the street would be white all day.
    float Smokes = 1.f;
    if (Rear < .5f && S.bSports && V.Throttle > .85f && U > 20.f && U < 420.f && R.LongAcceleration > 420.f)        // more power than grip
    {
        Rear = .5f;
        if (S.Hot <= 0.f) Smokes = .35f;
    }
    if (S.Burn > .25f) Rear = FMath::Max(Rear, .75f * S.Burn);
    const float Front = S.bLocked ? .45f : 0.f;
    const auto Under = [&V](int32 I)
    {
        const FVector Hub = V.GetActorTransform().TransformPosition(V.RoadWheels[I].Rest - FVector(0, 0, V.GroundOffset));
        return FVector(Hub.X, Hub.Y, V.RoadWheels[I].SupportPoint.Z);
    };
    // The front wheels plough, the rear ones throw it up.
    const float Throws = FMath::Max(FMath::GetMappedRangeValueClamped(FVector2f(350.f, 1500.f), FVector2f(0.f, 1.f), Fast), S.Burn);
    const bool bRolls = Fast > 60.f;
    if (!bRolls && Throws <= 0.f) S.bSand = false;
    else if ((S.Looks -= Dt) <= 0.f)
    {
        const bool bWas = S.bSand;
        S.Looks = .3f;
        S.bSand = V.RoadWheels[2].SupportNormal.Z > .8f && FPalmSkid::IsSand(V, Under(2)) && FPalmBeachFleet::IsBeach(V, Under(2));
        if (S.bSand && !bWas) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE sand id=%s kmh=%.0f at=(%.0f,%.0f)"), *V.ModelId, Fast * .036f, Under(2).X, Under(2).Y);
    }
    for (int32 I = 2; I < 4; ++I)
    {
        if (V.RoadWheels[I].SupportNormal.Z < .8f || S.bUp[I]) continue;         // a wheel in the air leaves nothing on the road
        if (S.bSand && Throws > 0.f) FPalmSkid::Dust(V, I, Under(I), R.Velocity, Throws, Dt);
        if (bRolls && (V.Driver || Away(V) < 2000.f)) FPalmSkid::Roll(V, I, Under(I), V.RoadWheels[I].SupportNormal, R.Velocity, S.bSand, Dt);      // the front wheels run in the same track
    }
    if (Rear <= 0.f && Front <= 0.f) return;
    // The smoke goes the way the tyre rubs: along with a car that slides, backwards from a wheel that spins.
    const FVector Speed = S.Burn > .25f ? R.Velocity - V.GetActorForwardVector() * (1400. * S.Burn) : R.Velocity;
    for (int32 I = 0; I < 4; ++I)
    {
        const auto& Wheel = V.RoadWheels[I];
        const float Slip = Wheel.Rest.X > 0. ? Front : Rear;
        if (Slip <= 0.f || Wheel.SupportNormal.Z < .8f || S.bUp[I]) continue;
        FPalmSkid::Wheel(V, I, Under(I), Wheel.SupportNormal, Speed, Slip, Dt, Wheel.Rest.X > 0. ? .5f : Smokes);
    }
}

void FPalmRide::Off(APalmVehicle& V)
{
    if (!V.Ride.IsValid()) return;
    V.Ride.Reset();
    V.ModelRoot->SetRelativeLocation(FVector(0, 0, -V.GroundOffset));
    UE_LOG(LogTemp, Display, TEXT("PALM_RIDE off id=%s"), *V.ModelId);
}

/** The seat carries him from the last hand's breadth on: 0 beside the car, 1 when he sits in it. */
float FPalmRide::Sits(const APalmVehicle& V)
{
    UPoseableMeshComponent* const Man = V.Rider;
    const USkinnedAsset* const Body = Man ? Man->GetSkinnedAsset() : nullptr;
    if (!Body) return 0.f;
    static const FName Pelvis(TEXT("pelvis"));
    FTransform Seat = FTransform::Identity;
    for (int32 Bone = Body->GetRefSkeleton().FindBoneIndex(Pelvis); V.SeatedBones.IsValidIndex(Bone); Bone = Body->GetRefSkeleton().GetParentIndex(Bone)) Seat *= V.SeatedBones[Bone];
    const FVector Now = Man->GetRelativeTransform().TransformPosition(Man->GetBoneLocationByName(Pelvis, EBoneSpaces::ComponentSpace));
    const FVector At = (Seat * V.BoardingSeat).GetLocation();
    FPalmRideState* const S = V.Ride.Get();
    if (!S || !S->bHeft) return 1.f - FMath::SmoothStep(4.f, 22.f, float(FVector::Dist(Now, At)));
    // Through the other door he sits down over there and then moves across: the car carries him all the way.
    const double Wide = FMath::Abs(At.Y);
    const FVector On(At.X, FMath::Clamp(Now.Y, -Wide, Wide), At.Z);
    S->Aside = FMath::Clamp(float(On.Y) / 36.f, -1.f, 1.f);
    return 1.f - FMath::SmoothStep(4.f, 22.f, float(FVector::Dist(Now, On)));
}

bool FPalmRide::Calm(APalmVehicle& V, float Dt)
{
    if (!On(V)) return false;
    const FPalmRideState* const Was = V.Ride.Get();
    const bool bMoved = Was && Was->bHeft && Was->bLaid && FVector::DistSquared(Was->At, V.GetActorLocation()) > 900.;          // put elsewhere while it slept: it is not to stand there as it did where it came from
    if (PalmRide::GWeight != 0 && (!Was || bMoved))
    {
        FPalmRideState& New = Of(V);
        if (bMoved)
        {
            New.Body = FPalmRideBody(); New.bDrawnStill = false;
            FMemory::Memzero(New.Hangs);
            for (FPalmRideWheel& W : New.Wheel) W.Forget();
        }
        const FTransform Car = V.GetActorTransform();
        for (int32 I = 0; I < 4; ++I) New.Ground.Height[I] = New.Wheel[I].Lift = New.Wheel[I].Rides = float(Car.TransformPosition(V.RoadWheels[I].Rest - FVector(0, 0, V.GroundOffset)).Z) - New.Radius[I];
        New.Body.Rest(New.Tune, New.Ground);
        New.At = Car.GetLocation(); New.Stood = 1.f;
        New.bLaid = New.bBox = true;
    }
    FPalmRideState* S = V.Ride.Get();
    if (!S || !S->bLaid) return false;
    S->Speed = FVector::ZeroVector;                 // it is held now, and is not to feel that as a blow when it is let go again
    Shut(V, *S);
    const float Total = FMath::Min(Dt, .1f);
    if (PalmRide::GWeight != 0)
    {
        const double Now = V.GetWorld()->GetTimeSeconds();
        const bool bGoesOn = Now - S->SatAt < .5;
        const float SatOver = S->Aside;
        const float Sat = Sits(V), Gains = bGoesOn ? Sat - S->Sat : 0.f, Light = FMath::Pow(1450.f / FMath::Max(700.f, V.Road.MassKg), .7f), Much = Gains * Light;
        const float Over = S->bHeft && bGoesOn ? Gains * S->Aside + .5f * Sat * (S->Aside - SatOver) : 0.f;           // to drop into a seat is more of a blow than to move over to the next one
        if (Gains != 0.f || Over != 0.f)
        {
            const float Gives = !S->bHeft ? 1.f : S->bSports ? 2.1f : 1.3f;              // the quicker a spring answers, the more it takes to see it give
            S->Body.Rise -= 30.f * Gives * Much;
            S->Body.LeanRate += S->bHeft ? 25.f * Gives * Light * Over : 21.f * Much * FMath::Clamp(float(V.BoardingSeat.GetLocation().Y) / 36.f, -1.f, 1.f);
            S->Rocks = S->bHeft ? 1.8f : 1.2f;
            if (S->bHeft) S->Stood = 0.f;           // it may have stood here for a minute, but it is moving again (see the end of Step)
            if ((Sat > .5f) != (S->Sat > .5f)) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE seat id=%s taken=%d box=%d"), *V.ModelId, Sat > .5f ? 1 : 0, S->bBox ? 1 : 0);
        }
        S->Sat = Sat; S->SatAt = Now;
    }
    // The box is held, and with it a car that lies on another one or hangs over an edge: what it lies on the wheels do not feel, and on two of them it would
    // fall over while the box stays where it is. It neither falls nor turns now. When it is let go it goes on from here (Step).
    int32 Down = 0;
    for (const bool bUnder : S->Ground.bUnder) Down += bUnder;
    if (Down < 3) { S->Body.Rise = S->Body.NodRate = S->Body.LeanRate = 0.f; S->Rocks = 0.f; return false; }
    S->Rocks = FMath::Max(0.f, S->Rocks - Total);
    if (S->Rests()) return false;
    S->Stood += Total;
    const int32 Steps = FMath::Max(1, FMath::CeilToInt(Total * 60.f - .1f));
    if (S->bHeft) for (int32 I = 0; I < Steps; ++I) S->Body.Sway(Total / Steps, S->Tune, S->Ground, PalmRide::Slope(S->Body.GroundNod), -PalmRide::Slope(S->Body.GroundLean), S->Rocks > 0.f ? 0.f : 1.f);
    else for (int32 I = 0; I < Steps; ++I) S->Body.Step(Total / Steps, S->Tune, S->Ground, PalmRide::Slope(S->Body.GroundNod), -PalmRide::Slope(S->Body.GroundLean), S->Rocks > 0.f ? .3f : 1.f);
    return true;
}

bool FPalmRide::Hushed(APalmVehicle& V)
{
    FPalmRideState* S = V.Ride.Get();
    if (!S || !S->bLaid || !On(V)) return true;
    S->Hush = 1.f;
    const double Now = V.GetWorld()->GetTimeSeconds();
    if (S->Asked < 0.) S->Asked = Now;
    if (Now - S->Asked > .9) return true;           // wedged somewhere or shoved about: that keeps nobody in
    // Near to where it hangs, and nothing pulls at it any more but its own weight on a slope.
    const float Sags = S->bHeft ? .2f : .15f;       // soft springs give more to a slope
    const auto Calms = [Sags](float Is, float Aim, float Ground, float Rate)
    {
        return FMath::Abs(Is - Aim) < .6f && FMath::Abs(Aim - Ground) < .3f + Sags * FMath::Abs(Ground) && FMath::Abs(Rate) < 5.f;
    };
    const FPalmRideBody& B = S->Body;
    return Calms(B.Nod, B.AimNod, B.GroundNod, B.NodRate) && Calms(B.Lean, B.AimLean, B.GroundLean, B.LeanRate) && FMath::Abs(B.Z - B.AimZ) < .6f && FMath::Abs(B.Rise) < 6.f;
}

bool FPalmRide::Settled(const APalmVehicle& V)
{
    const FPalmRideState* S = V.Ride.Get();
    return !S || !S->bLaid || !On(V) || (S->Rests() && S->bDrawnStill);
}

void FPalmRide::Started(APalmVehicle& V)
{
    if (!On(V)) return;
    FPalmRideState& S = Of(V);
    S.Shake = 1.f; S.Gears = PalmRide::FGears(); S.Takes = PalmRide::GLeft != 0 ? 1.2f : 0.f;
    FPalmSkid::Ready(V.GetWorld());
}

void FPalmRide::Door(APalmVehicle& V, float Side, float Open)
{
    if (FPalmRideState* const S = V.Ride.Get()) { S->Doors[Side < 0.f ? 0 : 1] = Open; S->DoorsAt = GFrameCounter; }
}

bool FPalmRide::ShutIn(const APalmVehicle& V)
{
    // In the frame in which it begins his figure is put into the seat for once, and the doors have not moved yet. No way in has him sit before half of it is over.
    if (V.BoardingPhase != APalmVehicle::EBoardingPhase::Enter || V.GetBoardingProgress() <= .5f) return false;
    if (!V.PackRow && V.ModelId == TEXT("Cabana")) return false;            // that one is open at the top
    const FPalmRideState* const S = V.Ride.Get();
    if (!S || S->Sat <= .5f) return false;
    for (const UStaticMeshComponent* const Leaf : {V.LeftDoor.Get(), V.RightDoor.Get()}) if (!Leaf || PalmDoorAjar::Of(*Leaf) > .02f) return false;
    return true;
}
/** One of the doors has fallen shut since the last frame. Only then one knows: while his way in or out is planned they are moved to and fro. */
void FPalmRide::Shut(APalmVehicle& V, FPalmRideState& S)
{
    const bool bNow = GFrameCounter <= S.DoorsAt + 1;
    for (int32 I = 0; I < 2; ++I)
    {
        const bool bShut = S.DoorsWere[I] > .02f && S.Doors[I] <= .02f;
        S.DoorsWere[I] = S.Doors[I];
        if (!bShut || !bNow || !S.bHeft || S.Level != 0) continue;
        // The car goes over to the other side, away from the door. If it is swinging under him already, the blow only makes it swing further.
        const float Way = FMath::Abs(S.Body.LeanRate) > 4.f ? FMath::Sign(S.Body.LeanRate) : I == 0 ? 1.f : -1.f;
        S.Body.LeanRate += Way * (S.bSports ? 16.f : 9.f) * FMath::Pow(1450.f / FMath::Max(700.f, V.Road.MassKg), .5f);
        S.Rocks = FMath::Max(S.Rocks, 1.2f);
        S.Stood = 0.f;
        S.bDrawnStill = false;
        if (V.Driver || V.IsBoarding()) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE door id=%s side=%s lean_deg=%.2f"), *V.ModelId, I == 0 ? TEXT("left") : TEXT("right"), S.Body.Lean - S.Body.GroundLean);
    }
}

void FPalmRide::Tell(const APalmVehicle& V, FPalmRideState& S, float Dt, float Along, float Across)
{
    PalmRide::FTold& T = S.Told;
    const FVector Forward = V.GetActorForwardVector().GetSafeNormal2D();
    const float U = float(FVector::DotProduct(V.Road.Velocity, Forward)), Kmh = float(V.Road.Velocity.Size2D()) * .036f;
    const float Nod = S.Body.Nod - S.Body.GroundNod, Lean = S.Body.Lean - S.Body.GroundLean;

    // To a stop, and how it swings when it stands.
    if (T.Braked < 0.f && FMath::Abs(U) > 250.f && Along * FMath::Sign(U) < -420.f)
    {
        T.Braked = 0.f; T.Way = FMath::Sign(U); T.From = Kmh; T.Dive = T.Back = 0.f; T.Side = T.Stood = -1.f; T.Swings = 0;
    }
    if (T.Braked >= 0.f)
    {
        const float N = Nod * T.Way;                            // backwards it is the tail that dips
        T.Braked += Dt; T.Dive = FMath::Min(T.Dive, N);
        if (FMath::Abs(U) < 12.f)
        {
            T.Stood = FMath::Max(T.Stood, 0.f) + Dt; T.Back = FMath::Max(T.Back, N);
            if (FMath::Abs(N) > .1f) { if (N * T.Side < 0.f) ++T.Swings; T.Side = N; }
        }
        const bool bGoesOn = T.Stood > 0.f && FMath::Abs(U) > 60.f;
        if (bGoesOn || T.Stood > 6.f || (T.Stood > .1f && S.Body.IsStill()))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE stop id=%s from_kmh=%.0f braked_s=%.2f dive_deg=%.2f back_deg=%.2f swings=%d %s_after_s=%.2f"), *V.ModelId, T.From, T.Braked - T.Stood, T.Dive, T.Back,
                T.Swings, bGoesOn ? TEXT("went_on") : TEXT("at_rest"), T.Stood);
            T.Braked = -1.f;
        }
        else if (T.Stood < 0.f && Along * T.Way > 0.f) T.Braked = -1.f;         // he let go of the pedal again
    }

    // Into something: how far the tail came up, for how long its wheels were in the air, and how often it rocked before it was quiet.
    if (T.Struck < 0.f && S.Body.Shock > .4f) { T.Struck = T.Low = T.High = T.Tail = T.Clear = T.Hung = T.Tips = 0.f; T.StruckKmh = T.Kmh; T.Rocked = 0; }
    if (T.Struck >= 0.f)
    {
        const float Up = FMath::Max(S.Body.CornerZ(S.Tune, 2) - S.Ground.Height[2], S.Body.CornerZ(S.Tune, 3) - S.Ground.Height[3]);
        T.Struck += Dt; T.Low = FMath::Min(T.Low, Nod); T.High = FMath::Max(T.High, Nod); T.Tail = FMath::Max(T.Tail, Up); T.Clear = FMath::Max(T.Clear, Up - S.Tune.Droop);
        if (S.bUp[2] || S.bUp[3]) T.Hung += Dt;
        if (T.Struck < .3f) T.LeftKmh = Kmh;
        if (FMath::Abs(S.Body.NodRate) > 3.f) { if (S.Body.NodRate * T.Tips < 0.f) ++T.Rocked; T.Tips = S.Body.NodRate; }
        if (T.Struck > 2.6f)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE blow id=%s kmh=%.0f>%.0f dive_deg=%.1f back_deg=%.1f tail_up_cm=%.0f wheels_off_cm=%.0f off_s=%.2f turned=%d"), *V.ModelId, T.StruckKmh, T.LeftKmh, T.Low, T.High,
                T.Tail, FMath::Max(0.f, T.Clear), T.Hung, T.Rocked);
            T.Struck = -1.f;
        }
    }
    T.Kmh = Kmh;

    // Away from a stand: how far the nose comes up in the first second and a half.
    if (T.Left < 0.f && U >= 0.f && U < 60.f && Along > 150.f) { T.Left = T.Sat = T.Pull = 0.f; }
    if (T.Left >= 0.f)
    {
        T.Left += Dt; T.Sat = FMath::Max(T.Sat, Nod); T.Pull = FMath::Max(T.Pull, Along / 980.f);
        if (T.Left > 1.5f || Along < -200.f)
        {
            if (T.Left > .5f) UE_LOG(LogTemp, Display, TEXT("PALM_RIDE away id=%s squat_deg=%.2f pull_g=%.2f kmh=%.0f"), *V.ModelId, T.Sat, T.Pull, Kmh);
            T.Left = -1.f;
        }
    }

    if (FMath::Abs(Lean) > 1.f || T.Leant > 0.f)
    {
        T.Leant += Dt;
        if (FMath::Abs(Lean) > FMath::Abs(T.Lean)) { T.Lean = Lean; T.LeanG = Across / 980.f; T.LeanKmh = Kmh; }
        if (FMath::Abs(Lean) < .5f || Lean * T.Lean < 0.f)
        {
            if (T.Leant > .4f)
                UE_LOG(LogTemp, Display, TEXT("PALM_RIDE bend id=%s lean_deg=%.2f to=%s g=%.2f kmh=%.0f for_s=%.2f"), *V.ModelId, FMath::Abs(T.Lean), T.Lean > 0.f ? TEXT("right") : TEXT("left"), T.LeanG,
                    T.LeanKmh, T.Leant);
            T.Leant = T.Lean = 0.f;
        }
    }

    for (int32 I = 0; I < 4; ++I)
    {
        if (S.Met[I] > 0.f)
        {
            if (T.Climbed < 0.f) { T.Order.Reset(); T.First = I; T.Below = S.Wheel[I].Level; T.Press = T.Stretch = T.Nod = T.Side2 = T.Top = T.Hop = 0.f; T.KerbKmh = Kmh; FMemory::Memzero(T.Reach); }
            T.Climbed = 0.f;
            T.Order += FString::Printf(TEXT("%s%s"), T.Order.IsEmpty() ? TEXT("") : TEXT(","), PalmRide::Corner[I]);
        }
        if (T.Climbed < 0.f || !S.Ground.bUnder[I]) continue;
        const float Press = S.Ground.Height[I] - S.Body.CornerZ(S.Tune, I);
        T.Press = FMath::Max(T.Press, Press); T.Stretch = FMath::Max(T.Stretch, -Press);
        T.Reach[I] = FMath::Max(T.Reach[I], S.Wheel[I].Rides - T.Below); T.Hop = FMath::Max(T.Hop, S.Wheel[I].Rides - S.Wheel[I].Lift);
    }
    if (T.Climbed >= 0.f)
    {
        T.Climbed += Dt; T.Top = FMath::Max(T.Top, S.Body.Z - T.Below);
        if (FMath::Abs(S.Body.Nod) > FMath::Abs(T.Nod)) T.Nod = S.Body.Nod;
        if (FMath::Abs(S.Body.Lean) > FMath::Abs(T.Side2)) T.Side2 = S.Body.Lean;
        if (T.Climbed > 1.2f)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE kerb id=%s step_cm=%.1f kmh=%.0f wheels=%s press_cm=%.1f stretch_cm=%.1f most_nod_deg=%.2f most_lean_deg=%.2f wheels_up_cm=%.0f,%.0f,%.0f,%.0f hop_cm=%.1f body_up_cm=%.1f"), *V.ModelId, float(V.RoadWheels[T.First].SupportPoint.Z) - T.Below, T.KerbKmh, *T.Order,
                T.Press, T.Stretch, T.Nod, T.Side2, T.Reach[0], T.Reach[1], T.Reach[2], T.Reach[3], T.Hop, T.Top);
            T.Climbed = -1.f;
        }
    }

    float Beta = 0.f;
    const float Aside = float(FVector::DotProduct(V.Road.Velocity, FVector(-Forward.Y, Forward.X, 0.)));
    const float Slide = V.Road.Sliding(U, Aside, Beta);
    if (T.Slid < 0.f && Slide > .3f) { T.Slid = T.Turned = T.Widest = 0.f; T.SlideKmh = Kmh; }
    if (T.Slid >= 0.f)
    {
        T.Slid += Dt; T.Turned += FMath::RadiansToDegrees(V.Road.YawRate * Dt); T.Widest = FMath::Max(T.Widest, FMath::Abs(FMath::RadiansToDegrees(Beta)));
        if (Slide <= 0.f)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_RIDE slide id=%s from_kmh=%.0f to_kmh=%.0f turned_deg=%.0f widest_deg=%.0f for_s=%.2f caught=%d"), *V.ModelId, T.SlideKmh, Kmh, T.Turned, T.Widest, T.Slid,
                Kmh > 6.f ? 1 : 0);
            T.Slid = -1.f;
        }
    }
}
