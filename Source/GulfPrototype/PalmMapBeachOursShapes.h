#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmMapBeachOursShapes.generated.h"

class AActor;
class ULevel;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;
class UWorld;

UCLASS()
class GULFPROTOTYPE_API UPalmMapBeachOursShapes : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickable() const override { return bBegun; }
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    bool Begun() const { return bBegun; }
    bool IsOn() const { return bOn; }
    void Reload();
    void Census(const FString& House, const FString& Word);
    FString StatusLine() const;

private:

    struct FHid
    {
        TWeakObjectPtr<USceneComponent> Part;
        bool bWasHidden = false;
        bool bWasVisible = true;
        uint8 CollisionWas = 0;
        bool bPrimitive = false;
    };

    struct FMovedPiece
    {
        TWeakObjectPtr<USceneComponent> Root;
        FTransform Was = FTransform::Identity;
        uint8 MobilityWas = 0;
    };

    struct FFollow
    {
        int32 Mine = INDEX_NONE;
        TWeakObjectPtr<UMaterialInterface> From;
        FName FromParam, ToParam, BrightParam;
        float Shade = 1.f, Glow = 1.f;
        bool bBright = false;
    };

    struct FRoleRow
    {
        int32 Mine = INDEX_NONE;
        FString House, Role;
        FName Param;
        bool bLayer2 = false;
        float Shade = 1.f;

        bool bShipped = false;
        FLinearColor Shipped = FLinearColor::White;

    };

    void LevelAdded(ULevel* Level, UWorld* World);
    void Build(const TCHAR* Why);
    void Clear(const TCHAR* Why, bool bSay);
    void AskSigns(const TCHAR* Why);
    void FollowPaint();
    void PaintRoles(bool bForce);
    void Flash(bool bNowOn) const;

    void PutColour(int32 Index, FName Param, const FLinearColor& Value);
    void DayLook(bool bForce);
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> GroupNight;
    TArray<int32> GroupDay;
    TMap<int32, int32> DayTwin;
    bool bDay = false;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Groups;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> OwnMaterials;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Borrowed;
    UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Anchors;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> White;

    TArray<FHid> Hid;

    TArray<TWeakObjectPtr<UPrimitiveComponent>> Waiting;
    TArray<FMovedPiece> Moved;
    TArray<FFollow> Follows;
    TArray<FRoleRow> Roles;
    FString PaintSet;
    FDelegateHandle AddedHandle;
    bool bBegun = false, bOn = false, bLookAgain = false, bSaidOnce = false, bAnchorsWere = false, bPlantsWere = false;
    int32 Ticks = 0, Calm = 0, Builds = 0, PartLines = 0, Instances = 0, PartsTouch = 0, HousesBuilt = 0, LinesBad = 0;
    double LastKey = 0., LastBuildMs = 0.;
};
