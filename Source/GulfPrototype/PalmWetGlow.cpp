#include "PalmWetGlow.h"
#include "PalmMapBeachCarLamps.h"
#include "PalmMapBeachLook.h"
#include "PalmVehicle.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/LocalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<float> CVarWetGlow(TEXT("palm.Weather.WetGlow"), 1.f,
    TEXT("The streaks of light that lamps draw on a wet road in the dark: how strong; 0 = none."), ECVF_Default);

constexpr double Reach = 6000.;         // from the camera
constexpr double Lift = 3.;             // above the ground: roads are not as flat as the streak
}

bool UPalmWetGlow::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPalmWetGlow::Prepare(UWorld& World)
{
    if (bPrepared) return;
    bPrepared = true;
    UStaticMesh* const Plane = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane"));
    UMaterialInterface* const Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/PalmHeat/BlastFx/Materials/M_PalmGlow.M_PalmGlow"));
    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = Plane && Material ? World.SpawnActor<AActor>(Params) : nullptr;
    if (!Holder) return;
    USceneComponent* Root = NewObject<USceneComponent>(Holder, NAME_None, RF_Transient);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();
    for (int32 I = 0; I < ForCars + ForLamps; ++I)
    {
        UMaterialInstanceDynamic* Glow = UMaterialInstanceDynamic::Create(Material, this);
        UStaticMeshComponent* Card = NewObject<UStaticMeshComponent>(Holder, NAME_None, RF_Transient);
        Card->SetMobility(EComponentMobility::Movable);
        Card->SetStaticMesh(Plane);
        Card->SetMaterial(0, Glow);
        Card->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Card->SetGenerateOverlapEvents(false);
        Card->SetCanEverAffectNavigation(false);
        Card->SetCastShadow(false);
        Card->bAffectDistanceFieldLighting = false;
        Card->bAffectDynamicIndirectLighting = false;
        Card->SetVisibleInRayTracing(false);
        Card->TranslucencySortPriority = 3;
        Card->SetVisibility(false);
        Card->SetupAttachment(Root);
        Card->RegisterComponent();
        Cards.Add(Card);
        Glows.Add(Glow);
    }
    Streaks.SetNum(ForCars + ForLamps);
}

void UPalmWetGlow::Hide()
{
    if (!bShown) return;
    bShown = false;
    for (UStaticMeshComponent* Card : Cards) if (Card) Card->SetVisibility(false);
    for (FStreak& S : Streaks) S = FStreak();
    Found.Reset();
    LampAt = 0;
    bSaid = false;
    Time = 0.f;
}

// Where a flat mirror would show the lamp: as far along the way to the camera as the lamp's height is of both heights.
FVector UPalmWetGlow::Mirror(const FStreak& S, const FVector& Camera, double& Away)
{
    const FVector To(Camera.X - S.At.X, Camera.Y - S.At.Y, 0.);
    Away = To.Size();
    const double Lamp = FMath::Max(S.At.Z - S.GroundZ, 1.), Eye = FMath::Max(Camera.Z - S.FloorZ, 1.);
    return FVector(S.At.X, S.At.Y, S.FloorZ + Lift) + To * (Lamp / (Lamp + Eye));
}

void UPalmWetGlow::TakeCars(UWorld& World, const FVector& Camera)
{
    TArray<FPalmLampSpot> Spots;
    UPalmCarLamps::Shown(World, Camera, ForCars / (bSpare ? 4 : 2), Spots);
    for (int32 I = 0; I < ForCars; ++I) Streaks[I].bWanted = false;
    for (int32 Pass = 0; Pass < 2; ++Pass)
        for (FPalmLampSpot& Spot : Spots)
        {
            if (!Spot.Car.IsValid()) continue;
            FStreak* Place = nullptr;
            for (int32 I = 0; I < ForCars && !Place; ++I)
                if (Pass == 0 ? Streaks[I].bUsed && Streaks[I].Car == Spot.Car && Streaks[I].Which == Spot.Which : !Streaks[I].bUsed) Place = &Streaks[I];
            if (!Place) continue;
            if (Pass == 1)
            {
                *Place = FStreak();
                Place->bUsed = true;
                Place->Car = Spot.Car;
                Place->Which = Spot.Which;
                Place->Tint = Spot.bHead ? FLinearColor(1.f, .84f, .6f) : FLinearColor(1.f, .05f, .02f);
                Place->Strength = Spot.bHead ? .85f : .5f;
            }
            Place->At = Spot.At;
            Place->GroundZ = Place->FloorZ = Spot.GroundZ;
            Place->bWanted = Place->bVisible = true;        // the depth hides what stands before it
            Spot.Car.Reset();
        }
}

void UPalmWetGlow::TakeLamps(UWorld& World, const FVector& Camera)
{
    const int32 Count = FPalmBeachLook::LampCount(&World);
    for (int32 K = 0; K < 64 && LampAt < Count; ++K, ++LampAt)
    {
        FPalmBeachLook::FLampSeen Lamp;
        if (!FPalmBeachLook::LampAt(&World, LampAt, Lamp) || !Lamp.Light->IsVisible() || Lamp.Light->Intensity <= .4f * Lamp.Own) continue;       // in the dusk they come on one by one
        const double Away = FVector::DistSquared(Lamp.Light->GetComponentLocation(), Camera);
        if (Away < FMath::Square(Reach) && !Useless.Contains(Lamp.Light)) Found.Add({Away, Lamp.Light});
    }
    if (LampAt < Count) return;
    LampAt = 0;
    Found.Sort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
    if (const int32 Most = ForLamps / (bSpare ? 2 : 1); Found.Num() > Most) Found.SetNum(Most);
    for (int32 I = ForCars; I < Streaks.Num(); ++I)
    {
        FStreak& S = Streaks[I];
        const int32 At = S.bUsed ? Found.IndexOfByPredicate([&S](const FNear& Each) { return Each.Lamp == S.Lamp; }) : INDEX_NONE;
        S.bWanted = At != INDEX_NONE;
        if (S.bWanted) Found.RemoveAt(At);
    }
    int32 Looks = 6;        // new ones cost a look down each; the rest come with the next round
    for (const FNear& Each : Found)
    {
        const ULocalLightComponent* Light = Each.Lamp.Get();
        FStreak* Place = Streaks.GetData() + ForCars;
        while (Place < Streaks.GetData() + Streaks.Num() && Place->bUsed) ++Place;
        if (!Light || Place == Streaks.GetData() + Streaks.Num() || Looks-- <= 0) break;
        const FVector At = Light->GetComponentLocation();
        FHitResult Hit;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWetGlowGround), false);
        // Straight down there may be its own lantern, its post or an awning: then a little nearer to the camera.
        const FVector Aside = FVector(Camera.X - At.X, Camera.Y - At.Y, 0.).GetSafeNormal() * 160.;
        bool bGround = false;
        for (int32 Try = 0; Try < 2 && !bGround; ++Try)
        {
            const FVector From = At + Aside * Try;
            bGround = World.LineTraceSingleByObjectType(Hit, From - FVector(0., 0., 60.), From - FVector(0., 0., 1300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= .9 && At.Z - Hit.ImpactPoint.Z >= 150.;
        }
        if (!bGround) { Useless.Add(Each.Lamp); continue; }
        *Place = FStreak();
        Place->bUsed = Place->bWanted = true;
        Place->Lamp = Each.Lamp;
        Place->At = At;
        Place->GroundZ = Place->FloorZ = float(Hit.ImpactPoint.Z);
        FLinearColor Colour = FLinearColor(Light->LightColor) * (Light->bUseTemperature ? FLinearColor::MakeFromColorTemperature(Light->Temperature) : FLinearColor::White);
        Place->Tint = Colour / FMath::Max(Colour.GetMax(), .01f);
        Place->Strength = .8f;
    }
    Found.Reset();
}

// One streak of a street lamp a frame: can the lamp be seen from here, and how high is the ground where the streak lies?
void UPalmWetGlow::CheckOne(UWorld& World, const FVector& Camera, const AActor* His)
{
    for (int32 K = 0; K < ForLamps; ++K)
    {
        CheckAt = (CheckAt + 1) % ForLamps;
        FStreak& S = Streaks[ForCars + CheckAt];
        if (!S.bUsed || !S.bWanted) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmWetGlowSight), false, His);
        FHitResult Hit;
        S.bVisible = !World.LineTraceSingleByChannel(Hit, Camera, S.At, ECC_Visibility, Query) || FVector::DistSquared(Hit.ImpactPoint, S.At) < FMath::Square(120.);     // its own lantern
        if (S.bVisible)
        {
            double Away = 0.;
            const FVector Place = Mirror(S, Camera, Away);
            if (World.LineTraceSingleByObjectType(Hit, Place + FVector(0., 0., 120.), Place - FVector(0., 0., 200.), FCollisionObjectQueryParams(ECC_WorldStatic), Query) && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .9)
                S.FloorZ = float(Hit.ImpactPoint.Z);
            else S.bVisible = false;
        }
        return;
    }
}

void UPalmWetGlow::Step(UWorld& World, float Wet, float Dark, float DeltaTime)
{
    const float Power = FMath::Max(CVarWetGlow.GetValueOnGameThread(), 0.f) * FMath::Clamp((Wet - .05f) / .6f, 0.f, 1.f) * FMath::Clamp((Dark - .15f) / .5f, 0.f, 1.f);
    const APlayerController* PC = World.GetFirstPlayerController();
    if (Power <= 0.f || Streaks.Num() == 0 || !PC || !PC->PlayerCameraManager) { Hide(); return; }
    bShown = true;
    Time += DeltaTime;
    const FVector Camera = PC->PlayerCameraManager->GetCameraLocation();
    TakeCars(World, Camera);
    TakeLamps(World, Camera);
    CheckOne(World, Camera, PC->GetPawn());

    int32 CarsNow = 0, LampsNow = 0;
    for (int32 I = 0; I < Streaks.Num(); ++I)
    {
        FStreak& S = Streaks[I];
        if (!S.bUsed) continue;
        const bool bCar = I < ForCars;
        S.Share = FMath::FInterpConstantTo(S.Share, S.bWanted && S.bVisible ? 1.f : 0.f, DeltaTime, 3.3f);
        if (S.Share <= 0.f && !S.bWanted) { S.bUsed = false; Cards[I]->SetVisibility(false); continue; }
        double Away = 0.;
        const FVector Place = Mirror(S, Camera, Away);
        const float Near = FMath::Clamp(float(Away) / 400.f, 0.f, 1.f), Far = 1.f - FMath::SmoothStep(.7f, 1.f, float(Away / Reach));
        const float Glow = Power * S.Strength * S.Share * Near * Far * (Camera.Z - S.FloorZ > 20. ? 1.f : 0.f);
        Cards[I]->SetVisibility(Glow > .002f);
        if (Glow <= .002f) continue;
        (bCar ? CarsNow : LampsNow)++;
        // Much tint and little glow: the material's own heart is white, and a tail lamp's streak has to be red.
        const float Shimmer = 1.f + .12f * FMath::Sin(Time * 7.f + I * 2.4f) * FMath::Sin(Time * 3.1f + I);
        if (S.GlowShown < 0.f) Glows[I]->SetVectorParameterValue(TEXT("Tint"), S.Tint * 8.f);
        if (const float Shown = Glow * Shimmer / 8.f; FMath::Abs(Shown - S.GlowShown) > .02f * FMath::Max(S.GlowShown, 0.f)) { S.GlowShown = Shown; Glows[I]->SetScalarParameterValue(TEXT("Glow"), Shown); }
        const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(Camera.Y - S.At.Y, Camera.X - S.At.X));
        const FVector2D Size(FMath::Min(FMath::Clamp(Away * .4, 150., 1000.), Away), FMath::Clamp(Away * .03, 45., bCar ? 90. : 130.));
        if (FVector::DistSquared(Place, S.PlaceShown) < 2. && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw, S.YawShown)) < .2 && FMath::Abs(Size.X - S.SizeShown.X) < 4.) continue;
        S.PlaceShown = Place;
        S.YawShown = Yaw;
        S.SizeShown = Size;
        Cards[I]->SetWorldTransform(FTransform(FRotator(0., Yaw, 0.), Place, FVector(Size.X / 100., Size.Y / 100., 1.)));
    }
    if (!bSaid && CarsNow + LampsNow > 0 && Time > 1.f)
    {
        bSaid = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_WETGLOW cars=%d lamps=%d of=%d wet=%.2f dark=%.2f"), CarsNow, LampsNow, FPalmBeachLook::LampCount(&World), Wet, Dark);
    }
}

FString UPalmWetGlow::Status() const
{
    int32 Now[2] = {};
    for (int32 I = 0; I < Streaks.Num(); ++I) if (Streaks[I].bUsed && Streaks[I].Share > 0.f) ++Now[I < ForCars ? 0 : 1];
    return FString::Printf(TEXT("car_streaks=%d lamp_streaks=%d useless=%d"), Now[0], Now[1], Useless.Num());
}
