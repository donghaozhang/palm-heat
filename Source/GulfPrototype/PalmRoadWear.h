#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoadWear.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
namespace PalmWearPaint { struct FJob; }

// What years of cars leave on a road. The map has painted lines on two of its streets; the others were one clean dark plate from kerb to kerb, half of the picture for
// whoever drives there. Every straight piece of road near the camera gets a picture: tracks the wheels have polished, the dark strip where engines drip, cracks filled
// with tar, patches, rubber where somebody braked late, soot along the kerb. Where the map has no lines there are two worn yellow ones in the middle and white corners
// for the parked cars. The lanes say where. Another thread paints the pictures, one after the other, the nearest first.
UCLASS()
class GULFPROTOTYPE_API UPalmRoadWear : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and a camera may fly about in the pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmRoadWear, STATGROUP_Tickables); }

    FString Status() const;

private:
    static constexpr int32 Most = 8, Kept = 12;        // pictures up at once; and pictures there are, so that a cut back to where the camera was finds its street
    struct FPiece { int32 Road = INDEX_NONE; float Away = 0.f, Show = 0.f, Set = -2.f; bool bPainted = false, bWanted = false; TArray<FVector3f> Iron; };

    bool Begin(UWorld& World);
    void FindLines(UWorld& World);      // which roads the map has painted lines on
    void Choose(const FVector& Camera, bool bLate);
    void Start(int32 Slot, int32 Road);
    void Collect();
    void Detail(const FVector& Camera);
    void Clear(const TCHAR* Why);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Maps;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Smooth;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Level;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Base;
    // Two shared iron textures. Only the closest drains and covers get relief.
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Metal;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> MetalLooks;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> IronMaps;
    TArray<FPiece> Pieces;
    TArray<bool> Lined, Driven;         // one for each road: the map has painted lines on it; a lane runs along it
    TSharedPtr<PalmWearPaint::FJob, ESPMode::ThreadSafe> Painting;
    FPalmBlack Black;
    int32 PaintSlot = INDEX_NONE, Hung = 0;
    float NextChoice = 0.f, WetShown = 0.f;
    bool bOn = false, bMissing = false;
};
