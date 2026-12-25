#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ULevel;
class ULocalLightComponent;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;
class UWorld;

// What the weather adds to a look between two presets.
struct FPalmLookMods
{
    float Cloud = 0.f;          // 0 to 1: the sun goes, the sky greys, the fog thickens
    float SunStep = .1f;        // degrees the sun turns at once; every turn has all its shadows drawn anew
    float SunWait = 8.f;        // seconds between two turns while the sun's shadows are in sight; sooner under a roof and with a cut
    bool bRush = false;         // the hours fly by: change more at once
    bool bGentle = false;       // they fly by for a film: no light gets more than three times brighter or darker from one picture to the next
    bool bNow = false;          // be there with this frame
    bool bRoof = false;         // the camera is under a roof
    bool bPanHides = true;      // a fast turn of the camera hides a turn of the sun
    float Flash = 0.f;          // 0 to 1: lightning, over the sky and what the moon lights
    bool bGolden = false;       // the hours of the golden evening: the rain thickens the higher fog, too, and brings its start near
    bool bHours = false;        // the finer hours: light goes from one preset to the next by stops, as an eye counts it, and under clouds the air is cold instead of pink
    bool bVeil = false;         // the painted sky is there: it stands in for the picture on the dome while that one is changed for another
    bool bOneByOne = false;     // every lamp comes on at its own moment of the dusk instead of all slowly together
};

// The colours the clock's look wants painted over the picture of the sky (PalmSkyGlow does it). All black: none.
struct FPalmSkyPaint
{
    FLinearColor Sun = FLinearColor::Black;     // along the horizon round the sun
    FLinearColor Belt = FLinearColor::Black;    // all the way round, a little above the horizon
    FLinearColor High = FLinearColor::Black;    // the upper sky
    FLinearColor Low = FLinearColor::Black;     // the last few degrees over the horizon, brightest on the sun's side
    FLinearColor Halo = FLinearColor::Black, Disc = FLinearColor::Black;
    FLinearColor Stars = FLinearColor::Black, Moon = FLinearColor::Black, Clouds = FLinearColor::Black, Veil = FLinearColor::Black;
    bool Any() const { const FLinearColor All = Sun + Belt + High + Low + Halo + Disc + Stars + Moon + Clouds + Veil; return FMath::Max3(All.R, All.G, All.B) > .002f; }
    float SunYaw = 0.f, SunUp = 0.f;            // where the sun is seen, in degrees; its light may come from a little higher
    float MoonYaw = 0.f;                        // the moon stays where it is while the sun gets ready to rise somewhere else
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
    static float EyeHome(const UWorld* World);      // how bright the pictures of this hour are on the average, in the renderer's EV: at that the exposure stays as it was graded
    static float InLobby(const UWorld* World);      // 0 to 1: the camera is in the hotel's lobby, which has a grade of its own
    static bool Knows(const TCHAR* Preset);         // the ini has it, with a sun of its own
    static bool SkyPaint(const UWorld* World, FPalmSkyPaint& Out);      // false while the clock has not touched the look
    static UStaticMeshComponent* SkyDome(const UWorld* World);
    static void Console(UWorld& World, const TCHAR* Name, const FString& Value);        // until the look is taken off
    static FString BlendStatus(const UWorld* World);
    static int32 SunTurns(const UWorld* World);     // how often the clock has turned the sun since the look was laid on
    static bool SetNumber(UWorld& World, const FString& Preset, const FString& Key, const FString& Value);

    struct FLampSeen { TWeakObjectPtr<ULocalLightComponent> Light; float Own = 0.f; };
    static int32 LampCount(const UWorld* World);
    static bool LampAt(const UWorld* World, int32 Index, FLampSeen& Out);       // the map's lamps, in no order
    static void Wet(UWorld& World, float Share, bool bGround);     // the puddles of the map; bGround: its roads and walks, too
    static void Smooth(UWorld& World, float Share);     // a film of water on the roads and walks, where the renderer's own multiplier is not used; 0 takes it off
    static void Puddles(const UWorld* World, const FVector& Near, float Within, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Out);
};
