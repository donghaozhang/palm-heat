#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMap.generated.h"

class APostProcessVolume;
class UExponentialHeightFogComponent;

class ULevel;

class ULevelStreamingDynamic;
class ULightComponent;
class UMaterialInterface;
class USkyLightComponent;
class UStaticMeshComponent;
class UWorld;

struct FPalmMapRecord
{
    const TCHAR* Key = TEXT("");
    bool bOurs = false;

    bool bFleet = false;
    bool bPeople = false;
    bool bLightRig = false;
    bool bGrade = false;
    bool bGround = false;
    bool bPropDamage = false;
    bool bImpact = false;
    bool bFracture = false;
    bool bParkRuin = false;
    bool bHotelLot = false;
    bool bPort = false;

    bool bLanes = false;

    bool bOursPeople = false;

    bool bBlock = true;
    bool bSeaRule = true;
    bool bIslandMaps = true;

    bool bBeachMaps = false;

    bool bOwnStart = false;
    FVector Start = FVector::ZeroVector;
    float StartYaw = 0.f;
    FVector Clinic = FVector(-17100., -9600., 15.);
    FVector Police = FVector(17100., -9600., 15.);
    float FallOutZ = -4000.f;
    bool bFallStop = false;

    const TCHAR* DayLevel = nullptr;
    const TCHAR* HideLevel = nullptr;
    bool bHoldPicture = false;
    float EffectsDay = -1.f;

    float ExposureMin = 0.f;
    float ExposureMax = 0.f;

    int32 FleetTable = 0;

    bool bIslandEdge = true;

    bool bPeriod = false;

    bool bLampRule = false;

    const TCHAR* NightLevel = nullptr;

    bool bOpenNight = false;

    bool bCarLamps = false;

    bool bCarStreet = false;

    bool bWantedRises = true;

    bool bEdges = false;

    bool bBeachSea = false;

    bool bCoverWord = false;

    bool bPalms = false;

    bool bPackProps = false;

    bool bCarCrash = false;

    bool bBeachLook = false;

    bool bBeachFlash = false;

    bool bOursPaint = false;

    bool bPockets = false;

    bool bTrafficStruck = false;

    bool bOursNames = false;

    bool bOursSigns = false;

    bool bOursHero = false;

    bool bOursStart = false;

    bool bOursShapes = false;

};

namespace PalmMap
{

    GULFPROTOTYPE_API const FPalmMapRecord& Of(const UWorld* World);
    GULFPROTOTYPE_API const FPalmMapRecord& Of(const UObject* WorldContext);
}

UCLASS()
class GULFPROTOTYPE_API UPalmMapStage : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    static float Cover(const UObject* WorldContext);

    static float EffectsDay(const UObject* WorldContext);

    static bool DayRaised(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static bool ToggleNight(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString NightStatus(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static bool SetNight(const UObject* WorldContext, bool bNightWanted);

    static bool NightShown(const UObject* WorldContext);

    static bool NightAsked(const UObject* WorldContext);

    static bool NightHoldsPause(const UObject* WorldContext);

    UFUNCTION(BlueprintCallable, Category = "Palm Heat|Map", meta = (WorldContext = "WorldContext"))
    static FString Status(const UObject* WorldContext);

private:
    void TakeOut(UWorld& World);
    bool Settled(UWorld& World);
    void Free(const TCHAR* Why);
    void FollowLightWay(UWorld& World);
    void RaiseLight(UWorld& World);
    void LowerLight();
    bool HoldExposure(UWorld& World, float Min, float Max);

    struct FDomeSlot
    {
        TWeakObjectPtr<UStaticMeshComponent> Component;
        int32 Slot = 0;
        TWeakObjectPtr<UMaterialInterface> Was;
    };

    UPROPERTY(Transient) TObjectPtr<ULevelStreamingDynamic> Day;
    UPROPERTY(Transient) TObjectPtr<APostProcessVolume> Exposure;
    TWeakObjectPtr<ULightComponent> RaisedSun;
    TWeakObjectPtr<USkyLightComponent> RaisedSky;
    TWeakObjectPtr<UExponentialHeightFogComponent> RaisedFog;
    TArray<FDomeSlot> RaisedDomes;
    FLinearColor FogWas = FLinearColor::Black, FogSunWas = FLinearColor::Black;
    float SunWas = 0.f, SkyWas = 0.f, RaisedBy = 0.f;
    float ExposureMin = 0.f, ExposureMax = 0.f, MapExposureMin = -1.f, MapExposureMax = -1.f;
    bool bBegun = false, bHolding = false, bInputHeld = false, bDayAsked = false, bLightWayDone = false, bRaised = false;
    int32 TakenOut = 0, Hidden = 0, Calm = 0, LastLevels = -1, Ticks = 0, LightWay = 0;
    double Began = 0., FirstTick = -1., FreedAt = -1., HeldSeconds = 0.;
    double TickedAt = -1., Waited = 0., NightWaited = 0.;       // seconds in which frames went by: one long frame counts as a quarter of a second
    float CoverNow = 0.f;
    FString LightWayLine;

    void NightTick(UWorld& World);
    void NightSwitch(UWorld& World, bool bToNight);
    void NightResume(UWorld& World);
    bool NightBegin(UWorld& World, bool bUnderTheStartsBlack);
    bool NightAtStart(UWorld& World);
    int32 ShowLighting(ULevel* Level, bool bShow);
    UPROPERTY(Transient) TObjectPtr<ULevelStreamingDynamic> Night;
    UPROPERTY(Transient) TMap<FString, TObjectPtr<ULevelStreamingDynamic>> NightLevels;
    FString NightPath;
    bool bNightAtStart = false;
    int32 NightAtStartStep = 0;
    bool bNight = false;
    int32 NightStep = 0;

    int32 NightSwitches = 0, NightDarkTicks = 0, NightFlow = 0, NightQuietUntil = 0;
    double NightStepAt = 0., NightLastTick = 0., NightKeyAt = 0.;
    bool bNightCover = false;
    bool bNightPaused = false;

    void FollowNightLevel(UWorld& World);
    FString NightLevelAsked;
    bool bNightLevelSeen = false;

};
