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
struct FPalmMantisParts;
class APalmMantisPawn;
struct FHitResult;

// One Mantis next to the practice bag. The street keeps its parked panels.
// Fracture, debris and scoring are downstream of a real melee contact.
struct FPalmRiftTank
{
    static TSharedPtr<FPalmRiftTank> Raise(AActor& Holder);
    UStaticMeshComponent* Foundation() const { return Parts[PalmRiftKit::Stand].Get(); }
    bool Owns(const UPrimitiveComponent* Candidate) const;
    bool Strike(AGulfCharacter& Hero, const FVector& Wrist, const FVector& Tip, double Now);
    void Tick(double Now);

    bool InReach(const FVector& At) const;
    bool CanDrive() const { return Moving && Start < 0. && !bOnRoad; }
    bool Piloted() const { return bOnRoad; }
    bool CanRestore() const { return bResting; }
    bool Restore(AGulfCharacter& Hero);
    bool Busy() const { return Start >= 0. && !bResting; }

private:
    friend class APalmMantisPawn;
    TSharedPtr<FPalmMantisParts> Moving;
    bool bOnRoad = false;
    void Parked(bool Visible, const FTransform& At);

    // The original launch orientation is the local frame for all the
    // fracture work. At the shop this rotation is the identity.
    FQuat Basis() const { return Dock.GetRotation() * FRotator(0.,90.,0.).Quaternion(); }
    FVector Relative(const FVector& Point) const { return Basis().UnrotateVector(Point-Dock.GetLocation()); }
    FVector Axis(const FVector& V) const { return Basis().RotateVector(V); }
    FVector Place(const FVector& Offset) const { return Dock.GetLocation()+Axis(Offset); }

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
