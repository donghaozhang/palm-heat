#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmPuffs.generated.h"

class UInstancedStaticMeshComponent;

/** One soft flake of steam, dust or smoke. The light of the scene falls on it, and its cloud is darker on the side that turns away from the sun. */
struct FPalmPuff
{
    FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
    float Width = 40.f, Grow = 60.f;        // cm across when it is born, and cm more in the first second
    float Aspect = .85f;
    float Life = 1.5f, Opacity = .3f;
    float Dark = .3f, DarkTo = .3f;         // -.7 white steam, 0 pale dust, 1 black smoke: at its birth and at its end
    float Shade = .3f;                      // how much darker its cloud is on the far side than in the middle, and how much paler on the sun's
    float Rise = 30.f, Drag = 2.f;          // the pace upwards it settles to, and how soon
    float Floor = -1.e7f;                   // it does not sink through this height
    float Delay = 0.f;
    int32 Cloud = 0;                        // flakes with the same number are one cloud; NewCloud gives one
};

/**
 * Steam, dust and smoke of crashes and blasts, all of it in one set of cards that are sorted from far to near.
 * palm.Puffs 0: nobody gets any, and the blasts keep their old smoke.
 */
UCLASS()
class UPalmPuffs : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** nullptr when they are switched off or cannot be drawn. */
    static UPalmPuffs* In(const UObject* World);
    int32 NewCloud() { return ++Clouds; }
    void Add(const FPalmPuff& Puff);
    /** The smoke of a blast: a black body that is thrown out in lobes and climbs, and pale dust over the ground, where there is any. Size: about the radius of the fire in cm. */
    void Blast(const FVector& At, float Size);
    int32 Num() const { return Flakes.Num(); }

    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmPuffs, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FFlake : FPalmPuff { float Time = 0.f, Seed = 0.f, Roll = 0.f, Spin = 0.f; double Away = 0.; };
    static constexpr int32 Capacity = 260;
    void Sun();

    TWeakObjectPtr<UInstancedStaticMeshComponent> Cards;
    TArray<FFlake> Flakes;
    TArray<int32> Order;
    TArray<FTransform> Places;
    FRandomStream Rng = FRandomStream(4111);
    FVector ToSun = FVector::UpVector;
    double SunAt = -100.;
    int32 Clouds = 0, Shown = 0;
};
