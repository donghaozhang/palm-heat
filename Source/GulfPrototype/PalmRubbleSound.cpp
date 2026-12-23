#include "PalmRubbleSound.h"
#include "PalmSound.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
// Slowed down this much, the three and a half seconds of the big explosion are eight seconds of a house coming down. The engine goes no lower than .4.
constexpr float Roar = .42f;
constexpr double FallGap = 1.5, PaneGap = .35;
constexpr int32 FewestToHear = 20;
constexpr double SmallestToHear = 45., Largest = 300.;

double Now(const UObject* World) { const UWorld* In = World ? World->GetWorld() : nullptr; return In ? In->GetTimeSeconds() : -1.; }
}

void FPalmRubbleSound::Load(const UObject* World)
{
    for (const TCHAR* Name : { TEXT("explosion_big"), TEXT("explosion_small"), TEXT("impact_concrete"), TEXT("impact_wood"), TEXT("glass_break"), TEXT("car_crash_heavy"), TEXT("metal_crunch") })
        UPalmSound::Find(World, Name);
}

void FPalmRubbleSound::Fall(const UObject* World, const FVector& At, int32 Pieces, bool bHouse)
{
    const double T = Now(World);
    if (T < NextFall || Pieces < FewestToHear) return;
    NextFall = T + FallGap;
    if (bHouse)
    {
        UPalmSound::Play(World, TEXT("explosion_big"), At, 1.f, Roar);
        FTimerHandle Later;
        World->GetWorld()->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(World, [World, At] { UPalmSound::Play(World, TEXT("explosion_small"), At, .8f, .5f); }), .3f, false);
    }
    else UPalmSound::Play(World, TEXT("explosion_small"), At, FMath::GetMappedRangeValueClamped(FVector2f(FewestToHear, 400.f), FVector2f(.3f, .85f), float(Pieces)), .5f);
    UE_LOG(LogTemp, Display, TEXT("PALM_RUBBLE fall pieces=%d house=%d t=%.2f"), Pieces, bHouse ? 1 : 0, T);
}

void FPalmRubbleSound::Land(const UObject* World, const FVector& At, double Size, double Jolt, bool bWood)
{
    const double T = Now(World);
    if (T < NextLand || Size < SmallestToHear) return;
    NextLand = T + FMath::FRandRange(.06, .16);
    const double Big = FMath::Clamp((Size - SmallestToHear) / (Largest - SmallestToHear), 0., 1.);
    UPalmSound::Play(World, bWood ? TEXT("impact_wood") : TEXT("impact_concrete"), At, float(FMath::Lerp(.35, 1., Big) * FMath::Clamp(Jolt / 900., .4, 1.)),
        float(FMath::Lerp(.95, .45, FMath::Sqrt(Big)) * FMath::FRandRange(.94, 1.06)), UPalmSound::Street);
}

void FPalmRubbleSound::Panes(const UObject* World, const FVector& At, int32 Count)
{
    const double T = Now(World);
    if (T < NextPanes || Count < 1) return;
    NextPanes = T + PaneGap;
    UPalmSound::Play(World, TEXT("glass_break"), At, FMath::Clamp(.4f + Count * .05f, .4f, 1.f), FMath::FRandRange(.9f, 1.05f), UPalmSound::Street);
}

void FPalmRubbleSound::Ram(const UObject* World, const FVector& At, double Pace, bool bThrough, bool bCrash)
{
    const float Hard = float(FMath::Clamp(Pace / 2200., .4, 1.));           // 2200 cm/s: 80 km/h
    UPalmSound::Play(World, TEXT("impact_concrete"), At, bThrough ? Hard : .5f * Hard, bThrough ? .55f : .85f, UPalmSound::Street);
    if (!bThrough || !bCrash) return;
    UPalmSound::Play(World, TEXT("car_crash_heavy"), At, Hard, .8f);
    UPalmSound::Play(World, TEXT("metal_crunch"), At, .7f * Hard, .9f);
}
