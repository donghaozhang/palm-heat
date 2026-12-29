#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PalmMotion.h"
#include "PalmBurstClock.h"
#include "PalmLobClock.h"
#include "PalmVolley.h"
#include "PalmIncoming.h"
#include "PalmStreetSight.h"
#include "PalmLoungeRest.h"
#include "GulfCharacter.generated.h"
class UCameraComponent;
class UCharacterMovementComponent;
class UAnimSequence;
class USkeletalMesh;
class USkeletalMeshComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class USceneComponent;
class APalmVehicle;
struct FKey;
struct FPalmWeaponWheel;
struct FPalmBeanGrip;
struct FPalmWheelView;

USTRUCT()
struct FGulfPreset
{
    GENERATED_BODY()
    UPROPERTY() FString Label;
    UPROPERTY() TSoftObjectPtr<USkeletalMesh> Asset;
};

UCLASS(Config=Game)
class GULFPROTOTYPE_API AGulfCharacter : public ACharacter
{
    GENERATED_BODY()
    friend struct FPalmWeaponFit;
    friend struct FPalmArmory;
    friend struct FPalmLoungeRest;
public:
    // Set only after the chosen entrance succeeds. Keep default help if
    // an optional vehicle is missing and the player starts at the beach.
    enum class EPalmFirstStop : uint8 { Beach, Garage, Window, Range, Exhibit };
    AGulfCharacter();
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& View) override;
    virtual void FaceRotation(FRotator View, float DeltaTime = 0.f) override;
    float ShotBloom() const;
    bool BarrelCovered() const;
    float ContactPulse() const;
    double GetLauncherFireTime() const { return LauncherFireTime; }
    double GetReloadEnds() const { return ReloadEnds; }
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* Source, AActor* Causer) override;
    virtual void Landed(const FHitResult& Hit) override;

    FString CurrentLabel() const;
    UFUNCTION(BlueprintPure) int32 GetPresetIndex() const { return PresetIndex; }
    UFUNCTION(BlueprintPure) int32 GetPresetCount() const { return Presets.Num(); }
    const FGulfPreset* GetConfiguredPreset(int32 Index) const { return Presets.IsValidIndex(Index) ? &Presets[Index] : nullptr; }
    UFUNCTION(BlueprintCallable) void NextPreset();
    UFUNCTION(BlueprintCallable) void PreviousPreset();
    static void SetupAnimationDriver(USkeletalMeshComponent* Leader);
    static void ConfigureGroundContact(UCharacterMovementComponent* Movement);
    static bool FitOutfit(USkeletalMeshComponent* Leader, USkeletalMeshComponent* Visible, const FGulfPreset& Preset);
    UFUNCTION(BlueprintPure) float GetHealth() const { return Health; }
    /** How strongly the rim of the picture shows the last blow, 1 to 0, and which way it came from (nothing: from no one side). */
    float HurtShown(FVector& From) const;
    void NoticeRound(const FVector& MuzzleAt, bool bContact);
    const FPalmIncoming& IncomingRounds() const { return Incoming; }
    UFUNCTION(BlueprintPure) float GetArmor() const { return Armor; }
    UFUNCTION(BlueprintPure) int32 GetCash() const { return Cash; }
    UFUNCTION(BlueprintPure) int32 GetWantedLevel() const { return WantedLevel; }
    UFUNCTION(BlueprintPure) bool IsSearching() const { return bSearching; }
    float GetEscapeLeft() const;        // seconds he still has to stay out of sight; below zero while he is seen or not wanted
    UFUNCTION(BlueprintPure) FVector GetLastKnownPosition() const { return LastKnownPosition; }
    // Monotone counters for optional challenges. A miss counts as firing,
    // a dry trigger does not. Arrest and death both end an escape attempt.
    uint32 GetRoundsFired() const { return RoundsFired; }
    uint32 GetRestarts() const { return RestartCount; }
    UFUNCTION(BlueprintPure) bool IsDead() const { return Health <= 0.f; }
    UFUNCTION(BlueprintPure) bool IsAiming() const { return bAiming; }
    bool IsReloading() const { return ReloadEnds > 0.; }
    UFUNCTION(BlueprintPure) bool IsFirstPerson() const { return bFirstPerson; }
    UFUNCTION(BlueprintPure) bool IsSwimmingNow() const { return bSwimming; }
    UFUNCTION(BlueprintPure) bool IsParachuteOpen() const { return bChute; }
    UFUNCTION(BlueprintCallable) void ArmParachute(FVector ExitVelocity);
    void OnVehicleExit();

    void BeginBoardWalk(APalmVehicle* Car);
    UFUNCTION(BlueprintPure) bool IsBoardWalking() const { return BoardCar.IsValid(); }

    bool IsAimHeld() const;
    UFUNCTION(BlueprintPure) bool IsWeaponWheelOpen() const { return bWheel || IsWheelOpen(); }
    UFUNCTION(BlueprintPure) FString GetWeaponLabel() const;
    UFUNCTION(BlueprintPure) int32 GetEquippedSlot() const { return bHolstered ? 0 : Slot + 1; }
    UFUNCTION(BlueprintPure) int32 GetAmmo() const { return Clips[Slot]; }
    UFUNCTION(BlueprintPure) int32 GetReserveAmmo() const { return Reserves[Slot]; }
    int32 GetRockets() const { return Clips[5] + Reserves[5]; }
    UFUNCTION(BlueprintPure) FString GetInteractionHint() const;
    const TCHAR* GetPrompt() const;
    EPalmFirstStop FirstStop() const { return Arrival; }
    bool InLoungeSeat() const { return LoungeRest.Active(); }
    UFUNCTION(BlueprintCallable) void ReportCrime(float Amount);

    UFUNCTION(BlueprintPure) FString GetWeaponWheelState() const;
    UFUNCTION(BlueprintPure) int32 GetGrenades() const { return Grenades; }
    void GrenadeAtWheel();
    bool IsGrenadeInHand() const { return bGrenadeHand; }
    double TossAge(double Now) const { return Lob.Age(Now); }
    bool IsBladeInHand() const { return bBlade; }
    bool CanYieldToPolice(double Now) const
    {
        return bHolstered && !bGrenadeHand && !bBlade && !IsBeanInHand() && !bFiring && !bAiming &&
            !bSwimming && !bChute && !IsDead() && Now - LastThreat >= 3.;
    }
    bool StrainingToMove() const
    {
        return bSprinting && !bAiming && !bWheel && !bSwimming && !bChute && !bBailout &&
            !IsBoardWalking() && GetLastMovementInputVector().SizeSquared2D()>.16;
    }
    void FrameArrest(const FVector& At,double Now) { StreetSight.Holding(At,Now); }
    void UseAnnexKey(const FKey& Key);
    uint32 BladeGrip() const { return bBlade ? GripSerial : 0; }
    FVector BladeTip() const;
    void PlayKnifeSwing(float Windup);
    float CurrentReloadSpan() const { return FPalmVolley::Reload(Slot); }
    float CurrentBloom() const;
    bool IsBeanInHand() const { return BeanGrip.IsValid(); }
    TSharedPtr<FPalmBeanGrip> HeldBunch() const { return BeanGrip; }
    void GetWheelView(FPalmWheelView& Out) const;
    void CloseWeaponWheel(const TCHAR* Why, bool bTake = false);
    void TickWeaponWheel();
    void WitnessedByPolice();
    void Arrest();
    void StarsGoDown();

    void WantedNowShot(int32 Least);
    void WantedNowSaid(const TCHAR* Weapon, int32 Was, float Had) const;
    void AddPickup(FName Item);
    void Earn(int32 Dollars) { Cash += Dollars; }
    /** The knees bend: he is off the ground in a moment. */
    bool IsAboutToJump() const { return JumpIn > 0.f; }
    void Feedback(const FString& Text, float Duration = 2.5f);
protected:
    virtual void BeginPlay() override;

    UFUNCTION() void AfterMovement(float DeltaSeconds, FVector OldLocation, FVector OldVelocity);
private:
    UPROPERTY(Transient) FPalmMotionDriver Motion;
    UPROPERTY(Config) TArray<FGulfPreset> Presets;
    UPROPERTY(Config) TSoftObjectPtr<USkeletalMesh> StartingAppearance;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> Outfit;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Arm;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Equipment;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewGrip;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewSupport;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> ViewCarrier;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Canopy;
    UPROPERTY() TMap<int32,TObjectPtr<UAnimSequence>> EquipmentPoses;
    UAnimSequence* ReloadClip(bool bPistol);

    int32 PresetIndex = INDEX_NONE, Slot = 0, Cash = 120, WantedLevel = 0, Grenades = 3;
    int32 SpeedPlan = MIN_int32;

    bool bCommanded = false;
    float SavedGroundFriction = 0.f, SavedBrakingFriction = 0.f, SavedBraking = 0.f;
    float PendingYaw = 0.f;
    void ApplyMotionCommand();
    void ReleaseMotionCommand();
    void ForeseeMotion();
    int32 Clips[PalmArmory::Guns] = {12,6,24,30,5,1,8,21,2,60,15};
    int32 Reserves[PalmArmory::Guns] = {72,30,120,120,30,5,32,84,24,120,60};
    float Health = 100.f, Armor = 0.f, Heat = 0.f;
    FVector LastKnownPosition = FVector::ZeroVector;
    double SeenAt = -1000., NextFire = 0., ReloadEnds = 0., DeathEnds = 0., HintEnds = 0.;
    FPalmBurstClock BurstClock;
    FPalmLobClock Lob;
    FPalmVolley Volley;
    FPalmStreetSight StreetSight;
    FPalmLoungeRest LoungeRest;
    EPalmFirstStop Arrival = EPalmFirstStop::Beach;
    FPalmIncoming Incoming;
    uint32 RoundsFired = 0, RestartCount = 0;
    double ShotAt = -1., ConfirmedAt = -10.;
    double LastThreat = -10.;
    int32 ConfirmedSlot = INDEX_NONE;
    int32 ShotSlot = -1;
    double LauncherFireTime = -1.;
    double NextInteractAt = 0.;
    double WantsCarUntil = 0., NextDoorTry = 0.;    // F was pressed at a car while somebody stood where he has to
    TWeakObjectPtr<APalmVehicle> WantsCar;          // that car, and no other
    bool Board(APalmVehicle& Car);
    void WaitForDoor();

    TWeakObjectPtr<APalmVehicle> BoardCar;
    FVector BoardInput = FVector::ZeroVector;
    FVector2D BoardHeld = FVector2D::ZeroVector;
    FVector2D BoardUpSince = FVector2D(-1., -1.);
    int32 BoardPace = 0;
    double HipUntil = 0.;                       // he shot without aiming: until then he keeps facing what he shoots at
    bool bHipFire = false, bTurnsToView = false;
    uint8 ShotWaits = 0;                        // for his back to have turned: 1 a bullet, 2 a grenade
    bool FacesShot();
    double HurtAt = -10., MoanAt = -10.;        // the last blow he took, and the last time he was heard about one
    float HurtDeep = 0.f;
    float JumpIn = 0.f;                         // seconds until he leaves the ground
    int32 JumpAsks = 0;                         // so many frames he still asks for it: the key may be let go in the very frame
    FVector HurtFrom = FVector::ZeroVector;
    void Wince(float Applied, const AActor* Causer);
    bool bBoardAimHeld = false;
    double BoardAimUpSince = -1.;
    double AimPressedAt = -1.;
    void UpdateBoardWalk(float Dt);
    void EndBoardWalk(const TCHAR* Why);
    bool BoardWalkKey(float Value, double& Held, double& UpSince);
    int32 LostLevel = 0;            // so many stars he had when they lost sight of him
    bool bSearching = false, bFirstPerson = false, bAiming = false, bSprinting = false, bWalking = false;
    bool bHolsterKeyDown = false;
    bool bHolstered = true, bFiring = false, bWheel = false, bSwimming = false, bChute = false;
    FTimerHandle ShotTail, ShellDrop, MagDrop;
    void SoundLater(FTimerHandle& When, FName Name, float Volume, float Delay);
    bool bBailout = false;
    float BailoutTime = 0.f, OpeningTime = 0.f, GlideForward = 0.f, GlideTurn = 0.f;
    float AimView = 0.f;                        // 0 = the camera as it walks behind him, 1 = as it looks past his shoulder
    FString Hint;
    mutable const TCHAR* Prompt = TEXT("");
    mutable double NextPromptAt = 0.;
    bool ApplyPreset(int32 Index);
    void CyclePreset(int32 Direction);
    void MoveForward(float Value);
    void MoveRight(float Value);
    void Turn(float Value);
    void LookUp(float Value);
    void StartSprint(); void EndSprint(); void StartWalk(); void EndWalk(); void ToggleCrouch();
    void PlayerJump(); void BeginAim(); void EndAim(); void ReleaseAim(); void ToggleCamera(); void UpdateView(); void EaseAim(float Dt); void PlaceCamera(); void UpdateSpeed();
    // One wallet and one inventory for purchases, pickups, the weapon wheel and combat.
    unsigned OwnedArms = PalmArmory::All | PalmArmory::BladeBit;
    bool bBlade = false, bAnnex = false;
    void ToggleBlade();
    uint32 GripSerial = 0;
    double BladeStart = -10.;
    float BladeBeat = .17f;
    void StowBlade();
    void BladeView(double Now);
    TSharedPtr<FPalmBeanGrip> BeanGrip;
    void ToggleBean();
    void StowHandTools();
    int32 ShopRow = INDEX_NONE;
    double ReceiptUntil = 0.;
    FString Receipt;
    bool bStarterPending = false;
    void PurchaseStock();
    void Interact(); void Greet(); void Taunt(); void Melee(); void ThrowGrenade();
    void TickToss(double Now); void DropToss();
    void StartFire(); void EndFire(); void FireOnce(); void Reload(); void Holster(); void ReleaseHolsterKey();
    void WheelOn(); void WheelOff(); void NextWeapon(); void PreviousWeapon(); void SelectSlot(int32 Index);

    TSharedPtr<FPalmWeaponWheel> Wheel;
    bool bGrenadeHand = false, bWheelGrade = false;
    void WheelOnSecond(); void WheelOffSecond(); void OpenWheel(bool Annex = false); void WheelKeyUp(); void DigitKey(int32 Index);
    void TakeFromWheel(int32 Sector); void GradeOff();
    int32 InHandSector() const; bool IsWheelOpen() const; bool CanHoldWheel() const;
    bool LauncherLine(FVector& From, FVector& Way, FVector& Aim, bool& bFromView, TArray<AActor*>* Through = nullptr) const;
    void CallRange();
    void FitFirstPerson();
    void RefitEquipment(); void UpdateWater(); void Respawn(bool bAtPolice);
    void UpdateEquipmentPose(float Dt);
    void OpenParachute(); void CloseParachute(); void UpdateParachute(float Dt);
    float Clearance() const;
};
