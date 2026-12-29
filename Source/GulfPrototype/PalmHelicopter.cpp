#include "PalmVehicle.h"
#include "PalmHeliFlight.h"
#include "PalmSound.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmPopulation.h"
#include "PalmPortHud.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/EngineVersionComparison.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Particles/ParticleSystem.h"
#include "Particles/ParticleSystemComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

// 5.9 moved Cascade into a plugin and its emitter calls with it; UGameplayStatics only forwards them until they are removed.
#if UE_VERSION_OLDER_THAN(5, 9, 0)
using FPalmEmitters = UGameplayStatics;
#else
#include "CascadeFunctionLibrary.h"
using FPalmEmitters = UCascadeFunctionLibrary;
#endif

static TAutoConsoleVariable<int32> CVarPalmHeliFlight(TEXT("palm.HeliFlight"), 0,
    TEXT("1: the helicopter flies as in the Unity game (rotor wind-up, the machine tilts to move, hover hold, sprung skids). 0: today's flight (nothing of the port runs). J in a helicopter switches it."));
static TAutoConsoleVariable<int32> CVarPalmHeliTrace(TEXT("palm.HeliFlight.Trace"), 0,
    TEXT("1: the original's telemetry line twice a second (PALM_HELI t=...). 2: also one row per step of the flight (PALM_HELI_ROW; measurement). While it is not 0 the flight's noise is off (no life in the hover), so that another stepper can reproduce the rows."));

static TAutoConsoleVariable<float> CVarPalmHeliCeiling(TEXT("palm.HeliFlight.Ceiling"), 120.f,
    TEXT("The new flight's ceiling in metres above sea level (the Unity game: 320; today's helicopter: 120). Read every step."));

static TAutoConsoleVariable<int32> CVarPalmHeliDisc(TEXT("palm.HeliFlight.Disc"), 1,
    TEXT("1: above about 60 % rotor speed the main rotor's blades are hidden behind a blur disc with the blades' smear. 2: the disc is drawn and the blades stay drawn under it at today's rate (the rotor is never missing from the side). 0: no disc, the blades are drawn at every speed (state A's picture). Only with palm.HeliFlight 1."));

static TAutoConsoleVariable<int32> CVarPalmHeliDiscTail(TEXT("palm.HeliFlight.Disc.Tail"), 0,
    TEXT("1: the tail rotor too is hidden behind a blur disc at speed. 0: the tail rotor's blades stay drawn at every speed, the disc is on the main rotor only. Only with palm.HeliFlight.Disc 1."));
static TAutoConsoleVariable<float> CVarPalmHeliDiscGain(TEXT("palm.HeliFlight.Disc.Gain"), 1.f,
    TEXT("Opacity of the rotor's blur disc: 1 = as built (about 12 % of the disc on average seen from above). Read every frame."));
static TAutoConsoleVariable<float> CVarPalmHeliDiscTips(TEXT("palm.HeliFlight.Disc.Tips"), .35f,
    TEXT("How much of the blades' pale painted tips shows inside the main disc's smears (the material's TipWeight): 0.35 as state B; towards 1 the tips draw pale arcs that read over a dark background. Read every frame."));

static TAutoConsoleVariable<float> CVarPalmHeliDiscTone(TEXT("palm.HeliFlight.Disc.Tone"), .005f,
    TEXT("How dark the rotor's blur disc is: the albedo of its grey (the blades of the model are near-black; 0.045 was state B's and turns orange-brown in the low sun). Read every frame."));

static TAutoConsoleVariable<int32> CVarPalmHeliLights(TEXT("palm.HeliFlight.Lights"), 1,
    TEXT("1: navigation lamps (red left, green right), a white double strobe at the tail and a red beacon under the belly while the rotor turns. 0: none. Only with palm.HeliFlight 1."));
static TAutoConsoleVariable<float> CVarPalmHeliLightsGain(TEXT("palm.HeliFlight.Lights.Gain"), 1.f,
    TEXT("How bright the helicopter's lamps are: 1 = as built (they follow the sun's strength). Read every frame."));
static TAutoConsoleVariable<int32> CVarPalmHeliWash(TEXT("palm.HeliFlight.Wash"), 1,
    TEXT("1: the rotor raises dust near the ground (rotor wash). 0: none. Only with palm.HeliFlight 1."));
static TAutoConsoleVariable<float> CVarPalmHeliWashSize(TEXT("palm.HeliFlight.Wash.Size"), 1.f,
    TEXT("Size of the rotor wash's dust: 1 = as built. Read every frame."));
static TAutoConsoleVariable<int32> CVarPalmHeliPilot(TEXT("palm.HeliFlight.Pilot"), 1,
    TEXT("1: the pilot holds the cyclic and the collective and has his feet on the pedals. 0: the seat's own pose (hands as on a steering wheel). Only with palm.HeliFlight 1."));
static TAutoConsoleVariable<int32> CVarPalmHeliReadout(TEXT("palm.HeliFlight.Readout"), 1,
    TEXT("1: a HUD row with the height above the ground and the speed while he flies the helicopter. 0: none. Only with palm.HeliFlight 1."));

static TAutoConsoleVariable<int32> CVarPalmHeliDamage(TEXT("palm.HeliFlight.Damage"), 1,
    TEXT("1: the helicopter can be damaged and lost as in the Unity game (crash, hard landing: smoke, engine failure, it burns and blows up). 0: nothing can hurt it. Only with palm.HeliFlight 1."));
static TAutoConsoleVariable<float> CVarPalmHeliTestHurt(TEXT("palm.HeliFlight.Test.Hurt"), 0.f,
    TEXT("Measurement only (the original's QA word DamageBy): the points taken so far, by this variable, from the helicopter he sits in; raising it takes the difference at the next step. 0: nothing."));

static TAutoConsoleVariable<int32> CVarPalmHeliSink(TEXT("palm.HeliFlight.Sink"), 1,
    TEXT("1: a helicopter on the sea settles, takes water and sinks (Space takes it off again in the first seconds; a wreck sinks at once). 0: it stands on the sea as before. Only with palm.HeliFlight 1."));

static TAutoConsoleVariable<int32> CVarPalmHeliSeaLook(TEXT("palm.HeliFlight.SeaLook"), 7,
    TEXT("Bits: 1 a helicopter notice goes the moment it is untrue (he is out of the seat; no parachute hint on the water or under 6 m); 2 J is refused while the helicopter is in the water; 4 spray, foam and bubbles at the hull of a helicopter on the sea. 0: state G. Only with palm.HeliFlight 1."));
static TAutoConsoleVariable<float> CVarPalmHeliSeaLookZ(TEXT("palm.HeliFlight.SeaLook.Z"), 3.f,
    TEXT("How far above the sea level (Z -100) the helicopter's foam is drawn, cm. Read every frame."));
static TAutoConsoleVariable<float> CVarPalmHeliSeaLookLum(TEXT("palm.HeliFlight.SeaLook.Lum"), .2f,
    TEXT("How bright the helicopter's foam and spray are: their own light as a share of the sun's or the moon's strength with the sun overhead (0.2; a low sun gives less by itself). Read every frame."));
static TAutoConsoleVariable<float> CVarPalmHeliSeaLookSpray(TEXT("palm.HeliFlight.SeaLook.Spray"), 0.f,
    TEXT("Opacity of the drops thrown up at a helicopter's splash. 0 (as built): none are drawn: as balls and as streaks on the engine's sphere they read as balloons and as white pills (runs box6-t6h-sea-stay-30d and box6-t6h-b3-sea-stay-30s); the splash is the ripple and the foam alone. Read every frame."));
static TAutoConsoleVariable<float> CVarPalmHeliSeaLookGain(TEXT("palm.HeliFlight.SeaLook.Gain"), 1.f,
    TEXT("Opacity of the helicopter's foam, spray and bubbles: 1 = as built. Read every frame."));

static TAutoConsoleVariable<int32> CVarPalmHeliAshore(TEXT("palm.HeliFlight.Ashore"), 1,
    TEXT("1: put out of a helicopter that goes under in deep water (or swimming within 30 m of it) he comes ashore: the picture goes to black, he stands on the nearest dry place of the shore facing the place, the picture comes back. 0: state H: he is put out into the sea beside it and stands there. Only with palm.HeliFlight 1 and palm.HeliFlight.Sink 1."));

struct FPalmHeliLamp
{
    TWeakObjectPtr<UStaticMeshComponent> Glow;
    TWeakObjectPtr<UMaterialInstanceDynamic> Look;
    TWeakObjectPtr<UPointLightComponent> Light;
    int32 Pattern = 0;
    float Share = 1.f;
    FVector Out = FVector::UpVector;
    bool bLit = false;
};

struct FPalmHeliState
{
    PalmHeli::Tuning Tune;
    PalmHeli::Body Body;
    PalmHeli::World Map;
    PalmHeli::State Sim;
    double Accumulator = 0.;
    double MainAngle = 0., TailAngle = 0.;
    FVector ModelHome = FVector::ZeroVector;
    float StarterLeft = 0.f, StarterGain = 0.f;
    double NextTrace = 0., NextCeilingNote = 0., StillSeconds = 0.;
    bool bRested = false;
    bool bReleased = false;

    TWeakObjectPtr<UStaticMeshComponent> MainDisc, TailDisc, MainBlades, TailBlades;
    TWeakObjectPtr<UMaterialInstanceDynamic> MainDiscLook, TailDiscLook;
    FRandomStream DiscRandom{7719};
    double DiscSpin = 0.;
    float DiscPhase2 = 0.f, DiscShimmer = 1.f;
    bool bDiscTried = false, bBladesHidden = false, bTailBladesHidden = false;

    bool bHandOver = false;
    double HandAngle0 = -1.;
    FVector MainHub = FVector::ZeroVector;
    double MainDiscRadius = 0., ShapeTop = 50., ShapeHeight = 100.;

    FVector CarryOffset = FVector::ZeroVector;

    TArray<FPalmHeliLamp> Lamps;
    TArray<TWeakObjectPtr<UDirectionalLightComponent>> SkyLights;
    double LampClock = 0.;
    bool bLampsTried = false, bSkyRead = false;
    TWeakObjectPtr<UParticleSystemComponent> Wash;
    bool bWashTried = false, bWashOn = false, bWashGust = false;
    double GroundZ = 0.;
    bool bOverWater = false;
    TWeakObjectPtr<UPoseableMeshComponent> Pilot;
    FString ReadoutText;

    bool bBurning = false, bWrecked = false, bDamageFxTried = false, bFireOn = false, bHasHome = false;
    double BurnLeft = 0., WreckAge = 0., SinceRest = -1., ScrapSeconds = 0., WreckRpm = 0.;
    double CoughIn = 1.5, AlarmIn = 0., LastHardLanding = -10., LastCrashSound = -10.;
    int32 SmokeLevel = 0;
    FRandomStream DamageRandom{4421};
    TWeakObjectPtr<UParticleSystemComponent> Smoke, Fire;
    double TestHurtSeen = 0.;
    FTransform Home = FTransform::Identity;

    double Sunk = 0.;
    double WetSeconds = 0.;
    double SinkSpeed = 0.;
    bool bWet = false, bFlooded = false, bRoofUnder = false, bSunk = false;

    double SeaClock = 0.;
    double SplashAt = -1., SplashPower = 0.;
    double UnderAt = -1., SunkAt = -1., DryAt = -1.;
    double FoamShown = 0.;
    FVector SeaPlace = FVector::ZeroVector;
    float SeaYaw = 0.f;
    bool bSeaTried = false, bSeaShow = false;
    double SeaWarm = 0.;
    struct FSeaBit { TWeakObjectPtr<UStaticMeshComponent> Piece; TWeakObjectPtr<UMaterialInstanceDynamic> Look; };
    FSeaBit FoamRing, Ripple;
    TArray<FSeaBit> Puffs, Pops;
    TWeakObjectPtr<ACharacter> Leaving;

    struct FAshore { bool bFading = false, bDone = false; double FadeAt = 0.; };
    TSharedRef<FAshore> Ashore = MakeShared<FAshore>();
    struct FPaint { TWeakObjectPtr<UStaticMeshComponent> Piece; TArray<TWeakObjectPtr<UMaterialInterface>> Was; };
    TArray<FPaint> Paint;

    TWeakObjectPtr<APalmVehicle> Vehicle;
    TWeakObjectPtr<USceneComponent> Model;
    TWeakObjectPtr<UAudioComponent> Loop, Whine, Starter;
};

namespace
{
constexpr double SeaLevelCm = -100.;
constexpr float LoopLevel = .30f;
constexpr float WhineLevel = .30f;
constexpr float StarterLevel = .53f;
constexpr float TodaysLoopLevel = .26f;
constexpr double TodaysMainRotorDegPerSec = 990.;
constexpr double TodaysTailRotorFactor = 2.2;
constexpr double DiscDriftDegPerSec = 75.;
constexpr double DiscFrom = .30, DiscFull = .62;
constexpr double DiscRim = .96;
constexpr double DiscCone = .04;
constexpr double DiscUnder = .3;
constexpr double HandOverDegPerSec = 14.;
constexpr float WreckSpeedMark = 1300.f;
constexpr double ScrapSeconds = 75.;
constexpr double SinkSettleCm = 35.;
constexpr double SinkFloodCm = 80.;
constexpr double SinkOutCm = 150.;
constexpr double ChuteNeedsCm = 600.;
constexpr int32 SeaPuffCount = 36, SeaPopCount = 10;
constexpr double SeaAfterSunk = 8.;
constexpr double SeaAfterDry = 2.5;
constexpr float AshoreFadeS = .4f;
constexpr double AshoreLeadS = .45;
constexpr float AshoreHoldS = .5f;

constexpr float AshoreBackS = .8f;
constexpr float AshoreViewYaw = -7.f;
constexpr float AshoreGuardS = 1.6f;
constexpr double AshoreBesideCm = 3000.;
constexpr double ScrapFromPad = 12000., ScrapFromWreck = 6000.;

FVector PosToUE(const PalmHeli::Vec3& U) { return FVector(U.z * 100., U.x * 100., U.y * 100.); }
FVector DirToUE(const PalmHeli::Vec3& U) { return FVector(U.z, U.x, U.y); }
FQuat RotToUE(const PalmHeli::Quat& Q) { return FQuat(Q.z, Q.x, Q.y, Q.w); }
PalmHeli::Quat RotToUnity(const FQuat& Q) { PalmHeli::Quat U; U.x = Q.Y; U.y = Q.Z; U.z = Q.X; U.w = Q.W; return U; }
PalmHeli::Vec3 PosToUnity(const FVector& V) { return {V.Y * .01, V.Z * .01, V.X * .01}; }
PalmHeli::Vec3 DirToUnity(const FVector& V) { return {V.Y, V.Z, V.X}; }

struct FHeliView
{
    APalmVehicle& V;
    TSharedPtr<FPalmHeliState>& Port;
    USceneComponent& Model;
    UBoxComponent& Hull;
    USpringArmComponent& Boom;
    UAudioComponent& Engine;
    ACharacter* Driver;
    float& Speed;
    float& VerticalSpeed;
    float Throttle, Steering;
    bool bBrake, bDescend;
    float GroundOffset, ViewPitch, ViewYaw;
    const FString& ModelId;
    const TArray<TObjectPtr<UStaticMeshComponent>>& Parts;
    const TArray<FName>& PartNames;
    TFunctionRef<bool(const FVector&, FHitResult&)> Surface;
    UPoseableMeshComponent* Rider;
};
#define PALM_HELI_VIEW(View, V) \
    const auto SurfaceOfVehicle = [&V](const FVector& At, FHitResult& Result) { return V.Surface(At, Result); }; \
    FHeliView View{V, V.HeliPort, *V.ModelRoot, *V.Hull, *V.Boom, *V.Engine, V.Driver, V.Speed, V.VerticalSpeed, V.Throttle, V.Steering, \
        V.bBrake, V.bDescend, V.GroundOffset, V.ViewPitch, V.ViewYaw, V.ModelId, V.Parts, V.PartNames, SurfaceOfVehicle, V.Rider}

bool GStartRead = false;
int32 GStartValue = 0;
TArray<TWeakPtr<FPalmHeliState>> GStates;

int32 SeaLook() { return CVarPalmHeliSeaLook.GetValueOnGameThread(); }
double GNoticeUntil = 0.;
int32 GNoticeKind = 0;
TWeakObjectPtr<UWorld> GNoticeWorld;
void Notice(const AActor& V, const TCHAR* Text, float Seconds, int32 Kind = 1)
{
    FPalmPortHud::Flash(Text, Seconds);
    UWorld* World = V.GetWorld();
    GNoticeWorld = World;
    GNoticeUntil = World ? World->GetRealTimeSeconds() + double(Seconds) : 0.;
    GNoticeKind = Kind;
}
void NoticeGone(const AActor& V, int32 Kinds, const TCHAR* Why)
{
    const UWorld* World = V.GetWorld();
    if (!(SeaLook() & 1) || !World || GNoticeWorld.Get() != World || !(GNoticeKind & Kinds) || World->GetRealTimeSeconds() >= GNoticeUntil) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI notice=gone why=%s left_s=%.1f"), Why, GNoticeUntil - World->GetRealTimeSeconds());
    FPalmPortHud::Flash(FString(), 0.f);
    GNoticeUntil = 0.;
}

void HideSea(FPalmHeliState& S)
{
    const auto Off = [](FPalmHeliState::FSeaBit& Bit) { if (UStaticMeshComponent* C = Bit.Piece.Get()) if (C->IsVisible()) C->SetVisibility(false); };
    Off(S.FoamRing);
    Off(S.Ripple);
    for (FPalmHeliState::FSeaBit& Bit : S.Puffs) Off(Bit);
    for (FPalmHeliState::FSeaBit& Bit : S.Pops) Off(Bit);
    S.bSeaShow = false;
    S.SeaClock = S.FoamShown = 0.;
    S.SplashAt = S.UnderAt = S.SunkAt = S.DryAt = -1.;
}

USoundBase* HeliSound(const TCHAR* Name)
{
    return LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/PalmHeat/Audio/%s.%s"), Name, Name));
}

void PoseLimb(UPoseableMeshComponent& Rider, FName Upper, FName Lower, FName Tip, const FVector& Target, const FVector& Pole)
{
    constexpr auto Space = EBoneSpaces::ComponentSpace;
    if (Rider.GetBoneIndex(Upper) == INDEX_NONE || Rider.GetBoneIndex(Lower) == INDEX_NONE || Rider.GetBoneIndex(Tip) == INDEX_NONE) return;
    const FTransform Local = Rider.GetRelativeTransform();
    FTransform A = Rider.GetBoneTransformByName(Upper, Space), B = Rider.GetBoneTransformByName(Lower, Space);
    const FVector Origin = A.GetLocation(), Mid = B.GetLocation(), End = Rider.GetBoneTransformByName(Tip, Space).GetLocation();
    const double First = FVector::Distance(Origin, Mid), Second = FVector::Distance(Mid, End);
    if (First < 1. || Second < 1.) return;
    const FVector Goal = Local.InverseTransformPosition(Target);
    const FVector Dir = (Goal - Origin).GetSafeNormal();
    const double Length = FMath::Clamp(FVector::Distance(Goal, Origin), FMath::Abs(First - Second) + .01, First + Second - .01);
    const double Along = (First * First + Length * Length - Second * Second) / (2. * Length);
    const FVector Side = FVector::VectorPlaneProject(Local.InverseTransformVectorNoScale(Pole), Dir).GetSafeNormal();
    const FVector Bend = Origin + Dir * Along + Side * FMath::Sqrt(FMath::Max(0., First * First - Along * Along));
    A.SetRotation(FQuat::FindBetweenNormals((Mid - Origin).GetSafeNormal(), (Bend - Origin).GetSafeNormal()) * A.GetRotation());
    Rider.SetBoneTransformByName(Upper, A, Space);
    B = Rider.GetBoneTransformByName(Lower, Space);
    const FVector Start = B.GetLocation();
    const FVector Desired = (Origin + Dir * Length - Start).GetSafeNormal();
    B.SetRotation(FQuat::FindBetweenNormals((Rider.GetBoneTransformByName(Tip, Space).GetLocation() - Start).GetSafeNormal(), Desired) * B.GetRotation());
    Rider.SetBoneTransformByName(Lower, B, Space);
}

bool SeatPoint(UPoseableMeshComponent& Rider, FVector& OutSeat)
{
    static const FName Pelvis(TEXT("pelvis"));
    if (Rider.GetBoneIndex(Pelvis) == INDEX_NONE) return false;
    OutSeat = Rider.GetRelativeTransform().TransformPosition(Rider.GetBoneTransformByName(Pelvis, EBoneSpaces::ComponentSpace).GetLocation()) - FVector(0., 0., 9.);
    return true;
}

void PoseRider(UPoseableMeshComponent& Rider, const FVector& LeftHand, const FVector& RightHand, const FVector& LeftFoot, const FVector& RightFoot)
{
    FVector Seat;
    if (!SeatPoint(Rider, Seat)) return;
    PoseLimb(Rider, TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), Seat + LeftFoot, FVector(1., -.32, .14));
    PoseLimb(Rider, TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), Seat + RightFoot, FVector(1., .32, .14));
    PoseLimb(Rider, TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), Seat + LeftHand, FVector(-.4, -1., -.25));
    PoseLimb(Rider, TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), Seat + RightHand, FVector(-.4, 1., -.25));
    Rider.RefreshBoneTransforms();
}

void SeatRowPose(UPoseableMeshComponent& Rider)
{
    PoseRider(Rider, FVector(42., -20., 30.), FVector(42., 20., 30.), FVector(49., -14., -24.), FVector(49., 14., -24.));
}

void Release(FPalmHeliState& S)
{
    if (S.bReleased) return;
    S.bReleased = true;
    APalmVehicle* V = S.Vehicle.Get();

    if (V && V->GetDriverCharacter() && !S.bRested && !PalmHeli::Landed(S.Sim))
    {
        S.bHandOver = true;
        S.HandAngle0 = -1.;
    }
    else if (USceneComponent* Model = S.Model.Get()) Model->SetRelativeLocation(S.ModelHome);
    HideSea(S);
    if (UStaticMeshComponent* C = S.MainDisc.Get()) C->SetVisibility(false);
    if (UStaticMeshComponent* C = S.TailDisc.Get()) C->SetVisibility(false);
    if (UStaticMeshComponent* C = S.MainBlades.Get()) C->SetVisibility(true);
    if (UStaticMeshComponent* C = S.TailBlades.Get()) C->SetVisibility(true);
    S.bBladesHidden = S.bTailBladesHidden = false;
    S.CarryOffset = FVector::ZeroVector;

    for (FPalmHeliLamp& Lamp : S.Lamps)
    {
        Lamp.bLit = false;
        if (UStaticMeshComponent* C = Lamp.Glow.Get()) C->SetVisibility(false);
        if (UPointLightComponent* C = Lamp.Light.Get()) C->SetVisibility(false);
    }
    if (UParticleSystemComponent* C = S.Wash.Get()) C->DeactivateSystem();
    S.bWashOn = false;

    if (UParticleSystemComponent* C = S.Smoke.Get()) C->DeactivateSystem();
    if (UParticleSystemComponent* C = S.Fire.Get()) C->DeactivateSystem();
    S.SmokeLevel = 0;
    S.bFireOn = false;
    if (UPoseableMeshComponent* C = S.Pilot.Get()) SeatRowPose(*C);
    S.Pilot = nullptr;
    if (!S.ReadoutText.IsEmpty())
    {
        S.ReadoutText.Reset();
        FPalmPortHud::Row(TEXT("HeliReadout"), FString());
    }
    if (UAudioComponent* C = S.Whine.Get()) C->DestroyComponent();
    if (UAudioComponent* C = S.Starter.Get()) C->DestroyComponent();
    S.StarterLeft = 0.f;
    const bool bDriven = V && V->GetDriverCharacter();
    if (UAudioComponent* C = S.Loop.Get())
    {
        C->SetPitchMultiplier(1.f);
        C->SetVolumeMultiplier(TodaysLoopLevel);
        if (bDriven) { if (!C->IsPlaying()) C->Play(); }
        else C->Stop();
    }
    if (V && S.bWrecked) V->SetActorTickEnabled(false);
    else if (V && !bDriven) V->SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI state released driven=%d"), bDriven ? 1 : 0);
}

void OnVariableChanged(IConsoleVariable* Variable)
{
    const int32 Now = Variable && Variable->GetInt() != 0 ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI switch value=%d started_with=%d"), Now, GStartValue);

    static const FName RowId(TEXT("HeliFlight"));
    FPalmPortHud::Row(RowId, Now == GStartValue ? FString() : Now ? FString(TEXT("J  ·  Helicopter: new flight")) : FString(TEXT("J  ·  Helicopter: classic")));
    if (Now != 0)
    {

        for (const TWeakPtr<FPalmHeliState>& Weak : GStates)
            if (const TSharedPtr<FPalmHeliState> S = Weak.Pin())
                if (S->bWrecked)
                    if (APalmVehicle* V = S->Vehicle.Get()) V->SetActorTickEnabled(true);
        return;
    }
    for (const TWeakPtr<FPalmHeliState>& Weak : GStates)
        if (const TSharedPtr<FPalmHeliState> S = Weak.Pin()) Release(*S);
}

void ReadStart()
{
    GStartRead = true;
    int32 Value = 0;
    const TCHAR* From = TEXT("code");
    FConfigFile Ini;
    Ini.Read(FPaths::ProjectConfigDir() / TEXT("DefaultPalmHeli.ini"));
    int32 FromIni = 0;
    if (Ini.GetInt(TEXT("PalmHeli"), TEXT("HeliFlight"), FromIni)) { Value = FromIni; From = TEXT("config"); }
    int32 FromLine = 0;
    const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmHeliFlight="), FromLine);
    if (bLine) { Value = FromLine; From = TEXT("command-line"); }

    const auto PartFromIni = [&Ini](const TCHAR* Key, IConsoleVariable* Part, int32 Most = 1)
    {
        int32 Wanted = 0;
        if (Ini.GetInt(TEXT("PalmHeli"), Key, Wanted) && (Part->GetFlags() & ECVF_SetByMask) <= ECVF_SetByProjectSetting)
            Part->Set(FMath::Clamp(Wanted, 0, Most), ECVF_SetByProjectSetting);
    };
    PartFromIni(TEXT("RotorDisc"), CVarPalmHeliDisc.AsVariable(), 2);
    PartFromIni(TEXT("TailDisc"), CVarPalmHeliDiscTail.AsVariable());
    PartFromIni(TEXT("NavLights"), CVarPalmHeliLights.AsVariable());
    PartFromIni(TEXT("RotorWash"), CVarPalmHeliWash.AsVariable());
    PartFromIni(TEXT("PilotHands"), CVarPalmHeliPilot.AsVariable());
    PartFromIni(TEXT("Readout"), CVarPalmHeliReadout.AsVariable());
    PartFromIni(TEXT("Damage"), CVarPalmHeliDamage.AsVariable());
    PartFromIni(TEXT("Sinks"), CVarPalmHeliSink.AsVariable());
    PartFromIni(TEXT("SeaLook"), CVarPalmHeliSeaLook.AsVariable(), 7);
    PartFromIni(TEXT("Ashore"), CVarPalmHeliAshore.AsVariable());
    IConsoleVariable* Variable = CVarPalmHeliFlight.AsVariable();
    const EConsoleVariableFlags How = bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting;
    if ((Variable->GetFlags() & ECVF_SetByMask) <= How) Variable->Set(Value != 0 ? 1 : 0, How);
    Variable->SetOnChangedCallback(FConsoleVariableDelegate::CreateStatic(&OnVariableChanged));
    GStartValue = CVarPalmHeliFlight.GetValueOnGameThread() != 0 ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI start value=%d from=%s now=%d ceiling_m=%.0f disc=%d lights=%d wash=%d pilot=%d readout=%d damage=%d sink=%d sealook=%d ashore=%d"), Value != 0 ? 1 : 0, From, GStartValue,
        CVarPalmHeliCeiling.GetValueOnGameThread(), FMath::Clamp(CVarPalmHeliDisc.GetValueOnGameThread(), 0, 2), CVarPalmHeliLights.GetValueOnGameThread() != 0 ? 1 : 0,
        CVarPalmHeliWash.GetValueOnGameThread() != 0 ? 1 : 0, CVarPalmHeliPilot.GetValueOnGameThread() != 0 ? 1 : 0, CVarPalmHeliReadout.GetValueOnGameThread() != 0 ? 1 : 0,
        CVarPalmHeliDamage.GetValueOnGameThread() != 0 ? 1 : 0, CVarPalmHeliSink.GetValueOnGameThread() != 0 ? 1 : 0, FMath::Clamp(SeaLook(), 0, 7),
        CVarPalmHeliAshore.GetValueOnGameThread() != 0 ? 1 : 0);
}
bool Enabled()
{
    if (!GStartRead) ReadStart();
    return CVarPalmHeliFlight.GetValueOnGameThread() != 0;
}

bool SinkOn() { return CVarPalmHeliSink.GetValueOnGameThread() != 0; }

double SeaOf(const FPalmHeliState& S) { return SeaLevelCm - S.Sunk; }

double SinkDeepCm(const FPalmHeliState& S) { return S.Body.hubLocal.y * 100. + 230.; }

bool StillSinking(const FPalmHeliState& S) { return S.bWet && !S.bSunk; }

double SinkRate(const FPalmHeliState& S)
{
    if (S.Sunk < SinkSettleCm) return 40.;
    if (!S.bFlooded) return 9.;
    return PalmHeli::Lerp(22., 55., PalmHeli::InverseLerp(SinkFloodCm, 260., S.Sunk));
}

FVector ComInHull(const FPalmHeliState& S) { return S.ModelHome + PosToUE(S.Body.comLocal); }
FVector ActorPlace(const FPalmHeliState& S, const PalmHeli::State& Sim, const FRotator& Heading)
{
    return PosToUE(Sim.com) - Heading.RotateVector(ComInHull(S));
}

bool Finite(const PalmHeli::State& S)
{
    const double Sum = S.com.x + S.com.y + S.com.z + S.vel.x + S.vel.y + S.vel.z + S.angVel.x + S.angVel.y + S.angVel.z
        + S.rot.x + S.rot.y + S.rot.z + S.rot.w + S.thrustNow + S.rpm01 + S.pitchT + S.rollT + S.yawTarget;
    return FMath::IsFinite(Sum);
}

FString Telemetry(const FPalmHeliState& S)
{
    const PalmHeli::State& Sim = S.Sim;
    const PalmHeli::Vec3 Root = PalmHeli::RootPosition(Sim, S.Body);
    return FString::Printf(TEXT("t=%.2f alt=%.1f speed=%.0f pitch=%.1f roll=%.1f rpm=%.2f vz=%.1f hdg=%.0f asl=%.1f hp=%.0f skids=%d thr=%.2f pos=(%.0f,%.0f) %hs"),
        Sim.time, Sim.heightAGL, PalmHeli::SpeedMs(Sim) * 3.6, PalmHeli::PitchDeg(Sim), PalmHeli::RollDeg(Sim), Sim.rpm01, Sim.vel.y,
        PalmHeli::Repeat(PalmHeli::HeadingDeg(Sim), 360.), Root.y, Sim.health01 * S.Tune.health, Sim.skidContacts,
        PalmHeli::Collective01(Sim, S.Tune, S.Body), Root.x, Root.z, PalmHeli::StateWord(Sim));
}

void MakeFromActor(FHeliView& H, FPalmHeliState& S, bool bFreshSeat)
{

    const double KeptHealth = S.bWrecked ? 0. : S.Sim.health01;
    const bool bKeptDead = S.bWrecked || S.Sim.engineDead;
    S.ModelHome = FVector(0., 0., -H.GroundOffset);
    const FVector Root = H.V.GetActorLocation() + S.ModelHome;
    const double Yaw = H.V.GetActorRotation().Yaw;
    FHitResult Floor;
    double Ground = SeaOf(S);
    if (H.Surface(Root, Floor) && Floor.ImpactPoint.Z > Ground) Ground = Floor.ImpactPoint.Z;
    const bool bFlying = Root.Z - Ground > 30. || FMath::Abs(H.Speed) > 50.f || FMath::Abs(H.VerticalSpeed) > 50.f;
    if (bFlying)
    {
        const FVector Velocity = H.V.GetActorForwardVector() * H.Speed + FVector(0., 0., H.VerticalSpeed);
        S.Sim = PalmHeli::Flying(S.Body, PosToUnity(Root), Yaw, DirToUnity(Velocity) * .01);

        const FQuat Lean = H.Model.GetRelativeRotation().Quaternion();
        const FVector Com = PosToUE(S.Body.comLocal);
        S.Sim.rot = RotToUnity(FRotator(0., Yaw, 0.).Quaternion() * Lean);

        S.CarryOffset = H.Model.GetRelativeLocation() - S.ModelHome - (Com - Lean.RotateVector(Com));
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI carry pitch=%.2f roll=%.2f offset_cm=%.1f"), PalmHeli::PitchDeg(S.Sim), PalmHeli::RollDeg(S.Sim), S.CarryOffset.Size());
    }
    else
    {
        S.Sim = PalmHeli::Parked(S.Body, PosToUnity(FVector(Root.X, Root.Y, Ground)), Yaw);

        if (H.Driver && !bFreshSeat) { S.Sim.rpm01 = 1.; S.Sim.engineOn = true; }
    }
    if (!bFlying) S.CarryOffset = FVector::ZeroVector;
    S.Sim.health01 = KeptHealth;
    S.Sim.engineDead = bKeptDead;
    if (bKeptDead) { S.Sim.engineOn = false; S.Sim.rpm01 = 0.; }
    if (!S.bHasHome && !bFlying)
    {
        S.bHasHome = true;
        S.Home = H.V.GetActorTransform();
    }
    S.Accumulator = 0.;
    S.StillSeconds = 0.;
    S.NextTrace = 0.;
    S.NextCeilingNote = 0.;
    S.bRested = false;
    S.bReleased = false;
    S.bHandOver = false;
    S.Vehicle = &H.V;
    S.Model = &H.Model;
    S.Loop = &H.Engine;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI state id=%s made=%s rpm=%.2f root=(%.0f,%.0f,%.0f) ground=%.0f yaw=%.1f"), *H.ModelId,
        bFlying ? TEXT("flying") : bFreshSeat ? TEXT("parked") : TEXT("standing"), S.Sim.rpm01, Root.X, Root.Y, Root.Z, Ground, Yaw);
}

FPalmHeliState& Acquire(FHeliView& H, bool bFreshSeat)
{
    if (!H.Port.IsValid())
    {
        H.Port = MakeShared<FPalmHeliState>();
        PalmHeli::Setup(H.Port->Body, H.Port->Tune);
        GStates.Add(H.Port);
        MakeFromActor(H, *H.Port, bFreshSeat);
    }
    else if (H.Port->bReleased) MakeFromActor(H, *H.Port, bFreshSeat);
    return *H.Port;
}

FPalmHeliState* Flown(const TSharedPtr<FPalmHeliState>& Port) { return Port.IsValid() && !Port->bReleased ? Port.Get() : nullptr; }

UAudioComponent* MakeSound(APalmVehicle& Owner, USceneComponent& AttachTo, const TCHAR* Name)
{
    USoundBase* Sound = HeliSound(Name);
    if (!Sound)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_HELI sound %s is missing"), Name);
        return nullptr;
    }
    UAudioComponent* C = NewObject<UAudioComponent>(&Owner);
    C->bAutoActivate = false;
    C->bAutoDestroy = false;
    C->SetupAttachment(&AttachTo);
    C->SetSound(Sound);
    C->RegisterComponent();
    return C;
}

void StartSound(FHeliView& H, FPalmHeliState& S)
{
    if (!S.Starter.IsValid()) S.Starter = MakeSound(H.V, H.Hull, TEXT("heli_start"));
    UAudioComponent* C = S.Starter.Get();
    if (!C || !C->Sound) return;
    const float Length = C->Sound->GetDuration();
    if (!(Length > .2f) || Length > 60.f) return;
    const float Need = float(S.Tune.spoolUpSeconds * (1. - S.Sim.rpm01)) + 1.1f;
    const float From = FMath::Clamp(Length - Need, 0.f, FMath::Max(0.f, Length - .5f));
    S.StarterGain = 0.f;
    S.StarterLeft = Length - From;
    C->SetVolumeMultiplier(.001f);
    C->SetPitchMultiplier(1.f);
    C->Play(From);
}

void PlayLoop(UAudioComponent* C, float Volume, float Pitch)
{
    if (!C || !C->Sound) return;
    if (Volume > .004f)
    {
        C->SetVolumeMultiplier(Volume);
        C->SetPitchMultiplier(Pitch);
        if (!C->IsPlaying()) C->Play();
    }
    else if (C->IsPlaying()) C->Stop();
}

void UpdateSound(FHeliView& H, FPalmHeliState& S, float Dt)
{
    const float Rpm = float(S.Sim.rpm01);
    const float Col = float(PalmHeli::Collective01(S.Sim, S.Tune, S.Body));
    float Under = 0.f;
    if (S.StarterLeft > 0.f)
    {
        S.StarterLeft -= Dt;
        const float Want = S.Sim.engineOn ? FMath::Clamp(S.StarterLeft / 1.1f, 0.f, 1.f) : 0.f;
        S.StarterGain = FMath::FInterpConstantTo(S.StarterGain, Want, Dt, Want > S.StarterGain ? 6.f : 1.6f);
        const bool bOver = S.StarterLeft <= 0.f || (!S.Sim.engineOn && S.StarterGain <= .001f);
        if (UAudioComponent* C = S.Starter.Get())
        {
            C->SetVolumeMultiplier(FMath::Max(.001f, StarterLevel * .85f * S.StarterGain));
            if (bOver) C->Stop();
        }
        if (bOver) S.StarterLeft = 0.f;
        else Under = S.StarterGain * FMath::Clamp((S.StarterLeft - .4f) / .9f, 0.f, 1.f);
    }
    if (Rpm > .001f)
    {
        if (!H.Engine.Sound) H.Engine.SetSound(HeliSound(TEXT("heli_rotor_loop")));
        if (!S.Whine.IsValid()) S.Whine = MakeSound(H.V, H.Hull, TEXT("heli_turbine_loop"));
    }
    const float Volume = LoopLevel * FMath::Pow(Rpm, 1.4f) * FMath::Lerp(.72f, 1.f, Col) * (1.f - .8f * Under);
    const float Pitch = FMath::Lerp(.42f, 1.f, Rpm) * FMath::Lerp(.93f, 1.08f, Col);
    PlayLoop(&H.Engine, Volume, Pitch);
    PlayLoop(S.Whine.Get(), (S.Sim.engineOn ? WhineLevel * .3f * FMath::Clamp(Rpm * 1.5f, 0.f, 1.f) : WhineLevel * .1f * Rpm) * (1.f - .6f * Under),
        FMath::Lerp(.5f, 1.02f, Rpm));
}

double SeaFloorOfHull(const FHeliView& H, const FPalmHeliState& S) { return SeaOf(S) + H.Hull.GetScaledBoxExtent().Z; }

double MoveHull(FHeliView& H, FPalmHeliState& S)
{
    double Crash = 0.;
    const FRotator Heading(0., PalmHeli::HeadingDeg(S.Sim), 0.);
    FVector Target = ActorPlace(S, S.Sim, Heading);
    const double SpeedBefore = PalmHeli::SpeedMs(S.Sim);

    const double SeaFloor = SeaFloorOfHull(H, S);
    const bool bSea = Target.Z < SeaFloor;
    if (bSea) Target.Z = SeaFloor;
    FHitResult Hit;
    H.V.SetActorLocationAndRotation(Target, Heading, true, &Hit);
    if (bSea)
    {
        const double LostAtSea = PalmHeli::HullContact(S.Sim, {0., 1., 0.});
        S.Sim.com = PosToUnity(H.V.GetActorLocation() + Heading.RotateVector(ComInHull(S)));
        if (LostAtSea > 1.5)
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=hull_hit t=%.2f lost=%.2f speed=%.2f normal=(0.00,0.00,1.00) on=sea"), S.Sim.time, LostAtSea, SpeedBefore);
        Crash = LostAtSea;
    }
    if (!Hit.bBlockingHit) return Crash;
    const FVector Normal = Hit.Normal.GetSafeNormal();
    double Lost = PalmHeli::HullContact(S.Sim, DirToUnity(Normal));

    const FVector Slide = FVector::VectorPlaneProject(Target - H.V.GetActorLocation(), Normal);
    if (!Slide.IsNearlyZero(.05))
    {
        FHitResult Second;
        H.V.AddActorWorldOffset(Slide, true, &Second);
        if (Second.bBlockingHit) Lost += PalmHeli::HullContact(S.Sim, DirToUnity(Second.Normal.GetSafeNormal()));
    }

    S.Sim.com = PosToUnity(H.V.GetActorLocation() + Heading.RotateVector(ComInHull(S)));

    const float Impact = float(SpeedBefore * 100.);
    if (H.Driver && Hit.GetActor() && Cast<ACharacter>(Hit.GetActor()) && Impact > 560.f)
        UGameplayStatics::ApplyDamage(Hit.GetActor(), FMath::Clamp(Impact * .026f, 10.f, 78.f), H.V.GetController(), &H.V, nullptr);
    if (Lost > 1.5)
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=hull_hit t=%.2f lost=%.2f speed=%.2f normal=(%.2f,%.2f,%.2f) on=%s"), S.Sim.time, Lost, SpeedBefore,
            Normal.X, Normal.Y, Normal.Z, Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("none"));
    if (!(Hit.GetActor() && Cast<ACharacter>(Hit.GetActor()))) Crash = FMath::Max(Crash, Lost);
    return Crash;
}

void TouchUnderHull(FHeliView& H, FPalmHeliState& S)
{
    if (S.Sim.skidContacts > 0 || PalmHeli::SpeedMs(S.Sim) > 1.5) return;
    if (S.Sim.hullContact && S.Sim.time - S.Sim.hullContactTime < PalmHeli::StepSeconds * .5) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHeliTouch), false, &H.V);
    if (H.Driver) Query.AddIgnoredActor(H.Driver);
    const FVector At = H.V.GetActorLocation();
    FHitResult Hit;
    if (H.V.GetWorld()->SweepSingleByChannel(Hit, At, At - FVector(0., 0., 3.), H.V.GetActorQuat(), H.Hull.GetCollisionObjectType(),
            FCollisionShape::MakeBox(H.Hull.GetScaledBoxExtent()), Query, FCollisionResponseParams(H.Hull.GetCollisionResponseToChannels()))
        && Hit.bBlockingHit && Hit.Normal.Z > .5f)
        PalmHeli::HullTouch(S.Sim);
    else if (At.Z - 3. < SeaFloorOfHull(H, S)) PalmHeli::HullTouch(S.Sim);
}

bool DamageOn() { return CVarPalmHeliDamage.GetValueOnGameThread() != 0; }

FVector EnginePoint(const FPalmHeliState& S)
{
    const PalmHeli::Body& B = S.Body;
    return PosToUE(PalmHeli::Vec3{B.hubLocal.x, B.hubLocal.y - .55, B.hubLocal.z - B.bodyLength * .08});
}

void PlayAt(FHeliView& H, const TCHAR* Name, const FVector& At, float Volume, float Pitch = 1.f)
{
    UPalmSound::Play(&H.V, Name, At, Volume, Pitch);
}

void EngineFailure(FHeliView& H, FPalmHeliState& S)
{
    if (S.Sim.engineDead) return;
    S.Sim.engineDead = true;
    S.Sim.engineOn = false;
    S.Sim.rotorEnergy = 1.;
    PlayAt(H, TEXT("explosion_small"), H.V.GetActorLocation(), .7f, 1.3f);
    if (H.Driver) Notice(H.V, TEXT("ENGINE FAILURE  ·  Space near the ground: cushion the landing  ·  F: bail out"), 6.f);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=engine_failure t=%.2f alt=%.1f hp=%.0f"), S.Sim.time, S.Sim.heightAGL, S.Sim.health01 * S.Tune.health);
}

void Hurt(FHeliView& H, FPalmHeliState& S, double Amount, const TCHAR* Why, double Speed)
{
    if (!DamageOn() || S.bWrecked || !(Amount > 0.)) return;
    const double Before = S.Sim.health01;
    S.Sim.health01 = FMath::Max(0., Before - Amount / S.Tune.health);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=damage why=%s speed=%.2f amount=%.0f hp=%.0f t=%.2f"), Why, Speed, Amount, S.Sim.health01 * S.Tune.health, S.Sim.time);
    if (S.Sim.time - S.LastCrashSound > .12)
    {
        S.LastCrashSound = S.Sim.time;
        PlayAt(H, Speed > 5.5 ? TEXT("car_crash_heavy") : TEXT("car_crash_light"), H.V.GetActorLocation(), float(FMath::Clamp(.35 + Speed / 9. * .65, .35, 1.)), .88f);
    }
    if (H.Driver && Before >= .38 && S.Sim.health01 < .38 && S.Sim.health01 > .16) Notice(H.V, TEXT("Engine damaged"), 3.f);
    if (!S.Sim.engineDead && S.Sim.health01 <= .16) EngineFailure(H, S);
    if (S.Sim.health01 <= 0. && !S.bBurning)
    {
        S.bBurning = true;
        S.BurnLeft = PalmHeli::Landed(S.Sim) ? double(S.DamageRandom.FRandRange(2.4f, 4.2f)) : 14.;
        if (H.Driver) Notice(H.V, TEXT("HELICOPTER ON FIRE  ·  F: exit"), 4.f);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=burning t=%.2f blows_up_in=%.1f"), S.Sim.time, S.BurnLeft);
    }
}

void Soot(FHeliView& H, FPalmHeliState& S)
{
    if (!S.Paint.IsEmpty()) return;
    UMaterialInterface* Black = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_Soot.M_PalmHeli_Soot"));
    if (!Black)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_HELI soot=missing: the wreck keeps its paint"));
        return;
    }
    TArray<USceneComponent*> Children;
    H.Model.GetChildrenComponents(true, Children);
    for (USceneComponent* Child : Children)
    {
        UStaticMeshComponent* Piece = Cast<UStaticMeshComponent>(Child);

        if (!Piece || Piece->GetOwner() != &H.V || Piece == S.MainDisc.Get() || Piece == S.TailDisc.Get()) continue;
        bool bLamp = false;
        for (const FPalmHeliLamp& Lamp : S.Lamps) bLamp = bLamp || Lamp.Glow.Get() == Piece;
        if (bLamp) continue;
        FPalmHeliState::FPaint Kept;
        Kept.Piece = Piece;
        for (int32 Slot = 0; Slot < Piece->GetNumMaterials(); ++Slot)
        {
            Kept.Was.Add(Piece->GetMaterial(Slot));
            Piece->SetMaterial(Slot, Black);
        }
        S.Paint.Add(MoveTemp(Kept));
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI soot=on pieces=%d"), S.Paint.Num());
}
void Unsoot(FPalmHeliState& S)
{
    for (FPalmHeliState::FPaint& Kept : S.Paint)
        if (UStaticMeshComponent* Piece = Kept.Piece.Get())
            for (int32 Slot = 0; Slot < Kept.Was.Num(); ++Slot) Piece->SetMaterial(Slot, Kept.Was[Slot].Get());
    S.Paint.Reset();
}

void Explode(FHeliView& H, FPalmHeliState& S)
{
    if (S.bWrecked) return;
    S.bWrecked = true;
    S.bBurning = true;
    S.WreckAge = 0.;
    S.SinceRest = -1.;
    S.ScrapSeconds = 0.;
    S.WreckRpm = S.Sim.rpm01;
    S.Sim.engineDead = true;
    S.Sim.engineOn = false;
    S.Sim.health01 = 0.;
    S.Sim.rotorEnergy = 0.;
    S.Sim.sputter = 0.;
    const FVector Centre = PosToUE(S.Sim.com);
    const FVector Bay = Centre - H.V.GetActorForwardVector() * (S.Body.bodyLength * 20.) + FVector(0., 0., 70.);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=exploded t=%.2f at=(%.0f,%.0f,%.0f) alt=%.1f speed=%.1f driver=%d"), S.Sim.time, Centre.X, Centre.Y, Centre.Z, S.Sim.heightAGL,
        PalmHeli::SpeedMs(S.Sim), H.Driver ? 1 : 0);
    FRandomStream& R = S.DamageRandom;
    S.Sim.vel = S.Sim.vel + PalmHeli::Vec3{R.FRandRange(-1.5f, 1.5f), 3.2, R.FRandRange(-1.5f, 1.5f)};
    S.Sim.angVel = {};
    S.StillSeconds = 0.;
    if (UParticleSystem* Boom = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Explosion/P_Explosion_Big_B.P_Explosion_Big_B")))
    {
        FPalmEmitters::SpawnEmitterAtLocation(&H.V, Boom, Centre, FRotator::ZeroRotator, FVector(3.2));
        FPalmEmitters::SpawnEmitterAtLocation(&H.V, Boom, Bay, FRotator::ZeroRotator, FVector(2.2));
    }
    else UE_LOG(LogTemp, Warning, TEXT("PALM_HELI explosion=missing: the effects pack's explosion is not in the build"));
    PlayAt(H, TEXT("explosion_big"), Centre, 1.f);
    PalmCity::Happened(&H.V, EPalmEvent::Blast, Centre, 1.f, &H.V);
    if (APalmPopulation* const People = APalmPopulation::Find(H.V.GetWorld())) People->BroadcastAlarm(Centre);
    Soot(H, S);
    ACharacter* Pilot = H.Driver;
    bool bOut = false;
    if (Pilot && H.V.TryExit())
    {
        bOut = true;
        H.Driver = nullptr;
        H.Rider = nullptr;
    }
    TArray<AActor*> Spared;
    Spared.Add(&H.V);
    if (Pilot) Spared.Add(Pilot);
    UGameplayStatics::ApplyRadialDamageWithFalloff(&H.V, 300.f, 20.f, Centre, 150.f, 1100.f, 1.f, nullptr, Spared, &H.V, nullptr, ECC_Visibility);
    if (bOut && IsValid(Pilot)) UGameplayStatics::ApplyDamage(Pilot, 300.f, nullptr, &H.V, nullptr);
    if (Pilot) UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=pilot_in_the_blast out=%d"), bOut ? 1 : 0);
}

bool AshoreOn() { return CVarPalmHeliAshore.GetValueOnGameThread() != 0; }

bool ShoreNear(const ACharacter& Hero, const FVector& From, FVector& Out, int32& Tries)
{
    UWorld* World = Hero.GetWorld();
    const UCapsuleComponent* Capsule = Hero.GetCapsuleComponent();
    if (!World || !Capsule) return false;
    const float Half = Capsule->GetScaledCapsuleHalfHeight(), Radius = Capsule->GetScaledCapsuleRadius();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHeliAshore), false, &Hero);
    const FCollisionObjectQueryParams Solid(ECC_WorldStatic);
    const double North0 = From.X * .01, East0 = From.Y * .01;
    const bool bPastEnd = FMath::Abs(North0) > 240.;
    static const double Insets[] = {5., 9., 14., 22., 32., 45., 60.};
    for (int32 Ring = 0; Ring <= 30; ++Ring)
        for (int32 Side = 0; Side < (Ring ? 2 : 1); ++Side)
            for (const double Inset : Insets)
            {
                ++Tries;
                const double Shift = (Side ? -4. : 4.) * Ring;
                double North = FMath::Clamp(North0 + (bPastEnd ? 0. : Shift), -240. + Inset, 240. - Inset);
                const double EastMost = double(APalmController::Coast(float(North))) - 2. - Inset;
                if (EastMost < -176. + Inset) continue;
                const double East = FMath::Clamp(East0 + (bPastEnd ? Shift : 0.), -176. + Inset, EastMost);
                const FVector At(North * 100., East * 100., 0.);
                FHitResult Floor;
                if (!World->LineTraceSingleByObjectType(Floor, FVector(At.X, At.Y, 420.), FVector(At.X, At.Y, SeaLevelCm + 25.), Solid, Query)) continue;
                if (Floor.bStartPenetrating || Floor.ImpactNormal.Z < .8) continue;
                FHitResult Sky;
                if (World->LineTraceSingleByObjectType(Sky, FVector(At.X, At.Y, 6000.), FVector(At.X, At.Y, Floor.ImpactPoint.Z + 6.), Solid, Query)) continue;
                const FVector Stand = Floor.ImpactPoint + FVector(0., 0., Half + 4.);
                if (World->OverlapBlockingTestByChannel(Stand, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(Radius, Half), Query)) continue;
                Out = Stand;
                return true;
            }
    return false;
}

void AshoreMove(TWeakObjectPtr<APlayerController> Player, TWeakObjectPtr<AGulfCharacter> Who, TWeakObjectPtr<APalmVehicle> Machine, FVector Wreck)
{
    APlayerController* PC = Player.Get();
    AGulfCharacter* Hero = Who.Get();
    const float Black = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->FadeAmount : -1.f;
    bool bMoved = false;
    if (PC && Hero && !Hero->IsDead() && PC->GetPawn() == Hero)
    {
        const FVector From = Hero->GetActorLocation();
        FVector Stand = From;
        int32 Tries = 0;
        if (ShoreNear(*Hero, From, Stand, Tries))
        {

            if (PC->PlayerCameraManager && Black < 1.f) PC->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
            const float Yaw = float((Wreck - Stand).Rotation().Yaw);
            if (UCharacterMovementComponent* Move = Hero->GetCharacterMovement()) Move->StopMovementImmediately();
            Hero->SetActorLocationAndRotation(Stand, FRotator(0.f, Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
            PC->SetControlRotation(FRotator(-6.f, Yaw + AshoreViewYaw, 0.f));
            bMoved = true;
            Hero->Feedback(FString(), 0.f);
            if (const APalmVehicle* V = Machine.Get()) Notice(*V, TEXT("You swam ashore"), 4.f, 4);
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=moved from=(%.0f,%.0f,%.0f) to=(%.0f,%.0f,%.0f) swum_m=%.0f wreck_m=%.0f yaw=%.0f tries=%d black=%.2f"), From.X, From.Y, From.Z,
                Stand.X, Stand.Y, Stand.Z, FVector::Dist2D(From, Stand) * .01, FVector::Dist2D(Wreck, Stand) * .01, Yaw, Tries, Black);
        }
        else UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=none from=(%.0f,%.0f,%.0f) tries=%d: no dry free place of the shore found, he stays in the water"), From.X, From.Y, From.Z, Tries);
    }
    else UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=cancel why=%s"), !PC ? TEXT("no_player") : !Hero ? TEXT("no_hero") : Hero->IsDead() ? TEXT("dead") : TEXT("not_on_foot"));
    if (!PC || !PC->PlayerCameraManager) return;
    UWorld* World = PC->GetWorld();
    if (!bMoved || !World) { PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, AshoreBackS, FLinearColor::Black, false, false); return; }
    FTimerHandle Back;
    World->GetTimerManager().SetTimer(Back, FTimerDelegate::CreateLambda([Player]()
    {
        if (APlayerController* P = Player.Get()) if (P->PlayerCameraManager) P->PlayerCameraManager->StartCameraFade(1.f, 0.f, AshoreBackS, FLinearColor::Black, false, false);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=back"));
    }), AshoreHoldS, false);
}

AGulfCharacter* AshoreWho(const FHeliView& H)
{
    const UWorld* World = H.V.GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC) return nullptr;
    AGulfCharacter* Hero = nullptr;
    if (H.Driver)
    {
        if (PC->GetPawn() == &H.V) Hero = Cast<AGulfCharacter>(H.Driver);
    }
    else if ((Hero = Cast<AGulfCharacter>(PC->GetPawn())) != nullptr)
    {
        if (!Hero->IsSwimmingNow() || FVector::DistSquared2D(Hero->GetActorLocation(), H.V.GetActorLocation()) > FMath::Square(AshoreBesideCm)) Hero = nullptr;
    }
    return Hero && !Hero->IsDead() ? Hero : nullptr;
}

void AshoreFade(FHeliView& H, FPalmHeliState& S, const TCHAR* Why)
{
    UWorld* World = H.V.GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) return;
    PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, AshoreFadeS, FLinearColor::Black, false, true);
    S.Ashore->bFading = true;
    S.Ashore->FadeAt = S.Sim.time;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=fade why=%s t=%.2f sunk_cm=%.0f sink_cm_s=%.0f"), Why, S.Sim.time, S.Sunk, S.SinkSpeed);

    FTimerHandle Guard;
    World->GetTimerManager().SetTimer(Guard, FTimerDelegate::CreateLambda([Ashore = TWeakPtr<FPalmHeliState::FAshore>(S.Ashore), Player = TWeakObjectPtr<APlayerController>(PC)]()
    {
        const TSharedPtr<FPalmHeliState::FAshore> A = Ashore.Pin();
        if (A.IsValid() && (!A->bFading || A->bDone)) return;
        if (A.IsValid()) A->bFading = false;
        if (APlayerController* P = Player.Get()) if (P->PlayerCameraManager) P->PlayerCameraManager->StartCameraFade(1.f, 0.f, AshoreBackS, FLinearColor::Black, false, false);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=cancel why=no_put_out"));
    }), AshoreGuardS, false);
}

void AshoreGo(FHeliView& H, FPalmHeliState& S, AGulfCharacter& Hero, const TCHAR* Why)
{
    UWorld* World = H.V.GetWorld();
    APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!PC) return;
    const double Since = S.Ashore->bFading ? S.Sim.time - S.Ashore->FadeAt : -1.;
    if (Since < 0.) AshoreFade(H, S, Why);
    S.Ashore->bDone = true;
    const float Wait = Since < 0. ? AshoreFadeS + .05f : float(FMath::Max(0., double(AshoreFadeS) - Since));
    const FVector Wreck = H.V.GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI ashore=go why=%s t=%.2f faded_s=%.2f wait_s=%.2f"), Why, S.Sim.time, Since, Wait);
    const TWeakObjectPtr<APlayerController> Player(PC);
    const TWeakObjectPtr<AGulfCharacter> Who(&Hero);
    const TWeakObjectPtr<APalmVehicle> Machine(&H.V);
    if (Wait <= 0.f) { AshoreMove(Player, Who, Machine, Wreck); return; }
    FTimerHandle Later;
    World->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateLambda([Player, Who, Machine, Wreck]() { AshoreMove(Player, Who, Machine, Wreck); }), Wait, false);
}

void SinkStep(FHeliView& H, FPalmHeliState& S, double Fell)
{
    if (!SinkOn())
    {
        if (S.bWet) UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=off_water t=%.2f sunk_cm=%.0f why=variable"), S.Sim.time, S.Sunk);
        S.Sunk = S.SinkSpeed = 0.;
        S.bWet = S.bSunk = false;
        return;
    }
    const double Dt = PalmHeli::StepSeconds;
    const double Feet = H.V.GetActorLocation().Z - H.GroundOffset;
    const bool bTouching = (S.bWrecked || S.bFlooded) ? PalmHeli::SpeedMs(S.Sim) < .6
        : (S.Sim.skidContacts > 0 || (S.Sim.hullContact && S.Sim.time - S.Sim.hullContactTime < .05));
    const bool bInSea = S.bOverWater && Feet < SeaLevelCm + 6.;
    const bool bOnSea = bInSea && bTouching && Feet < SeaOf(S) + 22.;
    const bool bOnBed = bInSea && bTouching && !bOnSea;
    const bool bWet = bInSea && (S.bWet || bOnSea);
    if (bWet != S.bWet)
    {
        S.bWet = bWet;
        if (bWet)
        {
            S.WetSeconds = 0.;
            S.SplashAt = S.SeaClock;
            S.SplashPower = FMath::Clamp(Fell / 9., .25, 1.);
            S.UnderAt = S.SunkAt = S.DryAt = -1.;
            S.Ashore->bFading = S.Ashore->bDone = false;
            PlayAt(H, TEXT("splash_big"), H.V.GetActorLocation(), float(FMath::Clamp(.4 + Fell / 9., .4, 1.)), Fell > 3. ? .85f : 1.1f);
            if (H.Driver && !S.bWrecked && !S.Sim.engineDead)
                Notice(H.V, TEXT("ON THE WATER  ·  Space: take off before the engine floods  ·  F: exit"), 5.f, 3);
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=water t=%.2f fell=%.2f wreck=%d driver=%d"), S.Sim.time, Fell, S.bWrecked ? 1 : 0, H.Driver ? 1 : 0);
        }
        else
        {
            S.bSunk = false;
            S.DryAt = S.SeaClock;
            NoticeGone(H.V, 2, TEXT("off_water"));
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=off_water t=%.2f wet_s=%.1f sunk_cm=%.0f flooded=%d"), S.Sim.time, S.WetSeconds, S.Sunk, S.bFlooded ? 1 : 0);
        }
    }
    if (!bWet)
    {
        S.Sunk = S.SinkSpeed = 0.;
        return;
    }
    S.WetSeconds += Dt;
    const double Depth = SeaLevelCm - Feet;
    if (!S.bFlooded && (S.bWrecked || Depth >= SinkFloodCm))
    {
        S.bFlooded = true;
        if (!S.bWrecked)
        {
            S.Sim.engineDead = true;
            S.Sim.engineOn = false;
            S.Sim.rotorEnergy = 0.;
            S.Sim.sputter = 0.;
            S.WreckRpm = S.Sim.rpm01;
            S.StillSeconds = 0.;
            if (H.Driver) Notice(H.V, TEXT("ENGINE FLOODED  ·  HELICOPTER SINKING  ·  F: exit"), 6.f);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=flooded t=%.2f depth_cm=%.0f wreck=%d driver=%d"), S.Sim.time, Depth, S.bWrecked ? 1 : 0, H.Driver ? 1 : 0);
    }

    const bool bAshore = AshoreOn() && S.bFlooded && !S.bSunk && !S.Ashore->bDone;
    if (bAshore && !S.Ashore->bFading && bOnSea && Depth >= SinkOutCm - FMath::Max(S.SinkSpeed, 10.) * AshoreLeadS && Depth < SinkOutCm && AshoreWho(H))
    {
        FHitResult Bed;
        if (!H.Surface(H.V.GetActorLocation(), Bed) || Bed.ImpactPoint.Z < SeaLevelCm - SinkOutCm - 40.) AshoreFade(H, S, H.Driver ? TEXT("seat") : TEXT("beside"));
    }

    ACharacter* const Sat = H.Driver;
    bool bPutOut = false;
    if (H.Driver && Depth >= SinkOutCm && H.V.TryExit())
    {
        H.Driver = nullptr;
        H.Rider = nullptr;
        bPutOut = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=put_out_sinking t=%.2f depth_cm=%.0f"), S.Sim.time, Depth);
    }

    if (bAshore && Depth >= SinkOutCm && !H.Driver)
    {
        AGulfCharacter* Who = bPutOut ? Cast<AGulfCharacter>(Sat) : AshoreWho(H);
        if (Who && !Who->IsDead() && Who->IsPlayerControlled()) AshoreGo(H, S, *Who, bPutOut ? TEXT("put_out") : TEXT("beside"));
    }
    if (!S.bRoofUnder && Depth >= S.Body.bodyHeight * 100. - 20.)
    {
        S.bRoofUnder = true;
        S.UnderAt = S.SeaClock;
        S.SplashAt = S.SeaClock;
        S.SplashPower = .3;
        PlayAt(H, TEXT("splash_big"), H.V.GetActorLocation(), .5f, .7f);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=under t=%.2f depth_cm=%.0f"), S.Sim.time, Depth);
    }
    if (S.bSunk) return;
    if (bOnSea)
    {

        S.SinkSpeed = FMath::FInterpConstantTo(S.SinkSpeed, SinkRate(S), Dt, 250.);
        S.Sunk += S.SinkSpeed * Dt;
        if (S.Sunk >= SinkDeepCm(S))
        {
            S.Sunk = SinkDeepCm(S);
            S.bSunk = true;
            S.SunkAt = S.SeaClock;
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=sunk t=%.2f wet_s=%.1f depth_cm=%.0f on=sea"), S.Sim.time, S.WetSeconds, Depth);
        }
    }
    else if (bOnBed)
    {
        S.bSunk = true;
        S.SunkAt = S.SeaClock;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=sunk t=%.2f wet_s=%.1f depth_cm=%.0f on=bed"), S.Sim.time, S.WetSeconds, Depth);
    }
    else
    {
        S.Sunk = FMath::Min(S.Sunk, FMath::Max(0., Depth + 12.));
        S.SinkSpeed = 0.;
    }
}

void WreckStep(FHeliView& H, FPalmHeliState& S)
{
    const double Dt = PalmHeli::StepSeconds;
    PalmHeli::State& M = S.Sim;
    M.time += Dt;
    ++M.steps;
    S.WreckRpm = FMath::Max(0., S.WreckRpm - Dt * .5);
    M.rpm01 = FMath::Min(M.rpm01, S.WreckRpm);
    M.engineDead = true;
    M.engineOn = false;
    M.abandoned = false;
    M.skidContacts = 0;
    M.groundLoad01 = 0.;
    M.angVel = {};

    if (S.bWet && !S.bSunk) M.vel.y = -(S.SinkSpeed * .01 + .6);
    else M.vel.y = FMath::Max(M.vel.y - PalmHeli::G * Dt, -40.);
    M.vel.x *= 1. - 1.2 * Dt;
    M.vel.z *= 1. - 1.2 * Dt;
    const FQuat Lying = (S.bWrecked ? FRotator(-5., PalmHeli::HeadingDeg(M), 7.) : FRotator(0., PalmHeli::HeadingDeg(M), 0.)).Quaternion();
    M.rot = RotToUnity(FQuat::Slerp(RotToUE(M.rot), Lying, FMath::Min(1., 1.6 * Dt)).GetNormalized());
    M.com = M.com + M.vel * Dt;
    const double Fell = FMath::Max(0., -M.vel.y);
    MoveHull(H, S);

    FHitResult Under;
    S.bOverWater = !(H.Surface(H.V.GetActorLocation(), Under) && Under.ImpactPoint.Z > SeaLevelCm);
    SinkStep(H, S, Fell);
    H.Speed = float(PalmHeli::SpeedMs(M) * 100.);
    H.VerticalSpeed = float(M.vel.y * 100.);
    S.StillSeconds = PalmHeli::SpeedMs(M) < .35 ? S.StillSeconds + Dt : 0.;
    if (S.StillSeconds > 1. && !H.Driver && !StillSinking(S))
    {
        S.bRested = true;
        M.vel = {};
        H.Speed = WreckSpeedMark;
        H.VerticalSpeed = 0.f;
        H.V.SetActorTickInterval(S.bSeaShow ? 0.f : .2f);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=rest t=%.2f skids=0 wreck=%d engine_dead=1 at=(%.0f,%.0f,%.0f) sunk_cm=%.0f"), M.time, S.bWrecked ? 1 : 0, H.V.GetActorLocation().X,
            H.V.GetActorLocation().Y, H.V.GetActorLocation().Z, S.Sunk);
    }
}

void StepOnce(FHeliView& H, FPalmHeliState& S)
{

    if (S.bWrecked || (S.bFlooded && S.bWet))
    {
        WreckStep(H, S);
        return;
    }

    PalmHeli::Input In;
    In.pilot = H.Driver != nullptr;
    if (In.pilot)
    {
        In.pitch = H.Throttle;
        In.yaw = H.Steering;
        bool bDown = H.bDescend;
        if (const APlayerController* PC = Cast<APlayerController>(H.V.GetController()))
        {
            In.roll = (PC->IsInputKeyDown(EKeys::E) ? 1. : 0.) - (PC->IsInputKeyDown(EKeys::Q) ? 1. : 0.);
            bDown = bDown || PC->IsInputKeyDown(EKeys::C);
        }
        In.lift = (H.bBrake ? 1. : 0.) - (bDown ? 1. : 0.);
    }

    PalmHeli::Env E;
    const FVector Root = PosToUE(PalmHeli::RootPosition(S.Sim, S.Body));
    FHitResult Floor;
    const double Sea = SeaOf(S);
    double Ground = Sea;
    E.overWater = true;
    const bool bFloor = H.Surface(Root, Floor);
    if (bFloor && Floor.ImpactPoint.Z > SeaLevelCm) { Ground = Floor.ImpactPoint.Z; E.overWater = false; }
    else if (bFloor && Floor.ImpactPoint.Z > Ground) Ground = Floor.ImpactPoint.Z;
    E.heightAGL = (Root.Z - Ground) * .01;
    S.GroundZ = Ground;
    S.bOverWater = E.overWater;

    E.tiltLimitDeg = PalmHeli::Lerp(6., 56., PalmHeli::InverseLerp(.3, 3., E.heightAGL));
    const int32 Trace = CVarPalmHeliTrace.GetValueOnGameThread();
    E.noise = Trace == 0;
    S.Map.flightCeiling = FMath::Clamp(double(CVarPalmHeliCeiling.GetValueOnGameThread()), 30., 320.);

    const UWorld* World = H.V.GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmHeliSkid), false, &H.V);
    if (H.Driver) Query.AddIgnoredActor(H.Driver);
    const PalmHeli::Vec3 Down = PalmHeli::SkidRayDirection(S.Sim);
    const double RayLength = PalmHeli::SkidRayLength(S.Body);
    for (int32 I = 0; I < PalmHeli::SkidCount; ++I)
    {
        const PalmHeli::Vec3 Origin = PalmHeli::SkidRayOrigin(S.Sim, S.Body, I);
        const FVector A = PosToUE(Origin), B = PosToUE(Origin + Down * RayLength);
        PalmHeli::SkidRay& Ray = E.skid[I];
        FHitResult Hit;
        if (World->LineTraceSingleByObjectType(Hit, A, B, FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Hit.ImpactPoint.Z > Sea)
        {
            Ray.hit = true;
            Ray.distance = Hit.Distance * .01;
            Ray.normal = DirToUnity(Hit.ImpactNormal);
        }

        if (A.Z > Sea && B.Z < Sea)
        {
            const double D = (A.Z - Sea) / (A.Z - B.Z) * RayLength;
            if (!Ray.hit || D < Ray.distance) { Ray.hit = true; Ray.distance = D; Ray.normal = {0., 1., 0.}; }
        }
    }

    const PalmHeli::State Before = S.Sim;
    const bool bWasAirborne = PalmHeli::Airborne(Before);
    PalmHeli::Step(S.Sim, S.Tune, S.Body, S.Map, In, E);
    if (!Finite(S.Sim))
    {

        UE_LOG(LogTemp, Error, TEXT("PALM_HELI_ERROR not-a-number at t=%.2f: the flight is made again from the vehicle's place"), Before.time);
        H.Speed = H.VerticalSpeed = 0.f;
        MakeFromActor(H, S, false);
        return;
    }
    const double Crash = MoveHull(H, S);
    TouchUnderHull(H, S);
    SinkStep(H, S, FMath::Max(0., -Before.vel.y));

    H.Speed = float(PalmHeli::SpeedKmh(S.Sim) / 3.6 * 100.);
    H.VerticalSpeed = float(S.Sim.vel.y * 100.);

    if (S.Sim.touchdowns != Before.touchdowns)
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=touchdown t=%.2f speed=%.2f"), S.Sim.time, S.Sim.lastTouchSpeed);
    if (S.Sim.hardLandings != Before.hardLandings)
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=hard_landing t=%.2f speed=%.2f limit=%.1f"), S.Sim.time, S.Sim.hardLandingSpeed, S.Tune.hardLandingSpeed);
    if (bWasAirborne != PalmHeli::Airborne(S.Sim))
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=%s t=%.2f"), bWasAirborne ? TEXT("ground") : TEXT("liftoff"), S.Sim.time);
    if (Before.rpm01 > 0. && S.Sim.rpm01 <= 0.)
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=rotor_stopped t=%.2f"), S.Sim.time);
    if (Before.rpm01 < 1. && S.Sim.rpm01 >= 1.)
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=rotor_at_speed t=%.2f"), S.Sim.time);
    if (S.Sim.atCeiling && S.Sim.time >= S.NextCeilingNote)
    {
        S.NextCeilingNote = S.Sim.time + 6.;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=ceiling t=%.2f asl=%.1f"), S.Sim.time, PalmHeli::RootPosition(S.Sim, S.Body).y);
        if (In.pilot) Notice(H.V, TEXT("Altitude limit"), 2.f);
    }

    if (DamageOn() && !S.bWrecked)
    {
        bool bBlowUp = false;
        const double TestHurt = CVarPalmHeliTestHurt.GetValueOnGameThread();
        if (In.pilot && TestHurt > S.TestHurtSeen) Hurt(H, S, TestHurt - S.TestHurtSeen, TEXT("test"), 0.);
        S.TestHurtSeen = TestHurt;
        if (S.Sim.hardLandings != Before.hardLandings && S.Sim.time - S.LastHardLanding > .35)
        {
            S.LastHardLanding = S.Sim.time;
            const double Touch = S.Sim.hardLandingSpeed;
            Hurt(H, S, (Touch - S.Tune.hardLandingSpeed) * 78. + 30., TEXT("hard_landing"), Touch);
            if (Touch >= S.Tune.crashSpeed || ((S.Sim.engineDead || S.Sim.health01 <= 0.) && Touch > 7.5)) bBlowUp = true;
        }
        if (Crash > 1.5)
        {
            Hurt(H, S, (Crash - 1.5) * 64., TEXT("crash"), Crash);
            const bool bDoomed = S.Sim.engineDead || S.Sim.abandoned || S.Sim.health01 <= 0.;
            if (Crash >= S.Tune.crashSpeed || (bDoomed && Crash > 4.5)) bBlowUp = true;
        }
        if (!S.Sim.engineDead && S.Sim.engineOn && S.Sim.health01 < .38)
        {
            S.CoughIn -= PalmHeli::StepSeconds;
            S.Sim.sputter = FMath::Max(0., S.Sim.sputter - PalmHeli::StepSeconds);
            if (S.CoughIn <= 0.)
            {
                S.CoughIn = S.DamageRandom.FRandRange(.9f, 2.6f);
                S.Sim.sputter = S.DamageRandom.FRandRange(.12f, .38f);
            }
        }
        else S.Sim.sputter = 0.;
        if (S.bBurning)
        {
            S.BurnLeft -= PalmHeli::StepSeconds;
            if (S.BurnLeft <= 0.) bBlowUp = true;
        }
        if (bBlowUp) Explode(H, S);
    }
    if (Trace >= 2)
    {
        const PalmHeli::State& M = S.Sim;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI_ROW step=%lld frame=%llu t=%.4f com=(%.5f,%.5f,%.5f) vel=(%.5f,%.5f,%.5f) q=(%.7f,%.7f,%.7f,%.7f) w=(%.5f,%.5f,%.5f) rpm=%.5f thr=%.5f pitch=%.3f roll=%.3f hdg=%.3f alt=%.3f skids=%d load=%.3f cmd=(%.3f,%.3f,%.3f,%.3f) in=(%.0f,%.0f,%.0f,%.0f,%d) %hs"),
            M.steps, static_cast<unsigned long long>(GFrameCounter), M.time, M.com.x, M.com.y, M.com.z, M.vel.x, M.vel.y, M.vel.z, M.rot.x, M.rot.y, M.rot.z, M.rot.w,
            M.angVel.x, M.angVel.y, M.angVel.z, M.rpm01, M.thrustNow / (S.Body.mass * PalmHeli::G), PalmHeli::PitchDeg(M), PalmHeli::RollDeg(M),
            PalmHeli::Repeat(PalmHeli::HeadingDeg(M), 360.), M.heightAGL, M.skidContacts, M.groundLoad01, M.pitchCmd, M.rollCmd, M.yawCmd, M.liftCmd,
            In.pitch, In.yaw, In.lift, In.roll, In.pilot ? 1 : 0, PalmHeli::StateWord(M));
    }
    if (Trace >= 1 && S.Sim.time >= S.NextTrace)
    {
        S.NextTrace = S.Sim.time + .5 - 1.e-6;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI %s"), *Telemetry(S));
    }

    const bool bStill = !In.pilot && S.Sim.rpm01 <= 0. && PalmHeli::SpeedMs(S.Sim) < .06 && PalmHeli::Length(S.Sim.angVel) < .05;
    S.StillSeconds = bStill ? S.StillSeconds + PalmHeli::StepSeconds : 0.;
    if (!In.pilot && (PalmHeli::AtRest(S.Sim) || S.StillSeconds > 3.) && !StillSinking(S))
    {
        S.bRested = true;
        S.Sim.vel = {};
        S.Sim.angVel = {};
        H.Speed = H.VerticalSpeed = 0.f;
        if (S.bWrecked || S.Sim.engineDead)
        {

            H.V.SetActorTickInterval(S.bSeaShow ? 0.f : .2f);
            if (S.bWrecked) H.Speed = WreckSpeedMark;
        }
        else H.V.SetActorTickEnabled(false);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=rest t=%.2f skids=%d wreck=%d engine_dead=%d"), S.Sim.time, S.Sim.skidContacts, S.bWrecked ? 1 : 0, S.Sim.engineDead ? 1 : 0);
    }
}

UStaticMeshComponent* MakeDisc(APalmVehicle& Owner, USceneComponent& Model, UStaticMesh* Shape, UMaterialInterface* Look, float Blades, float Veil, float ViewGain,
    const FVector& At, TWeakObjectPtr<UMaterialInstanceDynamic>& OutLook)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(&Owner);
    C->SetMobility(EComponentMobility::Movable);
    C->SetStaticMesh(Shape);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    C->SetCastShadow(false);
    C->bReceivesDecals = false;
    C->SetupAttachment(&Model);
    C->RegisterComponent();
    C->SetRelativeLocation(At);

    const FBoxSphereBounds Bounds = Shape->GetBounds();
    UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Look, C);
    if (Mid)
    {
        Mid->SetScalarParameterValue(TEXT("Blades"), Blades);
        Mid->SetScalarParameterValue(TEXT("Floor"), Veil);
        Mid->SetScalarParameterValue(TEXT("ViewGain"), ViewGain);
        Mid->SetScalarParameterValue(TEXT("Fade"), 0.f);
        Mid->SetScalarParameterValue(TEXT("ShapeRadius"), float(FMath::Max(Bounds.BoxExtent.X, Bounds.BoxExtent.Y)));
        Mid->SetScalarParameterValue(TEXT("ShapeTop"), float(Bounds.Origin.Z + Bounds.BoxExtent.Z));
        Mid->SetScalarParameterValue(TEXT("ShapeBottom"), float(Bounds.Origin.Z - Bounds.BoxExtent.Z));
        C->SetMaterial(0, Mid);
    }
    C->SetVisibility(false);
    OutLook = Mid;
    return C;
}

void PlaceDisc(UStaticMeshComponent& Disc, const FPalmHeliState& S, const FVector& Hub, const FQuat& Rotation, double Radius, double Rise)
{
    const double Along = -FMath::Max(Rise, .5) / FMath::Max(S.ShapeHeight, 1.);
    const double Across = Radius / 50.;
    Disc.SetRelativeScale3D(FVector(Across, Across, Along));
    Disc.SetRelativeLocationAndRotation(Hub + Rotation.RotateVector(FVector(0., 0., -S.ShapeTop * Along)), Rotation);
}

void MakeDiscs(FHeliView& H, FPalmHeliState& S)
{
    S.bDiscTried = true;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
    UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_RotorDisc.M_PalmHeli_RotorDisc"));
    if (!Plane || !Look)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_HELI disc=missing shape=%d material=%d: the blades stay drawn at every rotor speed"), Plane ? 1 : 0, Look ? 1 : 0);
        return;
    }
    {
        const FBoxSphereBounds Shape = Plane->GetBounds();
        S.ShapeTop = Shape.Origin.Z + Shape.BoxExtent.Z;
        S.ShapeHeight = Shape.BoxExtent.Z * 2.;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI disc shape=cone box=(%.1f,%.1f,%.1f) middle=(%.1f,%.1f,%.1f)"), Shape.BoxExtent.X, Shape.BoxExtent.Y, Shape.BoxExtent.Z,
            Shape.Origin.X, Shape.Origin.Y, Shape.Origin.Z);
    }
    static const FName MainRotorName(TEXT("MainRotor")), TailRotorName(TEXT("TailRotor"));
    double MainRadius = 0., TailRadius = 0.;
    for (int32 I = 0; I < H.Parts.Num(); ++I)
    {
        const bool bMain = H.PartNames[I] == MainRotorName, bTail = H.PartNames[I] == TailRotorName;
        UStaticMeshComponent* Part = H.Parts[I];
        if ((!bMain && !bTail) || !Part || !Part->GetStaticMesh()) continue;

        const FBoxSphereBounds Bounds = Part->GetStaticMesh()->GetBounds();
        const double Scale = Part->GetRelativeScale3D().GetAbsMax();
        const double Known = (bMain ? S.Body.rotorRadius : S.Body.tailRotorRadius) * 100.;
        const double OffAxis = bMain ? FVector2D(Bounds.Origin.X, Bounds.Origin.Y).Size() : FVector2D(Bounds.Origin.X, Bounds.Origin.Z).Size();
        double Radius = (Bounds.SphereRadius + OffAxis) * Scale;
        const double FromMesh = Radius;
        if (!(Radius > Known * .7 && Radius < Known * 1.3)) Radius = Known;

        const FVector At = Part->GetRelativeLocation() + (bMain ? FVector(0., 0., Bounds.Origin.Z * Scale) : FVector(0., -Bounds.Origin.Y * Scale, 0.));
        if (bMain && !S.MainDisc.IsValid())
        {

            S.MainDisc = MakeDisc(H.V, H.Model, Plane, Look, 4.f, .015f, 4.5f, At, S.MainDiscLook);
            S.MainBlades = Part;
            S.MainHub = At;
            S.MainDiscRadius = Radius / DiscRim;
            MainRadius = Radius;
        }
        else if (bTail && !S.TailDisc.IsValid())
        {

            S.TailDisc = MakeDisc(H.V, H.Model, Plane, Look, 2.f, .12f, 3.f, At, S.TailDiscLook);
            S.TailBlades = Part;
            TailRadius = Radius;

            if (UStaticMeshComponent* Tail = S.TailDisc.Get()) PlaceDisc(*Tail, S, At, FRotator(0., 0., 90.).Quaternion(), Radius / DiscRim, 1.5);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI disc part=%s radius_cm=%.1f from_mesh=%.1f registry=%.1f box=(%.1f,%.1f,%.1f) middle=(%.1f,%.1f,%.1f) at=(%.1f,%.1f,%.1f)"),
            *H.PartNames[I].ToString(), Radius, FromMesh, Known, Bounds.BoxExtent.X, Bounds.BoxExtent.Y, Bounds.BoxExtent.Z, Bounds.Origin.X, Bounds.Origin.Y, Bounds.Origin.Z, At.X, At.Y, At.Z);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI disc=made id=%s main=%d tail=%d main_radius_cm=%.1f tail_radius_cm=%.1f"), *H.ModelId,
        S.MainDisc.IsValid() ? 1 : 0, S.TailDisc.IsValid() ? 1 : 0, MainRadius, TailRadius);
}

void DrawDiscs(FHeliView& H, FPalmHeliState& S, float Dt)
{
    const bool bWant = CVarPalmHeliDisc.GetValueOnGameThread() != 0;
    if (bWant && !S.bDiscTried) MakeDiscs(H, S);
    const double Rpm = S.Sim.rpm01;
    const double Fade = bWant && S.MainDisc.IsValid() ? FMath::SmoothStep(DiscFrom, DiscFull, Rpm) : 0.;

    const bool bHide = Fade > .97 && CVarPalmHeliDisc.GetValueOnGameThread() != 2;
    const bool bTail = S.TailDisc.IsValid() && CVarPalmHeliDiscTail.GetValueOnGameThread() != 0;
    if (bHide != S.bBladesHidden)
    {
        S.bBladesHidden = bHide;
        if (UStaticMeshComponent* C = S.MainBlades.Get()) C->SetVisibility(!bHide);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=%s t=%.2f rpm=%.3f tail_disc=%d"), bHide ? TEXT("blades_hidden") : TEXT("blades_shown"), S.Sim.time, Rpm, bTail ? 1 : 0);
    }
    if ((bHide && bTail) != S.bTailBladesHidden)
    {
        S.bTailBladesHidden = bHide && bTail;
        if (UStaticMeshComponent* C = S.TailBlades.Get()) C->SetVisibility(!S.bTailBladesHidden);
    }
    if (Dt > 0.f)
    {
        S.DiscSpin = FMath::Fmod(S.DiscSpin + Rpm * DiscDriftDegPerSec * Dt + S.DiscRandom.FRandRange(-2.f, 2.f), 360.);
        S.DiscPhase2 = S.DiscRandom.FRandRange(0.f, 2.f * PI);

        const float Span = .12f * FMath::Clamp(1.f / (30.f * Dt), .3f, 1.f);
        S.DiscShimmer = 1.f + S.DiscRandom.FRandRange(-Span, Span);
    }
    const bool bOn = Fade > .01;
    const float Gain = FMath::Clamp(CVarPalmHeliDiscGain.GetValueOnGameThread(), 0.f, 4.f);
    static const FName FadeName(TEXT("Fade")), PhaseName(TEXT("Phase2")), ColourName(TEXT("DiscColor")), TipsName(TEXT("TipWeight"));

    const float Tone = FMath::Clamp(CVarPalmHeliDiscTone.GetValueOnGameThread(), 0.f, 1.f);
    float Lit = 1.f;
    if (bOn)
        if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(&H.V, 0))
        {
            const FVector Hub = H.Model.GetComponentTransform().TransformPosition(S.MainHub);
            const double Above = FVector::DotProduct((Camera->GetCameraLocation() - Hub).GetSafeNormal(), H.Model.GetUpVector());
            Lit = float(FMath::Lerp(DiscUnder, 1., FMath::Clamp(Above * 3. + .5, 0., 1.)));
        }
    const FLinearColor Colour(Tone * Lit, Tone * Lit, Tone * Lit * 1.05f, 1.f);
    if (UStaticMeshComponent* Disc = S.MainDisc.Get())
    {
        if (Disc->IsVisible() != bOn) Disc->SetVisibility(bOn);
        if (bOn)
        {

            const FQuat Rotation = FRotator(-2.2 * S.Sim.pitchCmd, 0., 2.2 * S.Sim.rollCmd).Quaternion() * FRotator(0., S.DiscSpin, 0.).Quaternion();
            const double Rise = DiscCone * S.MainDiscRadius * (.4 + 1.3 * PalmHeli::Collective01(S.Sim, S.Tune, S.Body));
            PlaceDisc(*Disc, S, S.MainHub, Rotation, S.MainDiscRadius, Rise);
            if (UMaterialInstanceDynamic* Look = S.MainDiscLook.Get())
            {
                Look->SetScalarParameterValue(FadeName, float(Fade) * S.DiscShimmer * Gain);
                Look->SetScalarParameterValue(PhaseName, S.DiscPhase2);
                Look->SetVectorParameterValue(ColourName, Colour);
                Look->SetScalarParameterValue(TipsName, FMath::Clamp(CVarPalmHeliDiscTips.GetValueOnGameThread(), 0.f, 1.f));
            }
        }
    }
    if (UStaticMeshComponent* Disc = S.TailDisc.Get())
    {
        const bool bTailOn = bOn && bTail;
        if (Disc->IsVisible() != bTailOn) Disc->SetVisibility(bTailOn);
        if (bTailOn)
        {

            Disc->SetRelativeRotation(FRotator(0., 0., 90.).Quaternion() * FRotator(0., S.DiscSpin * 1.7, 0.).Quaternion());
            if (UMaterialInstanceDynamic* Look = S.TailDiscLook.Get())
            {
                Look->SetScalarParameterValue(FadeName, float(Fade) * .9f * S.DiscShimmer * Gain);
                Look->SetScalarParameterValue(PhaseName, S.DiscPhase2 * 1.618f);
                Look->SetVectorParameterValue(ColourName, FLinearColor(Tone, Tone, Tone * 1.05f, 1.f));
            }
        }
    }
}

float SkyLux(FHeliView& H, FPalmHeliState& S)
{
    if (!S.bSkyRead)
    {
        S.bSkyRead = true;
        for (TActorIterator<ADirectionalLight> It(H.V.GetWorld()); It; ++It)
            if (UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(It->GetLightComponent())) S.SkyLights.Add(C);
    }
    float Lux = 0.f;
    bool bAny = false;
    for (const TWeakObjectPtr<UDirectionalLightComponent>& Weak : S.SkyLights)
        if (const UDirectionalLightComponent* C = Weak.Get())
            if (C->IsVisible()) { Lux = FMath::Max(Lux, C->Intensity); bAny = true; }
    return bAny ? Lux : 3200.f;
}

bool Flashed(double Before, double Now, double Period, double From, double To)
{
    const double Start = FMath::FloorToDouble((Now - From) / Period) * Period + From;
    return Start + (To - From) > Before;
}

void MakeLamps(FHeliView& H, FPalmHeliState& S)
{
    S.bLampsTried = true;
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_Glow.M_PalmHeli_Glow"));
    if (!Ball || !Look)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_HELI lamps=missing shape=%d material=%d: the helicopter has no lamps"), Ball ? 1 : 0, Look ? 1 : 0);
        return;
    }

    const PalmHeli::Body& B = S.Body;
    struct FSpot { PalmHeli::Vec3 At; FLinearColor Colour; int32 Pattern; float SizeCm; float Share; float Reach; FVector Out; };
    const FSpot Spots[] = {
        {{-B.bodyWidth * .36, B.bodyHeight * .36, B.hubLocal.z + B.bodyLength * .08}, FLinearColor(1.f, .05f, .03f), 0, 34.f, 0.f, 0.f, FVector(0., -1., 0.)},
        {{B.bodyWidth * .36, B.bodyHeight * .36, B.hubLocal.z + B.bodyLength * .08}, FLinearColor(.05f, 1.f, .2f), 0, 34.f, 0.f, 0.f, FVector(0., 1., 0.)},
        {{0., B.tailHubLocal.y + .25, B.tailHubLocal.z - .3}, FLinearColor(1.f, 1.f, 1.f), 2, 20.f, 1.f, 420.f, FVector(0., 0., 1.)},
        {{0., FMath::Max(.3, B.bodyHeight * .14), B.hubLocal.z - B.bodyLength * .04}, FLinearColor(1.f, .04f, .02f), 1, 50.f, 1.f, 900.f, FVector(0., 0., -1.)}};
    for (const FSpot& Spot : Spots)
    {
        const FVector At = PosToUE(Spot.At);
        FPalmHeliLamp Lamp;
        Lamp.Pattern = Spot.Pattern;
        Lamp.Share = Spot.Share;
        Lamp.Out = Spot.Out;
        UStaticMeshComponent* Glow = NewObject<UStaticMeshComponent>(&H.V);
        Glow->SetMobility(EComponentMobility::Movable);
        Glow->SetStaticMesh(Ball);
        Glow->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Glow->SetGenerateOverlapEvents(false);
        Glow->SetCanEverAffectNavigation(false);
        Glow->SetCastShadow(false);
        Glow->bReceivesDecals = false;
        Glow->SetupAttachment(&H.Model);
        Glow->RegisterComponent();
        Glow->SetRelativeLocation(At);
        Glow->SetRelativeScale3D(FVector(Spot.SizeCm / 100.));
        UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Look, Glow);
        if (Mid)
        {
            Mid->SetVectorParameterValue(TEXT("GlowColor"), Spot.Colour);
            Mid->SetScalarParameterValue(TEXT("Lum"), 0.f);
            Glow->SetMaterial(0, Mid);
        }
        Glow->SetVisibility(false);

        UPointLightComponent* Light = nullptr;
        if (Spot.Share > 0.f)
        {
            if (Spot.Pattern == 1)
            {
                USpotLightComponent* Cone = NewObject<USpotLightComponent>(&H.V);
                Cone->SetInnerConeAngle(50.f);
                Cone->SetOuterConeAngle(78.f);
                Light = Cone;
            }
            else Light = NewObject<UPointLightComponent>(&H.V);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetupAttachment(&H.Model);
            Light->SetRelativeLocationAndRotation(At + Spot.Out * 22., Spot.Out.Rotation());
            Light->SetIntensityUnits(ELightUnits::Candelas);
            Light->SetUseInverseSquaredFalloff(true);
            Light->SetAttenuationRadius(Spot.Reach);
            Light->SetSourceRadius(3.f);
            Light->SetLightColor(Spot.Colour);
            Light->SetCastShadows(false);
            Light->SetCastRaytracedShadows(ECastRayTracedShadow::Disabled);
            Light->SetVolumetricScatteringIntensity(0.f);
            Light->SetIntensity(0.f);
            Light->RegisterComponent();
            Light->SetVisibility(false);
        }
        Lamp.Glow = Glow;
        Lamp.Look = Mid;
        Lamp.Light = Light;
        S.Lamps.Add(Lamp);
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI lamp pattern=%d at=(%.1f,%.1f,%.1f) size_cm=%.0f"), Spot.Pattern, At.X, At.Y, At.Z, Spot.SizeCm);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI lamps=made id=%s count=%d"), *H.ModelId, S.Lamps.Num());
}

void DrawLamps(FHeliView& H, FPalmHeliState& S, float Dt)
{
    const bool bWant = CVarPalmHeliLights.GetValueOnGameThread() != 0;
    if (bWant && !S.bLampsTried) MakeLamps(H, S);
    if (S.Lamps.IsEmpty()) return;
    const bool bPower = bWant && (S.Sim.engineOn || S.Sim.rpm01 > .2) && !S.bWrecked;
    const double Before = S.LampClock;
    S.LampClock += Dt;
    const double Now = S.LampClock;
    const float Gain = FMath::Clamp(CVarPalmHeliLightsGain.GetValueOnGameThread(), 0.f, 20.f);
    const float Lux = bPower ? SkyLux(H, S) : 0.f;
    const float Lum = FMath::Clamp(Lux * .45f, 12.f, 20000.f) * Gain;
    const float Candela = FMath::Clamp(Lux * .8f, 50.f, 4000.f) * Gain;
    static const FName LumName(TEXT("Lum"));

    FVector Eye = FVector::ZeroVector;
    bool bEye = false;
    if (bPower)
        if (const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(&H.V, 0))
        {
            Eye = Camera->GetCameraLocation();
            bEye = true;
        }
    for (FPalmHeliLamp& Lamp : S.Lamps)
    {
        bool bOn = bPower;
        float Sector = 1.f;
        if (bOn && bEye && Lamp.Pattern == 0)
            if (const UStaticMeshComponent* C = Lamp.Glow.Get())
            {
                const FVector ToEye = (Eye - C->GetComponentLocation()).GetSafeNormal();
                Sector = float(FMath::Clamp(FVector::DotProduct(ToEye, H.Model.GetComponentTransform().TransformVectorNoScale(Lamp.Out)) * 3. + .6, 0., 1.));
                bOn = Sector > .02f;
            }
        if (bOn && Lamp.Pattern == 1) bOn = Flashed(Before, Now, 1.1, 0., .11);
        else if (bOn && Lamp.Pattern == 2) bOn = Flashed(Before + .4, Now + .4, 1.3, 0., .05) || Flashed(Before + .4, Now + .4, 1.3, .14, .19);
        if (bOn != Lamp.bLit)
        {
            Lamp.bLit = bOn;
            if (UStaticMeshComponent* C = Lamp.Glow.Get()) C->SetVisibility(bOn);
            if (UPointLightComponent* C = Lamp.Light.Get()) C->SetVisibility(bOn);
        }
        if (!bOn) continue;
        if (UMaterialInstanceDynamic* Look = Lamp.Look.Get()) Look->SetScalarParameterValue(LumName, Lum * Sector * (Lamp.Pattern == 0 ? 1.f : 1.8f));
        if (UPointLightComponent* C = Lamp.Light.Get()) C->SetIntensity(Candela * Lamp.Share);
    }
}

void StartDust(UParticleSystemComponent& C)
{
    const bool bFirst = C.EmitterInstances.Num() == 0;
    C.ActivateSystem(true);
    if (bFirst)
    {
        C.KillParticlesForced();
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI wash=warmup_removed"));
    }
}

void DrawWash(FHeliView& H, FPalmHeliState& S)
{
    const bool bWant = CVarPalmHeliWash.GetValueOnGameThread() != 0;
    if (bWant && !S.bWashTried)
    {
        S.bWashTried = true;
        UParticleSystem* Dust = LoadObject<UParticleSystem>(nullptr, TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Smoke/P_Smoke_C.P_Smoke_C"));
        if (Dust)
        {
            UParticleSystemComponent* C = NewObject<UParticleSystemComponent>(&H.V);
            C->bAutoActivate = false;
            C->bAutoDestroy = false;
            C->SetTemplate(Dust);
            C->SetupAttachment(&H.Hull);
            C->SetUsingAbsoluteLocation(true);
            C->SetUsingAbsoluteRotation(true);
            C->SetUsingAbsoluteScale(true);
            C->RegisterComponent();
            S.Wash = C;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI wash=%s id=%s"), Dust ? TEXT("made") : TEXT("missing"), *H.ModelId);
    }
    UParticleSystemComponent* C = S.Wash.Get();
    if (!C) return;
    constexpr double Reach = 17.;
    const double HubHeight = FMath::Max(0., S.Sim.heightAGL) + S.Body.hubLocal.y;
    double Strength = 0.;
    if (bWant && !S.bOverWater && S.Sim.rpm01 >= .45 && HubHeight < Reach)
        Strength = PalmHeli::InverseLerp(.45, .95, S.Sim.rpm01) * FMath::Pow(1. - HubHeight / Reach, 1.6) * PalmHeli::Lerp(.55, 1., PalmHeli::Collective01(S.Sim, S.Tune, S.Body));
    const bool bOn = S.bWashOn ? Strength > .16 : Strength > .22;
    if (bOn != S.bWashOn)
    {
        S.bWashOn = bOn;
        S.bWashGust = false;
        if (!bOn) C->DeactivateSystem();
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=%s t=%.2f strength=%.2f hub_m=%.1f water=%d"), bOn ? TEXT("wash_on") : TEXT("wash_off"), S.Sim.time, Strength, HubHeight,
            S.bOverWater ? 1 : 0);
    }
    if (!bOn) return;

    const FVector Hub = H.Model.GetComponentTransform().TransformPosition(PosToUE(S.Body.hubLocal));
    C->SetWorldLocation(FVector(Hub.X, Hub.Y, S.GroundZ + 15.));
    const double Size = FMath::Clamp(double(CVarPalmHeliWashSize.GetValueOnGameThread()), .1, 5.) * PalmHeli::Lerp(.55, 1., Strength);
    C->SetWorldScale3D(FVector(Size));
    const bool bGust = FMath::Fmod(S.Sim.time, .9) < PalmHeli::Lerp(.2, .45, Strength);
    if (bGust != S.bWashGust)
    {
        S.bWashGust = bGust;
        if (bGust) StartDust(*C);
        else C->DeactivateSystem();
    }
}

void PosePilot(FHeliView& H, FPalmHeliState& S)
{
    UPoseableMeshComponent* Rider = H.Driver ? H.Rider : nullptr;
    const bool bWant = Rider && CVarPalmHeliPilot.GetValueOnGameThread() != 0;
    if (!bWant)
    {
        if (UPoseableMeshComponent* Was = S.Pilot.Get()) { if (Was == Rider) SeatRowPose(*Was); }
        S.Pilot = nullptr;
        return;
    }
    if (S.Pilot.Get() != Rider)
    {
        S.Pilot = Rider;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI pilot=posed id=%s"), *H.ModelId);
    }
    const double Pitch = FMath::Clamp(S.Sim.pitchCmd, -1., 1.), Roll = FMath::Clamp(S.Sim.rollCmd, -1., 1.);
    const double Yaw = FMath::Clamp(S.Sim.yawCmd, -1., 1.), Lift = FMath::Clamp(S.Sim.liftCmd, -1., 1.);
    PoseRider(*Rider, FVector(12., -30., 14. + 5. * Lift), FVector(42. + 6. * Pitch, 4. + 5. * Roll, 30.),
        FVector(74. - 4. * Yaw, -14., -22.), FVector(74. + 4. * Yaw, 14., -22.));
}

void DrawReadout(FHeliView& H, FPalmHeliState& S)
{
    static const FName RowId(TEXT("HeliReadout"));
    FString Text;
    if (H.Driver && CVarPalmHeliReadout.GetValueOnGameThread() != 0)
    {
        Text = FString::Printf(TEXT("Altitude %d m  ·  %d km/h"), FMath::RoundToInt32(FMath::Max(0., S.Sim.heightAGL)), FMath::RoundToInt32(FMath::Abs(PalmHeli::SpeedKmh(S.Sim))));
        if (S.Sim.health01 < .995) Text += FString::Printf(TEXT("  ·  Hull %d %%"), FMath::RoundToInt32(S.Sim.health01 * 100.));
    }
    if (Text == S.ReadoutText) return;
    S.ReadoutText = Text;
    FPalmPortHud::Row(RowId, Text);
}

void DrawDamage(FHeliView& H, FPalmHeliState& S, float Dt)
{
    const double Health = S.Sim.health01;
    const bool bDrowned = S.bWet && S.Sunk > EnginePoint(S).Z - 15.;
    const bool bSmokes = Health < .6 && (S.Sim.rpm01 > .05 || S.bBurning) && (!S.bWrecked || S.WreckAge < 60.) && !bDrowned;
    const int32 Level = !bSmokes ? 0 : (Health < .38 || S.bBurning) ? 2 : 1;
    const bool bFire = S.bBurning && (!S.bWrecked || (S.WreckAge < 60. && S.SinceRest < 26.)) && !bDrowned;
    if ((Level > 0 || bFire) && !S.bDamageFxTried)
    {
        S.bDamageFxTried = true;
        const FVector At = EnginePoint(S);
        const auto Make = [&H, &At](const TCHAR* Path) -> UParticleSystemComponent*
        {
            UParticleSystem* Template = LoadObject<UParticleSystem>(nullptr, Path);
            if (!Template) return nullptr;
            UParticleSystemComponent* C = NewObject<UParticleSystemComponent>(&H.V);
            C->bAutoActivate = false;
            C->bAutoDestroy = false;
            C->SetTemplate(Template);
            C->SetupAttachment(&H.Model);
            C->RegisterComponent();
            C->SetRelativeLocation(At);
            return C;
        };
        S.Smoke = Make(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Smoke/P_Smoke_D.P_Smoke_D"));
        S.Fire = Make(TEXT("/Game/Realistic_Starter_VFX_Pack_Vol2/Particles/Fire/P_Fire_Big.P_Fire_Big"));
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI damage_fx smoke=%d fire=%d"), S.Smoke.IsValid() ? 1 : 0, S.Fire.IsValid() ? 1 : 0);
    }
    if (Level != S.SmokeLevel)
    {
        if (UParticleSystemComponent* C = S.Smoke.Get())
        {
            if (Level > 0 && S.SmokeLevel == 0) C->ActivateSystem();
            else if (Level == 0) C->DeactivateSystem();
        }
        S.SmokeLevel = Level;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=smoke level=%d t=%.2f hp=%.0f wreck_age=%.1f"), Level, S.Sim.time, Health * S.Tune.health, S.bWrecked ? S.WreckAge : -1.);
    }
    if (bFire != S.bFireOn)
    {
        S.bFireOn = bFire;
        if (UParticleSystemComponent* C = S.Fire.Get())
        {
            if (bFire) C->ActivateSystem();
            else C->DeactivateSystem();
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=%s t=%.2f wreck_age=%.1f"), bFire ? TEXT("fire_on") : TEXT("fire_off"), S.Sim.time, S.bWrecked ? S.WreckAge : -1.);
    }
    if (Level > 0)
        if (UParticleSystemComponent* C = S.Smoke.Get()) C->SetRelativeScale3D(FVector(S.bWrecked ? 1.6 : Level == 2 ? 1. : .6));
    if (bFire)
        if (UParticleSystemComponent* C = S.Fire.Get()) C->SetRelativeScale3D(FVector(S.bWrecked ? 1.3 : .7));
    if (H.Driver && !S.bWrecked && (S.Sim.engineDead ? S.Sim.rpm01 > .05 : (Health < .38 && S.Sim.engineOn)))
    {
        S.AlarmIn -= Dt;
        if (S.AlarmIn <= 0.)
        {
            S.AlarmIn = S.Sim.engineDead ? .45 : .9;
            if (USoundBase* Sound = HeliSound(TEXT("heli_alarm"))) UGameplayStatics::PlaySound2D(&H.V, Sound, .5f);
        }
    }
}

void PutBack(FHeliView& H, FPalmHeliState& S)
{
    const FVector From = H.V.GetActorLocation();
    const double Waited = S.ScrapSeconds;
    Unsoot(S);
    if (UParticleSystemComponent* C = S.Smoke.Get()) C->DeactivateSystem();
    if (UParticleSystemComponent* C = S.Fire.Get()) C->DeactivateSystem();
    S.SmokeLevel = 0;
    S.bFireOn = S.bBurning = S.bWrecked = false;
    S.WreckAge = S.ScrapSeconds = S.WreckRpm = 0.;
    S.SinceRest = -1.;
    S.Sunk = S.WetSeconds = S.SinkSpeed = 0.;
    S.bWet = S.bFlooded = S.bRoofUnder = S.bSunk = false;
    HideSea(S);
    if (UStaticMeshComponent* C = S.MainDisc.Get()) C->SetVisibility(false);
    if (UStaticMeshComponent* C = S.TailDisc.Get()) C->SetVisibility(false);
    if (UStaticMeshComponent* C = S.MainBlades.Get()) C->SetVisibility(true);
    if (UStaticMeshComponent* C = S.TailBlades.Get()) C->SetVisibility(true);
    S.bBladesHidden = false;
    H.V.SetActorLocationAndRotation(S.Home.GetLocation(), S.Home.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
    H.Speed = H.VerticalSpeed = 0.f;
    S.Sim = PalmHeli::State();
    MakeFromActor(H, S, false);
    H.Model.SetRelativeLocationAndRotation(S.ModelHome, FQuat::Identity);
    S.bRested = true;
    H.V.SetActorTickInterval(0.f);
    H.V.SetActorTickEnabled(false);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI event=put_back id=%s from=(%.0f,%.0f,%.0f) to=(%.0f,%.0f,%.0f) after_s=%.0f"), *H.ModelId, From.X, From.Y, From.Z,
        S.Home.GetLocation().X, S.Home.GetLocation().Y, S.Home.GetLocation().Z, Waited);
}

void ScrapTick(FHeliView& H, FPalmHeliState& S, float Dt)
{
    if (S.bWrecked)
    {
        S.WreckAge += Dt;
        if (S.bRested) S.SinceRest = FMath::Max(0., S.SinceRest) + Dt;
    }
    if (H.Driver || !S.bRested || !S.bHasHome || !(DamageOn() || S.bFlooded))
    {
        S.ScrapSeconds = 0.;
        return;
    }
    S.ScrapSeconds += Dt;
    if (S.ScrapSeconds < ScrapSeconds) return;
    const APawn* Player = UGameplayStatics::GetPlayerPawn(&H.V, 0);
    if (Player && (FVector::Dist(Player->GetActorLocation(), S.Home.GetLocation()) < ScrapFromPad || FVector::Dist(Player->GetActorLocation(), H.V.GetActorLocation()) < ScrapFromWreck))
        return;
    PutBack(H, S);
}

double SeaHash(int32 A, int32 B)
{
    uint32 X = uint32(A) * 374761393u + uint32(B) * 668265263u;
    X = (X ^ (X >> 13)) * 1274126177u;
    X ^= X >> 16;
    return double(X & 0xFFFFFFu) / double(0x1000000);
}

FPalmHeliState::FSeaBit MakeSeaBit(APalmVehicle& V, UStaticMesh* Shape, UMaterialInterface* Look, float Puff, int32 Sort, float Solid = 0.f)
{
    FPalmHeliState::FSeaBit Bit;
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(&V);
    C->SetMobility(EComponentMobility::Movable);
    C->SetStaticMesh(Shape);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetGenerateOverlapEvents(false);
    C->SetCanEverAffectNavigation(false);
    C->SetCastShadow(false);
    C->bReceivesDecals = false;
    C->SetUsingAbsoluteLocation(true);
    C->SetUsingAbsoluteRotation(true);
    C->SetUsingAbsoluteScale(true);
    C->SetupAttachment(V.GetRootComponent());
    C->SetTranslucentSortPriority(Sort);
    C->RegisterComponent();
    if (UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Look, C))
    {
        Mid->SetScalarParameterValue(TEXT("Puff"), Puff);
        Mid->SetScalarParameterValue(TEXT("Solid"), Solid);
        Mid->SetScalarParameterValue(TEXT("Alpha"), 0.f);
        C->SetMaterial(0, Mid);
        Bit.Look = Mid;
    }
    C->SetVisibility(false);
    Bit.Piece = C;
    return Bit;
}

void MakeSea(FHeliView& H, FPalmHeliState& S)
{
    S.bSeaTried = true;
    UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UStaticMesh* Ball = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Look = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/Heli/M_PalmHeli_Foam.M_PalmHeli_Foam"));
    if (!Plane || !Ball || !Look)
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_HELI sea=missing plane=%d ball=%d material=%d: no spray, no foam, no bubbles"), Plane ? 1 : 0, Ball ? 1 : 0, Look ? 1 : 0);
        return;
    }
    S.FoamRing = MakeSeaBit(H.V, Plane, Look, 0.f, 4);
    S.Ripple = MakeSeaBit(H.V, Plane, Look, 0.f, 3);
    for (int32 I = 0; I < SeaPopCount; ++I) S.Pops.Add(MakeSeaBit(H.V, Plane, Look, 0.f, 5, 1.f));
    for (int32 I = 0; I < SeaPuffCount; ++I) S.Puffs.Add(MakeSeaBit(H.V, Ball, Look, 1.f, 6));
    S.SeaWarm = 1.5;
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI sea=made id=%s puffs=%d pops=%d"), *H.ModelId, S.Puffs.Num(), S.Pops.Num());
}

void PlaceSeaBit(FPalmHeliState::FSeaBit& Bit, const FVector& At, const FQuat& Turn, const FVector& SizeCm, float InX, float InY, float Alpha, const FLinearColor& Tone = FLinearColor::White)
{
    UStaticMeshComponent* C = Bit.Piece.Get();
    if (!C) return;
    const bool bOn = Alpha > .004f;
    if (C->IsVisible() != bOn) C->SetVisibility(bOn);
    if (!bOn) return;
    C->SetWorldLocationAndRotation(At, Turn);
    C->SetWorldScale3D(SizeCm / 100.);
    if (UMaterialInstanceDynamic* Look = Bit.Look.Get())
    {
        static const FName InXName(TEXT("InX")), InYName(TEXT("InY")), AlphaName(TEXT("Alpha")), ToneName(TEXT("FoamColor"));
        Look->SetVectorParameterValue(ToneName, Tone);
        Look->SetScalarParameterValue(InXName, InX);
        Look->SetScalarParameterValue(InYName, InY);
        Look->SetScalarParameterValue(AlphaName, Alpha);
    }
}

void DrawSea(FHeliView& H, FPalmHeliState& S, float Dt)
{
    const bool bWant = (SeaLook() & 4) != 0 && SinkOn();

    if (bWant && !S.bSeaTried) MakeSea(H, S);

    if (S.SeaWarm > 0. && !S.bSeaShow && S.Puffs.Num() > 0)
    {
        S.SeaWarm -= Dt;
        const bool bOn = bWant && S.SeaWarm > 0.;
        for (FPalmHeliState::FSeaBit* Bit : {&S.FoamRing, &S.Puffs[0]})
            if (UStaticMeshComponent* C = Bit->Piece.Get())
            {
                if (C->IsVisible() != bOn) C->SetVisibility(bOn);
                if (!bOn) continue;
                C->SetWorldLocationAndRotation(H.Model.GetComponentLocation(), FQuat::Identity);
                C->SetWorldScale3D(FVector(1.));
                if (UMaterialInstanceDynamic* Look = Bit->Look.Get()) Look->SetScalarParameterValue(TEXT("Alpha"), 0.f);
            }
    }
    const bool bIn = S.bWet && !S.bSunk;
    const bool bAfter = (S.bSunk && S.SunkAt >= 0. && S.SeaClock - S.SunkAt < SeaAfterSunk) || (!S.bWet && S.DryAt >= 0. && S.SeaClock - S.DryAt < SeaAfterDry)
        || (S.SplashAt >= 0. && S.SeaClock - S.SplashAt < 3.);
    if (!bWant || !(bIn || bAfter))
    {
        if (S.bSeaShow)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI sea=show_end t=%.2f clock_s=%.1f"), S.Sim.time, S.SeaClock);
            HideSea(S);
            if (S.bRested && (S.bWrecked || S.Sim.engineDead)) H.V.SetActorTickInterval(.2f);
        }
        return;
    }
    if (!S.FoamRing.Piece.IsValid()) return;
    if (!S.bSeaShow)
    {
        S.bSeaShow = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_HELI sea=show_begin t=%.2f power=%.2f wreck=%d"), S.Sim.time, S.SplashPower, S.bWrecked ? 1 : 0);
    }
    S.SeaClock += Dt;
    const double T = S.SeaClock;
    const float Gain = FMath::Clamp(CVarPalmHeliSeaLookGain.GetValueOnGameThread(), 0.f, 2.f);
    const double Z = SeaLevelCm + CVarPalmHeliSeaLookZ.GetValueOnGameThread();

    const float Lux = SkyLux(H, S);
    FLinearColor Tint = FLinearColor::White;
    float Strongest = -1.f, High = 1.f;
    for (const TWeakObjectPtr<UDirectionalLightComponent>& Weak : S.SkyLights)
        if (const UDirectionalLightComponent* C = Weak.Get())
            if (C->IsVisible() && C->Intensity > Strongest)
            {
                Strongest = C->Intensity;
                Tint = (C->bUseTemperature ? FLinearColor::MakeFromColorTemperature(C->Temperature) : FLinearColor::White) * FLinearColor(C->LightColor);
                High = float(FMath::Clamp(-C->GetForwardVector().Z, 0., 1.));
            }
    const float Top = FMath::Max3(Tint.R, Tint.G, Tint.B);
    if (Top > 1.e-4f) Tint = Tint * (1.f / Top);
    const float Lum = FMath::Max(Lux * FMath::Clamp(CVarPalmHeliSeaLookLum.GetValueOnGameThread(), 0.f, 2.f) * (.35f + .65f * High), 1.2f);
    const FLinearColor Tone(FMath::Lerp(1.f, Tint.R, .45f) * Lum, FMath::Lerp(1.f, Tint.G, .45f) * Lum, FMath::Lerp(1.f, Tint.B, .45f) * Lum, 1.f);
    if (S.bWet)
    {

        const FVector Root = H.Model.GetComponentLocation(), Forward = H.V.GetActorForwardVector();
        S.SeaPlace = FVector(Root.X + Forward.X * S.Body.hubLocal.z * 100., Root.Y + Forward.Y * S.Body.hubLocal.z * 100., 0.);
        S.SeaYaw = float(H.V.GetActorRotation().Yaw);
    }
    const FVector Place(S.SeaPlace.X, S.SeaPlace.Y, Z);
    const FQuat Turn = FRotator(0., S.SeaYaw, 0.).Quaternion();
    const double A = S.Body.bodyLength * 31., B = S.Body.bodyWidth * 36. + 30.;

    const double Hole = S.UnderAt >= 0. ? 1. - FMath::SmoothStep(0., 2.5, T - S.UnderAt) : 1.;
    double Want = 0.;
    if (bIn) Want = FMath::Clamp(.5 + S.SinkSpeed / 55. * .5, 0., 1.);
    else if (S.bSunk && S.SunkAt >= 0.) Want = 1. - FMath::SmoothStep(0., SeaAfterSunk, T - S.SunkAt);
    S.FoamShown = bIn ? FMath::FInterpConstantTo(S.FoamShown, Want, double(Dt), 1.6) : FMath::Min(S.FoamShown, S.bSunk ? Want : FMath::Max(0., S.FoamShown - double(Dt) / SeaAfterDry));
    const double Spread = S.SunkAt >= 0. ? FMath::Min(1., (T - S.SunkAt) / SeaAfterSunk) : 0.;
    const double Pad = 85. + 60. * (1. - Hole) + 90. * Spread;
    const double OutX = FMath::Lerp(A * .62, A, Hole) + Pad, OutY = B + Pad;
    PlaceSeaBit(S.FoamRing, Place, Turn, FVector(OutX * 2., OutY * 2., 100.), float(Hole * A / OutX), float(Hole * B / OutY), float(S.FoamShown) * Gain, Tone);

    const double Since = S.SplashAt >= 0. ? T - S.SplashAt : -1.;
    const double Power = S.SplashPower;
    if (Since >= 0. && Since < .5) S.FoamShown = FMath::Max(S.FoamShown, FMath::Min(1., .55 + .45 * Power));
    if (Since >= 0. && Since < 2.4)
    {
        const double Run = (300. + 500. * Power) * (1. - FMath::Exp(-Since * 1.1)), Oval = (A - B) * .5 * FMath::Exp(-Since * 1.5);
        const double Radius = (A + B) * .5 + 80. + Run;
        const float Fade = float(FMath::Pow(1. - Since / 2.4, 1.3) * FMath::Min(1., Since / .12) * (.7 + .3 * Power));
        const float Thin = float(FMath::Clamp(1. - 75. / Radius, .5, .97));
        PlaceSeaBit(S.Ripple, Place + FVector(0., 0., -1.), Turn, FVector((Radius + Oval) * 2., (Radius - Oval) * 2., 100.), Thin, Thin, Fade * Gain, Tone);
    }
    else PlaceSeaBit(S.Ripple, Place, Turn, FVector(100.), 0.f, 0.f, 0.f);
    const float Spray = FMath::Clamp(CVarPalmHeliSeaLookSpray.GetValueOnGameThread(), 0.f, 2.f);
    for (int32 I = 0; I < S.Puffs.Num(); ++I)
    {
        const double R1 = SeaHash(I, 11), R2 = SeaHash(I, 23), R3 = SeaHash(I, 37);
        const double Angle = 2. * PI * (I + R1 * .8) / S.Puffs.Num();
        const double Up = (250. + 650. * R3) * (.45 + .9 * Power), Out = (90. + 260. * R2) * (.5 + Power);
        const double Life = FMath::Max(.55, 2. * Up / 980. * 1.1), Age = Since - R1 * .08;
        if (Spray <= 0.f || Since < 0. || Age < 0. || Age > Life)
        {
            PlaceSeaBit(S.Puffs[I], Place, Turn, FVector(100.), 0.f, 0.f, 0.f);
            continue;
        }
        const FVector Rim = Turn.RotateVector(FVector(A * .95 * FMath::Cos(Angle), B * .95 * FMath::Sin(Angle), 0.));
        const FVector Away = Turn.RotateVector(FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.));
        const double Rise = FMath::Max(-10., Up * Age - 490. * Age * Age);

        const FVector Velocity = Away * Out + FVector(0., 0., Up - 980. * Age);
        const FQuat Along = FQuat::FindBetweenNormals(FVector::UpVector, Velocity.GetSafeNormal(1.e-4, FVector::UpVector));
        const double Wide = 3. + 4. * R2 + 4. * (Age / Life);
        const double Long = Wide * (4. + 4. * FMath::Min(1., Velocity.Size() / 700.));
        const float Fade = float((.55 - .2 * R1) * FMath::SmoothStep(0., .06, Age) * (1. - FMath::Square(Age / Life)));
        PlaceSeaBit(S.Puffs[I], Place + Rim + Away * (Out * Age) + FVector(0., 0., Rise + Wide * .5), Along, FVector(Wide, Wide, Long), 0.f, 0.f, Fade * Gain * Spray, Tone);
    }

    double Boil = 0.;
    if (S.UnderAt >= 0.) Boil = FMath::SmoothStep(0., .6, T - S.UnderAt) * (S.SunkAt >= 0. ? 1. - FMath::SmoothStep(SeaAfterSunk - 3.5, SeaAfterSunk, T - S.SunkAt) : 1.);
    else if (bIn && S.bFlooded) Boil = .5;
    for (int32 J = 0; J < S.Pops.Num(); ++J)
    {
        if (Boil <= 0.)
        {
            PlaceSeaBit(S.Pops[J], Place, Turn, FVector(100.), 0.f, 0.f, 0.f);
            continue;
        }
        const double Period = .5 + .5 * SeaHash(J, 51), Clock = T + SeaHash(J, 53) * Period;
        const int32 Cycle = FMath::FloorToInt32(Clock / Period);
        const double U = Clock / Period - Cycle;
        const double H1 = SeaHash(J * 31 + 7, Cycle), H2 = SeaHash(J * 31 + 13, Cycle), H3 = SeaHash(J * 31 + 17, Cycle);
        const double Far = FMath::Lerp(FMath::Sqrt(H1) * .9, 1.02 + .3 * H1, Hole), Angle = 2. * PI * H2;
        const FVector At = Place + Turn.RotateVector(FVector(FMath::Lerp(A * .62, A, Hole) * Far * FMath::Cos(Angle), B * Far * FMath::Sin(Angle), 1.));
        const double Across = 2. * FMath::Lerp(8., 22. + 30. * H3, FMath::Pow(U, .55));
        const float Fade = float(Boil * .9 * (1. - U) * (1. - .5 * U) * FMath::SmoothStep(0., .1, U));
        PlaceSeaBit(S.Pops[J], At, Turn, FVector(Across, Across, 100.), float(.78 * U), float(.78 * U), Fade * Gain, Tone);
    }
}

double ShownRate(double TrueDegPerSec, double TodaysDegPerSec)
{
    return FMath::Min(TrueDegPerSec, TodaysDegPerSec);
}

void ToggleByKey(APalmVehicle& V)
{
    const APalmController* PC = Cast<APalmController>(V.GetController());
    if (!PC || PC->GetScreen() != EPalmScreen::Playing || V.GetVehicleKind() != EPalmVehicleKind::Helicopter) return;
    const bool bOn = Enabled();

    if (bOn && (SeaLook() & 2))
        for (const TWeakPtr<FPalmHeliState>& Weak : GStates)
            if (const TSharedPtr<FPalmHeliState> S = Weak.Pin(); S && S->Vehicle.Get() == &V && !S->bReleased && S->bWet)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_HELI key=J refused=water t=%.2f sunk_cm=%.0f flooded=%d"), S->Sim.time, S->Sunk, S->bFlooded ? 1 : 0);
                Notice(V, TEXT("J  ·  Flight mode cannot be switched on water"), 2.5f);
                return;
            }

    UE_LOG(LogTemp, Display, TEXT("PALM_HELI key=J value=%d"), bOn ? 0 : 1);
    CVarPalmHeliFlight.AsVariable()->Set(bOn ? 0 : 1, ECVF_SetByConsole);

    Notice(V, bOn ? TEXT("Helicopter: classic") : TEXT("Helicopter: new flight (rotor already spinning)  ·  W S pitch  ·  A D pedals  ·  Q E roll  ·  Space up  ·  Ctrl down"), bOn ? 3.f : 6.f);
}
}

bool FPalmHeliPort::Drive(APalmVehicle& V, float Dt)
{
    if (!Enabled()) return false;
    if (V.bPatrolUnit) return false;
    PALM_HELI_VIEW(H, V);
    FPalmHeliState& S = Acquire(H, false);
    if (S.bWrecked || S.Sim.engineDead) ScrapTick(H, S, Dt);
    S.Accumulator += Dt;

    for (int32 Guard = 0; Guard < 4 && S.Accumulator + 1.e-6 >= PalmHeli::StepSeconds && !S.bRested; ++Guard)
    {
        S.Accumulator -= PalmHeli::StepSeconds;
        StepOnce(H, S);
    }
    return true;
}

bool FPalmHeliPort::Animate(APalmVehicle& V, float Dt)
{
    if (!Enabled())
    {

        FPalmHeliState* S = V.HeliPort.Get();
        if (!S || !S->bHandOver) return false;
        if (!V.Driver || V.bPatrolUnit || !S->bReleased)
        {
            S->bHandOver = false;
            if (S->bReleased) V.ModelRoot->SetRelativeLocation(S->ModelHome);
            return false;
        }
        const float Forward = FMath::Clamp(V.Speed / 1450.f, -1.f, 1.f);
        const FQuat Target = FRotator(-Forward * 8.f, 0.f, -V.Steering * 8.f).Quaternion();
        const FQuat Now = V.ModelRoot->GetRelativeRotation().Quaternion();
        const double Gap = FMath::RadiansToDegrees(Now.AngularDistance(Target));
        if (S->HandAngle0 < 0.)
        {
            S->HandAngle0 = FMath::Max(Gap, .01);
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI handover=begin tilt_to_go_deg=%.2f"), Gap);
        }
        const double Turn = HandOverDegPerSec * Dt;
        if (Gap <= FMath::Max(Turn, .5))
        {
            S->bHandOver = false;
            V.ModelRoot->SetRelativeLocation(S->ModelHome);
            UE_LOG(LogTemp, Display, TEXT("PALM_HELI handover=end left_deg=%.2f"), Gap);
            return false;
        }
        const FQuat Next = FQuat::Slerp(Now, Target, Turn / Gap).GetNormalized();
        const double Share = FMath::Clamp((Gap - Turn) / S->HandAngle0, 0., 1.);
        const FVector Com = PosToUE(S->Body.comLocal);
        V.ModelRoot->SetRelativeLocationAndRotation(S->ModelHome + (Com - Next.RotateVector(Com)) * Share, Next);

        V.RotorAngle = FMath::UnwindDegrees(V.RotorAngle + Dt * 990.f);
        static const FName MainRotor(TEXT("MainRotor")), TailRotor(TEXT("TailRotor"));
        const FQuat Turned = FRotator(0, 180, 0).Quaternion();
        for (int32 I = 0; I < V.Parts.Num(); ++I)
        {
            if (V.PartNames[I] == MainRotor) V.Parts[I]->SetRelativeRotation(FRotator(0, V.RotorAngle, 0).Quaternion() * Turned);
            else if (V.PartNames[I] == TailRotor) V.Parts[I]->SetRelativeRotation(FRotator(V.RotorAngle * 2.2f, 0, 0).Quaternion() * Turned);
        }
        V.Boom->SetRelativeRotation(FRotator(V.ViewPitch, V.ViewYaw, 0));
        if (!V.Engine->IsPlaying() && V.Engine->Sound) V.Engine->Play();
        V.Engine->SetPitchMultiplier(.76f + FMath::Clamp(FMath::Abs(V.Speed) / 2150.f, 0.f, 1.f) * .69f + FMath::Abs(V.Throttle) * .12f);
        return true;
    }
    if (V.bPatrolUnit) return false;
    FPalmHeliState* Flight = Flown(V.HeliPort);
    if (!Flight) return false;
    FPalmHeliState& S = *Flight;
    PALM_HELI_VIEW(H, V);

    PalmHeli::State Shown = S.Sim;
    const double Ahead = S.bRested ? 0. : FMath::Clamp(S.Accumulator, 0., PalmHeli::StepSeconds);
    Shown.com = Shown.com + Shown.vel * Ahead;
    Shown.rot = PalmHeli::Turned(Shown.rot, Shown.angVel, Ahead);
    const FRotator Heading(0., PalmHeli::HeadingDeg(Shown), 0.);
    if (!S.bRested)
    {
        FVector Place = ActorPlace(S, Shown, Heading);
        Place.Z = FMath::Max(Place.Z, SeaFloorOfHull(H, S));
        V.SetActorLocationAndRotation(Place, Heading, true);
    }

    FQuat Tilt = Heading.Quaternion().Inverse() * RotToUE(Shown.rot);
    if (S.bWet)
    {

        const double List = FMath::SmoothStep(SinkSettleCm, 260., S.Sunk);
        const double Rock = S.bSunk ? 0. : 1. - .7 * List;
        Tilt = Tilt * FRotator(-15. * List + Rock * 1.1 * FMath::Sin(S.WetSeconds * 1.9), 0., -9. * List + Rock * 1.6 * FMath::Sin(S.WetSeconds * 1.3 + .7)).Quaternion();
    }
    const FVector Com = PosToUE(S.Body.comLocal);
    H.Model.SetRelativeLocationAndRotation(S.ModelHome + Com - Tilt.RotateVector(Com) + S.CarryOffset, Tilt);
    if (S.CarryOffset.SizeSquared() > .01) S.CarryOffset *= FMath::Exp(-double(Dt) * 5.);
    else S.CarryOffset = FVector::ZeroVector;

    const double Rpm = S.Sim.rpm01;
    S.MainAngle = FMath::Fmod(S.MainAngle + ShownRate(Rpm * S.Tune.mainRotorRevPerSec * 360., TodaysMainRotorDegPerSec) * Dt, 360.);
    S.TailAngle = FMath::Fmod(S.TailAngle + ShownRate(Rpm * S.Tune.tailRotorRevPerSec * 360., TodaysMainRotorDegPerSec * TodaysTailRotorFactor) * Dt, 360.);
    const FQuat Flip = FRotator(0, 180, 0).Quaternion();
    static const FName MainRotorName(TEXT("MainRotor")), TailRotorName(TEXT("TailRotor"));
    for (int32 I = 0; I < H.Parts.Num(); ++I)
    {
        if (H.PartNames[I] == MainRotorName) H.Parts[I]->SetRelativeRotation(FRotator(0., S.MainAngle, 0.).Quaternion() * Flip);
        else if (H.PartNames[I] == TailRotorName) H.Parts[I]->SetRelativeRotation(FRotator(S.TailAngle, 0., 0.).Quaternion() * Flip);
    }
    DrawDiscs(H, S, Dt);
    DrawLamps(H, S, Dt);
    DrawWash(H, S);
    PosePilot(H, S);
    DrawReadout(H, S);
    DrawDamage(H, S, Dt);
    DrawSea(H, S, Dt);

    if (H.Driver) H.Boom.SetRelativeRotation(FRotator(H.ViewPitch, H.ViewYaw, 0));

    UpdateSound(H, S, Dt);
    return true;
}

bool FPalmHeliPort::OnEnter(APalmVehicle& V)
{
    if (!Enabled()) return false;
    PALM_HELI_VIEW(H, V);
    FPalmHeliState& S = Acquire(H, true);
    PalmHeli::PilotEntered(S.Sim);
    S.bRested = false;
    S.StillSeconds = 0.;
    S.Accumulator = 0.;
    if (!H.Engine.Sound) H.Engine.SetSound(HeliSound(TEXT("heli_rotor_loop")));
    if (S.Sim.engineDead) Notice(V, TEXT("Engine wrecked: this helicopter will not fly"), 5.f);
    else if (S.Sim.rpm01 < .3)
    {
        StartSound(H, S);

        Notice(V, TEXT("W S pitch  ·  A D pedals  ·  Q E roll  ·  Space up  ·  Ctrl down"), 5.f);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI enter id=%s rpm=%.2f t=%.2f"), *H.ModelId, S.Sim.rpm01, S.Sim.time);
    return true;
}

bool FPalmHeliPort::IsDead(const APalmVehicle& V)
{
    const FPalmHeliState* const S = Enabled() ? V.HeliPort.Get() : nullptr;
    return S && (S->bWrecked || S->Sim.engineDead);
}

void FPalmHeliPort::ExitMode(APalmVehicle& V, bool& bAerial, FVector& ExitVelocity)
{
    if (!Enabled()) return;
    if (V.bPatrolUnit) return;
    FPalmHeliState* S = Flown(V.HeliPort);
    if (!S) return;
    S->Leaving = V.Driver;

    if (!PalmHeli::CanExitNow(S->Sim)) bAerial = true;
    else if (!S->Sim.overWater) bAerial = false;
    ExitVelocity = DirToUE(S->Sim.vel) * 100.;
}

void FPalmHeliPort::OnExit(APalmVehicle& V, bool bAerial)
{
    if (!Enabled()) return;
    if (V.bPatrolUnit) return;
    FPalmHeliState* S = Flown(V.HeliPort);
    if (!S) return;
    PalmHeli::PilotLeft(S->Sim);
    S->bRested = false;
    S->StillSeconds = 0.;
    S->Pilot = nullptr;
    if (!S->ReadoutText.IsEmpty())
    {
        S->ReadoutText.Reset();
        FPalmPortHud::Row(TEXT("HeliReadout"), FString());
    }
    V.SetActorTickEnabled(true);
    UE_LOG(LogTemp, Display, TEXT("PALM_HELI exit id=%s mode=%s speed=%.1f alt=%.1f rpm=%.2f abandoned=%d t=%.2f"), *V.ModelId, bAerial ? TEXT("air") : TEXT("ground"),
        PalmHeli::SpeedMs(S->Sim), S->Sim.heightAGL, S->Sim.rpm01, S->Sim.abandoned ? 1 : 0, S->Sim.time);

    NoticeGone(V, 3, TEXT("exit"));
    if ((SeaLook() & 1) && bAerial)
    {
        const double Height = V.GetActorLocation().Z - V.GroundOffset - S->GroundZ;
        if (S->bWet || Height < ChuteNeedsCm)
            if (AGulfCharacter* Hero = Cast<AGulfCharacter>(S->Leaving.Get()))
            {
                Hero->Feedback(FString(), 0.f);
                UE_LOG(LogTemp, Display, TEXT("PALM_HELI hint=parachute_gone wet=%d height_cm=%.0f"), S->bWet ? 1 : 0, Height);
            }
    }
    S->Leaving = nullptr;
}

void FPalmHeliPort::BindInput(APalmVehicle& V, UInputComponent* In)
{

    if (!In || V.Kind != EPalmVehicleKind::Helicopter) return;
    FInputKeyBinding Key(FInputChord(EKeys::J), IE_Pressed);
    Key.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(&V, [&V]() { ToggleByKey(V); });
    In->KeyBindings.Emplace(MoveTemp(Key));
}
