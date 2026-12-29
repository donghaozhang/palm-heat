#pragma once

#include "CoreMinimal.h"
#include "PalmPicture.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoadDetail.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;
class UTexture2D;

// What one sees of a road from a bonnet's height and not from the end of the street, which is what UPalmRoadWear paints. The stones in the asphalt and the holes where some
// are gone; patches with their seams of tar, cracks, old oil; the kerb with its paint knocked off and rubbed by tyres, silt and leaves in the gutter and the dark line where
// the two meet; and sand and grass that creep over the edge of the pavement where a lawn begins. The pictures are files in Resources/PalmDetail, painted from CC0 scans by
// Tools/Roads/road.py. All of it is flat paint near the camera only, under the water of the rain. palm.RoadDetail 0 = none of it.
UCLASS()
class GULFPROTOTYPE_API UPalmRoadDetail : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmRoadDetail, STATGROUP_Tickables); }

    FString Status() const;
    static float Joints();                      // how much deeper the joints of the pavement are, for whoever paints it anew

private:
    enum EPart { Grain, Marks, Kerbs, Verges, Parts };
    static constexpr int32 Pictures = 8;        // the grain, four marks, two kerbs, the verge
    struct FFiles { PalmPicture::FSizes Colour[Pictures], Normal[Pictures]; bool Has[Pictures] = {}; float Took = 0.f; TAtomic<bool> bDone{false}; };
    // A stone of the kerb of the map: the back of its middle, the way to the road, half its length, how far behind it the pavement ends.
    struct FStone { FVector At, Road; float Half = 0.f, Back = 0.f; int8 Lawn = -1; };
    struct FWish { uint32 Key = 0; int32 Picture = 0; FTransform Place; float Fade = 0.f, TileU = 0.f, TileV = 0.f; double Away = 0.; };
    struct FSlot { uint32 Key = 0; float Set = -2.f, Fade = 0.f; int32 Picture = 0; bool bCut = false; };
    struct FPool { TArray<FSlot> Slots; int32 First = 0; };

    bool Begin(UWorld& World);
    bool Load();
    void FindStones(UWorld& World);
    bool Lawn(FStone& Stone) const;
    void Choose(const FVector& Eye);
    void Put(EPart Part, TArray<FWish>& Wishes);
    void Relief(bool bOurs);
    void Under(float Wet);
    void Clear(const TCHAR* Why);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Base;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Smooth;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Colours;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Normals;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;
    UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Deeper;     // the pavement's own paint with deeper joints
    // In the rain: an old crack that goes on under newer asphalt, in two pictures, what is beside that and what is under it.
    struct FHalves;
    static constexpr int32 Cuts = 8;
    struct FCut { uint32 Key = 0; double Used = 0.; };
    FCut Cut[Cuts];
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Outer;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Inner;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Beneath;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> BeneathLooks;
    TSharedPtr<const PalmPicture::FSizes, ESPMode::ThreadSafe> Whole[4];        // the marks as they are, all but the oil
    TSharedPtr<FHalves, ESPMode::ThreadSafe> Halving;
    TMap<uint32, int32> Bare;                 // those that lie clear of it, and what had been painted when that was asked
    bool bUnder = false;
    struct FWalk { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Slot = 0; TWeakObjectPtr<UMaterialInterface> Was; TWeakObjectPtr<UMaterialInstanceDynamic> Ours; };
    TArray<FWalk> Walks;
    TArray<FStone> Stones;
    FPool Pools[Parts];
    TSharedPtr<FFiles, ESPMode::ThreadSafe> Files;
    FPalmBlack Black;
    int32 Hung = 0, Looked = 0;
    float NextChoice = 0.f, NextLook = 0.f, Show = 0.f, WetShown = 0.f, DarkShown = -1.f;
    bool bOn = false, bMissing = false, bReady = false, bSaid = false, bRelief = false;
    int32 WalkAt = 0;
};
