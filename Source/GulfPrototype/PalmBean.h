#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"

class AActor;
class AGulfCharacter;
class UMaterialInterface;
class USceneComponent;
class UStaticMeshComponent;
class UWorld;

// A shop model and a held rig share the same eight baked sections. All
// dimensions are centimetres. Local +Z runs from the red binding to the tips.
struct FPalmBeanGrip
{
    using FParts = TArray<TWeakObjectPtr<UStaticMeshComponent>>;
    static constexpr int32 Links = 8;
    static constexpr double Link = 11.;
    static constexpr float Windup = .30f;
    static constexpr float Recovery = .34f;
    static constexpr float Cooldown = .75f;
    static constexpr float Damage = 12.f;
    static constexpr float Reach = 48.f;

    static bool Display(AActor& Owner, TConstArrayView<UMaterialInterface*> Skins, const FTransform& Root, FParts& Rack);
    static TSharedPtr<FPalmBeanGrip> Take(AGulfCharacter& Hero, USceneComponent& Camera, const FParts& Rack);
    void Store();
    void Swing(double Now, const FVector& AimPoint, bool bHasSurface);
    FVector TipAxis(FVector Wrist, FVector Forward, FVector Right) const;
    double SwingAt = -100.;

private:
    TWeakObjectPtr<AGulfCharacter> Carrier;
    TWeakObjectPtr<USceneComponent> View;
    FParts Parts;
    FDelegateHandle AfterTick;
    FVector Surface = FVector::ZeroVector;
    bool bGuided = false;
    FVector LastWrist = FVector::ZeroVector;
    FVector Drift = FVector::ZeroVector;
    bool bFresh = true, bFirst = false;
    void Pose(UWorld* World, ELevelTick TickType, float DeltaSeconds);
};
