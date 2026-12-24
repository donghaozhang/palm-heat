#include "PalmSignals.h"

#include "PalmCityState.h"
#include "PalmLightPlan.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarSignals(TEXT("palm.Signals"), 1, TEXT("1 = the traffic lights shine green, amber and red in turn. 0 = the poles look as the map has them."));
TAutoConsoleVariable<float> CVarSignalsBright(TEXT("palm.Signals.Bright"), 14.f, TEXT("How bright a traffic light is that is on; after sundown 0.6 of it."));
TAutoConsoleVariable<int32> CVarSignalsTrace(TEXT("palm.Signals.Trace"), 0, TEXT("1 = one line in the log for every change of the lights."));

const FName ColourName(TEXT("Color")), BrightName(TEXT("Brightness"));
constexpr int32 ActorsAFrame = 1500;
constexpr float Dark = .06f;                    // of a light that is off: dark coloured glass
}

void UPalmSignals::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    bOn = PalmMap::Of(&World).bLanes;
    if (!bOn) return;
    Added = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmSignals::LevelAdded);
    for (ULevel* Level : World.GetLevels()) if (Level) Searches.Add({Level, 0});
}

void UPalmSignals::Deinitialize()
{
    if (Added.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(Added);
    Added.Reset();
    Poles.Reset();
    Searches.Reset();
    Super::Deinitialize();
}

void UPalmSignals::LevelAdded(ULevel* Level, UWorld* World)
{
    if (Level && World == GetWorld()) Searches.Add({Level, 0});
}

void UPalmSignals::Look()
{
    const double From = FPlatformTime::Seconds();
    int32 Left = ActorsAFrame;
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    while (Left > 0 && Searches.Num())
    {
        ULevel* const Level = Searches[0].Level.Get();
        if (!Level || Searches[0].Next >= Level->Actors.Num()) { Searches.RemoveAt(0); continue; }
        AActor* const Actor = Level->Actors[Searches[0].Next++];
        --Left;
        if (!IsValid(Actor)) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (UStaticMeshComponent* Part : Parts)
        {
            const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
            if (!Mesh) continue;
            const bool* Is = Known.Find(Mesh);
            if (!Is) Is = &Known.Add(Mesh, Part->GetMaterialIndex(TEXT("Red")) >= 0 && Part->GetMaterialIndex(TEXT("Amber")) >= 0 && Part->GetMaterialIndex(TEXT("Green")) >= 0);
            if (*Is) Take(*Part);
        }
    }
    Looked += ActorsAFrame - Left;
    LookSeconds += FPlatformTime::Seconds() - From;
    if (Searches.Num() == 0) { bSay = true; Known.Empty(); }
}

void UPalmSignals::Take(UStaticMeshComponent& Part)
{
    if (Poles.ContainsByPredicate([&](const FPole& P) { return P.Part == &Part; })) return;
    FPole& Pole = Poles.AddDefaulted_GetRef();
    Pole.Part = &Part;
    const TCHAR* const Names[Lights] = {TEXT("Red"), TEXT("Amber"), TEXT("Green"), TEXT("Signal")};
    for (int32 L = 0; L < Lights; ++L)
    {
        Pole.Slot[L] = Part.GetMaterialIndex(Names[L]);
        if (Pole.Slot[L] < 0 || !Part.OverrideMaterials.IsValidIndex(Pole.Slot[L])) continue;
        Pole.Was[L] = Part.OverrideMaterials[Pole.Slot[L]].Get();
        if (Pole.Was[L].IsValid()) Own.AddUnique(Pole.Was[L].Get());
    }
    // The lamps look down the pole's own -X, at cars that drive towards its +X.
    FTransform At = Part.GetComponentTransform();
    if (const UInstancedStaticMeshComponent* const Many = Cast<UInstancedStaticMeshComponent>(&Part)) Many->GetInstanceTransform(0, At, true);
    const FVector Way = At.GetUnitAxis(EAxis::X);
    Pole.Axis = FMath::Abs(Way.Y) > FMath::Abs(Way.X) ? 1 : 0;
    // Not every pole's street lamp is on. The first that is lends its paint, and all that were found before get theirs then.
    if (Paint.Num()) Wear(Pole);
    else if (Make(Part.GetMaterial(Part.GetMaterialIndex(TEXT("Lamp"))))) for (FPole& Each : Poles) Wear(Each);
}

// A street lamp that shines has a colour and a brightness, and a paint made from it can be any light.
bool UPalmSignals::Make(UMaterialInterface* Lamp)
{
    FLinearColor Colour;
    float Is = 0.f;
    if (!Lamp || !Lamp->GetVectorParameterValue(ColourName, Colour) || !Lamp->GetScalarParameterValue(BrightName, Is)) return false;
    const FLinearColor Colours[Lights] = {{1.f, .03f, .02f}, {1.f, .42f, .02f}, {.03f, .75f, .22f}, {1.f, .30f, .04f}};
    for (int32 Axis = 0; Axis < 2; ++Axis)
        for (int32 L = 0; L < Lights; ++L)
        {
            UMaterialInstanceDynamic* const Light = UMaterialInstanceDynamic::Create(Lamp, this);
            Light->SetVectorParameterValue(ColourName, Colours[L]);
            Light->SetScalarParameterValue(BrightName, Dark);
            Paint.Add(Light);
        }
    Shown[0] = Shown[1] = -1;
    return true;
}

void UPalmSignals::Wear(FPole& Pole)
{
    UStaticMeshComponent* const Part = Pole.Part.Get();
    if (!Part || Paint.Num() == 0) return;
    for (int32 L = 0; L < Lights; ++L) if (Pole.Slot[L] >= 0) Part->SetMaterial(Pole.Slot[L], Paint[Pole.Axis * Lights + L]);
}

void UPalmSignals::GiveBack()
{
    for (const FPole& Pole : Poles)
        if (UStaticMeshComponent* const Part = Pole.Part.Get())
            for (int32 L = 0; L < Lights; ++L) if (Pole.Slot[L] >= 0) Part->SetMaterial(Pole.Slot[L], Pole.Was[L].Get());
}

void UPalmSignals::Show(bool bAll)
{
    const PalmLights::FPlan Plan;
    const double Clock = PalmCity::Clock(GetWorld());
    for (int32 Axis = 0; Axis < 2; ++Axis)
    {
        const FVector2D Way(Axis ? 0. : 1., Axis ? 1. : 0.);
        const PalmLights::ELight Light = PalmLights::LightAt(Plan, Clock, 0., Way);
        const int32 On = Light == PalmLights::ELight::Green ? Green : Light == PalmLights::ELight::Amber ? Amber : Red;
        // Whoever crosses the road of these cars: white while there is time to, then it blinks, then it stands.
        const int32 Foot = PalmLights::MayWalk(Plan, Clock, 0., Way) ? 2 : On != Red ? 1 : FMath::Fmod(Clock, .8) < .4 ? 1 : 0;
        const int32 Now = On * 4 + Foot;
        if (Now == Shown[Axis] && !bAll) continue;
        const bool bCars = bAll || Shown[Axis] < 0 || Shown[Axis] / 4 != On;
        Shown[Axis] = Now;
        if (bCars)
        {
            for (int32 L = Red; L <= Green; ++L) Paint[Axis * Lights + L]->SetScalarParameterValue(BrightName, L == On ? Bright : Dark);
            if (CVarSignalsTrace.GetValueOnGameThread())
            {
                const TCHAR* const Names[] = {TEXT("red"), TEXT("amber"), TEXT("green")};
                UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS along=%s %s at=%.1f"), Axis ? TEXT("Y") : TEXT("X"), Names[On], Clock);
            }
        }
        UMaterialInstanceDynamic* const Panel = Paint[Axis * Lights + Walk];
        Panel->SetVectorParameterValue(ColourName, Foot == 2 ? FLinearColor(.9f, .95f, 1.f) : FLinearColor(1.f, .30f, .04f));
        Panel->SetScalarParameterValue(BrightName, Foot ? Bright * .35f : Dark);
    }
}

void UPalmSignals::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!bOn) return;
    if (!CVarSignals.GetValueOnGameThread())
    {
        if (bWorn) GiveBack();
        bWorn = false;
        return;
    }
    if (!bWorn)
    {
        for (FPole& Pole : Poles) Wear(Pole);
        bWorn = true;
    }
    const bool bMay = Black.Look(World);
    if (bMay && Searches.Num()) Black.Build([this]() { Look(); return Searches.IsEmpty(); });
    if (bSay && !Black.bNow)
    {
        bSay = false;
        TSet<int32> Crossings;
        int32 Standing = 0, AlongY = 0;
        for (const FPole& Pole : Poles)
        {
            const UStaticMeshComponent* const Part = Pole.Part.Get();
            if (!Part) continue;
            ++Standing;
            AlongY += Pole.Axis;
            const FVector Over = Part->GetComponentTransform().TransformPosition(FVector(0., -400., 0.));
            int32 Best = -1;
            double Near = FMath::Square(3000.);
            for (int32 J = 0; ; ++J)
            {
                const FVector Middle = PalmBeachTraffic::JunctionCentre(J);
                if (Middle.X > 1.e8) break;
                if (const double Off = FVector::DistSquared2D(Middle, Over); Off < Near) { Near = Off; Best = J; }
            }
            if (Best >= 0) Crossings.Add(Best);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_SIGNALS poles=%d along_y=%d crossings=%d lit_material=%d actors=%d ms=%.1f"), Standing, AlongY, Crossings.Num(), Paint.Num() ? 1 : 0, Looked, LookSeconds * 1000.);
    }
    const double Now = World->GetTimeSeconds();
    if (Paint.Num() == 0 || Poles.Num() == 0 || Now < ShowAt) return;
    ShowAt = Now + .1;
    const float Want = CVarSignalsBright.GetValueOnGameThread() * FMath::Lerp(1.f, .6f, PalmCity::Dark(World));
    const bool bAll = FMath::Abs(Want - Bright) > .1f;
    if (bAll) Bright = Want;
    Show(bAll);
}
