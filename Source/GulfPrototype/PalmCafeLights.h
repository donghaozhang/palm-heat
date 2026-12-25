#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCafeLights.generated.h"

class AActor;
class ULevel;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

// The terraces along the road by the sea in the evening: a ring of small bulbs under the edge of every open umbrella, and a candle on every table.
// They are copies of two shapes made here. Where a car or a blast moves the umbrella or the table, its light goes out. Which meshes of the map are meant stands
// in the table PalmMapBeach_Dress.inl; without rows nothing is done. Below the nearest umbrellas a soft
// patch of light lies on the ground: a card that shines, for real lamps are too dear at night. palm.CafeLights 0 takes them away.
UCLASS()
class GULFPROTOTYPE_API UPalmCafeLights : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it looks for them behind the black picture
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCafeLights, STATGROUP_Tickables); }

private:
    struct FSearch { TWeakObjectPtr<ULevel> Level; int32 Next = 0; };
    struct FSpot { TWeakObjectPtr<UStaticMeshComponent> On; FTransform At, Hung; TWeakObjectPtr<UInstancedStaticMeshComponent> Part; int32 Index = INDEX_NONE; bool bTable = false, bGone = false; };       // At: of the umbrella or the table; Hung: of its light
    struct FPool { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Spot = INDEX_NONE; float Level = 0.f, Glow = -1.f; };
    static bool Stands(const FSpot& Spot);
    static int32 TintOf(const FSpot& Spot);
    static constexpr int32 Tints = 3;

    void LevelAdded(ULevel* Level, UWorld* World);
    void Look(int32 Actors);
    void Clear();
    bool PutUp();                   // one part a call; true when all are up
    void Watch();                   // some of them: are they still where they were
    void Shine();
    void Light(float DeltaSeconds, double Now);
    void Faces(float DeltaSeconds, double Now);     // the nearest candles are lamps

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Ring;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Candle;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Paints;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Bulbs;        // two by tint
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Flame;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Glass;                // round the flame
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> PoolGlows;    // one for each patch
    FPalmBlack Black;
    TArray<FSearch> Searches;
    TArray<FSpot> Spots;
    TArray<FPool> Pools;
    TArray<int32, TInlineAllocator<12>> Best;
    FDelegateHandle Added;
    float Shown = -1.f, FlameShown = -1.f;
    double Began = -1., ShineAt = 0., ChooseAt = 0.;
    int32 Next = 0, WatchNext = 0;
    bool bOn = false, bUp = false, bFew = false, bCandles = true;
    struct FGleam { TWeakObjectPtr<UPointLightComponent> Lamp; int32 Spot = INDEX_NONE; float Level = 0.f, Shown = -1.f; };
    TArray<FGleam> Gleams;
    TArray<int32, TInlineAllocator<4>> Tables;      // the nearest, by Spots
    FVector HotAt = FVector::ZeroVector;            // where something blew up, and until when things fly about there
    double HotUntil = 0., TablesAt = 0.;
    uint32 Heard = 0;
};
