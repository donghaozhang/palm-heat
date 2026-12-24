#pragma once

#include "CoreMinimal.h"
#include "PalmPaper.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSkyTraffic.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

// Above the roofs: a small plane that tows words along the beach by day and in the evening, an airship with lit words that goes round slowly, search lights that
// sweep behind the houses at night, and now and then the lamps of an airliner high up. palm.SkyTraffic 0 empties the sky.
UCLASS()
class GULFPROTOTYPE_API UPalmSkyTraffic : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSkyTraffic, STATGROUP_Tickables); }

    /** Brings one of them before the camera a few seconds from now. What: plane, ship or jet. */
    void Try(const FString& What);

private:
    enum class EStage : uint8 { Waits, Writes, Builds, Flies, Nothing };
    static constexpr int32 Joints = 6, Banners = 3;
    struct FBeam { TWeakObjectPtr<UStaticMeshComponent> Part; FVector Foot = FVector::ZeroVector; double Shift = 0.; };

    void Clear();
    bool Raise();               // the next step; true when it is done or has to wait
    bool Build();               // one thing a call; true when all is there
    UStaticMeshComponent* Hang(USceneComponent* On, UStaticMesh* Mesh, const FVector& At = FVector::ZeroVector);
    UMaterialInstanceDynamic* Halo(const FLinearColor& Tint, float Glow);
    void Plane(double Now, float Dt, const FVector& Eye);
    void Ship(double Now, float Dt, const FVector& Eye);
    void Jet(double Now, const FVector& Eye);
    void Beams(double Now, const FVector& Eye);
    void SendPlane(double Now, const FVector& Eye, double Cross, double After);
    FVector ShipAt(double Turn) const;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> PlaneRoot;
    UPROPERTY(Transient) TObjectPtr<USceneComponent> ShipRoot;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Screw;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> JetSteady;
    UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> JetBlinks;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Cloth;            // by banner and joint
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ShipLamps;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Words;              // of the airship
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ClothPaint;         // of the banners
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Card;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> BeamPaint;
    FPalmBlack Black;
    TArray<FBeam> Lights;
    FPalmPaper Paper;
    FRandomStream Dice{17};
    EStage Stage = EStage::Waits;
    FVector PlaneFrom = FVector::ZeroVector, Middle = FVector::ZeroVector, JetFrom = FVector::ZeroVector, JetWay = FVector::ForwardVector;
    double Began = -1., PlaneStart = -1., PlaneNext = 0., PlaneWay = 1., PlaneGone = 0., ShipTurn = 0., JetStart = -1., JetNext = 0.;
    float WordsShown = -1.f, ClothShown = -1.f, BeamShown = -1.f;
    int32 Step = 0, Banner = 0;
    bool bMiddle = false;
};
