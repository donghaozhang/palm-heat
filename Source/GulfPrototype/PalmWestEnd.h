#pragma once

#include "CoreMinimal.h"
#include "PalmPaper.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmWestEnd.generated.h"

class AActor;
class AStaticMeshActor;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;
struct FStreamableHandle;

// The streets behind the hotels are only roads between bare walls. This furnishes them: palms and street lamps at the kerb, benches, bins and newspaper boxes,
// and small shops with lit windows, awnings and signs along the walls. Which streets, which walls and which pieces stands in the table PalmMapBeach_Dress.inl;
// without rows nothing is done. It is put up behind the black picture of the opening, or a little every frame. palm.WestEnd 0 takes it all away again.
UCLASS()
class GULFPROTOTYPE_API UPalmWestEnd : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmWestEnd, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Loads, Places, Paints, Signs, Stands, Nothing };
    enum EKind : uint8 { Lamp, PalmA, PalmB, Bin, Bench, Plug, BoxA, BoxB, BoxC, Window, Awning, StripA, StripB, StripC, Door, Board, Shutter, Blade, Dim, Trunk, Kinds };      // Dim: a window with little light in it
    struct FSpot { EKind Kind = Lamp; FTransform At; };
    struct FLight { TWeakObjectPtr<USpotLightComponent> Part; int32 Lamp = INDEX_NONE; float Level = 0.f; };

    void Clear();
    void Plan();                    // where everything is to stand, not yet on the ground
    bool Raise();                   // the next step; true when it is done or has to wait
    bool Load();                    // one mesh a call; true when all are there
    void Place();                   // some of the spots
    void PutUp();                   // some of the parts
    void Stand(EKind Kind, const FTransform& At);       // one piece that is an actor of its own
    bool Signs();                   // those of one cell; false while the picture with their words is not ready
    void Lights(float DeltaSeconds);
    void Tubes(double Now);         // the neon over the shops and the bulbs round the blade signs
    int32 Cell(const FVector& At) const;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<AStaticMeshActor>> Pieces;      // bins and benches: a car knocks them over as it does the map's
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                 // paints and shapes made here
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shapes;           // by EKind
    TArray<FSpot> Spots;
    TArray<TArray<FTransform>> Ready;       // by cell and kind
    struct FSign { FTransform At; int32 Words = 0; bool bBlade = false; };
    struct FTube { int32 Paint = 0, Kind = 0, Cell = 0; float Shown = -1.f; };        // Paint in Kept
    TArray<FSign> SignsAt;
    TArray<FTube> TubesAt;
    int32 Bulbs[2] = {INDEX_NONE, INDEX_NONE};      // in Kept
    double TubeAt = 0.;
    bool bVaried = true;
    TArray<FVector> Heads;                  // of the lamps
    TArray<FLight> Lit;
    TArray<int32, TInlineAllocator<6>> Best;    // the lamps that are to throw light
    FPalmPaper Paper;
    FPalmBlack Black;
    TSharedPtr<FStreamableHandle> Coming;       // the pieces of the map, all at once
    EStage Stage = EStage::Waits;
    double Began = -1., ChooseAt = 0., Seconds = 0.;
    int32 Next = 0, Placed[Kinds] = {}, Refused = 0, Shops = 0, SkinAt = INDEX_NONE;       // SkinAt in Kept
    bool bPaper = false, bLetters = false, bFew = false;       // bFew: frames come late, so fewer lamps throw light
};
