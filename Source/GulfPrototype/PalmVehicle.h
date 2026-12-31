#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "InputCoreTypes.h"
#include "PalmRoadDynamics.h"
#include "PalmPortSeams.h"
#include "PalmVehicle.generated.h"

class ACharacter;
class UAudioComponent;
class UBoxComponent;
class UCameraComponent;
class USceneComponent;
class UPoseableMeshComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UMaterialInterface;
struct FPalmCabinRow;
struct FPalmPackRow;

UENUM(BlueprintType)
enum class EPalmVehicleKind : uint8 { Car, Bike, Boat, Helicopter };

UCLASS()
class GULFPROTOTYPE_API APalmVehicle : public APawn
{
    GENERATED_BODY()
public:
    APalmVehicle();
    static void SpawnFleet(UWorld* World);
    bool ClearBoardApproach(const ACharacter* Walker) const;
    static APalmVehicle* FindNearest(const ACharacter* Character, float MaxDistance = 475.f);
    UFUNCTION(BlueprintCallable, Category="Palm Heat|Vehicles")
    bool TryEnter(ACharacter* Character);
    UFUNCTION(BlueprintCallable, Category="Palm Heat|Vehicles")
    virtual bool TryExit();
    virtual bool IsTracked() const { return false; }
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    EPalmVehicleKind GetVehicleKind() const { return Kind; }
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    float GetSpeedKmh() const { return (IsRoadVehicle() ? Road.Velocity.Size2D() : FMath::Abs(Speed)) * .036f; }
    float GetSignedSpeed() const { return Speed; }
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    FString GetDisplayName() const { return DisplayName; }
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    ACharacter* GetDriverCharacter() const { return Driver; }

    FVector GetHullExtentOld() const { return HullExtentOld; }
    bool IsHullFitted() const { return bHullFitted; }

    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    FString GetBodyKey() const;
    /** Empty in vehicles without cockpit assistance, or while walking to a seat. */
    FString PilotHint(bool Chinese) const;
    void StartNavigationPilot() { if (ActorHasTag(TEXT("PalmEV"))) TogglePilot(); }
    /** True only when the electric car's own instruments are in view. */
    bool HasEVCabinView() const;
    bool HandleCabinKey(FKey Key, bool& bOpenMap);
    bool CabinReadout(bool Chinese, bool& Editing, FString& Label, FString& Value,
                      int32& Index, int32& Count, FVector& WorldPoint, float& Press) const;

    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    bool IsBoarding() const { return BoardingPhase != EBoardingPhase::None; }
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    float GetBoardingProgress() const { return IsBoarding() ? FMath::Clamp(BoardingTime / BoardingDuration, 0.f, 1.f) : 0.f; }

    enum class EBoardWalk : uint8 { Walk, Boarded, Failed };
    EBoardWalk StepBoardWalk(ACharacter* Character, bool bStopEnded, float DeltaSeconds, FVector& OutDirection, bool& bOutJog);
    void AbandonBoardWalk(ACharacter* Character, const TCHAR* Why);
    UFUNCTION(BlueprintPure, Category="Palm Heat|Vehicles")
    bool IsBoardWalkTarget() const { return Walker.IsValid(); }

    static bool IsBoardWalkEnabled();

    /** Somebody drives it along its round; who that is one sees only from near by (UPalmDrivers). */
    bool IsInTraffic() const { return Kind == EPalmVehicleKind::Car && !Route.IsEmpty() && !Driver && !bDeserted && !IsHidden(); }

    /** Whoever drove it in the traffic has run off, and it stands where they left it. */
    bool IsDeserted() const { return bDeserted; }

    /** A police car on its way to a call, with its siren on. */
    bool IsResponding() const { return bPatrolUnit && bResponding; }

    /** The middle of the door beside whoever drives, on the outside. */
    FVector DriversDoor() const;

    /** Shots or a blast over there. Whoever drives it in the traffic stops short of it, or wants to be gone. True: he was calm until now. */
    bool Startle(const FVector& Danger);

    UFUNCTION(BlueprintPure, Category="Palm Heat|Damage") float GetBodyDamage() const;
    UFUNCTION(BlueprintPure, Category="Palm Heat|Damage") float GetGlassDamage() const;
    UFUNCTION(BlueprintPure, Category="Palm Heat|Damage") float GetWheelDamage() const;
    UFUNCTION(BlueprintPure, Category="Palm Heat|Damage") float GetPowerFactor() const;
    virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;

    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    virtual void BecomeViewTarget(APlayerController* PC) override;
    virtual void EndViewTarget(APlayerController* PC) override;

private:
    friend class UPalmCarGrenade;
    friend class APalmMantisPawn;
    void GrenadePressed();
    friend class UPalmCarWreck;
    friend class UPalmCarSound;
    friend class UPalmHotelLobby;
    friend struct FPalmHeliPort; friend struct FPalmDriveCamPort; friend struct FPalmTrafficPort;
    friend struct FPalmHullFit;
    friend struct FPalmPoliceNear;
    friend class UPalmFare;
    friend class UPalmDrivers;
    friend class UPalmCarSignals; friend struct FPalmCarPaint; friend class UPalmCabs;
    friend class UPalmWheels;
    friend struct FPalmPoliceCrew;
    FVector HullExtentOld = FVector(210,85,55);
    bool bHullFitted = false;
    friend struct FPalmHeliState; friend struct FPalmDriveCamState; friend struct FPalmTrafficCar;
    TSharedPtr<FPalmHeliState> HeliPort;
    TSharedPtr<FPalmDriveCamState> DriveCamPort;
    TSharedPtr<FPalmTrafficCar> TrafficPort;

    friend struct FPalmBeachCar;
    TSharedPtr<struct FPalmBeachCarState> BeachCar;

    TSharedPtr<struct FPalmSU7Console> CabinPanel;
    void ResetConsole();
    void AimConsole(const FVector& Eye, FVector2D Stick, float Dt, float Down, float& Yaw, float& Pitch);
    void ReadConsoleView(bool Inside, float Dt, FMinimalViewInfo& View);
    bool UsingConsole() const;

    friend struct FPalmPilot;
    TSharedPtr<struct FPalmPilot> Pilot;
    void TogglePilot();
    void NextPilotRoute();

    friend struct FPalmRide;
    TSharedPtr<struct FPalmRideState> Ride;

    friend struct FPalmBoardNewB;

    UPROPERTY() TObjectPtr<UBoxComponent> Hull;
    UPROPERTY() TObjectPtr<USceneComponent> ModelRoot;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftDoor;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RightDoor;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UAudioComponent> Engine;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> Rider;
    UPROPERTY() TObjectPtr<ACharacter> Driver;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    TArray<FName> PartNames;
    struct FDamageZone
    {
        FVector Point = FVector::ZeroVector, Inward = FVector::ForwardVector;
        float Crush = 0.f, Glazing = 0.f;
        double LastContact = -10.;
        TWeakObjectPtr<AActor> LastObstacle;
    };
    FDamageZone DamageZones[4];
    UPROPERTY() TObjectPtr<UMaterialInterface> DamagedBodyMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> DamagedGlassMaterial;
    bool bDamageMaterialsReady = false;
    float BaseMotorAcceleration = 0.f, BaseTyreGrip = 0.f;
    bool DeformAt(const FVector& WorldPoint, const FVector& Inward, float Closing, float Tangential,
        AActor* Obstacle, bool& bBrokeGlass, bool bPointDamage = false);
    void UpdateDamageMaterials();
    void ReportImpact(const FHitResult& Hit, APalmVehicle* Other, float ObstacleRetention = 1.f);
    void Knock(ACharacter& Person, const FHitResult& Hit, const FVector& Normal, float Closing);
    void MeetAgain(TWeakObjectPtr<ACharacter> Who);
    FPalmRoadDynamics Road;
    struct FRoadWheel
    {
        FVector Rest;
        int32 Part;
        float SuspensionOffset = 0.f;
        float Damage = 0.f;
        FVector SupportPoint = FVector::ZeroVector;
        FVector SupportNormal = FVector::ZeroVector;
    };
    TArray<FRoadWheel, TInlineAllocator<4>> RoadWheels;
    bool IsRoadVehicle() const { return Kind == EPalmVehicleKind::Car || Kind == EPalmVehicleKind::Bike; }
    static constexpr float BoardingMaxSpeedKmh = 2.8f;
    static constexpr float StandLean = -9.f;    // a bike nobody sits on leans on its stand
    void DriveRoad(float Dt);
    void SetTrafficSpeed(float Desired);
    TArray<FVector> Route;
    FString ModelId;
    FString DisplayName;
    EPalmVehicleKind Kind = EPalmVehicleKind::Car;
    FVector Dimensions = FVector(460,180,145);

    const FPalmPackRow* PackRow = nullptr;
    const FPalmCabinRow* CabinRow = nullptr;
    float GeometricWheelbase = 0.f;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Extras;
    void LogConfiguration(int32 PartsExpected) const;
    bool ConfigurePackBody();
    int32 NextStop = 0;
    float Speed = 0.f;
    float Throttle = 0.f;
    float ThrottleWas = 0.f;
    double WantsOutUntil = -1.;     // he asked to get out while it still rolled: until then it brakes by itself and lets him out when it stands
    float Steering = 0.f;
    float VerticalSpeed = 0.f;

    uint8 PkHeld = 0;

    float GroundOffset = 65.f;
    float WheelRadius = 33.f;
    float WheelAngle = 0.f;
    float RotorAngle = 0.f;
    float TrafficSpeed = 550.f;
    double HaltUntil = -1.;         // in the traffic: he has seen something ahead and stands
    double HurryUntil = -1.;        // and wants to get away
    bool bDeserted = false;         // or has run off and left it standing there
    FVector CurbAt = FVector::ZeroVector;       // a cab that lets somebody out: there,
    float CurbAside = 0.f;          // so many cm to the right of its lane,
    double CurbUntil = -1.;         // if it gets there by then
    bool bCrewOut = false;          // its officers are getting out of it, or stand beside it
    float ExitUnlockTime = 0.f;
    float Clock = 0.f;
    float ViewYaw = 0.f;
    float ViewPitch = -11.f;
    bool bBrake = false;
    bool bDescend = false;
    bool bPatrolUnit = false;
    bool bResponding = false;
    FVector HomeBase = FVector::ZeroVector;
    FVector PoliceTarget = FVector::ZeroVector;
    FVector RoadWaypoint = FVector::ZeroVector;
    float PoliceUpdate = 0.f;
    float SearchRemaining = 0.f;

    bool Configure(const FString& Id);
    bool ConfigureDoors(const FString& MeshPrefix);
    void SetDoorOpening(float Side, float Fraction);
    void SetThrottle(float Value) { Throttle = Value; }
    void SetSteering(float Value) { Steering = Value; }
    void SetBrake() { bBrake = true; }
    void ReleaseBrake() { bBrake = false; }
    void SetDescend() { bDescend = true; }
    void ReleaseDescend() { bDescend = false; }
    void ExitPressed();
    void LookHorizontal(float Value);
    void LookVertical(float Value);
    void Horn();
    void CenterView();
    void Animate(float DeltaSeconds);
    void Drive(float DeltaSeconds);
    void DriveTraffic(float DeltaSeconds);
    bool DrivePolice(float DeltaSeconds);
    bool Surface(const FVector& At, FHitResult& Result) const;
    void SetEngine(bool Active);
    void SeatRider(ACharacter* Character);
    enum class EBoardingPhase : uint8 { None, Enter, Exit, ReturnToSeat };
    EBoardingPhase BoardingPhase = EBoardingPhase::None;
    float BoardingTime = 0.f, BoardingDuration = 1.f, ApproachFraction = .28f, DoorSide = -1.f;
    bool bDriverTickWasEnabled = true, bPlayedDoorOpen = false;
    TWeakObjectPtr<APlayerController> BoardingController;
    FTransform StandingOnActor, BoardingStart, BoardingDoor, BoardingSeat;
    FVector ExitCapsule = FVector::ZeroVector;
    TArray<FTransform> StandingBones, SeatedBones;
    TArray<uint8> BoardingLimbs;
    TArray<FVector> ApproachPoints;
    float ApproachLength = 0.f;
    struct FBoardingLeg
    {
        FQuat ThighFromPlane = FQuat::Identity, CalfFromPlane = FQuat::Identity;
        float Femur = 0.f, Shin = 0.f, SoleDepth = 9.f, RestToeZ = 0.f;
        FVector AnkleToBall = FVector::ZeroVector;
    };
    FBoardingLeg BoardingLegs[2];
    FTransform StandingFeet[2], SeatedFeet[2];
    bool HasBoardingLegs() const;
    void PrepareSeatedLeg(int32 Leg, const FVector& Pedal);
    void PoseBoardingLeg(int32 Leg, const FTransform& Shoe, const FVector& KneeForward, float Weight);
    float SoleHeight[2] = {9.f, 9.f};
    TArray<FTransform> FootPlants[2];
    FTransform ApproachPose(float Travel) const;
    void PlanFootsteps();
    bool BeginCarEntry(ACharacter* Character, APlayerController* PC);
    bool BeginCarExit(APlayerController* PC);
    bool AdvanceBoarding(float DeltaSeconds);
    void PoseBoarding(float IntoSeat);
    void PosePalmettoBoarding(float IntoSeat);
    bool SelectDoor(ACharacter* Character, float PreferredSide, FVector& OutCapsule, float& OutSide) const;

    TWeakObjectPtr<ACharacter> Walker;
    TWeakObjectPtr<APlayerController> WalkController;
    FVector2D WalkStand = FVector2D::ZeroVector;
    FVector2D WalkPre = FVector2D::ZeroVector;
    FVector2D WalkDoorPoint = FVector2D::ZeroVector;
    FVector2D WalkHinge = FVector2D::ZeroVector;
    float WalkReach = 0.f;
    bool bWalkKeepPace = false;
    float WalkSide = -1.f, WalkTime = 0.f, WalkStill = 0.f, WalkStall = 0.f, WalkDoorTime = 0.f;
    float WalkAtRest = 0.f, WalkPause = 0.f;
    int32 WalkNudges = 0;
    float WalkArrivedAt = 0.f, WalkStandError = 0.f, WalkYawError = 0.f;
    float WalkMinBody = 1.e6f, WalkMinHull = 1.e6f, WalkMinLeaf = 1.e6f, SequenceMinLeaf = 1.e6f;
    FVector2D WalkMinBodyAt = FVector2D::ZeroVector;
    int32 WalkStage = 0, WalkTries = 0;
    bool bWalkLeafClear = false, bWalkArrived = false, bWalkJog = false, bWalkTraced = false;
    float DoorPreOpen = 0.f;
    bool StartBoardWalk(ACharacter* Character, APlayerController* PC);
    float BoardingDoorFraction(float IntoSeat) const;
    float LeafReach(float Side) const;
    float LeafGap(const FVector& WorldPoint, float Side, float Radius) const;
    bool DoorIsClear(ACharacter* Character, const FVector& Capsule) const;
    void PlayCue(const TCHAR* Name, float Volume = .7f);
};
