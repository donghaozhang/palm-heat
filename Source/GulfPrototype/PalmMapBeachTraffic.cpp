#include "PalmMapBeachTraffic.h"

#include "PalmMap.h"
#include "PHConv.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "PalmMapBeach_Lanes.inl"

namespace
{
bool GPalmBeachActive = false;
FVector GPalmBeachStart = FVector(-980., 6200., 0.);

int32 GPalmBeachLoops = 3;
FAutoConsoleVariableRef CVarPalmBeachLoops(TEXT("palm.Traffic.Beach.Loops"), GPalmBeachLoops,
    TEXT("On a map with its own lane table (the Beach City map): how many of the table's core loops the cars drive, in the order B (the stretch he starts on), A, C. ")
    TEXT("3 = all three (default), 1 = loop B alone. Read when a session starts. Start switch -PalmBeachLoops=."));
float GPalmBeachHeavy = 0.f;
FAutoConsoleVariableRef CVarPalmBeachHeavy(TEXT("palm.Traffic.Beach.Heavy"), GPalmBeachHeavy,
    TEXT("On the Beach City map: the share of trucks among the driving cars, 0 to 0.4. 0 = none (default: a truck's turn entry of 9 m cuts 1.8 m inside a corner, over the planted kerb bulbs: ")
    TEXT("the offline drive). Above 0 the trucks keep to the table's heavy circuits west of the second street. Read when a session starts. Start switch -PalmBeachHeavy=."));
int32 GPalmBeachHidden = 1;
FAutoConsoleVariableRef CVarPalmBeachHidden(TEXT("palm.Traffic.Beach.Hidden"), GPalmBeachHidden,
    TEXT("On the Beach City map, the rule 'a car is put where he does not look': 1 = a place inside the picture's cone that houses hide from his camera counts as unseen (default; ")
    TEXT("he looks along the whole strip, and without this no car of the loop he faces can be put on a street). 0 = the cone alone, as on the old island. Start switch -PalmBeachHidden=."));
int32 GPalmBeachBothWays = 0;
FAutoConsoleVariableRef CVarPalmBeachBothWays(TEXT("palm.Traffic.Beach.BothWays"), GPalmBeachBothWays,
    TEXT("On the Beach City map: 0 = the cars drive the core loops clockwise only (default: as the old island's circuits; the strip then has cars in ONE direction, in the hotel-side lane). ")
    TEXT("1 = every fourth car drives the table's circuit BX: block B the other way round, every turn a LEFT turn, so that the strip's beach-side lane has cars too ")
    TEXT("(the order of the loops is then B, BX, A, C). NOT THE DEFAULT: left turns are new to the corner driver. Read when a session starts. Start switch -PalmBeachBothWays=."));
FString GPalmBeachOnly;
int32 GPalmBeachFollow = 1;
FAutoConsoleVariableRef CVarPalmBeachFollow(TEXT("palm.Traffic.Beach.Follow"), GPalmBeachFollow,
    TEXT("On the Beach City map: 1 = the cars go with the player (default): they drive round all blocks, most of them round his, and those far behind him move on to where he is, ")
    TEXT("always out of his sight. 0 = every car stays on the loop palm.Traffic.Beach.Loops gave it. Read when a session starts. Start switch -PalmBeachFollow=."));

float GPalmTrafficThrough = 3.f;
FAutoConsoleVariableRef CVarPalmTrafficThrough(TEXT("palm.Traffic.Through"), GPalmTrafficThrough,
    TEXT("On the Beach City map: how many cars drive round two or three blocks at once, and so straight on over the crossings between them, for one that drives round a single block (default 3). ")
    TEXT("0 = every car turns at every corner, as before. Read when a session starts. Start switch -PalmTrafficThrough=."));

int32 GPalmBeachHiddenYes = 0, GPalmBeachHiddenNo = 0, GPalmBeachRoadNotUnder = 0;

struct FPalmBeachWatched
{
    FString Name;
    uint64 Frame = 0;
    int32 Frames = 0, KerbFrames = 0, OutsideFrames = 0, NoGroundFrames = 0, KerbEpisodes = 0;
    float WorstKerb = 0.f, WorstOutside = 0.f, LongestStill = 0.f, EpisodeWorst = 0.f;
    FVector2D WorstKerbAt = FVector2D::ZeroVector, WorstOutsideAt = FVector2D::ZeroVector;
    double KerbSince = 0.;
    bool bOnKerb = false;
    FVector2D At = FVector2D::ZeroVector, Forward = FVector2D(1., 0.), Half = FVector2D::ZeroVector;
};
TMap<uint32, FPalmBeachWatched> GPalmBeachWatch;
double GPalmBeachNextSummary = 20.;
int32 GPalmBeachKerbLines = 0;
TMap<uint64, double> GPalmBeachTouching;         // two that touch, and when they were last seen to
int32 GPalmBeachTouchEpisodes = 0, GPalmBeachTouchFrames = 0, GPalmBeachTouchLines = 0;
uint64 GPalmBeachTouchFrame = 0;

bool PalmBeachBoxesTouch(const FPalmBeachWatched& A, const FPalmBeachWatched& B, double Grow)
{
    const FVector2D D = B.At - A.At;
    const FVector2D Axes[4] = { A.Forward, FVector2D(-A.Forward.Y, A.Forward.X), B.Forward, FVector2D(-B.Forward.Y, B.Forward.X) };
    for (const FVector2D& Axis : Axes)
    {
        const double Ra = (A.Half.X + Grow) * FMath::Abs(FVector2D::DotProduct(A.Forward, Axis)) + (A.Half.Y + Grow) * FMath::Abs(FVector2D::DotProduct(FVector2D(-A.Forward.Y, A.Forward.X), Axis));
        const double Rb = (B.Half.X + Grow) * FMath::Abs(FVector2D::DotProduct(B.Forward, Axis)) + (B.Half.Y + Grow) * FMath::Abs(FVector2D::DotProduct(FVector2D(-B.Forward.Y, B.Forward.X), Axis));
        if (FMath::Abs(FVector2D::DotProduct(D, Axis)) > Ra + Rb) return false;
    }
    return true;
}

void PalmBeachTouches(double Clock)
{
    if (GPalmBeachTouchFrame == GFrameCounter) return;
    GPalmBeachTouchFrame = GFrameCounter;
    constexpr uint64 Fresh = 7;     // those far off are looked at only once in a few frames
    for (auto ItA = GPalmBeachWatch.CreateConstIterator(); ItA; ++ItA)
    {
        const FPalmBeachWatched& A = ItA.Value();
        if (A.Frame + Fresh < GFrameCounter || A.Frames < 10) continue;
        auto ItB = ItA;
        for (++ItB; ItB; ++ItB)
        {
            const FPalmBeachWatched& B = ItB.Value();
            if (B.Frame + Fresh < GFrameCounter || B.Frames < 10) continue;
            if (FVector2D::DistSquared(A.At, B.At) > FMath::Square(A.Half.X + B.Half.X + A.Half.Y + B.Half.Y + 20.)) continue;
            if (!PalmBeachBoxesTouch(A, B, 3.)) continue;
            const uint64 Key = (uint64(FMath::Min(ItA.Key(), ItB.Key())) << 32) | uint64(FMath::Max(ItA.Key(), ItB.Key()));
            ++GPalmBeachTouchFrames;
            if (double* const Last = GPalmBeachTouching.Find(Key)) *Last = Clock;
            else
            {
                GPalmBeachTouching.Add(Key, Clock);
                ++GPalmBeachTouchEpisodes;
                if (++GPalmBeachTouchLines <= 60)
                    UE_LOG(LogTemp, Warning, TEXT("PALM_TRAFFIC_BEACH touch car=%s number=%u other=%s other_number=%u t=%.1f at=(%.0f,%.0f) other_at=(%.0f,%.0f)"),
                        *A.Name, ItA.Key(), *B.Name, ItB.Key(), Clock, A.At.X, A.At.Y, B.At.X, B.At.Y);
            }
        }
    }
    // Apart for a second, and the next touch is a new one: two that scrape along each other are one.
    for (auto It = GPalmBeachTouching.CreateIterator(); It; ++It) if (FMath::Abs(Clock - It.Value()) > 1.) It.RemoveCurrent();
}

const std::array<ph::traffic::GraphLane, PalmMapBeach::LaneCount>& PalmBeachGraph()
{
    static const std::array<ph::traffic::GraphLane, PalmMapBeach::LaneCount> Graph = []
    {
        std::array<ph::traffic::GraphLane, PalmMapBeach::LaneCount> G{};
        for (int I = 0; I < PalmMapBeach::LaneCount; ++I)
        {
            const PalmMapBeach::FLane& S = PalmMapBeach::Lanes[I];
            ph::traffic::GraphLane& L = G[static_cast<std::size_t>(I)];
            L.id = S.id;
            L.a = ph::Vec3{ S.ax, 0.f, S.az };
            L.b = ph::Vec3{ S.bx, 0.f, S.bz };
            L.dir = ph::Normalized(L.b - L.a);
            L.len = ph::Distance(L.a, L.b);
            L.speed = S.speedLimit;
            L.entry = S.entry; L.exit = S.exit;
            L.street = std::string_view(S.street);
            for (int K = 0; K < S.nextCount && K < ph::map::LaneMaxNext && K < PalmMapBeach::LaneMaxNext; ++K) { L.next[static_cast<std::size_t>(K)] = S.next[K]; }
            L.nextCount = S.nextCount < ph::map::LaneMaxNext ? S.nextCount : ph::map::LaneMaxNext;
            if (S.uturn >= 0) { L.uturn[0] = S.uturn; L.uturnCount = 1; }
            L.junctionA = S.junctionA; L.junctionB = S.junctionB;
        }
        return G;
    }();
    return Graph;
}

struct FPalmBeachRound { FString Name; TArray<FVector> Corners; float Weight = 1.f; bool bLeft = false; };

FVector PalmBeachMeet(const PalmMapBeach::FLane& One, const PalmMapBeach::FLane& Two)
{
    const FVector2D A(One.az, One.ax), B(Two.az, Two.ax), Along(One.bz - One.az, One.bx - One.ax), Across(Two.bz - Two.az, Two.bx - Two.ax);
    const double Angle = FVector2D::CrossProduct(Along, Across);
    return FVector((FMath::IsNearlyZero(Angle) ? B : A + Along * (FVector2D::CrossProduct(B - A, Across) / Angle)) * 100., 0.);
}

// The table's loops round one block and, so that some cars drive straight on, those round two or three neighbours; and for the core ones, which are those along the strip, the same block the other way round on the opposite lanes:
// so there is oncoming traffic everywhere he can drive along the sea. All corners of a loop are right turns, or all left ones. Left turns on the other
// blocks as well would let four cars wait for each other in a ring at one junction.
float GPalmBeachThroughNow = 0.f;      // palm.Traffic.Through, as it was when the session began

const TArray<FPalmBeachRound>& PalmBeachRounds()
{
    static TArray<FPalmBeachRound> All;
    static float MadeFor = -1.f;
    if (MadeFor == GPalmBeachThroughNow) return All;
    MadeFor = GPalmBeachThroughNow;
    All = []
    {
        TArray<FPalmBeachRound> Out;
        for (const PalmMapBeach::FCircuit& C : PalmMapBeach::Circuits)
        {
            const bool bThrough = GPalmBeachThroughNow > 0.f && !C.core && !C.heavy && C.cornerCount == 4 && C.laneCount > C.cornerCount;
            if (!bThrough && (C.laneCount != C.cornerCount || (!C.core && !C.heavy))) continue;
            FPalmBeachRound& Right = Out.AddDefaulted_GetRef();
            Right.Name = ANSI_TO_TCHAR(C.name);
            Right.Weight = C.core ? 1.f : bThrough ? GPalmBeachThroughNow : .75f;
            for (int32 K = 0; K < C.cornerCount; ++K)
                Right.Corners.Emplace(PalmMapBeach::CircuitCorners[C.cornerFirst + K][0], PalmMapBeach::CircuitCorners[C.cornerFirst + K][1], 0.);
            if (!C.core && !bThrough) continue;

            TArray<const PalmMapBeach::FLane*, TInlineAllocator<8>> Back;
            for (int32 K = C.laneCount - 1; K >= 0; --K)
            {
                const int32 Opposite = PalmMapBeach::Lanes[PalmMapBeach::CircuitLanes[C.laneFirst + K]].uturn;
                if (Opposite >= 0) Back.Add(&PalmMapBeach::Lanes[Opposite]);
            }
            if (Back.Num() != C.laneCount) continue;
            FPalmBeachRound Left{ Out.Last().Name + TEXT("x"), {}, bThrough ? GPalmBeachThroughNow * .8f : .8f, true };
            for (int32 K = 0; K < Back.Num(); ++K)
            {
                const PalmMapBeach::FLane& One = *Back[K]; const PalmMapBeach::FLane& Two = *Back[(K + 1) % Back.Num()];
                const FVector2D In = FVector2D(One.bz - One.az, One.bx - One.ax).GetSafeNormal(), Away = FVector2D(Two.bz - Two.az, Two.bx - Two.ax).GetSafeNormal();
                if (bThrough && FVector2D::DotProduct(In, Away) > .9) continue;       // straight on: no corner
                Left.Corners.Add(PalmBeachMeet(One, Two));
            }
            Out.Add(MoveTemp(Left));
        }
        return Out;
    }();
    return All;
}

double PalmBeachRectDepth(const PalmMapBeach::FRoadRect& R, double X, double Y)
{
    const double A = FMath::DegreesToRadians(double(R.yawDeg));
    const double Ux = FMath::Cos(A), Uy = FMath::Sin(A);
    const double Dx = X - double(R.X), Dy = Y - double(R.Y);
    const double Along = Dx * Ux + Dy * Uy, Across = -Dx * Uy + Dy * Ux;
    return FMath::Min(double(R.halfLength) - FMath::Abs(Along), double(R.halfWidth) - FMath::Abs(Across));
}
}

void PalmBeachTraffic::Begin(UWorld& World)
{
    const FPalmMapRecord& Map = PalmMap::Of(&World);
    GPalmBeachActive = Map.bLanes;
    GPalmBeachWatch.Reset();
    GPalmBeachNextSummary = 20.;
    GPalmBeachHiddenYes = GPalmBeachHiddenNo = GPalmBeachRoadNotUnder = GPalmBeachKerbLines = 0;
    GPalmBeachTouching.Reset();
    GPalmBeachTouchEpisodes = GPalmBeachTouchFrames = GPalmBeachTouchLines = 0;
    if (!GPalmBeachActive) return;
    GPalmBeachStart = Map.Start;
    int32 Number = 0;
    float Share = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachLoops="), Number)) GPalmBeachLoops = Number;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachHidden="), Number)) GPalmBeachHidden = Number;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachBothWays="), Number)) GPalmBeachBothWays = Number;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachHeavy="), Share)) GPalmBeachHeavy = Share;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachFollow="), Number)) GPalmBeachFollow = Number;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficThrough="), Share)) GPalmTrafficThrough = Share;
    GPalmBeachThroughNow = FMath::Clamp(GPalmTrafficThrough, 0.f, 10.f);
    GPalmBeachOnly.Reset();
    FParse::Value(FCommandLine::Get(), TEXT("-PalmBeachLoop="), GPalmBeachOnly);
    int32 Heavy = 0;
    for (const PalmMapBeach::FCircuit& C : PalmMapBeach::Circuits) { if (C.heavy) ++Heavy; }
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BEACH start map=%s table=PalmMapBeach_Lanes.inl lanes=%d ring_lanes=%d junctions=%d circuits=%d core=%d heavy_circuits=%d road_rects=%d road_z=%.0f loops=%d both_ways=%d only=%s heavy_share=%.2f hidden_rule=%d start=(%.0f,%.0f)"),
        *World.GetMapName(), PalmMapBeach::LaneCount, PalmMapBeach::LaneCountRing, PalmMapBeach::JunctionCount, PalmMapBeach::CircuitCount, PalmMapBeach::CircuitCountCore, Heavy,
        PalmMapBeach::RoadRectCount, PalmMapBeach::RoadSurfaceZCm, GPalmBeachLoops, GPalmBeachBothWays, GPalmBeachOnly.IsEmpty() ? TEXT("-") : *GPalmBeachOnly, HeavyShare(), GPalmBeachHidden,
        GPalmBeachStart.X, GPalmBeachStart.Y);
}

void PalmBeachTraffic::End()
{
    GPalmBeachActive = false;
    GPalmBeachWatch.Reset();
}

bool PalmBeachTraffic::Active()
{
    return GPalmBeachActive;
}

FVector PalmBeachTraffic::JunctionCentre(int32 J)
{
    if (J < 0 || J >= PalmMapBeach::JunctionCount) return FVector(1.e9, 1.e9, 0.);
    const PalmMapBeach::FJunction& Junction = PalmMapBeach::Junctions[J];
    return FVector(double(Junction.z) * 100., double(Junction.x) * 100., 0.);
}

bool PalmBeachTraffic::IsBend(int32 J)
{
    return J < 0 || J >= PalmMapBeach::JunctionCount || PalmMapBeach::Junctions[J].arms <= 2;
}

bool PalmBeachTraffic::HasLights(int32 J)
{
    return J >= 0 && J < PalmMapBeach::JunctionCount && PalmMapBeach::Junctions[J].signal && PalmMapBeach::Junctions[J].arms > 2;
}

double PalmBeachTraffic::Reach(int32 J)
{
    return J >= 0 && J < PalmMapBeach::JunctionCount ? double(PalmMapBeach::Junctions[J].reach) * 100. : 0.;
}

bool PalmBeachTraffic::IsMain(int32 J, const FVector2D& Way)
{
    if (J < 0 || J >= PalmMapBeach::JunctionCount) return false;
    const auto GoesOn = [J](bool bAvenue)       // a lane comes in along it, and one leaves the same way
    {
        bool bIn[2] = {}, bOut[2] = {};
        for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
        {
            const FVector2D Along(L.bz - L.az, L.bx - L.ax);
            if ((FMath::Abs(Along.Y) > FMath::Abs(Along.X)) != bAvenue) continue;
            const int32 Which = (bAvenue ? Along.Y : Along.X) > 0.;
            if (L.junctionB == J) bIn[Which] = true;
            if (L.junctionA == J) bOut[Which] = true;
        }
        return (bIn[0] && bOut[0]) || (bIn[1] && bOut[1]);
    };
    static int8 Known[PalmMapBeach::JunctionCount][2] = {};
    const bool bAvenue = FMath::Abs(Way.Y) > FMath::Abs(Way.X);
    int8& Is = Known[J][bAvenue];
    if (Is == 0) Is = bAvenue ? (GoesOn(true) || !GoesOn(false) ? 1 : -1) : (GoesOn(false) && !GoesOn(true) ? 1 : -1);
    return Is > 0;
}

double PalmBeachTraffic::KerbRoom(const FVector& At, const FVector& Way)
{
    for (const PalmMapBeach::FLane& L : PalmMapBeach::Lanes)
    {
        const FVector2D A(double(L.az) * 100., double(L.ax) * 100.), Along(FVector2D(double(L.bz) * 100., double(L.bx) * 100.) - A), To(FVector2D(At) - A);
        const double Long = Along.Size();
        if (Long < 100. || FVector2D::DotProduct(Along, FVector2D(Way)) < .95 * Long) continue;
        const double On = FVector2D::DotProduct(To, Along) / Long;
        if (On > 0. && On < Long && FMath::Abs(FVector2D::CrossProduct(Along, To)) / Long < 150.) return double(L.kerbRoom) * 100.;
    }
    return 0.;
}

bool PalmBeachTraffic::GoesThrough()
{
    return GPalmBeachActive && GPalmBeachThroughNow > 0.f;
}

int32 PalmBeachTraffic::LaneCount()
{
    return PalmMapBeach::LaneCount;
}

const ph::traffic::GraphLane& PalmBeachTraffic::Lane(int32 Id)
{
    return PalmBeachGraph()[static_cast<std::size_t>(FMath::Clamp(Id, 0, PalmMapBeach::LaneCount - 1))];
}

bool PalmBeachTraffic::HeavyOk(int32 LaneId)
{
    return LaneId >= 0 && LaneId < PalmMapBeach::LaneCount && PalmMapBeach::Lanes[LaneId].heavy;
}

uint64 PalmBeachTraffic::CircuitMask(const TArray<FVector>& Corners, bool& bOutClosed)
{
    uint64 Mask = 0;
    const std::array<ph::traffic::GraphLane, PalmMapBeach::LaneCount>& Graph = PalmBeachGraph();
    if (Corners.Num() >= 3)
    {
        for (const ph::traffic::GraphLane& L : Graph)
        {
            const FVector Mid = PH::ToUE((L.a + L.b) * .5f), Dir = PH::DirToUE(L.dir);
            for (int32 I = 0; I < Corners.Num(); ++I)
            {
                const FVector A = Corners[I], B = Corners[(I + 1) % Corners.Num()];
                FVector Side = B - A; Side.Z = 0.;
                const double Length = Side.Size();
                if (Length < 100. || FVector::DotProduct(Dir, Side / Length) < .9 || FMath::PointDistToSegmentSquared(FVector(Mid.X, Mid.Y, A.Z), A, B) > 300. * 300.) continue;
                Mask |= uint64(1) << L.id;
                break;
            }
        }
    }

    bool bClosed = Mask != 0;
    for (const ph::traffic::GraphLane& L : Graph)
    {
        if (((Mask >> L.id) & 1) == 0) continue;
        int32 Next = 0;
        for (int I = 0; I < L.nextCount; ++I) { if (((Mask >> L.next[static_cast<std::size_t>(I)]) & 1) != 0) ++Next; }
        bClosed = bClosed && Next == 1;
    }
    bOutClosed = bClosed;
    return Mask;
}

int32 PalmBeachTraffic::CountOfMask(uint64 Mask)
{
    int32 Count = 0;
    for (int32 I = 0; I < PalmMapBeach::LaneCount; ++I) { Count += int32((Mask >> I) & 1); }
    return Count;
}

int32 PalmBeachTraffic::LaneOfMask(uint64 Mask, int32 K)
{
    for (int32 I = 0; I < PalmMapBeach::LaneCount; ++I)
    {
        if (((Mask >> I) & 1) == 0) continue;
        if (K-- == 0) return I;
    }
    return INDEX_NONE;
}

bool PalmBeachTraffic::Circuit(bool bHeavy, int32 Index, TArray<FVector>& OutRoute, FString& OutName)
{
    TArray<int32, TInlineAllocator<16>> Pick;
    if (!GPalmBeachOnly.IsEmpty())
    {
        for (int32 I = 0; I < PalmMapBeach::CircuitCount; ++I) { if (GPalmBeachOnly.Equals(ANSI_TO_TCHAR(PalmMapBeach::Circuits[I].name), ESearchCase::IgnoreCase)) Pick.Add(I); }
    }
    if (Pick.IsEmpty() && bHeavy)
    {
        for (int32 I = 0; I < PalmMapBeach::CircuitCount; ++I) { if (PalmMapBeach::Circuits[I].heavy) Pick.Add(I); }
    }
    if (Pick.IsEmpty())
    {

        static const int32 Order[] = { 1, 0, 2 };
        const int32 Loops = FMath::Clamp(GPalmBeachLoops, 1, FMath::Min(3, PalmMapBeach::CircuitCountCore));
        for (int32 K = 0; K < Loops; ++K)
        {
            // A table with one loop, like the sample one, has no loop 1.
            Pick.Add(FMath::Min(Order[K], PalmMapBeach::CircuitCountCore - 1));
            if (K == 0 && GPalmBeachBothWays != 0)
            {

                for (int32 I = PalmMapBeach::CircuitCountCore; I < PalmMapBeach::CircuitCount; ++I) { if (FCStringAnsi::Strcmp(PalmMapBeach::Circuits[I].name, "BX") == 0) { Pick.Add(I); break; } }
            }
        }
    }
    const PalmMapBeach::FCircuit& C = PalmMapBeach::Circuits[Pick[FMath::Abs(Index) % Pick.Num()]];
    OutRoute.Reset();
    for (int32 K = 0; K < C.cornerCount; ++K)
    {
        OutRoute.Add(FVector(double(PalmMapBeach::CircuitCorners[C.cornerFirst + K][0]), double(PalmMapBeach::CircuitCorners[C.cornerFirst + K][1]), 0.));
    }
    OutName = ANSI_TO_TCHAR(C.name);
    return OutRoute.Num() >= 3;
}

int32 PalmBeachTraffic::RoundCount()
{
    return GPalmBeachActive && GPalmBeachFollow != 0 && GPalmBeachOnly.IsEmpty() ? PalmBeachRounds().Num() : 0;
}

const TArray<FVector>& PalmBeachTraffic::RoundCorners(int32 Which)
{
    return PalmBeachRounds()[Which].Corners;
}

const FString& PalmBeachTraffic::RoundName(int32 Which)
{
    return PalmBeachRounds()[Which].Name;
}

TArray<float> PalmBeachTraffic::RoundShares(const FVector& Him, int32 Cars)
{
    constexpr double HalfAt = 7000.;                // centimetres: a block that far from him gets half as many as his own
    TArray<float> Out;
    float Sum = 0.f;
    for (const FPalmBeachRound& R : PalmBeachRounds())
    {
        double Near = UE_BIG_NUMBER;
        for (int32 K = 0; K < R.Corners.Num(); ++K)
            Near = FMath::Min(Near, FMath::PointDistToSegment(FVector(Him.X, Him.Y, 0.), R.Corners[K], R.Corners[(K + 1) % R.Corners.Num()]));
        const float Weight = R.bLeft && GPalmBeachBothWays == 0 ? 0.f : float(double(R.Weight) / (1. + FMath::Square(Near / HalfAt)));
        Out.Add(Weight);
        Sum += Weight;
    }
    for (float& Share : Out) Share *= float(Cars) / FMath::Max(Sum, UE_KINDA_SMALL_NUMBER);
    return Out;
}

float PalmBeachTraffic::HeavyShare()
{
    return FMath::Clamp(GPalmBeachHeavy, 0.f, .4f);
}

ph::Vec3 PalmBeachTraffic::PlayerStart()
{
    return PH::UnityPos(GPalmBeachStart);
}

float PalmBeachTraffic::RoadZ()
{
    return PalmMapBeach::RoadSurfaceZCm;
}

bool PalmBeachTraffic::Hidden(const UWorld& World, const FVector& Camera, const FVector& Point)
{
    if (GPalmBeachHidden == 0) return false;

    FVector To = Point - Camera; To.Z = 0.;
    const FVector Across = FVector(-To.Y, To.X, 0.).GetSafeNormal() * 230.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachHidden), true);
    const FCollisionObjectQueryParams Static(ECC_WorldStatic);
    for (const double Side : { 0., -1., 1. })
    {
        for (const double Up : { 60., 170. })
        {
            const FVector Target = FVector(Point.X, Point.Y, double(PalmMapBeach::RoadSurfaceZCm) + Up) + Across * Side;
            FHitResult Hit;
            if (!World.LineTraceSingleByObjectType(Hit, Camera, Target, Static, Query) || FVector::DistSquared(Hit.ImpactPoint, Target) < 1000. * 1000.)
            {
                ++GPalmBeachHiddenNo;
                return false;
            }
        }
    }
    ++GPalmBeachHiddenYes;
    return true;
}

bool PalmBeachTraffic::RoadUnder(bool bFloorFound, double FloorZ)
{
    if (bFloorFound && FMath::Abs(FloorZ - double(PalmMapBeach::RoadSurfaceZCm)) <= 25.) return true;
    ++GPalmBeachRoadNotUnder;
    return false;
}

bool PalmBeachTraffic::OnCarriageway(double X, double Y, double* OutOutsideCm)
{
    double Best = -1.e9;
    for (const PalmMapBeach::FRoadRect& R : PalmMapBeach::RoadRects)
    {
        if (FMath::Abs(X - double(R.X)) > double(R.halfLength) + double(R.halfWidth) + 100. || FMath::Abs(Y - double(R.Y)) > double(R.halfLength) + double(R.halfWidth) + 100.) continue;
        Best = FMath::Max(Best, PalmBeachRectDepth(R, X, Y));
        if (Best >= 0. && !OutOutsideCm) return true;
    }
    if (OutOutsideCm) *OutOutsideCm = Best >= 0. ? 0. : -Best;
    return Best >= 0.;
}

void PalmBeachTraffic::Watch(uint32 Id, const FString& Name, const FVector* Wheels, const float* SupportZ, int32 Count, float StillSeconds, double Clock,
    const FVector& At, const FVector& Forward, const FVector2D& HullHalf)
{
    FPalmBeachWatched& W = GPalmBeachWatch.FindOrAdd(Id);
    if (W.Frame == GFrameCounter) return;
    W.Frame = GFrameCounter;
    W.At = FVector2D(At.X, At.Y);
    W.Forward = FVector2D(Forward.X, Forward.Y).GetSafeNormal();
    W.Half = HullHalf;
    if (W.Name.IsEmpty()) W.Name = Name;
    ++W.Frames;
    W.LongestStill = FMath::Max(W.LongestStill, StillSeconds);
    if (W.Frames < 10) return;
    float Kerb = 0.f, Outside = 0.f;
    FVector2D KerbAt = FVector2D::ZeroVector, OutsideAt = FVector2D::ZeroVector;
    bool bNoGround = false;
    for (int32 I = 0; I < Count; ++I)
    {
        if (SupportZ[I] < -1.e5f) bNoGround = true;
        else
        {
            const float Above = SupportZ[I] - PalmMapBeach::RoadSurfaceZCm;
            if (Above > Kerb) { Kerb = Above; KerbAt = FVector2D(Wheels[I].X, Wheels[I].Y); }
        }
        double Out = 0.;
        if (!OnCarriageway(Wheels[I].X, Wheels[I].Y, &Out) && float(Out) > Outside) { Outside = float(Out); OutsideAt = FVector2D(Wheels[I].X, Wheels[I].Y); }
    }
    if (bNoGround) ++W.NoGroundFrames;
    if (Outside > 0.f)
    {
        ++W.OutsideFrames;
        if (Outside > W.WorstOutside) { W.WorstOutside = Outside; W.WorstOutsideAt = OutsideAt; }
    }
    const bool bKerb = Kerb >= 9.f;
    if (bKerb)
    {
        ++W.KerbFrames;
        if (Kerb > W.WorstKerb) { W.WorstKerb = Kerb; W.WorstKerbAt = KerbAt; }
        if (!W.bOnKerb)
        {
            W.bOnKerb = true; W.KerbSince = Clock; W.EpisodeWorst = Kerb; ++W.KerbEpisodes;
            if (++GPalmBeachKerbLines <= 80)
                UE_LOG(LogTemp, Warning, TEXT("PALM_TRAFFIC_BEACH kerb car=%s number=%u t=%.1f wheel_above_road_cm=%.1f wheel_at=(%.0f,%.0f) outside_rect_cm=%.0f"), *W.Name, Id, Clock, Kerb, KerbAt.X, KerbAt.Y, Outside);
        }
        W.EpisodeWorst = FMath::Max(W.EpisodeWorst, Kerb);
    }
    else if (W.bOnKerb)
    {
        W.bOnKerb = false;
        if (GPalmBeachKerbLines <= 80)
            UE_LOG(LogTemp, Warning, TEXT("PALM_TRAFFIC_BEACH kerb_end car=%s number=%u t=%.1f lasted_s=%.2f worst_above_road_cm=%.1f"), *W.Name, Id, Clock, Clock - W.KerbSince, W.EpisodeWorst);
    }
}

void PalmBeachTraffic::Summary(double Clock, int32 Woken, int32 Asleep, int32 Made)
{
    PalmBeachTouches(Clock);
    if (Clock < GPalmBeachNextSummary) return;
    GPalmBeachNextSummary = Clock + 20.;
    int32 KerbNow = 0, KerbCars = 0, KerbFrames = 0, Episodes = 0, OutsideCars = 0, OutsideFrames = 0, NoGround = 0, Stood = 0;
    float WorstKerb = 0.f, WorstOutside = 0.f, Longest = 0.f;
    FVector2D KerbAt = FVector2D::ZeroVector, OutsideAt = FVector2D::ZeroVector;
    const TCHAR* KerbCar = TEXT("-");
    for (const TPair<uint32, FPalmBeachWatched>& Pair : GPalmBeachWatch)
    {
        const FPalmBeachWatched& W = Pair.Value;
        if (W.bOnKerb) ++KerbNow;
        if (W.KerbFrames > 0) ++KerbCars;
        KerbFrames += W.KerbFrames; Episodes += W.KerbEpisodes;
        if (W.OutsideFrames > 0) ++OutsideCars;
        OutsideFrames += W.OutsideFrames; NoGround += W.NoGroundFrames;
        if (W.LongestStill >= 45.f) ++Stood;
        Longest = FMath::Max(Longest, W.LongestStill);
        if (W.WorstKerb > WorstKerb) { WorstKerb = W.WorstKerb; KerbAt = W.WorstKerbAt; KerbCar = *W.Name; }
        if (W.WorstOutside > WorstOutside) { WorstOutside = W.WorstOutside; OutsideAt = W.WorstOutsideAt; }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BEACH t=%.0f made=%d awake=%d asleep=%d watched=%d kerb_now=%d kerb_cars_ever=%d kerb_frames=%d kerb_episodes=%d worst_kerb_cm=%.1f worst_kerb_car=%s worst_kerb_at=(%.0f,%.0f) outside_rect_cars_ever=%d outside_rect_frames=%d worst_outside_cm=%.0f worst_outside_at=(%.0f,%.0f) no_ground_frames=%d stood_45s_cars=%d longest_stand_ever_s=%.1f hidden_yes=%d hidden_no=%d road_not_under=%d touch_now=%d touch_episodes=%d touch_frames=%d"),
        Clock, Made, Woken, Asleep, GPalmBeachWatch.Num(), KerbNow, KerbCars, KerbFrames, Episodes, WorstKerb, KerbCar, KerbAt.X, KerbAt.Y, OutsideCars, OutsideFrames, WorstOutside,
        OutsideAt.X, OutsideAt.Y, NoGround, Stood, Longest, GPalmBeachHiddenYes, GPalmBeachHiddenNo, GPalmBeachRoadNotUnder, GPalmBeachTouching.Num(), GPalmBeachTouchEpisodes, GPalmBeachTouchFrames);
}

FString PalmBeachTraffic::Describe()
{
    FString Out = FString::Printf(TEXT("{\"active\":%s,\"loops\":%d,\"both_ways\":%d,\"heavy_share\":%.2f,\"hidden_yes\":%d,\"hidden_no\":%d,\"road_not_under\":%d,\"touch_now\":%d,\"touch_episodes\":%d,\"touch_frames\":%d,\"cars\":["),
        GPalmBeachActive ? TEXT("true") : TEXT("false"), GPalmBeachLoops, GPalmBeachBothWays, HeavyShare(), GPalmBeachHiddenYes, GPalmBeachHiddenNo, GPalmBeachRoadNotUnder,
        GPalmBeachTouching.Num(), GPalmBeachTouchEpisodes, GPalmBeachTouchFrames);
    bool bFirst = true;
    for (const TPair<uint32, FPalmBeachWatched>& Pair : GPalmBeachWatch)
    {
        const FPalmBeachWatched& W = Pair.Value;
        Out += FString::Printf(TEXT("%s{\"number\":%u,\"name\":\"%s\",\"frames\":%d,\"kerb_frames\":%d,\"kerb_episodes\":%d,\"worst_kerb_cm\":%.1f,\"worst_kerb_at\":[%.0f,%.0f],\"on_kerb\":%s,")
            TEXT("\"outside_rect_frames\":%d,\"worst_outside_cm\":%.0f,\"worst_outside_at\":[%.0f,%.0f],\"no_ground_frames\":%d,\"longest_still_s\":%.1f}"),
            bFirst ? TEXT("") : TEXT(","), Pair.Key, *W.Name, W.Frames, W.KerbFrames, W.KerbEpisodes, W.WorstKerb, W.WorstKerbAt.X, W.WorstKerbAt.Y, W.bOnKerb ? TEXT("true") : TEXT("false"),
            W.OutsideFrames, W.WorstOutside, W.WorstOutsideAt.X, W.WorstOutsideAt.Y, W.NoGroundFrames, W.LongestStill);
        bFirst = false;
    }
    Out += TEXT("]}");
    return Out;
}
