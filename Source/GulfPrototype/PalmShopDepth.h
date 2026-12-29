#pragma once

#include "CoreMinimal.h"
#include "PalmShopPlan.h"
#include "PalmTiny.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmShopDepth.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UStaticMeshComponent;

// The shops along the promenade have glass, and behind it a white hall with nothing in it. This furnishes what one sees from the pavement: a floor, a far wall with something on
// it, what stands before that, tables or racks, lamps, a show of goods right behind the pane; and it makes doors of the panes that have an opening: frames, plates, handles, hours.
// Where the glass is and how far the hall goes is measured when the map has come. The walls, floors and lamps of the map stay, nothing here stops a body, and the way in stays
// free. There are seven kinds of shops, each with a floor, walls, a light and a window of its own, and never two of a kind side by side; those that look into one hall have a wall
// between them. All of it is two bundles of shapes on one picture (Resources/PalmDetail/ShopDepth), each shape one instanced part.
// palm.ShopDepth.Stock: Restock.phs has walls and racks in two arrangements that take turns, Shop_zh.jpg the cards and names in two languages; 0 is as it was.
// palm.ShopDepth 0 takes it all away; palm.ShopDepth.Kinds 0 is as it was with three kinds.
UCLASS()
class GULFPROTOTYPE_API UPalmShopDepth : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmShopDepth, STATGROUP_Tickables); }

private:
    struct FStock;                              // what is read in the background
    enum class EStage : uint8 { Waits, Reads, Looks, Plans, Builds, Stands, Nothing };
    /** A leaf of a door as the map has it. */
    struct FLeaf { FTransform At; FBox Is = FBox(ForceInit); FBox World = FBox(ForceInit); };

    void Clear();
    bool Step();                                // true when it is done or has to wait
    bool Look();                                // some actors a call: glass, walls, floors, doors, chairs
    void See(const UStaticMeshComponent* Part, const FTransform& At);
    void Plan();                                // which shop is where, and what stands in it
    void Hang(const FLeaf& Leaf);               // what a hand finds on a door
    bool Free(const FBox& Is) const;
    bool Build();                               // one shape a call
    void Shine();
    UMaterialInterface* Wears(int32 Shape) const;

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                  // pictures and shapes
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Skin;         // of all things
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Lamp;         // of what shines
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Tube;         // of the signs in the windows
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DaySkin;      // of the shops that are lit as white as the day
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DayLamp;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Shade;        // of the floor where things stand
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RoseSkin;     // of the shop with the records
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    TFuture<void> Reading;
    TArray<TArray<FTransform>> Places;          // by shape
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 LevelNow = 0, Next = 0, Waited = 0, Skipped = 0, Shops = 0, Fronts = 0, Bare = 0, Doors = 0, Shades = 0, ByKind[PalmShopPlan::Kinds] = {};
    bool bSeven = true, bStocked = true;
    float NightShown = -1.f, MuchShown = -1.f;
    double Seconds = 0.;
};
