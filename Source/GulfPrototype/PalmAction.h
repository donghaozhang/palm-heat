#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PalmAction.generated.h"

class AGulfCharacter;
class UProjectileMovementComponent;
class USphereComponent;
class UStaticMeshComponent;

namespace PalmAction
{
    void Sound(AActor* Source, FName ID, float Volume = 1.f);
    FVector Floor(UWorld* World, FVector Position, float Lift, const AActor* Ignore = nullptr);
    UStaticMesh* EquipmentMesh(FName ID);
    /** A small effect that stands where it is, from the rows of that name in the effects' table. Way: where its X points. */
    void Effect(const UObject* World, FName Rows, const FVector& At, const FVector& Way, float Seconds);
    /** Kills who stands within three metres, hurts who stands within six. The player on foot is only hurt: his own grenade at his feet does not end the game. */
    void BlastDamage(UWorld* World, const FVector& Where, TArray<AActor*> Spared, AActor* Causer, AController* By);
}

UCLASS()
class GULFPROTOTYPE_API APalmArcadeProjectile : public AActor
{
    GENERATED_BODY()
public:
    APalmArcadeProjectile();

    static void Launch(AGulfCharacter* Hero, const FVector& Location, const FVector& Direction, bool bLob, const TArray<AActor*>* Through = nullptr);
    virtual void Tick(float DeltaSeconds) override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved,
        FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;
private:
    UPROPERTY() TObjectPtr<USphereComponent> Sphere;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY() TObjectPtr<UProjectileMovementComponent> Motion;
    bool bBounce = false, bFinished = false;
    float Remaining = 1.8f, LastKnock = -10.f;
    TArray<TWeakObjectPtr<AActor>> Passed;
    void Burst(const FHitResult* On = nullptr);
};

UCLASS()
class GULFPROTOTYPE_API APalmPickup : public AActor
{
    GENERATED_BODY()
public:
    APalmPickup();
    void SetItem(FName Item);
    FName GetItem() const { return Kind; }
    virtual void NotifyActorBeginOverlap(AActor* Other) override;
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY() TObjectPtr<USphereComponent> Collision;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    FName Kind = TEXT("cash");
    float Wait = 0.f;
};
