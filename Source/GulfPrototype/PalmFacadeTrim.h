#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFacadeTrim.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

// What gives the fronts of the promenade their depth: a moulded band and a sill round every window, a deep ring round the round ones, a foot and a head for the posts, and a
// skirting along the foot of the walls, round their bends and corners, too, with the damp, the mud and the lost paint of fifty years on it and dust in the joint before it. The openings are read out of the triangles the walls stop a bullet with, so
// nothing here is a list of what the map has. An opening that is no clean rectangle, or that has something before it, stays as it is. None of it stops a body.
// palm.FacadeTrim 0 takes it all away.
UCLASS()
class GULFPROTOTYPE_API UPalmFacadeTrim : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is put up behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFacadeTrim, STATGROUP_Tickables); }

private:
    struct FWork;                               // what is read, felt and shaped on the way
    enum class EStage : uint8 { Waits, Gathers, Reads, Fits, Builds, Stands, Nothing };

    void Clear();
    bool Step();                                // true when it is done or has to wait
    bool Gather();                              // some actors a call
    bool Read();                                // some shapes of the map a call: their openings and feet
    bool Fit();                                 // some openings, posts or feet a call, each felt with rays before
    bool Build();                               // one house a call
    bool Paints();
    bool Ray(FHitResult& Hit, const FVector& A, const FVector& B, bool bAll) const;
    bool Covered(const FVector& A, const FVector& B) const;                 // by one of our own shapes, which rays do not feel higher up
    void Rounds();
    void Join();                                // openings that go on in the next piece
    bool Window(int32 I);
    bool Post(int32 I);
    void Foot(int32 I);
    void Rim(int32 I);                          // the same round bends and corners
    void Sew();                                 // what goes on in the next piece is one, and all of it is drawn
    bool Level(const FVector& At, double Ground) const;
    void Colours(float Wet);

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;                  // pictures, paints and shapes
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> OnOurs;   // stands on our own shapes, and goes with them
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Dust;         // what lies between the walls and the ground
    TSharedPtr<FWork, ESPMode::ThreadSafe> Work;
    TFuture<void> Painting;
    /** A wall of the house, and which of its paints is the plaster. It is asked anew every time: the houses may be painted over. */
    struct FHouse
    {
        TWeakObjectPtr<UStaticMeshComponent> Part;
        int32 Slot = 0;
        const UMaterialInterface* Get() const;
    };
    /** A paint of ours, the colour it was given, and the house that it follows. */
    struct FSkin
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Is;
        FHouse House;
        FLinearColor Colour = FLinearColor::White;
        float Shade = 1.f;
    };
    TArray<FSkin> Skins;
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Under;     // the pieces of the map that carry something of ours
    TWeakObjectPtr<UStaticMeshComponent> Ours;              // one of our own shapes, to see that they were put up again
    bool bHadOurs = false;
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 Next = 0, LevelNow = 0, Waited = 0, Parts = 0, Ticks = 0;
    float WetShown = 0.f;
    bool bOursShown = true;
    double Seconds = 0.;
};
