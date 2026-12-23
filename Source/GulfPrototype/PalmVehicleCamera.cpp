#include "PalmVehicleCamera.h"
#include "PalmVehicle.h"
#include "PalmCarGrenade.h"
#include "PalmCarWreck.h"
#include "PalmVehicleCabin.h"

#include "PalmMapBeachCrash.h"

#include "GulfCharacter.h"
#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/InputComponent.h"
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
    if (GEngine && GEngine->GameViewport) { GEngine->GameViewport->GetViewportSize(Size); }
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

    bool bCabinEye = false, bCabinHead = false;
    FVector CabinEye = FVector::ZeroVector, CabinHeadScale = FVector::OneVector;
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

float BodyFree(const FFacts& F, const FVector& FocusM, const FVector& BackDir, float LengthM, float LensZ)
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
    if (Hit.bStartPenetrating || !Shape) { return LengthM; }
    const float Bottom = static_cast<float>(Shape->Bounds.Origin.Z - Shape->Bounds.BoxExtent.Z) * 0.01f;
    float Top = static_cast<float>(Shape->Bounds.Origin.Z + Shape->Bounds.BoxExtent.Z) * 0.01f;
    if (Cast<APalmVehicle>(Hit.GetActor()))
    {

        Top = (Bottom - 0.19f) + ((Top - Bottom) * 0.5f + 0.19f) / 0.48f;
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

bool ThinThing(const FFacts& F, const FHitResult& Met, const FVector& StartCm, const FVector& EndCm, const FCollisionShape& Sphere, const FCollisionQueryParams& Params)
{
    const FVector Way = EndCm - StartCm;
    const double Length = Way.Size();
    if (Length < 1.0) { return false; }
    const FVector Dir = Way / Length;
    const FVector Side = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
    if (Side.IsNearlyZero()) { return false; }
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

    if (F.World)
    {
        const FCollisionObjectQueryParams Static(ECC_WorldStatic);
        FCollisionQueryParams Params(FName(TEXT("PalmDriveCamGround")), false);
        Params.AddIgnoredActor(F.Actor);
        float Above = 2.f;
        FHitResult Hit;
        if (F.World->LineTraceSingleByObjectType(Hit, CamPos * 100.0, (CamPos + FVector(0.0, 0.0, Above)) * 100.0, Static, Params)) { Above = FMath::Max(0.05f, Hit.Distance * 0.01f - 0.05f); }
        const FVector From = CamPos + FVector(0.0, 0.0, Above);
        if (F.World->LineTraceSingleByObjectType(Hit, From * 100.0, (From - FVector(0.0, 0.0, Above + 0.35f)) * 100.0, Static, Params) && Hit.ImpactPoint.Z * 0.01 < S.FocusZ + 1.5)
        {
            CamPos.Z = FMath::Max(CamPos.Z, Hit.ImpactPoint.Z * 0.01 + 0.35);
        }
    }

    CamPos.Z = FMath::Max(CamPos.Z, static_cast<double>(SeaLevel + FMath::Max(P.MinOverSea, 0.4f)));

    FQuat Rot = S.bRearView ? FRotator(-FMath::Clamp(7.f + 0.6f * S.FreePitch, -20.f, 40.f), Yaw, 0.f).Quaternion()
                            : (AimPoint - CamPos).GetSafeNormal(1.e-6, FlatLook).Rotation().Quaternion();
    S.FovNow = FMath::Clamp(FMath::Lerp(P.Fov, P.FovFast, Ease) + FMath::Clamp(LongAccel * 0.25f, -1.5f, 2.5f) + Set->FovAdd, 20.f, 110.f);

    float TiltTarget = 0.f;
    if (!S.bRearView && Set->KeepInFrame > 0.f)
    {
        FVector ToCam(CamPos.X - Centre.X, CamPos.Y - Centre.Y, 0.0);
        const double Flat = ToCam.Size();
        if (Flat > 0.5)
        {
            ToCam /= Flat;

            const float Reach = FMath::Abs(static_cast<float>(FVector::DotProduct(ToCam, Fwd))) * Length * 0.5f
                + FMath::Abs(static_cast<float>(FVector::DotProduct(ToCam, FVector(-Fwd.Y, Fwd.X, 0.0)))) * F.Width * 0.5f;
            const FVector Edge(Centre.X + ToCam.X * Reach, Centre.Y + ToCam.Y * Reach, GroundZ + 0.2f);
            const FVector D = (Edge - CamPos).GetSafeNormal();
            const float Below = FMath::RadiansToDegrees(FMath::Atan2(-static_cast<float>(FVector::DotProduct(D, Rot.GetUpVector())), static_cast<float>(FVector::DotProduct(D, Rot.GetForwardVector()))));
            TiltTarget = FMath::Clamp(Below - S.FovNow * 0.5f * FMath::Clamp(Set->KeepInFrame, 0.3f, 1.f), 0.f, 12.f);

            TiltTarget *= FMath::Clamp((S.Dist / FMath::Max(S.Wanted, 0.5f) - 0.7f) / 0.3f, 0.f, 1.f);
        }
    }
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
    const float FovNow = bInside ? FMath::Clamp(FMath::Lerp(Set->CabinFov, Set->CabinFovFast, EaseOut(S.HoodSpeed01)) + Set->FovAdd + CVarCabinFov.GetValueOnGameThread(), 20.f, 120.f)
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
    const FRotator Head(S.HoodPitch + Nod + Noise(S.HoodClock * 14.0, 3.3f) * Sh, S.HoodYaw + (bBack ? 180.f : 0.f) + Noise(S.HoodClock * 12.0, 8.1f) * Sh, Lean);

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

void View(const FFacts& F, FPalmDriveCamState& S, float Dt, FMinimalViewInfo& Out)
{
    const uint64 Frame = GFrameCounter;
    if (S.bHasLast && S.LastFrame == Frame)
    {
        Out.Location = S.LastLoc; Out.Rotation = S.LastRot.Rotator(); Out.FOV = S.LastFov;
        if (S.LastNear > 0.f) { Out.PerspectiveNearClipPlane = S.LastNear; }
        return;
    }

    const double WorldNow = F.World ? F.World->GetTimeSeconds() : 0.0;
    if (S.bHasLast && WorldNow - S.LastTime > static_cast<double>(Dt) * 1.5 + 0.002)
    {
        S.bHasLast = false; S.bDriven = false; S.BlendT = S.BlendDur = 0.f;
    }
    const UPalmDriveCamSettings* Set = GetDefault<UPalmDriveCamSettings>();
    const bool bWant = On() && F.bDriven && !F.bBoarding;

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
    if (bWant)
    {
        if (!S.bDriven) { Begin(F, S); }
        const bool bClean = ViewNow == 2 || (ViewNow == 1 && CVarHoodClean.GetValueOnGameThread() != 0);
        if (!bClean && S.bHoodYield) { S.bHoodYield = false; S.HoodRoomFor = 0.f; S.bCut = true; }
        if (ViewNow >= 1 && !S.bHoodYield) { S.HoodLook += S.PendingLook; S.PendingLook = FVector2D::ZeroVector; }
        FRotator R;
        Chase(F, S, Dt, Loc, R, VFov);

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
        if (bWant && !GHintShown)
        {
            GHintShown = true;

            const FString Hint = FString(CVarViews.GetValueOnGameThread() > 0 ? TEXT("V  ·  View") : TEXT("")) + (F.bHeliFlight ? TEXT("") : CVarViews.GetValueOnGameThread() > 0 ? TEXT("     C  ·  Look back") : TEXT("C  ·  Look back"));
            if (!Hint.IsEmpty()) Notice(*F.Actor, Hint, 5.f);
        }
    }
    if (S.bCut)
    {
        S.BlendT = S.BlendDur; S.bCut = false;

        if (CVarHoodClean.GetValueOnGameThread() != 0)
        {
            const APlayerController* CutPC = F.Actor ? Cast<APlayerController>(F.Actor->GetController()) : nullptr;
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
        GLast.Id = F.Id; GLast.Kmh = F.Kmh; GLast.Boom = bWant && !bHoodNow ? S.Dist : 0.f; GLast.Wanted = bWant && !bHoodNow ? S.Wanted : 0.f;
        GLast.Height = !bWant ? 0.f : bHoodNow ? static_cast<float>(S.HoodLens.Z) * 0.01f : S.LensHeight;
        GLast.VFov = bWant ? VFov : 0.f; GLast.HFov = Fov;
        GLast.OffTail = FMath::FindDeltaAngleDegrees(YawOf(F.Fwd), static_cast<float>(Out.Rotation.Yaw));
        GLast.FreeYaw = bHoodNow ? S.HoodYaw : S.FreeYaw; GLast.FreePitch = bHoodNow ? S.HoodPitch : S.FreePitch; GLast.Roll = bWant && !bHoodNow ? S.Roll : 0.f; GLast.Blend = A; GLast.Dt = Dt;
        GLast.Lift = bWant && !bHoodNow ? S.WallLift : 0.f; GLast.Pull = bWant && !bHoodNow ? S.GuardPull : 0.f; GLast.Tilt = bWant && !bHoodNow ? S.FrameTilt : 0.f;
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
        UE_LOG(LogPalmDriveCam, Display, TEXT("PALM_DRIVECAM cabin id=%s key=%s eye=%.0f,%.0f,%.0f from=%s pelvis=%.0f,%.0f,%.0f height=%.0f"), *V.ModelId, *V.GetBodyKey(),
            S.CabinEye.X, S.CabinEye.Y, S.CabinEye.Z, From, Seat ? Seat->Pelvis.X : 0.0, Seat ? Seat->Pelvis.Y : 0.0, Seat ? Seat->Pelvis.Z : 0.0, V.Dimensions.Z);
    }
    const FVector Eye = S.CabinEye + FVector(static_cast<double>(PalmDriveCam::CVarCabinAhead.GetValueOnGameThread()), 0.0, static_cast<double>(PalmDriveCam::CVarCabinUp.GetValueOnGameThread()));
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

    F.bHeliFlight = Kind == EPalmVehicleKind::Helicopter && PalmDriveCam::CVarHoodClean.GetValueOnGameThread() != 0 && PalmDriveCam::HeliFlightOn();

    if (PalmDriveCam::GView >= 1 && F.bDriven && !F.bBoarding && PalmDriveCam::On() && PalmDriveCam::CVarViews.GetValueOnGameThread() >= 1)
    {
        if (PalmDriveCam::GView == 2 && PalmDriveCam::CabinBody(GetBodyKey(), ModelId)) FPalmDriveCamState::CabinPlaces(*this, *DriveCamPort, F);
        else FPalmDriveCamState::HoodPlaces(*this, *DriveCamPort, F);
    }
    PalmDriveCam::View(F, *DriveCamPort, DeltaTime, OutResult);

    UPalmCarGrenade::Lens(*this, OutResult, DriveCamPort->ViewShown >= 1 || DriveCamPort->bLookBackHeld || F.World->GetTimeSeconds() - DriveCamPort->LastLookTime < .25);
    UPalmCarWreck::Lens(*this, DeltaTime, OutResult);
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
    PalmDriveCam::Row(V, false, false);
    if (!V.DriveCamPort.IsValid()) return;
    V.DriveCamPort->bLookBackHeld = false;
    V.DriveCamPort->PendingLook = FVector2D::ZeroVector;
    V.DriveCamPort->HoodLook = FVector2D::ZeroVector;
    FPalmDriveCamState::CabinHead(V, *V.DriveCamPort, false);
    V.DriveCamPort->bCabinEye = false;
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
