#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoadWear.generated.h"

class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UTexture2D;
namespace PalmWearPaint
{
struct FJob;
// A cover in the road: where it lies on its piece, in centimetres; how it is turned; which of the five treads it has and how worn that is; how far across from its middle the
// wheels run; and the newer asphalt round it, a square or a round one.
struct FLid
{
    float L = 0.f, W = 0.f, Radius = 30.f, Turn = 0.f, Worn = 1.f, Wheel = 0.f, Skirt = 55.f, Lean = 0.f;
    int32 Kind = 0, Seed = 0;
    bool bSquare = true;
    float Reach() const { return Radius + 9.f; }        // half of its picture
};
}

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

    // The newer asphalt of the streets that are painted now: patches where a pipe was mended, without what has the map's paint on it, and those round the covers.
    struct FNewer { FVector2D At = FVector2D::ZeroVector; double Yaw = 0.; float HalfLong = 0.f, HalfWide = 0.f; bool bRound = false; };
    int32 Newer(TArray<FNewer>& Out) const;     // another number after each street that was painted; INDEX_NONE when none of it is up

private:
    static constexpr int32 Most = 8, Kept = 12;        // pictures up at once; and pictures there are, so that a cut back to where the camera was finds its street
    struct FPiece { int32 Road = INDEX_NONE; float Away = 0.f, Show = 0.f, Set = -2.f; bool bPainted = false, bWanted = false; TArray<FVector3f> Iron; TArray<FVector4f> Mends; int32 Seams = 0; float Metres = 0.f; };
    // What is painted once more for whoever stands near it: ten metres of the seams, a centimetre a point, or one cover. The first places are for those, the others for these.
    static constexpr int32 Tiles = 6, Covers = 6, Maps3 = 3;
    struct FClose { uint32 Key = 0; float Away = 0.f, Show = 0.f, Set = -2.f; bool bPainted = false, bWanted = false, bEmpty = false; };

    bool Begin(UWorld& World);
    void FindLines(UWorld& World);      // which roads the map has painted lines on
    void FindPaint(UWorld& World);      // where all that paint lies, and the road that gets darker by itself in the rain
    TArray<FVector4f> Beside(int32 Road, const TArray<FVector4f>& Mends) const;      // what of the patches has none of that paint on it
    void Choose(const FVector& Camera, bool bLate, float Within);
    void ChooseClose(const FVector& Camera, bool bHurry);
    void CollectClose(PalmWearPaint::FJob& Job, int32 Slot);
    void Afresh(int32 Which);           // other switches than before: everything is painted anew
    void Say();
    FString NextCover() const;          // where the nearest one is, for whoever wants a picture of it
    void Start(int32 Slot, int32 Road);
    void Collect();
    void Detail(const FVector& Camera);
    void Bury(const FVector& Camera, float Wet);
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
    // Even asphalt that lies under the newer one in the rain, so that the old cracks do not come through it. A square and a round picture for all.
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> Buried;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> BuriedLooks;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> BuriedMaps;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Sheens;        // how smooth each street is, for its tracks
    UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> CloseDecals;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> CloseLooks;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> CloseMaps;     // three for each: colour, relief, shine
    TArray<FClose> Closes;
    TArray<TArray<PalmWearPaint::FLid>> Lids;       // the covers of each road
    FVector LastEye = FVector::ZeroVector;
    double LastTime = 0.;
    int32 Shown = -1;
    bool bSaid = false;
    TArray<FPiece> Pieces;
    struct FFlat { FVector2D At = FVector2D::ZeroVector, Half = FVector2D::ZeroVector; double Yaw = 0.; };       // a flat thing on the ground, from above
    TArray<FFlat> Paint, Darker;
    TArray<bool> Lined, Driven;         // one for each road: the map has painted lines on it; a lane runs along it
    TSharedPtr<PalmWearPaint::FJob, ESPMode::ThreadSafe> Painting;
    FPalmBlack Black;
    int32 PaintSlot = INDEX_NONE, Hung = 0;
    float NextChoice = 0.f, WetShown = 0.f;
    bool bOn = false, bMissing = false;
};
