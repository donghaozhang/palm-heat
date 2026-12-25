#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraModifier.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmImpactFeedback.generated.h"

class APlayerCameraManager;
class UDecalComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;

enum class EPalmDebrisSurface : uint8 { Metal, Timber, Glass, Masonry, Plastic };
enum class EPalmGround : uint8 { Concrete, Asphalt, Sand, Grass, Wood, Metal, Glass, Soft, Water, Flesh, None };

UCLASS(Transient, NotBlueprintable)
class UPalmCrashCameraModifier : public UCameraModifier
{
    GENERATED_BODY()
public:
    void Impulse(FVector CameraNormal, float Strength);
    static void Jolt(APlayerCameraManager& Cam, const FVector& Normal, float Strength);
    virtual bool ModifyCamera(float DeltaTime, FMinimalViewInfo& POV) override;
private:
    float Age = 1.f;
    float Pitch = 0.f;
    float Roll = 0.f;
};

UCLASS(Transient, NotBlueprintable)
class APalmImpactFragments : public AActor
{
    GENERATED_BODY()
public:
    APalmImpactFragments();
    void Launch(UStaticMesh* Shape, UMaterialInterface* Surface, EPalmDebrisSurface Kind,
                const FVector& Normal, float Speed, int32 Seed, bool bBullet = false);
    virtual void Tick(float DeltaTime) override;
private:
    struct FChip
    {
        FVector Offset, Velocity, Axis, Scale;
        FQuat Rotation;
        float Spin = 0.f;
        float Life = 0.f;
        bool bSettled = false;
    };
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Meshes;
    TArray<FChip> Chips;
    TArray<FTransform> Transforms;
    float FloorZ = -500.f;
    float Age = 0.f;
};

UCLASS()
class UPalmImpactFeedback : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    /** On: what the car ran into, for the sound of that. */
    void CarImpact(const FVector& Where, const FVector& Normal, float NormalSpeed, float SlideSpeed,
                   bool bGlassBroke, AController* Driver, const FHitResult* On = nullptr);
    /** Something of the street is knocked over or bursts. Body: the thing itself; if its material tells what it is made of, that counts and not Surface. */
    void PropBreak(const FVector& Where, const FVector& Normal, float Speed, EPalmDebrisSurface Surface, const UPrimitiveComponent* Body = nullptr);

    /** Where a bullet ends: the sound of what it struck and what it knocks out of it. Struck = nullptr: nothing, but the sea may still have it. */
    EPalmGround Bullet(const FVector& From, const FVector& Way, const FHitResult* Struck, bool bHeard);

    /** The camera near an explosion jolts, and what it went off on stays burnt and broken. On = nullptr: whatever lies below it. */
    void Blast(const FVector& Where, const FHitResult* On = nullptr);

    /** What was hit, told by the names of its materials: the city's meshes carry no physical surfaces. */
    static EPalmGround GroundOf(const FHitResult& Hit);
    /** palm.CrashSound: a crash is made of layers, and a scrape is a sound that goes on. */
    static bool Layered(const UObject* World);
private:
    UPROPERTY() TObjectPtr<UStaticMesh> ChipShape;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Surfaces;
    TArray<TWeakObjectPtr<APalmImpactFragments>> Bursts, Splinters;        // of crashes, of bullets: a burst of fire must not use up the chips of a crash
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Soot;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BrokenRoad;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BrokenWall;
    TArray<TWeakObjectPtr<UDecalComponent>> Marks;
    uint32 Variation = 0;
    uint64 PropFrame = 0;
    double HeardAt = -10.;              // the last crash that was heard: where and how hard
    FVector HeardWhere = FVector::ZeroVector;
    float HeardHard = 0.f;
    bool bOn = false;

    void Fragments(const FVector& Where, const FVector& Normal, float Speed, EPalmDebrisSurface Surface, bool bBullet = false);
    void Crash(const FVector& Where, float Hard, float Slide, float Pitch, const FHitResult* On);
    void Mark(UMaterialInterface* With, const FHitResult& On, float HalfSize, int32 Order);
};
