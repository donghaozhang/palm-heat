#include "PalmMapBeachInt.h"

#include "PalmLampThrift.h"
#include "PalmMap.h"

#include "Components/LocalLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
TAutoConsoleVariable<int32> CVarPalmMapLampRule(TEXT("palm.Map.LampRule"), 1,
    TEXT("The lamps a map brought with its level files, on a map whose record has the lamp rule (start switch -PalmLampRule=; followed while playing; the old map never looks at it): ")
    TEXT("0 as the map made them, always; 1 (the default) off while the map's day light is shown and raised into our units, where they cannot be seen, and on again in any other light; ")
    TEXT("2 off in every light."),
    ECVF_Default);

TAutoConsoleVariable<int32> CVarPalmMapLampShadows(TEXT("palm.Map.LampShadows"), 0,
    TEXT("The shadows of the lamps a map brought with its level files, on a map whose record has the lamp rule (followed while playing): ")
    TEXT("0 (the default) no lamp of the map casts a shadow (the night's frame: the shadow set-up of the lamps is what it pays for); 1 as the map made them."),
    ECVF_Default);

int32 RuleNow()
{
    static bool bSwitchRead = false;
    if (!bSwitchRead)
    {
        bSwitchRead = true;
        int32 Value = 1;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmLampRule="), Value)) CVarPalmMapLampRule->Set(Value, ECVF_SetByCommandline);
    }
    return FMath::Clamp(CVarPalmMapLampRule.GetValueOnGameThread(), 0, 2);
}

const int32 CalmTicksForSummary = 90;
const int32 KeepEveryTicks = 30;
}

bool UPalmMapBeachLamps::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachLamps::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachLamps, STATGROUP_Tickables);
}

void UPalmMapBeachLamps::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bLampRule) return;
    bBegun = true;
    Began = FPlatformTime::Seconds();
    bOff = WantOff(InWorld);
    bNoShadows = CVarPalmMapLampShadows.GetValueOnGameThread() == 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_LAMPS start map=%s rule=%d off_now=%d lamp_shadows=%d (the map's own lamps are made invisible while its day light is on in our units, and shown again in any other light; no file is changed)"),
        *InWorld.GetMapName(), RuleNow(), bOff ? 1 : 0, bNoShadows ? 0 : 1);
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachLamps::LevelAdded);
    for (ULevel* Level : InWorld.GetLevels()) Look(Level);
}

void UPalmMapBeachLamps::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    AddedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachLamps::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !Level || World != GetWorld()) return;
    Look(Level);
}

bool UPalmMapBeachLamps::WantOff(const UWorld& World) const
{
    const int32 Rule = RuleNow();
    if (Rule <= 0) return false;
    if (Rule >= 2) return true;
    return UPalmMapStage::DayRaised(&World);
}

void UPalmMapBeachLamps::Look(ULevel* Level)
{
    if (!Level) return;
    const double From = FPlatformTime::Seconds();
    TInlineComponentArray<ULocalLightComponent*> Parts;
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        if (Parts.Num() == 0) continue;

        const AActor* Top = Actor;
        while (const AActor* Parent = Top->GetParentActor()) Top = Parent;
        const bool bOfTheMap = Top->HasAnyFlags(RF_WasLoaded);
        for (ULocalLightComponent* Light : Parts)
        {
            if (!Light || Seen.Contains(FObjectKey(Light))) continue;
            Seen.Add(FObjectKey(Light));
            if (!bOfTheMap)
            {
                ++NotTheMaps;
                if (FirstNotTheMaps.Len() < 120) FirstNotTheMaps += FString::Printf(TEXT("%s%s"), FirstNotTheMaps.IsEmpty() ? TEXT("") : TEXT(","), *Top->GetClass()->GetName());
                continue;
            }
            FLamp& Lamp = Lamps.AddDefaulted_GetRef();
            Lamp.Light = Light;
            Lamp.Kind = Light->IsA<USpotLightComponent>() ? 1 : Light->IsA<URectLightComponent>() ? 2 : 0;
            if (Light->CastShadows) ++Shadowed;
            if (bNoShadows && Light->CastShadows)
            {
                Light->CastShadows = false;
                Lamp.bShadowOff = true;
                Light->MarkRenderStateDirty();
            }
            if (bOff && Light->GetVisibleFlag())
            {
                Light->SetVisibility(false, false);
                Lamp.bOff = true;
            }
            if (UWorld* const World = GetWorld()) UPalmLampThrift::Take(*World, *Light);
        }
    }
    ++Levels;
    LookSeconds += FPlatformTime::Seconds() - From;
    bSummaryDue = true;
    Calm = 0;
}

void UPalmMapBeachLamps::PutAll(bool bWantOff)
{
    for (FLamp& Lamp : Lamps)
    {
        ULocalLightComponent* Light = Lamp.Light.Get();
        if (!Light) continue;
        if (bWantOff)
        {
            if (!Light->GetVisibleFlag()) continue;
            Light->SetVisibility(false, false);
            Lamp.bOff = true;
        }
        else if (Lamp.bOff)
        {
            Light->SetVisibility(true, false);
            Lamp.bOff = false;
        }
    }
    bOff = bWantOff;
    ++Flips;
}

FString UPalmMapBeachLamps::Line(const TCHAR* Why) const
{
    int32 Alive = 0, OffNow = 0, ShownNow = 0, ShadowsTaken = 0, Kind[3] = {};
    for (const FLamp& Lamp : Lamps)
    {
        const ULocalLightComponent* Light = Lamp.Light.Get();
        if (!Light) continue;
        ++Alive;
        ++Kind[Lamp.Kind];
        if (Lamp.bOff && !Light->GetVisibleFlag()) ++OffNow;
        if (Light->GetVisibleFlag()) ++ShownNow;
        if (Lamp.bShadowOff) ++ShadowsTaken;
    }
    const UWorld* World = GetWorld();
    return FString::Printf(TEXT("PALM_LAMPS summary why=%s rule=%d day_raised=%d lamps=%d point=%d spot=%d rect=%d cast_shadows=%d shadows_taken=%d off=%d shown=%d relit=%d flips=%d not_the_maps=%d%s%s levels=%d look_ms=%.1f seconds=%.1f"),
        Why, RuleNow(), World && UPalmMapStage::DayRaised(World) ? 1 : 0, Alive, Kind[0], Kind[1], Kind[2], Shadowed, ShadowsTaken, OffNow, ShownNow, Relit, Flips, NotTheMaps,
        FirstNotTheMaps.IsEmpty() ? TEXT("") : TEXT(" first_not="), *FirstNotTheMaps, Levels, LookSeconds * 1000., FPlatformTime::Seconds() - Began);
}

void UPalmMapBeachLamps::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!World) return;
    ++Ticks;
    const bool bWant = WantOff(*World);
    if (bWant != bOff)
    {
        PutAll(bWant);
        UE_LOG(LogTemp, Display, TEXT("%s"), *Line(bWant ? TEXT("day_in_our_units") : TEXT("other_light")));
    }
    else if (bOff && Ticks % KeepEveryTicks == 0)
    {

        for (FLamp& Lamp : Lamps)
        {
            ULocalLightComponent* Light = Lamp.Light.Get();
            if (!Light || !Light->GetVisibleFlag()) continue;
            Light->SetVisibility(false, false);
            Lamp.bOff = true;
            ++Relit;
        }
    }

    const bool bWantNoShadows = CVarPalmMapLampShadows.GetValueOnGameThread() == 0;
    if (bWantNoShadows != bNoShadows)
    {
        bNoShadows = bWantNoShadows;
        int32 Changed = 0;
        for (FLamp& Lamp : Lamps)
        {
            ULocalLightComponent* Light = Lamp.Light.Get();
            if (!Light) continue;
            if (bNoShadows ? !Light->CastShadows : !Lamp.bShadowOff) continue;
            Light->CastShadows = !bNoShadows;
            Lamp.bShadowOff = bNoShadows;
            Light->MarkRenderStateDirty();
            ++Changed;
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_LAMPS shadows=%d changed=%d of=%d (palm.Map.LampShadows; the flag of each lamp alone)"), bNoShadows ? 0 : 1, Changed, Lamps.Num());
    }
    if (bSummaryDue && ++Calm >= CalmTicksForSummary)
    {
        bSummaryDue = false;
        UE_LOG(LogTemp, Display, TEXT("%s"), *Line(TEXT("arrived")));
    }
}

FString UPalmMapBeachLamps::Status(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMapBeachLamps* Subsystem = World ? World->GetSubsystem<UPalmMapBeachLamps>() : nullptr;
    if (!Subsystem) return TEXT("no lamp rule");
    if (!Subsystem->bBegun) return TEXT("no lamp rule on this map");
    return Subsystem->Line(TEXT("status"));
}
