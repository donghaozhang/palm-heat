#include "PalmVehicleCamera.h"
#include "PalmVehicle.h"
#include "PalmAuto.h"
#include "PalmCalima.h"
#include "PalmCarGrenade.h"
#include "PalmCarWreck.h"
#include "PalmBoomEase.h"
#include "PalmCityState.h"
#include "PalmDriveRig.h"
#include "PalmVehicleCabin.h"

#include "PalmMapBeachCrash.h"
#include "PalmMapBeachPalms.h"
#include "PalmTwin.h"

#include "GulfCharacter.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/GameViewportClient.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if __has_include("PalmPortHud.h")
#include "PalmPortHud.h"
#define PALM_DRIVECAM_PORTHUD 1
#else
#define PALM_DRIVECAM_PORTHUD 0
#endif

DEFINE_LOG_CATEGORY_STATIC(LogPalmDriveCam, Log, All);

namespace PalmDriveCam
{
namespace
{
TAutoConsoleVariable<int32> CVarOn(TEXT("palm.DriveCam"), 0,
    TEXT("The camera while driving. 1 = the chase camera (closer, wider lens, follows where the vehicle is going, ")
    TEXT("leans, widens with speed, the mouse orbits and springs back, C held looks back, U switches to today's camera and back). ")
    TEXT("0 = today's arm and camera, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarViews(TEXT("palm.DriveCam.Views"), 0,
    TEXT("Views on V while driving, with the new camera: 0 = the chase camera only (V does nothing), 1 = V steps chase -> the hood view -> chase, ")
    TEXT("2 = chase -> the hood view -> the driver's eyes -> chase in the bodies of the ini list CabinBodies (state S3)."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarHoodAhead(TEXT("palm.DriveCam.HoodAhead"), 0.f,
    TEXT("Tuning: cm added to the hood lens' place ahead of the windscreen on the pack bodies (ini HoodAhead<Body>)."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarHoodUp(TEXT("palm.DriveCam.HoodUp"), 0.f,
    TEXT("Tuning: cm added to the hood lens' height on the pack bodies (ini HoodUp<Body>)."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarLens(TEXT("palm.DriveCam.Lens"), 0,
    TEXT("Cars: 0 = the lens 0.65 m over the roof and the boom times 0.93 (the other team's last rule), 1 = today's lens height with the new motion, ")
    TEXT("2 = the original chase camera: the lens at roof height (1.08 x the body, at least 1.45 m), the full boom."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarSteady(TEXT("palm.DriveCam.Steady"), 0,
    TEXT("1 = no speed shake and no lean (recordings that must be the same from run to run)."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarHoodClean(TEXT("palm.DriveCam.HoodClean"), 0,
    TEXT("State S2b. 1 = the hood lens never stands inside the own drawn body: where a wall, another vehicle or a dock leaves it no place ")
    TEXT("outside the body the view from behind is shown until there is room again. 0 = state S2 (the lens is held back into the body)."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarCabinAll(TEXT("palm.DriveCam.CabinAll"), 0,
    TEXT("State S3, for a look: 1 = with palm.DriveCam.Views 2 every vehicle with a seated figure gets the cabin view, whatever the ini list CabinBodies says."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarCabinAhead(TEXT("palm.DriveCam.CabinAhead"), 0.f,
    TEXT("Tuning: cm added to the cabin lens' place ahead of the seated figure's eyes."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarCabinUp(TEXT("palm.DriveCam.CabinUp"), 0.f,
    TEXT("Tuning: cm added to the cabin lens' height."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarCabinFov(TEXT("palm.DriveCam.CabinFov"), 0.f,
    TEXT("Tuning: degrees added to the cabin view's vertical field of view."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarRide(TEXT("palm.DriveCam.Ride"), 0,
    TEXT("Behind cars, lorries and motorbikes. 1 = the lens hangs on springs: it looks into the bend, the car leaps away from it and comes near when it brakes, ")
    TEXT("the faster the wider and the lower, a wall is seen coming, a post is let past, and getting in and out is one move. 0 = the boom as it was. Start switch -PalmDriveRide=."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarFeel(TEXT("palm.DriveCam.Feel"), 1.f,
    TEXT("With palm.DriveCam.Ride 1: how much the lens gives, nods, leans and trembles. 0 = not at all, for whom it makes sick. Start switch -PalmDriveFeel=."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarOverWall(TEXT("palm.DriveCam.OverWall"), 1,
    TEXT("With palm.DriveCam.Ride 1: 1 = turned to the side of the car the lens also minds what is lower than its boom, a hedge, a garden wall, parked cars: it rises until the ")
    TEXT("doors and the wheels are to be seen over it, and comes nearer where that is not enough. 0 = only what stops the boom counts, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarOverTraffic(TEXT("palm.DriveCam.OverTraffic"), 1,
    TEXT("Preserve the follow distance by looking over nearby traffic, when the raised boom has room."), ECVF_Default);
TAutoConsoleVariable<int32> CVarHeavy(TEXT("palm.ChaseCam"), 1,
    TEXT("With palm.DriveCam.Ride 1: 1 = the lens behind a car is as heavy as a real one. The car leaps away from it and it catches up, under the brakes it runs up to the bumper, ")
    TEXT("in a bend it looks in first and comes round late, a blow stops it close to the car for a moment, and it goes round what is in its way before it comes nearer. 0 = as it was before."),
    ECVF_Default);
TAutoConsoleVariable<float> CVarHeavyMuch(TEXT("palm.ChaseCam.Weight"), 1.f,
    TEXT("With palm.ChaseCam 1: how heavy it is. 0.5 = half as much of it all, 1.5 = as in a film."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarEase(TEXT("palm.ChaseCam.Ease"), 1,
    TEXT("With palm.ChaseCam 1: 1 = what the lens sees coming a moment ahead brings it nearer little by little, as sure as it is and as soon as it has to be, a guess alone never nearer than behind the ")
    TEXT("tail; it reckons with the front wheels as well, and behind a row of things it waits before it goes out again. 0 = a leap of up to four metres in a quarter of a second, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarCorner(TEXT("palm.ChaseCam.Corner"), 1,
    TEXT("With palm.ChaseCam.Ease 1: 1 = the lens feels for the corner of a wall or the pillar of a gate that comes across its boom until it knows when it will be there, and gives way evenly up to then. ")
    TEXT("0 = it knows of it to a few tenths of a second only, and leaps the rest, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarLinger(TEXT("palm.ChaseCam.Linger"), 1,
    TEXT("With palm.ChaseCam.Corner 1: 1 = when the player throws the view round beside a wall or a pillar, it waits a moment for the boom, which gets shorter by a third of a metre in a thirtieth of a second at the most. ")
    TEXT("0 = the view is there at once, and the boom leaps, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarThin(TEXT("palm.ChaseCam.Thin"), 1,
    TEXT("1 = the trunk of a palm, a lamp post, a pole goes by between the lens and the car whatever stands beside it. 0 = only if there is room on both sides of it, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarTail(TEXT("palm.ChaseCam.Tail"), 1,
    TEXT("With palm.ChaseCam 1: 1 = pressed right up to the car the lens goes over its boot and its wing, as far as there is room above. 0 = through them, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarBlow(TEXT("palm.ChaseCam.Blow"), 1,
    TEXT("With palm.ChaseCam 1: 1 = a blow moves the lens as far and as long as it is hard: a knock half a second, a wall at sixty one and a half, and the next one does not come on top of it. ")
    TEXT("0 = nearly two seconds for each, as it was."),
    ECVF_Default);
TAutoConsoleVariable<int32> CVarTrace(TEXT("palm.DriveCam.Trace"), 0,
    TEXT("1 = the log line PALM_DRIVECAM every frame instead of once a second (checks)."),
    ECVF_Default);

bool GStartRead = false;
int32 GStartValue = 0;
bool GHintShown = false;
int32 GView = 0;
TWeakObjectPtr<APalmVehicle> GRowOwner;

struct FLast
{
    uint64 Frame = 0;
    const TCHAR* Mode = TEXT("none");
    FString Id;
    float Kmh = 0.f, Boom = 0.f, Wanted = 0.f, Height = 0.f, VFov = 0.f, HFov = 0.f, OffTail = 0.f, FreeYaw = 0.f, FreePitch = 0.f, Roll = 0.f, Blend = 1.f, Dt = 0.f;
    float Lift = 0.f, Pull = 0.f, Tilt = 0.f;
    FVector Lens = FVector::ZeroVector;
    float Held = 0.f;
    FString Line() const
    {
        return FString::Printf(TEXT("mode=%s id=%s kmh=%.1f boom=%.2f wanted=%.2f height=%.2f fov=%.1f hfov=%.1f off_tail=%.1f free=%.1f,%.1f roll=%.2f lift=%.1f pull=%.2f tilt=%.1f blend=%.2f dt=%.4f lens=%.0f,%.0f,%.0f held=%.0f"),
            Mode, *Id, Kmh, Boom, Wanted, Height, VFov, HFov, OffTail, FreeYaw, FreePitch, Roll, Lift, Pull, Tilt, Blend, Dt, Lens.X, Lens.Y, Lens.Z, Held);
    }
};
FLast GLast;

bool On()
{
    if (!GStartRead)
    {
        GStartRead = true;
        const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
        int32 Value = Set->DriveCamDefault, Views = Set->Views, Lens = Set->Lens, Steady = Set->Steady;
        const bool bLine = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCam="), Value);
        CVarOn->Set(Value != 0 ? 1 : 0, bLine ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        const bool bViews = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCamViews="), Views);
        CVarViews->Set(FMath::Clamp(Views, 0, 2), bViews ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        const bool bLens = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCamLens="), Lens);
        CVarLens->Set(FMath::Clamp(Lens, 0, 2), bLens ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        const bool bSteady = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCamSteady="), Steady);
        CVarSteady->Set(Steady != 0 ? 1 : 0, bSteady ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        int32 Clean = Set->HoodClean;
        const bool bClean = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCamHoodClean="), Clean);
        CVarHoodClean->Set(Clean != 0 ? 1 : 0, bClean ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        int32 CabinAll = 0;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveCamCabinAll="), CabinAll)) { CVarCabinAll->Set(CabinAll != 0 ? 1 : 0, ECVF_SetByCommandline); }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM start value=%d from=%s now=%d views=%d lens=%d steady=%d hud=%s hoodclean=%d"),
            Value != 0 ? 1 : 0, bLine ? TEXT("command-line") : TEXT("config"), CVarOn.GetValueOnGameThread(), CVarViews.GetValueOnGameThread(),
            CVarLens.GetValueOnGameThread(), CVarSteady.GetValueOnGameThread(), PALM_DRIVECAM_PORTHUD ? TEXT("port") : TEXT("notice"), CVarHoodClean.GetValueOnGameThread());
        GStartValue = CVarOn.GetValueOnGameThread() != 0 ? 1 : 0;
        int32 Rides = Set->Ride;
        float Feel = Set->Feel;
        const bool bRides = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveRide="), Rides), bFeel = FParse::Value(FCommandLine::Get(), TEXT("-PalmDriveFeel="), Feel);
        CVarRide->Set(Rides != 0 ? 1 : 0, bRides ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        CVarFeel->Set(FMath::Clamp(Feel, 0.f, 2.f), bFeel ? ECVF_SetByCommandline : ECVF_SetByProjectSetting);
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVERIDE start ride=%d feel=%.2f from=%s"), CVarRide.GetValueOnGameThread(), CVarFeel.GetValueOnGameThread(),
            bRides || bFeel ? TEXT("command-line") : TEXT("config"));
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_BOOM start ease=%d corner=%d linger=%d thin=%d tail=%d blow=%d"), CVarEase.GetValueOnGameThread(), CVarCorner.GetValueOnGameThread(), CVarLinger.GetValueOnGameThread(), CVarThin.GetValueOnGameThread(), CVarTail.GetValueOnGameThread(), CVarBlow.GetValueOnGameThread());
    }
    return CVarOn.GetValueOnGameThread() != 0;
}

float Damp(float Rate, float Dt) { return 1.f - FMath::Exp(-Rate * Dt); }
float EaseOut(float T) { T = FMath::Clamp(T, 0.f, 1.f); return 1.f - (1.f - T) * (1.f - T) * (1.f - T); }

float SmoothDamp(float Current, float Target, float& Velocity, float SmoothTime, float Dt)
{
    if (Dt <= 0.f) { return Current; }
    SmoothTime = FMath::Max(0.0001f, SmoothTime);
    const float Omega = 2.f / SmoothTime;
    const float X = Omega * Dt;
    const float Exp = 1.f / (1.f + X + 0.48f * X * X + 0.235f * X * X * X);
    const float Change = Current - Target;
    const float Temp = (Velocity + Omega * Change) * Dt;
    Velocity = (Velocity - Omega * Temp) * Exp;
    float Out = Target + (Change + Temp) * Exp;
    if ((Target - Current > 0.f) == (Out > Target)) { Out = Target; Velocity = 0.f; }
    return Out;
}
float SmoothDampAngle(float Current, float Target, float& Velocity, float SmoothTime, float Dt)
{
    return SmoothDamp(Current, Current + FMath::FindDeltaAngleDegrees(Current, Target), Velocity, SmoothTime, Dt);
}
float YawOf(const FVector& Dir) { return FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Dir.Y), static_cast<float>(Dir.X))); }
float Noise(double T, float Seed) { return FMath::PerlinNoise2D(FVector2D(T, static_cast<double>(Seed))); }

float VFovToHFov(float VFovDeg, float Aspect)
{
    return FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(VFovDeg) * 0.5f) * Aspect));
}
float ViewAspect()
{
    FVector2D Size(0.0, 0.0);
    if (GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->GetViewportSize(Size);
        if (UPalmTwin::Eye(GEngine->GameViewport->GetWorld())) { Size.X *= 0.5; }
    }
    return Size.X > 1.0 && Size.Y > 1.0 ? static_cast<float>(Size.X / Size.Y) : 16.f / 9.f;
}

enum class EKind : uint8 { Car, Bus, Truck, Motorcycle, JetSki, Boat, Helicopter };

struct FProfile
{
    float DistanceBase = 2.25f, DistancePerLength = 0.7f, HeightOverRoof = 0.65f;
    float Fov = 58.f, FovFast = 74.f, FastKmh = 175.f;
    float YawLagSlow = 0.44f, YawLagFast = 0.2f;
    float VelocityFollow = 0.62f;
    float SpeedPull = -0.13f;
    float AccelPull = 0.035f, MaxAccelPull = 0.4f;
    float RollPerG = 0.26f, MaxRoll = 3.4f;
    float BankFollow = 0.f;
    float PitchPerAccel = 0.16f;
    float ClimbLook = 0.f;
    float LookAhead = 1.6f, LookAheadFast = 2.2f, AimUp = 0.42f;
    float FocusUp = 0.2f, FocusLag = 0.11f;
    float ShakeFast = 0.26f, ShakeIdle = 0.f;
    float MinOverSea = 0.f;
    float MinDistance = 1.6f;
};
FProfile ProfileOf(EKind Kind)
{
    FProfile P;
    switch (Kind)
    {
    case EKind::Bus:
        P.DistanceBase = 5.8f; P.DistancePerLength = 0.67f; P.HeightOverRoof = 2.2f; P.Fov = 60.f; P.FovFast = 70.f; P.FastKmh = 110.f; P.YawLagSlow = 0.6f; P.YawLagFast = 0.34f;
        P.VelocityFollow = 0.35f; P.SpeedPull = -0.05f; P.AccelPull = 0.02f; P.RollPerG = 0.18f; P.MaxRoll = 2.4f; P.LookAhead = 2.f; P.LookAheadFast = 4.5f; P.AimUp = 0.3f;
        P.ShakeFast = 0.18f; P.MinDistance = 3.f;
        break;
    case EKind::Truck:
        P.DistanceBase = 5.8f; P.DistancePerLength = 0.66f; P.HeightOverRoof = 2.f; P.Fov = 60.f; P.FovFast = 70.f; P.FastKmh = 120.f; P.YawLagSlow = 0.56f; P.YawLagFast = 0.32f;
        P.VelocityFollow = 0.4f; P.SpeedPull = -0.06f; P.AccelPull = 0.02f; P.RollPerG = 0.2f; P.MaxRoll = 2.6f; P.LookAhead = 2.f; P.LookAheadFast = 4.2f; P.AimUp = 0.3f;
        P.ShakeFast = 0.2f; P.MinDistance = 3.f;
        break;
    case EKind::Motorcycle:
        P.DistanceBase = 2.6f; P.DistancePerLength = 0.85f; P.HeightOverRoof = 0.5f; P.Fov = 60.f; P.FovFast = 80.f; P.FastKmh = 190.f; P.YawLagSlow = 0.3f; P.YawLagFast = 0.15f;
        P.VelocityFollow = 0.5f; P.SpeedPull = -0.1f; P.AccelPull = 0.04f; P.RollPerG = 0.f; P.MaxRoll = 15.f; P.BankFollow = 0.38f; P.LookAhead = 1.f; P.LookAheadFast = 2.4f;
        P.AimUp = 0.1f; P.FocusUp = 0.35f; P.ShakeFast = 0.34f;
        break;
    case EKind::JetSki:
        P.DistanceBase = 3.f; P.DistancePerLength = 0.8f; P.HeightOverRoof = 0.85f; P.Fov = 60.f; P.FovFast = 78.f; P.FastKmh = 110.f; P.YawLagSlow = 0.35f; P.YawLagFast = 0.18f;
        P.VelocityFollow = 0.6f; P.SpeedPull = -0.08f; P.RollPerG = 0.1f; P.MaxRoll = 11.f; P.BankFollow = 0.33f; P.LookAhead = 1.4f; P.AimUp = 0.15f; P.FocusUp = 0.3f;
        P.FocusLag = 0.25f; P.ShakeFast = 0.3f; P.MinOverSea = 0.55f;
        break;
    case EKind::Boat:
        P.DistanceBase = 4.f; P.DistancePerLength = 0.85f; P.HeightOverRoof = 1.5f; P.Fov = 58.f; P.FovFast = 72.f; P.FastKmh = 110.f; P.YawLagSlow = 0.55f; P.YawLagFast = 0.3f;
        P.VelocityFollow = 0.55f; P.SpeedPull = -0.06f; P.RollPerG = 0.14f; P.MaxRoll = 6.f; P.BankFollow = 0.25f; P.LookAhead = 2.5f; P.LookAheadFast = 4.f; P.AimUp = 0.5f;
        P.FocusLag = 0.3f; P.ShakeFast = 0.22f; P.MinOverSea = 0.8f;
        break;
    case EKind::Helicopter:
        P.DistanceBase = 5.f; P.DistancePerLength = 0.95f; P.HeightOverRoof = 2.6f; P.Fov = 60.f; P.FovFast = 72.f; P.FastKmh = 230.f; P.YawLagSlow = 0.6f; P.YawLagFast = 0.4f;
        P.VelocityFollow = 0.12f; P.SpeedPull = 0.06f; P.AccelPull = 0.05f; P.MaxAccelPull = 1.2f; P.RollPerG = 0.f; P.MaxRoll = 9.f; P.BankFollow = 0.22f; P.PitchPerAccel = 0.05f;
        P.ClimbLook = 1.25f; P.LookAhead = 3.f; P.LookAheadFast = 9.f; P.AimUp = 0.2f; P.FocusLag = 0.2f; P.ShakeFast = 0.12f; P.ShakeIdle = 0.05f; P.MinDistance = 5.f;
        break;
    default: break;
    }
    return P;
}

constexpr float BasePitch = 9.5f;
constexpr float SeaLevel = -1.f;

struct FFacts
{
    APalmVehicle* Actor = nullptr;
    UWorld* World = nullptr;
    const AActor* Driver = nullptr;
    FString Id;
    EKind Kind = EKind::Car;
    bool bDriven = false, bBoarding = false, bRoad = true;
    FVector Origin = FVector::ZeroVector;
    FVector Fwd = FVector::ForwardVector, Right = FVector::RightVector, Up = FVector::UpVector;
    FVector RoadVelocity = FVector::ZeroVector;
    float Length = 4.6f, Width = 1.85f, Height = 1.45f;
    float BankDeg = 0.f;
    float TodayLensHeight = 2.5f;
    float Kmh = 0.f;

    FTransform Frame = FTransform::Identity;
    bool bHood = false;
    FTransform Model = FTransform::Identity;
    FVector HoodNose = FVector::ZeroVector, HoodTail = FVector::ZeroVector, HoodNoseIn = FVector::ZeroVector, HoodTailIn = FVector::ZeroVector;

    float HoodNoseAllow = 0.f, HoodTailAllow = 0.f;
    bool bHeliFlight = false;
    bool bPack = false;
    bool bCabin = false;

    int32 CrSerial = 0, CrAxis = 0;
    float CrKmh = 0.f, CrSign = 1.f, CrLever = 0.f;

    // For the ride.
    float YawRate = 0.f, SteerRate = 0.f;       // degrees a second; the second is what the front wheels ask for
    float Top = 25.f, GearTop = 34.5f;          // m/s: what it reaches, and what its gears are made for
    float Power = 0.f;
    float Under = 0.45f;                        // m: from the middle of its Frame down to the road
    bool bLets = false;                         // a post goes by however near the lens it stands: at that pace it is gone before anybody has seen it
    bool bWheels = false, bWrecks = false;
    float Wheels = 0.f, WheelsTip = 0.f;        // cm: where its wheels stand on their springs, and the front ones more than the rear ones
    bool bEntering = false, bLeaving = false, bJustIn = false;
    float BoardFor = 1.f, DoorSide = -1.f;
    FVector WalkAt = FVector::ZeroVector;       // m: once he has got out his own lens looks at this, from so far, that way
    float WalkLen = 3.25f, WalkYaw = 0.f, WalkPitch = -9.f, WalkFov = 78.f;
};

bool Rides(const FFacts& F) { return CVarRide.GetValueOnGameThread() != 0 && F.Kind <= EKind::Motorcycle; }
bool Heavy() { return CVarHeavy.GetValueOnGameThread() != 0 && CVarHeavyMuch.GetValueOnGameThread() > 0.01f; }

/** A picture: what the boom turns about, which way it goes and how far, and what the lens at its end looks at. Metres, degrees; Fov up and down.
    Two of them mix without the lens cutting across: the boom swings round while what it turns about moves over. */
struct FStand
{
    FVector At = FVector::ZeroVector;
    float Yaw = 0.f, Rise = 0.f, Len = 1.f;     // Yaw: from the lens to At. Rise: how far the lens stands above At
    float Aside = 0.f, Pitch = 0.f, Roll = 0.f, Fov = 54.f;

    /** YawBetween: how far it is round from here to there, for whoever minds which way. Down: how much later it comes down to the height of To. */
    void Mix(const FStand& To, float A, float YawBetween, float Down = 1.f)
    {
        const double Low = FMath::Lerp(At.Z, To.At.Z, static_cast<double>(FMath::Pow(A, Down)));
        At = FMath::Lerp(At, To.At, static_cast<double>(A)); At.Z = Low;
        Yaw += YawBetween * A;
        Rise = FMath::Lerp(Rise, To.Rise, A); Len = FMath::Lerp(Len, To.Len, A);
        Aside = FMath::Lerp(Aside, To.Aside, A); Pitch = FMath::Lerp(Pitch, To.Pitch, A); Roll = FMath::Lerp(Roll, To.Roll, A);
        Fov = FMath::Lerp(Fov, To.Fov, A);
    }
};

/** What the ride remembers from frame to frame. */
struct FRide
{
    PalmDriveRig::FRig Rig;
    PalmDriveRig::FGears Gears;
    PalmDriveRig::FSpring Kick[3], Bump, Tip, Over, Hill;
    bool bInit = false, bHeard = false, bWheels = false;
    int32 CrSerial = 0;
    uint32 Heard = 0;
    float Wheels = 0.f, WheelsTip = 0.f;

    // Room behind the car. Short: how much shorter the boom is than it would like to be. Near: how much shorter it will have to be Soon.
    static constexpr int32 Looks = 4;
    static constexpr float Soon[Looks] = { .15f, .3f, .5f, .8f };
    float Near[Looks] = {};
    int32 Next = 0;
    PalmDriveRig::FSpring Short, Rise, Hop;
    float Clear = 0.f, Still = 0.f, LiftGoal = 0.f, YawWas = 0.f, YawRate = 0.f, Stays = 0.f;
    int32 LiftIn = 0;
    float TrafficRise = 0.f, TrafficRate = 0.f, RoofGoal = 0.f, RoofHold = 0.f;
    double LastRoofLog = -100.;
    bool bTight = true;

    // palm.ChaseCam.Ease, .Tail. By: what stops the boom there, for the log.
    FPalmBoomEase Ease;
    PalmDriveRig::FSpring Tail;
    FName By[Looks + 1];
    struct FSqueeze
    {
        FName By; float Soon = 0.f, Kmh = 0.f, For = 0.f, Most = 0.f, Deep = 0.f, DeepAt = 0.f; int32 Snaps = 0; bool bOn = false;
        FName Corner; float Seen = -1.f, Needs = 0.f, Early = 0.f, Left = 0.f, Aside = 0.f, Hung = 0.f; bool bCame = false;     // of palm.ChaseCam.Corner and .Linger
    } Squeeze;

    // palm.ChaseCam.Corner. Hand: how fast the player turns the view, degrees a second.
    FPalmBoomCorner Corner;
    FName CornerBy;
    float HandWas = 0.f, Hand = 0.f;
    FPalmBoomLinger Linger;                     // palm.ChaseCam.Linger
    float LenWas = 0.f;                         // how long the boom would have been a frame ago with nothing in its way

    PalmDriveRig::FDodge Dodge;                 // palm.ChaseCam: round what stands behind the car

    // Getting in starts from the picture he had on foot; getting out ends in the one he will have.
    bool bIn = false;
    float InT = 0.f, InFor = 1.f, InTurn = 0.f, InArc = 0.f, Out = 0.f;
    FStand From, Walk;
    double OutAt = -1000.;
};

/** How evenly the lens moves beside the car. Kept for the old boom too, so both can be compared from the log. */
struct FEven
{
    FVector Was = FVector::ZeroVector, Moved = FVector::ZeroVector;
    float Yaw = 0.f, Pitch = 0.f, YawMoved = 0.f, PitchMoved = 0.f;
    int32 Known = 0, Frames = 0, Jumps = 0, Draws = 0, Passed = 0, Held = 0, Inside = 0, Hidden = 0, Raised = 0;
    double Jump = 0., Turn = 0., Cost = 0.;
    float JumpMost = 0.f, TurnMost = 0.f, CostMost = 0.f, Closest = 1000.f;
    double Since = -1.;
    bool bRide = false;
};

/** palm.ChaseCam, second by second: frames in which something stood in its way, how much nearer or farther it came in one of them, and how often it had to be pulled in at once. */
struct FTell
{
    double Since = -1.;
    int32 Frames = 0, Held = 0, Pulls = 0, Posts = 0;
    float Was = -1.f, Most = 0.f, Nearest = 1000.f, Farthest = 0.f, Slide = 0.f;
};

bool HeliFlightOn()
{
    static const IConsoleVariable* Flight = nullptr;
    if (!Flight) { Flight = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.HeliFlight")); }
    return Flight && Flight->GetInt() != 0;
}

const FPalmSeatRow* OldSeat(const FString& Id)
{
    static const FPalmSeatRow Seats[] = {
#include "PalmVehicleSeats.inl"
    };
    for (const FPalmSeatRow& Seat : Seats) { if (Id == Seat.Model) { return &Seat; } }
    return nullptr;
}

bool CabinBody(const FString& BodyKey, const FString& Id)
{
    if (CVarViews.GetValueOnGameThread() < 2) { return false; }
    if (CVarCabinAll.GetValueOnGameThread() != 0) { return true; }
    static TArray<FString> Keys;
    static bool bRead = false;
    if (!bRead)
    {
        bRead = true;
        GetDefault<UPalmDriveCamSettings>()->CabinBodies.ParseIntoArray(Keys, TEXT(","), true);
        for (FString& Key : Keys) { Key.TrimStartAndEndInline(); }
    }
    return Keys.Contains(BodyKey) || Keys.Contains(Id) || Keys.Contains(FString(TEXT("*")));
}
}
}

struct FPalmDriveCamState
{
    PalmDriveCam::FProfile P;

    FVector2D PendingLook = FVector2D::ZeroVector;
    double LastLookTime = -1000.0;
    bool bLookBackHeld = false;

    FVector Accel = FVector::ZeroVector, LastVel = FVector::ZeroVector, LastOrigin = FVector::ZeroVector;
    bool bHasLastVel = false, bHasLastOrigin = false;

    float ChaseYaw = 0.f, YawVel = 0.f, FreeYaw = 0.f, FreePitch = 0.f, FreeYawVel = 0.f, FreePitchVel = 0.f;
    float Roll = 0.f, Dist = 0.f, Wanted = 0.f, FocusZ = 0.f, FocusZVel = 0.f, Speed01 = 0.f, AccelPullNow = 0.f, PitchNow = PalmDriveCam::BasePitch, ClimbNow = 0.f;
    float FovNow = 58.f, LensHeight = 0.f, RearViewT = 0.f;
    float WallLift = 0.f, WallLiftVel = 0.f, GuardPull = 0.f, GuardVel = 0.f, FrameTilt = 0.f, DistGrow = 0.f;
    bool bWallLiftSnap = true, bInitTilt = false;
    float SpeedNow = 0.f;

    int32 ViewShown = 0;
    bool bHoodBounds = false, bHoodInit = false;
    float HoodMinX = 0.f, HoodMaxX = 0.f;
    FVector2D HoodLook = FVector2D::ZeroVector;
    float HoodYaw = 0.f, HoodPitch = 0.f, HoodYawVel = 0.f, HoodPitchVel = 0.f, HoodSpeed01 = 0.f, HoodFovNow = 70.f, HoodHeld = 0.f;

    bool bHoodYield = false, bHoodYieldBack = false;
    float HoodRoomFor = 0.f;
    double HoodClock = 0.0;
    FQuat HoodSmoothed = FQuat::Identity;
    FVector HoodLoc = FVector::ZeroVector, HoodLens = FVector::ZeroVector;
    FRotator HoodRot = FRotator::ZeroRotator;
    static void HoodBounds(const APalmVehicle& V, FPalmDriveCamState& S);
    static void HoodPlaces(const APalmVehicle& V, FPalmDriveCamState& S, PalmDriveCam::FFacts& F);
    static void RideFacts(const APalmVehicle& V, PalmDriveCam::FFacts& F);
    static void Stance(const APalmVehicle& V, FPalmCarStance& Out);
    static void Stick(APalmVehicle& V, float Yaw, float Pitch);

    bool bCabinEye = false, bCabinHead = false;
    FVector CabinEye = FVector::ZeroVector, CabinHeadScale = FVector::OneVector;
    float CabinBack = 0.f, CabinNod = 0.f;      // to see the wheel in his hands: cm the lens sits further back, degrees it looks down
    float Calm = 0.f;                           // 0..1: how much shorter the smear of a quick turn is kept
    TWeakObjectPtr<UPoseableMeshComponent> CabinEyeFigure, CabinHeadFigure;
    float LastNear = -1.f;
    static void CabinPlaces(const APalmVehicle& V, FPalmDriveCamState& S, PalmDriveCam::FFacts& F);
    static void CabinHead(APalmVehicle& V, FPalmDriveCamState& S, bool bHide);
    double ShakeClock = 0.0;
    bool bInit = false, bLookingBack = false, bRearView = false;
    FVector ChaseLoc = FVector::ZeroVector;
    FRotator ChaseRot = FRotator::ZeroRotator;

    bool bDriven = false, bHasLast = false, bCut = false;
    uint64 LastFrame = 0;
    double LastTime = 0.0;
    FVector FromLoc = FVector::ZeroVector, LastLoc = FVector::ZeroVector;
    FQuat FromRot = FQuat::Identity, LastRot = FQuat::Identity;
    float FromFov = 76.f, LastFov = 76.f, BlendT = 0.f, BlendDur = 0.f;

    FVector FromRelLoc = FVector::ZeroVector;
    FQuat FromRelRot = FQuat::Identity;
    FTransform LastCarFrame = FTransform::Identity;
    double LastLog = -1000.0;

    int32 CrSerial = 0;
    bool bCrInit = false, bCrSwing = false;
    float CrT = 0.f, CrW = 0.f, CrSide = 1.f, CrAngle = 0.f;

    PalmDriveCam::FRide Ride;
    PalmDriveCam::FEven Even;
    PalmDriveCam::FTell Tell;
    bool bRode = false;
    double SeatedAt = -1.;
};

namespace PalmDriveCam
{
namespace
{

void Notice(const APalmVehicle& Car, const FString& Text, float Seconds)
{
#if PALM_DRIVECAM_PORTHUD
    FPalmPortHud::Flash(Text, Seconds);
#else
    if (AGulfCharacter* Hero = Cast<AGulfCharacter>(Car.GetDriverCharacter())) { Hero->Feedback(Text, Seconds); }
#endif
}

void Row(APalmVehicle& Car, bool bShow, bool bNewNow)
{
#if PALM_DRIVECAM_PORTHUD
    static int32 Shown = -1;
    if (bShow)
    {
        if (GRowOwner.Get() != &Car || Shown != (bNewNow ? 1 : 0))
        {
            GRowOwner = &Car; Shown = bNewNow ? 1 : 0;
            FPalmPortHud::Row(FName(TEXT("DriveCam")), bNewNow ? FString(TEXT("U  ·  Camera: new")) : FString(TEXT("U  ·  Camera: classic")));
        }
    }
    else if (GRowOwner.Get() == &Car) { GRowOwner.Reset(); Shown = -1; FPalmPortHud::Row(FName(TEXT("DriveCam")), FString()); }
#endif
}

float BodyFree(const FFacts& F, const FVector& FocusM, const FVector& BackDir, float LengthM, float LensZ, bool bCarsOnly = false, float* VehicleRoof = nullptr)
{
    FVector Flat(BackDir.X, BackDir.Y, 0.0);
    const float Level = static_cast<float>(Flat.Size());
    if (!F.World || LengthM <= 0.05f || Level < 0.2f) { return LengthM; }
    Flat /= static_cast<double>(Level);
    FCollisionQueryParams Params(FName(TEXT("PalmDriveCamBodies")), false);
    Params.AddIgnoredActor(F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    FHitResult Hit;
    if (!F.World->SweepSingleByObjectType(Hit, FocusM * 100.0, (FocusM + Flat * static_cast<double>(LengthM * Level)) * 100.0, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(25.f), Params)) { return LengthM; }
    const UPrimitiveComponent* Shape = Hit.GetComponent();
    if (Hit.bStartPenetrating || !Shape || (bCarsOnly && !Cast<APalmVehicle>(Hit.GetActor()))) { return LengthM; }
    const float Bottom = static_cast<float>(Shape->Bounds.Origin.Z - Shape->Bounds.BoxExtent.Z) * 0.01f;
    float Top = static_cast<float>(Shape->Bounds.Origin.Z + Shape->Bounds.BoxExtent.Z) * 0.01f;
    if (Cast<APalmVehicle>(Hit.GetActor()))
    {

        Top = (Bottom - 0.19f) + ((Top - Bottom) * 0.5f + 0.19f) / 0.48f;
        if (VehicleRoof)
        {
            *VehicleRoof = Top;
            return FMath::Min(LengthM, Hit.Distance * .01f / Level);
        }
    }
    if (LensZ > Top + 0.3f) { return LengthM; }
    return FMath::Min(LengthM, Hit.Distance * 0.01f / Level);
}

bool HasKeys(const UInputComponent* In)
{
    for (const FInputKeyBinding& Binding : In->KeyBindings)
    {
        if (Binding.Chord.Key == EKeys::U && Binding.KeyEvent == IE_Pressed) { return true; }
    }
    return false;
}

// A trunk or a post is one whatever stands beside it: by its own size, and not by the room around it.
bool Slim(const FHitResult& Met)
{
    const UPrimitiveComponent* What = Met.GetComponent();
    if (!What) { return false; }
    if (What->IsA<UPalmTrunkShape>()) { return true; }
    FBoxSphereBounds Is = What->Bounds;
    if (const UInstancedStaticMeshComponent* Many = Cast<UInstancedStaticMeshComponent>(What))
    {
        FTransform At;
        if (!Many->GetStaticMesh() || !Many->GetInstanceTransform(Met.Item, At, true)) { return false; }
        Is = Many->GetStaticMesh()->GetBounds().TransformBy(At);
    }
    const double Wide = FMath::Max(Is.BoxExtent.X, Is.BoxExtent.Y);
    return Wide < 30.0 && Is.BoxExtent.Z > 75.0;            // half of it, cm
}

bool ThinThing(const FFacts& F, const FHitResult& Met, const FVector& StartCm, const FVector& EndCm, const FCollisionShape& Sphere, const FCollisionQueryParams& Params)
{
    const FVector Way = EndCm - StartCm;
    const double Length = Way.Size();
    if (Length < 1.0) { return false; }
    const FVector Dir = Way / Length;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
    if (Side.IsNearlyZero()) { return false; }
    if (CVarThin.GetValueOnGameThread() != 0 && Slim(Met)) { return true; }
    const double D0 = FMath::Max(0.0, static_cast<double>(Met.Distance) - 100.0), D1 = FMath::Min(Length, static_cast<double>(Met.Distance) + 100.0);
    for (int32 Turn = 0; Turn < 2; ++Turn)
    {
        const FVector Off = Side * (Turn == 0 ? -70.0 : 70.0);
        FHitResult Hit;
        if (F.World->SweepSingleByChannel(Hit, StartCm + Dir * D0 + Off, StartCm + Dir * D1 + Off, FQuat::Identity, ECC_Camera, Sphere, Params)) { return false; }
    }
    return true;
}

float BoomFree(const FFacts& F, const FVector& FocusM, const FVector& BackDir, float WantedM, float MinDistance, float& OutRaw)
{
    OutRaw = WantedM;
    if (!F.World || WantedM <= 0.01f) { return WantedM; }
    FCollisionQueryParams Params(FName(TEXT("PalmDriveCam")), false);
    Params.AddIgnoredActor(F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    const FVector Start = FocusM * 100.0, End = (FocusM + BackDir * WantedM) * 100.0;
    const FCollisionShape Sphere = FCollisionShape::MakeSphere(FMath::Clamp(GetDefault<UPalmDriveCamSettings>()->ProbeRadius, 2.f, 60.f));

    const bool bPassThin = GetDefault<UPalmDriveCamSettings>()->PassThin != 0 && F.Kmh > 8.f;
    for (int32 Try = 0; Try < 6; ++Try)
    {
        FHitResult Hit;
        if (!F.World->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Camera, Sphere, Params)) { break; }
        if (Hit.bStartPenetrating || Hit.Distance <= 0.f)
        {
            if (const UPrimitiveComponent* C = Hit.GetComponent()) { Params.AddIgnoredComponent(C); continue; }
            break;
        }
        if (bPassThin && Hit.GetComponent() && ThinThing(F, Hit, Start, End, Sphere, Params)) { Params.AddIgnoredComponent(Hit.GetComponent()); continue; }
        OutRaw = FMath::Min(OutRaw, Hit.Distance * 0.01f - 0.12f);
        break;
    }
    return FMath::Min(WantedM, FMath::Max(MinDistance, OutRaw));
}

// Never under the ground, nor under the sea.
void KeepOverGround(const FFacts& F, float FocusZ, float MinOverSea, FVector& CamPos)
{
    if (F.World)
    {
        const FCollisionObjectQueryParams Static(ECC_WorldStatic);
        FCollisionQueryParams Params(FName(TEXT("PalmDriveCamGround")), false);
        Params.AddIgnoredActor(F.Actor);
        float Above = 2.f;
        FHitResult Hit;
        if (F.World->LineTraceSingleByObjectType(Hit, CamPos * 100.0, (CamPos + FVector(0.0, 0.0, Above)) * 100.0, Static, Params)) { Above = FMath::Max(0.05f, Hit.Distance * 0.01f - 0.05f); }
        const FVector From = CamPos + FVector(0.0, 0.0, Above);
        if (F.World->LineTraceSingleByObjectType(Hit, From * 100.0, (From - FVector(0.0, 0.0, Above + 0.35f)) * 100.0, Static, Params) && Hit.ImpactPoint.Z * 0.01 < FocusZ + 1.5)
        {
            CamPos.Z = FMath::Max(CamPos.Z, Hit.ImpactPoint.Z * 0.01 + 0.35);
        }
    }

    CamPos.Z = FMath::Max(CamPos.Z, static_cast<double>(SeaLevel + FMath::Max(MinOverSea, 0.4f)));
}

// How far the lens has to look down for the near end of the car to stay in the picture (KeepInFrame).
float EdgeTilt(const FFacts& F, const FPalmDriveCamState& S, const FVector& CamPos, const FVector& Centre, const FVector& Fwd, float GroundZ, const FQuat& Rot)
{
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    if (Set->KeepInFrame <= 0.f) { return 0.f; }
    FVector ToCam(CamPos.X - Centre.X, CamPos.Y - Centre.Y, 0.0);
    const double Flat = ToCam.Size();
    if (Flat <= 0.5) { return 0.f; }
    ToCam /= Flat;

    const float Reach = FMath::Abs(static_cast<float>(FVector::DotProduct(ToCam, Fwd))) * F.Length * 0.5f
        + FMath::Abs(static_cast<float>(FVector::DotProduct(ToCam, FVector(-Fwd.Y, Fwd.X, 0.0)))) * F.Width * 0.5f;
    const FVector Edge(Centre.X + ToCam.X * Reach, Centre.Y + ToCam.Y * Reach, GroundZ + 0.2f);
    const FVector D = (Edge - CamPos).GetSafeNormal();
    const float Below = FMath::RadiansToDegrees(FMath::Atan2(-static_cast<float>(FVector::DotProduct(D, Rot.GetUpVector())), static_cast<float>(FVector::DotProduct(D, Rot.GetForwardVector()))));
    return FMath::Clamp(Below - S.FovNow * 0.5f * FMath::Clamp(Set->KeepInFrame, 0.3f, 1.f), 0.f, 12.f)
        * FMath::Clamp((S.Dist / FMath::Max(S.Wanted, 0.5f) - 0.7f) / 0.3f, 0.f, 1.f);
}

void Begin(const FFacts& F, FPalmDriveCamState& S)
{
    S.P = ProfileOf(F.Kind);
    S.ChaseYaw = S.bHasLast ? static_cast<float>(S.LastRot.Rotator().Yaw) : YawOf(F.Fwd);
    S.YawVel = 0.f; S.FreeYaw = S.FreePitch = S.FreeYawVel = S.FreePitchVel = 0.f; S.Roll = 0.f;
    S.Dist = 0.f;
    S.Speed01 = 0.f; S.AccelPullNow = 0.f; S.PitchNow = BasePitch; S.ClimbNow = 0.f;
    S.bHasLastVel = false; S.bHasLastOrigin = false; S.Accel = FVector::ZeroVector;
    S.bInit = false; S.bLookingBack = false; S.bRearView = false; S.RearViewT = 0.f;
    S.WallLift = S.WallLiftVel = 0.f; S.bWallLiftSnap = true; S.GuardPull = S.GuardVel = 0.f; S.FrameTilt = 0.f; S.bInitTilt = false;
    S.PendingLook = FVector2D::ZeroVector; S.LastLookTime = -1000.0;
    S.DistGrow = 0.f; S.SpeedNow = 0.f; S.bHoodInit = false; S.HoodLook = FVector2D::ZeroVector;
    S.Ride = FRide();
}

void Chase(const FFacts& F, FPalmDriveCamState& S, float FrameDt, FVector& OutLocation, FRotator& OutRotation, float& OutVerticalFovDeg)
{
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    const FProfile& P = S.P;
    if (FrameDt <= 1.e-5f && S.bInit)
    {
        OutLocation = S.ChaseLoc; OutRotation = S.ChaseRot; OutVerticalFovDeg = S.FovNow;
        return;
    }
    const float Dt = FMath::Clamp(FrameDt, 0.f, FMath::Clamp(Set->FrameClamp, 0.05f, 0.5f));
    const bool bSteady = CVarSteady.GetValueOnGameThread() != 0;
    const bool bAir = F.Kind == EKind::Helicopter, bCar = F.Kind == EKind::Car, bTall = F.Kind == EKind::Bus || F.Kind == EKind::Truck;
    const FVector Fwd3 = F.Fwd, Right3 = F.Right, Up3 = F.Up;
    const float Length = F.Length, Height = F.Height;

    const float OwnDist = P.DistanceBase + Length * P.DistancePerLength, OwnHeight = Height + P.HeightOverRoof;
    float ChaseDist = OwnDist, ChaseHeight = OwnHeight;
    if (bCar || bTall)
    {
        const float HintDist = FMath::Max(4.6f, Length * 1.12f + 0.4f), HintHeight = FMath::Max(1.45f, Height * 1.08f);
        const int32 Lens = bCar ? CVarLens.GetValueOnGameThread() : 0;
        ChaseDist = bTall ? FMath::Max(HintDist, OwnDist) : Lens == 2 ? HintDist : HintDist * 0.93f;
        ChaseHeight = bTall ? FMath::Max(HintHeight, OwnHeight) : Lens == 2 ? HintHeight : Lens == 1 ? F.TodayLensHeight : FMath::Max(HintHeight, OwnHeight);
    }
    else if (F.Kind == EKind::Motorcycle) { ChaseDist = FMath::Max(3.5f, Length * 1.5f + 0.5f); ChaseHeight = 1.5f; }
    else if (bAir) { ChaseDist = FMath::Max(11.f, Length + 2.f); ChaseHeight = Height + 2.6f; }
    ChaseDist *= FMath::Clamp(Set->BoomScale, 0.3f, 3.f);
    ChaseHeight += FMath::Clamp(Set->HeightAdd, -2.f, 5.f);

    FVector Vel = F.RoadVelocity;
    if (!F.bRoad)
    {

        Vel = S.bHasLastOrigin && FrameDt > 1.e-4f ? (F.Origin - S.LastOrigin) * 0.01 / static_cast<double>(FrameDt) : FVector::ZeroVector;
        if (Vel.SizeSquared() > 150.0 * 150.0) { Vel = FVector::ZeroVector; S.bHasLastVel = false; }
    }
    S.LastOrigin = F.Origin; S.bHasLastOrigin = true;
    const float Speed = static_cast<float>(Vel.Size());
    S.SpeedNow = Speed;
    const float ForwardSpeed = static_cast<float>(FVector::DotProduct(Vel, Fwd3));
    if (S.bHasLastVel && Dt > 1.e-4f)
    {
        const FVector DV = Vel - S.LastVel;

        S.Accel = FMath::Lerp(S.Accel, (DV / static_cast<double>(Dt)).GetClampedToMaxSize(40.0), static_cast<double>(Damp(7.f, Dt)));
    }
    S.LastVel = Vel; S.bHasLastVel = true;
    const float LateralAccel = static_cast<float>(FVector::DotProduct(S.Accel, Right3)), LongAccel = static_cast<float>(FVector::DotProduct(S.Accel, Fwd3));

    FVector UpMix = (FVector::UpVector + Up3).GetSafeNormal();
    if (UpMix.IsNearlyZero()) { UpMix = FVector::UpVector; }
    const FVector Centre = F.Origin * 0.01 + UpMix * static_cast<double>(Height * 0.5f);
    const float GroundZ = static_cast<float>(Centre.Z) - Height * 0.5f * static_cast<float>(UpMix.Z);

    FVector Fwd(Fwd3.X, Fwd3.Y, 0.0);
    if (Fwd.SizeSquared() < 1.e-4) { Fwd = FVector(Up3.X, Up3.Y, 0.0); }
    Fwd = Fwd.GetSafeNormal(1.e-6, FVector::ForwardVector);

    if (!S.bInit)
    {
        S.bInit = true;
        S.FocusZ = static_cast<float>(Centre.Z) + Height * P.FocusUp; S.FocusZVel = 0.f;
    }

    S.Speed01 = FMath::Lerp(S.Speed01, FMath::Clamp(Speed * 3.6f / P.FastKmh, 0.f, 1.f), Damp(4.f, Dt));
    const float Ease = EaseOut(S.Speed01);

    float TargetYaw = YawOf(Fwd);
    const FVector VelFlat(Vel.X, Vel.Y, 0.0);
    if (ForwardSpeed > 2.f && VelFlat.SizeSquared() > 4.0)
    {
        TargetYaw += FMath::FindDeltaAngleDegrees(TargetYaw, YawOf(VelFlat)) * FMath::Clamp(P.VelocityFollow * Set->VelocityFollowScale, 0.f, 1.f) * FMath::Clamp((ForwardSpeed - 2.f) / 7.f, 0.f, 1.f);
    }
    S.ChaseYaw = SmoothDampAngle(S.ChaseYaw, TargetYaw, S.YawVel, FMath::Lerp(P.YawLagSlow, P.YawLagFast, FMath::Clamp(Speed / 22.f, 0.f, 1.f)) * FMath::Clamp(Set->YawLagScale, 0.05f, 5.f), Dt);

    const FVector2D Look = S.PendingLook;
    S.PendingLook = FVector2D::ZeroVector;
    const float SinceLook = F.World ? static_cast<float>(F.World->GetTimeSeconds() - S.LastLookTime) : 10.f;
    if (Look.SizeSquared() > 1.e-6)
    {
        S.FreeYaw = FMath::Clamp(S.FreeYaw + static_cast<float>(Look.X), -175.f, 175.f);
        S.FreePitch = FMath::Clamp(S.FreePitch - static_cast<float>(Look.Y), bAir ? -35.f : -9.f, bAir ? 70.f : 48.f);
        S.FreeYawVel = S.FreePitchVel = 0.f;
    }
    else if (SinceLook > Set->RecenterDelay)
    {
        S.FreeYaw = SmoothDampAngle(S.FreeYaw, 0.f, S.FreeYawVel, Set->RecenterTime, Dt);
        S.FreePitch = SmoothDamp(S.FreePitch, 0.f, S.FreePitchVel, Set->RecenterTime, Dt);
    }

    if (S.bLookBackHeld != S.bLookingBack) { S.bLookingBack = S.bLookBackHeld; S.Dist = 0.f; S.Roll = -S.Roll; S.bCut = true; }
    const float Yaw = S.ChaseYaw + S.FreeYaw + (S.bLookingBack ? 180.f : 0.f);

    const float FocusTarget = static_cast<float>(Centre.Z) + Height * P.FocusUp, FocusSlack = 0.4f + 0.3f * Height;
    S.FocusZ = SmoothDamp(S.FocusZ, FocusTarget, S.FocusZVel, P.FocusLag, Dt);
    if (FMath::Abs(S.FocusZ - FocusTarget) > FocusSlack) { S.FocusZ = FMath::Clamp(S.FocusZ, FocusTarget - FocusSlack, FocusTarget + FocusSlack); S.FocusZVel = static_cast<float>(Vel.Z); }
    const FVector Focus(Centre.X, Centre.Y, S.FocusZ);

    S.AccelPullNow = FMath::Lerp(S.AccelPullNow, FMath::Clamp(LongAccel * P.AccelPull, -P.MaxAccelPull, P.MaxAccelPull), Damp(4.f, Dt));
    S.Wanted = FMath::Max(P.MinDistance, ChaseDist * (1.f + P.SpeedPull * Ease) + S.AccelPullNow);

    S.ClimbNow = FMath::Lerp(S.ClimbNow, P.ClimbLook > 0.f ? FMath::Clamp(static_cast<float>(Vel.Z) * P.ClimbLook, -7.f, 17.f) : 0.f, Damp(2.2f, Dt));
    const float PitchTarget = BasePitch * (1.f - 0.22f * Ease) + S.FreePitch + S.ClimbNow - FMath::Clamp(LongAccel * P.PitchPerAccel, -2.2f, 2.2f);
    S.PitchNow = FMath::Lerp(S.PitchNow, PitchTarget, Damp(6.f, Dt));

    const float FocusAbove = FocusTarget - GroundZ;
    const float Raise = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp((ChaseHeight - FocusAbove) / FMath::Max(S.Wanted, 1.f), 0.02f, 0.6f)));
    float Elevation = FMath::Clamp(Raise + S.PitchNow - BasePitch, bAir ? -30.f : 2.f, 80.f);

    float LiftTarget = 0.f;
    if (!bAir && !S.bLookingBack && Set->WallLift != 0)
    {
        constexpr float WallRoom = 2.5f, LiftStep = 13.f, LiftMax = 52.f;
        const float Need = FMath::Min(S.Wanted - 0.05f, FMath::Max(WallRoom, Length * 0.5f + FMath::Clamp(Set->WallTailRoom, 0.f, 4.f)));
        float Best = 0.f;
        BoomFree(F, Focus, -FRotator(-Elevation, Yaw, 0.f).Vector(), S.Wanted, P.MinDistance, Best);
        if (Best < FMath::Min(S.Wanted - 0.05f, Need + (S.WallLift > 1.f ? 0.6f : 0.f)))
        {
            for (float E = LiftStep; E <= LiftMax + 0.01f; E += LiftStep)
            {
                float Room = 0.f;
                BoomFree(F, Focus, -FRotator(-FMath::Min(80.f, Elevation + E), Yaw, 0.f).Vector(), S.Wanted, P.MinDistance, Room);
                if (Room > Best + 0.05f) { Best = Room; LiftTarget = E; }
                if (Room >= Need) { break; }
            }
        }
    }
    if (S.bWallLiftSnap) { S.WallLift = LiftTarget; S.WallLiftVel = 0.f; S.bWallLiftSnap = false; }
    else { S.WallLift = SmoothDamp(S.WallLift, LiftTarget, S.WallLiftVel, LiftTarget > S.WallLift ? 0.2f : 0.55f, Dt); }
    Elevation = FMath::Min(80.f, Elevation + S.WallLift);
    const FVector Back = -FRotator(-Elevation, Yaw, 0.f).Vector();
    float Raw = 0.f;
    float Free = BoomFree(F, Focus, Back, S.Wanted, P.MinDistance, Raw);

    {
        static int32 ClipLens = -1;
        if (ClipLens < 0)
        {
            ClipLens = 0; FParse::Value(FCommandLine::Get(), TEXT("-PalmClipLens="), ClipLens);
            if (ClipLens == 1) { UE_LOG(LogTemp, Display, TEXT("PALM_CLIPLENS start value=1 from=command-line: in a mouse look from a car the lens stops before a thin thing within 45 cm of the boom's last metre")); }
        }
        if (ClipLens == 1 && !S.bLookingBack && !bAir && FMath::Abs(S.FreeYaw) > 3.f && F.World && Free > 2.6f)
        {
            FCollisionQueryParams LensParams(FName(TEXT("PalmDriveCamClipLens")), false);
            LensParams.AddIgnoredActor(F.Actor);
            if (F.Driver) { LensParams.AddIgnoredActor(F.Driver); }
            const double LensFrom = static_cast<double>(Free) - 1.0;
            FHitResult LensHit;
            if (F.World->SweepSingleByChannel(LensHit, (Focus + Back * LensFrom) * 100.0, (Focus + Back * (static_cast<double>(Free) + 0.45)) * 100.0, FQuat::Identity, ECC_Camera,
                    FCollisionShape::MakeSphere(45.f), LensParams) && !LensHit.bStartPenetrating && LensHit.Distance > 0.f)
            {
                Free = FMath::Max(P.MinDistance, static_cast<float>(LensFrom) + LensHit.Distance * 0.01f - 0.2f);
                if (S.Dist > Free) { S.Dist = Free; S.DistGrow = 0.f; }
            }
        }
    }

    const bool bGuard = Set->BodyGuard != 0 && !bAir;
    if (S.bLookingBack && bGuard) { Free = FMath::Min(Free, FMath::Max(P.MinDistance, BodyFree(F, Focus, Back, S.Wanted, static_cast<float>(Focus.Z + Back.Z * S.Wanted)) - 0.3f)); }

    if (S.bLookingBack && !bAir)
    {
        S.RearViewT += Dt;
        const float Room = Length * 0.5f + Set->LookBackRoom;
        if (!S.bRearView && Free < Room) { S.bRearView = true; S.RearViewT = 0.f; S.bCut = true; }
        else if (S.bRearView && S.RearViewT > 0.6f && Free >= FMath::Min(S.Wanted - 0.05f, Room + 1.5f)) { S.bRearView = false; S.RearViewT = 0.f; S.Dist = 0.f; S.bCut = true; }
    }
    else { S.bRearView = false; }
    if (S.Dist <= 0.f) { S.Dist = Free; }
    if (Free < S.Dist) { S.Dist = FMath::Lerp(S.Dist, Free, Damp(30.f, Dt)); S.DistGrow = 0.f; }
    else
    {

        const float Gap = Free - S.Dist;
        S.DistGrow = FMath::Min(7.f, S.DistGrow + 28.f * Dt);
        S.Dist += FMath::Min(Gap, FMath::Min(S.DistGrow, FMath::Max(0.25f, Gap * 8.f)) * Dt);
    }

    float PullTarget = 0.f;
    if (bGuard && !S.bLookingBack)
    {
        const float Low = 1.f - FMath::Clamp((Speed * 3.6f - 10.f) / 20.f, 0.f, 1.f);
        const float Nearest = FMath::Max(P.MinDistance, Length * 0.5f + 1.f);
        if (Low > 0.f && S.Dist > Nearest)
        {
            const float Room = BodyFree(F, Focus, Back, S.Dist, static_cast<float>(Focus.Z + Back.Z * S.Dist));
            if (Room < S.Dist) { PullTarget = (S.Dist - FMath::Max(Nearest, Room - 0.3f)) * Low; }
        }
    }
    S.GuardPull = SmoothDamp(S.GuardPull, FMath::Max(0.f, PullTarget), S.GuardVel, PullTarget > S.GuardPull ? 0.18f : 0.5f, Dt);
    FVector CamPos = Focus + Back * static_cast<double>(FMath::Max(0.5f, S.Dist - S.GuardPull));

    const FVector FlatLook = FRotator(0.f, Yaw, 0.f).Vector();

    const float Ahead = (Length * 0.55f + FMath::Lerp(P.LookAhead, P.LookAhead + P.LookAheadFast, Ease)) * FMath::Lerp(1.f, 0.5f, FMath::Clamp(S.WallLift / 52.f, 0.f, 1.f));
    const FVector AimPoint = Focus + FlatLook * static_cast<double>(Ahead) + FVector(0.0, 0.0, P.AimUp - 0.06f * S.FreePitch - (bAir ? 0.1f * S.ClimbNow : 0.f));
    if (S.bRearView)
    {

        const FVector Tail = FRotator(0.f, S.ChaseYaw + 180.f, 0.f).Vector();
        CamPos = FVector(Centre.X, Centre.Y, S.FocusZ + Height * (0.5f - P.FocusUp) + 0.28f) + Tail * static_cast<double>(FMath::Max(0.f, Length * 0.5f - 1.f));
    }

    KeepOverGround(F, S.FocusZ, P.MinOverSea, CamPos);

    FQuat Rot = S.bRearView ? FRotator(-FMath::Clamp(7.f + 0.6f * S.FreePitch, -20.f, 40.f), Yaw, 0.f).Quaternion()
                            : (AimPoint - CamPos).GetSafeNormal(1.e-6, FlatLook).Rotation().Quaternion();
    S.FovNow = FMath::Clamp(FMath::Lerp(P.Fov, P.FovFast, Ease) + FMath::Clamp(LongAccel * 0.25f, -1.5f, 2.5f) + Set->FovAdd, 20.f, 110.f);

    const float TiltTarget = S.bRearView ? 0.f : EdgeTilt(F, S, CamPos, Centre, Fwd, GroundZ, Rot);
    S.FrameTilt = S.bCut || !S.bInitTilt ? TiltTarget : FMath::Lerp(S.FrameTilt, TiltTarget, Damp(8.f, Dt));
    S.bInitTilt = true;
    if (S.FrameTilt > 0.01f) { Rot = Rot * FRotator(-S.FrameTilt, 0.f, 0.f).Quaternion(); }

    const float Lean = FMath::Clamp(Set->LeanScale, 0.f, 4.f), ShakeK = FMath::Clamp(Set->ShakeScale, 0.f, 4.f);
    const float RollTarget = bSteady ? 0.f : (FMath::Clamp(LateralAccel * P.RollPerG, -P.MaxRoll, P.MaxRoll) + FMath::Clamp(F.BankDeg * P.BankFollow, -P.MaxRoll, P.MaxRoll)) * Lean * (S.bLookingBack ? -1.f : 1.f);
    S.Roll = FMath::Lerp(S.Roll, RollTarget, Damp(P.BankFollow > 0.f ? 7.f : 3.5f, Dt));
    S.ShakeClock += Dt;
    const float Sh = bSteady ? 0.f : (P.ShakeFast * S.Speed01 * S.Speed01 + P.ShakeIdle) * ShakeK;
    const FRotator Shake(Noise(S.ShakeClock * 13.0, 1.3f) * Sh, Noise(S.ShakeClock * 11.0, 5.9f) * Sh, Noise(S.ShakeClock * 9.0, 9.4f) * Sh * 0.6f);
    const FVector ShakePos = bSteady ? FVector::ZeroVector : FVector(0.0, Noise(S.ShakeClock * 12.0, 2.2f), Noise(S.ShakeClock * 14.0, 4.4f)) * static_cast<double>(0.02f * S.Speed01 * S.Speed01 * ShakeK);

    S.LensHeight = static_cast<float>(CamPos.Z) - GroundZ;
    OutLocation = (CamPos + Rot.RotateVector(ShakePos)) * 100.0;
    OutRotation = (Rot * Shake.Quaternion() * FRotator(0.f, 0.f, S.Roll).Quaternion()).Rotator();
    OutVerticalFovDeg = S.FovNow;
    S.ChaseLoc = OutLocation; S.ChaseRot = OutRotation;
}

// What stopped the last boom that Room has felt for.
FName GStops;
FName NameOf(const FHitResult& Hit)
{
    const UPrimitiveComponent* What = Hit.GetComponent();
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(What);
    return Mesh && Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetFName() : What ? What->GetFName() : NAME_None;
}

// How long a boom there is room for from At towards Dir. With Passed a post, a trunk or a sign is let past and counted, unless the lens would stand in it.
// The top of a wall that only brushes the ball from below does not stop it: Over says how many degrees higher it is clear of that.
float Room(const FFacts& F, const FVector& At, const FVector& Dir, float Want, int32* Passed, float* Over = nullptr)
{
    GStops = NAME_None;
    if (!F.World || Want <= 0.05f) { return Want; }
    constexpr float Gap = 0.12f, Thick = 0.8f;
    FCollisionQueryParams Params(FName(TEXT("PalmDriveRide")), false);
    Params.AddIgnoredActor(F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    // 18 cm: the corners of what a wide lens sees nearest to it.
    const float Wide = FMath::Clamp(GetDefault<UPalmDriveCamSettings>()->ProbeRadius, 18.f, 60.f);
    FCollisionShape Ball = FCollisionShape::MakeSphere(Wide);
    const FVector Start = At * 100.0, End = (At + Dir * static_cast<double>(Want)) * 100.0;
    float From = 0.f, Met = Want;
    bool bBrushed = false;
    for (int32 Try = 0; Try < 6; ++Try)
    {
        FHitResult Hit;
        if (!F.World->SweepSingleByChannel(Hit, Start + Dir * (From * 100.0), End, FQuat::Identity, ECC_Camera, Ball, Params)) { return Want; }
        if (Hit.bStartPenetrating || Hit.Distance <= 0.f)
        {
            if (From > 0.f) { GStops = NameOf(Hit); return Met - Gap; }           // no post: it goes on
            const UPrimitiveComponent* Around = Hit.GetComponent();
            if (!Around) { return Want; }
            Params.AddIgnoredComponent(Around);
            continue;
        }
        Met = From + Hit.Distance * 0.01f;
        Hit.Distance = Met * 100.f;
        const float Under = static_cast<float>(At.Z + Dir.Z * Met - Hit.ImpactPoint.Z * 0.01);
        if (!bBrushed && Under > 0.08f && Met > 1.f)
        {
            bBrushed = true;
            if (Over) { *Over = FMath::RadiansToDegrees((Wide * 0.01f + 0.03f - Under) / Met); }
            Ball = FCollisionShape::MakeSphere(7.f);
            From = Met;
            continue;
        }
        if (!Passed || (Met > Want - Thick && !F.bLets) || !ThinThing(F, Hit, Start, End, Ball, Params)) { GStops = NameOf(Hit); return Met - Gap; }
        ++*Passed;
        From = Met + Thick;
        if (From >= Want) { return Want; }
    }
    return Met - Gap;
}

// That boom, but no longer than that the car is to be seen from this part of its height up, and not its roof alone over the top of a wall or a hedge.
float Seen(const FFacts& F, const FVector& At, const FVector& Dir, float Free, float Part = 0.4f)
{
    const FVector Lens = (At + Dir * static_cast<double>(Free)) * 100.0, In = F.Frame.InverseTransformPosition(Lens);
    const double L = F.Length * 50.0, W = F.Width * 50.0, Out = Dir.SizeSquared2D();
    const FVector Low = F.Frame.TransformPosition(FVector(FMath::Clamp(In.X, -L, L), FMath::Clamp(In.Y, -W, W), F.Height * Part * 100.0 - F.Under * 100.0));
    if (!F.World || Out < 0.05 || FVector::DistSquared(Low, Lens) < 3600.0) { return Free; }
    FCollisionQueryParams Params(FName(TEXT("PalmDriveRideSeen")), false, F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    FHitResult Hit;
    if (!F.World->LineTraceSingleByChannel(Hit, Low, Lens, ECC_Camera, Params) || Hit.bStartPenetrating) { return Free; }
    if (ThinThing(F, Hit, Low, Lens, FCollisionShape::MakeSphere(12.f), Params)) { return Free; }
    const FVector Stop = Hit.ImpactPoint * 0.01 - At;
    return FMath::Clamp(static_cast<float>((Stop.X * Dir.X + Stop.Y * Dir.Y) / Out) - 0.35f, 0.f, Free);
}

// How much higher the lens has to be to pass over the car itself and not through it, as it may on its way round a van. Nothing a step beside it.
float OverRoof(const FFacts& F, const FVector& Lens)
{
    const FVector In = F.Frame.InverseTransformPosition(Lens * 100.0) * 0.01;
    const float Beside = FMath::Max(FMath::Abs(static_cast<float>(In.X)) - F.Length * 0.5f, FMath::Abs(static_cast<float>(In.Y)) - F.Width * 0.5f);
    return FMath::Max(0.f, F.Height - F.Under + 0.3f - static_cast<float>(In.Z)) * (1.f - PalmDriveRig::Smooth(0.2f, 1.6f, Beside));
}

// How much higher a lens that is pressed up to the car has to be to look over its boot and a wing on it.
float OverTail(const FFacts& F, const FVector& Lens)
{
    const FVector In = F.Frame.InverseTransformPosition(Lens * 100.0) * 0.01;
    const float Beside = FMath::Max(FMath::Abs(static_cast<float>(In.X)) - F.Length * 0.5f, FMath::Abs(static_cast<float>(In.Y)) - F.Width * 0.5f);
    return FMath::Max(0.f, F.Height - F.Under + 0.6f - static_cast<float>(In.Z)) * (1.f - PalmDriveRig::Smooth(0.3f, 0.95f, Beside));
}

// How much of that there is room for: not through an awning.
float Headroom(const FFacts& F, const FVector& Lens, float Up)
{
    if (!F.World || Up < 0.005f) { return FMath::Max(0.f, Up); }
    FCollisionQueryParams Params(FName(TEXT("PalmDriveRideTail")), false, F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    FHitResult Hit;
    if (!F.World->SweepSingleByChannel(Hit, Lens * 100.0, (Lens + FVector(0.0, 0.0, Up)) * 100.0, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(16.f), Params)) { return Up; }
    return Hit.bStartPenetrating ? 0.f : FMath::Max(0.f, Hit.Distance * 0.01f - 0.04f);
}

PalmDriveRig::FShape ShapeOf(const FFacts& F, const FProfile& P)
{
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    PalmDriveRig::FShape A;
    const float Usual = FMath::Max(4.6f, F.Length * 1.12f + 0.4f);
    A.DistRest = Usual * 1.03f; A.DistFast = Usual * 0.875f;
    A.HighRest = FMath::Max(1.9f, F.Height + 0.95f); A.HighFast = FMath::Max(1.5f, F.Height + 0.4f);
    if (F.Kind == EKind::Bus || F.Kind == EKind::Truck)
    {
        const float Far = FMath::Max(Usual, P.DistanceBase + F.Length * P.DistancePerLength);
        A.DistRest = Far * 1.03f; A.DistFast = Far * 0.95f;
        A.HighRest = F.Height + P.HeightOverRoof + 0.2f; A.HighFast = F.Height + P.HeightOverRoof - 0.4f;
        A.FovRest = 56.f; A.FovFast = 70.f; A.HorizonRest = 0.33f; A.HorizonFast = 0.4f;
        A.TurnRest = 0.5f; A.TurnFast = 0.3f; A.Follow = 0.4f; A.LeadMost = 9.f; A.GiveMost = 0.6f; A.Lean = 0.16f; A.LeanMost = 2.2f; A.BackRoom = 1.5f; A.BackHigh = 0.6f;
    }
    else if (F.Kind == EKind::Motorcycle)
    {
        const float Far = FMath::Max(3.5f, F.Length * 1.5f + 0.5f);
        A.DistRest = Far * 1.06f; A.DistFast = Far * 0.95f; A.HighRest = 1.8f; A.HighFast = 1.45f;
        A.FovRest = 56.f; A.FovFast = 80.f; A.HorizonRest = 0.4f; A.HorizonFast = 0.46f;
        A.TurnRest = 0.28f; A.TurnFast = 0.15f; A.Follow = 0.5f; A.GiveMost = 0.6f; A.Lean = 0.f; A.BackRoom = 0.7f; A.BackHigh = 0.3f;
    }
    if (Heavy())
    {
        // Little ones are thrown about, big ones come round like a ship.
        const float Much = FMath::Clamp(CVarHeavyMuch.GetValueOnGameThread(), 0.f, 1.5f);
        const bool bBig = F.Kind == EKind::Bus || F.Kind == EKind::Truck, bBike = F.Kind == EKind::Motorcycle;
        A.Weight = Much * (bBig ? 0.8f : bBike ? 0.75f : 1.f);
        A.Give = bBig ? 2.2f : bBike ? 3.1f : 2.7f;
        A.DistFast *= bBig ? 1.f : 1.05f;
        A.TurnRest += (bBig ? 0.35f : bBike ? 0.3f : 0.49f) * Much; A.TurnFast += (bBig ? 0.22f : bBike ? 0.2f : 0.32f) * Much;
        A.LeadTime += 0.1f * Much; A.LeadMost *= 1.f + 0.64f * Much;
        A.Lean *= 1.f + 0.75f * Much; A.LeanMost *= 1.f + 0.5f * Much;
    }
    const float Boom = FMath::Clamp(Set->BoomScale, 0.3f, 3.f), Higher = FMath::Clamp(Set->HeightAdd, -2.f, 5.f), Late = FMath::Clamp(Set->YawLagScale, 0.05f, 5.f);
    A.DistRest *= Boom; A.DistFast *= Boom; A.HighRest += Higher; A.HighFast += Higher; A.TurnRest *= Late; A.TurnFast *= Late;
    A.Follow = FMath::Clamp(A.Follow * Set->VelocityFollowScale, 0.f, 1.f);
    A.Lean *= FMath::Clamp(Set->LeanScale, 0.f, 4.f);
    return A;
}

// The lens behind a car, a lorry or a motorbike. Where it would like to be is PalmDriveRig.h; here the city has its say, and his hand.
void Ride(const FFacts& F, FPalmDriveCamState& S, float FrameDt, FVector& OutLocation, FRotator& OutRotation, float& OutVerticalFovDeg)
{
    if (FrameDt <= 1.e-5f && S.bInit)
    {
        OutLocation = S.ChaseLoc; OutRotation = S.ChaseRot; OutVerticalFovDeg = S.FovNow;
        return;
    }
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    FRide& R = S.Ride;
    const float Dt = FMath::Clamp(FrameDt, 0.f, FMath::Clamp(Set->FrameClamp, 0.05f, 0.5f));
    const float Feel = CVarSteady.GetValueOnGameThread() != 0 ? 0.f : FMath::Clamp(CVarFeel.GetValueOnGameThread(), 0.f, 2.f);
    const PalmDriveRig::FShape A = ShapeOf(F, S.P);
    const bool bHeavy = A.Weight > 0.f;

    // The car as it goes along the road, not its body: that nods, sways and bounces on its springs, and the lens is not to do it too.
    const FQuat Frame = F.Frame.GetRotation();
    const FVector CarFwd = Frame.GetForwardVector(), CarRight = Frame.GetRightVector(), CarUp = Frame.GetUpVector(), Origin = F.Frame.GetLocation() - CarUp * static_cast<double>(F.Under * 100.f);

    // Put somewhere else: a new picture, not a flight across the town.
    const FVector Vel = F.RoadVelocity;
    if (S.bInit && S.bHasLastOrigin && FVector::DistSquared2D(Origin, S.LastOrigin) > FMath::Square(800.0 + 300.0 * Vel.Size() * Dt)) { S.bInit = S.bHasLastVel = false; S.Accel = FVector::ZeroVector; S.bCut = true; }
    S.LastOrigin = Origin; S.bHasLastOrigin = true;

    FVector Fwd(CarFwd.X, CarFwd.Y, 0.0);
    if (Fwd.SizeSquared() < 1.e-4) { Fwd = FVector(CarUp.X, CarUp.Y, 0.0); }
    Fwd = Fwd.GetSafeNormal(1.e-6, FVector::ForwardVector);
    FVector UpMix = (FVector::UpVector + CarUp).GetSafeNormal();
    if (UpMix.IsNearlyZero()) { UpMix = FVector::UpVector; }
    const FVector Centre = Origin * 0.01 + UpMix * static_cast<double>(F.Height * 0.5f);
    const float GroundZ = static_cast<float>(Centre.Z) - F.Height * 0.5f * static_cast<float>(UpMix.Z);

    if (S.bHasLastVel && Dt > 1.e-4f)
    {
        S.Accel = FMath::Lerp(S.Accel, ((Vel - S.LastVel) / static_cast<double>(Dt)).GetClampedToMaxSize(40.0), static_cast<double>(Damp(9.f, Dt)));
        const float Landing = static_cast<float>(Vel.Z - S.LastVel.Z) / Dt - 15.f;
        if (Landing > 0.f) { R.Kick[2].V -= FMath::Min(Landing, 60.f) * Dt * 0.35f * Feel; }        // down on its wheels again
    }
    S.LastVel = Vel; S.bHasLastVel = true;

    PalmDriveRig::FCar C;
    C.Heading = YawOf(Fwd);
    C.Speed = static_cast<float>(Vel.Size2D()); C.Forward = static_cast<float>(FVector::DotProduct(Vel, Fwd));
    C.Slip = C.Speed > 0.7f ? FMath::FindDeltaAngleDegrees(C.Heading, YawOf(Vel)) : 0.f;
    C.Top = F.Top; C.YawRate = F.YawRate; C.SteerRate = F.SteerRate; C.Power = F.Power;
    C.LongAccel = static_cast<float>(FVector::DotProduct(S.Accel, Fwd)); C.SideAccel = static_cast<float>(FVector::DotProduct(S.Accel, CarRight));
    S.SpeedNow = C.Speed; S.Speed01 = FMath::Clamp(C.Speed / FMath::Max(8.f, C.Top), 0.f, 1.f);

    const float SlopeNow = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(CarFwd.Z), -0.5f, 0.5f)));
    const bool bNew = !S.bInit;
    if (bNew)
    {
        S.bInit = true;
        R.Rig.Snap(A, C); R.Hill.Set(SlopeNow); R.Over.Set(GroundZ); R.Short.Set(0.f);
        R.YawWas = C.Heading; R.YawRate = 0.f; R.CrSerial = F.CrSerial; R.LiftGoal = 0.f; R.bWheels = false;
        for (float& Near : R.Near) { Near = 0.f; }
        R.Dodge.Clear(); S.Tell.Was = -1.f;
        S.FreeYaw = S.FreePitch = S.FreeYawVel = S.FreePitchVel = 0.f;
        S.WallLift = S.GuardPull = S.GuardVel = S.FrameTilt = 0.f; S.bInitTilt = false;
    }
    if (const int32 Change = R.Gears.Turn(C.Speed / FMath::Max(8.f, F.GearTop), FMath::Abs(F.Power), Dt); Change > 0 && F.Power > 0.5f && C.Forward > 3.f) { R.Rig.Shift(Feel); }
    R.Rig.Move(A, C, Dt, Feel);

    // Up and down it is the slowest of all.
    R.Hill.To(SlopeNow, 5.f, Dt);
    R.Over.To(GroundZ, 11.f, Dt);
    const float Slack = 0.4f + 0.3f * F.Height;
    if (FMath::Abs(R.Over.X - GroundZ) > Slack) { R.Over.X = FMath::Clamp(R.Over.X, GroundZ - Slack, GroundZ + Slack); R.Over.V = static_cast<float>(Vel.Z); }

    // Blows. The lens goes on the way the car was going when it was stopped, and away from what blows up near by.
    if (F.CrSerial != R.CrSerial)
    {
        R.CrSerial = F.CrSerial;
        const FVector Face = (F.CrAxis == 0 ? Fwd : FVector(CarRight.X, CarRight.Y, 0.0)) * static_cast<double>(F.CrSign);
        const float Hard = FMath::Min(5.5f, F.CrKmh * 0.1f) * Feel * (F.bWrecks || bHeavy ? 0.45f : 1.f);
        if (bHeavy)         // from ahead it runs up to the car; from the side or from behind that is less
        {
            const bool bNose = F.CrAxis == 0 && F.CrSign > 0.f;
            R.Rig.Blow.bGraded = CVarBlow.GetValueOnGameThread() != 0;
            R.Rig.Blow.Hit((R.Rig.Blow.bGraded ? PalmDriveRig::Smooth(9.f, 62.f, F.CrKmh) : PalmDriveRig::Smooth(6.f, 52.f, F.CrKmh)) * (bNose ? 1.f : 0.5f) * Feel * FMath::Min(1.f, A.Weight), F.CrAxis == 1 ? F.CrSign : 0.6f * FMath::Sign(F.CrLever));
        }
        if (bHeavy && R.Rig.Blow.bGraded)       // the harder of two blows, and not the sum of them; a scratch pushes nothing
        {
            const float Push = Hard * PalmDriveRig::Smooth(4.f, 30.f, F.CrKmh);
            const auto Shove = [](float& V, float By) { V = V * By <= 0.f ? V + By : FMath::Abs(By) > FMath::Abs(V) ? By : V; };
            Shove(R.Kick[0].V, static_cast<float>(Face.X) * Push); Shove(R.Kick[1].V, static_cast<float>(Face.Y) * Push); Shove(R.Kick[2].V, -0.2f * Push);
        }
        else
        {
            R.Kick[0].V += static_cast<float>(Face.X) * Hard; R.Kick[1].V += static_cast<float>(Face.Y) * Hard; R.Kick[2].V -= 0.2f * Hard;
        }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVERIDE blow id=%s into_kmh=%.1f face=%s push_ms=%.2f"), *F.Id, F.CrKmh, F.CrAxis == 0 ? (F.CrSign > 0.f ? TEXT("nose") : TEXT("tail")) : TEXT("flank"), Hard);
    }
    if (!R.bHeard) { R.bHeard = true; R.Heard = PalmCity::Now(F.World).Last; }
    PalmCity::Since(F.World, R.Heard, [&](const FPalmEvent& Event)
    {
        if (Event.Kind != EPalmEvent::Blast) { return; }
        const FVector Way = Centre - Event.Where * 0.01;
        const float Close = 1.f - static_cast<float>(Way.Size()) / 45.f;
        if (Close <= 0.f) { return; }
        const FVector Push = Way.GetSafeNormal() * static_cast<double>(3.2f * Close * Close * FMath::Clamp(Event.Power, 0.f, 2.f) * Feel);
        R.Kick[0].V += static_cast<float>(Push.X); R.Kick[1].V += static_cast<float>(Push.Y); R.Kick[2].V += FMath::Abs(static_cast<float>(Push.Z)) + 0.25f * static_cast<float>(Push.Size());
    });
    const float KickStop = bHeavy && R.Rig.Blow.bGraded && R.Rig.Blow.Since < 2.5f ? 0.8f : 0.55f;           // after a blow it comes to rest at once
    for (PalmDriveRig::FSpring& Kick : R.Kick) { Kick.To(0.f, 11.f, Dt, KickStop); Kick.X = FMath::Clamp(Kick.X, -0.4f, 0.4f); }

    // The road under its wheels.
    if (F.bWheels && R.bWheels)
    {
        R.Bump.V += FMath::Clamp(F.Wheels - R.Wheels, -6.f, 6.f) * (bHeavy ? 0.17f : 0.07f) * Feel;
        R.Tip.V += FMath::Clamp(F.WheelsTip - R.WheelsTip, -6.f, 6.f) * (bHeavy ? 2.6f : 1.1f) * Feel;
    }
    R.bWheels = F.bWheels; R.Wheels = F.Wheels; R.WheelsTip = F.WheelsTip;
    if (bHeavy) { R.Bump.To(0.f, 25.f, Dt, 0.55f); R.Tip.To(0.f, 23.f, Dt, 0.55f); }        // a kerb is one knock, and not a tremble
    else { R.Bump.To(0.f, 17.f, Dt, 0.45f); R.Tip.To(0.f, 15.f, Dt, 0.45f); }
    const float BumpMost = bHeavy ? 0.06f : 0.03f, TipMost = bHeavy ? 1.f : 0.5f;

    // His hand on the mouse or on the right stick turns it at once. When he lets go it comes back by itself, but only once the car goes somewhere.
    // The game that plays itself looks round at a red light, and lets go when it has seen enough.
    const UPalmAuto* Plays = UPalmAuto::Of(F.World);
    const FVector2D Look = S.PendingLook;
    S.PendingLook = FVector2D::ZeroVector;
    if (Look.SizeSquared() > 1.e-6)
    {
        S.FreeYaw = FMath::Clamp(S.FreeYaw + static_cast<float>(Look.X), -178.f, 178.f);
        S.FreePitch = FMath::Clamp(S.FreePitch - static_cast<float>(Look.Y), -14.f, 48.f);
        S.FreeYawVel = S.FreePitchVel = 0.f;
    }
    else if (F.World && F.World->GetTimeSeconds() - S.LastLookTime > Set->RecenterDelay + 0.3f && (C.Speed > 2.5f || S.LastLookTime < 0.0 || (Plays && Plays->IsOn())))     // below 0: he asked for it
    {
        const float Before = S.FreeYaw, Quick = S.LastLookTime < 0.0 ? 150.f : 85.f, Most = Quick * Dt;
        S.FreeYaw = SmoothDamp(S.FreeYaw, 0.f, S.FreeYawVel, Set->RecenterTime * 1.4f, Dt);
        if (FMath::Abs(S.FreeYaw - Before) > Most) { S.FreeYaw = Before + FMath::Clamp(S.FreeYaw - Before, -Most, Most); S.FreeYawVel = FMath::Clamp(S.FreeYawVel, -Quick, Quick); }
        S.FreePitch = SmoothDamp(S.FreePitch, 0.f, S.FreePitchVel, Set->RecenterTime * 1.4f, Dt);
    }
    if (S.bLookBackHeld != S.bLookingBack) { S.bLookingBack = S.bLookBackHeld; S.bCut = true; R.Short.Set(0.f); S.WallLift = R.LiftGoal = 0.f; for (float& Near : R.Near) { Near = 0.f; } }

    // The picture it would like. The boom turns about a place just over the roof: however short it gets, the lens looks over the car.
    FStand Now;
    const float Roof = F.Height + 0.1f;
    const float Ahead = 1.f - FMath::Clamp(FMath::Abs(S.FreeYaw) / 40.f, 0.f, 1.f);
    Now.At = FVector(Centre.X, Centre.Y, R.Over.X + Roof);
    Now.Yaw = R.Rig.Yaw + S.FreeYaw + (S.bLookingBack ? 180.f : 0.f);
    {
        const float Flat = R.Rig.Dist - R.Rig.Along.X;
        const FVector Out = FRotator(0.f, Now.Yaw, 0.f).Vector() * static_cast<double>(-Flat) - Fwd * static_cast<double>(R.Rig.Along.X)
            + FVector(R.Kick[0].X, R.Kick[1].X, R.Kick[2].X + FMath::Clamp(R.Bump.X, -BumpMost, BumpMost) + R.Rig.High - Roof - FMath::Sin(FMath::DegreesToRadians(R.Hill.X)) * Flat * 0.6f * (S.bLookingBack ? -1.f : 1.f));
        Now.Yaw = YawOf(-Out);
        Now.Len = static_cast<float>(Out.Size());
        Now.Rise = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(Out.Z) / FMath::Max(0.1f, Now.Len), -1.f, 1.f))) + S.FreePitch;
    }
    S.FovNow = FMath::Clamp(R.Rig.Fov + Set->FovAdd, 20.f, 110.f);
    Now.Fov = S.FovNow;
    Now.Aside = S.bLookingBack ? 0.f : R.Rig.Look.X * Ahead;
    Now.Pitch = PalmDriveRig::PitchFor(R.Rig.Horizon, Now.Fov) + (R.Rig.Nod.X + 0.6f * R.Hill.X) * (S.bLookingBack ? -1.f : 1.f) - S.FreePitch + FMath::Clamp(R.Tip.X, -TipMost, TipMost);
    const float Bank = S.P.BankFollow > 0.f ? FMath::Clamp(F.BankDeg * 0.2f, -8.f, 8.f) : 0.f;
    S.Roll = S.P.BankFollow > 0.f ? FMath::Lerp(S.Roll, Bank * Feel, Damp(6.f, Dt)) : R.Rig.Lean.X;
    Now.Roll = S.Roll * (S.bLookingBack ? -1.f : 1.f);
    if (bHeavy && !S.bLookingBack)
    {
        const PalmDriveRig::FBlow& Blow = R.Rig.Blow;
        Now.Len -= Blow.Near() * FMath::Clamp(Now.Len - F.Length * 0.5f - 1.75f, 0.f, Blow.bGraded ? 1.15f : 1.7f);
        const float Nods = Blow.Nods();
        Now.Pitch -= 1.9f * Nods; Now.Roll += 1.6f * Nods * Blow.Side;
    }

    // Getting in: from the picture he had on foot, round the car, in one move.
    if (bNew && (F.bEntering || F.bJustIn))
    {
        const APawn* Him = Cast<APawn>(F.Driver);
        const APlayerController* PC = Him && Him->GetController() ? Cast<APlayerController>(Him->GetController()) : F.Actor ? Cast<APlayerController>(F.Actor->GetController()) : nullptr;
        if (Him && PC && PC->PlayerCameraManager)
        {
            const FMinimalViewInfo& Was = PC->PlayerCameraManager->GetCameraCacheView();
            const FVector Lens = Was.Location * 0.01, Way = Was.Rotation.Vector();
            const FVector To = Him->GetActorLocation() * 0.01 - Lens;
            const float Off = static_cast<float>(FVector::DotProduct(To, Way));
            // Only from his own lens. A film camera that gives the picture back is a cut.
            const bool bHis = Off > -1.5f && Off < 6.f && (To - Way * static_cast<double>(Off)).Size() < 2.0 && Was.FOV > 50.f;
            if (bHis && FVector::Dist(Lens, Centre) < 15.0)
            {
                R.bIn = true; R.InT = 0.f;
                R.From.Len = FMath::Clamp(Off, 0.4f, 8.f);
                R.From.At = Lens + Way * static_cast<double>(R.From.Len);
                R.From.Yaw = static_cast<float>(Was.Rotation.Yaw); R.From.Rise = -static_cast<float>(FRotator::NormalizeAxis(Was.Rotation.Pitch));
                R.From.Aside = 0.f; R.From.Pitch = -R.From.Rise; R.From.Roll = static_cast<float>(FRotator::NormalizeAxis(Was.Rotation.Roll));
                R.From.Fov = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(Was.FOV, 20.f, 150.f)) * 0.5f) / ViewAspect()));
                R.InTurn = FMath::FindDeltaAngleDegrees(Now.Yaw, R.From.Yaw);
                if (FMath::Abs(R.InTurn) > 150.f && R.InTurn * F.DoorSide > 0.f) { R.InTurn -= 360.f * FMath::Sign(R.InTurn); }      // round by the door, where he is
                // As long as he takes to get in: a whole side of the street goes past on the way round.
                R.InFor = F.bEntering ? FMath::Clamp(FMath::Max(F.BoardFor + 0.35f, FMath::Abs(R.InTurn) / 45.f), 1.4f, 5.2f) : FMath::Clamp(FMath::Abs(R.InTurn) / 60.f, 0.9f, 3.f);
                R.InArc = F.bEntering ? FMath::Clamp((R.InFor - 1.2f) / 2.4f, 0.f, 1.f) : 0.f;
                UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVERIDE in id=%s turn=%.0f from_m=%.2f seconds=%.2f boarding=%.2f"), *F.Id, R.InTurn, FVector::Dist2D(Lens, Centre), R.InFor, F.BoardFor);
            }
        }
    }
    if (R.bIn)
    {
        R.InT += Dt * (1.f + FMath::Clamp(C.Speed / 3.f, 0.f, 1.f));        // he drives off already
        const float Way = (R.InT - Dt) / R.InFor, Left = 1.f - PalmDriveRig::Glide(Way);
        if (Way >= 1.f) { R.bIn = false; }
        else
        {
            Now.Mix(R.From, Left, R.InTurn, 4.f);
            // Up and out on its way: over the heads of those who stand about him, and not along the doors.
            const float Arc = R.InArc * PalmDriveRig::Smooth(0.f, 0.3f, Way) * (1.f - PalmDriveRig::Smooth(0.45f, 1.f, Way));
            Now.Len += 1.4f * Arc * PalmDriveRig::Between(1.2f, 2.6f, R.From.Len); Now.Rise += 9.f * Arc; Now.Pitch -= 8.f * Arc;
        }
    }
    // Getting out: to where his own lens will be.
    if (!F.bLeaving && R.Out <= 0.f) { R.OutAt = -1000.0; }
    R.Out = FMath::Clamp(R.Out + (F.bLeaving ? Dt / FMath::Max(0.5f, F.BoardFor - 0.05f) : -Dt / 0.8f), 0.f, 1.f);
    if (F.bLeaving)
    {
        FStand To;
        To.At = F.WalkAt; To.Len = F.WalkLen; To.Yaw = F.WalkYaw; To.Rise = -F.WalkPitch; To.Pitch = F.WalkPitch;
        To.Fov = FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FMath::Clamp(F.WalkFov, 20.f, 150.f)) * 0.5f) / ViewAspect()));
        if (R.OutAt < 0.0) { UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVERIDE out id=%s seconds=%.2f to_m=%.2f arm=%.2f"), *F.Id, F.BoardFor, FVector::Dist2D(F.WalkAt, Centre), F.WalkLen); }
        if (R.Out <= Dt * 3.f) { R.Walk = To; }
        else { R.Walk.Mix(To, Damp(9.f, Dt), FMath::FindDeltaAngleDegrees(R.Walk.Yaw, To.Yaw)); }
        R.OutAt = F.World ? F.World->GetTimeSeconds() : 0.0;
    }
    if (R.Out > 0.f) { Now.Mix(R.Walk, PalmDriveRig::Smoother(R.Out), FMath::FindDeltaAngleDegrees(Now.Yaw, R.Walk.Yaw), 4.f); }
    const float Drives = (R.bIn ? PalmDriveRig::Smoother(R.InT / R.InFor) : 1.f) * (1.f - PalmDriveRig::Smoother(R.Out));
    S.FovNow = Now.Fov;

    if (bHeavy)
    {
        // Where a wall, a corner or a van stands in the way of the boom, now or in a moment, it goes round by the side on which there is room, before it gets any shorter.
        const float Hand = PalmDriveRig::Smooth(5.f, 30.f, FMath::Abs(S.FreeYaw));
        if (bNew || S.bCut || S.bLookingBack || R.bIn || R.Out > 0.f) { R.Dodge.Rest(Dt); }
        else
        {
            int32 Aside = 0;
            int32* const Past = Set->PassThin != 0 ? &Aside : nullptr;
            const float T = 0.4f, Turns = FMath::Clamp(C.YawRate * T * 0.6f, -30.f, 30.f);
            const FVector On = FRotator(0.f, C.YawRate * T * 0.5f, 0.f).RotateVector(FVector(Vel.X, Vel.Y, 0.0)) * static_cast<double>(T);
            R.Dodge.Move([&](float Degrees)
            {
                const FVector Back = -FRotator(-FMath::Clamp(Now.Rise, -12.f, 80.f), Now.Yaw + Degrees, 0.f).Vector();
                float Free = Room(F, Now.At, Back, Now.Len, Past);
                if (C.Speed > 0.7f) { Free = FMath::Min(Free, Room(F, Now.At + On, FRotator(0.f, Turns, 0.f).RotateVector(Back), Now.Len, Past)); }
                if (C.Speed < 5.f && Set->BodyGuard != 0) { Free = FMath::Min(Free, BodyFree(F, Now.At, Back, Now.Len, static_cast<float>(Now.At.Z + Back.Z * Now.Len), true)); }
                return FMath::Clamp(Free / FMath::Max(0.5f, Now.Len), 0.f, 1.f);
            }, Dt, PalmCity::Now(F.World).Late > 0.2f ? 1 : 2, 1.f + 0.8f * Hand);
        }
        Now.Yaw += R.Dodge.Slide.X;
        Now.Aside -= (0.25f + 0.25f * Hand) * R.Dodge.Slide.X;          // it goes aside more than it turns; where his hand holds the picture it stays with what he looks at
    }

    // Room for it. First over the car if there is none behind, as when it stands with its tail to a wall; driving on, the boom is only shorter.
    S.Wanted = Now.Len;
    int32 Posts = 0, Aside = 0;
    int32* const Past = Set->PassThin != 0 ? &Aside : nullptr;
    int32* const Count = Past ? &Posts : nullptr;
    const float Need = FMath::Min(Now.Len - 0.05f, FMath::Max(2.5f, F.Length * 0.5f + FMath::Clamp(Set->WallTailRoom - 0.4f, 0.f, 4.f)));
    const float Lowest = R.bIn || R.Out > 0.f ? -80.f : -12.f;           // on foot he may have looked up at the sky
    const auto Arm = [&Now, Lowest](float Lift) { return -FRotator(-FMath::Clamp(Now.Rise + Lift, Lowest, 80.f), Now.Yaw, 0.f).Vector(); };
    // Lifted, it is no longer than that the lens is a quarter of it over where it would be: the street, and not the roof from above.
    const auto Most = [&Now](float Lift)
    {
        const float Up = FMath::Sin(FMath::DegreesToRadians(Now.Rise + Lift)), Level = FMath::Max(0.f, FMath::Sin(FMath::DegreesToRadians(Now.Rise)));
        return Lift < 0.1f || Up < 0.05f ? Now.Len : Now.Len * FMath::Min(1.f, (Level + 0.25f) / Up);
    };
    // Beside the car there is a hedge or a garden wall under the boom often enough. There it may stay up however fast he drives, and the wheels are to be seen as well.
    const float Beside = CVarOverWall.GetValueOnGameThread() != 0 && !R.bIn && R.Out <= 0.f ? PalmDriveRig::Smooth(20.f, 45.f, FMath::Abs(FMath::FindDeltaAngleDegrees(R.Rig.Yaw, Now.Yaw - (bHeavy ? R.Dodge.Slide.X : 0.f)))) : 0.f;
    const float Part = FMath::Lerp(0.4f, 0.2f, Beside);
    if (Set->WallLift == 0 || S.bLookingBack || (bHeavy && R.Dodge.Leads()) || C.Speed > FMath::Lerp(11.f, 24.f, Beside) || (!R.bTight && S.WallLift < 0.5f)) { R.LiftGoal = 0.f; R.LiftIn = 0; }
    else if (--R.LiftIn <= 0)
    {
        R.LiftIn = 4;
        const float Open = Room(F, Now.At, Arm(0.f), Now.Len, Past), All = Now.Len - 0.05f;
        const bool bOver = Open > All;              // the lens is over the wall already, but there may be little of the car to be seen
        float Best = Seen(F, Now.At, Arm(0.f), Open, Part), Half = 0.f;
        const float Was = R.LiftGoal;
        R.LiftGoal = 0.f;
        if (Best < (bOver ? All : FMath::Min(All, Need + (S.WallLift > 1.f ? 0.6f : 0.f))))
        {
            for (float Lift = 7.f; Lift < (bOver ? 22.f : 36.f); Lift += 7.f)
            {
                const FVector Up = Arm(Lift);
                const float Full = Room(F, Now.At, Up, Most(Lift), Past), Got = Seen(F, Now.At, Up, Full, Part);
                if (bOver && Full < Most(Lift) - 0.05f) { break; }
                if (bOver || Got > Best + 0.05f) { Best = Got; R.LiftGoal = Lift; }
                if (Got >= (bOver ? Full - 0.05f : Need)) { Half = 0.f; break; }
                if (bOver && Half < 1.f && Seen(F, Now.At, Up, Full, 0.65f) > Full - 0.05f) { Half = Lift; }
            }
            if (Half > 0.f) { R.LiftGoal = Half; }
        }
        // What stands in a row, parked cars or the pieces of a hedge: up once, and not up and down again for each of them.
        if (Beside > 0.f && R.LiftGoal < Was && (R.Stays += 4.f * Dt) < 1.4f) { R.LiftGoal = Was; }
        else { R.Stays = 0.f; }
    }
    const float LiftTo = R.LiftGoal * Drives * (1.f - PalmDriveRig::Between(FMath::Lerp(4.f, 15.f, Beside), FMath::Lerp(11.f, 24.f, Beside), C.Speed));
    if (bNew) { S.WallLift = LiftTo; S.WallLiftVel = 0.f; }
    else { S.WallLift = SmoothDamp(S.WallLift, LiftTo, S.WallLiftVel, LiftTo > S.WallLift ? 0.24f : 0.7f, Dt); }

    if (Beside > 0.f && S.WallLift > 1.f) { ++S.Even.Raised; }

    // Then what will be in its way in a moment, as the car goes on and the boom swings: given way to now, little by little. The straight line has the last word.
    const float Swing = FMath::FindDeltaAngleDegrees(R.YawWas, Now.Yaw) / FMath::Max(Dt, 0.004f);
    R.YawRate = bNew || S.bCut ? 0.f : FMath::Lerp(R.YawRate, FMath::Clamp(Swing, -240.f, 240.f), Damp(14.f, Dt));
    R.YawWas = Now.Yaw;
    // Over the top of a wall or a crest that it would only brush it rides up a little, and down again when there is nothing just below.
    const float Lower = bNew || S.bCut ? 0.f : FMath::Max(0.f, R.Hop.X - 0.6f);
    const bool bEase = bHeavy && CVarEase.GetValueOnGameThread() != 0, bCorner = bEase && CVarCorner.GetValueOnGameThread() != 0;
    const bool bLinger = bCorner && !bNew && !S.bCut && !S.bLookingBack && CVarLinger.GetValueOnGameThread() != 0;
    // How fast his hand turns the view; a throw of it is known at once.
    const float Turn = FMath::FindDeltaAngleDegrees(R.HandWas, S.FreeYaw), Fastest = bLinger ? 360.f : 240.f, Thrown = FMath::Clamp(Turn / FMath::Max(Dt, 0.004f), -Fastest, Fastest);
    R.Hand = !bCorner || bNew || S.bCut ? 0.f : FMath::Lerp(R.Hand, Thrown, Damp(bLinger && FMath::Abs(Thrown) > FMath::Abs(R.Hand) ? 40.f : 14.f, Dt));
    R.HandWas = S.FreeYaw;
    if (!bLinger) { R.Linger.Forget(); }
    else
    {
        const FVector Asked = Arm(S.WallLift + Lower);
        float Comes[FRide::Looks];
        for (int32 I = 0; I < FRide::Looks; ++I) { Comes[I] = FMath::Min(R.Near[I], Now.Len - 1.f); }
        R.Linger.Move(Turn, R.Short.X, Dt, R.Corner, Comes, FRide::Soon, FRide::Looks, [&](float Off)
        {
            return Now.Len - FMath::Max(0.35f, Room(F, Now.At, FRotator(0.f, Off, 0.f).RotateVector(Asked), Now.Len, Past));
        });
        Now.Yaw += R.Linger.Behind;
    }
    float Over = 0.f, Straight = Room(F, Now.At, Arm(S.WallLift + Lower), Now.Len, Count, &Over);
    const float Hop = FMath::Min(5.f * Drives, Over > 0.f ? Lower + Over : Straight > Now.Len - 0.05f ? Lower : R.Hop.X);
    if (bNew || S.bCut) { R.Hop.Set(Hop); }
    else if (Hop > 0.f || R.Hop.X > 0.01f) { R.Hop.To(Hop, 11.f, Dt); }
    else { R.Hop.Set(0.f); }
    const FVector Back = Arm(S.WallLift + FMath::Max(0.f, R.Hop.X));
    if (R.Hop.X > 0.f) { Posts = 0; Straight = Room(F, Now.At, Back, Now.Len, Count); }
    Straight = FMath::Max(0.35f, Straight);
    R.By[FRide::Looks] = GStops;
    // The front wheels know of the bend before the car does, and the boom comes round after it.
    const float Turning = bEase && C.Forward > 2.5f ? 0.55f * C.YawRate + 0.45f * FMath::Clamp(C.SteerRate, C.YawRate - 40.f, C.YawRate + 40.f) : C.YawRate;
    // How much shorter it will have to be in T seconds.
    const auto Shorter = [&](float T)
    {
        FVector Way = FRotator(0.f, Turning * T * 0.5f, 0.f).RotateVector(FVector(Vel.X, Vel.Y, 0.0)) * static_cast<double>(T);
        if (const double Far = Way.Size(); Far > 0.5 && F.World)
        {
            FHitResult Hit;             // not through what it is about to hit
            FCollisionQueryParams Params(FName(TEXT("PalmDriveRideWay")), false, F.Actor);
            if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
            if (F.World->LineTraceSingleByChannel(Hit, Now.At * 100.0, (Now.At + Way) * 100.0, ECC_Camera, Params)) { Way *= FMath::Max(0.0, Hit.Distance * 0.01 - 0.5) / Far; }
        }
        const float Round = bEase ? FPalmBoomCorner::Round(T, Turning, R.YawRate, R.Hand) + R.Linger.Soon(T) : FMath::Clamp(R.YawRate * T, -45.f, 45.f);
        return Now.Len - Room(F, Now.At + Way, FRotator(0.f, Round, 0.f).RotateVector(Back), Now.Len, Past);
    };
    int32 Looks = C.Speed < 0.3f && FMath::Abs(R.YawRate) < 3.f ? 0 : PalmCity::Now(F.World).Late > 0.2f ? 1 : 2;
    if (R.Linger.bOn && Looks == 2) { Looks = 4; }       // for as long as he throws it
    const int32 Feels = Looks;
    if (Looks == 0) { for (float& Near : R.Near) { Near = 0.f; } }
    for (; Looks > 0; --Looks)
    {
        const int32 I = R.Next; R.Next = (R.Next + 1) % FRide::Looks;
        R.Near[I] = Shorter(FRide::Soon[I]);
        R.By[I] = GStops;
    }
    // Short of a wall it does not go out again over the top of it, only to look at a roof. Standing, that asks for a lift as well.
    const float Tall = Most(S.WallLift), Reach = FMath::Min(Straight, Tall);
    const float Shown = !S.bLookingBack && (R.Short.X > 0.3f || S.WallLift > 0.5f || C.Speed < 2.f || Beside > 0.f) ? Seen(F, Now.At, Back, Reach, Part) : Reach;
    R.bTight = Shown < Tall - 0.05f;
    float Give = FMath::Max(Now.Len - Reach, FMath::Min(Now.Len - Shown, R.Short.X));
    // A post that stays before the lens while the car stands: past it, without haste.
    R.Still = Posts > 0 && C.Speed < 0.5f ? R.Still + Dt : 0.f;
    if (R.Still > 0.8f) { Give = FMath::Max(Give, FMath::Min((R.Still - 0.8f) * 2.5f, Now.Len - FMath::Max(1.f, Room(F, Now.At, Back, Now.Len, nullptr)))); }
    if (Posts > 0) { ++S.Even.Passed; }
    const float ShortWas = R.Short.X, Sight = Give;
    for (int32 I = 0; I < FRide::Looks; ++I) { Give = FMath::Max(Give, FMath::Min(R.Near[I], Now.Len - 1.f) - 3.f * FMath::Max(0.f, FRide::Soon[I] - 0.15f)); }
    if (bNew || S.bCut) { R.Short.Set(FMath::Max(0.f, Now.Len - Reach)); R.Ease.Set(R.Short.X); R.Clear = 0.f; R.Corner.Forget(); }
    else if (bEase)
    {
        float Needs[FRide::Looks];
        for (int32 I = 0; I < FRide::Looks; ++I) { Needs[I] = FMath::Min(R.Near[I], Now.Len - 1.f); }
        if (!bCorner || Feels == 0) { R.Corner.Forget(); }
        else
        {
            R.Corner.Look(Needs, FRide::Soon, FRide::Looks, R.Short.X, Dt, Feels, [&](float T)
            {
                const float Is = FMath::Min(Shorter(T), Now.Len - 1.f);
                if (Is > R.Short.X + 0.15f) { R.CornerBy = GStops; }
                return Is;
            });
        }
        R.Ease.X = R.Short.X; R.Ease.V = R.Short.V;
        R.Ease.Move(Sight, Needs, FRide::Soon, FRide::Looks, FMath::Max(0.f, Now.Len - F.Length * 0.5f - 0.6f), Dt, bCorner ? &R.Corner : nullptr);
        R.Short.X = R.Ease.X; R.Short.V = R.Ease.V;
        if (const float Can = ShortWas + FPalmBoomLinger::Pace * Dt; R.Linger.bOn && R.Short.X > Can) { R.Short.X = Can; R.Short.V = FMath::Min(R.Short.V, FPalmBoomLinger::Pace); }
        // A blow draws the lens near by itself. What stands behind gets the rest of that frame, until it is in the way: the two of them together take no more than one may.
        if (const float Drawn = R.LenWas - Now.Len, Can = ShortWas + FMath::Max(0.f, FPalmBoomLinger::Pace * Dt - Drawn); R.Rig.Blow.bGraded && Drawn > .02f && R.Short.X > Can)
        {
            R.Short.X = Can; R.Short.V = FMath::Min(R.Short.V, FPalmBoomLinger::Pace);
        }
        R.Clear = R.Ease.Clear;
    }
    else if (Give > R.Short.X - 0.02f) { R.Clear = 0.f; R.Short.To(FMath::Max(0.f, Give), 18.f, Dt); }
    else
    {
        R.Clear += Dt;
        if (R.Clear > 0.25f) { R.Short.To(FMath::Max(0.f, Give), 2.8f, Dt); }
        else { R.Short.Coast(18.f, Dt); }
    }
    bool bPulled = false;
    if (Now.Len - R.Short.X > Straight)
    {
        bPulled = Now.Len - R.Short.X > Straight + 0.05f;
        if (Now.Len - R.Short.X > Straight + 0.2f) { ++S.Even.Draws; }
        R.Short.X = Now.Len - Straight; R.Short.V = FMath::Max(0.f, R.Short.V);
    }
    if (R.Short.X > 0.1f) { ++S.Even.Held; }
    S.Dist = Now.Len - R.Short.X;
    R.LenWas = Now.Len;
    if (bHeavy)
    {
        // One line for each time it is pressed up to the car: by what, how far ahead it was seen, the largest step of one frame, and how long it takes to go out again.
        FRide::FSqueeze& Q = R.Squeeze;
        if (!Q.bOn && R.Short.X > 0.3f && !S.bCut)
        {
            Q = FRide::FSqueeze(); Q.bOn = true; Q.Kmh = F.Kmh;
            float Asks = Sight; Q.By = R.By[FRide::Looks];
            for (int32 I = 0; I < FRide::Looks; ++I) { if (R.Near[I] > Asks + 0.05f) { Asks = R.Near[I]; Q.By = R.By[I]; Q.Soon = FRide::Soon[I]; } }
        }
        if (Q.bOn)
        {
            Q.For += Dt; Q.Snaps += bPulled ? 1 : 0; Q.Hung = FMath::Max(Q.Hung, FMath::Abs(R.Linger.Behind));
            if (R.Corner.Known())
            {
                if (Q.Seen < 0.f) { Q.Seen = R.Corner.Seen; Q.Corner = R.CornerBy; Q.Aside = S.FreeYaw; }
                Q.Needs = FMath::Max(Q.Needs, R.Corner.Needs());
            }
            if (!Q.bCame && Q.Seen >= 0.f && Now.Len - Straight > 0.3f) { Q.bCame = true; Q.Early = ShortWas; Q.Left = FMath::Max(0.f, Now.Len - Straight - ShortWas); }
            if (!S.bCut) { Q.Most = FMath::Max(Q.Most, FMath::Abs(R.Short.X - ShortWas)); }
            if (R.Short.X > Q.Deep) { Q.Deep = R.Short.X; Q.DeepAt = Q.For; }
            if (R.Short.X < 0.1f || S.bCut || Q.For > 20.f)
            {
                UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_BOOM id=%s kmh=%.0f by=%s ahead=%.2f deep_cm=%.0f step_cm=%.1f snaps=%d seconds=%.2f back_s=%.2f row=%.1f cut=%d ease=%d hung=%.0f"),
                    *F.Id, Q.Kmh, *Q.By.ToString(), Q.Soon, Q.Deep * 100.f, Q.Most * 100.f, Q.Snaps, Q.For, Q.For - Q.DeepAt, R.Ease.Row, S.bCut ? 1 : 0, bEase ? 1 : 0, Q.Hung);
                // Of a corner: how long before it was found, how much of the way had been given by the frame in which it was there, and how much was left for that one.
                if (Q.Seen >= 0.f)
                {
                    UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_CORNER id=%s kmh=%.0f by=%s ahead=%.2f needs_cm=%.0f early_cm=%.0f left_cm=%.1f step_cm=%.1f came=%d free=%.0f"),
                        *F.Id, Q.Kmh, *Q.Corner.ToString(), Q.Seen, Q.Needs * 100.f, Q.Early * 100.f, Q.Left * 100.f, Q.Most * 100.f, Q.bCame ? 1 : 0, Q.Aside);
                }
                Q.bOn = false;
            }
        }
    }

    // No place to look back from: from the tail itself.
    if (S.bLookingBack)
    {
        S.RearViewT += Dt;
        const float Tail = F.Length * 0.5f + Set->LookBackRoom;
        const float Free = Set->BodyGuard != 0 ? FMath::Min(Straight, BodyFree(F, Now.At, Back, Now.Len, static_cast<float>(Now.At.Z + Back.Z * Now.Len)) - 0.3f) : Straight;
        S.Dist = FMath::Min(S.Dist, FMath::Max(0.35f, Free));
        if (!S.bRearView && Free < Tail) { S.bRearView = true; S.RearViewT = 0.f; S.bCut = true; }
        else if (S.bRearView && S.RearViewT > 0.6f && Free >= FMath::Min(Now.Len - 0.05f, Tail + 1.5f)) { S.bRearView = false; S.RearViewT = 0.f; S.bCut = true; }
    }
    else { S.bRearView = false; }

    // A cruiser on the bumper used to take several metres off a five-metre
    // boom. Try an arc of the same radius over its roof before coming closer.
    // Probe an extra metre while braking so the camera can lead the contact.
    const bool bArch = CVarOverTraffic.GetValueOnGameThread() != 0 && Set->BodyGuard != 0
        && !R.bIn && R.Out <= 0.f && !S.bLookingBack && F.Kind <= EKind::Truck;
    if (!bArch || bNew || S.bCut)
    {
        R.TrafficRise = R.TrafficRate = R.RoofGoal = R.RoofHold = 0.f;
    }
    float Pull = 0.f, WantUp = 0.f;
    FVector LensArm = Back;
    if (Set->BodyGuard != 0 && !S.bLookingBack)
    {
        const float Slow = 1.f - PalmDriveRig::Between(10.f, 30.f, C.Speed * 3.6f), Nearest = FMath::Max(1.f, F.Length * 0.5f + 0.6f);
        if (Slow > 0.f && S.Dist > Nearest)
        {
            const float LensZ = float(Now.At.Z + Back.Z * S.Dist);
            float TrafficTop = -1.e6f;
            const float Probe = S.Dist + (bArch ? 1.15f : 0.f);
            const float Free = BodyFree(F, Now.At, Back, Probe, LensZ, false, bArch ? &TrafficTop : nullptr);
            const bool bVehicle = TrafficTop > -1.e5f;
            if (Free < S.Dist && (!bVehicle || LensZ < TrafficTop + .30f))
                Pull = (S.Dist - FMath::Max(Nearest, Free - .3f)) * Slow * Drives;
            if (bVehicle && Free > .5f && Free < Probe)
            {
                const float Angle = FMath::RadiansToDegrees(FMath::Atan2(TrafficTop + .38f - float(Now.At.Z), float(Free * Back.Size2D())));
                const float Extra = Angle - float(FMath::RadiansToDegrees(FMath::Asin(Back.Z)));
                const float Approach = 1.f - PalmDriveRig::Smooth(S.Dist, Probe, Free);
                WantUp = FMath::Clamp(Extra, 0.f, 19.f) * Slow * Drives * Approach;
            }
        }
    }
    if (bArch)
    {
        if (WantUp >= R.RoofGoal) { R.RoofGoal = WantUp; R.RoofHold = .21f; }
        else if ((R.RoofHold -= Dt) <= 0.f) { R.RoofGoal = WantUp; }
        R.TrafficRise = SmoothDamp(R.TrafficRise, R.RoofGoal, R.TrafficRate,
            R.RoofGoal > R.TrafficRise ? .115f : .43f, Dt);
        if (R.TrafficRise > .03f || WantUp > .03f)
        {
            const float UpBy = S.WallLift + FMath::Max(0.f, R.Hop.X);
            const auto Fits = [&](float Add)
            {
                const FVector Trial = Arm(UpBy + Add);
                return Room(F, Now.At, Trial, S.Dist, nullptr) >= S.Dist - .01f
                    && Seen(F, Now.At, Trial, S.Dist, .55f) >= S.Dist - .03f;
            };
            if (Fits(R.TrafficRise))
            {
                LensArm = Arm(UpBy + R.TrafficRise);
                const float OldPull = Pull;
                if (Pull > 0.f && (WantUp <= R.TrafficRise || Fits(WantUp)))
                {
                    // Guard the lens itself during a sudden cut-in. Once it
                    // clears the roof, let the remainder of the arc play out.
                    const float Free = BodyFree(F, Now.At, LensArm, S.Dist, float(Now.At.Z + LensArm.Z * S.Dist));
                    if (Free >= S.Dist - .02f) Pull = 0.f;
                }
                const double Clock = F.World ? F.World->GetTimeSeconds() : 0.;
                if (OldPull - Pull > .25f && Clock - R.LastRoofLog >= .35)
                {
                    R.LastRoofLog = Clock;
                    UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_OVERTRAFFIC id=%s kmh=%.1f lift_deg=%.2f saved_m=%.2f t=%.2f"),
                        *F.Id, F.Kmh, R.TrafficRise, OldPull - Pull, Clock);
                }
            }
            else R.TrafficRise = R.TrafficRate = 0.f;
        }
        else R.TrafficRise = 0.f;
    }
    S.GuardPull = SmoothDamp(S.GuardPull, FMath::Max(0.f, Pull), S.GuardVel, Pull > S.GuardPull ? 0.2f : 0.6f, Dt);

    S.FocusZ = static_cast<float>(Now.At.Z); S.ChaseYaw = R.Rig.Yaw;
    FVector CamPos = Now.At + LensArm * static_cast<double>(FMath::Max(0.35f, S.Dist - S.GuardPull));
    float Down = S.WallLift * 0.9f + R.TrafficRise * .85f;
    if (R.bIn || R.Out > 0.f)
    {
        const float Way = R.bIn ? 10.f * R.InT / R.InFor : 1.4f * (1.f - R.Out), Rise = OverRoof(F, CamPos) * PalmDriveRig::Smooth(0.f, 1.f, Way);     // up at once, down early
        CamPos.Z += Rise;
        Down += 0.8f * FMath::RadiansToDegrees(FMath::Atan2(Rise, FMath::Max(1.5f, S.Dist)));
        R.Tail.Set(0.f);
    }
    else if (bHeavy && !S.bLookingBack && CVarTail.GetValueOnGameThread() != 0)
    {
        const float Up = OverTail(F, CamPos);
        if (bNew || S.bCut) { R.Tail.Set(Up); }
        else if (Up > 0.f || R.Tail.X > 0.005f) { R.Tail.To(Up, Up > R.Tail.X ? 14.f : 5.f, Dt); }
        else { R.Tail.Set(0.f); }
        const float Rise = Headroom(F, CamPos, FMath::Clamp(R.Tail.X, 0.f, 0.9f));
        if (Rise < R.Tail.X) { R.Tail.X = Rise; R.Tail.V = FMath::Min(R.Tail.V, 0.f); }          // that is as high as the awning lets it
        CamPos.Z += Rise;
        Down += 0.7f * FMath::RadiansToDegrees(FMath::Atan2(Rise, FMath::Max(1.5f, S.Dist)));
    }
    if (bHeavy && Now.Aside != 0.f && !S.bLookingBack)
    {
        // However far it looks into the bend, the whole of his car stays in the picture: no corner of it nearer to the edge than a seventh of the width, even when a blow draws the lens near.
        const float Hand = FMath::Sign(Now.Aside);
        const FVector Along = Fwd.GetSafeNormal2D(), Across(-Along.Y, Along.X, 0.0);
        float Off = 0.f;
        for (const double End : { -0.5, 0.5 })
        {
            for (const double Side : { -0.5, 0.5 })
            {
                const FVector To = Centre + Along * (End * F.Length) + Across * (Side * F.Width) - CamPos;
                Off = FMath::Max(Off, -Hand * FMath::FindDeltaAngleDegrees(Now.Yaw, YawOf(To)));
            }
        }
        const float Edge = FMath::RadiansToDegrees(FMath::Atan(0.7f * FMath::Tan(FMath::DegreesToRadians(Now.Fov) * 0.5f) * ViewAspect()));
        Now.Aside = PalmDriveRig::Soft(Now.Aside, FMath::Max(1.f, Edge - Off));
    }
    FQuat Rot = FRotator(FMath::Clamp(Now.Pitch - Down, -85.f, 40.f), Now.Yaw + Now.Aside, 0.f).Quaternion();
    if (S.bRearView)
    {
        CamPos = FVector(Centre.X, Centre.Y, GroundZ + F.Height + 0.28f) - Fwd * static_cast<double>(FMath::Max(0.f, F.Length * 0.5f - 1.f));
        Rot = FRotator(-FMath::Clamp(7.f + 0.6f * S.FreePitch, -20.f, 40.f), Now.Yaw, 0.f).Quaternion();
    }
    // The top of a wall under the lens is there in one frame and gone in the next: up to 20 cm of that it may take its time.
    const double Level = CamPos.Z;
    KeepOverGround(F, S.FocusZ, S.P.MinOverSea, CamPos);
    const float Rise = static_cast<float>(CamPos.Z - Level);
    if (bNew || S.bCut) { R.Rise.Set(Rise); }
    else { R.Rise.To(Rise, 12.f, Dt); }
    CamPos.Z = Level + static_cast<double>(FMath::Max3(0.f, R.Rise.X, Rise - 0.2f));

    const float Tilt = S.bRearView ? 0.f : EdgeTilt(F, S, CamPos, Centre, Fwd, GroundZ, Rot) * Drives;
    S.FrameTilt = S.bCut || !S.bInitTilt ? Tilt : FMath::Lerp(S.FrameTilt, Tilt, Damp(6.f, Dt));
    S.bInitTilt = true;
    if (S.FrameTilt > 0.01f) { Rot = Rot * FRotator(-S.FrameTilt, 0.f, 0.f).Quaternion(); }

    // Fast, the wind shakes it: a seventh of a degree, no more.
    S.ShakeClock += Dt;
    const float Wind = FMath::Square(FMath::Clamp(C.Speed / FMath::Max(8.f, C.Top), 0.f, 1.1f)) * Feel * FMath::Clamp(Set->ShakeScale, 0.f, 4.f) * (bHeavy ? 0.6f : 1.f);
    const FRotator Shake(Noise(S.ShakeClock * 13.0, 1.3f) * 0.3f * Wind, Noise(S.ShakeClock * 11.0, 5.9f) * 0.24f * Wind, Noise(S.ShakeClock * 9.0, 9.4f) * 0.2f * Wind);
    const FVector ShakePos = FVector(0.0, Noise(S.ShakeClock * 12.0, 2.2f), Noise(S.ShakeClock * 14.0, 4.4f)) * static_cast<double>(0.022f * Wind);

    S.LensHeight = static_cast<float>(CamPos.Z) - GroundZ;
    OutLocation = (CamPos + Rot.RotateVector(ShakePos)) * 100.0;
    OutRotation = (Rot * Shake.Quaternion() * FRotator(0.f, 0.f, Now.Roll).Quaternion()).Rotator();
    OutVerticalFovDeg = Now.Fov;
    S.ChaseLoc = OutLocation; S.ChaseRot = OutRotation;

    if (bHeavy && F.World)
    {
        FTell& T = S.Tell;
        const double Clock = F.World->GetTimeSeconds();
        const float Far = static_cast<float>(FVector::Dist(CamPos, Now.At)) * 100.f;
        if (T.Since < 0.0 || Clock < T.Since) { T = FTell(); T.Since = Clock; }
        if (T.Was >= 0.f && !S.bCut) { T.Most = FMath::Max(T.Most, FMath::Abs(Far - T.Was)); }
        T.Was = Far; ++T.Frames;
        T.Held += R.Short.X > 0.1f ? 1 : 0; T.Pulls += bPulled ? 1 : 0; T.Posts += Posts > 0 ? 1 : 0;
        T.Nearest = FMath::Min(T.Nearest, Far); T.Farthest = FMath::Max(T.Farthest, Far);
        T.Slide = FMath::Abs(R.Dodge.Slide.X) > FMath::Abs(T.Slide) ? R.Dodge.Slide.X : T.Slide;
        if (Clock - T.Since >= 1.0)
        {
            UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_CHASECAM id=%s kmh=%.0f frames=%d held=%d step_cm=%.1f pulls=%d posts=%d round=%.0f far_cm=%.0f..%.0f along_cm=%.0f late=%.0f lead=%.0f lean=%.1f blow=%.2f fov=%.0f"),
                *F.Id, F.Kmh, T.Frames, T.Held, T.Most, T.Pulls, T.Posts, T.Slide, T.Nearest, T.Farthest, R.Rig.Along.X * 100.f, FMath::FindDeltaAngleDegrees(R.Rig.Yaw, C.Heading), R.Rig.Look.X, Now.Roll, R.Rig.Blow.Near(), Now.Fov);
            const float Was = T.Was;
            T = FTell(); T.Since = Clock; T.Was = Was;
        }
    }
}

// Counts how evenly the lens goes along beside the car, the old boom's too when palm.DriveCam.Trace asks for it: the change of its step from frame to frame.
void Measure(const FFacts& F, FPalmDriveCamState& S, bool bRide, const FVector& LocCm, const FQuat& Rot, float Dt, double Cost)
{
    FEven& E = S.Even;
    const double Now = F.World ? F.World->GetTimeSeconds() : 0.0;
    const bool bTrace = CVarTrace.GetValueOnGameThread() != 0;
    if (Dt <= 1.e-5f || (!bRide && !bTrace)) { return; }
    if (E.Since < 0.0 || E.bRide != bRide) { E = FEven(); E.Since = Now; E.bRide = bRide; }
    const FTransform Car(FRotator(0.f, YawOf(F.Frame.GetRotation().GetForwardVector()), 0.f), F.Frame.GetLocation());
    const FVector Here = Car.InverseTransformPosition(LocCm);
    const FRotator Look = Rot.Rotator();
    const float Yaw = static_cast<float>(Look.Yaw), Pitch = static_cast<float>(Look.Pitch);
    if (S.bCut) { E.Known = 0; }
    const FVector Step = Here - E.Was;
    const float YawStep = FMath::FindDeltaAngleDegrees(E.Yaw, Yaw), PitchStep = Pitch - E.Pitch;
    if (E.Known >= 2)
    {
        const float Jump = static_cast<float>((Step - E.Moved).Size()) * 10.f, Turn = FMath::Max(FMath::Abs(FMath::FindDeltaAngleDegrees(E.YawMoved, YawStep)), FMath::Abs(PitchStep - E.PitchMoved));
        ++E.Frames; E.Jump += Jump; E.Turn += Turn; E.JumpMost = FMath::Max(E.JumpMost, Jump); E.TurnMost = FMath::Max(E.TurnMost, Turn);
        if (Jump > 60.f || Turn > 1.f) { ++E.Jumps; }
    }
    E.Was = Here; E.Moved = Step; E.Yaw = Yaw; E.Pitch = Pitch; E.YawMoved = YawStep; E.PitchMoved = PitchStep; ++E.Known;
    E.Cost += Cost; E.CostMost = FMath::Max(E.CostMost, static_cast<float>(Cost)); E.Closest = FMath::Min(E.Closest, S.Dist - S.GuardPull);
    if (bTrace && F.World)
    {
        FCollisionQueryParams Params(FName(TEXT("PalmDriveMeasure")), false);
        Params.AddIgnoredActor(F.Actor);
        if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
        if (F.World->OverlapAnyTestByChannel(LocCm, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(8.f), Params)) { ++E.Inside; }
        FHitResult Hit;
        if (F.World->LineTraceSingleByChannel(Hit, LocCm, F.Origin + FVector(0.0, 0.0, F.Height * 95.0), ECC_Camera, Params)) { ++E.Hidden; }
    }
    if (Now - E.Since < 5.0 || E.Frames < 1) { return; }
    UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVERIDE even ride=%d id=%s frames=%d jump_mm=%.2f most=%.0f turn_deg=%.4f most=%.2f jumps=%d draws=%d held=%d raised=%d passed=%d inside=%d hidden=%d closest_m=%.2f ms=%.3f most=%.3f"),
        bRide ? 1 : 0, *F.Id, E.Frames, E.Jump / E.Frames, E.JumpMost, E.Turn / E.Frames, E.TurnMost, E.Jumps, E.Draws, E.Held, E.Raised, E.Passed, bTrace ? E.Inside : -1, bTrace ? E.Hidden : -1,
        E.Closest, E.Cost / E.Frames, E.CostMost);
    const FEven Was = E;
    E = FEven(); E.bRide = bRide; E.Since = Now;
    E.Was = Was.Was; E.Moved = Was.Moved; E.Yaw = Was.Yaw; E.Pitch = Was.Pitch; E.YawMoved = Was.YawMoved; E.PitchMoved = Was.PitchMoved; E.Known = Was.Known;
}

FVector HoodFree(const FFacts& F, const FVector& InsideCm, const FVector& LensCm, float& OutHeldCm)
{
    OutHeldCm = 0.f;
    const FVector Way = LensCm - InsideCm;
    const double Length = Way.Size();
    if (!F.World || Length < 1.0) { return LensCm; }
    FCollisionQueryParams Params(FName(TEXT("PalmDriveCamHood")), false);
    Params.AddIgnoredActor(F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    const FCollisionShape Sphere = FCollisionShape::MakeSphere(8.f);
    double Free = Length;
    FHitResult Hit;
    if (F.World->SweepSingleByChannel(Hit, InsideCm, LensCm, FQuat::Identity, ECC_Camera, Sphere, Params))
    {
        Free = Hit.bStartPenetrating ? 0.0 : FMath::Min(Free, static_cast<double>(Hit.Distance) - 12.0);
    }

    const FVector Dir = Way / Length;
    if (F.World->SweepSingleByObjectType(Hit, InsideCm, LensCm + Dir * 90.0, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), Sphere, Params) && !Hit.bStartPenetrating)
    {
        double Beyond = 0.0;
        if (Cast<APalmVehicle>(Hit.GetActor()) && Hit.GetComponent())
        {
            const FVector Half = Hit.GetComponent()->Bounds.BoxExtent;
            Beyond = Cast<APalmVehicle>(Hit.GetActor())->IsHullFitted() ? 10.0 : FMath::Min(90.0, 0.163 * FMath::Max(Half.X, Half.Y) + 10.0);
        }
        if (static_cast<double>(Hit.Distance) - Beyond < Length) { Free = FMath::Min(Free, static_cast<double>(Hit.Distance) - Beyond - 12.0); }
    }
    Free = FMath::Clamp(Free, 0.0, Length);
    OutHeldCm = static_cast<float>(Length - Free);
    return InsideCm + Way * (Free / Length);
}

float CabinHeld(const FFacts& F, const FVector& InsideCm, const FVector& LensCm)
{
    const FVector Way = LensCm - InsideCm;
    const double Length = Way.Size();
    if (!F.World || Length < 1.0) { return 0.f; }
    FCollisionQueryParams Params(FName(TEXT("PalmDriveCamCabin")), false);
    Params.AddIgnoredActor(F.Actor);
    if (F.Driver) { Params.AddIgnoredActor(F.Driver); }
    const FCollisionShape Sphere = FCollisionShape::MakeSphere(8.f);
    const FVector Dir = Way / Length;
    double Free = Length;
    FHitResult Hit;
    if (F.World->SweepSingleByChannel(Hit, InsideCm, LensCm + Dir * 12.0, FQuat::Identity, ECC_Camera, Sphere, Params))
    {
        Free = Hit.bStartPenetrating ? 0.0 : FMath::Min(Free, static_cast<double>(Hit.Distance) - 12.0);
    }
    if (F.World->SweepSingleByObjectType(Hit, InsideCm, LensCm + Dir * 102.0, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), Sphere, Params) && !Hit.bStartPenetrating)
    {
        double Beyond = 0.0;
        if (Cast<APalmVehicle>(Hit.GetActor()) && Hit.GetComponent())
        {
            const UBoxComponent* Box = Cast<UBoxComponent>(Hit.GetComponent());
            const FVector Half = Box ? Box->GetScaledBoxExtent() : Hit.GetComponent()->Bounds.BoxExtent;
            const FQuat Turn = Box ? Box->GetComponentQuat() : FQuat::Identity;
            const double Along = FMath::Abs(FVector::DotProduct(Dir, Turn.GetForwardVector())) * Half.X + FMath::Abs(FVector::DotProduct(Dir, Turn.GetRightVector())) * Half.Y;
            Beyond = FMath::Min(90.0, 0.163 * Along + 10.0);
        }
        if (static_cast<double>(Hit.Distance) - Beyond < Length + 12.0) { Free = FMath::Min(Free, static_cast<double>(Hit.Distance) - Beyond - 12.0); }
    }
    return static_cast<float>(Length - FMath::Clamp(Free, 0.0, Length));
}

void Hood(const FFacts& F, FPalmDriveCamState& S, float FrameDt, FVector& OutLocation, FRotator& OutRotation, float& OutVerticalFovDeg)
{
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    if (FrameDt <= 1.e-5f && S.bHoodInit)
    {
        OutLocation = S.HoodLoc; OutRotation = S.HoodRot; OutVerticalFovDeg = S.HoodFovNow;
        return;
    }
    const float Dt = FMath::Clamp(FrameDt, 0.f, FMath::Clamp(Set->FrameClamp, 0.05f, 0.5f));
    const bool bSteady = CVarSteady.GetValueOnGameThread() != 0;
    const bool bAir = F.Kind == EKind::Helicopter, bTwoWheels = F.Kind == EKind::Motorcycle || F.Kind == EKind::JetSki;
    const bool bInside = F.bCabin && !S.bLookingBack;

    const float Fast = bAir ? 230.f : FMath::Max(20.f, Set->HoodFastKmh);
    const float SpeedTarget = FMath::Clamp(S.SpeedNow * 3.6f / Fast, 0.f, 1.f);
    S.HoodSpeed01 = S.bHoodInit ? FMath::Lerp(S.HoodSpeed01, SpeedTarget, Damp(4.f, Dt)) : SpeedTarget;
    const float Down = bInside && Rides(F) ? S.CabinNod : 0.f;
    const float FovNow = bInside ? FMath::Clamp(FMath::Lerp(Set->CabinFov, Set->CabinFovFast, EaseOut(S.HoodSpeed01)) + Set->FovAdd + CVarCabinFov.GetValueOnGameThread() + 0.5f * Down, 20.f, 120.f)
        : FMath::Clamp(FMath::Lerp(Set->HoodFov, Set->HoodFovFast, EaseOut(S.HoodSpeed01)) + Set->FovAdd, 20.f, 120.f);

    const float HalfH = FMath::RadiansToDegrees(FMath::Atan(FMath::Tan(FMath::DegreesToRadians(FovNow) * 0.5f) * ViewAspect()));
    const float YawLimit = bInside ? FMath::Clamp(Set->CabinYaw, 15.f, 175.f) : FMath::Clamp(92.f - HalfH, 15.f, 80.f);
    const FVector2D Look = S.HoodLook;
    S.HoodLook = FVector2D::ZeroVector;
    const float SinceLook = F.World ? static_cast<float>(F.World->GetTimeSeconds() - S.LastLookTime) : 10.f;
    if (Look.SizeSquared() > 1.e-6)
    {
        S.HoodYaw += static_cast<float>(Look.X);
        S.HoodPitch = FMath::Clamp(S.HoodPitch + static_cast<float>(Look.Y), bInside ? -FMath::Clamp(Set->CabinDown, 0.f, 80.f) : -30.f, bInside ? FMath::Clamp(Set->CabinUp, 0.f, 80.f) : 35.f);
        S.HoodYawVel = S.HoodPitchVel = 0.f;
    }
    else if (SinceLook > Set->HoodRecenterDelay)
    {
        S.HoodYaw = SmoothDampAngle(S.HoodYaw, 0.f, S.HoodYawVel, Set->HoodRecenterTime, Dt);
        S.HoodPitch = SmoothDamp(S.HoodPitch, 0.f, S.HoodPitchVel, Set->HoodRecenterTime, Dt);
    }
    S.HoodYaw = FMath::Clamp(S.HoodYaw, -YawLimit, YawLimit);

    FQuat Body = F.Model.GetRotation();
    if (bTwoWheels)
    {
        const FQuat Level = FRotationMatrix::MakeFromXZ(F.Fwd, FVector::UpVector).ToQuat();
        Body = FQuat::Slerp(Body, Level, FMath::Clamp(Set->HoodTwoWheelHorizon, 0.f, 1.f));
    }
    if (!S.bHoodInit) { S.HoodSmoothed = Body; }
    S.HoodSmoothed = FQuat::Slerp(S.HoodSmoothed, Body, Damp(FMath::Clamp(Set->HoodFollow, 2.f, 200.f), Dt)).GetNormalized();

    const float LateralAccel = static_cast<float>(FVector::DotProduct(S.Accel, F.Right)), LongAccel = static_cast<float>(FVector::DotProduct(S.Accel, F.Fwd));
    const float Lean = bSteady || bTwoWheels ? 0.f : FMath::Clamp(LateralAccel * 0.22f, -3.f, 3.f) * FMath::Clamp(Set->LeanScale, 0.f, 4.f);
    const float Nod = bSteady ? 0.f : FMath::Clamp(LongAccel * 0.12f, -1.6f, 1.6f);
    S.HoodClock += Dt;
    const float Sh = bSteady ? 0.f : (0.16f * S.HoodSpeed01 * S.HoodSpeed01 + (bAir ? 0.05f : 0.f)) * FMath::Clamp(Set->ShakeScale, 0.f, 4.f);
    const bool bBack = S.bLookingBack;
    const FRotator Head(S.HoodPitch - Down + Nod + Noise(S.HoodClock * 14.0, 3.3f) * Sh, S.HoodYaw + (bBack ? 180.f : 0.f) + Noise(S.HoodClock * 12.0, 8.1f) * Sh, Lean);

    const FVector Local = bBack ? F.HoodTail : F.HoodNose;
    FVector Pos = F.Model.TransformPosition(Local);
    if (!bSteady) { Pos += F.Right * static_cast<double>(FMath::Clamp(-LateralAccel * 0.4f, -5.f, 5.f)); }
    S.HoodHeld = 0.f;
    if (bInside) { S.HoodHeld = CabinHeld(F, F.Model.TransformPosition(F.HoodNoseIn), Pos); }
    else if (Set->HoodGuard != 0) { Pos = HoodFree(F, F.Model.TransformPosition(bBack ? F.HoodTailIn : F.HoodNoseIn), Pos, S.HoodHeld); }
    Pos.Z = FMath::Max(Pos.Z, static_cast<double>((SeaLevel + 0.4f) * 100.f));

    S.HoodLens = Local; S.HoodFovNow = FovNow; S.bHoodInit = true;
    OutLocation = Pos;
    OutRotation = (S.HoodSmoothed * Head.Quaternion()).Rotator();
    OutVerticalFovDeg = FovNow;
    S.HoodLoc = OutLocation; S.HoodRot = OutRotation;
}

void CrashSwing(const FFacts& F, FPalmDriveCamState& S, float FrameDt, FVector& Loc, FRotator& Rot)
{
    if (!F.World || !F.Actor) return;
    const FPalmBeachCrash::FCam Cam = FPalmBeachCrash::Cam(F.World);
    if (!S.bCrInit) { S.bCrInit = true; S.CrSerial = F.CrSerial; }
    const FVector Pivot = F.Origin + FVector(0., 0., F.Height * 50.);
    FCollisionQueryParams Params(FName(TEXT("PalmCrashCam")), false, F.Actor);
    if (F.Driver) Params.AddIgnoredActor(F.Driver);
    const auto Swung = [&](float Side, float W, FVector& OutArm, float& OutYaw)
    {
        const FVector Arm = Loc - Pivot;
        const FVector Flat(Arm.X, Arm.Y, 0.);
        const double FlatLen = Flat.Size(), Len = Arm.Size();
        if (FlatLen < 50.) return 0.f;
        OutYaw = -Side * S.CrAngle * W;
        const double Elev = FMath::Atan2(Arm.Z, FlatLen) + FMath::DegreesToRadians(Cam.Rise * W);
        const double NewLen = Len * FMath::Lerp(1., double(Cam.Pull), double(W));
        const FVector Dir = FRotator(0., OutYaw, 0.).RotateVector(Flat / FlatLen);
        OutArm = Dir * (FMath::Cos(Elev) * NewLen) + FVector(0., 0., FMath::Sin(Elev) * NewLen);
        FHitResult Hit;
        float Free = 1.f;
        if (F.World->SweepSingleByChannel(Hit, Pivot, Pivot + OutArm, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14.f), Params))
            Free = FMath::Max(.25f, Hit.Time - .03f);
        OutArm *= Free;
        return Free;
    };
    if (F.CrSerial != S.CrSerial)
    {
        S.CrSerial = F.CrSerial;
        const bool bNose = F.CrAxis == 0 && F.CrSign > 0.f, bFlank = F.CrAxis == 1;
        if (Cam.bOn && F.CrKmh >= Cam.Kmh && (bNose || bFlank) && !S.bLookingBack && !S.bRearView)
        {
            S.bCrSwing = true; S.CrT = 0.f;
            S.CrAngle = bNose ? Cam.Swing : .55f * Cam.Swing;

            S.CrSide = bFlank ? F.CrSign : (F.CrLever < -15.f ? -1.f : 1.f);
            if (bNose)
            {
                FVector Arm; float Yaw = 0.f;
                const float Mine = Swung(S.CrSide, 1.f, Arm, Yaw), Other = Swung(-S.CrSide, 1.f, Arm, Yaw);
                if (Other > Mine + .2f) S.CrSide = -S.CrSide;
            }
            UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_CR cam swing id=%s blow=%d into_kmh=%.1f face=%s side=%s degrees=%.0f rise=%.0f pull=%.2f in=%.2f hold=%.2f out=%.2f"),
                *F.Id, F.CrSerial, F.CrKmh, bNose ? TEXT("nose") : TEXT("flank"), S.CrSide > 0.f ? TEXT("right") : TEXT("left"), S.CrAngle, Cam.Rise, Cam.Pull, Cam.In, Cam.Hold, Cam.Out);
        }
    }
    if (!S.bCrSwing) return;
    S.CrT += FrameDt;

    if (S.CrW <= 0.f && F.Kmh > Cam.StillKmh)
    {
        if (S.CrT > Cam.StillWait)
        {
            S.bCrSwing = false;
            UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_CR cam none id=%s still_kmh=%.1f after_s=%.2f"), *F.Id, F.Kmh, S.CrT);
        }
        return;
    }
    const float SinceLook = static_cast<float>(F.World->GetTimeSeconds() - S.LastLookTime);
    const bool bBack = !Cam.bOn || S.bLookingBack || SinceLook < .25f || (S.CrT > Cam.In && F.Kmh > Cam.StillKmh) || S.CrT > Cam.In + Cam.Hold;
    S.CrW = bBack ? FMath::Max(0.f, S.CrW - FrameDt / Cam.Out) : FMath::Min(1.f, S.CrW + FrameDt / Cam.In);
    if (bBack && S.CrW <= 0.f)
    {
        S.bCrSwing = false;
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_CR cam back id=%s after_s=%.2f"), *F.Id, S.CrT);
        return;
    }
    const float W = S.CrW * S.CrW * (3.f - 2.f * S.CrW);
    FVector Arm; float Yaw = 0.f;
    if (Swung(S.CrSide, W, Arm, Yaw) <= 0.f) return;
    const FVector NewLoc = Pivot + Arm;

    const FQuat Turned = FRotator(0., Yaw, 0.).Quaternion() * Rot.Quaternion();
    const FVector End = S.CrAngle < Cam.Swing - .01f ? Pivot : F.Origin + F.Fwd * (F.Length * 38.) + FVector(0., 0., F.Height * 42.);
    const FQuat AtEnd = (End - NewLoc).GetSafeNormal(1.e-6, Turned.GetForwardVector()).Rotation().Quaternion();
    Rot = FQuat::Slerp(Turned, AtEnd, W).Rotator();
    Loc = NewLoc;
}

/** The longest smear is 5 % of the picture, as the engine has it, but only 1 % while the lens turns fast: a street that sweeps past stays a street. */
void Unsmear(const FPalmDriveCamState& S, FMinimalViewInfo& Out)
{
    if (S.Calm < 0.01f) { return; }
    Out.PostProcessSettings.bOverride_MotionBlurMax = true;
    Out.PostProcessSettings.MotionBlurMax = FMath::Lerp(5.f, 1.f, S.Calm);
    Out.PostProcessBlendWeight = 1.f;
}

void View(const FFacts& F, FPalmDriveCamState& S, float Dt, FMinimalViewInfo& Out)
{
    const uint64 Frame = GFrameCounter;
    if (S.bHasLast && S.LastFrame == Frame)
    {
        Out.Location = S.LastLoc; Out.Rotation = S.LastRot.Rotator(); Out.FOV = S.LastFov;
        if (S.LastNear > 0.f) { Out.PerspectiveNearClipPlane = S.LastNear; }
        Unsmear(S, Out);
        return;
    }

    const double WorldNow = F.World ? F.World->GetTimeSeconds() : 0.0;
    if (S.bHasLast && WorldNow - S.LastTime > static_cast<double>(Dt) * 1.5 + 0.002)
    {
        S.bHasLast = false; S.bDriven = false; S.BlendT = S.BlendDur = 0.f;
    }
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    const bool bRide = On() && Rides(F);
    // He is out: his own lens takes over from where this one stopped.
    if (bRide && S.bHasLast && !F.bDriven && S.bRode && WorldNow - S.Ride.OutAt < 0.6)
    {
        Out.Location = S.LastLoc; Out.Rotation = S.LastRot.Rotator(); Out.FOV = S.LastFov;
        S.LastFrame = Frame; S.LastTime = WorldNow; S.LastNear = -1.f;
        return;
    }
    const bool bWant = On() && F.bDriven && (!F.bBoarding || bRide);

    const int32 ViewNow = bWant && F.bHood ? (F.bCabin ? 2 : 1) : 0;
    if (ViewNow != S.ViewShown)
    {
        S.bCut = true;
        S.bHoodYield = false; S.HoodRoomFor = 0.f;
        if (ViewNow >= 1) { S.bHoodInit = false; S.HoodYaw = S.HoodPitch = S.HoodYawVel = S.HoodPitchVel = 0.f; S.HoodLook = FVector2D::ZeroVector; S.PendingLook = FVector2D::ZeroVector; }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM view=%s id=%s"), ViewNow == 2 ? TEXT("cabin") : ViewNow == 1 ? TEXT("hood") : bWant ? TEXT("chase") : TEXT("old"), *F.Id);
    }
    FVector Loc = Out.Location;
    FQuat Rot = Out.Rotation.Quaternion();
    float Fov = Out.FOV, VFov = 0.f;
    double Spent = 0.0;
    if (bWant)
    {
        const bool bOther = S.bDriven && S.bRode != bRide;
        if (!S.bDriven || bOther) { Begin(F, S); S.Even = FEven(); }
        const bool bClean = ViewNow == 2 || (ViewNow == 1 && CVarHoodClean.GetValueOnGameThread() != 0);
        if (!bClean && S.bHoodYield) { S.bHoodYield = false; S.HoodRoomFor = 0.f; S.bCut = true; }
        if (ViewNow >= 1 && !S.bHoodYield) { S.HoodLook += S.PendingLook; S.PendingLook = FVector2D::ZeroVector; }
        FRotator R;
        const double Began = FPlatformTime::Seconds();
        if (bRide) { Ride(F, S, Dt, Loc, R, VFov); }
        else { Chase(F, S, Dt, Loc, R, VFov); }
        Spent = (FPlatformTime::Seconds() - Began) * 1000.0;
        if (bOther) { S.bDriven = false; }          // eases over, as from the arm
        S.bRode = bRide;

        CrashSwing(F, S, Dt, Loc, R);

        if (ViewNow >= 1)
        {
            FVector HoodLoc = Loc; FRotator HoodR = R; float HoodVFov = VFov;
            Hood(F, S, Dt, HoodLoc, HoodR, HoodVFov);
            if (bClean)
            {

                const float Allow = S.bLookingBack ? F.HoodTailAllow : F.HoodNoseAllow;
                const bool bNoRoom = S.HoodHeld > Allow + 0.01f;
                if (S.bHoodYield && S.bHoodYieldBack != S.bLookingBack) { S.bHoodYield = false; S.HoodRoomFor = 0.f; S.bCut = true; }
                if (!S.bHoodYield && bNoRoom)
                {
                    S.bHoodYield = true; S.bHoodYieldBack = S.bLookingBack; S.HoodRoomFor = 0.f; S.bCut = true;
                    S.PendingLook = FVector2D::ZeroVector;
                    UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM noroom=1 id=%s back=%d held=%.0f allow=%.0f kmh=%.1f"), *F.Id, S.bLookingBack ? 1 : 0, S.HoodHeld, Allow, F.Kmh);
                    Notice(*F.Actor, FString(TEXT("No room  ·  view from behind")), 2.5f);
                }
                else if (S.bHoodYield)
                {
                    S.HoodRoomFor = S.HoodHeld <= Allow * 0.5f ? S.HoodRoomFor + Dt : 0.f;
                    if (S.HoodRoomFor >= FMath::Clamp(Set->HoodCleanBack, 0.f, 5.f))
                    {
                        S.bHoodYield = false; S.HoodRoomFor = 0.f; S.bCut = true;
                        S.HoodYaw = S.HoodPitch = S.HoodYawVel = S.HoodPitchVel = 0.f; S.HoodLook = FVector2D::ZeroVector; S.PendingLook = FVector2D::ZeroVector;
                        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM noroom=0 id=%s back=%d held=%.0f allow=%.0f kmh=%.1f"), *F.Id, S.bLookingBack ? 1 : 0, S.HoodHeld, Allow, F.Kmh);

                        Notice(*F.Actor, FString(F.bCabin ? TEXT("V  ·  View: cabin") : F.Kind == EKind::Motorcycle || F.Kind == EKind::JetSki ? TEXT("V  ·  View: handlebars") : F.Kind == EKind::Boat || F.Kind == EKind::Helicopter ? TEXT("V  ·  View: nose") :
                            F.bPack ? TEXT("V  ·  View: hood") : TEXT("V  ·  View: front")), 1.5f);
                    }
                }
            }
            if (!S.bHoodYield) { Loc = HoodLoc; R = HoodR; VFov = HoodVFov; }
        }
        Rot = R.Quaternion();
        Fov = VFovToHFov(VFov, ViewAspect());
    }
    else { S.PendingLook = FVector2D::ZeroVector; S.HoodLook = FVector2D::ZeroVector; S.bLookingBack = false; S.bRearView = false; S.bHoodYield = false; S.HoodRoomFor = 0.f; }
    S.ViewShown = ViewNow;

    const bool bEyes = ViewNow == 2 && !S.bHoodYield;
    if (bEyes != S.bCabinHead && F.Actor) { FPalmDriveCamState::CabinHead(*F.Actor, S, bEyes); }

    if (bWant != S.bDriven)
    {
        S.bDriven = bWant;
        if (S.bHasLast && !S.bCut)
        {
            S.FromLoc = S.LastLoc; S.FromRot = S.LastRot; S.FromFov = S.LastFov; S.BlendT = 0.f;

            S.FromRelLoc = S.LastCarFrame.InverseTransformPosition(S.LastLoc);
            S.FromRelRot = S.LastCarFrame.GetRotation().Inverse() * S.LastRot;
            S.BlendDur = FMath::Max(0.f, bWant ? Set->BlendIn : Set->BlendBack);

            const float Turn = FMath::RadiansToDegrees(static_cast<float>(S.FromRot.AngularDistance(Rot)));
            S.BlendDur = FMath::Max(S.BlendDur, Turn / FMath::Max(10.f, Set->BlendDegPerSecond));
        }
        else { S.BlendT = S.BlendDur = 0.f; }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM source=%s id=%s variable=%d driven=%d boarding=%d ease=%.2f"), bWant ? TEXT("new") : TEXT("old"), *F.Id,
            CVarOn.GetValueOnGameThread(), F.bDriven ? 1 : 0, F.bBoarding ? 1 : 0, S.BlendDur);
    }
    if (bWant && !F.bBoarding && !GHintShown)
    {
        GHintShown = true;

        const FString Hint = FString(CVarViews.GetValueOnGameThread() > 0 ? TEXT("V  ·  View") : TEXT("")) + (F.bHeliFlight ? TEXT("") : CVarViews.GetValueOnGameThread() > 0 ? TEXT("     C  ·  Look back") : TEXT("C  ·  Look back"));
        if (!Hint.IsEmpty()) Notice(*F.Actor, Hint, 5.f);
    }
    const bool bCutNow = S.bCut;
    if (S.bCut)
    {
        S.BlendT = S.BlendDur; S.bCut = false;

        if (CVarHoodClean.GetValueOnGameThread() != 0)
        {
            const APlayerController* CutPC = F.Actor ? Cast<APlayerController>(F.Actor->GetController()) : nullptr;
            // While he gets in the car has none yet, he has it still. While he gets out the car keeps it to the end.
            if (const APawn* const Holder = !CutPC && bRide && F.bBoarding ? Cast<APawn>(F.Driver) : nullptr) CutPC = Cast<APlayerController>(Holder->GetController());
            if (CutPC && CutPC->PlayerCameraManager) { CutPC->PlayerCameraManager->SetGameCameraCutThisFrame(); }
        }
    }
    float A = 1.f;
    if (S.BlendT < S.BlendDur)
    {
        S.BlendT += Dt;
        A = FMath::Clamp(S.BlendT / FMath::Max(0.01f, S.BlendDur), 0.f, 1.f);
        A = A * A * (3.f - 2.f * A);
        Loc = FMath::Lerp(F.Frame.TransformPosition(S.FromRelLoc), Loc, static_cast<double>(A));
        Rot = FQuat::Slerp((F.Frame.GetRotation() * S.FromRelRot).GetNormalized(), Rot, A);
        Fov = FMath::Lerp(S.FromFov, Fov, A);
    }
    if (bWant && ViewNow == 0) { S.bCut = bCutNow; Measure(F, S, bRide, Loc, Rot, Dt, Spent); S.bCut = false; }
    if (bRide && Dt > 1.e-4f)
    {
        const float Turn = S.bHasLast && !bCutNow ? FMath::RadiansToDegrees(static_cast<float>(S.LastRot.AngularDistance(Rot))) / Dt : 0.f, Calm = PalmDriveRig::Between(25.f, 60.f, Turn);
        S.Calm = FMath::Lerp(S.Calm, Calm, Damp(Calm > S.Calm ? 25.f : 6.f, Dt));
    }
    else if (!bRide) { S.Calm = 0.f; }
    Unsmear(S, Out);
    S.LastLoc = Loc; S.LastRot = Rot; S.LastFov = Fov; S.bHasLast = true; S.LastFrame = Frame; S.LastTime = WorldNow; S.LastCarFrame = F.Frame;
    Out.Location = Loc; Out.Rotation = Rot.Rotator(); Out.FOV = Fov;
    S.LastNear = bEyes && !S.bLookingBack && A >= 1.f ? FMath::Clamp(Set->CabinNear, 1.f, 20.f) : -1.f;
    if (S.LastNear > 0.f) { Out.PerspectiveNearClipPlane = S.LastNear; }

    {
        GLast.Frame = Frame;
        const bool bHoodNow = ViewNow >= 1 && !S.bHoodYield;

        GLast.Mode = !bWant ? TEXT("old") : bHoodNow ? (ViewNow == 2 ? (S.bLookingBack ? TEXT("cabinback") : TEXT("cabin")) : S.bLookingBack ? TEXT("hoodback") : TEXT("hood")) :
            ViewNow >= 1 ? (S.bLookingBack ? TEXT("noroomback") : TEXT("noroom")) :
            S.bRearView ? TEXT("rear") : S.bLookingBack ? TEXT("back") : TEXT("chase");
        GLast.Id = F.Id; GLast.Kmh = F.Kmh; GLast.Boom = !bWant || bHoodNow ? 0.f : S.bRearView ? FMath::Max(0.f, F.Length * 0.5f - 1.f) : S.Dist; GLast.Wanted = bWant && !bHoodNow ? S.Wanted : 0.f;
        GLast.Height = !bWant ? 0.f : bHoodNow ? static_cast<float>(S.HoodLens.Z) * 0.01f : S.LensHeight;
        GLast.VFov = bWant ? VFov : 0.f; GLast.HFov = Fov;
        GLast.OffTail = FMath::FindDeltaAngleDegrees(YawOf(F.Fwd), static_cast<float>(Out.Rotation.Yaw));
        GLast.FreeYaw = bHoodNow ? S.HoodYaw : S.FreeYaw; GLast.FreePitch = bHoodNow ? S.HoodPitch : S.FreePitch; GLast.Roll = bWant && !bHoodNow ? S.Roll : 0.f; GLast.Blend = A; GLast.Dt = Dt;
        GLast.Lift = bWant && !bHoodNow ? S.WallLift + (bRide ? S.Ride.TrafficRise : 0.f) : 0.f; GLast.Pull = bWant && !bHoodNow ? S.GuardPull : 0.f; GLast.Tilt = bWant && !bHoodNow ? S.FrameTilt : 0.f;
        GLast.Lens = ViewNow >= 1 ? S.HoodLens : FVector::ZeroVector; GLast.Held = ViewNow >= 1 ? S.HoodHeld : 0.f;
    }
    if (bWant && (CVarTrace.GetValueOnGameThread() != 0 || WorldNow - S.LastLog >= 1.0 || WorldNow < S.LastLog))
    {
        S.LastLog = WorldNow;
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM %s"), *GLast.Line());
    }
}
}
}

void FPalmDriveCamState::HoodBounds(const APalmVehicle& V, FPalmDriveCamState& S)
{
    S.bHoodBounds = true;
    const FTransform Root = V.ModelRoot ? V.ModelRoot->GetComponentTransform() : V.GetActorTransform();
    FBox Box(ForceInit);
    const auto Add = [&Box, &Root](const UStaticMeshComponent* Piece)
    {
        if (!Piece || !Piece->GetStaticMesh() || !Piece->IsRegistered()) { return; }
        Box += Piece->GetStaticMesh()->GetBoundingBox().TransformBy(Piece->GetComponentTransform().GetRelativeTransform(Root));
    };
    Add(V.Body.Get()); Add(V.LeftDoor.Get()); Add(V.RightDoor.Get());
    for (int32 I = 0; I < V.Parts.Num(); ++I)
    {
        const UStaticMeshComponent* Part = V.Parts[I].Get();
        if (!Part || !Part->GetStaticMesh() || !Part->IsRegistered()) { continue; }
        const FString Name = V.PartNames.IsValidIndex(I) ? V.PartNames[I].ToString() : FString();
        if (Name.Contains(TEXT("Rotor"))) { continue; }
        if (Name.StartsWith(TEXT("Wheel")))
        {
            const FVector Hub = Root.InverseTransformPosition(Part->GetComponentLocation());
            const double Radius = FMath::Clamp(Part->GetStaticMesh()->GetBoundingBox().GetExtent().GetMax(), 10.0, 90.0);
            Box += FBox(Hub - FVector(Radius, 0.0, Radius), Hub + FVector(Radius, 0.0, Radius));
            continue;
        }
        Add(Part);
    }
    const float Half = static_cast<float>(V.Dimensions.X) * 0.5f;
    S.HoodMinX = Box.IsValid ? static_cast<float>(Box.Min.X) : -Half;
    S.HoodMaxX = Box.IsValid ? static_cast<float>(Box.Max.X) : Half;
    UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM body id=%s key=%s drawn_x=%.0f..%.0f drawn_z=%.0f..%.0f table_length=%.0f glass_x=%.1f"), *V.ModelId, *V.GetBodyKey(),
        S.HoodMinX, S.HoodMaxX, Box.IsValid ? Box.Min.Z : 0.0, Box.IsValid ? Box.Max.Z : 0.0, V.Dimensions.X, V.PackRow ? V.PackRow->FrontGlassX : 0.f);
}

void FPalmDriveCamState::RideFacts(const APalmVehicle& V, PalmDriveCam::FFacts& F)
{
    const FPalmRoadDynamics& Road = V.Road;
    F.GearTop = FMath::Clamp(Road.TopSpeed * .01f, 8.f, 90.f);
    F.Top = FMath::Clamp(PalmDriveRig::TopOf(Road.TopSpeed, Road.MotorAcceleration), 14.f, 48.f);
    F.Power = Road.Power; F.Under = V.GroundOffset * .01f;
    F.YawRate = FMath::RadiansToDegrees(Road.YawRate);
    // What the front wheels ask for, as far as the tyres can give it.
    const float Ahead = float(FVector::DotProduct(Road.Velocity, V.GetActorForwardVector())), Pace = FMath::Max(100.f, FMath::Abs(Ahead));
    const float Asked = Ahead * FMath::Tan(FMath::Clamp(Road.SteerAngle, -.8f, .8f)) / FMath::Max(80.f, Road.FrontAxle + Road.RearAxle), Most = .85f * Road.TyreGrip / Pace;
    F.SteerRate = FMath::RadiansToDegrees(FMath::Clamp(Asked, -Most, Most));

    float Front = 0.f, Rear = 0.f;
    int32 Fronts = 0, Rears = 0;
    for (const APalmVehicle::FRoadWheel& Wheel : V.RoadWheels)
    {
        if (Wheel.Rest.X > 0.) { Front += Wheel.SuspensionOffset; ++Fronts; }
        else { Rear += Wheel.SuspensionOffset; ++Rears; }
    }
    F.bWheels = Fronts > 0 && Rears > 0;
    if (F.bWheels) { Front /= Fronts; Rear /= Rears; F.Wheels = .5f * (Front + Rear); F.WheelsTip = Front - Rear; }
    const UPalmCarWreck* Wreck = UPalmCarWreck::In(&V);
    F.bWrecks = Wreck && Wreck->Is(V);

    F.bEntering = V.BoardingPhase == APalmVehicle::EBoardingPhase::Enter;
    F.bLeaving = V.BoardingPhase == APalmVehicle::EBoardingPhase::Exit;
    F.BoardFor = FMath::Max(.1f, V.BoardingDuration); F.DoorSide = V.DoorSide;
    if (!F.bLeaving || !V.Driver) return;
    F.WalkYaw = float(V.GetActorRotation().Yaw);        // as BeginCarExit's end turns him
    const FRotator Look(F.WalkPitch, F.WalkYaw, 0.);
    FVector Side = FVector::ZeroVector;
    if (const USpringArmComponent* Arm = V.Driver->FindComponentByClass<USpringArmComponent>())
    {
        F.WalkLen = FMath::Clamp(Arm->TargetArmLength * .01f, .05f, 8.f); Side = Arm->SocketOffset;
        Side.X = 0.;
    }
    if (const UCameraComponent* Own = V.Driver->FindComponentByClass<UCameraComponent>()) F.WalkFov = Own->FieldOfView;
    F.WalkAt = (V.ExitCapsule + Look.RotateVector(Side)) * .01;
}

void FPalmDriveCamState::Stance(const APalmVehicle& V, FPalmCarStance& Out)
{
    double Front = 0., Rear = 0., Radius = 0.;
    float Bounce = 0.f;
    int32 Fronts = 0, Rears = 0;
    for (const APalmVehicle::FRoadWheel& Wheel : V.RoadWheels)
    {
        Radius += Wheel.Rest.Z;
        if (Wheel.Rest.X > 0.) { Front += Wheel.Rest.X; Bounce += Wheel.SuspensionOffset; ++Fronts; }
        else { Rear += Wheel.Rest.X; ++Rears; }
    }
    if (Fronts > 0 && Rears > 0)
    {
        Out.Front = Front / Fronts; Out.Rear = Rear / Rears; Out.Bounce = Bounce / Fronts;
        Out.Radius = FMath::Clamp(Radius / (Fronts + Rears), 24., 60.);
    }
    const FPalmRoadDynamics& Road = V.Road;
    const float Ahead = float(FVector::DotProduct(Road.Velocity, V.GetActorForwardVector())), Pace = FMath::Max(100.f, FMath::Abs(Ahead));
    const float Asked = Ahead * FMath::Tan(FMath::Clamp(Road.SteerAngle, -.8f, .8f)) / FMath::Max(80.f, Road.FrontAxle + Road.RearAxle), Most = .85f * Road.TyreGrip / Pace;
    Out.SteerRate = FMath::RadiansToDegrees(FMath::Clamp(Asked, -Most, Most));
    const FPalmRoadDynamics::FCrash& Blow = Road.Crash;
    Out.Blows = Blow.Serial; Out.BlowAt = Blow.Time; Out.BlowKmh = Blow.Kmh; Out.bBlowNose = Blow.Axis == 0 && Blow.Sign > 0.f;
    Out.BlowSide = Blow.Axis == 1 ? Blow.Sign : .6f * FMath::Sign(Blow.Lever);
    Out.Door = V.IsBoarding() ? V.DoorSide : 0.f;
    Out.Figure = V.Rider;
}

FPalmCarStance FPalmCarStance::Of(const APalmVehicle& Car)
{
    FPalmCarStance Out;
    FPalmDriveCamState::Stance(Car, Out);
    return Out;
}

void FPalmDriveCamState::HoodPlaces(const APalmVehicle& V, FPalmDriveCamState& S, PalmDriveCam::FFacts& F)
{
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    if (!S.bHoodBounds) { HoodBounds(V, S); }
    const FPalmSeatRow* Seat = PalmVehicleCabin::FindPackSeat(V.ModelId);
    if (!Seat) { Seat = PalmDriveCam::OldSeat(V.ModelId); }
    const float Height = F.Height * 100.f;
    const float Pelvis = Seat ? static_cast<float>(Seat->Pelvis.Z) + 9.f : Height * 0.35f;
    float Z = FMath::Clamp(Pelvis + Set->HoodEyeOverPelvis, Height * 0.5f, Height * 0.92f);
    if (F.Kind == PalmDriveCam::EKind::Motorcycle || F.Kind == PalmDriveCam::EKind::JetSki) { Z = FMath::Min(Height * 0.8f, Pelvis + 45.f); }
    else if (F.Kind == PalmDriveCam::EKind::Boat) { Z = Pelvis + 75.f; }
    else if (F.Kind == PalmDriveCam::EKind::Helicopter) { Z = Pelvis; }
    const float Clear = FMath::Clamp(Set->HoodNoseClear, 5.f, 200.f);

    const float HullX = static_cast<float>(V.Dimensions.X) * 0.43f - 25.f;
    float X = S.HoodMaxX + Clear, InX = FMath::Min(S.HoodMaxX - 60.f, HullX);
    if (V.PackRow)
    {
        const TCHAR* Key = V.PackRow->Body;
        const bool bSedan = FCString::Strcmp(Key, TEXT("pack:Sedan")) == 0, bHatch = FCString::Strcmp(Key, TEXT("pack:Hatchback")) == 0,
            bMuscle = FCString::Strcmp(Key, TEXT("pack:Muscle")) == 0, bPickup = FCString::Strcmp(Key, TEXT("pack:Pickup")) == 0;
        const float Ahead = bSedan ? Set->HoodAheadSedan : bHatch ? Set->HoodAheadHatchback : bMuscle ? Set->HoodAheadMuscle : bPickup ? Set->HoodAheadPickup : Set->HoodAheadSUV;
        const float Up = bSedan ? Set->HoodUpSedan : bHatch ? Set->HoodUpHatchback : bMuscle ? Set->HoodUpMuscle : bPickup ? Set->HoodUpPickup : Set->HoodUpSUV;

        X = FMath::Clamp(V.PackRow->FrontGlassX + Ahead + PalmDriveCam::CVarHoodAhead.GetValueOnGameThread(), V.PackRow->FrontGlassX + 10.f, FMath::Max(V.PackRow->FrontGlassX + 10.f, S.HoodMaxX - 15.f));
        Z = FMath::Clamp(Z + Up + PalmDriveCam::CVarHoodUp.GetValueOnGameThread(), Height * 0.4f, Height * 1.2f);
        Z = static_cast<float>(UPalmCarWreck::OverBonnet(V, Z));
        InX = V.PackRow->FrontGlassX + 5.f;
    }
    F.Model = V.ModelRoot ? V.ModelRoot->GetComponentTransform() : V.GetActorTransform();
    F.HoodNose = FVector(X, 0.0, Z); F.HoodNoseIn = FVector(FMath::Min(InX, X), 0.0, Z);
    F.HoodTail = FVector(S.HoodMinX - Clear, 0.0, Z); F.HoodTailIn = FVector(FMath::Max(S.HoodMinX + 60.f, -HullX), 0.0, Z);

    const float Keep = FMath::Clamp(Set->HoodCleanKeep, 2.f, 100.f);
    F.HoodTailAllow = FMath::Max(0.f, Clear - Keep);
    F.HoodNoseAllow = V.PackRow ? FMath::Max(0.f, X - (V.PackRow->FrontGlassX + Keep)) : FMath::Max(0.f, Clear - Keep);
    F.bPack = V.PackRow != nullptr;
    F.bHood = true;
}

void FPalmDriveCamState::CabinPlaces(const APalmVehicle& V, FPalmDriveCamState& S, PalmDriveCam::FFacts& F)
{
    HoodPlaces(V, S, F);
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    UPoseableMeshComponent* Figure = V.Rider.Get();
    if (!S.bCabinEye || S.CabinEyeFigure.Get() != Figure)
    {
        const FPalmSeatRow* Seat = PalmVehicleCabin::FindPackSeat(V.ModelId);
        if (!Seat) { Seat = PalmDriveCam::OldSeat(V.ModelId); }
        FVector Head = Seat ? FVector(Seat->Pelvis.X, Seat->Pelvis.Y, Seat->Pelvis.Z + 9.0 + 56.0) : FVector(0.0, -35.0, static_cast<double>(F.Height) * 80.0);
        const TCHAR* From = Seat ? TEXT("seat") : TEXT("none");
        if (Figure && Figure->GetBoneIndex(TEXT("head")) != INDEX_NONE)
        {
            Head = Figure->GetRelativeTransform().TransformPosition(Figure->GetBoneTransformByName(TEXT("head"), EBoneSpaces::ComponentSpace).GetLocation());
            From = TEXT("head");
        }
        if (UPalmCarGrenade::SeatedHead(V, Head)) From = TEXT("seated head");
        S.CabinEye = Head + FVector(static_cast<double>(Set->CabinEyeAhead), 0.0, static_cast<double>(Set->CabinEyeUp));
        S.bCabinEye = true; S.CabinEyeFigure = Figure;
        S.CabinBack = S.CabinNod = 0.f;
        if (Seat)
        {
            const FVector Wheel = (Seat->LeftHand + Seat->RightHand) * 0.5;
            const float Off = static_cast<float>(Wheel.X - S.CabinEye.X), Under = static_cast<float>(S.CabinEye.Z - Wheel.Z);
            S.CabinBack = FMath::Clamp(45.f - Off, 0.f, 10.f);
            S.CabinNod = FMath::Clamp(0.6f * (FMath::RadiansToDegrees(FMath::Atan2(Under, FMath::Max(10.f, Off + S.CabinBack))) - 25.5f), 0.f, 6.5f);
        }
        if (PalmCalima::Electric(V.ModelId))
        {
            // Position the lens at eye level, allowing for the pickup's taller
            // scuttle. The speed and assistance readouts sit below the rim.
            const bool bPickup = V.ModelId == TEXT("Cybertruck");
            S.CabinEye.Z -= bPickup ? 5.0 : 3.7;
            S.CabinNod = bPickup ? 8.4f : 5.3f;
        }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM cabin id=%s key=%s eye=%.0f,%.0f,%.0f from=%s pelvis=%.0f,%.0f,%.0f height=%.0f back=%.0f down=%.1f"), *V.ModelId, *V.GetBodyKey(),
            S.CabinEye.X, S.CabinEye.Y, S.CabinEye.Z, From, Seat ? Seat->Pelvis.X : 0.0, Seat ? Seat->Pelvis.Y : 0.0, Seat ? Seat->Pelvis.Z : 0.0, V.Dimensions.Z, S.CabinBack, S.CabinNod);
    }
    const FVector Eye = S.CabinEye + FVector(static_cast<double>(PalmDriveCam::CVarCabinAhead.GetValueOnGameThread() - (PalmDriveCam::Rides(F) ? S.CabinBack : 0.f)), 0.0, static_cast<double>(PalmDriveCam::CVarCabinUp.GetValueOnGameThread()));
    F.HoodNose = Eye; F.HoodNoseIn = FVector(Eye.X, 0.0, Eye.Z); F.HoodNoseAllow = 0.f;
    F.bCabin = true;
}

void FPalmDriveCamState::CabinHead(APalmVehicle& V, FPalmDriveCamState& S, bool bHide)
{
    if (bHide)
    {
        UPoseableMeshComponent* Figure = V.Rider.Get();
        const int32 Bone = Figure ? Figure->GetBoneIndex(TEXT("head")) : INDEX_NONE;
        if (Bone == INDEX_NONE || !Figure->BoneSpaceTransforms.IsValidIndex(Bone)) { return; }
        S.CabinHeadScale = Figure->BoneSpaceTransforms[Bone].GetScale3D();
        Figure->BoneSpaceTransforms[Bone].SetScale3D(FVector::ZeroVector);
        Figure->MarkRefreshTransformDirty();
        Figure->RefreshBoneTransforms();
        S.bCabinHead = true; S.CabinHeadFigure = Figure;
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM head=hidden id=%s"), *V.ModelId);
    }
    else if (S.bCabinHead)
    {
        S.bCabinHead = false;
        UPoseableMeshComponent* Figure = S.CabinHeadFigure.Get();
        S.CabinHeadFigure.Reset();
        const int32 Bone = Figure ? Figure->GetBoneIndex(TEXT("head")) : INDEX_NONE;
        if (Bone != INDEX_NONE && Figure->BoneSpaceTransforms.IsValidIndex(Bone))
        {
            Figure->BoneSpaceTransforms[Bone].SetScale3D(S.CabinHeadScale);
            Figure->MarkRefreshTransformDirty();
            Figure->RefreshBoneTransforms();
        }
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM head=back id=%s figure=%d"), *V.ModelId, Figure ? 1 : 0);
    }
}

// Without this the chase arm of every car in the city would feel for walls behind it each frame.
void APalmVehicle::BecomeViewTarget(APlayerController* PC)
{
    Super::BecomeViewTarget(PC);
    Boom->SetComponentTickEnabled(true);
    Boom->bEnableCameraLag = false;             // at once to its place, not flying there from where it was last used
    Boom->TickComponent(0.f, LEVELTICK_All, nullptr);
    Boom->bEnableCameraLag = true;
}

void APalmVehicle::EndViewTarget(APlayerController* PC)
{
    Super::EndViewTarget(PC);
    Boom->SetComponentTickEnabled(false);
}

void APalmVehicle::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    if (!PalmDriveCam::On() && !DriveCamPort.IsValid()) return;
    if (!DriveCamPort.IsValid()) DriveCamPort = MakeShared<FPalmDriveCamState>();
    PalmDriveCam::FFacts F;
    F.Actor = this; F.World = GetWorld(); F.Driver = Driver; F.Id = ModelId;
    F.bDriven = Driver != nullptr; F.bBoarding = IsBoarding(); F.bRoad = IsRoadVehicle();
    const bool bHeavy = ModelId == TEXT("Ambulance") || ModelId == TEXT("BoxTruck") || ModelId == TEXT("FireEngine") || ModelId == TEXT("GarbageTruck") || ModelId == TEXT("SwatTruck");
    F.Kind = Kind == EPalmVehicleKind::Helicopter ? PalmDriveCam::EKind::Helicopter :
        Kind == EPalmVehicleKind::Boat ? (ModelId == TEXT("JetSki") ? PalmDriveCam::EKind::JetSki : PalmDriveCam::EKind::Boat) :
        Kind == EPalmVehicleKind::Bike ? PalmDriveCam::EKind::Motorcycle :
        ModelId == TEXT("IslandBus") ? PalmDriveCam::EKind::Bus : bHeavy ? PalmDriveCam::EKind::Truck : PalmDriveCam::EKind::Car;

    const FQuat Q = ModelRoot ? ModelRoot->GetComponentQuat() : GetActorQuat();
    F.Fwd = Q.GetForwardVector(); F.Right = Q.GetRightVector(); F.Up = Q.GetUpVector();
    F.Origin = ModelRoot ? ModelRoot->GetComponentLocation() : GetActorLocation() - GetActorUpVector() * static_cast<double>(GroundOffset);
    F.RoadVelocity = FVector(Road.Velocity.X, Road.Velocity.Y, VerticalSpeed) * 0.01;
    F.Length = FMath::Max(0.5f, static_cast<float>(Dimensions.X) * 0.01f);
    F.Width = FMath::Max(0.3f, static_cast<float>(Dimensions.Y) * 0.01f);
    F.Height = FMath::Max(0.5f, static_cast<float>(Dimensions.Z) * 0.01f);

    if (F.Kind == PalmDriveCam::EKind::Motorcycle) F.Height = 1.42f;
    if (F.Kind == PalmDriveCam::EKind::JetSki && F.Height < 1.35f) F.Height = 1.4f;
    F.BankDeg = -FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(static_cast<float>(F.Right.Z), -1.f, 1.f)));

    F.TodayLensHeight = (GroundOffset + Boom->TargetArmLength * 0.190809f + static_cast<float>(Boom->SocketOffset.Z) * 0.981627f) * 0.01f;
    F.Kmh = GetSpeedKmh();
    F.Frame = FTransform(GetActorQuat(), GetActorLocation());

    F.CrSerial = Road.Crash.Serial; F.CrAxis = Road.Crash.Axis; F.CrKmh = Road.Crash.Kmh; F.CrSign = Road.Crash.Sign; F.CrLever = Road.Crash.Lever;

    if (!Driver) DriveCamPort->SeatedAt = -1.;
    else if (DriveCamPort->SeatedAt < 0.) DriveCamPort->SeatedAt = F.World->GetTimeSeconds();
    F.bJustIn = Driver && !F.bBoarding && F.World->GetTimeSeconds() - DriveCamPort->SeatedAt < .1;
    if (PalmDriveCam::Rides(F)) FPalmDriveCamState::RideFacts(*this, F);
    F.bLets = PalmDriveCam::Heavy() && F.Kmh > 9.f;

    F.bHeliFlight = Kind == EPalmVehicleKind::Helicopter && PalmDriveCam::CVarHoodClean.GetValueOnGameThread() != 0 && PalmDriveCam::HeliFlightOn();

    if (PalmDriveCam::GView >= 1 && F.bDriven && !F.bBoarding && PalmDriveCam::On() && PalmDriveCam::CVarViews.GetValueOnGameThread() >= 1)
    {
        if (PalmDriveCam::GView == 2 && PalmDriveCam::CabinBody(GetBodyKey(), ModelId)) FPalmDriveCamState::CabinPlaces(*this, *DriveCamPort, F);
        else FPalmDriveCamState::HoodPlaces(*this, *DriveCamPort, F);
    }
    if (F.bCabin && UsingConsole())
    {
        auto& Cockpit = *DriveCamPort;
        // Keep the lens on a selected key. Looking with the stick or mouse
        // immediately releases the detent for free inspection.
        Cockpit.LastLookTime = F.World->GetTimeSeconds();
        AimConsole(F.HoodNose, Cockpit.PendingLook, DeltaTime,
                   PalmDriveCam::Rides(F) ? Cockpit.CabinNod : 0.f, Cockpit.HoodYaw, Cockpit.HoodPitch);
        Cockpit.HoodYawVel = Cockpit.HoodPitchVel = 0.f;
    }
    PalmDriveCam::View(F, *DriveCamPort, DeltaTime, OutResult);
    if (CabinPanel || (F.bCabin && ModelId == TEXT("SU7")))
        ReadConsoleView(F.bCabin && DriveCamPort->ViewShown == 2 && !DriveCamPort->bLookingBack &&
                        !DriveCamPort->bHoodYield && !IsBoarding(), DeltaTime, OutResult);

    UPalmCarGrenade::Lens(*this, OutResult, DriveCamPort->ViewShown >= 1 || DriveCamPort->bLookBackHeld || F.World->GetTimeSeconds() - DriveCamPort->LastLookTime < .25);
    UPalmCarWreck::Lens(*this, DeltaTime, OutResult);
}

bool APalmVehicle::HasEVCabinView() const
{
    // Read the view actually chosen after the camera's boarding, look-back
    // and obstruction tests, not the last camera button the player pressed.
    return DriveCamPort && DriveCamPort->ViewShown == 2 && Driver && !IsBoarding()
        && !DriveCamPort->bLookingBack && !DriveCamPort->bHoodYield && ActorHasTag(TEXT("PalmEV"))
        && (ModelId == TEXT("SU7") || ModelId == TEXT("Cybertruck") || ModelId == TEXT("ModelS"));
}

bool FPalmDriveCamPort::Look(APalmVehicle& V, float YawInput, float PitchInput)
{
    if (!PalmDriveCam::On()) return false;
    if (!V.DriveCamPort.IsValid()) V.DriveCamPort = MakeShared<FPalmDriveCamState>();
    FPalmDriveCamState& S = *V.DriveCamPort;
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    const double Now = V.GetWorld() ? V.GetWorld()->GetTimeSeconds() : 0.0;

    const APlayerController* PC = Cast<APlayerController>(V.GetController());
    const float Lens = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetFOVAngle() : 76.f;
    const float Hand = 76.f / FMath::Clamp(Lens, 30.f, 170.f);

    if (YawInput != 0.f && FMath::IsFinite(YawInput) && FMath::Abs(YawInput) <= 75.f) { S.PendingLook.X += YawInput * Hand * Set->LookYawScale; S.LastLookTime = Now; }
    if (PitchInput != 0.f && FMath::IsFinite(PitchInput) && FMath::Abs(PitchInput) <= 75.f) { S.PendingLook.Y += PitchInput * Hand * Set->LookPitchScale; S.LastLookTime = Now; }
    return true;
}

void FPalmDriveCamState::Stick(APalmVehicle& V, float Yaw, float Pitch)
{
    if (!V.DriveCamPort.IsValid()) V.DriveCamPort = MakeShared<FPalmDriveCamState>();
    V.DriveCamPort->PendingLook += FVector2D(Yaw, Pitch);
    V.DriveCamPort->LastLookTime = V.GetWorld() ? V.GetWorld()->GetTimeSeconds() : 0.;
}

bool FPalmDriveCamPort::Center(APalmVehicle& V)
{
    if (!PalmDriveCam::On()) return false;
    if (V.DriveCamPort.IsValid()) { V.DriveCamPort->LastLookTime = -1000.0; V.DriveCamPort->PendingLook = FVector2D::ZeroVector; V.DriveCamPort->HoodLook = FVector2D::ZeroVector; }
    return true;
}

void FPalmDriveCamPort::Tick(APalmVehicle& V, float Dt)
{
    const bool bOn = PalmDriveCam::On();
    if (!bOn && PalmDriveCam::GStartValue == 0 && !V.DriveCamPort.IsValid()) return;
    const bool bSeated = V.Driver != nullptr && !V.IsBoarding();
    const APlayerController* PC = Cast<APlayerController>(V.GetController());

    PalmDriveCam::Row(V, bSeated && PC && (bOn ? 1 : 0) != PalmDriveCam::GStartValue, bOn);
    if (!V.DriveCamPort.IsValid()) return;
    FPalmDriveCamState& S = *V.DriveCamPort;

    if (S.bLookBackHeld && (!bOn || !bSeated || !PC || !PC->IsInputKeyDown(EKeys::C))) S.bLookBackHeld = false;

    if (S.bLookBackHeld && V.Kind == EPalmVehicleKind::Helicopter && PalmDriveCam::CVarHoodClean.GetValueOnGameThread() != 0 && PalmDriveCam::HeliFlightOn()) S.bLookBackHeld = false;

    if (S.bCabinHead && (!bOn || !bSeated || S.LastFrame + 2 < GFrameCounter)) FPalmDriveCamState::CabinHead(V, S, false);
    if (S.bCabinEye && !bSeated) S.bCabinEye = false;
}

void FPalmDriveCamPort::OnExit(APalmVehicle& V)
{
    V.ResetConsole();
    PalmDriveCam::Row(V, false, false);
    if (!V.DriveCamPort.IsValid()) return;
    V.DriveCamPort->bLookBackHeld = false;
    V.DriveCamPort->PendingLook = FVector2D::ZeroVector;
    V.DriveCamPort->HoodLook = FVector2D::ZeroVector;
    FPalmDriveCamState::CabinHead(V, *V.DriveCamPort, false);
    V.DriveCamPort->bCabinEye = false;
    V.DriveCamPort->SeatedAt = -1.;

    // Off a motorbike he is in one frame: the last picture from it goes over into his own, instead of a cut.
    FPalmDriveCamState& S = *V.DriveCamPort;
    const double Now = V.GetWorld() ? V.GetWorld()->GetTimeSeconds() : 0.;
    APlayerController* PC = V.GetWorld() ? V.GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->GetPawn() || PC->GetViewTarget() != PC->GetPawn() || !PalmDriveCam::On() || PalmDriveCam::CVarRide.GetValueOnGameThread() == 0) return;
    if (!S.bRode || !S.bHasLast || S.ViewShown != 0 || S.bLookingBack || Now - S.LastTime > .1) return;
    S.Ride.OutAt = Now;
    PC->SetViewTarget(&V);
    PC->SetViewTargetWithBlend(PC->GetPawn(), .3f, VTBlend_Cubic);
}

void FPalmDriveCamPort::BindInput(APalmVehicle& V, UInputComponent* In)
{

    if (!In || PalmDriveCam::HasKeys(In)) return;
    const auto Add = [&V, In](const FKey& Key, EInputEvent Event, TFunction<void(APalmVehicle&)> Do)
    {
        FInputKeyBinding Binding(FInputChord(Key), Event);
        Binding.bConsumeInput = false;
        Binding.KeyDelegate.GetDelegateForManualSet().BindWeakLambda(&V, [Car = &V, Fn = MoveTemp(Do)]() { Fn(*Car); });
        In->KeyBindings.Emplace(MoveTemp(Binding));
    };

    // The right stick turns the view as the mouse does. (The gamepad had no way to look round from a car.)
    const auto Stick = [&V, In](const FKey& Key, bool bAcross)
    {
        FInputAxisKeyBinding Binding(Key);
        Binding.bConsumeInput = false;
        Binding.AxisDelegate.GetDelegateForManualSet().BindWeakLambda(&V, [Car = &V, bAcross](float Value)
        {
            if (FMath::Abs(Value) < .02f || !Car->Driver || Car->IsBoarding() || PalmDriveCam::CVarRide.GetValueOnGameThread() == 0 || !PalmDriveCam::On() || !Car->GetWorld()) return;
            const float Turn = FMath::Clamp(Value, -1.f, 1.f) * FMath::Abs(FMath::Clamp(Value, -1.f, 1.f)) * Car->GetWorld()->GetDeltaSeconds();
            FPalmDriveCamState::Stick(*Car, bAcross ? Turn * 170.f : 0.f, bAcross ? 0.f : Turn * 90.f);
        });
        In->AxisKeyBindings.Emplace(MoveTemp(Binding));
    };
    Stick(EKeys::Gamepad_RightX, true);
    Stick(EKeys::Gamepad_RightY, false);

    Add(EKeys::C, IE_Pressed, [](APalmVehicle& Car)
    {
        if (!PalmDriveCam::On() || !Car.Driver || Car.IsBoarding()) return;
        if (Car.Kind == EPalmVehicleKind::Helicopter && PalmDriveCam::HeliFlightOn()) return;
        if (!Car.DriveCamPort.IsValid()) Car.DriveCamPort = MakeShared<FPalmDriveCamState>();
        Car.DriveCamPort->bLookBackHeld = true;
    });
    Add(EKeys::C, IE_Released, [](APalmVehicle& Car) { if (Car.DriveCamPort.IsValid()) Car.DriveCamPort->bLookBackHeld = false; });

    Add(EKeys::V, IE_Pressed, [](APalmVehicle& Car)
    {
        if (!PalmDriveCam::On() || PalmDriveCam::CVarViews.GetValueOnGameThread() < 1 || !Car.Driver || Car.IsBoarding()) return;

        const bool bCabinHere = PalmDriveCam::CabinBody(Car.GetBodyKey(), Car.ModelId);
        const int32 Seen = PalmDriveCam::GView == 2 && !bCabinHere ? 1 : PalmDriveCam::GView;
        PalmDriveCam::GView = Seen == 0 ? 1 : Seen == 1 && bCabinHere ? 2 : 0;
        const bool bHood = PalmDriveCam::GView >= 1, bEyes = PalmDriveCam::GView == 2;
        const bool bBars = Car.Kind == EPalmVehicleKind::Bike || Car.ModelId == TEXT("JetSki");
        const bool bNose = Car.Kind == EPalmVehicleKind::Boat || Car.Kind == EPalmVehicleKind::Helicopter;
        PalmDriveCam::Notice(Car, !bHood ? FString(TEXT("V  ·  View: behind")) : bEyes ? FString(TEXT("V  ·  View: cabin")) : bBars ? FString(TEXT("V  ·  View: handlebars")) : bNose ? FString(TEXT("V  ·  View: nose")) :
            Car.PackRow ? FString(TEXT("V  ·  View: hood")) : FString(TEXT("V  ·  View: front")), 3.f);
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM key=V view=%s id=%s"), bEyes ? TEXT("cabin") : bHood ? TEXT("hood") : TEXT("chase"), *Car.ModelId);
    });

    Add(EKeys::U, IE_Pressed, [](APalmVehicle& Car)
    {
        if (!Car.Driver || Car.IsBoarding()) return;
        const bool bNew = !PalmDriveCam::On();
        PalmDriveCam::CVarOn->Set(bNew ? 1 : 0, ECVF_SetByConsole);
        if (bNew && (!Car.DriveCamPort.IsValid() || !Car.DriveCamPort->bHasLast))
        {

            const APlayerController* PC = Cast<APlayerController>(Car.GetController());
            if (PC && PC->PlayerCameraManager && Car.GetWorld())
            {
                if (!Car.DriveCamPort.IsValid()) Car.DriveCamPort = MakeShared<FPalmDriveCamState>();
                FPalmDriveCamState& S = *Car.DriveCamPort;
                S.LastLoc = PC->PlayerCameraManager->GetCameraLocation(); S.LastRot = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
                S.LastFov = PC->PlayerCameraManager->GetFOVAngle(); S.bHasLast = true; S.bDriven = false;
                S.LastTime = Car.GetWorld()->GetTimeSeconds(); S.LastFrame = 0;
                S.LastCarFrame = FTransform(Car.GetActorQuat(), Car.GetActorLocation());
            }
        }
        if (bNew) { Car.ViewYaw = 0.f; Car.ViewPitch = -11.f; }
        if (Car.DriveCamPort.IsValid()) Car.DriveCamPort->bLookBackHeld = false;
        PalmDriveCam::Notice(Car, bNew ? FString(TEXT("U  ·  Camera: new")) : FString(TEXT("U  ·  Camera: classic")), 4.f);
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM key=U now=%d"), bNew ? 1 : 0);
    });
}

FString UPalmDriveCamLibrary::GetDriveCamState()
{
    if (PalmDriveCam::GLast.Frame + 2 < GFrameCounter) return FString(TEXT("mode=none"));
    return PalmDriveCam::GLast.Line();
}
