#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmShrub.generated.h"

class APalmVehicle;
class UInstancedStaticMeshComponent;

// The bushes in the beds and along the kerbs have no body: a car stood in the middle of one, and the leaves came out of its bonnet. Now it presses them down. What is under it lies flat, what
// is beside it leans away, and when it has gone they shake and come up again a little way. Each is one of hundreds in a part of the map's own; it is only turned and scaled where it stands,
// so that nothing has to be built anew. Those that nobody has been near for a while stand as before.
//   palm.Shrub 0   as before, at once: nothing moves them
UCLASS()
class GULFPROTOTYPE_API UPalmShrub : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual bool IsTickableWhenPaused() const override { return true; }        // the title page is a pause, and they are looked for behind the black
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmShrub, STATGROUP_Tickables); }

private:
    struct FBush
    {
        TWeakObjectPtr<UInstancedStaticMeshComponent> Part;
        int32 Index = 0, Bent = INDEX_NONE;             // its number in the part, and in the list of those that do not stand as they did
        FVector Foot;
        float Round = 0.f, High = 0.f;
    };
    struct FBent
    {
        int32 Bush = 0;
        FTransform Stood;
        FVector Away = FVector::ForwardVector;          // where it leans to
        float Press = 0.f, Most = 0.f, Is = 0.f;        // how far down a car holds it, has held it at the most, and it is now: 1 is flat
        double Held = -1.;
    };

    void Find();
    void Press(const APalmVehicle& Car, double Now);
    bool Bend(int32 Which, const APalmVehicle& Car, double Now);
    bool Draw(const FBent& One, float Shake);
    void Stand(int32 I);
    void Forget(int32 I);
    void StandAll();

    TArray<FBush> All;
    TMap<FIntPoint, TArray<int32, TInlineAllocator<6>>> Cells;
    TArray<FBent> Bent;
    FPalmBlack Black;
    int32 Tries = 0, Times = 0, Levels = 0;
    double LooksAt = 0., SaidAt = -10., HeardAt = -10.;
    bool bStale = false;            // more of the map has come in, or somebody has taken one out and the numbers are others now
};
