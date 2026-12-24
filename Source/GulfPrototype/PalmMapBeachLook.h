#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ULevel;
class ULocalLightComponent;
class UMaterialInstanceDynamic;
class UWorld;

// What the weather adds to a look between two presets.
struct FPalmLookMods
{
    float Cloud = 0.f;          // 0 to 1: the sun goes, the sky greys, the fog thickens
    float SunStep = .1f;        // degrees the sun turns at once; every turn has all its shadows drawn anew
    bool bRush = false;         // the hours fly by: change more at once
    bool bNow = false;          // be there with this frame
    bool bRoof = false;         // the camera is under a roof
};

struct GULFPROTOTYPE_API FPalmBeachLook
{

    static void NightShown(UWorld& World, ULevel* NightLevel, const FString& NightPath);

    static void NightGone(UWorld& World);

    // From the sunny look straight to the ini's Dark one, without a black picture; false when there is none, or it is dark already.
    static bool GoDark(UWorld& World);

    static FString Status(const UWorld* World);
    static bool IsReferenceDay(const UWorld* World);
    // After sundown: the ini's Dark look is on.
    static bool IsReferenceNight(const UWorld* World);

    // For the weather, whose clock goes from preset to preset without laying a look on anew.
    static bool Follows(const UWorld* World);       // the ini's Clock look is on, and nobody has asked for another by name since
    static bool Blend(UWorld& World, const TCHAR* From, const TCHAR* To, float Share, const FPalmLookMods& Mods, float DeltaSeconds);
    static bool Settle(UWorld& World);              // lays the Clock look on anew, as it was before any clock ran; false when its level is not the light now
    static float Daylight(const UWorld* World);
    static void Console(UWorld& World, const TCHAR* Name, const FString& Value);        // until the look is taken off
    static FString BlendStatus(const UWorld* World);
    static bool SetNumber(UWorld& World, const FString& Preset, const FString& Key, const FString& Value);

    struct FLampSeen { TWeakObjectPtr<ULocalLightComponent> Light; float Own = 0.f; };
    static int32 LampCount(const UWorld* World);
    static bool LampAt(const UWorld* World, int32 Index, FLampSeen& Out);       // the map's lamps, in no order
    static void Wet(UWorld& World, float Share, bool bGround);     // the puddles of the map; bGround: its roads and walks, too
    static void Smooth(UWorld& World, float Share);     // a film of water on the roads and walks, where the renderer's own multiplier is not used; 0 takes it off
    static void Puddles(const UWorld* World, const FVector& Near, float Within, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Out);
};
