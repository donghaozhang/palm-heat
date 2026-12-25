#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmClothFolds.generated.h"

class ACharacter;
class APalmVehicle;
class UMaterialInstanceDynamic;
class USkeletalMesh;
class USkinnedMeshComponent;

// Clothes that move with who wears them. On the few people nearest to the lens the cloth is creased where a joint is bent, and smooth again when it is straight: in the crook of the arm, behind the
// knee, before the hip, round the waist when he turns, from the armpit when the arm goes up. What hangs loose comes half a beat after him, and stirs in the wind: the hem of a shirt, its sleeves, the
// legs of his trousers.
// A shirt that is tucked in stays in his belt, and is full above it. Trousers with a crease ironed in keep it.
// And every stuff is its own: denim has a slanting thread and is worn pale at the edges, a T-shirt is knitted, leather has a grain and shines on its creases.
// There is no cloth to solve. A few angles a body are written here once a frame as numbers of its figure, and the paint of the cloth draws the folds from them (M_PalmCloth). Nobody's paint is
// changed for it, but for what stuff it is: that is told once to the paints UPalmSkin made.
//   palm.Folds 0     all as before: no folds, no sway, one stuff like the other
UCLASS()
class GULFPROTOTYPE_API UPalmClothFolds : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override;

    FString Status() const;

    static constexpr int32 First = 0, Numbers = 24;     // of the numbers a figure carries for its paints; UPalmSkin::Lids is the next one

private:
    enum EBone { Pelvis, Chest, UpperL, UpperR, LowerL, LowerR, HandL, HandR, ThighL, ThighR, CalfL, CalfR, FootL, FootR, Bones };

    /** Something that hangs from a point: it lags behind when that goes, and swings past it when it stops. */
    struct FHangs
    {
        FVector At = FVector::ZeroVector, By = FVector::ZeroVector;     // the point, and how fast it goes
        FVector Off = FVector::ZeroVector, OffBy = FVector::ZeroVector; // how far it hangs from there
        bool bKnown = false;
        /** Rest: how far off the wind holds it. */
        void Swing(const FVector& Now, const FVector& Rest, float Dt, double Stiff, double Damp, double Air, double Most);
    };

    struct FWears
    {
        TWeakObjectPtr<USkinnedMeshComponent> Part;         // the figure one sees
        TWeakObjectPtr<USkinnedMeshComponent> Leader;       // the one that moves it
        TWeakObjectPtr<const USkeletalMesh> Figure;
        bool bWoman = false, bSits = false, bLeaves = false;
        bool bJacket = false;                               // he wears something over his shirt
        bool bTold = false;                                 // all his paints know what they are, now his clothes may move
        int32 Slot = 0;                                     // the paint to be asked next. INDEX_NONE: none
        int32 Bone[Bones];                                  // of the leader
        FQuat Hips = FQuat::Identity, Chest = FQuat::Identity;      // back from how the bone is turned in the pose the figure was made in
        FHangs Hem, Leg[2], Cuff[2];
        float On = 0.f;                                     // 0 none of it, 1 all
        float Said[8] = {};                                 // elbows, knees, thighs, turn, bend: for the line in the log
    };

    /** What a paint was told, for the log. */
    struct FLine { int32 Slot, Row; float Shod; bool bTucked, bStiff; };

    void Choose(const FVector& Eye, const FRotator& Way, float Fov, bool bCut);
    bool Dress(double Until, double Now);
    bool Meet(USkinnedMeshComponent& Part);
    bool Live(FWears& Each, float Seconds, float Dt, float Deep, float Sways);
    bool Tell(FWears& Who, double Until);
    void Forget();

    TArray<FWears> Near;
    TArray<TWeakObjectPtr<USkinnedMeshComponent>> Wanted;           // who is near too, but there was no time for him yet; the nearest first
    TArray<FLine> Lines;
    TMap<TWeakObjectPtr<UMaterialInstanceDynamic>, int32> Told;     // the paints that know what stuff they are, and which row that was
    FVector LastEye = FVector::ZeroVector, Blown = FVector::ZeroVector;     // Blown: how far the wind holds a hem off, in centimetres
    double NextChoice = 0., NextLine = 0., LastCut = -1.;
    double Spent = 0., Worst = 0.;                                  // milliseconds
    int32 Frames = 0, Met = 0, Long = 0;                            // Long: frames that took more than was allowed
    bool bWas = false, bStuff = true;
};
