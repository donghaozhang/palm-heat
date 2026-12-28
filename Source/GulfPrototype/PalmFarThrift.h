#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFarThrift.generated.h"

class UGameViewportClient;
class ULevel;
class UStaticMesh; class UStaticMeshComponent;

// What stands far away may cost less as long as nobody sees that it does. Each part has its own switch, 0 is as before; palm.Far.Thrift 0 puts all back.
//
//   People  Whoever is farther away than so many metres wears the second form at least: a quarter of the 160,000 triangles of the finest. By his size in the
//           picture he gets it at some 6 m, and from 12 m on PalmPoseRate takes one coarser still, so more than 6 changes nothing. Off until it was looked at.
//   Shade   Every leaf that sways makes the shadow it throws be drawn anew in every frame: 1.1 ms, by the sun as by the moon. Now only shadows that fall near
//           the camera do that, whichever palm throws them. Farther away the leaves sway and their shadows stand still. Through a long lens, where one
//           would see it, they sway as far as the leaves do.
//   Wind    Beyond some distance the palms and hedges stand still (UPalmMapBeachPalms), but the engine went on drawing them the way it draws what moves, with
//           the place of every leaf now and a frame ago. What stands still as a whole is now told to it as something that stands. Off: the engine keeps the
//           pictures of shadows when that changes, so a long evening shadow near the camera is missing or double until its place is drawn anew.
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
        bool bStill = false;
    };

    void LevelAdded(ULevel* Level, UWorld* World);
    /** Takes in what sways of the levels that came, a few at a time; true while there are more. */
    bool Gather();
    /** Whether it had to be changed. */
    bool Look(FLeaf& Leaf, const FVector& Eye, bool bWind) const;
    void Dress(const FVector& Eye, double Lens, float Metres);
    /** Right before a frame is drawn, when its lens and its size are known; in the pause, too. */
    void BeforePicture();
    /** The shadows of what sways: they sway only so near to the camera, or as the engine does it. */
    void Shadows(float Metres);
    /** The Calima R was made with steps of its own and wears its finest form, 240,000 triangles, up to 26 m away, twice as far as the other cars. Now it takes the second,
     *  a quarter of them, at 17 m. There 95 of 100 points one can see of it are off by less than .35 points of a picture of 1080 lines, 99 by less than .7; a few of its
     *  black trim by 3. Sooner: how many times nearer than it was made to; 1: as it was made. A car that has come since is found within a second.
     *  Its third form is not fit to be seen: the coat has lost faces, two fifths of the orange from behind, a third from ahead, and five pairs of spokes have become five
     *  blades. At 65 m that is a patch of black that comes and goes. Later: how many times farther away it takes that one; the second is a quarter of the finest as it is. */
    void Calimas(float Sooner, float Later);

    TArray<FLeaf> Leaves;
    TMap<TWeakObjectPtr<UStaticMesh>, FVector2f> Made;  // pieces of a Calima, and the sizes in the picture at which each was made to take its second and its third form
    TArray<TWeakObjectPtr<ULevel>> Fresh;
    TWeakObjectPtr<UGameViewportClient> Window;
    FDelegateHandle Added, Drawn;
    FVector3f Asked = FVector3f(-1.f);      // people, shade and wind, as they were a frame ago
    float AskedSteps = -1.f, AskedCalima = 1.f, AskedLast = 1.f;
    static constexpr int32 AsFound = MAX_int32;
    int32 Doubled = AsFound;                // how many doublings of its size the engine lets the pictures of shadows sway in
    float Wider = 0.f;                      // and how many doublings it takes them wider for the lens and the dots of this frame
    float Zoom = 1.f;                       // 1 over the tangent of half the angle of that lens, 1.2 for the usual one
    bool bLong = false;                     // whether it is a long one
    int32 Next = 0, Hurry = 0, Redraw = 0, People = 0, Coarse = 0;
    float Settle = 1.f, NextDress = 0.f, NextWord = 3.f, NextCar = 0.f;
};
