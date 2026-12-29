#pragma once

#include "CoreMinimal.h"
#include "PalmVehicle.h"
#include "PalmCrawler.h"
#include "PalmMantisBoom.h"
#include "PalmMantisPawn.generated.h"

struct FPalmMantisParts;
struct FPalmRiftTank;
class AGulfCharacter;

// One drive, one handover. The temporary driving pawn is destroyed as
// soon as the parked hull has taken its place, before observers tick.
struct FPalmMantisPark
{
    TWeakObjectPtr<ACharacter> OnFoot;
    FVector ParkedAt = FVector::ZeroVector;
    FVector LandedAt = FVector::ZeroVector;
};
class UInstancedStaticMeshComponent;

// Temporary driving state for the one Mantis at the armory. Possession goes
// through the existing road pawn, so traffic, the police and the minimap see
// the player's actual vehicle. Its original fracture rig takes over on exit.
UCLASS(Transient, NotPlaceable)
class GULFPROTOTYPE_API APalmMantisPawn final : public APalmVehicle
{
    GENERATED_BODY()
public:
    static bool Board(AGulfCharacter& Player, const TSharedPtr<FPalmRiftTank>& Exhibit);
    virtual void SetupPlayerInputComponent(UInputComponent* In) override;
    virtual void Tick(float Dt) override;
    virtual FVector GetVelocity() const override;
    virtual void CalcCamera(float Dt, FMinimalViewInfo& View) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual bool TryExit() override;
    virtual bool IsTracked() const override { return true; }
    virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* By, AActor* Causer) override;
    float Charge() const;
    TSharedPtr<const FPalmMantisPark> ObserveParking() const { return Parking; }
    bool BrakingToPark() const { return bParking; }
    bool Zooming() const { return bScope && !bRear; }
    bool LookingBack() const { return bRear; }
    FVector SightPoint() const;
    float Traverse() const { return float(Azimuth); }
    // Approximate distance along the ground in the next second for a
    // pedestrian deciding when to step aside. Do not change actual speed.
    float TrackApproach() const
    {
        const float Rolling = GetSignedSpeed();
        if (bBrake || bParking || bPresenting || FMath::Abs(Throttle)<.1f || Rolling*Throttle<0.f)
            return Rolling;
        const float Gain = Throttle > 0.f ? 225.f : 160.f;
        return FMath::Clamp(Rolling + Gain*Throttle, -float(PalmCrawler::Reverse), float(PalmCrawler::Top));
    }
    bool CanShoot() const { return !bParking && !bRear && !bPresenting && Charge() >= .9999f; }
    FString Status() const;

private:
    TSharedPtr<FPalmMantisPark> Parking;
    TSharedPtr<FPalmRiftTank> Stand;
    PalmCrawler::FDrive Transmission;
    static constexpr double Belly = 112.;
    FVector Foot = FVector::ZeroVector;
    FRotator Grade = FRotator::ZeroRotator;
    double Heading = 0.;
    // Set while backing off ground that is too steep: no higher than this again
    // until the crawler stands on a gentle grade.
    double Ceiling = 1.e9, Slack = 0.;
    double Azimuth = 0., SightYaw = 0., Elevation = 0., SightPitch = 0.;
    double FiredAt = -30., LastReport = -30., LastImpact = -30., LastWarn = -30.;
    double Driven = 0., DustAt = 0., RefusedUntil = 0.;
    FPalmMantisBoom Trail;      // palm.Mantis.Boom
    struct FLensWatch { FVector Eye = FVector::ZeroVector; float Reach = -1.f, Pitch = 0.f, Pull = 0.f, Bob = 0.f, Nod = 0.f; double Said = -30.; int32 Leaps = 0; bool bScope = false, bTold = false; } Watch;
    float LensReach = -1.f, LensFov = 68.f, WeightPitch = 0.f, WeightRoll = 0.f;
    bool bParking = false, bRear = false, bScope = false, bPresenting = false;
    bool bBlocked = false, bLeaving = false;
    int32 Impacts = 0;
    // For the log only: what the last counted stop was against, and when
    // something else was named inside its .75 s. Compared, never followed.
    // The number is the one within an instanced component: a row of posts is many things.
    TPair<const void*,int32> LastTouched{nullptr,INDEX_NONE};
    TMap<TPair<const void*,int32>,double> Untold;
    FString LastObstruction;
    TWeakObjectPtr<USceneComponent> Turret, Barrel, Carriage;
    TWeakObjectPtr<UStaticMeshComponent> RoadWheels07[16];
    TWeakObjectPtr<UInstancedStaticMeshComponent> ShoePads, ShoeRibs, ShoePins;
    TWeakObjectPtr<UAudioComponent> Bass, Growl, Tracks;
    TArray<FTransform> PadTransforms, RibTransforms, PinTransforms;
    double LeftAnim = -4., RightAnim = -4.;
    FRandomStream Plume{70417};

    bool Assemble(const FPalmMantisParts& Kit);
    void Animate(float Dt);
    void RollTracks();
    void Wake(float Dt);
    bool Ground(const FVector& Probe, float Up, float Down, FHitResult& Hit) const;
    bool Support(const FVector& At, double Yaw, FVector& Point, FRotator& Attitude, bool* Retreat = nullptr) const;
    bool Room(const FVector& Point, const FRotator& Attitude, double TraverseDeg, double PitchDeg, FHitResult& Hit, bool TurretOnly = false) const;
    bool MoveOne(PalmCrawler::FStep Step, double Dt, FHitResult& Obstacle);
    void Bump(const FHitResult& Hit, double Pace);
    void Motor(float Dt);
    void Sync();
    void Park();
    bool FindExit(FVector& At, FRotator& Facing) const;
    FVector TubeEnd(FVector& Way) const;
    void Fire();
    void Pedal(float Value);
    void TurnTrack(float Value);
    void LookSide(float Value);
    void LookHigh(float Value);
    void BrakeOn();
    void BrakeOff();
    void AimOn();
    void AimOff();
    void BackOn();
    void BackOff();
    void Align();
    void WatchLens(float Dt, const FVector& Lens, float Want, float Lift, float Pitch);
};
