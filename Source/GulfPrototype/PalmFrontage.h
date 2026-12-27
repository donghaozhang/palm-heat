#pragma once

#include "CoreMinimal.h"
#include "PalmFrontShapes.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmFrontage.generated.h"

class AActor;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// The houses behind the hotels stand on ground floors that are only painted on: windows, doors and all lie in one plane with the wall. This builds that floor before it, see
// PalmFrontShapes: piers, deep windows with rooms behind the glass, doors on steps, signs, awnings, pipes and boxes. Where the windows are is in the table of UPalmFarTown; what
// already stands before a wall, the small shops above all, is left alone. palm.Frontage 0 takes it away, and the painted wall is there again.
UCLASS()
class GULFPROTOTYPE_API UPalmFrontage : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFrontage, STATGROUP_Tickables); }

    /** The walls are as they will stay: whoever hangs something on them or looks where they are may do so now. */
    bool IsSettled() const;
    /** Where the rain runs off their roofs and awnings. */
    const TArray<PalmFrontShapes::FEdge>& Edges() const { return Rims; }
    /** The paint for a slot of a shape that is made of the same sheet, or with FPalmModel::Slots that of the cards that shine at night; null while there is none. It follows the hour. */
    UMaterialInterface* Skin(int32 Slot) const;
    /** What rain and feet leave on a wall, for quads that lie on the picture of PalmFrontStains; null while there is none. */
    UMaterialInstanceDynamic* Grime() const { return Soil; }
    /** Makes a skin that wears one of the painted sheets as dark and as smooth as walls are in the rain. Wet: 0 to 1. */
    static void Soak(UMaterialInstanceDynamic* Skin, float Wet);
    /** Lamps that others put up and that may throw light like those of the houses, of which only the nearest do. None: they are gone again. */
    void Join(TConstArrayView<PalmFrontShapes::FLamp> More) { if (More.Num()) Guests.Append(More.GetData(), More.Num()); else Guests.Reset(); }
    /** How hard the wind pulls at what hangs from an awning just now, for a skin made of M_PalmAwning. */
    static float Gust(const UWorld* World);

private:
    enum class EStage : uint8 { Waits, Dyes, Looks, Asks, Shapes, Builds, Stands, Nothing };
    struct FStock;                                                  // what is made in the background
    struct FSuite;                                                  // the furnished rooms, which are made once and then kept
    struct FKind { FName Mesh; int32 First = 0, Count = 0; };       // of house, and its rows in the table
    struct FHouse { FTransform At; TWeakObjectPtr<UStaticMeshComponent> Part; int32 First = 0, Count = 0; };
    struct FPlan { PalmFrontShapes::FWall Is; FTransform At; int32 House = 0; };
    struct FThrow { TWeakObjectPtr<USpotLightComponent> Lamp; int32 At = INDEX_NONE; float Level = 0.f; };

    void Clear();
    bool Start();
    bool Step();                    // true when it is done or has to wait
    bool Look();                    // for the houses of the table; true when all have been looked at
    void Ask(const FHouse& House);  // what its walls are like and what stands before them
    void Choose();                  // which colours and which names, so that no two neighbours are alike
    void Shape();                   // sends the walls to the background
    bool Dye();                     // one picture or some paints a call; true when all are there
    void Build(int32 I);
    void Glaze();                   // all panes at once
    void Furnish();                 // sends for the rooms behind them
    void Hang();                    // and puts them there as soon as they have come
    void Shine(float Night);
    const PalmFrontShapes::FLamp* LampAt(int32 I) const { return Lamps.IsValidIndex(I) ? &Lamps[I] : Guests.IsValidIndex(I - Lamps.Num()) ? &Guests[I - Lamps.Num()] : nullptr; }
    void Throw(float DeltaSeconds, float Night, const FVector& Eye, const FVector& Ahead);
    UMaterialInstanceDynamic* Paint(int32 Slot, UMaterialInterface* Of = nullptr);
    UStaticMeshComponent* Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bBody, bool bShadow);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                      // pictures and shapes made here
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Base;           // solid, cut out, the glass, and the cards that shine
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Skins;    // by slot, and last the cards
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Panes;    // one, or by room where the glass is the map's
    UPROPERTY(Transient) TObjectPtr<UTexture2D> Rooms;                          // furnished; stays when all else is taken away
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Soil;             // what rain and rust have left on the walls
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Hem;              // of the awnings, which the wind lifts; null where the paint for that is not there
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    TSharedPtr<FSuite, ESPMode::ThreadSafe> Suite;
    UE::Tasks::FTask Painting, Shaping, Furnishing;
    TArray<FKind> Kinds;
    TArray<FHouse> Houses;
    uint32 WalkFound = 0; // backing walls encountered in the usual level scan
    TArray<FPlan> Plans;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Cards, Soiled;
    TArray<PalmFrontShapes::FLamp> Lamps, Guests;       // in the world: its own, and those that others put up
    TArray<PalmFrontShapes::FEdge> Rims;
    TArray<FThrow> Throws;
    TArray<int32, TInlineAllocator<4>> Best;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    uint32 Seen = 0;                // which raising of UPalmWestEnd they leave room for
    int32 LevelNow = 0, Next = 0, Waited = 0, Refused = 0, Held = 0, Decides = 0, Matched = 0, NamesApart = 0;         // Held: places along the walls that something else stands before. Matched: houses that have a colour of their own.
                                                                                                                        // NamesApart: how many metres there are at least between two shops of one name
    float NightShown = -1.f, RainShown = -1.f, SoilShown = -1.f, WetShown = 0.f, GustShown = -1.f, Bright = 1.f, Lights = 1.f;      // Lights: of the rooms, which go on when their pictures have come
    double ChooseAt = 0., Seconds = 0.;
    bool bGlass = false, bFurnished = false, bWanted = true, bFew = false;     // bGlass: the glass is ours. bFurnished: and it looks into real rooms
};
