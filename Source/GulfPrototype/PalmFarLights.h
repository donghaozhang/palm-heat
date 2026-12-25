#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarLights.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The strings of lights round the palms, as they look from further away. A tube is less than two centimetres thick and a bulb four across: from some thirty and some
// fifty metres on that is less than a dot of the picture, the renderer leaves out turn after turn, and a street of lit palms was dark further ahead. So from there on
// a palm wears a ribbon of light on the same turns, faint at first, where the string itself still shows, then wider ones, then a sleeve round the whole trunk, each of
// them so much fainter that the palm goes on giving the light its string does. What is made here takes the strings' own material: it has their colour and sways with
// the trunk. From the dusk to the morning only, for by day the ribbons would be darker than the bark; and by day the strings are switched off, which burnt at noon.
// palm.FarLights 0 takes all of it away and leaves the strings as the map has them.
UCLASS()
class GULFPROTOTYPE_API UPalmFarLights : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFarLights, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Builds, Stands, Nothing };
    struct FGlow { FLinearColor Colour; float Bright = 0.f; bool bTube = false; };                              // as the string has it: a tube, or bulbs on a wire
    struct FGroup { int32 Kind = 0, Glow = 0; double Low = 0., High = 0.; float From = 0.f; TArray<FTransform> At; };   // the palms of one kind and colour; how dark it is when they come on
    struct FPart { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; int32 Step = 0; bool bTube = false; float From = 0.f; TArray<FVector> Where; };
    struct FWatch { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Slot = 0, Glow = 0; float From = 0.f; bool bOff = false; };    // a string, which of its paints shines, and whether it is off for the day

    void Clear();
    void Plan();
    bool Build();               // one part a call; true when all of them are there
    void Put(UStaticMesh* Mesh, int32 Glow, int32 Step, float From, const TArray<FTransform>& At, TArray<FVector>&& Where);
    UMaterialInstanceDynamic* Skin(int32 Glow, int32 Step);
    void AfterCamera(UWorld* World, ELevelTick TickType, float DeltaSeconds);
    void Show(const FVector& Eye);
    void Switch();              // the strings themselves, off by day
    bool Painted(int32 Many);   // true when one of the next strings has been given another colour since, or when some have come or gone

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Sources;            // by colour, the material of the string
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;        // by colour and step
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;                    // the ribbons, as Shapes names them
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Sleeve;
    FPalmBlack Black;
    TArray<FGlow> Glows;
    TArray<FGroup> Groups;
    TArray<FPart> Parts;
    TArray<FWatch> Watched;
    TArray<int32> Shapes;
    FDelegateHandle After;
    EStage Stage = EStage::Waits;
    FVector Looked = FVector(1.e9);
    double Began = -1., Seconds = 0., WatchAt = 0.;
    float Bright = 1.f, Wind = 0.f, Edge = 1.f, Dark = -1.f;
    int32 Next = 0, Palms = 0, Pieces = 0, Triangles = 0, WatchNext = 0, Wounds = 0, Off = 0;
    bool bTold = false;
};
