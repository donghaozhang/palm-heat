#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PalmNearCam.generated.h"

class AGulfCharacter;
class UPrimitiveComponent;
class USpringArmComponent;

UCLASS(Config=PalmNearCam)
class UPalmNearCamSettings : public UObject
{
    GENERATED_BODY()
public:

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 NearCamDefault = 0;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float FreeFar = 175.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float FreeNear = 85.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float PivotUp = 74.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float PivotSide = 28.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SocketSide = 8.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SocketUp = 4.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float EaseSeconds = 0.2f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CutCm = 50.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float HideBelow = 50.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float ShowAbove = 60.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float HideBelowLow = 90.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float AxisLow = -20.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float AxisHigh = 78.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 SkipSmall = 1;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 HoldCars = 0;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarPad = 4.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarReach = 1200.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 SweepOrigin = 0;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 GlideOut = 0;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float GlideSeconds = 0.3f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float GlideSpeed = 1200.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 CarsRest = 0;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsRestSpeed = 30.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsRestSeconds = 0.5f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsMoveCm = 60.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsNearCm = 500.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsLensSpeed = 600.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsLensSeconds = 1.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float CarsShowAbove = 140.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") int32 SmoothCars = 0;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothIn = 570.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothOut = 450.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothRise = 0.1f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothLand = 0.06f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothAhead = 0.6f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothTurn = 0.25f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothHold = 0.8f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothSide = 110.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothKeep = 90.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothShoulder = 25.f;
    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothFigure = 0.4f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float SmoothPost = 45.f;

    UPROPERTY(Config, EditAnywhere, Category="PalmNearCam") float PostSeconds = 0.6f;
};

struct FPalmCarRest
{
    FVector At = FVector::ZeroVector, Anchor = FVector::ZeroVector;
    FVector Vel = FVector::ZeroVector;
    float Timer = 0.f;
    bool bRest = false;
    uint32 Stamp = 0;
};

UCLASS()
class UPalmNearCam : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    UFUNCTION(BlueprintCallable, Category="PalmNearCam", meta=(WorldContext="WorldContext"))
    static FString Status(UObject* WorldContext);

    static bool FigureHidden(const UObject* WorldContext);

private:
    TWeakObjectPtr<AGulfCharacter> Hero;
    TWeakObjectPtr<USpringArmComponent> Arm;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Hid;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Shadowed;
    FVector BaseSocket = FVector::ZeroVector, BaseTarget = FVector::ZeroVector;
    FVector WroteSocket = FVector::ZeroVector, WroteTarget = FVector::ZeroVector;
    float BaseLength = 0.f, WroteLength = 0.f;
    bool bWrote = false, bHidden = false, bActive = false, bAim = false, bBoarding = false;
    float Alpha = 0.f, Want = 0.f, Free = 0.f, LastFree = 0.f, Full = 0.f, Way = 1.f, LensAxis = 0.f, OriginWay = 1.f;
    int32 Mode = 0, Changes = 0, Skipped = 0, CarsNear = 0;
    bool bCar = false;
    float Shown = 0.f, GlideGo = 0.f, PostFor = 0.f;
    bool bShort = false;

    TMap<FObjectKey, FPalmCarRest> Rest;
    uint32 RestStamp = 0;
    int32 Standing = 0, Rolling = 0;
    bool bRestRule = false, bHaveRel = false, bShift = false;
    FVector ShownRel = FVector::ZeroVector;
    float ShiftLeft = 0.f;

    int32 SmoothRule = 0;
    float Dodge = 0.f;
    float Shoulder = 1.f;
    float HoldLeft = 0.f;
    float GoSpeed = 0.f;
    float HideLeft = 0.f;
    float LastYaw = 0.f, YawRate = 0.f;
    float ShownAlpha = 0.f;
    float ShiftGap = 0.f;
    float SinceShown = 1000.f;
    bool bVehicleWas = false, bGoIn = false;

    bool FollowCars(UWorld& World, const FVector& At, float Dt, const UPalmNearCamSettings& S, const TCHAR*& Why);
    void Release(const TCHAR* Why);
    void ReleaseArm();
    void HideParts(AGulfCharacter& H);
    void ShowParts();
    FString Line() const;
    void Say(const TCHAR* Why);
};
