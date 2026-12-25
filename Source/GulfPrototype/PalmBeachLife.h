#pragma once

#include "CoreMinimal.h"
#include "PalmBeachShapes.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmBeachLife.generated.h"

class AActor;
class UDecalComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

// The beach between the dune and the water. On the sand of the map, which is one colour, lie pale and trodden patches, the wet strip the last high water has left with
// its line of weed, tracks and footprints; on it stand shades with loungers and towels, cabanas, the guards' towers, small boats, a net, surfboards, bins and fences.
// At night the shades are rolled up and the towels gone. One mesh for each sixty metres of one kind. palm.BeachLife 0 takes it all away.
UCLASS()
class GULFPROTOTYPE_API UPalmBeachLife : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmBeachLife, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Waits, Paints, Asks, Casts, Builds, Lays, Stands };
    enum ELayer : uint8 { Firm, Day, DaySmall, Night, NightSmall, Layers };
    struct FStock;          // what is made in the background
    struct FPart
    {
        FVector At = FVector::ZeroVector;
        TWeakObjectPtr<UStaticMeshComponent> Look[Layers];
        bool bDay = true;
    };

    void Clear();
    bool Start();                               // where it all belongs; the pictures go to the background
    bool Raise();                               // the next step; true when it is done or has to wait
    bool Dye();                                 // one picture a call; true when all paints are there
    void Ask(FPalmBeachThing& Thing);           // how high the ground is
    void Send(bool bFirm, bool bDay);           // the shapes to the background
    void Build(int32 Part, int32 Layer);
    void Lay(int32 Which);                      // one of the pictures on the sand
    void Turn(float DeltaSeconds);              // day and night
    FVector World(double In, double Along, double Up) const { return FVector(Edge - Sea * In, Sea * Along, Level + Up); }

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                  // pictures
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Skins;      // of the things: solid, cut out
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Flat; // on the sand: two halves of the shore, pale, dark, scuffs
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> Meshes;
    TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
    UE::Tasks::FTask Work;
    TArray<FPalmBeachThing> Things;
    TArray<FPart> Parts;
    TArray<int32> Order;                        // to build them in, the nearest first
    TArray<int32> Flats;                        // which things lie flat
    TArray<TWeakObjectPtr<UDecalComponent>> Scuffs;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    double Edge = 0., Level = 0., Sea = 1., From = 0., To = 0., Seconds = 0., Took = 0., Waited = 0.;
    float LookAt = 0.f, Hour = -1.f, Asked = 0.f;
    int32 Next = 0, Tris = 0, Dropped = 0;
    bool bMade[2] = {false, false};             // by night, by day
    bool bWorks = false, bWorksDay = false, bFailed = false, bFew = false, bSaid = false;
};
