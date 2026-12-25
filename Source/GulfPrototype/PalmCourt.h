#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmCourt.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
struct FHitResult;

// In two places the map has nothing between the houses but bare asphalt as large as a football field, which people cross to and fro. Here such a place becomes a court, laid out by
// their ways, see PalmCourtPlan: slabs of shell stone, squares of darker ones with a line of glazed tiles, beds with a wall to sit on, and shrubs and palms of the map in them. By night
// a line of light goes round the foot of the beds. A court is felt out and built when he comes near, before he can see it. palm.Court 0 takes it away.
UCLASS()
class GULFPROTOTYPE_API UPalmCourt : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCourt, STATGROUP_Tickables); }

private:
    enum class EStage : uint8 { Far, Feels, Plans, Builds, Stands, Nothing };
    struct FStock;                                                  // what is made in the background
    struct FYard
    {
        FBox2D Is = FBox2D(ForceInit);                              // of its ways
        TSharedPtr<FStock, ESPMode::ThreadSafe> Stock;
        UE::Tasks::FTask Work;
        TArray<TWeakObjectPtr<UStaticMeshComponent>> Cards;
        EStage Stage = EStage::Far;
        int32 Next = 0, Rays = 0, Frames = 0;
        double Seconds = 0.;
    };

    void Clear();
    void Find();                                // where many ways cross one another
    bool Feel(FYard& Yard, int32 Most);         // asks what stands where, with so many rays; true when all of it is known
    void Plan(FYard& Yard);
    bool Build(FYard& Yard);                    // one thing a call; true when all of it stands
    void Plant(FYard& Yard);
    void Shine(float Night);
    void Soak(float Wet);
    bool IsAsphalt(const FHitResult& Hit);
    UStaticMeshComponent* Put(FYard& Yard, UStaticMesh* Mesh, float Far, bool bShadow, bool bBody);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                      // the three pictures of the slabs
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Slabs;    // light ones and dark ones
    TArray<FYard> Yards;
    TWeakObjectPtr<UMaterialInterface> Used;                                    // the paint of the fronts, which the beds have, too
    const void* LastAsphalt = nullptr;
    FPalmBlack Black;
    float NightShown = -1.f, WetShown = -1.f;
    bool bFound = false;
};
