#pragma once

#include "CoreMinimal.h"
#include "PalmRiftKit.h"
#include "PalmRiftLoom.h"

class AActor;
class AGulfCharacter;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UPrimitiveComponent;
class UStaticMeshComponent;
class UWorld;
struct FHitResult;

// One inert exhibit next to the practice bag. The street owns the components.
// Fracture, debris and scoring are downstream of a real melee contact.
struct FPalmRiftTank
{
    static TSharedPtr<FPalmRiftTank> Raise(AActor& Holder);
    UStaticMeshComponent* Foundation() const { return Parts[PalmRiftKit::Stand].Get(); }
    bool Owns(const UPrimitiveComponent* Candidate) const;
    bool Strike(AGulfCharacter& Hero, const FVector& Wrist, const FVector& Tip, double Now);
    void Tick(double Now);

    bool InReach(const FVector& At) const;
    bool CanRestore() const { return bResting; }
    bool Restore(AGulfCharacter& Hero);
    bool Busy() const { return Start >= 0. && !bResting; }

private:
    using FPanel = TWeakObjectPtr<UStaticMeshComponent>;
    FPanel Parts[PalmRiftKit::Count];
    TWeakObjectPtr<UMaterialInstanceDynamic> Edge[PalmRiftKit::Bands];
    TWeakObjectPtr<UInstancedStaticMeshComponent> Flakes;
    TWeakObjectPtr<UPointLightComponent> Flash;
    TWeakObjectPtr<UInstancedStaticMeshComponent> Sleeves, Copper;
    PalmRiftLoom::FLoom Loom;
    int32 Broken = 0;
    FTransform Dock = FTransform::Identity;
    FVector Contact = FVector::ZeroVector;
    double Start = -1., Delay = 0., Facing = 1.;
    double Travel[2] = {};
    int32 Hot = 0, Beats = 0;
    bool bResting = false;

    void Bank(int32 Half, double Out, double Angle);
    void Cue(UWorld& World, int32 Band);
    void Heat(UWorld& World, double Age);
    void Debris(double Age);
    void Flex(UWorld& World, double T);
    void Quiet();
};
