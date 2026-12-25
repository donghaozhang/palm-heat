#pragma once

#include "CoreMinimal.h"
#include "PalmHotelNewDust.h"
#include "PalmRubbleSound.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmHotelNew.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;
class UPhysicsConstraintComponent;
class UPrimitiveComponent;
struct FPalmHNMesh;
struct FPalmHNCast;

namespace PalmHN
{

    struct FFace
    {
        TArray<FVector> P;
        FVector N = FVector::UpVector;
        uint8 Slot = 0;
        bool bCut = false;
    };
    struct FPart
    {
        TArray<FFace> F;
        TArray<FPlane> Own;
        FBox Box = FBox(ForceInit);
        FVector C = FVector::ZeroVector;
        double Vol = 0.;
    };
    enum class ELayer : uint8 { Column, Beam, Slab, Brick, Inner, Ledge, Plaster, Glass, Fit, Count };
    enum class EState : uint8 { Stands, Falls, Body, Gone };
    struct FLink { int32 To; FVector At; double Area; };
    struct FSolid;                      // what a piece collides with
    struct FPiece
    {
        TArray<FPart> Parts;
        TArray<FLink> Links;
        FBox Box = FBox(ForceInit);
        FVector C = FVector::ZeroVector;
        double Vol = 0.;
        ELayer Layer = ELayer::Brick;
        EState State = EState::Stands;
        int32 Batch = -1;
        int32 Card = -1;
        bool bAnchor = false;
        bool bCut = false;
        double Cost = 1.e9;
        FVector Shift = FVector::ZeroVector;
        FRotator Turn = FRotator::ZeroRotator;
        mutable TSharedPtr<FSolid> Solid;       // of a standing piece, once somebody asked for it; gone with every change of its shape
    };
    struct FBatch
    {
        TArray<int32> Pieces;
        TWeakObjectPtr<UStaticMeshComponent> Part;
        bool bDirty = true;
    };
    struct FBody
    {
        TArray<int32> Pieces;
        TWeakObjectPtr<UStaticMeshComponent> Part;
        TWeakObjectPtr<UPhysicsConstraintComponent> Hinge;
        FVector Rest = FVector::ZeroVector;
        FVector LastV = FVector::ZeroVector;
        double Born = 0., Still = 0., HingeUntil = 0., PassUntil = 0.;
        double Size = 0.;
        double BreakAt = 0.;            // it hit something hard then and is to be split
        double Lay = 0.;                // since when it lies
        int32 Heap = -1;                // the one that draws it while it lies
        int32 Seed = 0, Hits = 0;       // its look: how dusty each piece of it is, and the soot of so many hits
        int32 Puffs = 0;
        bool bLive = true;
        bool bSolid = false; double LetUntil = 0., Wide = -1.; FVector Lies = FVector::ZeroVector;
    };
    // The blocks that lie in the same cube of 5 m are drawn as one mesh. A house leaves thousands of them, and drawn one by one they cost more than
    // the rest of the street; in every other way each stays a body of its own.
    struct FHeap { TArray<int32> Bodies; TWeakObjectPtr<UStaticMeshComponent> Part; bool bStale = false; };
    // What comes off in one lump: where its middle is, how fast it goes and turns, and how long it passes through the rest. Since: when it came
    // off, if it is made some frames later; it then starts from where it would have been by now.
    struct FLoose { TArray<int32> Pieces; FVector Rest, V, W; double Pass = 0., Since = 0.; FTransform At; };
    struct FFallGroup { TArray<int32> Pieces; double At = 0.; FVector Hinge = FVector::ZeroVector; FVector HingeAxis = FVector::ZeroVector; bool bHinge = false; double HingeFor = 0.; bool bLean = false; };
    struct FHit { FVector At; double Reach; double When; };
    struct FCrumb
    {
        FVector X, V, W, From;          // From: as far as it has looked for what is in its way
        FQuat Q;
        FVector3f S;
        int32 Kind = 0, Slot = 0, Bounces = 0;
        bool bLive = false, bMeets = false;
        double Left = 0.;               // seconds until it is at Meets, or has to look again
        FVector Meets = FVector::ZeroVector, Normal = FVector::UpVector;
        TWeakObjectPtr<const UPrimitiveComponent> On;       // what it hit last: what it lies on
    };
    struct FCrack { TArray<FVector> P; TArray<float> W; FVector N; };
    struct FPuff { double At; FVector Where; float Scale; int32 Kind; float For; };
}

UCLASS()
class UPalmHotelNew : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static bool Wanted();
    static UPalmHotelNew* Of(const UObject* WorldContext);
    bool Stands() const { return bBuilt; }
    double GetLastHitTime() const { return Hits.IsEmpty() ? -1. : Hits.Last().When; }

    FBox2D Outline() const { FBox2D Box(ForceInit); if (bBuilt) for (const FVector& C : { FVector::ZeroVector, FVector(HouseW, HouseL, 0.) }) Box += FVector2D(ToWorld.TransformPosition(C)); return Box; }
    FString Build(const FTransform& BlockToWorld);
    FString BlastAt(const FVector& Where, float Radius);
    virtual void Clear();
    FString Facts() const;

    UFUNCTION(BlueprintCallable, Category="PalmHotelNew", meta=(WorldContext="WorldContext"))
    static FString Status(UObject* WorldContext);

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmHotelNew, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;

protected:
    using ELayer = PalmHN::ELayer;
    using EState = PalmHN::EState;

    virtual void Design();

    virtual FString SlotPath(int32 Slot) const;

    static void DressRoom(UPrimitiveComponent* Card, bool bDark, uint32 Hash, int32 Window);
    virtual bool OpenToCars() const { return false; }
    virtual FName HolderTag() const { return TEXT("PalmHotelBlock"); }
    FString BuildAt(const FTransform& At);
    double HouseW = 2400., HouseL = 3000., HouseH = 2700.;
    int32 GroundBatch = -1;
    bool bAwake = false;

    void DesignDetails();
    int32 AddPrism(ELayer Layer, const TArray<FVector2D>& Poly, double Z0, double Z1, uint8 Side, uint8 Top, uint8 Bottom, int32 Batch, int32 Join = -1, int32 SlotOfSide = -1, uint8 SlotThere = 0);
    int32 AddBox(ELayer Layer, const FVector& Min, const FVector& Max, uint8 Side, uint8 Top, uint8 Bottom, int32 Batch, int32 Join = -1);
    int32 BatchOf(const FString& Name);
    int32 CubeOf(const FVector& P);
    void Refresh(PalmHN::FPiece& Piece) const;

    void Fracture(const TArray<int32>& Which, ELayer Layer, TFunctionRef<double(const FVector&)> SizeAt, int32 MostSites, TArray<int32>& Made);
    bool Clip(PalmHN::FPart& Part, const FVector& N, double D, uint8 Slot) const;
    void Connect();
    void Weigh();
    bool StandsAt(const FVector& P, uint32 LayerMask) const;
    virtual void LoseCorners();
    void DropTheUnheld(double Now, const FVector& Hit);
    void MakeCracks(const PalmHN::FHit& Hit);
    void MakeBars();
    FVector InwardFrom(const FVector& Hit) const;
    void Tear();
    void FollowUp(bool bAll);
    bool Loaded(const UStaticMeshComponent* Part) const;
    void Tidy(double Now);

    FVector Rough(const FVector& P, const PalmHN::FPart& Part, ELayer Layer) const;
    float SootAt(const FVector& P, int32 Of = MAX_int32) const;
    // A part of the house is made in two halves: its triangles and its shapes on all threads at once (Emit, Shape and what FPalmHNCast does),
    // and on the game thread only what has to be done there (Finish, and the component).
    void Emit(FPalmHNMesh& Out, const PalmHN::FPiece& Piece, const FVector& Origin, float Dust, bool bPose, int32 OfHits = MAX_int32) const;
    TSharedPtr<PalmHN::FSolid> Shape(const PalmHN::FPiece& Piece, const FVector& Origin, double Shrink) const;
    UStaticMesh* Finish(FPalmHNCast& In, bool bTraced);
    UStaticMesh* Finish(const FPalmHNMesh& In);
    void Rebuild(const TArray<int32>& Which);
    bool RebuildDirty(double Seconds = 1.e9);       // false: there was no time for all of it
    void MakeBodies(const TArray<PalmHN::FLoose>& New, TArray<int32>* Made = nullptr);
    void SendOff(double Seconds);
    bool Carried(const UStaticMeshComponent* Part) const;
    void PassFor(int32 BodyIndex, double Seconds);
    void Split(int32 BodyIndex, TArray<PalmHN::FLoose>& Into);
    void TendBodies(double Now, float Dt);
    void Wake(int32 BodyIndex, double Now);
    void Pile(double Now);
    void Discard(UStaticMeshComponent* Part);
    void Sweep();
    void Unpile(int32 HeapIndex);

    static bool Recorded();
    void CarryHim(double Now);
    FVector HeldAt = FVector::ZeroVector;
    double HeldSince = 0., SaidAt = -10.;
    int32 Carrying = 0, LetGo = 0;

    void Crumbs(const FVector& Where, int32 Count, double Spread, const FVector& Push, double Speed, int32 Kind, float SizeLow, float SizeHigh);
    void TendCrumbs(float Dt);
    void Puff(const FVector& Where, float Scale, int32 Kind, float For);
    void TendPuffs(double Now);
    UStaticMeshComponent* NewPart(UStaticMesh* Mesh, bool bCollide);
    double Clock() const;

    UPROPERTY() TObjectPtr<AActor> Holder;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Slots;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> CrumbParts;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CrumbGlass;        // the panes themselves stay as smooth as they are
    int32 Frosted = -1;
    void Frost();
    FPalmHotelDust Cloud;
    FPalmRubbleSound Heard;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cards;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CrackPart;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BarPart;

    TArray<PalmHN::FPiece> Pieces;
    TArray<PalmHN::FBatch> Batches;
    TMap<FString, int32> BatchNames;
    TMap<FIntVector, int32> Cubes;      // the batches of what has been cut
    TArray<PalmHN::FBody> Bodies;
    TArray<PalmHN::FHeap> Heaps;
    TArray<TArray<int32>> ToPile;       // who shall lie in one heap, the fullest places last
    TArray<TPair<TWeakObjectPtr<UStaticMesh>, uint64>> Dead;    // meshes nobody shows any more, and the frame they went in
    double PileAt = 0.;
    TArray<PalmHN::FFallGroup> Falls;
    TArray<PalmHN::FLoose> Coming;      // broken out by a hit and not made yet, the largest last: they are the next
    TArray<PalmHN::FHit> Hits;
    TArray<PalmHN::FCrumb> Small;
    TArray<PalmHN::FCrack> Cracks;
    TArray<PalmHN::FPuff> PuffsToCome;
    TArray<FIntVector> GridCells;
    TMap<FIntVector, TArray<int32>> Grid;
    FTransform ToWorld = FTransform::Identity;
    FRandomStream Rng;
    bool bBuilt = false;
    double Limit = 1., CrumbsWakeUntil = 0.;
    struct FOld { int32 At = 0; uint64 NoneIn = 0; };
    TArray<FOld> OldCrumbs;             // of each kind: where to look for one that may fly again, and the frame in which there was none
    int32 Moving = 0;                   // blocks in motion, in the last frame
    int32 LookAt = 0, Splits = 0, MadeBodies = 0, PuffsMade = 0;
    int32 NextStep = 0;                 // what the last hit still has to do, see FollowUp; 0: nothing
    uint64 LastStep = 0, TornFrame = 0;
    double StirUntil = 0., TidyAt = 0.;
};
