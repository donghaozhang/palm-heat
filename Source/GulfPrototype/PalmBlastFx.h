#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmBlastFx.generated.h"

class AGulfCharacter;
class UFXSystemComponent;
class UMaterialParameterCollection;
class UParticleSystem;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UPointLightComponent;
class FObjectProperty;

USTRUCT()
struct FPalmBlastFxPiece
{
    GENERATED_BODY()

    UPROPERTY() FName Effect;
    UPROPERTY() FString System;
    UPROPERTY() float Scale = 1.f;
    UPROPERTY() FVector Offset = FVector::ZeroVector;
    UPROPERTY() FRotator Turn = FRotator::ZeroRotator;
    UPROPERTY() float Delay = 0.f;
    UPROPERTY() float Speed = 1.f;
    UPROPERTY() float StopAfter = 0.f;
    UPROPERTY() float Every = 0.f;
    UPROPERTY() bool bUpright = false;
    UPROPERTY() bool bOnGround = false;
    UPROPERTY() FString Only;
    UPROPERTY() FString Off;
    UPROPERTY() float From = 0.f;
    UPROPERTY() float Grow = 0.f;
    UPROPERTY() float GrowFrom = .3f;
    UPROPERTY() float Vary = 0.f;
};

USTRUCT()
struct FPalmBlastFxLight
{
    GENERATED_BODY()
    UPROPERTY() FName Effect;
    UPROPERTY() FLinearColor Color = FLinearColor(1.f, .56f, .22f);
    UPROPERTY() float Day = 0.f;
    UPROPERTY() float Night = 0.f;
    UPROPERTY() float Sunset = 0.f;
    UPROPERTY() float Radius = 1500.f;
    UPROPERTY() float Source = 30.f;
    UPROPERTY() float Rise = .03f;
    UPROPERTY() float Hold = .04f;
    UPROPERTY() float Fall = .30f;
    UPROPERTY() FVector Offset = FVector::ZeroVector;

    UPROPERTY() FVector Back = FVector::ZeroVector;
    UPROPERTY() FVector Lift = FVector::ZeroVector;
};

USTRUCT()
struct FPalmBlastFxGlint
{
    GENERATED_BODY()
    UPROPERTY() FName Effect;
    UPROPERTY() FString Mesh = TEXT("/Engine/BasicShapes/Plane.Plane");
    UPROPERTY() FString Material;
    UPROPERTY() float Size = 50.f;
    UPROPERTY() FVector Offset = FVector::ZeroVector;
    UPROPERTY() bool bFaceCamera = true;
    UPROPERTY() FName Scalar;
    UPROPERTY() float Day = 1.f;
    UPROPERTY() float Night = 1.f;
    UPROPERTY() float Sunset = 0.f;
    UPROPERTY() FName Scalar2;
    UPROPERTY() float Value2 = 0.f;
    UPROPERTY() float Rise = 0.f;
    UPROPERTY() float Hold = 0.f;
    UPROPERTY() float Fall = .1f;
};

USTRUCT()
struct FPalmBlastFxGlow
{
    GENERATED_BODY()
    UPROPERTY() FString Material;
    UPROPERTY() FName Parameter;
    UPROPERTY() float Day = 1.f;
    UPROPERTY() float Night = 1.f;
};

UCLASS(Config=PalmBlastFx)
class UPalmBlastFxSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) TArray<FPalmBlastFxPiece> Pieces;
    UPROPERTY(Config) TArray<FPalmBlastFxLight> Lights;
    UPROPERTY(Config) TArray<FPalmBlastFxGlow> Glows;
    UPROPERTY(Config) TArray<FPalmBlastFxGlint> Glints;

    UPROPERTY(Config) float BurstLife = 7.f;
    UPROPERTY(Config) float ShotLife = 2.5f;

    UPROPERTY(Config) float TrailLinger = 2.5f;

    UPROPERTY(Config) int32 TrailMax = 160;

    UPROPERTY(Config) FString Collection = TEXT("/Game/PalmHeat/BlastFx/MPC_PalmBlastFx.MPC_PalmBlastFx");
    UPROPERTY(Config) FString CopyFolder = TEXT("/Game/PalmHeat/BlastFx/Materials");
    UPROPERTY(Config) float FireGainDay = 12.f;
    UPROPERTY(Config) float FireGainSunset = 1.f;
    UPROPERTY(Config) float FireGainNight = .08f;
    /** Of what the pack gives its sparks. In full they are a hundred times as bright as the flame, and the bloom makes white balls of them. */
    UPROPERTY(Config) float SparkGain = .012f;
    UPROPERTY(Config) float SmokeGlowDay = 40.f;
    UPROPERTY(Config) float SmokeGlowSunset = 0.f;
    UPROPERTY(Config) float SmokeGlowNight = 0.f;

    UPROPERTY(Config) float BurstBack = 90.f;

    UPROPERTY(Config) FVector ShotFire = FVector(1., 1., 1.);
    UPROPERTY(Config) FVector FlightFire = FVector(1., 1., 1.);
    UPROPERTY(Config) FVector BurstFire = FVector(1., 1., 1.);

    UPROPERTY(Config) FVector ShotSmoke = FVector(1., 1., 1.);
    UPROPERTY(Config) FVector FlightSmoke = FVector(1., 1., 1.);
    UPROPERTY(Config) FVector BurstSmoke = FVector(1., 1., 1.);
    UPROPERTY(Config) float ShadeShare = .3f;

    UPROPERTY(Config) float ShotShow = 1.f;
    UPROPERTY(Config) float BackShow = 1.f;
    UPROPERTY(Config) float FlightShow = 1.f;
    UPROPERTY(Config) float BurstShow = 1.f;

    UPROPERTY(Config) float SmokeLo = .055f;
    UPROPERTY(Config) float SmokeHi = .20f;
    // Nothing lights the smoke after dark but the street: the share of the two numbers above that is left at sunset and at night.
    UPROPERTY(Config) float SmokeDusk = 1.f;
    UPROPERTY(Config) float SmokeDark = 1.f;
    // On a map that gives the blasts one share of day for all its hours: the same share while the sun is up there. 0 = as above.
    UPROPERTY(Config) float SmokeMapDay = 0.f;

    UPROPERTY(Config) float SmokeGreen = .86f;
    UPROPERTY(Config) float SmokeBlue = .70f;

    UPROPERTY(Config) float WarmScale = .001f;

    UPROPERTY(Config) FString StateName;

    UPROPERTY(Config) float BackShare = .35f;

    UPROPERTY(Config) float NearDist = 0.f;
    UPROPERTY(Config) FVector NearFire = FVector(1., 1., 1.);

    UPROPERTY(Config) float LightFar = 0.f;
    UPROPERTY(Config) FVector NearLight = FVector(1., 1., 1.);

    UPROPERTY(Config) float GlintFar = 0.f;
    UPROPERTY(Config) float GlintNear = .25f;
};

UCLASS(NotPlaceable, Transient)
class APalmBlastFxActor : public AActor
{
    GENERATED_BODY()
public:
    APalmBlastFxActor();
    virtual void Tick(float DeltaSeconds) override;
    void Begin(FName InEffect, const TArray<FName>& Effects, float InLife, AActor* InFollow, const FVector& InForward, float InGroundDrop = -1.f);

    int32 BeginWarm(float InLife);

    void RocketEnded(const AActor* Rocket, const FVector& At);

    FVector LightBack = FVector::ZeroVector;
    float LightBackMax = 0.f;

    bool bNearCamera = false;

    float CameraAway = -1.f;
private:
    struct FPending { int32 Piece = 0; FName Effect; };
    struct FLit { TWeakObjectPtr<UPointLightComponent> Light; float Peak = 0.f, Rise = 0.f, Hold = 0.f, Fall = 0.f; bool bRide = false; };
    struct FTimed { TWeakObjectPtr<UFXSystemComponent> System; float StopAt = 0.f; };
    struct FFirst { TWeakObjectPtr<class UParticleSystemComponent> System; float Speed = 1.f; uint64 Frame = 0; };
    TArray<FFirst> FirstStep;
    struct FFire
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        float Gain;
    };
    struct FPlume
    {
        TWeakObjectPtr<class UParticleSystemComponent> Particle;
        float Born;
        bool bSmoke;
    };
    TMap<UMaterialInstanceDynamic*, FFire> Flames;
    TArray<FPlume> Plumes;
    bool bBrightBurst = false;
    UMaterialInterface* FlameMaterial(UMaterialInterface* Source);
    void ShapeBurst(const FPalmBlastFxPiece& Piece, class UParticleSystemComponent& Particle);
    void FadeBurst();
    /** The film of the fireball turns black when its fire is out, and then hangs in front of everything for another second. Where UPalmPuffs makes the
        smoke, the film thins out as soon as it has burnt. */
    struct FVeil
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Skin;
        TWeakObjectPtr<class UParticleSystemComponent> Film;
        float Show;
    };
    TArray<FVeil> Veils;
    UMaterialInterface* Veil(UMaterialInterface* Source, class UParticleSystemComponent& Film);
    void ThinFilm();
    struct FGlinting { TWeakObjectPtr<class UStaticMeshComponent> Mesh; float Size = 0.f, Rise = 0.f, Hold = 0.f, Fall = 0.f; bool bFace = true, bRide = false; FVector Up = FMath::VRand(); };
    TArray<FGlinting> Glinting;
    TArray<TWeakObjectPtr<class UParticleSystemComponent>> Loose;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UFXSystemComponent* Start(const FPalmBlastFxPiece& Piece, const FTransform& Frame, bool bAttach, int32 WearFrom = INDEX_NONE, int32 OnlyEmitter = INDEX_NONE);
    void EndRide();
    void LayTrail(const FVector& Now);
    UPROPERTY() TObjectPtr<USceneComponent> Root;
    TArray<FPending> Pending;
    TArray<FLit> Lit;
    TArray<FTimed> Timed;
    TArray<int32> TrailPieces;
    TArray<float> TrailDue;
    TWeakObjectPtr<AActor> Follow;
    FVector Forward = FVector::ForwardVector;
    FVector LastAt = FVector::ZeroVector;
    FName Effect;
    float Age = 0.f, Life = 5.f, EndedAt = -1.f, GroundDrop = -1.f, Flown = 0.f;
    int32 TrailMade = 0;
    FRandomStream Chance;
    int32 Kind = 2, Level = 4;
    bool bRiding = false;
};

UCLASS()
class UPalmBlastFx : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    static bool Enabled(const UObject* WorldContext);

    static void Launched(AActor* Projectile, AActor* Hero, const FVector& Location, const FVector& Direction, bool bLob);

    static void Burst(AActor* Projectile, bool bLob);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx", meta=(WorldContext="WorldContext"))
    static FString Status(UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx")
    static FString Describe(const FString& SystemPath);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx")
    static FString DescribeMaterial(const FString& MaterialPath);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx")
    static FString DescribeCascade(const FString& SystemPath);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx", meta=(WorldContext="WorldContext"))
    static FString TestTrace(UObject* WorldContext, FVector From, FVector To);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx", meta=(WorldContext="WorldContext"))
    static void TestView(UObject* WorldContext, FVector Location, FRotator Rotation, float Fov);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx", meta=(WorldContext="WorldContext"))
    static int32 TestGlow(UObject* WorldContext, const FString& MaterialName, FName Parameter, float DayFactor, float NightFactor);

    UFUNCTION(BlueprintCallable, Category="PalmBlastFx", meta=(WorldContext="WorldContext"))
    static void TestGain(UObject* WorldContext, float Fire, float Smoke);

    UNiagaraSystem* System(const FString& Path) const;
    UParticleSystem* Cascade(const FString& Path) const;

    const TArray<UMaterialInterface*>* EmitterCopies(const UParticleSystem* Template) const { return Worn.Find(Template); }

    UMaterialInterface* Dress(UMaterialInterface* Base, int32 Kind, int32 Level);

    int32 PlaceLevel(const FVector& At);

    const TArray<int32>* LitEmitters(const UParticleSystem* Template) const { return LitOf.Find(Template); }

    int32 DonorEmitter(const UParticleSystem* Template) const { const int32* Found = Donor.Find(Template); return Found ? *Found : INDEX_NONE; }
    UObject* Asset(const FString& Path) const { return Assets.FindRef(Path); }
    float DayShare() const { return Day; }
    static float Candelas(float DayPeak, float NightPeak, float DayShare);
    static float LightPeak(const FPalmBlastFxLight& Row, float DayShare);
    int32 Shots = 0, Flights = 0, Bursts = 0, TrailInstances = 0;
private:
    void Load();
    void MeasureDay();
    void WarmUp();
    void ApplyKind(int32 Index);
    struct FDressed { int32 Kind = 2, Level = 4; bool bSpark = false; };
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> KindCopies;
    TArray<FDressed> KindOf;
    TMap<FString, int32> KindIndex;
    TMap<const UParticleSystem*, TArray<int32>> LitOf;
    TMap<const UParticleSystem*, int32> Donor;
    struct FPutBack { TWeakObjectPtr<UObject> Renderer; FObjectProperty* Slot = nullptr; TWeakObjectPtr<UMaterialInterface> Original; };
    TArray<FPutBack> PutBack;
    TArray<TPair<TWeakObjectPtr<class UTexture>, bool>> KeptPictures;
    float KindFire[6] = {1.f, 1.f, 1.f, 0.f, 1.f, 1.f}, KindSmoke[6] = {1.f, 1.f, 1.f, 0.f, 1.f, 1.f}, KindShow[6] = {1.f, 1.f, 1.f, 0.f, 1.f, 1.f};
    int32 LastLevel = 4;
    UPROPERTY() TMap<FString, TObjectPtr<UNiagaraSystem>> Systems;
    UPROPERTY() TMap<FString, TObjectPtr<UMaterialInstanceDynamic>> GlowCopies;
    UPROPERTY() TMap<FString, TObjectPtr<UObject>> Assets;
    UPROPERTY() TMap<FString, TObjectPtr<UParticleSystem>> Cascades;
    UPROPERTY() TMap<FString, TObjectPtr<UMaterialInstanceDynamic>> EmissiveCopies;
    UPROPERTY() TObjectPtr<UMaterialParameterCollection> Gains;
    TMap<const UParticleSystem*, TArray<UMaterialInterface*>> Worn;
    float TestFire = -1.f, TestSmoke = -1.f, FireNow = 1.f, SmokeNow = 0.f;
    int32 Have = 0;
    TWeakObjectPtr<class UDirectionalLightComponent> Sun;
    TWeakObjectPtr<AActor> TestCamera;
    float Day = 1.f;
    float DayApplied = -1.f;
    bool bMapSunApplied = false;
    int32 Missing = 0;
    bool bBegun = false;
    bool bLoaded = false;
    int32 Warmed = 0;
};
