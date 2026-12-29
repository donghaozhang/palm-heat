#include "PalmMapBeachCar.h"

#include "PalmArmory.h"
#include "PalmMantisPawn.h"
#include "PalmMap.h"
#include "PalmRiftTank.h"
#include "PalmVehicle.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"

namespace
{
int32 GCsStreet = 1;
FAutoConsoleVariableRef CVarCsStreet(TEXT("palm.Map.CarStreet"), GCsStreet,
    TEXT("BEACH CS, on a map whose record has bCarStreet: 1 = a car nobody drives stands on its hand brake and a wheel that climbs a kerb takes a tyre's blow; 0 = build 47 on that map."),
    ECVF_Default);
int32 GCsTrace = 0;
FAutoConsoleVariableRef CVarCsTrace(TEXT("palm.Map.CarStreet.Trace"), GCsTrace,
    TEXT("BEACH CS: 1 = a line PALM_CS crash for every blocking contact of a road vehicle's box and PALM_CS wheel for every wheel that climbs a step."),
    ECVF_Default);

float GCsHold = 620.f;
FAutoConsoleVariableRef CVarCsHold(TEXT("palm.Map.CarStreet.Hold"), GCsHold,
    TEXT("BEACH CS: the hand brake of a car nobody drives, cm/s2 along its length (620 = the Space key's own, the default; 310 = a real one, 0.3 g on the rear axle)."),
    ECVF_Default);

float GCsLean = .5f;
FAutoConsoleVariableRef CVarCsLean(TEXT("palm.Map.CarStreet.Lean"), GCsLean,
    TEXT("BEACH CS: seconds a driven car must press on a parked car before its hand brake slips (0 = it never does)."),
    ECVF_Default);
const float LeanGap = .25f;
const float LeanPace = 250.f;
const float LeanPedal = .2f;

const float StepMin = 4.f;
const float StepMax = 26.f;

const float WheelBlow = .015f;
const float BlowMax = .06f;

const float CrashMin = 280.f;

FString ThingName(const FHitResult& Hit)
{
    const AActor* Actor = Hit.GetActor();
    const UPrimitiveComponent* Thing = Hit.GetComponent();
    const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Thing);
    return FString::Printf(TEXT("%s.%s"), Actor ? *Actor->GetName() : TEXT("none"),
        Mesh && Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : Thing ? *Thing->GetName() : TEXT("none"));
}

void SayStart(const UWorld* World)
{
    static TWeakObjectPtr<const UWorld> Said;
    if (!World || Said.Get() == World) return;
    Said = World;
    UE_LOG(LogTemp, Display, TEXT("PALM_CS start map=%s car_street=%d state=%d hand_brake=1 hold_cms2=%.0f lean_s=%.2f lean_pace_kmh=%.1f wheel_blow=%.3f blow_max=%.3f step_cm=%.1f..%.1f crash_feedback=%d wanted_rises=%d"),
        *World->GetMapName(), PalmMap::Of(World).bCarStreet ? 1 : 0, GCsStreet, GCsHold, GCsLean, LeanPace * .036f, WheelBlow, BlowMax, StepMin, StepMax,
        FPalmBeachCar::CrashFeedback(World) ? 1 : 0, PalmMap::Of(World).bWantedRises ? 1 : 0);
}

bool GivesWay(const TSharedPtr<FPalmBeachCarState>& State, double Now)
{
    return GCsLean > 0.f && State.IsValid() && Now - State->LeanLast < LeanGap && State->LeanLast - State->LeanFrom >= GCsLean;
}
}

bool FPalmBeachCar::Street(const UWorld* World)
{
    return World && PalmMap::Of(World).bCarStreet;
}

bool FPalmBeachCar::CrashFeedback(const UWorld* World)
{
    return Street(World);
}

bool FPalmBeachCar::HandBrake(const APalmVehicle& V)
{

    return GCsStreet != 0 && !V.Driver && V.Route.IsEmpty() && !V.bPatrolUnit && !V.bResponding;
}

FVector FPalmBeachCar::Park(APalmVehicle& V, float Dt, const FVector& Forward, float RearContact)
{
    if (!HandBrake(V)) return FVector::ZeroVector;
    const UWorld* World = V.GetWorld();
    const float U = float(FVector::DotProduct(V.Road.Velocity, Forward));
    const bool bGives = World && GivesWay(V.BeachCar, World->GetTimeSeconds());

    const float Share = bGives ? FMath::Clamp(FMath::Abs(U) / (LeanPace * .5f) - 1.f, 0.f, 1.f) : 1.f;

    const float Take = FMath::Min(FMath::Abs(U), GCsHold * Share * FMath::Clamp(RearContact, 0.f, 1.f) * Dt);
    V.Road.Velocity -= Forward * (FMath::Sign(U) * Take);
    if (bGives && !V.BeachCar->bGaveWay)
    {
        V.BeachCar->bGaveWay = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_CS lean id=%s gives_way=1 after_s=%.2f kmh=%.1f hold_cms2=%.0f frame=%llu"),
            *V.ModelId, float(V.BeachCar->LeanLast - V.BeachCar->LeanFrom), FMath::Abs(U) * .036f, GCsHold, (unsigned long long)GFrameCounter);
    }
    else if (!bGives && V.BeachCar.IsValid()) V.BeachCar->bGaveWay = false;
    return bGives ? V.Road.Velocity : FVector::ZeroVector;
}

void FPalmBeachCar::Wheels(APalmVehicle& V, float Dt)
{
    if (!V.BeachCar.IsValid())
    {
        V.BeachCar = MakeShared<FPalmBeachCarState>();
        SayStart(V.GetWorld());
    }
    FPalmBeachCarState& S = *V.BeachCar;
    float Loss = 0.f, Highest = 0.f;
    int32 Climbed = 0;
    const float Pace = float(V.Road.Velocity.Size2D());
    for (int32 I = 0; I < V.RoadWheels.Num() && I < 4; ++I)
    {
        const auto& Wheel = V.RoadWheels[I];
        if (Wheel.SupportNormal.Z <= .58f) continue;
        const float Level = float(Wheel.SupportPoint.Z);

        if (S.bWheelKnown[I] && Wheel.SupportNormal.Z > .985f)
        {
            const float Rise = Level - S.WheelLevel[I];
            if (Rise > StepMin && Rise <= StepMax)
            {
                ++Climbed;
                Highest = FMath::Max(Highest, Rise);
                Loss += WheelBlow * FMath::Min(1.f, Rise / 15.f);
            }
        }
        S.WheelLevel[I] = Level;
        S.bWheelKnown[I] = true;
    }
    if (!Climbed) return;
    S.Blows += Climbed;
    const float Before = Pace * .036f;
    if (GCsStreet != 0 && Pace > 60.f) V.Road.Velocity -= V.Road.Velocity.GetSafeNormal2D() * (Pace * FMath::Min(Loss, BlowMax));
    if (GCsTrace != 0)
        UE_LOG(LogTemp, Display, TEXT("PALM_CS wheel id=%s climbed=%d rise_cm=%.1f kmh=%.1f>%.1f state=%d blows=%d driver=%d frame=%llu"),
            *V.ModelId, Climbed, Highest, Before, float(V.Road.Velocity.Size2D()) * .036f, GCsStreet, S.Blows, V.Driver ? 1 : 0, (unsigned long long)GFrameCounter);
}

// Log only: a road vehicle against the tank, driven or left standing, however
// slowly. The tank counts only what its own tracks run into, and the crash
// line below starts at CrashMin.
void FPalmBeachCar::Tank(const APalmVehicle& V, const FHitResult& Hit)
{
    // Nobody reads it in an ordinary game: only a scripted run writes it.
    static const bool bTold = FCString::Strifind(FCommandLine::Get(), TEXT("-PalmPlaytest=")) != nullptr;
    const UPrimitiveComponent* Thing = Hit.GetComponent();
    if (!bTold || !Hit.bBlockingHit || !Thing || !V.BeachCar.IsValid()) return;
    const APalmMantisPawn* Driven = Cast<APalmMantisPawn>(Hit.GetActor());
    if (!Driven)
    {
        if (Thing->GetCollisionObjectType() != ECC_WorldDynamic) return;
        const FPalmArmory* Shop = FPalmArmory::Find(V.GetWorld());
        if (!Shop || !Shop->Exhibit || !Shop->Exhibit->Owns(Thing)) return;
    }
    const float Into = -float(FVector::DotProduct(V.Road.Velocity, Hit.ImpactNormal.GetSafeNormal2D()));
    FPalmBeachCarState& S = *V.BeachCar;
    const double Now = V.GetWorld()->GetTimeSeconds();
    if (Now - S.TankAt < .5 && Into < S.TankInto + 100.f) return;
    S.TankAt = Now;
    S.TankInto = Into;
    const FVector At = V.GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_TANKHIT car=%s id=%s drive=%d into_kmh=%.1f kmh=%.1f tank_kmh=%.1f traffic=%d n=(%.2f,%.2f,%.2f) pen=%d at=(%.0f,%.0f,%.1f) contact=(%.0f,%.0f,%.1f) t=%.3f frame=%llu"),
        *V.GetName(), *V.ModelId, Driven ? 1 : 0, Into * .036f, float(V.Road.Velocity.Size2D()) * .036f, Driven ? float(Driven->GetVelocity().Size2D()) * .036f : 0.f,
        V.IsInTraffic() ? 1 : 0, Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z, Hit.bStartPenetrating ? 1 : 0, At.X, At.Y, At.Z,
        Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Now, (unsigned long long)GFrameCounter);
}

void FPalmBeachCar::Met(APalmVehicle& V, const FHitResult& Hit)
{
    const UWorld* World = V.GetWorld();
    if (!World) return;
    Tank(V, Hit);

    if (GCsLean > 0.f)
        if (APalmVehicle* Other = Cast<APalmVehicle>(Hit.GetActor()))
            if (HandBrake(*Other) && (V.Driver ? FMath::Abs(V.Throttle) > LeanPedal : GivesWay(V.BeachCar, World->GetTimeSeconds())))
            {
                if (!Other->BeachCar.IsValid()) Other->BeachCar = MakeShared<FPalmBeachCarState>();
                const double At = World->GetTimeSeconds();
                if (At - Other->BeachCar->LeanLast > LeanGap) Other->BeachCar->LeanFrom = At;
                Other->BeachCar->LeanLast = At;
            }
    const FVector N = Hit.ImpactNormal.GetSafeNormal2D();
    const float Into = N.IsNearlyZero() ? 0.f : -float(FVector::DotProduct(V.Road.Velocity, N));
    if (GCsTrace == 0 && (Into < CrashMin || Hit.ImpactNormal.Z > .55f)) return;
    if (!V.BeachCar.IsValid()) V.BeachCar = MakeShared<FPalmBeachCarState>();
    FPalmBeachCarState& S = *V.BeachCar;
    const double Now = World->GetTimeSeconds();
    if (GCsTrace == 0 && Now - S.LastLine < .5) return;
    S.LastLine = Now;
    ++S.Crashes;
    const UPrimitiveComponent* Thing = Hit.GetComponent();
    const TCHAR* What = Hit.ImpactNormal.Z > .55f ? TEXT("ground") : Cast<APalmVehicle>(Hit.GetActor()) ? TEXT("vehicle") :
        Cast<ACharacter>(Hit.GetActor()) ? TEXT("person") : Thing && Thing->GetCollisionObjectType() == ECC_WorldStatic ? TEXT("static") : TEXT("other");
    const FVector At = V.GetActorLocation();
    UE_LOG(LogTemp, Display, TEXT("PALM_CS crash id=%s kmh=%.1f into_kmh=%.1f what=%s on=%s n=(%.2f,%.2f,%.2f) pen=%d at=(%.0f,%.0f,%.1f) contact=(%.0f,%.0f,%.1f) over_wheels_cm=%.0f driver=%d state=%d n_of_car=%d frame=%llu"),
        *V.ModelId, float(V.Road.Velocity.Size2D()) * .036f, Into * .036f, What, *ThingName(Hit), Hit.ImpactNormal.X, Hit.ImpactNormal.Y, Hit.ImpactNormal.Z,
        Hit.bStartPenetrating ? 1 : 0, At.X, At.Y, At.Z, Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z, Hit.ImpactPoint.Z - (At.Z - V.GroundOffset),
        V.Driver ? 1 : 0, GCsStreet, S.Crashes, (unsigned long long)GFrameCounter);
}
