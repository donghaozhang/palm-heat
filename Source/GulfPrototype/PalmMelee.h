#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "PalmRagdoll.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMelee.generated.h"

class AGulfCharacter;
class APalmPed;
class AActor;
class UAnimSequence;
class UPhysicsAsset;
struct FDamageEvent;
struct FHitResult;
struct FPalmMotionDriver;
struct FPalmBeanGrip;

struct FPalmMelee
{
    static bool Enabled();
    static void Swing(AGulfCharacter& Hero, FPalmMotionDriver& Motion);

    static int32 RagdollMode();
    /** Whether the player could see a body that lies there, give or take a turn of his head. */
    static bool Seen(const AActor& Body, const FVector& Where);

    /** How a blow that kills throws a body. Thrown: the speed it gives all of him, Chest: still more for his upper half. */
    static void Blow(const AActor& Body, float Damage, const FDamageEvent& Event, const AActor* Causer, FVector& Thrown, FVector& Chest);

    /** He drops as a limp body and the camera goes down with him. False: he cannot, tilt him. */
    static bool HeroDown(AGulfCharacter& Hero, float Damage, const FDamageEvent& Event, const AActor* Causer);
    static void HeroUp(AGulfCharacter& Hero, FPalmMotionDriver& Motion);
    static void HeroHurt(AGulfCharacter& Hero, FPalmMotionDriver& Motion, float Applied, AActor* Causer);
};

USTRUCT()
struct FPalmMeleeClip
{
    GENERATED_BODY()
    UPROPERTY() TSoftObjectPtr<UAnimSequence> Clip;
    UPROPERTY() float From = 0.f;
    UPROPERTY() float Contact = -1.f;
    UPROPERTY() float End = -1.f;
    UPROPERTY() float Step = -1.f;
};

UCLASS(Config=PalmMelee)
class UPalmMeleeSettings : public UObject
{
    GENERATED_BODY()
public:

    UPROPERTY(Config) int32 MeleeDefault = 0;
    UPROPERTY(Config) int32 RagdollDefault = 1;

    UPROPERTY(Config) float Damage = 24.f;
    UPROPERTY(Config) float Range = 135.f;
    UPROPERTY(Config) float Radius = 38.f;
    UPROPERTY(Config) float ChestHeight = 35.f;
    UPROPERTY(Config) float ChestBack = 10.f;
    UPROPERTY(Config) float Cooldown = .6f;
    UPROPERTY(Config) float ComboSeconds = 1.5f;
    UPROPERTY(Config) TArray<FPalmMeleeClip> Punches;

    UPROPERTY(Config) float WindupSeconds = .24f;
    UPROPERTY(Config) float HoldSeconds = .09f;
    UPROPERTY(Config) float RecoverRate = 1.f;

    UPROPERTY(Config) float ForwardSeconds = 0.f;
    UPROPERTY(Config) float BackSeconds = 0.f;

    UPROPERTY(Config) float ContactGap = 10.f;
    UPROPERTY(Config) float FreeSeconds = .12f;
    UPROPERTY(Config) float BlendSeconds = .07f;
    UPROPERTY(Config) float StepScale = 1.f;
    UPROPERTY(Config) float CarrySeconds = .18f;

    UPROPERTY(Config) float SwingVolume = .7f;
    UPROPERTY(Config) float HitVolume = .9f;
    UPROPERTY(Config) float PitchLow = .92f;
    UPROPERTY(Config) float PitchHigh = 1.08f;
    UPROPERTY(Config) float JoltDegrees = .35f;
    UPROPERTY(Config) float JoltSeconds = .12f;
    UPROPERTY(Config) float BodyFallVolume = .7f;

    UPROPERTY(Config) float StaggerSpeed = 195.f;
    UPROPERTY(Config) float StaggerSeconds = .7f;
    UPROPERTY(Config) float StaggerTurn = 900.f;

    UPROPERTY(Config) float DownUnder = 30.f;
    UPROPERTY(Config) float KnockSpeed = 170.f;
    UPROPERTY(Config) float KnockUp = 50.f;
    UPROPERTY(Config) float KnockChest = 190.f;
    UPROPERTY(Config) float LieSeconds = 3.f;
    UPROPERTY(Config) float DownSeconds = 25.f;
    UPROPERTY(Config) int32 RiseUnseenOnly = 1;
    UPROPERTY(Config) float UnseenSeconds = .6f;
    UPROPERTY(Config) float UnseenBeyond = 12000.f;
    UPROPERTY(Config) float RiseSeconds = 1.1f;
    UPROPERTY(Config) int32 LimpMost = 6;
    UPROPERTY(Config) float RestCm = 6.f;
    UPROPERTY(Config) float RestSeconds = .6f;
    UPROPERTY(Config) float SimSecondsMost = 5.f;
};

UCLASS(Transient, NotBlueprintable)
class UPalmMeleeJolt : public UCameraModifier
{
    GENERATED_BODY()
public:
    /** Kicks the view of a player's own camera; nothing for anybody else. Degrees: down, below zero up. Side: -1 to 1, a little to the left or right as well. */
    static void Shake(AController* Who, float Degrees, float Seconds, float Side);
    void Kick(float Degrees, float Seconds, float Side);
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;
private:
    float Age = 1.f, Length = .12f, Pitch = 0.f, Yaw = 0.f;
};

UCLASS()
class UPalmMeleeWorld : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override { return bWaiting || HeroBody.IsLimp(); }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    void Swing(AGulfCharacter& Hero, FPalmMotionDriver& Motion);
    bool Drop(AGulfCharacter& Hero, const FVector& Thrown, const FVector& Chest);
    void Lift(AGulfCharacter& Hero, FPalmMotionDriver& Motion);

    UFUNCTION(BlueprintCallable, Category="Palm Heat|Melee", meta=(WorldContext="WorldContext"))
    static FString Describe(const UObject* WorldContext);
private:
    struct FPunch
    {
        float From = 0.f, Contact = 0.f, End = 0.f, Step = 1.f;
        float Reach = 0.f;
        float StepIn = 0.f;
        bool bRightHand = false;
    };
    UPROPERTY(Transient) TArray<TObjectPtr<UAnimSequence>> Clips;
    UPROPERTY(Transient) TObjectPtr<UPhysicsAsset> Limbs;           // read before the first one falls
    TArray<FPunch> Punches;
    bool bLoaded = false;
    FPalmRagdoll HeroBody;
    TWeakObjectPtr<AGulfCharacter> Fallen;
    float FellHipsZ = 0.f;
    bool bThud = false;
    void Lie(float DeltaTime);
    TWeakObjectPtr<AGulfCharacter> Striker;
    FPalmMotionDriver* StrikerMotion = nullptr;
    bool bWaiting = false;
    bool bBeanStrike = false;
    uint32 BladeSerial = 0;
    TWeakPtr<FPalmBeanGrip> PendingBunch;
    int32 SeenContacts = 0, Combo = 0;
    double NextSwingAt = 0., LastSwingAt = -1000.;
    int32 Swings = 0, Contacts = 0, Hits = 0, Misses = 0, Blocked = 0, Props = 0;
    void Load();
    void Land(AGulfCharacter& Hero);

    APalmPed* Sweep(AGulfCharacter& Hero, float Range, FHitResult& WalkerHit, FHitResult& ThingHit, bool& bThing, float& Angle, float& Apart) const;
};
