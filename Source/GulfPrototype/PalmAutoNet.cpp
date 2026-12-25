#include "PalmAutoNet.h"
#include "PalmPed.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Algo/Reverse.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

#include "PalmMapBeach_Lanes.inl"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoNet, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarNetWalls(TEXT("palm.Auto.Net.Walls"), 1,
    TEXT("1 = a path is looked at between its own nodes as well: where a building went up over it he goes round, a gap too narrow for his shoulders counts as a longer way,\n")
    TEXT("and he never sets out for a node behind a wall; 0 = only the short cuts between two paths are looked at. Read when the net is built and whenever he sets out."));

struct FFreeWay { float X0, Y0, Z0, X1, Y1, Z1; };
const FFreeWay FreeWays[] = {
#define PALM_WALK_STRIP(Id, Tier, X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip) {X0, Y0, Z0, X1, Y1, Z1},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_STRIP
};
struct FStand { uint8 Kind; float X, Y, Z; };
const FStand FreeStands[] = {
#define PALM_WALK_SPOT(Kind, X, Y, Z, Yaw) {Kind, X, Y, Z},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_SPOT
};

constexpr double Apart = 1200.;             // between two nodes of one way
constexpr double Jumps = 2000.;             // so far from one way to the next
constexpr float NookRoad = 2500.f;          // so far from the middle of a lane nobody in a car looks for him
constexpr float Barred = 20000.f;           // what a short cut costs that runs into a wall: he rather goes 200 m round it
constexpr float Squeeze = 1200.f;           // and one where a ray gets through but he has to turn his way past a post or the end of a wall
constexpr int32 Together = 8;               // so many nodes are a part of the city, fewer may be the inside of a house
constexpr int32 LinksAFrame = 50, SpotsAFrame = 4, PopsAFrame = 400;
const FVector Belt(0., 0., 92.);            // from the ground, where the nodes are
}

FPalmAutoLaw::FPalmAutoLaw(const UWorld* World)
{
    if (!World) return;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        if (const APalmVehicle* const Ride = Each.Get(); Ride && !Ride->IsHidden() && Ride->GetDisplayName().Contains(TEXT("Police"))) Cars.Add(Ride->GetActorLocation());
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        if (const APalmPed* const Ped = Cast<APalmPed>(Each.Get()); Ped && Ped->IsOfficer() && Ped->IsAvailable() && !Ped->IsHidden()) Officers.Add(Ped->GetActorLocation());
}

double FPalmAutoLaw::Nearest(const TArray<FVector, TInlineAllocator<16>>& Them, const FVector& At)
{
    double Least = UE_BIG_NUMBER;
    for (const FVector& One : Them) Least = FMath::Min(Least, FVector::Dist2D(One, At));
    return Least;
}

// ---- building it

void FPalmAutoNet::Tie(int32 A, int32 B, float Long, float Costs)
{
    if (Links[A].ContainsByPredicate([B](const FLink& L) { return L.To == B; })) return;
    Links[A].Add({B, Long, Costs});
    Links[B].Add({A, Long, Costs});
}

void FPalmAutoNet::Dearer(int32 A, int32 B, float More)
{
    for (FLink& L : Links[A]) if (L.To == B) L.Cost += More;
    for (FLink& L : Links[B]) if (L.To == A) L.Cost += More;
}

void FPalmAutoNet::Place()
{
    int32 Strip = 0;
    for (const FFreeWay& Free : FreeWays)
    {
        const FVector A(Free.X0, Free.Y0, Free.Z0), B(Free.X1, Free.Y1, Free.Z1);
        const int32 Count = FMath::Max(1, FMath::RoundToInt32(FVector::Dist2D(A, B) / Apart));
        for (int32 K = 0; K <= Count; ++K)
        {
            const int32 I = Nodes.Emplace(FNode{FMath::Lerp(A, B, double(K) / Count), Strip});
            Links.AddDefaulted();
            if (K > 0)
            {
                const float Long = float(FVector::Dist2D(Nodes[I - 1].At, Nodes[I].At));
                Tie(I - 1, I, Long, Long);
            }
        }
        ++Strip;
    }
    for (const FStand& Each : FreeStands)
        if (Each.Kind == Shore && Each.Z > -260.f) Places.Add({FVector(Each.X, Each.Y, Each.Z), Each.Kind});       // lower than that he swims
}

// To the nearest node of every other way close by: with all of them it would have fifty links.
void FPalmAutoNet::Link(int32 I)
{
    FNode& Node = Nodes[I];
    double Least = UE_BIG_NUMBER;
    const FVector2D P(Node.At);
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
        Least = FMath::Min(Least, FVector2D::DistSquared(P, FMath::ClosestPointOnSegment2D(P, FVector2D(L.az, L.ax) * 100., FVector2D(L.bz, L.bx) * 100.)));
    Node.Road = float(FMath::Sqrt(Least));

    // The table was measured before the hotels: some of its paths run through what stands there now.
    if (bLooks && Nodes.IsValidIndex(I + 1) && Nodes[I + 1].Strip == Node.Strip)
    {
        const FVector A = Node.At + Belt, B = Nodes[I + 1].At + Belt;
        if (Walled(A, B)) { ++Built; Dearer(I, I + 1, Barred); Node.bShut = Nodes[I + 1].bShut = true; }        // one of the two is inside: which one, Part finds out
        else if (Tight(A, B)) { ++Tights; Dearer(I, I + 1, Squeeze); }
    }

    struct FBest { int32 Strip, Node; double Far; };
    TArray<FBest, TInlineAllocator<16>> Best;
    for (int32 J = 0; J < Nodes.Num(); ++J)
    {
        const FNode& Other = Nodes[J];
        if (Other.Strip == Node.Strip || FMath::Abs(Other.At.Z - Node.At.Z) > 120.) continue;
        const double Far = FVector::DistSquared2D(Other.At, Node.At);
        if (Far > Jumps * Jumps) continue;
        if (FBest* const Its = Best.FindByPredicate([&Other](const FBest& B) { return B.Strip == Other.Strip; })) { if (Far < Its->Far) { Its->Far = Far; Its->Node = J; } }
        else Best.Add({Other.Strip, J, Far});
    }
    for (const FBest& B : Best)
    {
        if (Links[I].ContainsByPredicate([&B](const FLink& L) { return L.To == B.Node; })) continue;
        const float Long = float(FMath::Sqrt(B.Far));
        const bool bWall = Walled(Node.At + Belt, Nodes[B.Node].At + Belt), bTight = bLooks && !bWall && Tight(Node.At + Belt, Nodes[B.Node].At + Belt);
        Walls += bWall;
        Tights += bTight;
        Tie(I, B.Node, Long, Long * 1.5f + (bWall ? Barred : bTight ? Squeeze : 200.f));
    }
}

// Where a building went up over a path, the few nodes on one side of its wall are inside. Nobody sees him there, so he would rather hide there than anywhere else, and he never gets in. An alley
// has walls round it as well, but its own path is whole: that one he gets into.
void FPalmAutoNet::Part()
{
    TBitArray<> Seen(false, Nodes.Num());
    TArray<int32> Its;
    for (int32 I = 0; I < Nodes.Num(); ++I)
    {
        if (Seen[I]) continue;
        Its.Reset();
        Its.Add(I);
        Seen[I] = true;
        bool bCut = false;
        for (int32 K = 0; K < Its.Num(); ++K)
        {
            bCut |= Nodes[Its[K]].bShut;
            for (const FLink& L : Links[Its[K]]) if (L.Cost < Barred && !Seen[L.To]) { Seen[L.To] = true; Its.Add(L.To); }
        }
        const bool bInside = bCut && Its.Num() < Together;
        for (const int32 Each : Its) Nodes[Each].bShut = bInside;
        Shuts += bInside ? Its.Num() : 0;
    }
}

bool FPalmAutoNet::Walled(const FVector& A, const FVector& B) const
{
    const UWorld* const Its = World.Get();
    if (!Its) return false;
    const FVector Way = (B - A).GetSafeNormal2D(), Aside(-Way.Y * 50., Way.X * 50., 0.);
    FCollisionQueryParams Query(NAME_None, false);
    for (const double Side : {0., 1., -1.})         // a lamp or a tree stands in one of the three, a wall in all of them
    {
        bool bWall = false;
        for (int32 Looks = 0; Looks < 6 && !bWall; ++Looks)
        {
            FHitResult Hit;
            if (!Its->LineTraceSingleByChannel(Hit, A + Aside * Side, B + Aside * Side, ECC_Pawn, Query)) break;
            const AActor* const It = Hit.GetActor();
            if (It && It->IsA<APawn>()) Query.AddIgnoredActor(It);
            else bWall = true;
        }
        if (!bWall) return false;
    }
    return true;
}

// The same as wide as he is, for what the rays pass: beside the end of a wall one of them is free, and he runs against it all the same.
bool FPalmAutoNet::Tight(const FVector& A, const FVector& B) const
{
    const UWorld* const Its = World.Get();
    if (!Its) return false;
    const FVector Way = (B - A).GetSafeNormal2D(), Aside(-Way.Y * 50., Way.X * 50., 0.);
    FCollisionQueryParams Query(NAME_None, false);
    for (const double Side : {0., 1., -1.})
    {
        bool bWall = false;
        for (int32 Looks = 0; Looks < 6 && !bWall; ++Looks)
        {
            FHitResult Hit;
            if (!Its->SweepSingleByChannel(Hit, A + Aside * Side, B + Aside * Side, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(34.f), Query)) break;
            const AActor* const It = Hit.GetActor();
            if (It && It->IsA<APawn>()) Query.AddIgnoredActor(It);
            else bWall = true;
        }
        if (!bWall) return false;
    }
    return true;
}

bool FPalmAutoNet::Build(const UWorld* Its)
{
    World = Its;
    switch (Stage)
    {
    case EStage::Empty:
        if (Nodes.Num()) return true;           // the sample table: too few to go anywhere
        Place();
        if (Nodes.Num() < 20) return true;
        Stage = EStage::Links;
        Slice = 0;
        bLooks = CVarNetWalls.GetValueOnGameThread() != 0;
        break;
    case EStage::Links:
        for (const int32 Last = FMath::Min(Nodes.Num(), Slice + (bLooks ? LinksAFrame / 2 : LinksAFrame)); Slice < Last; ++Slice) Link(Slice);
        if (Slice < Nodes.Num()) break;
        if (bLooks) Part();
        Stage = EStage::Spots;
        Slice = 0;
        break;
    case EStage::Spots:
        for (const int32 Last = FMath::Min(Places.Num(), Slice + SpotsAFrame); Slice < Last; ++Slice)
        {
            FSpot& Spot = Places[Slice];
            double Least = 6000. * 6000.;
            for (const bool bAny : {false, true})           // the nearest from which he gets to it, and without one just the nearest
            {
                if (Spot.Node != INDEX_NONE) break;
                for (int32 J = 0; J < Nodes.Num(); ++J)
                    if (const double Away = FVector::DistSquared2D(Nodes[J].At, Spot.At); Away < Least && (bAny || !Walled(Nodes[J].At + Belt, Spot.At + Belt))) { Least = Away; Spot.Node = J; }
            }
            Spot.Off = float(FMath::Sqrt(Least));
        }
        if (Slice < Places.Num()) break;
        Clear();
        Reaches = MAX_flt;
        for (int32 I = 0; I < Nodes.Num(); ++I) if (Nodes[I].Road >= NookRoad && !Nodes[I].bShut) Put(I, 0.f, 0.f, INDEX_NONE);
        Stage = EStage::Nooks;
        break;
    case EStage::Nooks:
        if (!Spreads()) break;
        for (int32 I = 0; I < Nodes.Num(); ++I) Nodes[I].Nook = Far(I);
        Stage = EStage::Stands;
        UE_LOG(LogPalmAutoNet, Display, TEXT("PALM_AUTO net stands: nodes=%d ways=%d shore=%d walled=%d built_over=%d tight=%d shut_in=%d"), Nodes.Num(), int32(UE_ARRAY_COUNT(FreeWays)), Places.Num(),
            Walls, Built, Tights, Shuts);
        break;
    default: break;
    }
    return Stage == EStage::Stands;
}

// ---- the ways over it

void FPalmAutoNet::Clear()
{
    Cost.Init(MAX_flt, Nodes.Num());
    Run.Init(0.f, Nodes.Num());
    By.Init(INDEX_NONE, Nodes.Num());
    Heap.Reset();
    Feared.Reset();
    bFromShut = false;
}

void FPalmAutoNet::Put(int32 Node, float Costs, float Long, int32 From)
{
    if (Costs >= Cost[Node]) return;
    Cost[Node] = Costs;
    Run[Node] = Long;
    By[Node] = From;
    Heap.HeapPush({Costs, Node});
}

void FPalmAutoNet::Spread(const FVector& From, float Reach, double Clock, TConstArrayView<FFear> Fears)
{
    Clear();
    Feared.Append(Fears.GetData(), Fears.Num());
    Reaches = Reach;
    Now = Clock;
    for (auto It = Closed.CreateIterator(); It; ++It) if (It.Value() < Clock) It.RemoveCurrent();
    const auto IsHere = [this, &From](int32 I) { return FMath::Abs(Nodes[I].At.Z - From.Z) < 400. && !Closed.Contains(Pair(I, I)); };
    // He begins with a node he gets to from where he stands, and with one behind a wall only if there is no other.
    double Least = 4000., Behind = UE_BIG_NUMBER;
    for (int32 I = 0; I < Nodes.Num(); ++I)
    {
        if (!IsHere(I)) continue;
        const double Away = FVector::Dist2D(From, Nodes[I].At);
        if (!Nodes[I].bShut) Behind = FMath::Min(Behind, Away);
        if (Away < Least && !Walled(From, Nodes[I].At + Belt)) Least = Away;
    }
    const bool bBehind = Least >= 4000.;
    if (bBehind) Least = Behind;
    if (Least > 4000.) return;          // nobody gets anywhere from here
    for (int32 I = 0; I < Nodes.Num(); ++I)
        if (const double Away = FVector::Dist2D(From, Nodes[I].At); Away < Least + 500. && IsHere(I) && (bBehind ? !Nodes[I].bShut : !Walled(From, Nodes[I].At + Belt)))
        {
            Put(I, float(Away) * 1.5f, float(Away), INDEX_NONE);
            bFromShut |= Nodes[I].bShut;            // he is in there himself
        }
}

bool FPalmAutoNet::Spreads()
{
    for (int32 Pops = 0; Pops < PopsAFrame && Heap.Num(); ++Pops)
    {
        FNext Top;
        Heap.HeapPop(Top, EAllowShrinking::No);
        if (Top.Cost > Cost[Top.Node]) continue;
        if (Run[Top.Node] > Reaches) continue;
        for (const FLink& L : Links[Top.Node])
        {
            if (Closed.Num() && Closed.Contains(Pair(Top.Node, L.To))) continue;
            float Costs = Top.Cost + L.Cost;
            for (const FFear& Fear : Feared) if (FVector2D::DistSquared(FVector2D(Nodes[L.To].At), Fear.At) < FMath::Square(Fear.Within)) Costs += Fear.Cost;
            Put(L.To, Costs, Run[Top.Node] + L.Long, Top.Node);
        }
    }
    return Heap.Num() == 0;
}

bool FPalmAutoNet::WayTo(int32 Node, TArray<int32>& Out) const
{
    Out.Reset();
    if (Far(Node) < 0.f) return false;
    for (int32 I = Node, Guard = 0; I != INDEX_NONE && Guard < Nodes.Num(); I = By[I], ++Guard) Out.Add(I);
    Algo::Reverse(Out);
    return true;
}

bool FPalmAutoNet::IsPlace(const FVector& At) const
{
    if (!Stands()) return false;
    for (const FNode& Node : Nodes)
        if (Node.Nook >= 0.f && Node.Nook < 12000.f && FMath::Abs(Node.At.Z - At.Z) < 400. && FVector::DistSquared2D(Node.At, At) < 2000. * 2000.) return true;
    return false;
}

// ---- along one of them

void FPalmAutoWay::Set(TArray<int32>&& Way, const FPalmAutoNet& Net, const FVector& At)
{
    Nodes = MoveTemp(Way);
    Leg = 0;
    LooksAt = 0.;
    // He may have gone on since the way was looked for: not back to its beginning.
    double Least = UE_BIG_NUMBER;
    // The first of them he gets to from here. A nearer one later on may stand on the other side of the very wall the way leads round.
    const bool bLooks = CVarNetWalls.GetValueOnGameThread() != 0;
    for (int32 I = 0, Last = FMath::Min(Nodes.Num(), 6); I < Last; ++I)
        if (const double Away = FVector::DistSquared2D(Net.All()[Nodes[I]].At, At); Away < Least && (I == 0 || !bLooks || !Net.Walled(At, Net.All()[Nodes[I]].At + Belt))) { Least = Away; Leg = I; }
}

bool FPalmAutoWay::Next(const AActor& Him, const FPalmAutoNet& Net, double Clock, FVector& OutTo)
{
    const FVector P = Him.GetActorLocation();
    while (Nodes.IsValidIndex(Leg) && FVector::DistSquared2D(P, Net.All()[Nodes[Leg]].At) < 150. * 150.) ++Leg;
    if (!Nodes.IsValidIndex(Leg)) return false;
    if (Clock >= LooksAt && Nodes.IsValidIndex(Leg + 1))
    {
        LooksAt = Clock + .3;
        const FVector After = Net.All()[Nodes[Leg + 1]].At;
        if (FVector::DistSquared2D(P, After) < 2600. * 2600.)
        {
            FHitResult Hit;
            const FCollisionQueryParams Query(NAME_None, false, &Him);
            if (!Him.GetWorld()->SweepSingleByChannel(Hit, P + FVector(0., 0., 14.), FVector(After.X, After.Y, FMath::Max(P.Z, After.Z + 92.) + 14.), FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(38.f, 64.f), Query)) ++Leg;
        }
    }
    OutTo = Net.All()[Nodes[Leg]].At;
    return true;
}

double FPalmAutoWay::Left(const FPalmAutoNet& Net, const FVector& At) const
{
    if (!Nodes.IsValidIndex(Leg)) return 0.;
    double Long = FVector::Dist2D(At, Net.All()[Nodes[Leg]].At);
    for (int32 I = Leg + 1; I < Nodes.Num(); ++I) Long += FVector::Dist2D(Net.All()[Nodes[I - 1]].At, Net.All()[Nodes[I]].At);
    return Long;
}

void FPalmAutoWay::Shut(FPalmAutoNet& Net, double Clock) const
{
    if (!Nodes.IsValidIndex(Leg)) return;
    Net.Shut(Leg > 0 ? Nodes[Leg - 1] : Nodes[Leg], Nodes[Leg], Clock + 60.);
}
