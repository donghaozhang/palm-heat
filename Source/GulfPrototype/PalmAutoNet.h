#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "PalmPose.h"
#include "PalmProp.h"

class AActor;
class UWorld;

// What one of his small brains wants of the hands this frame. UPalmAuto has the keys and the stick, and does it.
struct FPalmAutoWish
{
    FVector To = FVector::ZeroVector;
    FRotator Look = FRotator::ZeroRotator;
    FKey Tap;
    bool bGo = false, bLook = false;
    bool bRun = false, bSlow = false;       // as fast as he can, or at a walk; without either he jogs
    bool bLow = false;                      // crouched
    bool bGreets = false;                   // he has a moment for whoever comes along
    bool bAim = false, bFire = false;       // the gun at his eye, and the trigger held
    float Quick = 1.6f;                     // how fast he looks there
    EPalmPose Pose = EPalmPose::None;       // what he does with his hands meanwhile, and what is in them
    EPalmProp Prop = EPalmProp::None;
};

// Where the police are now: the officers on foot, and their cars.
struct FPalmAutoLaw
{
    TArray<FVector, TInlineAllocator<16>> Officers, Cars;
    explicit FPalmAutoLaw(const UWorld* World);
    /** Centimetres to the nearest of them; a very large number if there is none. */
    static double Nearest(const TArray<FVector, TInlineAllocator<16>>& Them, const FVector& At);
};

// The pavements, alleys and paths of the city as one net, so that he can go somewhere on foot and not only away from something. It is built from the table
// of the free ways, a slice a frame, when he begins to play by himself; without the table it stays empty, and he does without it.
class FPalmAutoNet
{
public:
    struct FNode
    {
        FVector At;                 // on the ground
        int32 Strip = 0;
        float Road = 0.f;           // from the middle of the nearest lane, cm
        float Nook = -1.f;          // on foot to the nearest place well away from every road, cm; below zero: none
        bool bShut = false;         // inside a building that went up over the path: he does not get there
    };
    struct FSpot { FVector At; uint8 Kind = 0; int32 Node = INDEX_NONE; float Off = 0.f; };     // Off: from the node to it, where there is no path
    struct FFear { FVector2D At; float Within = 0.f, Cost = 0.f; };
    static constexpr uint8 Shore = 4;

    /** Once a frame until it is true: the net stands. The table knows the ways and not what stands between two of them: with a world the net looks, and keeps
        a short cut that runs into a wall for when there is no other. */
    bool Build(const UWorld* Its = nullptr);
    bool Stands() const { return Stage == EStage::Stands && Nodes.Num() >= 20; }

    /** Begins to look how far everything is from there, up to Reach; whoever is feared makes the ways near him long. */
    void Spread(const FVector& From, float Reach, double Clock, TConstArrayView<FFear> Fears = {});
    /** Once a frame until it is true. */
    bool Spreads();
    /** After that: as he goes, cm; below zero: he does not get there. */
    float Far(int32 Node) const { return Cost.IsValidIndex(Node) && Cost[Node] < MAX_flt && (bFromShut || !Nodes[Node].bShut) ? Run[Node] : -1.f; }
    bool WayTo(int32 Node, TArray<int32>& Out) const;

    /** Something stands there: not that way until then. The same node twice: he does not get to it from where he stands. */
    void Shut(int32 A, int32 B, double Until) { Closed.Add(Pair(A, B), Until); }
    /** A wall, a pane or a fence between the two, both as high as his belt, and no way past it within a step. People and cars do not count: they go. */
    bool Walled(const FVector& A, const FVector& B) const;
    /** Nothing as wide as he is gets through there in a straight line: he does, with a turn. */
    bool Tight(const FVector& A, const FVector& B) const;
    /** Is there a nook to run to from about here? */
    bool IsPlace(const FVector& At) const;

    const TArray<FNode>& All() const { return Nodes; }
    const TArray<FSpot>& Spots() const { return Places; }

private:
    enum class EStage : uint8 { Empty, Links, Spots, Nooks, Stands };
    struct FLink { int32 To = 0; float Long = 0.f, Cost = 0.f; };
    using FLinks = TArray<FLink, TInlineAllocator<6>>;
    struct FNext { float Cost; int32 Node; bool operator<(const FNext& Other) const { return Cost < Other.Cost; } };

    TArray<FNode> Nodes;
    TArray<FLinks> Links;
    TArray<FSpot> Places;
    TArray<float> Cost, Run;
    TArray<int32> By;
    TArray<FNext> Heap;
    TArray<FFear, TInlineAllocator<16>> Feared;
    TMap<uint64, double> Closed;
    TWeakObjectPtr<const UWorld> World;
    EStage Stage = EStage::Empty;
    int32 Slice = 0, Walls = 0, Built = 0, Tights = 0, Shuts = 0;       // short cuts into a wall; pieces of a path something was built over; narrow places; nodes nobody gets to
    bool bLooks = false, bFromShut = false;
    float Reaches = 0.f;
    double Now = 0.;

    static uint64 Pair(int32 A, int32 B) { return uint64(uint32(FMath::Min(A, B))) << 32 | uint32(FMath::Max(A, B)); }
    void Place();
    void Link(int32 I);
    void Tie(int32 A, int32 B, float Long, float Costs);
    void Dearer(int32 A, int32 B, float More);
    void Part();
    void Clear();
    void Put(int32 Node, float Costs, float Long, int32 From);
};

// He goes along a way over the net: from node to node, and past those he need not touch.
struct FPalmAutoWay
{
    TArray<int32> Nodes;
    int32 Leg = 0;
    double LooksAt = 0.;

    void Set(TArray<int32>&& Way, const FPalmAutoNet& Net, const FVector& At);
    /** Where to now. False: he is at the end of it. */
    bool Next(const AActor& Him, const FPalmAutoNet& Net, double Clock, FVector& OutTo);
    /** How much of it is left, cm. */
    double Left(const FPalmAutoNet& Net, const FVector& At) const;
    /** He does not get past what stands before him. */
    void Shut(FPalmAutoNet& Net, double Clock) const;
};
