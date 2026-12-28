#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "PalmStreetCanvas.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetKit.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// What a promenade gathers along its walls in fifty years: cabinets, bins, crates and a hand truck beside the shops, bills and notices, and on the plaster the runs, splashes and
// cracks of PalmFrontStains. The walls are felt with rays when the map has come, so nothing here is a list of what the map has; a place that something else already takes stays free.
// All props are one material on one atlas (Resources/PalmDetail/Street), each shape one instanced part, and none of it stops a body. palm.StreetKit 0 takes it all away.
UCLASS()
class GULFPROTOTYPE_API UPalmStreetKit : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStreetKit, STATGROUP_Tickables); }

    /** What one ray across the pavement has felt. */
    struct FFelt
    {
        double Away = -1.;                      // from where the ray began; below 0: no wall
        double Foot = 0., Top = 0.;
        bool bSill = false;                     // it ends there under a window, not in the air
    };
    /** A straight piece of wall. Out: towards whoever looks at it. */
    struct FRun
    {
        FVector From = FVector::ZeroVector;     // on its face, on the ground, at its left end for him
        FVector Out = FVector::ForwardVector;
        double Long = 0., Top = 0.;             // Top: above the ground there
        bool bSill = false, bPavement = false;  // bPavement: people walk before it
        FVector Right() const { return Out ^ FVector::UpVector; }
    };
    /** Why something cannot hang there: no wall behind it, a step in it, another way it looks, another stuff, the same picture close by, something else that hangs there. */
    enum EWrong : uint8 { Fine, NoWall, Uneven, Turned, Mixed, Twin, Crowded, Wrongs };

private:
    struct FStock;                              // what is read and painted in the background
    enum class EStage : uint8 { Waits, Paints, Grains, Feels, Dresses, Sews, Builds, Stands, Nothing };

    void Clear();
    bool Step();                                // true when it is done or has to wait
    bool Grain();                               // some actors a call: the plaster of the map gets a deeper relief
    bool Feel();                                // some rays a call
    void Close(const TArray<FFelt>& Row, const FVector& From, const FVector& Along, const FVector& Way, bool bPavement);     // pieces of wall from neighbours that agree
    void Dress();                               // which group stands where
    bool Set(const FRun& Run, double At, int32 Which, uint32 Seed);
    void Hems();                                // what the years have left on the awnings
    bool Build();                               // one part a call
    bool Ray(FHitResult& Hit, const FVector& A, const FVector& B) const;
    FFelt Touch(const FVector& From, const FVector& Way, double Far, double Up) const;
    bool Free(const FVector& Ground, const FVector& Half, float Yaw) const;
    /** Nine points of it have to lie on one face of one wall. Depth: how far that stands out from the line of the wall. */
    EWrong Bare(const FRun& Run, double At, double Up, double HalfWide, double HalfHigh, double& Depth) const;
    /** Finds a place near there and a picture that does not hang close by; false when there is none. */
    bool Paste(const FRun& Run, double& At, double& Up, double HalfWide, double HalfHigh, int32 First, int32 Step, int32 Kinds, int32 Sort, int32& Is, double& Depth);
    void Reach(const FRun& Run, double Up, TArray<FVector2D>& Into) const;      // from where to where the wall goes on at that height
    bool Meets(const FVector& Ground, const FVector& Half, float Yaw) const;    // one of the things that stand already
    bool Sew();                                 // one canopy a call
    void Dye(float Wet);
    void Deepen(float Much);
    void Drape(bool bOurs);                     // the relief of the cloth, or that of the map again
    void Rest(const UWorld& World);             // which shapes are near enough to be drawn at all

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                  // pictures and shapes
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;         // of all props
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Bills;        // of all that is printed
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Folds;                      // of canvas
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Canvases;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Dyed; // one for each paint of the boards below them
    TArray<TWeakObjectPtr<UMaterialInterface>> DyedLike;
    TArray<FLinearColor> DyedIn;
    TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Racks;            // where the boards of a canopy may be
    TArray<PalmStreetCanvas::FCanopy> Canopies;
    UPROPERTY(Transient) TMap<TObjectPtr<UMaterialInterface>, TObjectPtr<UMaterialInstanceDynamic>> Deeper;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    TFuture<void> Reading;
    TArray<FRun> Runs;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Awnings;
    /** What the colours of the houses, which are paints of their own already, said of the relief before we turned it. */
    struct FTheirs
    {
        float Layer = 0.f, Detail = 0.f, Inner = 0.f, Outer = 0.f;      // the last two: how bright cloth is from the front and at a slant
        TWeakObjectPtr<UTexture> Relief;
        bool bCloth = false, bRound = false;    // the cloth of something round as well, whose picture lies another way
    };
    TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, FTheirs> Theirs;
    /** An awning, and the cloth it was found in. */
    struct FHung
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        TWeakObjectPtr<UMaterialInstanceDynamic> Cloth;
        int32 Slot = 0;
    };
    TArray<FHung> Hung;
    int32 Cut = 0;                              // awnings that share their cloth with a round one, and got a piece of their own
    TArray<FFelt> Low, High;                    // along the avenue: at the foot of what stands first, and above it
    TArray<TArray<FTransform>> Places;          // by shape
    TArray<FVector> Sets;                       // where a group stands
    /** All of one shape along the avenue, the room they take, and from how far away none of them is drawn. */
    struct FShelf { TWeakObjectPtr<UInstancedStaticMeshComponent> Part; FBox Box = FBox(ForceInit); float Far = 0.f; };
    TArray<FShelf> Shelves;
    struct FPasted { FVector At = FVector::ZeroVector, Out = FVector::ZeroVector; double Half = 0.; int32 Sort = 0, Is = 0; };
    TArray<FPasted> Pasted, WouldBe;            // what hangs, and what would have by the rule before this one
    struct FStood { FVector At = FVector::ZeroVector, Half = FVector::ZeroVector; float Yaw = 0.f; };
    TArray<FStood> Stood;
    int32 Why[Wrongs] = {}, Before[Wrongs] = {}, Moved = 0, Asked = 0, Scars = 0, ScarsOff = 0, Holes = 0, Nudged = 0, InWall = 0, InOther = 0, Boards = 0, ClothTris = 0, ClothFar = 0, Resting = 0;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 LevelNow = 0, Next = 0, Waited = 0, Skipped = 0, Printed = 0, Plastered = 0;
    float WetShown = -1.f, DeepShown = 1.f;
    bool bClothShown = true, bCanopyShown = true, bCanopyFar = true;
    uint32 Ticked = 0;
    double Seconds = 0.;
};
