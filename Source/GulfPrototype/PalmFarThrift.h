#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarThrift.generated.h"

class ULevel;
class UStaticMeshComponent;

// What stands far away may cost less as long as nobody sees that it does. Each of the four has its own switch, 0 is as before; palm.Far.Thrift 0 puts all back.
//
//   People  Whoever is farther away than so many metres wears a form one step coarser. UPalmLife gives those beyond 38 m a coarser one still; it stays.
//   Shade   Every leaf that sways makes the shadow it throws be drawn anew in every frame: 1.1 ms, by the sun as by the moon. Now only shadows that fall near
//           the camera do that, whichever palm throws them. Farther away the leaves sway and their shadows stand still.
//   Wind    Beyond some distance the palms and hedges stand still (UPalmMapBeachPalms), but the engine went on drawing them the way it draws what moves, with
//           the place of every leaf now and a frame ago. What stands still as a whole is now told to it as something that stands.
//   Steps   Palms, hedges and cars go over to their coarser forms at two thirds of the usual distance: .5 ms. Leaves fade from one form to the next; a car
//           does not, but its second form, now taken 12 m away, still has more triangles there than the picture has points.
UCLASS()
class GULFPROTOTYPE_API UPalmFarThrift : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFarThrift, STATGROUP_Tickables); }
    FString Status() const;

private:
    struct FLeaf
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        int32 Own = 0;              // how far from the camera the wind moves it, in centimetres, as somebody else has set it
        bool bNear = false;         // its shadow sways, too: it has no such distance as long as it is near
        bool bStill = false;
    };

    void LevelAdded(ULevel* Level, UWorld* World);
    /** Takes in what sways of the levels that came, a few at a time; true while there are more. */
    bool Gather();
    /** Whether it had to be changed. */
    bool Look(FLeaf& Leaf, const FVector& Eye, bool bWind) const;
    bool Look(FLeaf& Leaf, const FVector& Eye, float Shade, bool bWind) const;
    void Dress(const FVector& Eye, double Lens, float Metres);
    /** The shadows of what sways: they sway only so near to the camera, or as the engine does it. */
    void Shadows(float Metres);
    void Shadows(bool bWant);

    TArray<FLeaf> Leaves;
    TArray<TWeakObjectPtr<ULevel>> Fresh;
    FDelegateHandle Added;
    FVector3f Asked = FVector3f(-1.f);      // people, shade and wind, as they were a frame ago
    float AskedSteps = -1.f;
    static constexpr int32 AsFound = MAX_int32;
    int32 Doubled = AsFound;                // how many doublings of its size the engine lets the pictures of shadows sway in
    int32 Next = 0, Hurry = 0, Redraw = 0, People = 0, Coarse = 0;
    float Settle = 1.f, NextDress = 0.f, NextWord = 3.f;
    bool bShadows = false;
};
