#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmRoofs.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// The houses of the back streets are a hundred and more of seven shapes, white boxes with their windows painted on. While the game starts this reads each shape, gives
// every house a manner, a colour and a skyline of its own (PalmHousePlan.h), and puts up two meshes for it: a large one, which makes its outline and throws a shadow, and
// a fine one with frames, rails and plants that is there only near by. It takes the houses whose windows are measured in PalmMapBeach_Far.inl, wherever the map has
// them, and those of UPalmFarTown that stand by a road, and leaves room for the shops of UPalmWestEnd and the ground floors. Rain, dust and sun have left their marks on
// the walls (PalmHouseWear.h). palm.Roofs 0 hides all of it, and the walls are as white as they were.
UCLASS()
class GULFPROTOTYPE_API UPalmRoofs : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmRoofs, STATGROUP_Tickables); }

    /** An empty board on a roof or beside a corner, in the world: the middle of its face, where that looks, and how large it is. For whoever has a picture for it. */
    struct FBoard { FVector At = FVector::ZeroVector, Out = FVector::ZeroVector; double Wide = 0., High = 0.; bool bUpright = false; };
    TConstArrayView<FBoard> Boards() const { return Bare; }
    /** Counts up whenever they stand or go; 0: they have not stood yet. */
    uint32 Raised() const { return Risen; }
    /** Which of the colours of PalmHouseInk that house wears; INDEX_NONE when it is as the map has it. IsDecided: it is known by now, or there will be none. */
    int32 SchemeOf(const UStaticMeshComponent* House) const;
    bool IsDecided() const;
    /** What colour its walls are, as one sees them, from 0 to 1. False when they are as the map has them. */
    bool WallOf(const UStaticMeshComponent* House, FLinearColor& Seen) const;

private:
    enum class EStage : uint8 { Waits, Looks, Reads, Plans, Builds, Stands };
    struct FStock;                                          // what is made in the background
    struct FKind { FName Mesh; int32 First = 0, Count = 0; };                   // rows of the table
    struct FHouse
    {
        TWeakObjectPtr<UStaticMeshComponent> Is;
        int32 Kind = 0, Scheme = 0;
        bool bFine = false;
        FTransform At;
        // One of the added ones is a copy among many, and all of these have one paint. We put a part of our own (Is) in its place, and its copy is shrunk to nothing.
        TWeakObjectPtr<UInstancedStaticMeshComponent> Many;
        int32 Copy = INDEX_NONE;
        TWeakObjectPtr<UStaticMeshComponent> Outline;       // the large mesh round it, and whether that throws a shadow now
        bool bShades = false;
    };
    struct FDyed { TWeakObjectPtr<UStaticMeshComponent> Part; int32 Slot = 0; };

    void Clear();
    bool Step();                        // the next one; true when it is done or has to wait
    bool Look();                        // for the houses, some actors a call
    TArray<UInstancedStaticMeshComponent*> Added() const;       // the parts of the houses that are added
    void Borrow();                      // those of them that stand by a road
    void Swap(const FHouse& House, bool bOurs) const;
    void Read();                        // their shapes, what stands before them, and off with it to the background
    bool Raise();                       // one mesh
    void Show(bool bShow);
    void Dye(FHouse& House);            // the colour of its walls, over what they have now
    void Lend() const;                  // colours for the added houses we left where they are: they copy the paint of ours
    UMaterialInstanceDynamic* Weather(const UMaterialInterface& From);      // plaster with the pictures of that paint; null when it has other ones
    void Bleach();                      // as they were
    void Keep();                        // while they stand
    bool Shades(const FHouse& House, const FVector& From) const;    // near enough for that
    FVector Eye() const;
    float Reach() const;                // how far the fine parts are drawn now
    void Light();
    UMaterialInstanceDynamic* Paint();
    UStaticMeshComponent* Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bLarge, bool bShade = false, bool bHouse = false);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Plaster;                // null: this build does not have it, and the walls are dyed in one flat colour each
    UPROPERTY(Transient) TObjectPtr<UTexture2D> GrainIs;
    UPROPERTY(Transient) TObjectPtr<UTexture2D> WearIs;
    // Of the walls: one for each paint of the map when it is plaster, which has its colour from the house, otherwise one for each paint and scheme.
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Dyes;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> DyedFrom;       // the paint it is made of, for each of them
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Were;           // for each of Dyed: what was there before, null for the map's own
    TArray<int32> DyeScheme;            // INDEX_NONE for plaster
    TArray<FBox> Boxes;                 // round each shape
    int32 WearRows = 1;
    TArray<FDyed> Dyed;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    UE::Tasks::FTask Plan;
    TArray<UE::Tasks::FTask> Jobs;      // by house
    TArray<FKind> Kinds;
    TArray<FHouse> Houses;
    TArray<int32> Order;                // to build them in, the nearest first
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Fines;
    TArray<FBoard> Bare;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    uint32 Risen = 0;
    int32 Level = 0, Actor = 0, Next = 0, Asked = 0, Turn = 0, Waited = 0, Big = 0, Fine = 0;
    float DarkWas = -1.f, WetWas = -1.f, FarWas = 0.f, AgeWas = 0.f;
    double LooksAt = 0., Seconds = 0.;
    FVector EyeWas = FVector::ZeroVector;
    bool bShown = true, bNew = false, bColour = false, bFailed = false;
};
