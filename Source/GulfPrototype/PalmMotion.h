#pragma once
#include "PalmPose.h"
#include "Animation/AnimInstance.h"
#include "CoreMinimal.h"
#include "PalmWeaponCarry.h"
#include "PalmMotion.generated.h"

class ACharacter;
class UAnimSequence;
class USkeletalMeshComponent;
class USkeleton;

USTRUCT()
struct FPalmMotionClip
{
    GENERATED_BODY()
    UPROPERTY() FName Key;
    UPROPERTY() TSoftObjectPtr<UAnimSequence> Sequence;
    UPROPERTY() float ReferenceSpeed = 0.f;

    UPROPERTY() FName Set;

    UPROPERTY() FName Lead;
    UPROPERTY() float From = 0.f;
    UPROPERTY() float To = -1.f;
    UPROPERTY() float End = -1.f;
    UPROPERTY() float Rate = 1.f;
    UPROPERTY() float Travel = 1.f;
    UPROPERTY() float Blend = .2f;
    UPROPERTY() bool bMirror = false;
    UPROPERTY() TArray<float> Steps;
    UPROPERTY() float Hold = 0.f;

    UPROPERTY() float Tap = -1.f;
    UPROPERTY() float Grace = -1.f;
    UPROPERTY() float Fade = -1.f;
    UPROPERTY() bool bUnplant = false;
};

struct FPalmCapsuleCommand
{
    bool bActive = false;
    FVector Velocity = FVector::ZeroVector;
    bool bOwnYaw = false;
    float YawStep = 0.f;
};

struct FPalmMeleeStrike
{
    UAnimSequence* Clip = nullptr;
    float From = 0.f;
    float Contact = .3f;
    float End = -1.f;
    float Windup = .24f;
    float Hold = .09f;
    float Recover = 1.f;
    float Back = 0.f;

    float Free = .12f;
    float Blend = .07f;
    float Step = 1.f;
    float Carry = .18f;
};

struct FPalmLead
{
    FName Slot;
    FName Role;
    UAnimSequence* Sequence = nullptr;
    float From = 0.f, To = 0.f, End = 0.f, Rate = 1.f, Travel = 1.f, Blend = .2f, Length = 0.f, Hold = 0.f;
    float Tap = -1.f, Grace = -1.f, Fade = -1.f;
    bool bUnplant = false;
    bool bMirror = false;
    TArray<float> Steps;
    TArray<FVector2f> Path;
    TArray<float> Yaw;
    FVector2D PathAt(float Time) const;
    float YawAt(float Time) const;
    float SpeedAt(float Time) const;
};

USTRUCT()
struct FPalmMotionPlan
{
    GENERATED_BODY()
    UPROPERTY() FName Name;
    UPROPERTY() FString Label;
    UPROPERTY() TArray<FName> Sets;
    UPROPERTY() float WalkSpeed = 155.f;
    UPROPERTY() float JogSpeed = 370.f;
    UPROPERTY() float SprintSpeed = 690.f;
    UPROPERTY() float JogFrom = 225.f;
    UPROPERTY() float SprintFrom = 530.f;

    UPROPERTY() int32 FootSupport = 0;
    UPROPERTY() float PedestrianPace = 1.f;
    UPROPERTY() bool bKeyCycle = true;
};

UCLASS(Config=Game)
class UPalmMotionLibrary : public UObject
{
    GENERATED_BODY()
public:
    void LoadFamily(FName Family, const FPalmMotionPlan& Plan, const USkeleton* Skeleton,
        TMap<FName,TObjectPtr<UAnimSequence>>& Out, TMap<FName,float>& Speeds, TArray<FPalmLead>* Leads = nullptr);

    static bool LeadsOn();

    static int32 FootSupportInForce(int32 PlanValue);

    static int32 FootWaveInForce(int32 PlanValue);

    static int32 ActivePlanIndex();
    static const FPalmMotionPlan& ActivePlan();

    static FString CyclePlan();

    static FString ToggleLeads();

    static bool PlanHasLeads();
private:
    UPROPERTY(Config) TArray<FPalmMotionClip> Clips;
    UPROPERTY(Config) TArray<FPalmMotionPlan> Plans;
    UPROPERTY(Config) FName DefaultPlan;
    UPROPERTY(Transient) TMap<FSoftObjectPath,TObjectPtr<UAnimSequence>> Loaded;
};

UCLASS(Transient)
class UPalmMotionAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") TObjectPtr<UAnimSequence> ActiveSequence;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float ActiveRate = 1.f;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float ActiveTime = 0.f;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") int32 SupportFlags = 0;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float SupportHoldLeft = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float SupportHoldRight = 0.f;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") FName LeadRole;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") FName LeadSlot;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float LeadTime = -1.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") bool bPoseMirrored = false;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float LeadEntryCost = -1.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float LeadCommandSpeed = -1.f;

    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") int32 FootPoseLag = 0;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float FootFrameSkew = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") int32 FootHoldFlags = 0;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float FootHoldLeft = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float FootHoldRight = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float FootLiftLeft = 0.f;
    UPROPERTY(Transient, BlueprintReadOnly, Category="Motion") float FootLiftRight = 0.f;

    int32 FootWave = 0;
    uint64 DriverFrame = 0;
    float RateDivisor = 0.f, RateLeast = 0.f, RateMost = 0.f;
    bool bStand = false;
    bool bLeadStep = false;
    FVector LeadStep = FVector::ZeroVector;
    float HeadYaw = 0.f, HeadPitch = 0.f;       // where the head looks: degrees to the right of where the body faces, and up
    float GazeYaw = 0.f, GazePitch = 0.f;       // the same again, from UPalmGaze: how far the head goes after the eyes. Added to it
    FPalmPoseAsk Pose;                          // what he does with himself that there is no clip for: UPalmLife says it
    bool bFeetLoop = false;
    bool bAims = false;                         // he stands with a gun up: palm.TurnSteps
    bool bArmed = false;                        // he has one in his hands, standing or not: palm.Body
    bool bFootReset = false;
    bool bFootRelease = false;
    int32 Run2Gait = 0; uint64 Run2Frame = 0;
    void SetMotion(UAnimSequence* Sequence, bool bLoop, float Rate, bool bGait, float InitialPhase, float BlendSeconds,
        float ExplicitSeconds = -1.f, bool bMirrorPose = false);

    FVector MeasuredAnkles[2] = {FVector::ZeroVector, FVector::ZeroVector};
    FVector MeasuredVelocities[2] = {FVector::ZeroVector, FVector::ZeroVector};
    bool bMeasured = false;

    bool bNoNewPlants = false;

    bool bDropPlants = false;

    int32 SupportFix = 0;

    bool bRootLock = false;
    TArray<FTransform> RisePose;
    float RiseSeconds = 0.f;

private:
    friend struct FPalmMotionProxy;
    bool bLooping = true;
    bool bLocomotionCycle = false;
    float PlayRate = 1.f;
    float StartPhase = 0.f;
    float BlendDuration = .2f;
    float ExplicitTime = -1.f;
    bool bMirror = false;
    virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
    virtual void DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy) override;
};

USTRUCT()
struct FPalmMotionDriver
{
    GENERATED_BODY()
    void Configure(USkeletalMeshComponent* Leader, const FSoftObjectPath& Outfit, int32 Preset);
    void Update(ACharacter& Character, float DeltaSeconds);
    void Gesture(FName Key);
    bool IsGesturing() const { return !Action.IsNone(); }
    void EquipmentPose(USkeletalMeshComponent* Leader, UAnimSequence* Sequence, bool bMoving, float Rate);
    void Suspend(USkeletalMeshComponent* Leader);

    void AllowLeads() { bLeadCapable = true; }

    // What he was in the middle of when a car took him: his own clock stood still in there, and the rest of it is not for the street he steps out into.
    void LeaveOff() { Action = NAME_None; ActionLeft = 0.f; bSaysNow = false; bWasFalling = false; PeakFallSpeed = 0.f; }
    void Displaced() { bFeetMoved = true; if (StrikeClip) EndStrike(); if (!Leads.IsEmpty()) { ResetTravel(); bMirror = false; } }
    const FPalmCapsuleCommand& GetCommand() const { return Command; }

    int32 Foresee(const ACharacter& Character, const FVector& InputDirection);

    void NoteKeys(const FVector2D& Keys, double Now);

    bool BeginStrike(const FPalmMeleeStrike& Spec, const ACharacter& Character);
    bool IsStriking() const { return StrikeClip != nullptr; }

    int32 StrikeContacts() const { return StrikeLanded; }

    float StrikeClock() const { return StrikeClip ? StrikeTime : -1.f; }
    float StrikeSeconds() const { return StrikeClip ? StrikeAge : -1.f; }

    void RiseFrom(TArray<FTransform>&& Pose, float Seconds) { RisePose = MoveTemp(Pose); RiseSeconds = Seconds; }

private:
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UAnimSequence>> Clips;
    UPROPERTY(Transient) TSubclassOf<UAnimInstance> DefaultClass;
    TMap<FName,float> Speeds;
    int32 PresetIndex = 0;
    FName Action;
    float ActionLeft = 0.f;
    enum class EGroundGait : uint8 { Idle, Walk, Jog, Sprint };
    EGroundGait Gait = EGroundGait::Idle;
    int32 Direction = 0;
    float PreviousSpeed = 0.f;
    bool bHadInput = false;
    float ReleaseGrace = 0.f;
    float ReleaseSpeed = 0.f;
    float PivotCooldown = 0.f;
    FVector PreviousInputDirection = FVector::ZeroVector;
    bool bFemale = false;

    int32 PlanIndex = MIN_int32;
    float JogFrom = 225.f;
    float SprintFrom = 530.f;
    float SprintBand = 1.f;
    int32 FootSupport = 0;
    bool bWasFalling = false;
    float PeakFallSpeed = 0.f;
    float MovingLandingDuration = .18f;
    FName TravelTransition;
    float TravelRemaining = 0.f;
    float TravelStartPhase = 0.f;
    float TravelRate = 1.f;

    bool bLeadCapable = false;
    int32 LeadSwitch = MIN_int32;
    TArray<FPalmLead> Leads;
    const FPalmLead* Lead = nullptr;
    float LeadTime = 0.f;
    float LeadStopAt = -1.f;
    float LeadOffset = 0.f;
    float LeadOffsetLeft = 0.f;
    float LeadCap = 0.f;
    float LeadCapUntil = 0.f;
    float LeadYawScale = 1.f;
    FVector LeadTarget = FVector::ZeroVector;
    bool bMirror = false;
    float LeadCost = -1.f;
    float LeadAsked = 0.f, LeadStalled = 0.f;
    FVector LeadPlace = FVector::ZeroVector;
    FPalmCapsuleCommand Command;
    bool bLeadAllowed = false;
    FVector Withheld = FVector::ZeroVector;

    double ServicedAt = -1.;
    FVector ServicedPlace = FVector::ZeroVector;
    bool Resumed(const USkeletalMeshComponent* Leader, float Dt);

    bool bLeadConfirmed = false, bLeadTapped = false;

    float StopHandedLeft = 0.f;
    bool bDropPlants = false;

    float LoopDivisor = 0.f, LoopLeast = 0.f, LoopMost = 0.f;
    bool bStandNow = false;
    bool bLeadStepNow = false;
    FVector LeadStepNow = FVector::ZeroVector;

    bool bFeetLoopNow = false, bFeetMoved = false, bFeetCut = false, bAimsNow = false, bArmedNow = false, bSaysNow = false;

    FVector2D SteadyKeys = FVector2D::ZeroVector, CandidateKeys = FVector2D::ZeroVector;
    double SteadyAt = -1000., CandidateSince = -1000.;
    float KeysTurn = 0.f;
    FName StopSlot(float AtSpeed) const;
    FName ReverseSlot() const;
    FName QuarterSlot() const;
    FName TurnStartSlot(float DesiredSpeed) const;
    bool BeginTurnInPlace(const ACharacter& Character, const FVector& Target, float Dt);
    bool UpdateLead(ACharacter& Character, bool bAllowed, bool bHasInput, bool bForwardInput, bool bFlip, bool bQuarter, const FVector& Intent,
        float Speed, float DesiredSpeed, float Dt);
    void BeginLead(const FPalmLead* Clip, float Time, bool bMirrored, float Speed, float Dt);
    void EndLead();
    const FPalmLead* FindLead(FName Slot) const;
    const FPalmLead* MatchLead(FName Slot, const ACharacter& Character, float Speed, float WantedYaw, float& OutTime, bool& bOutMirror, float& OutCost) const;

    UPROPERTY(Transient) TObjectPtr<UAnimSequence> StrikeClip;
    FPalmMeleeStrike Strike;
    float StrikeAge = 0.f;
    float StrikeTime = 0.f;
    int32 StrikePhase = 0;
    int32 StrikeLanded = 0;
    FVector StrikeCarry = FVector::ZeroVector;
    bool bStrikeNow = false;
    TArray<FTransform> RisePose;
    float RiseSeconds = 0.f;
    bool UpdateStrike(ACharacter& Character, bool bHasInput, float Dt, FPalmCapsuleCommand& Ask);
    void EndStrike() { StrikeClip = nullptr; StrikePhase = 0; StrikeCarry = FVector::ZeroVector; bStrikeNow = false; }

    void ResetTravel();
    void SyncPlan(USkeletalMeshComponent* Leader);
    void Apply(USkeletalMeshComponent* Leader, UAnimSequence* Sequence, bool bLoop, float Rate,
        bool bGait, float StartPhase, float BlendSeconds, float ExplicitSeconds = -1.f);
    UAnimSequence* UpdateTravel(bool bEligible, bool bHasInput, bool bForwardInput, bool bPivot, float Speed, float DesiredSpeed, float Dt);
};
