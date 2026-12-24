#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarTown.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The town behind the streets. Where the map ends there was a flat black edge under the sky, and at night not one window was lit in a hundred houses, for their
// windows are only painted on the walls. Here more of the map's own far houses are put up beyond the walls, and after dark some of the painted windows, exactly on
// their places, get a room with a light in it or a lit curtain. Which windows and where the houses stand is in the table PalmMapBeach_Far.inl; without rows
// nothing is done. All of it is a few parts with many copies each, without shadows. palm.FarTown 0 takes it away.
UCLASS()
class GULFPROTOTYPE_API UPalmFarTown : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFarTown, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Looks, Houses, Lights, Parts, Stands, Nothing };
    struct FKind { FName Mesh; int32 First = 0, Count = 0; TArray<TWeakObjectPtr<UStaticMeshComponent>> There; };        // First, Count: of its windows
    struct FHouse { FTransform At; int32 Kind = 0; bool bAdded = false; };
    struct FBlock { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; TWeakObjectPtr<UStaticMeshComponent> Like; };   // added houses, and the one whose paint they wear
    struct FLights { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; int32 Lit = 0; };

    void Clear();
    void Plan();
    bool Look();                // some actors a call; true when all have been looked at
    bool Raise();               // one kind of house a call; true when all stand
    bool Choose();              // some houses a call; true when every window has been dealt with
    bool Light();               // one part a call; true when all are there
    bool Step();
    UMaterialInstanceDynamic* Glow(int32 Lit);
    void Show(float DeltaSeconds);
    void Shine(int32 Lit);
    void Follow();

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Glows;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Room;
    FPalmBlack Black;
    TArray<FKind> Kinds;
    TArray<FHouse> Houses;
    TArray<TArray<FTransform>> Lit;
    TArray<FBlock> Blocks;
    TArray<FLights> Lamps;
    TArray<float> Levels;       // by kind of light, how far it has come on
    FVector Middle = FVector::ZeroVector;
    EStage Stage = EStage::Waits;
    double Began = -1., Seconds = 0., FollowAt = 0.;
    float Bright = 1.f, Dark = -1.f, Hour = -1.f;
    int32 LevelNow = 0, Next = 0, Found = 0, Windows = 0;
    bool bWindows = true, bTold = false;
};
