#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmPackBlock.h"
#include "PalmMapBeachLot.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

UCLASS(Config=PalmMapBeachLot)
class UPalmMapBeachLotSettings : public UObject
{
    GENERATED_BODY()
public:
    UPalmMapBeachLotSettings();

    UPROPERTY(Config) FString MapKey;

    UPROPERTY(Config) bool bOn;

    UPROPERTY(Config) FVector2D LotMin;
    UPROPERTY(Config) FVector2D LotMax;

    UPROPERTY(Config) FVector Origin;

    UPROPERTY(Config) float Yaw;

    UPROPERTY(Config) bool bFloorOnGround;

    UPROPERTY(Config) TArray<FPalmBlockRoad> Roadways;

    UPROPERTY(Config) FVector WarmAt;

    UPROPERTY(Config) FVector2D HideMin;
    UPROPERTY(Config) FVector2D HideMax;

    UPROPERTY(Config) float HideMaxExtent;

    UPROPERTY(Config) float HideAgainSeconds;

    UPROPERTY(Config) bool bGrassOut;
    UPROPERTY(Config) float GrassMargin;

    UPROPERTY(Config) bool bPodium;

    UPROPERTY(Config) float PodiumZ;
    UPROPERTY(Config) float PodiumOver;

    UPROPERTY(Config) float FloorOver;

    UPROPERTY(Config) float PodiumTile;

    UPROPERTY(Config) float PodiumDown;

    UPROPERTY(Config) float StepRise;
    UPROPERTY(Config) float StepGoing;

    UPROPERTY(Config) float StreetInset;

    UPROPERTY(Config) bool bPathSteps;
    UPROPERTY(Config) float PathMinWidth;
    UPROPERTY(Config) float PathWiden;

    UPROPERTY(Config) FName PodiumRole;
    UPROPERTY(Config) FName StepRole;
    UPROPERTY(Config) bool bPodiumShadows;

    UPROPERTY(Config) float CardGlow;

    UPROPERTY(Config) float CardGlowNight;

    UPROPERTY(Config) TArray<FVector2D> Keep;
    UPROPERTY(Config) float KeepRadius;

    UPROPERTY(Config) int32 CalmTicks;

    UPROPERTY(Config) float MaxWaitSeconds;
};

UCLASS()
class GULFPROTOTYPE_API UPalmMapBeachLot : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void PostInitialize() override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual TStatId GetStatId() const override;

    static bool Is(const UObject* WorldContext);

    static bool Ready(const UObject* WorldContext);

    static bool Clip();

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Status(const UObject* WorldContext);

private:
    void Lay(UWorld& World, const TCHAR* Why);
    int32 HideActors(UWorld& World);
    int32 HideInstances(UWorld& World);
    void ReadGround(UWorld& World);
    void LayPodium(UWorld& World);
    void WriteBlockSettings();
    void TendCards(UWorld& World);

    struct FPathMeet
    {
        int32 Side = 0;
        double From = 0., To = 0., Z = 0.;
    };
    TArray<FPathMeet> PathMeets;
    int32 PathSteps = 0;

    struct FCardGlow
    {
        FLinearColor Was = FLinearColor::Black;
        float Applied = 1.f;
        bool bRead = false;
    };
    TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, FCardGlow> Cards;

    UPROPERTY(Transient) TObjectPtr<AActor> Podium;
    TSet<TWeakObjectPtr<AActor>> Gone;
    TMap<FString, int32> GoneKinds;
    bool bBegun = false, bOwnLot = false, bLaid = false, bGrassBox = false, bSaidOff = false;
    int32 Calm = 0, LastLevels = -1, Ticks = 0, Passes = 0;
    int32 HiddenActors = 0, HiddenLights = 0, HiddenDecals = 0, RemovedInstances = 0, InstanceGroups = 0;
    int32 KeptActors = 0, KeptLights = 0;
    FString KeptNames;
    float LastWant = -2.f;
    int32 GroundPoints = 0, GroundOther = 0, PodiumTiles = 0, Steps = 0, LevelsAtLay = 0;
    double Began = 0., LaidAt = -1., LastLook = 0., LayMs = 0.;
    double TickedAt = -1., Waited = 0.;         // seconds in which frames went by: one long frame counts as a quarter of a second
    double GroundLow = 0., GroundHigh = 0., GroundMid = 0., FrontGround = 0., PodiumTop = 0.;
    FString GroundOtherNames;
};
