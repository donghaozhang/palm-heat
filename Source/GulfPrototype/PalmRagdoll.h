#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"

class AActor;
class ACharacter;
class UPhysicsAsset;
struct FPalmMotionDriver;

struct FPalmRagdoll
{

    bool Begin(ACharacter& Body, const FVector& Velocity, const FVector& ChestMore);

    void Follow(ACharacter& Body, float Dt, float RestCm, float RestSeconds, float SimMost);

    bool Rise(ACharacter& Body, FPalmMotionDriver& Motion, float BlendSeconds);
    static void ShowNow(ACharacter& Body);
    /** How a limp body lies: every bone in the world. True: on his back. */
    static bool Lies(const ACharacter& Body, TArray<FTransform>& Bones);
    static UPhysicsAsset* Bodies();             // the limbs everybody falls with
    bool IsLimp() const { return bLimp; }
    bool IsAsleep() const { return bAsleep; }
    float Seconds() const { return Age; }
    const FVector& HipsNow() const { return Hips; }
    float LowestHips() const { return Lowest; }
    bool WasPutBack() const { return bPutBack; }

private:
    bool bLimp = false, bAsleep = false, bPutBack = false;
    float Age = 0.f, Still = 0.f, Lowest = 0.f;
    FVector Hips = FVector::ZeroVector, Fell = FVector::ZeroVector, Rest = FVector::ZeroVector;

    TWeakObjectPtr<AActor> Floor;
    void LayFloor(ACharacter& Body, const FVector& Toward);
    FVector MeshLocation = FVector::ZeroVector;
    FRotator MeshRotation = FRotator::ZeroRotator;
    ECollisionEnabled::Type CapsuleCollision = ECollisionEnabled::QueryAndPhysics;
    int32 KinematicUpdate = 0;
    bool bRateOptimizations = false;
};
