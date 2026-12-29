#pragma once

#include "CoreMinimal.h"
#include "PalmTiny.h"
#include "PalmWallPlan.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tasks/Task.h"
#include "PalmWalls.generated.h"

class AActor;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTexture2D;

// The walls of the back streets have been there for forty years and look like yesterday's. Here they get what time puts on a wall: heaps of bills glued one over the
// other and ripped half down again, names and creatures from a spray can, mended plaster, black streaks under the sills, mud splashed up from the gutter. The program
// paints it all, asks each wall with rays where it is free, and lays the pictures on it in one mesh for some thirty metres; windows, doors, shops, pipes and whatever
// else stands before the wall stay clear. The same town every time. Garden walls, the houses behind the hotels and the back alley only: to the street the hotels keep
// theirs clean. A long garden wall
// is no single colour, either: every eighteen metres or so somebody else has painted it, long ago, and it peels, and cracks along the blocks it is built of. And before
// them, where no broom comes, lies what the wind has brought: dust, weeds in the joint, dry leaves, spilt drinks, gum, and drops from the cans under what was sprayed.
// And over their tops hangs in many places what grows behind them, full of flowers.
//   palm.Walls 0        bare walls, as before, at once
//   palm.Walls.Coat 0   bills and graffiti on walls of one colour
//   palm.Walls.Pavement 0   nothing on the ground before them
//   palm.Walls.Streets 0   nor on all the other pavements, where no wall of these stands
//   palm.Walls.Alley 0   the backs of the hotels stay clean
//   palm.Walls.Vines 0   nothing grows over the garden walls
//   palm.Walls.Check    counts what lies too deep, on a window, past the end of its wall or in the air: should all be 0
UCLASS()
class GULFPROTOTYPE_API UPalmWalls : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return true; }     // it is painted behind the black picture, and the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmWalls, STATGROUP_Tickables); }

    void Check();

private:
    enum class EStage : uint8 { Waits, Reads, Paints, Dyes, Hangs };
    enum class EHit : uint8 { Air, Wall, Other };
    struct FDepth { float Out = 0.f; UPrimitiveComponent* Its = nullptr; };         // where a ray met a surface that looks the right way
    struct FArt;            // the pictures, made in the background
    struct FMade;           // what hangs on one wall, made in the background
    struct FSprout;         // the pictures of what grows over it
    struct FWall
    {
        enum EState : uint8 { Fresh, Plans, Hung, Bare };
        FTransform At;                              // its left end on the ground: out along +X, to the right for whoever looks at it along -Y
        FPalmWallStretch On;
        TArray<float> Joints;                       // of a garden wall: where each of its pieces begins,
        TArray<double> Ridges;                      // and how high in the world its ridge is
        TWeakObjectPtr<UPrimitiveComponent> House;  // the house or the garden wall it belongs to
        TArray<TWeakObjectPtr<UPrimitiveComponent>> Parts;      // in the alley: all the pieces that this wall is made of; House is the first
        TWeakObjectPtr<UPrimitiveComponent> Of;     // and what the rays find there: before an old house may stand a new ground floor
        FPalmWallStretch As;                        // what was known of it before the first ray,
        FVector Stood = FVector::ZeroVector;        // and where: when what they found is taken down they start again from there
        EState Is = Fresh;
        bool bGarden = false;
        bool bAlley = false;
        bool bBack = false;                         // of a garden wall: the side that looks away from its road, at whatever lies behind it
        bool bShutter = false;                      // in the alley: a roller shutter, a hand's breadth or two behind the wall that holds it
        double Later = 0.;                          // and that is not looked at before
        bool bOpen = false;                         // no wall at all: a piece of pavement, on the ground at its northern end. To the right is south, and out is east
        struct FStep { float R, Out, Up; int32 Corner; };
        TArray<FStep> Due;                          // of that: the places still to be asked for, and how high it should be there. Those with no corner lie where people walk
        float Clear = 0.f;                          // in the alley: where it has no window for certain,
        TArray<FVector2f> Panes;                    // and from where to where a piece goes that holds a window or a door
        int32 Framed = 0;                           // how many of those have been measured
        bool bBlind = false;                        // a garden wall that stops no ray: then the box of its mesh is believed
        float Plane = 0.f;                          // where the wall is along +X; the rays find out
        float Top = 0.f;                            // of a garden wall: how high it is, its cap and all
        int32 Asked = INDEX_NONE;                   // the next cell to ask for; before the first the ground, the plane and the upper edge
        int32 Free = 0, Shut = 0, Air = 0;          // cells
        TArray<uint8> Cells;                        // 0 free, 1 something is before the wall, 2 there is no wall
        TArray<FPalmWallBox> Taken, Holes;          // what the latter two and the last alone make together, and then their edges, found one by one
        TSharedPtr<FMade, ESPMode::ThreadSafe> Made;
        UE::Tasks::FTask Work;
        TWeakObjectPtr<UStaticMeshComponent> Flat, Loose, Vines;
        TArray<FPalmWallBox> Sheets;                // as they hang, for Check
        FIntVector Faults = FIntVector::ZeroValue;
        int32 Bills = 0, Paints = 0, Rest = 0, Skipped = 0, Coats = 0, Cracks = 0, Dust = 0, Litter = 0, Mounds = 0, Tris = 0, Tries = 0;
    };

    void Clear();
    bool Start();                       // looks whether the last game has kept the pictures
    bool Draw();                        // draws the words and sends the rest to the background
    bool Dye();                         // one picture a call; true when all are there
    void Sow();                         // flowers and leaves are painted, too, or read
    bool Sprouts();                     // and this is what they are made of; true when that is there, or there will be none
    void FindHouses();
    void FindAlley(TConstArrayView<UStaticMeshComponent*> Pieces, TConstArrayView<UStaticMeshComponent*> Holders);     // the backs of the hotels and the low walls of their yards: the map has put them together from pieces, and some hold a window
    void FindShutters(TConstArrayView<UStaticMeshComponent*> Pieces);   // and where lorries drive in
    void Watch(double Time);            // whether they have what others build before them and on them, and whether that is another than it was
    FWall& Add(UPrimitiveComponent& House, const FVector& Out, const FVector& At);
    void Renew(FWall& Wall);            // as it was before the first ray
    void Murals();                      // tells every wall which large paintings it gets, so that none has its like in sight
    bool FindGarden();                  // its walls stand only after the picture has opened; true when they have been found
    void Shops(FWall& Wall) const;      // keeps clear of the small shops and what they hang beside them
    int32 Nearest(const FVector& Eye, bool bFar, bool bStreets = true) const;       // the next one to ask; bFar: garden walls however far off; bStreets: pavements without walls, too
    bool Look(FWall& Wall, double Until);       // asks with rays; true when all is known, or it is no wall
    float OffOf(const FWall& Wall) const;                   // how far before it the pictures lie
    bool IsFlat(const FWall& Wall, float Out) const;        // a place that far out still belongs to its plane
    bool Survey(FWall& Wall);           // the ground, the plane and the upper edge; false: nobody can stand before it
    void FindStreets();                 // the pavements that none of the garden walls looks after, as soon as others know where people walk there
    bool Tread(FWall& Wall, double Until);      // from there to all sides, as far as it is level and paved with the same; true when all is known
    void Crown(FWall& Wall);            // how the top of a garden wall leans back
    void Frame(FWall& Wall, const FVector2f& Piece);    // the windows and doors in one piece of it
    bool Shutter(FWall& Wall);          // from where to where it goes; false: there is none
    bool Slats(FWall& Wall, double Until);      // its folds, one height after the other; true when all are known
    bool Below(const FWall& Wall, float R, float Out, float& Up, const UMaterialInterface** Of = nullptr);     // how high the pavement is there, so far out from the wall, and what it is made of
    EHit Ask(const FWall& Wall, float R, float U, float From, float To, FDepth& Met);
    void Upstairs(FWall& Wall);         // the sills over the ground floor: only those with bare wall under them
    void Plan(FWall& Wall);             // off to the background
    void Hang(FWall& Wall);
    void Grow(FWall& Wall);             // and a moment later what hangs over it, for both at once would take too long
    bool IsWatched(const FWall& Wall) const;    // he would see it come
    UMaterialInstanceDynamic* Soft(double Time);    // a paint that is not there yet, for what is hung while he looks on
    void Come(double Time);             // and now it comes
    void Soak();                        // wet paper is dark and shines
    void Taste();                       // the first time a paint is drawn holds up the picture: behind the black one a crumb of each hangs before the camera
    void Report();
    UStaticMeshComponent* Put(UStaticMesh* Mesh, const FTransform& At, float Far, bool bGrown = false) const;      // bGrown: it throws a shadow and moves in the wind

    UPROPERTY(Transient) TObjectPtr<AActor> Holder;
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Pictures;               // the colours, which way it leans, how smooth it is
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInterface>> Base;           // of the game: laid on a surface, cut out
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Paints;   // on the wall, before it
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Softs;    // as the first of them, one for all that was hung within a quarter of a second
    UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> Foliage;                // colours, and which way they lean
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Leaf;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Blooms;   // the first for what has grown, the others for what is growing
    struct FSoft { double From = 0.; bool bThere = false; int32 Bloom = INDEX_NONE; TArray<TWeakObjectPtr<UStaticMeshComponent>> Later; };
    TArray<FSoft> Coming;               // one for each of these; what sticks out from the wall comes last
    TSharedPtr<FArt, ESPMode::ThreadSafe> Art;
    UE::Tasks::FTask Work;
    TSharedPtr<FSprout, ESPMode::ThreadSafe> Sprout;
    UE::Tasks::FTask Sowing;
    TArray<FWall> Walls;
    TArray<int32, TInlineAllocator<8>> Planned;     // that are in the background
    TWeakObjectPtr<UPrimitiveComponent> Garden;
    TWeakObjectPtr<UStaticMeshComponent> Crumb;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> Unseen;     // what stops a ray and no eye
    TArray<TWeakObjectPtr<const UMaterialInterface>> Paved;     // what people walk on
    TArray<bool> Trodden;               // the strips they walk along that have been seen to
    FPalmBlack Black;
    EStage Stage = EStage::Waits;
    int32 Now = INDEX_NONE, Turn = 0, Rays = 0, Seen = 0;
    float Soaked = -1.f;
    double RushTill = 0., SoakAt = 0., SeekAt = 0., GardenAt = 0., StreetsAt = 0., StandAt = 0., OpenAt = 0., HangAt = 0., TellAt = 0., OffAt = 0., Took = 0., Slowest = 0., Seconds = 0.;
    bool bMurals = false;               // which large paintings, told once at the start,
    bool bDealt = false;                // and whether each wall knows which of them are its own
    bool bFailed = false, bHidden = false, bHouses = false, bGarden = false, bStand = false, bBuilt = false, bOnWall = true, bKept = false, bGrows = false;
    uint32 Raised = 0;
};
