#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "PalmWeaponWheel.generated.h"

class UWorld;

DECLARE_LOG_CATEGORY_EXTERN(LogPalmWheel, Log, All);

UCLASS(Config=PalmWeapons)
class UPalmWeaponSettings : public UObject
{
    GENERATED_BODY()
public:

    UPROPERTY(Config) int32 WheelDefault = 1;

    UPROPERTY(Config) float SlowMotion = 0.2f;

    UPROPERTY(Config) float DeadZone = 1.1f;
    UPROPERTY(Config) float PointerRadius = 4.0f;

    UPROPERTY(Config) float FadeSeconds = 0.12f;

    UPROPERTY(Config) float Saturation = 0.42f;
    UPROPERTY(Config) float Gain = 0.74f;
    UPROPERTY(Config) float Veil = 0.26f;

    UPROPERTY(Config) float AimRange = 11500.f;

    UPROPERTY(Config) float ArmingCm = 150.f;

    UPROPERTY(Config) int32 WheelFix = 3;

    UPROPERTY(Config) FVector GrenadeInHand = FVector(-9.f, 3.f, 1.f);

    UPROPERTY(Config) TArray<FString> IconTurns;
};

struct FPalmWheelItem
{
    FString Name;
    FString Count;
    FString Key;
    FName Mesh;
    bool bEmpty = false;
};

struct FPalmWheelView
{
    static constexpr int32 Sectors = 8;
    bool bOpen = false;
    bool bAnnex = false;
    float Alpha = 0.f;
    int32 Highlight = 0, InHand = 0;
    FVector2D Pointer = FVector2D::ZeroVector;
    bool bPointing = false;
    FPalmWheelItem Items[Sectors];
    bool bReticle = false;
    float Reload = 0.f;
    bool bLoaded = false;
};

struct FPalmWeaponWheel
{
    static constexpr int32 Sectors = 8;
    bool bOpen = false;
    int32 Highlight = 0;
    FVector2D Pointer = FVector2D::ZeroVector;
    FVector2D Pending = FVector2D::ZeroVector;
    bool bPointing = false;
    bool bRelease = false;
    uint64 ClosedFrame = 0;
    double OpenedReal = -1., ClosedReal = -1.;
    float AlphaAtClose = 0.f;
    int32 KeyUpFrames = 0;
    int32 Opens = 0, Closes = 0;
    FString LastClose;

    static bool Enabled();

    static float ArmingCm();

    static int32 Fix();
    void Open(UWorld* World, int32 InHand);
    void Close(UWorld* World, const TCHAR* Why, bool bFade);
    void AddMouse(float X, float Y);
    void Commit();
    void Step(int32 Direction);
    void Jump(int32 Sector);
    float Alpha(const UWorld* World) const;

    static void Slow(UWorld* World);
    static void Restore(UWorld* World, const TCHAR* Why);
    static void Guard(UWorld* World, bool bWheelOpen);
    static bool Holds();
    static float Noted();
};

UCLASS()
class GULFPROTOTYPE_API UPalmInputProbe : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:

    UFUNCTION(BlueprintCallable, Category="Palm Heat|Input", meta=(WorldContext="WorldContext"))
    static bool Key(const UObject* WorldContext, FName KeyName, int32 Event);

    UFUNCTION(BlueprintCallable, Category="Palm Heat|Input", meta=(WorldContext="WorldContext"))
    static bool Mouse(const UObject* WorldContext, float X, float Y);
    UFUNCTION(BlueprintPure, Category="Palm Heat|Input", meta=(WorldContext="WorldContext"))
    static bool IsDown(const UObject* WorldContext, FName KeyName);

    UFUNCTION(BlueprintCallable, Category="Palm Heat|Input", meta=(WorldContext="WorldContext"))
    static AActor* TestBlock(const UObject* WorldContext, FVector Center, float Yaw, FVector Size);
};
