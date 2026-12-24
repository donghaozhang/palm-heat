#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarLights.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The strings of small lights round the palms, as they look from further away. A bulb is four centimetres across: from some thirty metres on that is less than a
// dot of the picture, the renderer leaves out turn after turn, and a street of lit palms was dark fifty metres ahead. So from there on a palm wears a ribbon of
// light on the same turns, then a wider one, then a sleeve round the whole trunk, each of them so much fainter that the palm gives as much light as its bulbs do.
// The strings themselves stay as they are. What is made here takes their own material: it has their colour and sways with the trunk.
// From the dusk to the morning only, for by day the ribbons would be darker than the bark. palm.FarLights 0 takes all of it away.
UCLASS()
class GULFPROTOTYPE_API UPalmFarLights : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFarLights, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Builds, Stands, Nothing };
    struct FGlow { FLinearColor Colour; float Bright = 0.f; };                                                  // as the string has it
    struct FGroup { int32 Kind = 0, Glow = 0; double Low = 0., High = 0.; TArray<FTransform> At; };             // the palms of one kind and colour
    struct FPart { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; int32 Step = 0; float From = 0.f; TArray<FVector> Where; };
    struct FWatch { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Slot = 0, Glow = 0; };                     // a string, and which of its paints shines

    void Clear();
    void Plan();
    bool Build();               // one part a call; true when all of them are there
    void Put(UStaticMesh* Mesh, int32 Glow, int32 Step, const TArray<FTransform>& At, TArray<FVector>&& Where);
    UMaterialInstanceDynamic* Skin(int32 Glow, int32 Step);
    void Show(const FVector& Eye);
    bool Painted(int32 Many);   // true when one of the next strings has been given another colour since

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Sources;            // by colour, the material of the string
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;        // by colour and step
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Sleeve;
    FPalmBlack Black;
    TArray<FGlow> Glows;
    TArray<FGroup> Groups;
    TArray<FPart> Parts;
    TArray<FWatch> Watched;
    EStage Stage = EStage::Waits;
    FVector Looked = FVector(1.e9);
    double Began = -1., Seconds = 0., WatchAt = 0.;
    float Bright = 1.f, Wind = 0.f, Dark = -1.f;
    int32 Next = 0, Palms = 0, Pieces = 0, Triangles = 0, WatchNext = 0;
    bool bTold = false;
};
