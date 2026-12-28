#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetWater.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
namespace PalmWaterPaint
{
struct FPicture;
// For whoever else paints on roads.
float Noise(float X, float Y, uint32 Seed);                             // smooth hills between about -1 and 1
float Layers(float X, float Y, uint32 Seed, int32 Count);               // the same with finer and finer ones on them
UTexture2D* Hang(const TArray<TArray<uint8>>& Mips, FIntPoint Size, EPixelFormat Format, bool bColour);
UTexture2D* Plain(FColor Colour);
}

// The water that lies on the streets in the rain. Every street round the camera gets a picture of how deep it can stand at each place: a film that is thin where the
// wheels run and uneven everywhere else, pools in the hollows, and along the kerbs a strip that swells and narrows. One number says how much water there is. It comes up
// out of the deepest places, spreads the longer it rains, and goes back the same way: the tracks are dry first, the gutters last. Another thread paints the pictures,
// one after the other, the nearest first; the frame only hangs them up.
// The pools next to the camera are painted once more, finer, and in those the drops make rings.
// The map has puddles of its own, in all weathers. It sees to those as well: on a dry day most of them are only the faint patches they were painted as.
UCLASS()
class GULFPROTOTYPE_API UPalmStreetWater : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

    void Step(UWorld& World, const FVector& Camera, const FVector& Ahead, float Rain, float Wet, bool bSpare, float DeltaTime);
    void Ripple(UTexture2D* Slopes, float Strength);        // the rings of the drops, another picture twelve times a second; none: still water
    bool IsOn() const { return bOn; }
    void Parch(UWorld& World, float DeltaTime);             // the map's own puddles, after the look has filled them
    void Quench();                                          // those are full again, as the look has them
    float CoverAt(const FVector& At) const;                 // 0 dry, about a half a film, 1 a pool
    static bool OnStreet(const FVector& At);                // on a carriageway or on the walk beside it
    FString Status() const;

private:
    struct FStrip { int32 Owner = INDEX_NONE; float Away = 0.f, Show = 0.f, Set = -2.f, Rough = -1.f; bool bPainted = false, bWanted = false, bLines = false, bLayers = false; };    // the last two: its water is thin over the road's lines; it is a mirror only where it stands
    struct FPatch { FIntPoint Cell = FIntPoint(MAX_int32, 0); float Show = 0.f, Set = -2.f, Rough = -1.f; bool bPainted = false, bLeaves = false; };

    bool Begin(UWorld& World);
    void Dry(const TCHAR* Why);
    bool Lay(int32 Slot, int32 Order);
    void Place(int32 Slot, const PalmWaterPaint::FPicture& Picture);
    void Choose(const FVector& Camera);
    bool Collect();
    void MovePatches(const FVector& Camera, const FVector& Ahead, bool bSpare, float DeltaTime);
    void Pour(int32 Slot, float Show, float& Set, float& Rough);
    void Tint(int32 Slot);
    void Start(int32 Slot, const TSharedRef<PalmWaterPaint::FPicture, ESPMode::ThreadSafe>& Picture);
    struct FFaint { TWeakObjectPtr<UDecalComponent> Decal; float Painted = 0.f, Shown = 0.f, Wait = 0.f; uint8 Kind = 0; };     // a patch; 1 one painted as water; 2 a wet track of tyres
    float Wanted(const FFaint& Each) const;
    struct FPool { TWeakObjectPtr<UDecalComponent> Decal; FTransform Was; int32 Order = 0; };       // one of the map's pools that has been gathered, and how it lay
    void Gather(UWorld& World);     // the map's pools are clouds of specks: each becomes one piece of water along the kerb
    void Scatter();                 // and is again as it was
    void Fade(const FVector& Camera, const FVector& Ahead, float DeltaTime, bool bAtOnce);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Decals;            // the strips first, then the fine patches
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Looks;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Maps;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Sheens;                 // of the carriageways: how smooth they are at each place
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Sleek;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Level;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Slope;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Base;

    TArray<FStrip> Strips;
    TArray<FPatch> Patches;
    TSet<FIntPoint> Shallow;        // where no patch is worth its while. The street does not change: it is asked about each place once
    int64 Asked = 0, Spared = 0, Looked = 0;
    double AskedFor = 0.;           // seconds; all four since the switch was last turned
    bool bRecalls = true;
    TArray<bool> OnWalk;            // for each decal
    TSharedPtr<PalmWaterPaint::FPicture, ESPMode::ThreadSafe> Painting;
    int32 PaintSlot = INDEX_NONE, NextCell = 0, Hung = 0, Fined = 0;
    float Standing = 0.f, Amount = -1.f, Calm = 1.f, Rings = 0.f, NextChoice = 0.f;
    bool bOn = false, bMissing = false, bFull = false, bDark = false, bLayers = false, bSaidLayers = false;
    float Layered = 1.f;            // how rough the film of the layers is to be painted for what it is to look like

    TArray<FPool> Pools;
    float NextGather = 0.f;
    TArray<FFaint> Faints;          // the map's puddles, on a dry day: how strong they are then, each was painted for that; only while they are not all full
    float Damp = 0.f, Parched = 0.f, Brim = 1.f, NextParch = 0.f, HourWas = 0.f;
    int32 Sun = 0;                  // 2 high; 1 low; 0 it is night or the ground is wet, and they are full
    bool bSunk = true;              // in the evening, too
};
