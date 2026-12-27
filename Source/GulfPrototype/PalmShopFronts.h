#pragma once

#include "CoreMinimal.h"
#include "PalmModel.h"
#include "PalmShopShapes.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmShopFronts.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class USpotLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

// The small shops of UPalmWestEnd as one sees them from the pavement: goods of their trade in the window with a lit room behind them, a front and an awning by the
// quarter, and things put out before the door. They keep hours: late at night most are dark. Everything is made here, of one picture the program paints in the
// background. The nearest throw light on the pavement. palm.ShopFronts 0 takes it all away, and the windows of the map stand there again.
UCLASS()
class GULFPROTOTYPE_API UPalmShopFronts : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmShopFronts, STATGROUP_Tickables); }

    /** Whether they are to stand and can: then UPalmWestEnd leaves out the pieces of the map that were its windows, doors and awnings. */
    bool IsWanted();
    struct FPalmArmory* Armory() const { return Counter.Get(); }

private:
    enum class EStage : uint8 { Waits, Paints, Dyes, Casts, Builds, Stands };
    enum ELamp : uint8 { Warm, Cold, Violet, Lamps };       // what hangs under the ceiling of a shop
    struct FStock;                                          // what is made in the background
    struct FShopAt
    {
        FTransform At;
        PalmShopShapes::FShop Is;
        float Gap = 0.f;
        bool bEarly = false;        // it shuts before the others of its trade
        int8 Open = -1;             // as it is shown now
        TWeakObjectPtr<UStaticMeshComponent> Front, Goods, Room, Pole;
    };
    // What a shop throws on the pavement: a lamp for the nearest, a card that shines for the next ones. Stays: it is to go on shining where it is.
    struct FThrow
    {
        TWeakObjectPtr<USpotLightComponent> Lamp;
        TWeakObjectPtr<UStaticMeshComponent> Card;
        TWeakObjectPtr<UMaterialInstanceDynamic> Paint;
        int32 Shop = INDEX_NONE;
        float Level = 0.f;
        bool bLamp = false, bStays = false;
    };

    void Clear();
    TSharedPtr<struct FPalmArmory> Counter;
    bool Start();                       // reads where they stand, draws the words and sends the rest to the background
    bool Raise();                       // the next step; true when it is done or has to wait
    bool Dye();                         // one picture or some paints a call; true when all are there
    void Light();                       // how bright all of them shine
    void Cast(FShopAt& Shop);           // its meshes
    void Build(FShopAt& Shop);          // on the ground
    void Hours();                       // looks at one shop a frame
    void Dress(FShopAt& Shop, bool bOpen);
    void Throw(float DeltaSeconds, const FVector& Eye, const FVector& Ahead);
    UMaterialInstanceDynamic* Paint(int32 Slot, UMaterialInterface* Of = nullptr);
    UStaticMeshComponent* Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bFront);
    static ELamp LampOf(int32 Trade);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                      // pictures and shapes made here
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Base;           // of the game: solid, cut out, a room behind a pane; and cloth in the wind, if there is a paint for it
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Inside;   // by lamp, open or not, and slot
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Street;   // by slot, and last the lamps that are off
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Rooms;    // by trade and open or not
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Windows;               // the goods by trade and on which hand the door is
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Shells;                // the fronts by shop
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Hems;                  // what hangs from the awnings, by quarter and coat
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Cloth;            // which the wind lifts
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Pane;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> Pole;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    UE::Tasks::FTask Work;
    TArray<FShopAt> Shops;
    TArray<int32> Order;                // to build them in, the nearest first
    TArray<FVector2D> Hangs;            // by quarter: how high above the pavement such a hem hangs and how long it is
    TArray<FThrow> Throws;
    TArray<int32, TInlineAllocator<8>> Best;
    int32 Close = 0;                    // how many of Best are there because they are near: only for them are the lamps
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    uint32 Seen = 0;                    // which raising of UPalmWestEnd these are for
    int32 Next = 0, Turn = 0, Changed = 0, Tris = 0;
    float Shown = -1.f, WetShown = 0.f, GustShown = -1.f, Glow = 1.f, Spin = 0.f;
    double ChooseAt = 0., Seconds = 0., Took = 0.;
    bool bLooked = false, bFailed = false, bFew = false, bFine = true;
};
