#include "PalmMapBeachWk.h"

#include "PalmAction.h"
#include "PalmCityState.h"
#include "PalmCrowd.h"
#include "PalmFear.h"
#include "PalmLife.h"
#include "PalmMap.h"
#include "PalmMapBeachTraffic.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "PHConv.h"
#include "GulfCharacter.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/AssetManager.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StreamableManager.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{

struct FMark { uint8 Kind; float X, Y, Z, Yaw; };
const FMark Marks[] = {
#include "PalmMapBeach_Walk.inl"
};
struct FWalkStrip { int32 Id, Tier; float X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip; };
const FWalkStrip Strips[] = {
#define PALM_WALK_STRIP(Id, Tier, X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip) {Id, Tier, X0, Y0, Z0, X1, Y1, Z1, Half, Clear, Dip},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_STRIP
};
struct FWalkRow { int32 I; float X, Y, Z, Yaw; };
const FWalkRow StartRow[] = {
#define PALM_WALK_STARTROW(I, X, Y, Z, Yaw) {I, X, Y, Z, Yaw},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_STARTROW
};
struct FWalkTerrace { int32 Id; float X0, Y0, X1, Y1, Z; int32 Tables, Chairs; };
const FWalkTerrace Terraces[] = {
#define PALM_WALK_TERRACE(Id, X0, Y0, X1, Y1, Z, Tables, Chairs) {Id, X0, Y0, X1, Y1, Z, Tables, Chairs},
#include "PalmMapBeach_Walk.inl"
#undef PALM_WALK_TERRACE
};

constexpr float kRoadX0 = -640.f, kRoadX1 = 840.f, kRoadY0 = -24650.f, kRoadY1 = 40740.f;
constexpr float kStripY0 = -25500.f, kStripY1 = 42500.f;
constexpr float kViewAhead = 2000.f;
constexpr int32 kRow = 7;
constexpr int32 kKinds = 16;

static const int32 GPalmWalkCountDefault = 30;

TAutoConsoleVariable<int32> CVarWalkCount(TEXT("palm.Walk.Count"), GPalmWalkCountDefault,
    TEXT("The Beach City map: how many of the roster of 60 are made (roster numbers 0..n-1). Read when the population is made; start switch -PalmWalkCount=."));
TAutoConsoleVariable<int32> CVarWalkPolice(TEXT("palm.Walk.Police"), 4,
    TEXT("The Beach City map: so many officers, and half as many SWAT men, are made on top of palm.Walk.Count, those whose posts are nearest to his start. The posts are at the junctions, ")
    TEXT("further off than thirty people reach: with 0 there are no police on foot, and nobody ever comes from behind a police car. Read when the population is made; start switch -PalmWalkPolice=."));
TAutoConsoleVariable<int32> CVarWalkPlan(TEXT("palm.Walk.Plan"), 1,
    TEXT("The Beach City map: 0 = everybody but the police walks a stand of the main strip's pavements, the nearest to his start first; ")
    TEXT("1 = the roster's roles on the table's rows (strip, terraces, beach, boards, dunes, junctions). Read when the population is made; start switch -PalmWalkPlan=."));
TAutoConsoleVariable<float> CVarWalkCensus(TEXT("palm.Walk.Census"), 0.f,
    TEXT("The Beach City map: above 0 = every that many seconds of game time one line PALM_WALK census and one line PALM_WALK row per walker (who stands on what). Start switch -PalmWalkCensus=."));

TAutoConsoleVariable<float> CVarWalkFirstRun(TEXT("palm.Walk.FirstRun"), 2600.f,
    TEXT("The Beach City map: above 0 = no walker's way comes within 1.5 m of the line from his start that many cm straight ahead (his first run stays free; ")
    TEXT("2600 = up to the planter that ends his free lane). 0 = two walkers of the table's start row pace on his own line 4 to 31 m ahead, as on the old map ")
    TEXT("(in the start view they stand hidden behind his own body). Read when the population is made; start switch -PalmWalkFirstRun=."));

TAutoConsoleVariable<int32> CVarWalkFill(TEXT("palm.Walk.Fill"), 1,
    TEXT("The Beach City map, how the roster is made at the start: 0 = at the game's own pace (one walker every 0.18 s, each mesh asked for when his turn comes: people appear during the first seconds of the picture), ")
    TEXT("1 = those whose place lies within palm.Walk.FillNear of the middle of his first picture are made while the picture is still held black (their meshes asked for in one go, up to four walkers a frame), the others after it at the game's own pace, ")
    TEXT("2 = everybody while the picture is held (it is held longer). Read when the population is made; start switch -PalmWalkFill=."));
TAutoConsoleVariable<float> CVarWalkFillNear(TEXT("palm.Walk.FillNear"), 7000.f,
    TEXT("The Beach City map, palm.Walk.Fill 1: cm from the middle of his first picture (20 m ahead of his start) within which a walker is made before the picture comes. Start switch -PalmWalkFillNear=."));

TAutoConsoleVariable<float> CVarWalkStroll(TEXT("palm.Walk.Stroll"), 9000.f,
    TEXT("The Beach City map, plan 1: above 0 = the residents of the strip do not pace the old stretch of 14 to 19 m at a stand: each walks a way of his own along one of the table's ")
    TEXT("free strips of the main strip's two pavements, up to that many cm long (9000 = 90 m), to and fro; he begins at the point of it nearest to the middle of the first picture. ")
    TEXT("0 = the old stretches. Read when the population is made; start switch -PalmWalkStroll=."));

TAutoConsoleVariable<int32> CVarWalkFollow(TEXT("palm.Walk.Follow"), 1,
    TEXT("The Beach City map: 1 = the people go with the player: whoever he has left far behind walks on near him, always put there out of his sight; 0 = everybody stays where the start put him. ")
    TEXT("Start switch -PalmWalkFollow=."));

TAutoConsoleVariable<int32> CVarWalkClose(TEXT("palm.Walk.Close"), 1,
    TEXT("The Beach City map: 1 = the people keep closer to the player: who is 125 m behind comes along already, may be put down 25 m from him where he does not see it, ")
    TEXT("or in his sight when it is so far off that he is a few dots high; after dark those of the beach walk the pavements. 0 = 150 m, 35 m, never in his sight, and the beach at all hours."));

TAutoConsoleVariable<int32> CVarWalkGather(TEXT("palm.Walk.Gather"), 1,
    TEXT("With palm.Walk.Close: 1 = who is out of sight and more than 75 m away (45 m when the picture jumps) is brought to the pavements where one looks; the figures of palm.FarCrowd fill the streets beyond. 0 = from 125 m on only."));
TAutoConsoleVariable<int32> CVarWalkMakeWay(TEXT("palm.Walk.MakeWay"), 1,
    TEXT("The Beach City map: 1 = people run to the side before the player's car reaches them, some of them too late; 0 = they walk on as if it were not there."));

TAutoConsoleVariable<int32> CVarWalkWest(TEXT("palm.Walk.West"), 1,
    TEXT("The Beach City map: 1 = the streets behind the hotels, for which the table has no ways, have walkers too, and figures far off: their pavements are measured once the map stands, a step or two a frame. ")
    TEXT("0 = nobody goes there."));
TAutoConsoleVariable<int32> CVarWalkSoon(TEXT("palm.Walk.Soon"), 1,
    TEXT("The Beach City map, with palm.Walk.West: 1 = those pavements are measured from where he is outwards, and people walk on one as soon as it is known, some seconds after he has come there; up to three on a way, and one after the other quickly while few are near him. ")
    TEXT("0 = street by street, and nobody goes there before all of them are measured, a minute after the start."));
TAutoConsoleVariable<int32> CVarWalkFront(TEXT("palm.Walk.Front"), 1,
    TEXT("The Beach City map, with palm.Walk.Gather: 1 = the people who are brought along come to pavements that can be seen from where he is, two or three to a long one and spread over it; who is behind the houses counts as left behind, ")
    TEXT("and nobody comes out of a door there. 0 = to the nearest pavement that nobody else is near, be it behind the houses."));
TAutoConsoleVariable<int32> CVarWalkCue(TEXT("palm.Walk.Cue"), 7,
    TEXT("The Beach City map, with palm.Walk.Front: so many people should be in the picture, up to some fifty metres away. While there are fewer, one of those nobody sees is put down just outside its edge, ")
    TEXT("on a pavement that leads into it, and walks in; where another film camera takes over they are on their way in its picture from the first frame on. 0 = how many there are is left to chance, as before."));
TAutoConsoleVariable<int32> CVarWalkBeach(TEXT("palm.Walk.Beach"), 1,
    TEXT("The Beach City map: 1 = by day the people who are brought along go on to the sand as well when he is there. 0 = only the few whose place is the beach."));

bool GActive = false, GRosterEnded = false, GReadySaid = false, GRingSaid = false;
int32 GCount = 60, GPolice = 0, GPlan = 1, GCensusNo = 0, GNotMade = 0;
double GNextCensus = -1.;
constexpr double kKeepApart = 150.;

double GNextMove = 0., GLastMove = 0.;
int32 GCutFrames = 0;
FVector GEyeWas = FVector::ZeroVector;
int32 GMoveFrom = 0, GMoved = 0, GFront = 0;        // GFront: of these, to where he can see them
constexpr double kSight = 20000.;               // a little more than the distance at which a walker is no longer drawn
constexpr double kLeftBehind = 15000., kRound = 12000., kNearest = 3500.;
constexpr double kLeftClose = 12500., kNearClose = 2500., kDots = 10500.;       // with palm.Walk.Close

struct FAssign
{
    EPalmRole Role = EPalmRole::Resident;
    int32 Kind = 2, Row = INDEX_NONE;
    FVector P = FVector::ZeroVector, Along = FVector::ForwardVector;
    bool bCrowded = false;
    bool bStroll = false;
    bool bPolice = false;           // made although the count does not reach him
    float Extent = 0.f;
    FVector Stand = FVector::ZeroVector;
};
constexpr int32 kStrollKind = 20;
TArray<FAssign> GAssign;
int32 GRowUsed = 0, GPassedOver = 0, GCrowded = 0, GSpareStands = 0;
int32 GStrolls = 0, GStrollsOffered = 0;
int32 GFill = 1, GNear = 0;
int32 GRowsOffered[kKinds] = {};

struct FKnown
{
    TWeakObjectPtr<APalmPed> Ped;
    int32 I = 0, Kind = 0, Row = INDEX_NONE;
    EPalmRole Role = EPalmRole::Resident;
    FVector Home = FVector::ZeroVector, Along = FVector::ForwardVector, Last = FVector::ZeroVector, Prev = FVector::ZeroVector;
    float Extent = 0.f, Travel = 0.f;
    double NextLook = 0.;
    double Came = -1.e6;            // when he took the place of a far figure
    double Cued = -1.e6;            // when he was sent into the picture
    double Shown = -1.e6;           // when he was last counted in it
    int8 Woman = -1;                // 1 or 0, once somebody has asked and the clothes were there
    bool bOffSand = false;          // his place is the beach, but the night has brought him to the pavement
    double Behind = 0.;             // since when there are houses between him and the player; 0: there are none
};
TArray<FKnown> GKnown;
TSharedPtr<FStreamableHandle> GPrefetch;

EPalmRole RosterRole(int32 I)
{
    if (I == 16 || I == 46) return EPalmRole::Swat;
    if (I % 9 == 3) return EPalmRole::Officer;
    if (I % 12 == 1) return EPalmRole::Vendor;
    if (I % 23 == 9) return EPalmRole::Lifeguard;
    if (I % 19 == 11) return EPalmRole::Waiter;
    if (I % 27 == 14) return EPalmRole::Musician;
    if (I % 4 == 2) return EPalmRole::Beachgoer;
    return EPalmRole::Resident;
}
int32 KindFor(EPalmRole Role)
{
    switch (Role)
    {
        case EPalmRole::Vendor: return 7;
        case EPalmRole::Lifeguard: return 12;
        case EPalmRole::Waiter: return 13;
        case EPalmRole::Beachgoer: return 4;
        case EPalmRole::Officer: case EPalmRole::Swat: return 15;
        default: return 2;
    }
}
float ExtentFor(EPalmRole Role, int32 Preset)
{
    if (Role == EPalmRole::Vendor || Role == EPalmRole::Lifeguard || Role == EPalmRole::Musician) return 0.f;
    return Role == EPalmRole::Waiter ? 220.f : Role == EPalmRole::Beachgoer ? 340.f : 680.f + (Preset % 5) * 73.f;
}
const TCHAR* RoleName(EPalmRole Role)
{
    switch (Role)
    {
        case EPalmRole::Beachgoer: return TEXT("beach");
        case EPalmRole::Vendor: return TEXT("vendor");
        case EPalmRole::Lifeguard: return TEXT("lifeguard");
        case EPalmRole::Waiter: return TEXT("terrace");
        case EPalmRole::Musician: return TEXT("musician");
        case EPalmRole::Officer: return TEXT("officer");
        case EPalmRole::Swat: return TEXT("swat");
        default: return TEXT("resident");
    }
}

double SegmentsApart2D(const FVector& A0, const FVector& A1, const FVector& B0, const FVector& B1)
{
    FVector PA, PB;
    FMath::SegmentDistToSegmentSafe(FVector(A0.X, A0.Y, 0.), FVector(A1.X, A1.Y, 0.), FVector(B0.X, B0.Y, 0.), FVector(B1.X, B1.Y, 0.), PA, PB);
    return FVector::Dist(PA, PB);
}

float LongestExtent(EPalmRole Role)
{
    return FMath::Max(ExtentFor(Role, 4), ExtentFor(Role, 0));
}

struct FBeat { FVector P, Dir; float Extent; int32 Kind; float Half = 0.f; bool bMore = false; };       // Half: how far to the side of it one can walk as well; bMore: in a street the table does not know

// One of the table's free strips, cut into ways of up to so many centimetres, 3 m apart.
TArray<FBeat> Cut(const FWalkStrip& S, double Longest)
{
    TArray<FBeat> Out;
    const FVector A0(S.X0, S.Y0, S.Z0), A1(S.X1, S.Y1, S.Z1);
    const double L = FVector::Dist2D(A0, A1);
    const double Use = L - 60.;
    if (Use < 1360.) return Out;
    const int32 N = FMath::Max(1, FMath::CeilToInt32((Use + 300.) / (Longest + 300.)));
    const double Each = (Use - 300. * (N - 1)) / N;
    if (Each < 1360.) return Out;
    for (int32 K = 0; K < N; ++K)
        Out.Add({A0 + (A1 - A0) * ((30. + K * (Each + 300.) + Each * .5) / L), (A1 - A0).GetSafeNormal2D(), float(Each * .5), kStrollKind, S.Half});
    return Out;
}

void BuildPlan(const FVector& Start, float StartYaw, float FirstRun, float FillNear, float Stroll, int32 Total)
{
    GSpareStands = 0;

    const FVector Centre = Start + FRotator(0.f, StartYaw, 0.f).Vector() * kViewAhead;
    const auto Sq = [&Centre](int32 J) { return FMath::Square(Marks[J].X - Centre.X) + FMath::Square(Marks[J].Y - Centre.Y); };
    const auto OnStrip = [](int32 J) { return Marks[J].X > -1300.f && Marks[J].X < 1500.f; };
    TArray<int32> Offer[kKinds];
    for (int32 Kind = 1; Kind < kKinds; ++Kind)
    {
        TArray<int32> All;
        for (int32 J = 0; J < UE_ARRAY_COUNT(Marks); ++J)
            if (Marks[J].Kind == Kind) All.Add(J);
        if (Kind == 2)
        {

            TArray<int32> Main, Rest;
            for (int32 J : All) (OnStrip(J) ? Main : Rest).Add(J);
            for (int32 J = 0; J < UE_ARRAY_COUNT(Marks); ++J)
            {
                const FMark& M = Marks[J];
                const bool bPavement = (M.X >= -1260.f && M.X <= -640.f) || (M.X >= 840.f && M.X <= 1420.f);
                if (M.Kind == 0 && bPavement && M.Y > kStripY0 && M.Y < kStripY1 && FMath::Abs(M.Z) < 5.f && FMath::Abs(FMath::Abs(M.Yaw) - 90.f) < 1.f) { Main.Add(J); ++GSpareStands; }
            }
            Main.StableSort([&Sq](int32 A, int32 B) { return Sq(A) < Sq(B); });

            int32 BeachSide = 0;
            for (int32 J : Main)
                if (GPlan == 0 || Marks[J].X < 0.f || Sq(J) < FMath::Square(6000.) || (BeachSide++ % 2) == 0) Offer[Kind].Add(J);
            Offer[Kind].Append(Rest);
        }
        else if (All.Num())
        {
            const bool bStripFirst = Kind == 13 || Kind == 7;
            All.StableSort([&Sq, &OnStrip, bStripFirst](int32 A, int32 B)
            {
                const int32 TA = bStripFirst && !OnStrip(A) ? 1 : 0, TB = bStripFirst && !OnStrip(B) ? 1 : 0;
                return TA != TB ? TA < TB : Sq(A) < Sq(B);
            });
            const float Apart = Kind == 13 ? 600.f : Kind == 4 ? 1200.f : Kind == 7 ? 4000.f : 0.f;
            TArray<int32> Rest;
            for (int32 J : All)
            {
                bool bNear = false;
                for (int32 T : Offer[Kind])
                    if (FMath::Square(Marks[J].X - Marks[T].X) + FMath::Square(Marks[J].Y - Marks[T].Y) < FMath::Square(Apart)) { bNear = true; break; }
                (bNear ? Rest : Offer[Kind]).Add(J);
            }
            Offer[Kind].Append(Rest);
        }
        GRowsOffered[Kind] = Offer[Kind].Num();
    }
    struct FWay { FVector A, B; };
    TArray<FWay> Ways;
    TSet<int32> Taken;
    const auto KeepsClear = [&Ways](const FVector& A, const FVector& B)
    {
        for (const FWay& Other : Ways)
            if (SegmentsApart2D(A, B, Other.A, Other.B) < kKeepApart) return false;
        return true;
    };
    GAssign.Reset();
    GAssign.SetNum(FMath::Max(Total, 60));
    GRowUsed = GPassedOver = GCrowded = GStrolls = 0;

    if (FirstRun > 0.f) Ways.Add({Start, Start + FRotator(0.f, StartYaw, 0.f).Vector() * FirstRun});

    for (const FWalkRow& Row : StartRow)
    {
        if (!GAssign.IsValidIndex(Row.I)) continue;
        const EPalmRole Was = RosterRole(Row.I);
        const FVector Dir = FRotator(0.f, Row.Yaw, 0.f).Vector();
        const FVector P(Row.X, Row.Y, Row.Z);
        const float E = LongestExtent(Was);
        if (!KeepsClear(P - Dir * E, P + Dir * E)) continue;
        FAssign& A = GAssign[Row.I];
        A.Role = Was; A.Kind = -1; A.Row = Row.I; A.P = P; A.Along = Dir;
        Ways.Add({P - Dir * E, P + Dir * E});
        ++GRowUsed;
    }

    int32 Residents = 0;
    for (int32 I = 0; I < GAssign.Num(); ++I)
    {
        FAssign& A = GAssign[I];
        if (A.Kind < 0) continue;
        const EPalmRole Was = RosterRole(I);
        const bool bPolice = Was == EPalmRole::Officer || Was == EPalmRole::Swat;
        A.Role = Was;
        if (GPlan == 0) A.Role = bPolice ? Was : EPalmRole::Resident;
        else if (Was == EPalmRole::Resident && (Residents++ % 3) == 1) A.Role = EPalmRole::Waiter;
        A.Kind = GPlan == 0 ? 2 : KindFor(A.Role);
        if (!Offer[A.Kind].Num()) A.Kind = 2;
        if (Stroll > 0.f && GPlan != 0 && A.Role == EPalmRole::Resident) A.Kind = kStrollKind;
    }

    struct FStrollWay { FVector P, Dir, Stand; float Extent; int32 Strip; bool bTaken; };
    TArray<FStrollWay> Strolls;
    if (Stroll > 0.f)
        for (const FWalkStrip& S : Strips)
        {
            if (S.Tier != 0 && S.Tier != 1) continue;
            for (const FBeat& Beat : Cut(S, Stroll))
            {
                FStrollWay W;
                W.Extent = Beat.Extent;
                W.P = Beat.P;
                W.Dir = Beat.Dir;
                W.Stand = W.P + W.Dir * FMath::Clamp(FVector::DotProduct(Centre - W.P, W.Dir), -double(W.Extent) + 60., double(W.Extent) - 60.);
                W.Strip = S.Id;
                W.bTaken = false;
                Strolls.Add(W);
            }
        }
    Strolls.StableSort([&Centre](const FStrollWay& A, const FStrollWay& B) { return FVector::DistSquared2D(A.Stand, Centre) < FVector::DistSquared2D(B.Stand, Centre); });
    GStrollsOffered = Strolls.Num();

    for (int32 Phase = 0; Phase < 4; ++Phase)
        for (int32 I = 0; I < GAssign.Num(); ++I)
        {
            FAssign& A = GAssign[I];
            if (A.Kind < 0 || (A.Kind == 13 ? 0 : A.Kind == kStrollKind ? 1 : A.Kind == 2 ? 2 : 3) != Phase) continue;
            if (A.Kind == kStrollKind)
            {

                FStrollWay* Way = nullptr;
                for (FStrollWay& W : Strolls)
                    if (!W.bTaken && KeepsClear(W.P - W.Dir * W.Extent, W.P + W.Dir * W.Extent)) { Way = &W; break; }
                if (!Way) { A.Kind = 2; continue; }
                Way->bTaken = true;
                A.bStroll = true; A.Row = Way->Strip; A.P = Way->P; A.Along = Way->Dir; A.Extent = Way->Extent; A.Stand = Way->Stand;
                Ways.Add({A.P - A.Along * A.Extent, A.P + A.Along * A.Extent});
                ++GStrolls;
                continue;
            }
            const float E = LongestExtent(A.Role);
            const float Lead = A.Role == EPalmRole::Beachgoer ? 110.f : 85.f;
            int32 Pick = INDEX_NONE, FirstUntaken = INDEX_NONE;
            for (int32 J : Offer[A.Kind])
            {
                if (Taken.Contains(J)) continue;
                if (FirstUntaken == INDEX_NONE) FirstUntaken = J;
                const FVector Dir = FRotator(0.f, Marks[J].Yaw, 0.f).Vector();
                const FVector P = FVector(Marks[J].X, Marks[J].Y, Marks[J].Z) + Dir * Lead;
                if (KeepsClear(P - Dir * E, P + Dir * E)) { Pick = J; break; }
                ++GPassedOver;
            }
            if (Pick == INDEX_NONE)
            {

                Pick = FirstUntaken != INDEX_NONE ? FirstUntaken : Offer[A.Kind][I % Offer[A.Kind].Num()];
                A.bCrowded = true;
                ++GCrowded;
            }
            Taken.Add(Pick);
            const FVector Dir = FRotator(0.f, Marks[Pick].Yaw, 0.f).Vector();
            A.Row = Pick; A.Along = Dir;
            A.P = FVector(Marks[Pick].X, Marks[Pick].Y, Marks[Pick].Z) + Dir * Lead;
            Ways.Add({A.P - Dir * E, A.P + Dir * E});
        }

    GAssign.StableSort([&Centre](const FAssign& A, const FAssign& B) { return FVector::DistSquared2D(A.bStroll ? A.Stand : A.P, Centre) < FVector::DistSquared2D(B.bStroll ? B.Stand : B.P, Centre); });
    GNear = 0;
    for (const FAssign& A : GAssign)
        if (FVector::DistSquared2D(A.bStroll ? A.Stand : A.P, Centre) < FMath::Square(double(FillNear))) ++GNear;
}

enum class EFloor : uint8 { Pavement, Tile, TerraceFloor, Path, Sand, Road, Bed, Other, None, Count };
const TCHAR* FloorName(EFloor F)
{
    static const TCHAR* Names[] = {TEXT("pavement"), TEXT("plaza_tile"), TEXT("terrace_floor"), TEXT("promenade_path"), TEXT("landscape"), TEXT("CARRIAGEWAY"), TEXT("PLANTER_BED"), TEXT("OTHER"), TEXT("NO_FLOOR")};
    return Names[int32(F)];
}

EFloor Classify(const FString& Mesh, const FString& Mat)
{
    if (Mesh.IsEmpty()) return EFloor::None;
    if (Mesh == TEXT("Landscape")) return EFloor::Sand;
    if (Mesh.StartsWith(TEXT("SM_Road")) || Mesh.StartsWith(TEXT("SM_CrossRoad")) || Mesh.StartsWith(TEXT("SM_T_Junction")) || Mesh.StartsWith(TEXT("SM_BackStreet"))
        || Mat.Contains(TEXT("Asphalt"))) return EFloor::Road;
    if (Mat == TEXT("MI_Planter_Sidewalk") || Mat == TEXT("MI_Stones01") || Mat == TEXT("MI_Grass")) return EFloor::Bed;
    if (Mesh.StartsWith(TEXT("SM_ConcretePath"))) return EFloor::Path;
    const bool bFamily = (Mesh.StartsWith(TEXT("SM_Street_")) || Mesh.StartsWith(TEXT("SM_StreetCorner")) || Mesh.StartsWith(TEXT("SM_Floor01_")) || Mesh.StartsWith(TEXT("SM_Floor_")))
        && !Mesh.Contains(TEXT("Ramp"));
    if (!bFamily) return EFloor::Other;
    if (Mat == TEXT("MI_RoadMarkings")) return Mesh.Contains(TEXT("DroppedCurb")) ? EFloor::Pavement : EFloor::Road;
    if (Mesh.StartsWith(TEXT("SM_Street_Sidewalk"))) return EFloor::Tile;
    if (Mesh.StartsWith(TEXT("SM_Floor"))) return EFloor::TerraceFloor;
    return EFloor::Pavement;
}
FString NameOf(const UPrimitiveComponent* Comp)
{
    if (!Comp) return FString();
    if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Comp))
        return Mesh->GetStaticMesh() ? Mesh->GetStaticMesh()->GetName() : FString(TEXT("StaticMeshWithoutMesh"));
    const FString Class = Comp->GetClass()->GetName();
    return Class.Contains(TEXT("Landscape")) ? FString(TEXT("Landscape")) : Class;
}
struct FFloorHit
{
    bool bHit = false;
    float Z = 0.f;
    FString Mesh, Mat, Over;
};

FFloorHit FloorUnder(UWorld* World, const FVector& Feet, const AActor* Ignore)
{
    FFloorHit Out;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBeachWalkFloor), true, Ignore);
    Params.bReturnFaceIndex = true;
    for (int32 Pass = 0; Pass < 2; ++Pass)
    {
        FHitResult Hit;
        if (!World->LineTraceSingleByObjectType(Hit, Feet + FVector(0., 0., 60.), Feet - FVector(0., 0., 400.), FCollisionObjectQueryParams(ECC_WorldStatic), Params)) break;
        const UPrimitiveComponent* Comp = Hit.GetComponent();
        FString Mesh = NameOf(Comp), Mat;
        int32 Section = 0;
        if (Comp && Hit.FaceIndex != INDEX_NONE)
            if (const UMaterialInterface* Material = Comp->GetMaterialFromCollisionFaceIndex(Hit.FaceIndex, Section)) Mat = Material->GetName();
        if (Pass == 0 && Comp && Classify(Mesh, Mat) == EFloor::Other)
        {
            Out.Over = Mesh;
            Params.AddIgnoredComponent(Comp);
            Out.bHit = true; Out.Z = Hit.ImpactPoint.Z; Out.Mesh = Mesh; Out.Mat = Mat;
            continue;
        }
        Out.bHit = true; Out.Z = Hit.ImpactPoint.Z; Out.Mesh = Mesh; Out.Mat = Mat;
        break;
    }
    if (Out.Over == Out.Mesh) Out.Over.Reset();
    return Out;
}

FString BodyIn(UWorld* World, const FVector& OnFloor, const AActor* Ignore)
{
    FCollisionQueryParams Params(SCENE_QUERY_STAT(PalmBeachWalkBody), true, Ignore);
    FHitResult Hit;
    const FVector Centre = OnFloor + FVector(0., 0., 113.);
    if (!World->SweepSingleByObjectType(Hit, Centre + FVector(0., 0., 1.), Centre, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeCapsule(18.f, 73.f), Params))
        return FString();
    return NameOf(Hit.GetComponent());
}

void KeepRingOff()
{
    FPalmCrowd::NoHeroLook();
    static IConsoleVariable* Ring = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.People"));
    if (Ring && Ring->GetInt() != 0)
    {
        Ring->Set(0, ECVF_SetByConsole);
        if (!GRingSaid) UE_LOG(LogTemp, Warning, TEXT("PALM_WALK the ring (palm.People 1) is refused on this map: its lanes are the old island's; the walkers stay where this map's table puts them"));
        GRingSaid = true;
    }
}

void MakeWay(const UWorld* World)
{
    const APlayerController* PC = World->GetFirstPlayerController();
    const APalmVehicle* Car = PC ? Cast<APalmVehicle>(PC->GetPawn()) : nullptr;
    if (!Car || Car->GetVehicleKind() > EPalmVehicleKind::Bike) return;
    const float Pace = FMath::Abs(Car->GetSignedSpeed());
    if (Pace < 250.f) return;
    const double Now = World->GetTimeSeconds();
    const FVector Way = Car->GetActorForwardVector().GetSafeNormal2D() * FMath::Sign(Car->GetSignedSpeed());
    const FVector Across(-Way.Y, Way.X, 0.);
    const FVector Half = Car->GetHullExtentOld();
    for (FKnown& K : GKnown)
    {
        APalmPed* Ped = K.Ped.Get();
        if (!Ped || Now < K.NextLook || !Ped->IsAvailable() || Ped->IsOfficer()) continue;
        const FVector To = Ped->GetActorLocation() - Car->GetActorLocation();
        const double Ahead = FVector::DotProduct(To, Way) - Half.X, Beside = FVector::DotProduct(To, Across);
        // Everybody has his own moment of looking up: 0.25 to 1.05 s before the car is there.
        const float Looks = .25f + .2f * (Ped->GetRosterIndex() % 5);
        if (Ahead < 0. || Ahead > 120. + Pace * Looks || FMath::Abs(Beside) > Half.Y + (Ped->IsAsked() ? 10. : 80.) || FMath::Abs(To.Z) > 250.) continue;
        const FVector Side = Across * (Beside < 0. ? -1. : 1.);
        Ped->Alarm(Ped->GetActorLocation() - Side * 100.);
        Ped->GetCharacterMovement()->Velocity += Side * 200.;
        K.NextLook = Now + 1.5;
    }
}

bool Sees(const APlayerController* PC, const FVector& Body)
{
    FVector Eye;
    FRotator Looks;
    float Fov = 80.f;
    if (!PalmBeachWalk::View(*PC, Eye, Looks, Fov)) return true;
    const FVector To = Body - Eye;
    const double Away = To.Size(), Half = FMath::DegreesToRadians(FMath::Min(Fov * .5 + 8., 90.));
    if (Away > kSight || (Away > 400. && FVector::DotProduct(To, Looks.Vector()) < Away * FMath::Cos(Half))) return false;
    const FVector Beside = FVector(-To.Y, To.X, 0.).GetSafeNormal() * 35.;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachWalkSight), false);
    for (const double Up : {-60., 10., 75.})
        for (const double Side : {-1., 0., 1.})
            if (!PC->GetWorld()->LineTraceTestByObjectType(Eye, Body + Beside * Side + FVector(0., 0., Up), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) return true;
    return false;
}

// Every way a walker can have: all free strips of the city for everybody, the stands on the sand and on the terraces for those who belong there.
const TArray<FBeat>& Beats()
{
    static const TArray<FBeat> All = []
    {
        TArray<FBeat> Out;
        for (const FWalkStrip& S : Strips) Out.Append(Cut(S, 4500.));
        for (const EPalmRole Role : {EPalmRole::Beachgoer, EPalmRole::Waiter})
            for (const FMark& M : Marks)
            {
                if (M.Kind != KindFor(Role)) continue;
                const FVector Dir = FRotator(0.f, M.Yaw, 0.f).Vector();
                Out.Add({FVector(M.X, M.Y, M.Z) + Dir * (Role == EPalmRole::Beachgoer ? 110. : 85.), Dir, ExtentFor(Role, 0), M.Kind});
            }
        return Out;
    }();
    return All;
}

// ---- The streets the table does not know. Along the pavement of each lane without a way of the table a box of the size of a walker's way is tried every two metres, and what is
// free over fifteen metres and more becomes a way like those of the table. Twice everywhere, and then once a minute where he is, for the lamps and shops of those streets are put up while he plays.

constexpr double kMoreStep = 200., kMoreHalf = 75., kMoreShort = 1500.;
constexpr double kMoreOut[] = {865., 780., 955., 910.};        // from the middle of the lane: first where neither the trees nor the fronts of the shops are, for not every house has walls that stop a box
constexpr int32 kMoreEach = 4;                  // so many ways for one lane, and so many places in the list, used or not: who has a number keeps it
TArray<FWalkStrip> GMore;
TArray<FBeat> GMoreBeats;
struct FMeasure
{
    int32 Lane = 0, Out = 0, Step = 0, Round = 0, Streets = 0;
    double Next = 0.;
    TArray<float> Floors[UE_ARRAY_COUNT(kMoreOut)];     // of every step; below -1e5: it is not free
    // With palm.Walk.Soon the lanes come in the order of how near to him they are.
    struct FLater { double At = 0.; int32 Tries = 0; };
    TBitArray<> Did;                // these are through
    TMap<int32, FLater> Later;      // there was no street yet where these are
    double Far = 0.;                // from him to the one that is being measured
    bool bSoon = false;
};
FMeasure GMeasure;

// The nearest lane that is not through; none: INDEX_NONE.
void LaneNearHim(const UWorld* World, double Now)
{
    const APlayerController* const PC = World->GetFirstPlayerController();
    const FVector Here = PC && PC->GetPawn() ? PC->GetPawn()->GetActorLocation() : FVector::ZeroVector, At(Here.X, Here.Y, 0.);       // he may sit in a car
    double Least = 1.e30;
    GMeasure.Lane = INDEX_NONE;
    for (int32 I = 0; I < GMeasure.Did.Num(); ++I)
    {
        if (GMeasure.Did[I]) continue;
        if (const FMeasure::FLater* const Later = GMeasure.Later.Find(I); Later && Now < Later->At) continue;
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(I);
        const FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        const double Far = FMath::PointDistToSegmentSquared(At, FVector(A.X, A.Y, 0.), FVector(B.X, B.Y, 0.));
        if (Far >= Least) continue;
        Least = Far;
        GMeasure.Lane = I;
    }
    GMeasure.Far = FMath::Sqrt(Least);
}

// Is that part of the city there already? The road itself tells it.
bool RoadIsThere(const UWorld* World, const FVector& A, const FVector& B, float Floor)
{
    int32 Has = 0;
    FHitResult Hit;
    for (const double U : {.1, .3, .5, .7, .9})
    {
        const FVector At = FMath::Lerp(A, B, U);
        Has += World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Floor + 150.), FVector(At.X, At.Y, Floor - 120.), FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkThere), false));
    }
    return Has >= 3;
}

// What has been found so far, cut into ways for people.
int32 CutMore(double& OutLong)
{
    int32 Ways = 0;
    OutLong = 0.;
    GMoreBeats.Reset();
    for (const FWalkStrip& S : GMore)
    {
        if (S.Half <= 0.f) continue;
        ++Ways;
        OutLong += FVector2D::Distance(FVector2D(S.X0, S.Y0), FVector2D(S.X1, S.Y1));
        const int32 First = GMoreBeats.Num();
        GMoreBeats.Append(Cut(S, 3000.));        // there are fewer pavements than by the sea, so more people on each
        for (int32 I = First; I < GMoreBeats.Num(); ++I) GMoreBeats[I].bMore = true;
    }
    return Ways;
}

template <typename FDo> void EachStrip(FDo&& Do)
{
    for (const FWalkStrip& S : Strips) Do(S);
    for (const FWalkStrip& S : GMore) if (S.Half > 0.f) Do(S);
}

bool HasWays(const FVector& At)
{
    for (const FWalkStrip& S : Strips) if (FMath::PointDistToSegmentSquared(FVector(At.X, At.Y, 0.), FVector(S.X0, S.Y0, 0.), FVector(S.X1, S.Y1, 0.)) < 1500. * 1500.) return true;
    return false;
}

void MeasureWays(UWorld* World, const AGulfCharacter* Hero, double Now)
{
    if (CVarWalkWest.GetValueOnGameThread() == 0 || !PalmBeachTraffic::Active())
    {
        if (GMore.IsEmpty()) return;
        GMore.Reset();
        GMoreBeats.Reset();
        GMeasure = FMeasure();
        return;
    }
    const bool bSoon = CVarWalkSoon.GetValueOnGameThread() != 0;
    const auto NewRound = [bSoon](int32 Round, double Next)
    {
        GMeasure = FMeasure();
        GMeasure.Round = Round;
        GMeasure.Next = Next;
        GMeasure.bSoon = bSoon;
    };
    if (bSoon != GMeasure.bSoon) NewRound(GMeasure.Round, GMeasure.Next);
    if (Now < GMeasure.Next) return;
    const bool bAgain = GMeasure.Round >= 2, bNearest = bSoon && !bAgain;
    const int32 Lanes = PalmBeachTraffic::LaneCount();
    if (GMore.IsEmpty()) GMore.SetNumZeroed(Lanes * kMoreEach);
    const float Floor = PalmBeachTraffic::RoadZ() + 15.f;
    if (bNearest && GMeasure.Did.Num() != Lanes)
    {
        GMeasure.Did.Init(false, Lanes);
        GMeasure.Lane = INDEX_NONE;
    }
    for (int32 Left = bAgain ? 1 : bNearest && GMeasure.Far < 12000. && PalmCity::Now(World).Late <= .2f ? 9 : 3; Left > 0; --Left)
    {
        if (GMeasure.Lane == INDEX_NONE)
        {
            LaneNearHim(World, Now);
            if (GMeasure.Lane == INDEX_NONE && GMeasure.Did.Find(false) != INDEX_NONE) { GMeasure.Next = Now + .5; return; }       // the others are not there yet
            if (GMeasure.Lane == INDEX_NONE) GMeasure.Lane = Lanes;
        }
        if (GMeasure.Lane >= Lanes)
        {
            double Long = 0.;
            const int32 Ways = CutMore(Long);
            if (!bAgain) UE_LOG(LogTemp, Display, TEXT("PALM_WALK west round=%d streets_without_ways=%d ways=%d metres=%.0f t=%.1f"), GMeasure.Round + 1, GMeasure.Streets, Ways, Long / 100., Now);
            NewRound(FMath::Min(2, GMeasure.Round + 1), Now + (bAgain ? 60. : 45.));
            return;
        }
        const ph::traffic::GraphLane& Lane = PalmBeachTraffic::Lane(GMeasure.Lane);
        const FVector A = PH::ToUE(Lane.a), B = PH::ToUE(Lane.b);
        const double Whole = FVector::Dist2D(A, B);
        const FVector Way = (B - A).GetSafeNormal2D(), Right(-Way.Y, Way.X, 0.);
        const int32 Steps = FMath::FloorToInt32(Whole / kMoreStep);
        const auto NextLane = [bNearest]
        {
            if (bNearest) { GMeasure.Did[GMeasure.Lane] = true; GMeasure.Lane = INDEX_NONE; } else ++GMeasure.Lane;
            GMeasure.Out = GMeasure.Step = 0;
            for (TArray<float>& Each : GMeasure.Floors) Each.Reset();
        };
        if (GMeasure.Out == 0 && GMeasure.Step == 0)
        {
            const FVector Side = A + Right * kMoreOut[0];
            if (bAgain && (!Hero || FVector::DistSquared2D(Hero->GetActorLocation(), (A + B) * .5) > FMath::Square(Whole * .5 + 15000.))) { NextLane(); continue; }
            if (Whole < 3000. || HasWays(Side + Way * Whole * .25) || HasWays(Side + Way * Whole * .5) || HasWays(Side + Way * Whole * .75)) { NextLane(); continue; }
            if (bNearest && !RoadIsThere(World, A, B, Floor))
                if (FMeasure::FLater& Later = GMeasure.Later.FindOrAdd(GMeasure.Lane); ++Later.Tries < 6)
                {
                    Later.At = Now + 1.;
                    GMeasure.Lane = INDEX_NONE;
                    continue;
                }
            ++GMeasure.Streets;
        }
        if (GMeasure.Step < Steps)
        {
            const FVector At = A + Way * ((GMeasure.Step + .5) * kMoreStep) + Right * kMoreOut[GMeasure.Out];
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachWalkWest), false);
            const FCollisionObjectQueryParams Things(ECC_WorldStatic);
            FHitResult Hit;
            float Found = -1.e6f;
            if (!PalmBeachTraffic::OnCarriageway(At.X, At.Y) && World->LineTraceSingleByObjectType(Hit, FVector(At.X, At.Y, Floor + 185.), FVector(At.X, At.Y, Floor - 40.), Things, Query)
                && !Hit.bStartPenetrating && Hit.ImpactNormal.Z > .96 && FMath::Abs(Hit.ImpactPoint.Z - Floor) < 17. && NameOf(Hit.GetComponent()) != TEXT("Landscape")
                && !World->OverlapAnyTestByObjectType(Hit.ImpactPoint + FVector(0., 0., 101.), Way.Rotation().Quaternion(), Things, FCollisionShape::MakeBox(FVector(kMoreStep * .5, kMoreHalf, 77.)), Query))
                Found = float(Hit.ImpactPoint.Z);
            GMeasure.Floors[GMeasure.Out].Add(Found);
            ++GMeasure.Step;
            continue;
        }
        GMeasure.Step = 0;
        if (++GMeasure.Out < int32(UE_ARRAY_COUNT(kMoreOut))) continue;

        // The free stretches of the line that has the most of them, the longest first.
        struct FRun { int32 First, Count; };
        TArray<FRun, TInlineAllocator<32>> Best;
        int32 Most = 0, Line = 0;
        for (int32 Out = 0; Out < int32(UE_ARRAY_COUNT(kMoreOut)); ++Out)
        {
            TArray<FRun, TInlineAllocator<32>> Runs;
            int32 First = INDEX_NONE, Sum = 0;
            const TArray<float>& Floors = GMeasure.Floors[Out];
            for (int32 I = 0; I <= Floors.Num(); ++I)
            {
                const bool bFree = Floors.IsValidIndex(I) && Floors[I] > -1.e5f;
                if (bFree && First == INDEX_NONE) First = I;
                if (bFree || First == INDEX_NONE) continue;
                if ((I - First) * kMoreStep >= kMoreShort) { Runs.Add({First, I - First}); Sum += I - First; }
                First = INDEX_NONE;
            }
            if (Sum <= Most) continue;
            Most = Sum;
            Line = Out;
            Best = Runs;
        }
        Best.Sort([](const FRun& One, const FRun& Other) { return One.Count > Other.Count; });
        for (int32 K = 0; K < kMoreEach; ++K)
        {
            FWalkStrip& S = GMore[GMeasure.Lane * kMoreEach + K];
            S = FWalkStrip{};
            if (!Best.IsValidIndex(K)) continue;
            const FVector From = A + Right * kMoreOut[Line] + Way * (Best[K].First * kMoreStep), To = From + Way * (Best[K].Count * kMoreStep);
            const TArray<float>& Floors = GMeasure.Floors[Line];
            S.Id = 100000 + GMeasure.Lane * kMoreEach + K;
            S.Tier = 2;
            S.X0 = float(From.X); S.Y0 = float(From.Y); S.Z0 = Floors[Best[K].First];
            S.X1 = float(To.X); S.Y1 = float(To.Y); S.Z1 = Floors[Best[K].First + Best[K].Count - 1];
            S.Half = float(kMoreHalf);
        }
        if (bNearest && Best.Num())
        {
            double Long = 0.;
            const int32 Ways = CutMore(Long);
            if (GMeasure.Round == 0) UE_LOG(LogTemp, Display, TEXT("PALM_WALK west lane=%d ways=%d, %.0f m from him; now ways=%d metres=%.0f t=%.1f"), GMeasure.Lane, FMath::Min(kMoreEach, Best.Num()), GMeasure.Far / 100., Ways, Long / 100., Now);
        }
        NextLane();
    }
}

// He takes the people along: twice a second one of those he has left behind is put on the free way nearest to him, or when he drives to where he will be in
// some seconds, and walks on there. Neither the old place nor the new one may be in his sight.
// Where the picture jumps to somewhere else nobody has seen who was there: for two frames some of them may be put down in plain sight.
// Who was brought from the beach to the pavement by the night goes back in the morning, out of sight as well.
// ---- What is before the houses: a line from his head, or from a camera beside him, to a head there meets nothing that stands still. Remembered for a while, metre by metre.

struct FSeen { FVector2D From = FVector2D::ZeroVector; double Until = 0.; bool bOpen = false; };
TMap<FIntVector, FSeen> GSeen;
int32 GRays = 0;            // so many may be sent yet, this time
int32 GLookFrom = 0;

FVector Lookout(const FVector& At, const FVector& Eye, bool bLens)
{
    const double Head = At.Z + 90.;
    return bLens && FVector::DistSquared2D(Eye, At) < FMath::Square(kRound) ? FVector(Eye.X, Eye.Y, FMath::Max(Eye.Z, Head)) : FVector(At.X, At.Y, Head);
}

bool IsOpen(const UWorld* World, const FVector& From, const FVector& Head)
{
    return !World->LineTraceTestByObjectType(From, Head, FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkFront), false));
}

// Of a way the middle and both ends. False too as long as nobody has looked: next time, then.
bool IsBefore(const UWorld* World, const FVector& From, const FBeat& B)
{
    const double Now = World->GetTimeSeconds();
    if (GSeen.Num() > 4000) GSeen.Reset();
    for (const double U : {0., .8, -.8})
    {
        const FVector Head = B.P + B.Dir * (B.Extent * U) + FVector(0., 0., 170.);
        FSeen& Seen = GSeen.FindOrAdd(FIntVector(FMath::RoundToInt32(Head.X / 100.), FMath::RoundToInt32(Head.Y / 100.), FMath::RoundToInt32(Head.Z / 300.)));
        if (Now > Seen.Until || FVector2D::DistSquared(Seen.From, FVector2D(From)) > FMath::Square(900.))
        {
            if (GRays <= 0) return false;
            --GRays;
            Seen = {FVector2D(From), Now + 12., IsOpen(World, From, Head)};
        }
        if (Seen.bOpen) return true;
    }
    return false;
}

void Follow(UWorld* World)
{
    const double Now = World->GetTimeSeconds();
    const APlayerController* PC = World->GetFirstPlayerController();
    const APawn* Him = PC ? PC->GetPawn() : nullptr;
    if (!Him || !GRosterEnded) return;
    const FVector At = Him->GetActorLocation();
    const bool bClose = CVarWalkClose.GetValueOnGameThread() != 0, bNight = bClose && PalmCity::IsNight(World);
    FVector Eye = At;
    FRotator Looking = FRotator::ZeroRotator;
    float Fov = 80.f;
    const bool bLens = PalmBeachWalk::View(*PC, Eye, Looking, Fov);
    if (bLens)
    {
        if (bClose && FVector::DistSquared(Eye, GEyeWas) > FMath::Square(3000.)) GCutFrames = 2;
        GEyeWas = Eye;
    }
    const bool bCut = GCutFrames > 0;
    if (bCut) --GCutFrames;
    else if (Now < GNextMove) return;
    GNextMove = Now + .5;
    if (GMoved > 0 && Now > GLastMove + 5.)
    {
        int32 Near = 0;
        for (const FKnown& K : GKnown) if (K.Ped.IsValid() && FVector::DistSquared2D(K.Ped->GetActorLocation(), At) < FMath::Square(kRound)) ++Near;
        int32 Behind = 0;
        for (const FKnown& K : GKnown) Behind += K.Behind > 0.;
        UE_LOG(LogTemp, Display, TEXT("PALM_WALK_FOLLOW t=%.1f moved=%d him=(%.0f,%.0f) people within %.0f m: %d of %d to_the_front=%d behind_houses=%d"), Now, GMoved, At.X, At.Y, kRound / 100., Near, GKnown.Num(), GFront, Behind);
        GMoved = GFront = 0;
    }

    const bool bGather = bClose && CVarWalkGather.GetValueOnGameThread() != 0;
    FVector Round = At + (PalmBeachWalk::Going(*Him) * 8.).GetClampedToMaxSize2D(kSight);
    if (bGather && FVector::DistSquared2D(Round, At) < FMath::Square(2500.)) Round = At + PC->GetControlRotation().Vector().GetSafeNormal2D() * 2500.;
    if (bLens && bClose && FVector::DistSquared2D(Eye, At) > FMath::Square(1500.) && FVector::DistSquared2D(Eye, At) < FMath::Square(kRound))
    {
        const FVector Looks = Eye + Looking.Vector().GetSafeNormal2D() * 3000.;       // a camera beside him: they are wanted before it
        Round = FVector(Looks.X, Looks.Y, At.Z);
    }
    // He has just come here, and hardly anybody is about: then one after the other quickly.
    const bool bSoon = bGather && CVarWalkSoon.GetValueOnGameThread() != 0;
    int32 Close = 0;
    if (bSoon) for (const FKnown& K : GKnown) Close += K.Ped.IsValid() && K.Behind <= 0. && FVector::DistSquared2D(K.Ped->GetActorLocation(), Round) < FMath::Square(6000.);
    const bool bFew = bSoon && Close < 9;
    if (bFew) GNextMove = Now + .15;
    const bool bDots = bClose && bLens && Fov > 50.f && !PalmCity::Now(World).bFilmed;        // not through a sight, and not in a film
    const auto Shows = [PC, &Eye, bDots](const FVector& Body) { return !(bDots && FVector::DistSquared(Eye, Body) > FMath::Square(kDots)) && Sees(PC, Body); };
    const double Left = bGather ? (bCut ? 4500. : 7500.) : bClose ? kLeftClose : kLeftBehind, Nearest = bClose ? kNearClose : kNearest;
    const int32 Sand = KindFor(EPalmRole::Beachgoer);
    // Who has houses between him and the player: a few of them each time, and all of them when the picture has jumped.
    const bool bFront = bGather && CVarWalkFront.GetValueOnGameThread() != 0;
    const FVector From = Lookout(At, Eye, bLens);
    if (bFront)
    {
        GRays = bCut ? 200 : PalmCity::Now(World).Late > .2 ? 12 : 36;
        for (int32 N = 0; N < (bCut ? GKnown.Num() : FMath::Min(8, GKnown.Num())); ++N)
        {
            GLookFrom = (GLookFrom + 1) % GKnown.Num();
            FKnown& K = GKnown[GLookFrom];
            const APalmPed* const Ped = K.Ped.Get();
            if (!Ped || K.Kind == Sand || Ped->IsTaken() || (K.Role != EPalmRole::Resident && K.Role != EPalmRole::Waiter && K.Role != EPalmRole::Beachgoer)) { K.Behind = 0.; continue; }
            if (IsOpen(World, From, Ped->GetActorLocation() + FVector(0., 0., 75.))) K.Behind = 0.;
            else if (bCut) K.Behind = FMath::Max(.001, Now - 10.);
            else if (K.Behind <= 0.) K.Behind = Now;
        }
    }
    // bHere: only to where he can see them, or could when he turns round.
    const auto BringOne = [&](bool bHere)
    {
        FKnown* Who = nullptr;
        bool bBack = false;             // to the beach
        for (int32 N = 0; N < GKnown.Num() * (bNight || bCut ? 1 : 2) && !Who; ++N)
        {
            GMoveFrom = (GMoveFrom + 1) % GKnown.Num();
            FKnown& K = GKnown[GMoveFrom];
            bBack = N >= GKnown.Num();  // only when nobody is left behind
            if (Now < K.Came + 25. || Now < K.Cued + 25.) continue;       // he has only just been put there, in the picture or beside it
            if (!K.Ped.IsValid() || !K.Ped->IsAvailable() || K.Ped->IsAsked() || K.Ped->IsTaken() || (K.Role != EPalmRole::Resident && K.Role != EPalmRole::Waiter && K.Role != EPalmRole::Beachgoer)) continue;
            const FVector P = K.Ped->GetActorLocation();
            const bool bDue = bBack ? K.bOffSand : (bNight && K.Kind == Sand) || FMath::Min(FVector::DistSquared2D(P, At), FVector::DistSquared2D(P, Round)) > FMath::Square(Left)
                || (bHere && K.Behind > 0. && Now > K.Behind + 6.);
            if (bDue && !Shows(P)) Who = &K;
        }
        if (!Who) return false;

        struct FOffer { double Far; const FBeat* Beat; double Cost = 0.; int32 Has = 0; };
        TArray<FOffer> Offers;
        const FVector* const Bang = UPalmFear::IsOn() && PalmCity::QuietFor(World) < 12. ? &PalmCity::Now(World).BangWhere : nullptr;       // nobody strolls up to where shots fall
        const bool bSandToo = bClose && !bNight && Who->Role == EPalmRole::Resident && CVarWalkBeach.GetValueOnGameThread() != 0;
        const auto Look = [&](const FBeat& B)
        {
            const double Far = FVector::DistSquared2D(B.P, Round);
            const bool bHis = bBack ? B.Kind == Sand : !(bNight && B.Kind == Sand) && (B.Kind == kStrollKind || B.Kind == KindFor(Who->Role) || (bSandToo && B.Kind == Sand && Far < FMath::Square(5500.)));
            if (bHis && Far < FMath::Square(kRound) && (bHere || FVector::DistSquared2D(B.P, At) > FMath::Square(Nearest)) && !(Bang && FVector::DistSquared2D(B.P, *Bang) < FMath::Square(6500.))) Offers.Add({Far, &B});
        };
        for (const FBeat& B : Beats()) Look(B);
        for (const FBeat& B : GMoreBeats) Look(B);
        Offers.Sort([](const FOffer& A, const FOffer& B) { return A.Far < B.Far; });

        APalmPed* Ped = Who->Ped.Get();
        const bool bFar = FVector::DistSquared2D(Ped->GetActorLocation(), Round) > FMath::Square(kLeftClose);
        if (bHere)
        {
            // Before the houses, and where there are not yet enough of them; one more on the same way counts like twenty metres further off. Who only stands or sits beside a way does not close it.
            TArray<FOffer> Good;
            for (const FOffer& Each : Offers)
            {
                const FBeat& B = *Each.Beat;
                if (Good.Num() >= 24 || (!bFar && Each.Far > FMath::Square(Left - 500.))) break;
                int32 Has = 0;
                const bool bStand = B.Extent < 400.f;       // a few steps beside a table or on the sand: for one, and nobody else near
                for (const FKnown& K : GKnown)
                    Has += &K != Who && K.Ped.IsValid() && (bStand || (!K.Ped->IsTaken() && K.Extent >= 400.f))
                        && SegmentsApart2D(B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent, K.Home - K.Along * K.Extent, K.Home + K.Along * K.Extent) < (bStand ? kKeepApart : 90.);       // 90: not those of the way beside it
                if (Has < FMath::Clamp(int32(B.Extent / (bSoon && B.bMore ? 420.f : 650.f)), 1, 3) && IsBefore(World, From, B)) Good.Add({Each.Far, Each.Beat, FMath::Sqrt(Each.Far) + 2000. * Has, Has});
            }
            Good.Sort([](const FOffer& A, const FOffer& B) { return A.Cost < B.Cost; });
            int32 Asked = 0;
            for (const FOffer& Offer : Good)
            {
                const FBeat& B = *Offer.Beat;
                const FVector Mid = B.P + FVector(-B.Dir.Y, B.Dir.X, 0.) * (FMath::Min(B.Half, 35.f) * (Offer.Has % 2 ? -1. : 1.)), Middle = PalmAction::Floor(World, Mid, 94.f, Ped);
                if (FMath::Abs(Middle.Z - 94. - B.P.Z) > 60.) continue;
                static constexpr double Starts[] = {0., .55, -.55, .92, -.92};
                for (int32 Try = 0; Try < int32(UE_ARRAY_COUNT(Starts)); ++Try)
                {
                    const double U = Starts[(Try + Offer.Has * 2) % UE_ARRAY_COUNT(Starts)];
                    const FVector Place = PalmAction::Floor(World, Mid + B.Dir * (B.Extent * U), 94.f, Ped);
                    if (FMath::Abs(Place.Z - Middle.Z) > 60. || FVector::DistSquared2D(Place, At) < FMath::Square(Nearest) || FVector::DistSquared2D(Place, Eye) < FMath::Square(500.)) continue;
                    if (!bCut && Shows(Place)) { if (++Asked < 24) continue; else return false; }
                    if (World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkPlace), false, Ped))) continue;
                    if (B.Kind == Sand) Who->bOffSand = false;
                    else if (bNight && Who->Kind == Sand) Who->bOffSand = true;
                    // From an end he goes to the other one; from the middle one of them this way, the next that way.
                    const bool bOn = FMath::Abs(U) > .7 ? U < 0. : (Offer.Has % 2 == 0) == (FVector::DotProduct(Round - Place, B.Dir) >= 0.);
                    Who->Home = Middle;
                    Who->Last = Who->Prev = Place;
                    Who->Along = bOn ? B.Dir : -B.Dir;
                    Who->Extent = B.Extent; Who->Kind = B.Kind;
                    Who->Behind = 0.;
                    Ped->Resettle(Middle, Who->Along);
                    if (U != 0.) Ped->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
                    ++GMoved; ++GFront; GLastMove = Now;
                    return true;
                }
            }
            return false;
        }
        const auto IsFree = [Who](const FBeat& B)
        {
            for (const FKnown& K : GKnown)
                if (&K != Who && SegmentsApart2D(B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent, K.Home - K.Along * K.Extent, K.Home + K.Along * K.Extent) < kKeepApart) return false;
            return true;
        };
        int32 InSight = 0;
        for (const FOffer& Offer : Offers)
        {
            const FBeat& B = *Offer.Beat;
            if (bGather && Offer.Far > FMath::Square(Left - 500.) && FVector::DistSquared2D(Ped->GetActorLocation(), Round) < FMath::Square(kLeftClose)) break;       // no nearer than he is: he would be sent about for ever
            if (!IsFree(B)) continue;
            const FVector Place = PalmAction::Floor(World, B.P, 94.f, Ped);
            if (!bCut && Shows(Place)) { if (++InSight < (bGather ? 16 : bClose ? 40 : 12)) continue; else break; }
            if (FMath::Abs(Place.Z - 94. - B.P.Z) > 60.
                || World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkPlace), false, Ped))) continue;
            if (B.Kind == Sand) Who->bOffSand = false;
            else if (bNight && Who->Kind == Sand) Who->bOffSand = true;
            Who->Home = Who->Last = Who->Prev = Place;
            Who->Along = FVector::DotProduct(Round - Place, B.Dir) < 0. ? -B.Dir : B.Dir;
            Who->Extent = B.Extent; Who->Kind = B.Kind;
            Ped->Resettle(Place, Who->Along);
            ++GMoved; GLastMove = Now;
            return true;
        }
        return false;
    };
    for (int32 N = 0; N < (bCut ? 6 : 1); ++N)
        if (!(bFront && BringOne(true)) && ((bFront && GRays <= 0) || !BringOne(false)))
        {
            if (bGather && !bCut && !(bFront && GRays <= 0)) GNextMove = Now + (bFew ? .7 : 2.);       // there is no place out of sight, so there is no hurry to ask again
            break;
        }
}

// So many people belong into the picture. While there are fewer, one of those nobody sees is put down just outside its edge, where a way leads into it, or behind a corner within it, and
// walks on: he is seen to come and never to appear. Before a camera that moves he stands where it will be looking in a moment. Who leads others brings them along, see UPalmLife::Walk.
struct FWalkCue { double Next = 0., At = -1., Word = 0.; FVector Eye = FVector::ZeroVector; int32 Sent = 0, All = 0, Nobody = 0, NoWay = 0; TWeakObjectPtr<const ULightComponent> Sun; PalmBeachWalk::FCutWatch Watch; bool bAgain = false; };
FWalkCue GWalkCue;

// From now on he walks to and fro on this way, and he begins at Place.
void SetOff(FKnown& Who, const FBeat& B, const FVector& Middle, const FVector& Place, float Way, bool bNight, double Now)
{
    if (bNight && Who.Kind == KindFor(EPalmRole::Beachgoer)) Who.bOffSand = true;
    Who.Home = Middle;
    Who.Last = Who.Prev = Place;
    Who.Along = B.Dir * Way;
    Who.Extent = B.Extent;
    Who.Kind = B.Kind;
    Who.Behind = 0.;
    Who.Cued = Now;
    Who.Ped->Resettle(Middle, Who.Along);
    Who.Ped->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
    ++GMoved;
    GLastMove = Now;
}

// So many have that way already, he himself not counted, and so many may have it.
int32 Walking(const FBeat& B, const FKnown* Who)
{
    int32 Has = 0;
    for (const FKnown& K : GKnown)
        Has += &K != Who && K.Ped.IsValid() && !K.Ped->IsTaken() && K.Extent >= 400.f && SegmentsApart2D(B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent, K.Home - K.Along * K.Extent, K.Home + K.Along * K.Extent) < 90.;
    return Has;
}
int32 MostOn(const FBeat& B) { return FMath::Clamp(int32(B.Extent / 420.f), 1, 4); }

// A way that nobody has measured: it is not in the road, as high as the one it runs beside, and nothing stands in it from one end to the other.
bool IsLane(const UWorld* World, const FBeat& B)
{
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmBeachWalkLane), false);
    const FCollisionObjectQueryParams Things(ECC_WorldStatic);
    FHitResult Hit;
    for (const double U : {0., -1., 1., -.5, .5})
    {
        const FVector P = B.P + B.Dir * (B.Extent * U);
        double Off = 1.e9;
        if (PalmBeachTraffic::OnCarriageway(P.X, P.Y, &Off) || Off < 70.) return false;
        if (!World->LineTraceSingleByObjectType(Hit, P + FVector(0., 0., 90.), P - FVector(0., 0., 60.), Things, Query) || FMath::Abs(Hit.ImpactPoint.Z - B.P.Z) > 20. || Hit.ImpactNormal.Z < .94) return false;
    }
    const FVector Up(0., 0., 104.), To = B.Dir * B.Extent;
    return !World->SweepSingleByObjectType(Hit, B.P - To + Up, B.P + To + Up, FQuat::Identity, Things, FCollisionShape::MakeCapsule(40.f, 84.f), Query);
}

// From his feet to where the shadow of his head falls. Zero without a sun.
FVector ShadowBy(const UWorld* World)
{
    if (PalmCity::Dark(World) > .5f || PalmCity::Now(World).Rain > .3f) return FVector::ZeroVector;
    const auto Shines = [](const ULightComponent* Its) { return Its && Its->IsVisible() && Its->Intensity > .05f && Its->GetOwner() && !Its->GetOwner()->IsHidden(); };
    if (!Shines(GWalkCue.Sun.Get()))
    {
        GWalkCue.Sun = nullptr;
        for (TActorIterator<ADirectionalLight> It(World); It; ++It)
            if (const ULightComponent* const Its = It->GetLightComponent(); Shines(Its) && (!GWalkCue.Sun.IsValid() || Its->Intensity > GWalkCue.Sun->Intensity)) GWalkCue.Sun = Its;
    }
    const FVector Falls = GWalkCue.Sun.IsValid() ? GWalkCue.Sun->GetForwardVector() : FVector::UpVector;
    return Falls.Z > -.04 ? FVector::ZeroVector : FVector(Falls.X, Falls.Y, 0.) * (176. / -Falls.Z);
}

bool SendIn(UWorld* World, const APlayerController& PC, const FVector& Him, const FVector& Eye, const FVector& Ahead, const FVector& Goes, double Half, double Zoom, double Now)
{
    const double Reach = FMath::Min(5000. / Zoom, 11000.), Least = FMath::Clamp(850. / Zoom, 750., 3000.);
    // How far a place is from the middle of the picture, as the cosine: more than Inner is well inside, less than Outer beyond the margin of Sees.
    const auto Turned = [&Ahead](const FVector& From, const FVector& P) { return FVector::DotProduct((P - From).GetSafeNormal2D(), Ahead); };
    const double Inner = FMath::Cos(FMath::Max(.03, Half - .03)), Beside = FMath::Cos(FMath::Min(3., Half + .3));
    const UPalmLife* const Life = UPalmLife::Of(World);
    const bool bNight = PalmCity::IsNight(World);
    // From far away rather than from round the corner, and one with company rather than one alone; behind houses only when everybody else is about.
    FKnown* Who = nullptr;
    bool bLeads = false;
    int32 Asked = 0;
    for (const bool bBeside : {true, false})
    {
        double Most = 0.;
        for (FKnown& K : GKnown)
        {
            const APalmPed* const Ped = K.Ped.Get();
            if (Who && !bBeside) break;
            if (!Ped || K.Role != EPalmRole::Resident || Now < K.Cued + 25. || Now < K.Came + 25. || !Ped->MayAsk()) continue;
            const FVector P = Ped->GetActorLocation();
            const double Far = FVector::Dist2D(P, Eye);
            if (Far < 1500. || (Turned(Eye, P) < Beside) != bBeside || (!bBeside && (K.Behind <= 0. || ++Asked > 3 || Sees(&PC, P)))) continue;
            bool bFirst = false;
            if (Life) Life->MateOf(*Ped, bFirst);
            const double Worth = FMath::Min(Far, 12000.) * FMath::FRandRange(.6f, 1.f) + (bFirst ? 5000. : 0.);
            if (Worth <= Most) continue;
            Most = Worth;
            Who = &K;
            bLeads = bFirst;
        }
    }
    if (!Who) { ++GWalkCue.Nobody; return false; }

    struct FWayIn { const FBeat* Beat = nullptr; FVector At = FVector::ZeroVector, Seen = FVector::ZeroVector, Lens = FVector::ZeroVector; float Way = 1.f; double Cost = 1.e9; };
    const double Outer = FMath::Cos(FMath::Min(3., Half + (bLeads ? .25 : .165)));      // those who go with him have to be out of it, too
    TArray<FWayIn, TInlineAllocator<32>> Ways;
    TArray<const FBeat*, TInlineAllocator<48>> Near;
    const auto Look = [&](const FBeat& B)
    {
        if (B.Kind != kStrollKind || B.Extent < 500.f || FMath::Abs(B.P.Z + 90. - Him.Z) > 700. || FMath::PointDistToSegment(FVector(Eye.X, Eye.Y, B.P.Z), B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent) > Reach) return;
        Near.Add(&B);
        FWayIn Best;
        const int32 Steps = FMath::Clamp(FMath::RoundToInt32(B.Extent / 140.f), 5, 34);
        for (int32 I = 0; I <= Steps; ++I)
        {
            const double U = B.Extent * .97 * (2. * I / Steps - 1.);
            const FVector P = B.P + B.Dir * U;
            if (Turned(Eye, P) > Outer || FVector::DistSquared2D(P, Eye) < FMath::Square(600.)) continue;
            for (const float Way : {1.f, -1.f})
                for (const double T : {1.6, 3.2, 6.})
                {
                    if (FMath::Abs(U + Way * 135. * T) > B.Extent) break;
                    const FVector Q = P + B.Dir * (Way * 135. * T), Lens = Eye + Goes * T;
                    const double Far = FVector::Dist2D(Q, Lens);
                    if (Turned(Lens, Q) < Inner || Far < Least || Far > Reach) continue;
                    // Not so close past the lens that he fills the picture.
                    const FVector Close = Q + B.Dir * (Way * FMath::Clamp(FVector::DotProduct(Lens - Q, B.Dir * Way), 0., B.Extent - Way * U));
                    if (Turned(Lens, Close) > Inner && FVector::DistSquared2D(Close, Lens) < FMath::Square(Least * .6)) break;
                    // Soon rather than late, and twelve to twenty-five metres before the usual lens rather than at the end of the street.
                    const double Cost = 260. * T + .35 * FMath::Max(0., Far - 2500. / Zoom) + .5 * FMath::Max(0., 1200. / Zoom - Far) + FMath::FRandRange(0.f, 700.f);
                    if (Cost < Best.Cost) Best = {&B, P, Q, Lens, Way, Cost};
                    break;
                }
        }
        if (Best.Beat) Ways.Add(Best);
    };
    for (const FBeat& B : Beats()) Look(B);
    for (const FBeat& B : GMoreBeats) Look(B);
    APalmPed& Ped = *Who->Ped;
    const double Apart = FVector::DistSquared2D(Eye, Him) < FMath::Square(1500.) && !PalmCity::Now(World).bFilmed ? 900. : 650.;
    const FVector Shade = ShadowBy(World);
    // His shadow would be there all at once, though he himself is not to be seen yet.
    const auto IsBetrayed = [&](const FVector& Place)
    {
        if (Shade.IsZero()) return false;
        bool bFalls = false;
        for (const double T : {.35, .65, 1.})
            if (const FVector On = Place + Shade * T - FVector(0., 0., 84.); FVector::DistSquared2D(On, Eye) < FMath::Square(4500.) && Turned(Eye, On) > FMath::Cos(Half + .02)) bFalls |= IsOpen(World, Eye, On);
        const FVector Heart = Place + FVector(0., 0., 50.);
        return bFalls && IsOpen(World, Heart, Heart + (FVector(0., 0., 176.) - Shade).GetSafeNormal() * 20000.);
    };
    const auto Put = [&](const FBeat& B, double U, float Way, const FWayIn* Edge)
    {
        const FVector Right(-B.Dir.Y, B.Dir.X, 0.), Off = Right * (FMath::Min(B.Half, 35.f) * (FMath::RandBool() ? 1. : -1.));
        const FVector Middle = PalmAction::Floor(World, B.P + Off, 94.f, &Ped), Place = PalmAction::Floor(World, B.P + B.Dir * U + Off, 94.f, &Ped);
        if (FMath::Abs(Middle.Z - 94. - B.P.Z) > 60. || FMath::Abs(Place.Z - Middle.Z) > 60. || FVector::DistSquared2D(Place, Him) < FMath::Square(Apart)) return false;
        if (Sees(&PC, Place) || (Edge && !IsOpen(World, Edge->Lens, Edge->Seen + FVector(0., 0., 160.))) || IsBetrayed(Place)) return false;
        if (World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkCue), false, &Ped))) return false;
        SetOff(*Who, B, Middle, Place, Way, bNight, Now);
        return true;
    };
    const auto FromBeside = [&]
    {
        for (FWayIn& Each : Ways) { const int32 Has = Walking(*Each.Beat, Who); Each.Cost += Has >= MostOn(*Each.Beat) ? 1.e6 : 650. * Has; }
        Ways.Sort([](const FWayIn& A, const FWayIn& B) { return A.Cost < B.Cost; });
        for (int32 N = 0; N < FMath::Min(5, Ways.Num()) && Ways[N].Cost < 1.e5; ++N) if (Put(*Ways[N].Beat, FVector::DotProduct(Ways[N].At - Ways[N].Beat->P, Ways[N].Beat->Dir), Ways[N].Way, &Ways[N])) return true;
        return false;
    };
    const auto FromACorner = [&]
    {
        int32 Rays = 26;
        const int32 First = Near.Num() ? FMath::RandHelper(Near.Num()) : 0;
        for (int32 N = 0; N < Near.Num() && Rays > 0; ++N)
        {
            const FBeat& B = *Near[(First + N) % Near.Num()];
            if (Walking(B, Who) >= MostOn(B)) continue;
            const int32 Steps = FMath::Clamp(FMath::RoundToInt32(B.Extent * 2. / 260.), 4, 14);
            enum { Beyond, Open, Hid } Was = Beyond;
            double Before = 0.;
            for (int32 I = 0; I <= Steps && Rays > 0; ++I)
            {
                const double U = B.Extent * .97 * (2. * I / Steps - 1.), Far = FVector::Dist2D(B.P + B.Dir * U, Eye);
                auto Is = Beyond;
                if (Far > Least && Far < Reach && Turned(Eye, B.P + B.Dir * U) > Inner) { --Rays; Is = IsOpen(World, Eye, B.P + B.Dir * U + FVector(0., 0., 160.)) ? Open : Hid; }
                if (Is != Beyond && Was != Beyond && Is != Was)
                {
                    const float Way = Is == Open ? 1.f : -1.f;
                    const double There = (Is == Open ? Before : U) - Way * 90.;
                    if (FMath::Abs(There) < B.Extent && Put(B, There, Way, nullptr)) return true;
                }
                Was = Is;
                Before = U;
            }
        }
        return false;
    };
    const bool bSent = FMath::FRand() < .4f ? FromACorner() || FromBeside() : FromBeside() || FromACorner();
    GWalkCue.NoWay += !bSent;
    return bSent;
}

// Another film camera has just taken over, and nobody has seen who was there before: whoever is missing is on his way in its picture already, spread over it, some coming and some going, and at most
// one of them with company. The nearest are a quarter as high as it. There: where those stand who are in it.
int32 FillPicture(UWorld* World, const FVector& Him, const FVector& Eye, const FVector& Ahead, double Half, double Zoom, double Now, int32 Need, TArray<FVector, TInlineAllocator<48>>& There, int32& OutFree, int32& OutStarts)
{
    const double Reach = FMath::Min(2800. / Zoom, 7000.), Least = FMath::Clamp(640. / Zoom, 600., 2600.), Inner = FMath::Cos(Half * .88), Beside = FMath::Cos(Half * .055);
    const auto Turned = [&](const FVector& P) { return FVector::DotProduct((P - Eye).GetSafeNormal2D(), Ahead); };
    const auto Apart2D = [](const FVector& P, const FVector& A, const FVector& B) { return FMath::PointDistToSegment(FVector(P.X, P.Y, 0.), FVector(A.X, A.Y, 0.), FVector(B.X, B.Y, 0.)); };
    const UPalmLife* const Life = UPalmLife::Of(World);
    const bool bNight = PalmCity::IsNight(World);
    struct FFree { FKnown* Known = nullptr; double Worth = 0.; bool bLeads = false; };
    TArray<FFree, TInlineAllocator<48>> Free;
    for (FKnown& K : GKnown)
    {
        const APalmPed* const Ped = K.Ped.Get();
        if (!Ped || K.Role != EPalmRole::Resident || Now < K.Cued + 3. || K.Shown == Now || !Ped->MayAsk()) continue;       // nobody sees him leave, so he need not have been long where he is
        bool bLeads = false;
        if (Life && Life->MateOf(*Ped, bLeads) && !bLeads) continue;        // he comes along with the one he walks with
        Free.Add({&K, FMath::FRand() + (bLeads ? .5 : 0.) - (Now < K.Shown + 15. ? 2. : 0.), bLeads});      // who was in the last picture may be wanted there again
    }
    OutFree = Free.Num();
    if (Free.IsEmpty()) return 0;
    Need = FMath::Min(Need, FMath::Max(2, Free.Num() - 2));       // two are left over for the group that is to stand there, see UPalmLife::Front
    Free.Sort([](const FFree& A, const FFree& B) { return A.Worth > B.Worth; });

    struct FStart { const FBeat* Beat = nullptr; FVector At = FVector::ZeroVector; float Way = 1.f; double Cost = 1.e9; };
    TArray<FStart> Starts;
    TArray<const FBeat*, TInlineAllocator<24>> Before;      // those that are in it
    const auto Look = [&](const FBeat& B)
    {
        if (B.Kind != kStrollKind || B.Extent < 500.f || FMath::Abs(B.P.Z + 90. - Him.Z) > 700. || Apart2D(Eye, B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent) > Reach) return;
        const int32 Has = Walking(B, nullptr), Steps = FMath::Clamp(FMath::RoundToInt32(B.Extent / 150.f), 4, 28);
        FStart Best[4];
        bool bIn = false;
        for (int32 I = 0; I <= Steps; ++I)
        {
            const double U = B.Extent * .94 * (2. * I / Steps - 1.);
            const FVector P = B.P + B.Dir * U;
            const double Far = FVector::Dist2D(P, Eye);
            if (Far < Least || Far > Reach || Turned(P) < Inner) continue;
            bIn = true;
            if (FVector::DistSquared2D(P, Him) < FMath::Square(400.) || Apart2D(P, Eye, Him) < 110.) continue;       // neither beside him nor between him and the lens
            for (const float Way : {1.f, -1.f})
            {
                const double Goes = FMath::Min(double(B.Extent) - Way * U, 950.);
                const FVector Q = P + B.Dir * (Way * Goes);
                if (Goes < 300. || Apart2D(Eye, P, Q) < Least * .6) continue;       // he would turn round at once, or fill the picture when he comes by
                const bool bBrushes = Apart2D(Eye, P, P + B.Dir * (Way * FMath::Min(double(B.Extent) - Way * U, 4000.))) < 170.;       // sooner or later his face would fill it
                const double Cost = .6 * FMath::Max(0., Far - 1300. / Zoom) + .2 * FMath::Max(0., 800. / Zoom - Far) + 650. * Has + (Turned(Q) < Inner ? 500. : 0.) + (bBrushes ? 1100. : 0.) + FMath::FRandRange(0.f, 900.f);
                FStart& Its = Best[I * 4 / (Steps + 1)];
                if (Cost < Its.Cost) Its = {&B, P, Way, Cost};
            }
        }
        if (bIn) Before.Add(&B);
        if (Has < MostOn(B)) for (const FStart& Each : Best) if (Each.Beat) Starts.Add(Each);
    };
    int32 Put = 0, Tries = 40;
    const auto SendAll = [&]
    {
        OutStarts += Starts.Num();
        Starts.Sort([](const FStart& A, const FStart& B) { return A.Cost < B.Cost; });
        for (const FStart& Each : Starts)
        {
            if (Put >= Need || Free.IsEmpty() || Tries <= 0) break;
            const FBeat& B = *Each.Beat;
            const FVector To = (Each.At - Eye).GetSafeNormal2D();
            if (Walking(B, nullptr) >= MostOn(B) || There.ContainsByPredicate([&](const FVector& P) { return FVector::DistSquared2D(P, Each.At) < FMath::Square(240.) || FVector::DotProduct((P - Eye).GetSafeNormal2D(), To) > Beside; })) continue;
            --Tries;
            const FFree Who = Free[0];
            APalmPed& Ped = *Who.Known->Ped;
            const FVector Off = FVector(-B.Dir.Y, B.Dir.X, 0.) * (FMath::Min(B.Half, 35.f) * (FMath::RandBool() ? 1. : -1.));
            const FVector Middle = PalmAction::Floor(World, B.P + Off, 94.f, &Ped), Place = PalmAction::Floor(World, Each.At + Off, 94.f, &Ped);
            if (FMath::Abs(Middle.Z - 94. - B.P.Z) > 60. || FMath::Abs(Place.Z - Middle.Z) > 60. || !IsOpen(World, Eye, Place + FVector(0., 0., 60.))) continue;
            if (World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkFill), false, &Ped))) continue;
            SetOff(*Who.Known, B, Middle, Place, Each.Way, bNight, Now);
            There.Add(Place);
            Put += Who.bLeads ? 2 : 1;
            Free.RemoveAt(0);
            if (Who.bLeads) Free.RemoveAll([](const FFree& One) { return One.bLeads; });
        }
    };
    for (const FBeat& B : Beats()) Look(B);
    for (const FBeat& B : GMoreBeats) Look(B);
    SendAll();
    if (Put >= Need || Free.IsEmpty() || Before.IsEmpty()) return Put;

    // One measured way on a wide pavement is not enough for them: some steps beside it there may be another, or half of one.
    const TArray<const FBeat*, TInlineAllocator<24>> Known = Before;
    TArray<FBeat> Lanes;
    int32 Looks = 36;
    for (const FBeat* const Each : Known)
        for (const double Aside : {120., -120., 230., -230.})
            for (const double Part : {0., -.5, .5})
            {
                FBeat New = *Each;
                New.Extent *= Part == 0. ? 1.f : .49f;
                if (New.Extent < 680.f || --Looks < 0) continue;
                New.P += FVector(-Each->Dir.Y, Each->Dir.X, 0.) * (Aside + FMath::Sign(Aside) * FMath::Min(Each->Half, 35.f)) + Each->Dir * (Each->Extent * Part);
                New.Half = 0.f;
                if (Lanes.ContainsByPredicate([&](const FBeat& B) { return SegmentsApart2D(B.P - B.Dir * B.Extent, B.P + B.Dir * B.Extent, New.P - New.Dir * New.Extent, New.P + New.Dir * New.Extent) < 90.; }) || !IsLane(World, New)) continue;
                Lanes.Add(New);
                if (Part == 0.) break;
            }
    Starts.Reset();
    for (const FBeat& B : Lanes) Look(B);
    SendAll();
    return Put;
}

void Cue(UWorld* World, double DeltaSeconds)
{
    const double Now = World->GetTimeSeconds();
    const APlayerController* const PC = World->GetFirstPlayerController();
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!Him || !GRosterEnded || CVarWalkCue.GetValueOnGameThread() <= 0 || CVarWalkFront.GetValueOnGameThread() == 0 || CVarWalkGather.GetValueOnGameThread() == 0 || CVarWalkClose.GetValueOnGameThread() == 0) return;
    const bool bNew = GWalkCue.Watch.Jumps(*PC, DeltaSeconds) || GWalkCue.bAgain;
    GWalkCue.bAgain = false;
    if ((!bNew && Now < GWalkCue.Next) || !PalmBeachWalk::View(*PC, Eye, Looking, Fov)) return;
    GWalkCue.Next = Now + .4;
    const double Took = Now - GWalkCue.At;
    const FVector Goes = !bNew && Took > .05 && Took < 1. ? FVector((Eye.X - GWalkCue.Eye.X) / Took, (Eye.Y - GWalkCue.Eye.Y) / Took, 0.) : FVector::ZeroVector, Ahead = Looking.Vector().GetSafeNormal2D();
    GWalkCue.Eye = Eye;
    GWalkCue.At = Now;
    // Not in the moment of a cut, not while shots fall, and not from the air, where nobody can tell them from the lamp posts.
    if (Goes.SizeSquared() > FMath::Square(4200.) || PalmCity::QuietFor(World) < 14. || Looking.Vector().Z < -.62 || Eye.Z > Him->GetActorLocation().Z + 2200. || Ahead.IsNearlyZero()) return;
    const FPalmCityState& City = PalmCity::Now(World);
    int32 Wants = FMath::Min(CVarWalkCue.GetValueOnGameThread(), 16);
    if (City.bWeather && City.Hour > 1.5f && City.Hour < 6.5f) Wants = (Wants + 1) / 2;
    if (City.Late > .2f) Wants -= 2;
    const double Half = FMath::DegreesToRadians(FMath::Clamp(double(Fov), 10., 120.) * .5), Zoom = FMath::Tan(Half) / .84, Edge = FMath::Cos(Half), Counts = FMath::Min(5500. / Zoom, 13000.);
    int32 In = 0, Comes = 0, Rays = 24;
    const UPalmLife* const Life = UPalmLife::Of(World);
    TArray<FVector, TInlineAllocator<48>> There;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
    {
        const APalmPed* const Ped = Cast<APalmPed>(Each.Get());
        if (!Ped || Ped->IsHidden() || FVector::DistSquared2D(Ped->GetActorLocation(), Eye) > FMath::Square(Counts)) continue;
        const FVector P = Ped->GetActorLocation();
        FKnown* const K = GKnown.FindByPredicate([Ped](const FKnown& One) { return One.Ped.Get() == Ped; });
        if (FVector::DotProduct((P - Eye).GetSafeNormal2D(), Ahead) <= Edge) { Comes += K && Now < K->Cued + 12.; continue; }
        if (Rays-- > 0 && !IsOpen(World, Eye, P + FVector(0., 0., 70.))) continue;
        In += !(bNew && (FVector::DistSquared2D(P, Eye) > FMath::Square(3000. / Zoom) || (Life && Life->HasSeat(*Ped))));      // for a new picture: full tables do not make a street of it, nor do some specks at its far end
        There.Add(P);
        if (K) K->Shown = Now;
    }
    if (bNew)
    {
        // Two of the places are for those who stand there and talk, see UPalmLife::Front.
        int32 Free = 0, Starts = 0;
        const int32 Put = Wants - In > 2 ? FillPicture(World, Him->GetActorLocation(), Eye, Ahead, Half, Zoom, Now, Wants - In - 2, There, Free, Starts) : 0;
        GWalkCue.All += Put;
        UE_LOG(LogTemp, Display, TEXT("PALM_WALK_CUE a new picture t=%.1f in_it=%d wanted=%d put_into_it=%d free=%d places=%d lens=%.0f"), Now, In, Wants, Put, Free, Starts, Fov);
        return;
    }
    if (In + Comes < Wants)
    {
        const bool bSent = SendIn(World, *PC, Him->GetActorLocation(), Eye, Ahead, Goes, Half, Zoom, Now);
        GWalkCue.Sent += bSent;
        GWalkCue.All += bSent;
        GWalkCue.Next = Now + (!bSent ? 1. : (In + Comes) * 2 < Wants ? .4 : 1.3);       // they do not all come at once like on a stage
    }
    if (GWalkCue.Sent + GWalkCue.Nobody + GWalkCue.NoWay == 0 || Now < GWalkCue.Word) return;
    GWalkCue.Word = Now + 10.;
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK_CUE t=%.1f in_the_picture=%d wanted=%d on_their_way_into_it=%d sent=%d (so far %d) nobody_free=%d no_way_in=%d lens=%.0f"), Now, In, Wants, Comes, GWalkCue.Sent, GWalkCue.All, GWalkCue.Nobody, GWalkCue.NoWay, Fov);
    GWalkCue.Sent = GWalkCue.Nobody = GWalkCue.NoWay = 0;
}

void Census(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, const AGulfCharacter* Hero)
{
    const double Now = World->GetTimeSeconds();
    ++GCensusNo;
    int32 ByFloor[int32(EFloor::Count)] = {};
    int32 InThing = 0, Still = 0, Down = 0, Away = 0, Unknown = 0, Walkers = 0, MainRoad = 0;
    for (const APalmPed* Ped : People)
    {
        if (!IsValid(Ped)) continue;
        ++Walkers;
        FKnown* Known = GKnown.FindByPredicate([Ped](const FKnown& K) { return K.Ped.Get() == Ped; });
        if (!Known) ++Unknown;
        const FVector At = Ped->GetActorLocation();
        const float Half = Ped->GetCapsuleComponent() ? Ped->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 92.f;
        const FVector Feet = At - FVector(0., 0., Half);
        const FFloorHit Floor = FloorUnder(World, Feet, Ped);
        EFloor Class = Floor.bHit ? Classify(Floor.Mesh, Floor.Mat) : EFloor::None;
        const bool bMainRoad = At.X > kRoadX0 && At.X < kRoadX1 && At.Y > kRoadY0 && At.Y < kRoadY1;
        if (bMainRoad) { ++MainRoad; Class = EFloor::Road; }
        ++ByFloor[int32(Class)];
        const FString In = Floor.bHit ? BodyIn(World, FVector(At.X, At.Y, Floor.Z), Ped) : FString();
        if (!In.IsEmpty()) ++InThing;
        const bool bDown = !Ped->IsAvailable();
        if (bDown) ++Down;
        const EPalmRole Role = Ped->GetRole();
        const bool bStands = Role == EPalmRole::Vendor || Role == EPalmRole::Lifeguard || Role == EPalmRole::Musician;
        const float Moved = Known ? Known->Travel : -1.f;
        const float FromHome = Known ? float(FVector::Dist2D(At, Known->Home)) : -1.f;
        const bool bStill = Known && GCensusNo > 1 && !bStands && !bDown && Moved < 20.f;
        if (bStill) ++Still;
        if (Known && FromHome > Known->Extent + 600.f) ++Away;
        UE_LOG(LogTemp, Display, TEXT("PALM_WALK row n=%d i=%d preset=%d role=%s kind=%d at=(%.0f,%.0f,%.0f) floor=%s|%s class=%s floor_z=%.1f feet_over_floor=%.1f over=%s in=%s speed=%.0f walked_cm=%.0f from_home_cm=%.0f way_cm=%.0f%s%s%s"),
            GCensusNo, Known ? Known->I : -1, Ped->GetRosterIndex(), RoleName(Role), Known ? Known->Kind : -9, At.X, At.Y, At.Z,
            Floor.bHit ? *Floor.Mesh : TEXT("-"), Floor.Mat.IsEmpty() ? TEXT("-") : *Floor.Mat, FloorName(Class), Floor.bHit ? Floor.Z : 0.f, Floor.bHit ? float(Feet.Z - Floor.Z) : 0.f,
            Floor.Over.IsEmpty() ? TEXT("-") : *Floor.Over, In.IsEmpty() ? TEXT("-") : *In, float(Ped->GetVelocity().Size2D()), Moved, FromHome, Known ? 2.f * Known->Extent : -1.f,
            bMainRoad ? TEXT(" BETWEEN_THE_STRIPS_KERBS") : TEXT(""), bStill ? TEXT(" STILL") : TEXT(""), bDown ? TEXT(" DOWN") : TEXT(""));
        if (Known) { Known->Last = At; Known->Travel = 0.f; }
    }
    const FVector HeroAt = Hero ? Hero->GetActorLocation() : FVector::ZeroVector;
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK census n=%d t=%.1f walkers=%d asked=%d plan=%d pavement=%d plaza_tile=%d terrace_floor=%d promenade_path=%d landscape=%d ON_CARRIAGEWAY=%d (between_the_strips_kerbs=%d) IN_PLANTER_BED=%d on_other=%d no_floor=%d INSIDE_A_THING=%d still_since_last=%d down=%d far_from_his_way=%d not_known=%d hero=(%.0f,%.0f,%.0f) wanted=%d"),
        GCensusNo, Now, Walkers, GCount, GPlan, ByFloor[int32(EFloor::Pavement)], ByFloor[int32(EFloor::Tile)], ByFloor[int32(EFloor::TerraceFloor)], ByFloor[int32(EFloor::Path)],
        ByFloor[int32(EFloor::Sand)], ByFloor[int32(EFloor::Road)], MainRoad, ByFloor[int32(EFloor::Bed)], ByFloor[int32(EFloor::Other)], ByFloor[int32(EFloor::None)], InThing, Still, Down, Away, Unknown,
        HeroAt.X, HeroAt.Y, HeroAt.Z, Hero ? Hero->GetWantedLevel() : 0);
}
}

void PalmBeachWalk::Begin(UWorld* World)
{
    const FPalmMapRecord& Map = PalmMap::Of(World);
    GActive = Map.bPeople && FCString::Strcmp(Map.Key, TEXT("CityBeachStrip")) == 0;
    GKnown.Reset();
    GRosterEnded = GReadySaid = GRingSaid = false;
    GCensusNo = 0; GNotMade = 0; GNextCensus = -1.;
    GNextMove = 0.; GMoveFrom = GMoved = GFront = GCutFrames = GLookFrom = 0;
    GWalkCue = FWalkCue();
    GSeen.Reset();
    GEyeWas = FVector::ZeroVector;
    GMore.Reset();
    GMoreBeats.Reset();
    GMeasure = FMeasure();
    if (!GActive) return;
    int32 Count = 0, Police = 0, Plan = 0;
    float Every = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkCount="), Count)) CVarWalkCount->Set(Count, ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkPolice="), Police)) CVarWalkPolice->Set(Police, ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkPlan="), Plan)) CVarWalkPlan->Set(Plan, ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkCensus="), Every)) CVarWalkCensus->Set(Every, ECVF_SetByCommandline);
    GCount = FMath::Clamp(CVarWalkCount.GetValueOnGameThread(), 0, 60);
    GPlan = CVarWalkPlan.GetValueOnGameThread() != 0 ? 1 : 0;
    float FirstRun = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkFirstRun="), FirstRun)) CVarWalkFirstRun->Set(FirstRun, ECVF_SetByCommandline);
    FirstRun = FMath::Clamp(CVarWalkFirstRun.GetValueOnGameThread(), 0.f, 10000.f);
    int32 Fill = 0;
    float FillNear = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkFill="), Fill)) CVarWalkFill->Set(Fill, ECVF_SetByCommandline);
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkFillNear="), FillNear)) CVarWalkFillNear->Set(FillNear, ECVF_SetByCommandline);
    GFill = FMath::Clamp(CVarWalkFill.GetValueOnGameThread(), 0, 2);
    FillNear = FMath::Max(0.f, CVarWalkFillNear.GetValueOnGameThread());
    int32 Go = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkFollow="), Go)) CVarWalkFollow->Set(Go, ECVF_SetByCommandline);
    float Stroll = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmWalkStroll="), Stroll)) CVarWalkStroll->Set(Stroll, ECVF_SetByCommandline);
    Stroll = FMath::Clamp(CVarWalkStroll.GetValueOnGameThread(), 0.f, 40000.f);
    if (Stroll > 0.f) Stroll = FMath::Max(Stroll, 1400.f);
    BuildPlan(Map.Start, Map.StartYaw, FirstRun, FillNear, Stroll, GetDefault<AGulfCharacter>()->GetPresetCount());
    GPolice = 0;
    int32 Officers = FMath::Max(0, CVarWalkPolice.GetValueOnGameThread()), Swat = (Officers + 1) / 2;
    for (int32 I = GCount; I < GAssign.Num(); ++I)
    {
        int32* const Left = GAssign[I].Role == EPalmRole::Officer ? &Officers : GAssign[I].Role == EPalmRole::Swat ? &Swat : nullptr;
        if (!Left || *Left <= 0) continue;
        --*Left;
        GAssign[I].bPolice = true;
        ++GPolice;
    }
    if (Stroll > 0.f)
        UE_LOG(LogTemp, Display, TEXT("PALM_WALK stroll longest_way_cm=%.0f ways_from_the_strips=%d residents_on_long_ways=%d (the others pace a stand as before)"), Stroll, GStrollsOffered, GStrolls);
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK start map=%s count=%d police_on_top=%d plan=%d fill=%d (within %.0f cm of the middle of his first picture: %d of the roster) first_run_kept_free_cm=%.0f census_s=%.0f table: spots=%d strips=%d terraces=%d start_row=%d (used %d: the ways of the others run through them) rows_offered: stand=%d (%d of them the table's spare stands beside its start row) beach=%d board=%d dune=%d terrace_place=%d junction=%d rows_passed_over=%d (their way meets a way taken before) crowded=%d"),
        *World->GetMapName(), GCount, GPolice, GPlan, GFill, FillNear, GNear, FirstRun, CVarWalkCensus.GetValueOnGameThread(), int32(UE_ARRAY_COUNT(Marks)), int32(UE_ARRAY_COUNT(Strips)), int32(UE_ARRAY_COUNT(Terraces)), int32(UE_ARRAY_COUNT(StartRow)),
        GRowUsed, GRowsOffered[2], GSpareStands, GRowsOffered[4], GRowsOffered[7], GRowsOffered[12], GRowsOffered[13], GRowsOffered[15], GPassedOver, GCrowded);
}

void PalmBeachWalk::End()
{
    GActive = false;
    GKnown.Reset();
    GAssign.Reset();
    GPrefetch.Reset();
}

bool PalmBeachWalk::Active()
{
    return GActive;
}

bool PalmBeachWalk::Ready(UWorld* World)
{
    if (!World) return false;
    if (GReadySaid) return true;

    const FVector At(StartRow[0].X, StartRow[0].Y, StartRow[0].Z);
    FHitResult Hit;
    const bool bFloor = World->LineTraceSingleByObjectType(Hit, At + FVector(0., 0., 220.), At - FVector(0., 0., 700.),
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkReady), false));
    if (bFloor && !GReadySaid)
    {
        GReadySaid = true;

        if (GFill > 0)
        {
            TArray<FSoftObjectPath> Paths;
            const AGulfCharacter* Roster = GetDefault<AGulfCharacter>();
            const int32 Total = Roster->GetPresetCount();
            const int32 Ask = GFill >= 2 ? GCount : FMath::Min(GCount, GNear);
            for (int32 I = 0; I < Total && I < Ask; ++I)
            {
                const int32 Index = Total >= 60 ? (I < 60 ? ((I + 1) * 17) % 60 : I) : I;
                const FGulfPreset* Look = Roster->GetConfiguredPreset(Index);
                if (Look && !Look->Asset.IsNull()) Paths.AddUnique(Look->Asset.ToSoftObjectPath());
            }
            if (Paths.Num()) GPrefetch = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_WALK ready t=%.2f floor_z=%.1f on=%s picture_cover=%.2f (the roster begins: the map's pavement is there)"),
            World->GetTimeSeconds(), Hit.ImpactPoint.Z, *NameOf(Hit.GetComponent()), UPalmMapStage::Cover(World));
    }
    return bFloor;
}

bool PalmBeachWalk::Hurry(UWorld* World, int32 NextIndex)
{
    return GActive && World && GFill > 0 && (GFill >= 2 || NextIndex < GNear) && UPalmMapStage::Cover(World) >= 1.f;
}

bool PalmBeachWalk::Makes(int32 I)
{
    return I < GCount || (GAssign.IsValidIndex(I) && GAssign[I].bPolice);
}

EPalmRole PalmBeachWalk::RoleFor(int32 I)
{
    return GAssign.IsValidIndex(I) ? GAssign[I].Role : RosterRole(I);
}

void PalmBeachWalk::RosterSpot(int32 I, EPalmRole Role, FVector& P, FVector& Along)
{
    if (!GAssign.IsValidIndex(I)) { P = FVector(StartRow[0].X, StartRow[0].Y, StartRow[0].Z); Along = FVector::ForwardVector; return; }
    P = GAssign[I].P;
    Along = GAssign[I].Along;
}

void PalmBeachWalk::Made(int32 I, EPalmRole Role, APalmPed* Ped)
{
    if (!Ped) { ++GNotMade; UE_LOG(LogTemp, Warning, TEXT("PALM_WALK not_made i=%d role=%s"), I, RoleName(Role)); return; }
    FKnown& K = GKnown.AddDefaulted_GetRef();
    const FAssign Plan = GAssign.IsValidIndex(I) ? GAssign[I] : FAssign();
    const FVector P = Plan.P;
    K.Along = Plan.Along; K.Kind = Plan.Kind; K.Row = Plan.Row;
    K.Ped = Ped;
    K.I = I;
    K.Role = Role;
    K.Home = K.Last = K.Prev = Ped->GetActorLocation();
    K.Extent = Plan.bStroll ? Plan.Extent : ExtentFor(Role, Ped->GetRosterIndex());

    FHitResult Hit;
    const bool bFloor = Ped->GetWorld()->LineTraceSingleByObjectType(Hit, P + FVector(0., 0., 220.), P - FVector(0., 0., 700.),
        FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkMade), false, Ped));
    const float Half = Ped->GetCapsuleComponent() ? Ped->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 92.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK made i=%d preset=%d role=%s kind=%d row=%d place=(%.0f,%.0f,%.0f) yaw=%.0f way_cm=%.0f floor=%d floor_z=%.1f on=%s made_at=(%.0f,%.0f,%.0f) moved_when_made_cm=%.0f t=%.2f%s"),
        I, Ped->GetRosterIndex(), RoleName(Role), K.Kind, K.Row, P.X, P.Y, P.Z, K.Along.Rotation().Yaw, 2.f * K.Extent, bFloor ? 1 : 0, bFloor ? Hit.ImpactPoint.Z : 0.f,
        bFloor ? *NameOf(Hit.GetComponent()) : TEXT("-"), K.Home.X, K.Home.Y, K.Home.Z - Half, FVector::Dist2D(K.Home, P), Ped->GetWorld()->GetTimeSeconds(), Plan.bCrowded ? TEXT(" CROWDED_ROW") : TEXT(""));

    if (Plan.bStroll)
    {
        const FVector Stand = PalmAction::Floor(Ped->GetWorld(), FVector(Plan.Stand.X, Plan.Stand.Y, P.Z), Half + 2.f, Ped);
        Ped->SetActorLocation(Stand, false, nullptr, ETeleportType::TeleportPhysics);
        K.Last = K.Prev = Ped->GetActorLocation();
    }
}

bool PalmBeachWalk::WayNear(const FVector& At, const TArray<int32>& Not, int32& OutId, FVector& OutNear, FVector& OutEnd)
{
    double Least = 6000. * 6000.;
    EachStrip([&](const FWalkStrip& S)
    {
        const FVector A(S.X0, S.Y0, S.Z0), B(S.X1, S.Y1, S.Z1);
        if (Not.Contains(S.Id) || FVector::DistSquared2D(A, B) < 1200. * 1200.) return;
        for (const bool bTurned : {false, true})
        {
            const double Away = FVector::DistSquared2D(At, bTurned ? B : A);
            if (Away >= Least || FMath::Abs(At.Z - A.Z) > 400.) continue;
            Least = Away;
            OutId = S.Id;
            OutNear = bTurned ? B : A;
            OutEnd = bTurned ? A : B;
        }
    });
    return Least < 6000. * 6000.;
}

bool PalmBeachWalk::StripNear(const FVector& At, double Most, FVector& OutPoint, FVector& OutWay)
{
    double Least = Most * Most;
    bool bFound = false;
    EachStrip([&](const FWalkStrip& S)
    {
        const FVector A(S.X0, S.Y0, 0.), B(S.X1, S.Y1, 0.), Near = FMath::ClosestPointOnSegment(FVector(At.X, At.Y, 0.), A, B);
        const double Away = FVector::DistSquared2D(At, Near);
        if (Away >= Least || FMath::Abs(At.Z - S.Z0) > 400.) return;
        Least = Away;
        bFound = true;
        OutPoint = FVector(Near.X, Near.Y, S.Z0);
        OutWay = (B - A).GetSafeNormal2D();
    });
    return bFound;
}

void PalmBeachWalk::Stretches(const FVector& At, double Most, TArray<FStretch, TInlineAllocator<16>>& Out)
{
    if (!GActive) return;
    EachStrip([&](const FWalkStrip& S)
    {
        const FVector A(S.X0, S.Y0, S.Z0), B(S.X1, S.Y1, S.Z1);
        const FVector2D Line(B - A);
        const double Long = Line.SizeSquared(), U = Long > 1. ? FMath::Clamp(FVector2D::DotProduct(FVector2D(At - A), Line) / Long, 0., 1.) : 0.;
        const FVector Near = FMath::Lerp(A, B, U);
        const double Away = FVector::Dist2D(Near, At);
        if (Away < Most && FMath::Abs(Near.Z - At.Z) < 400.) Out.Add({S.Id, A, B, Near, S.Half, Away});
    });
}

bool PalmBeachWalk::StripPoint(const FVector& Round, double Least, double Most, uint32 Dice, FVector& OutPoint, FVector& OutWay)
{
    int32 Seen = 0;
    EachStrip([&](const FWalkStrip& S)
    {
        const FVector A(S.X0, S.Y0, S.Z0), B(S.X1, S.Y1, S.Z1);
        if (FMath::PointDistToSegmentSquared(FVector(Round.X, Round.Y, S.Z0), A, B) > Most * Most) return;
        const double Long = FVector::Dist2D(A, B);
        const FVector Way = (B - A).GetSafeNormal2D();
        for (double U = 300.; U < Long - 300.; U += 500.)
        {
            const FVector P = A + Way * U;
            const double Away = FVector::DistSquared2D(P, Round);
            if (Away < Least * Least || Away > Most * Most || FMath::Abs(P.Z - Round.Z) > 600.) continue;
            ++Seen;
            if (HashCombineFast(Dice, GetTypeHash(Seen)) % uint32(Seen) != 0) continue;       // each with the same chance
            OutPoint = P;
            OutWay = Way;
        }
    });
    return Seen > 0;
}

int32 PalmBeachWalk::StripCount() { return GActive ? int32(UE_ARRAY_COUNT(Strips) + UE_ARRAY_COUNT(Marks)) + GMore.Num() : 0; }

bool PalmBeachWalk::Strip(int32 Which, FVector& OutFrom, FVector& OutTo, float& OutHalf, bool& bOutSand)
{
    const int32 OnSand = Which - int32(UE_ARRAY_COUNT(Strips));
    if (const int32 More = OnSand - int32(UE_ARRAY_COUNT(Marks)); More >= 0)       // measured, and after all those of the table
    {
        bOutSand = false;
        if (!GMore.IsValidIndex(More) || GMore[More].Half <= 0.f) return false;
        const FWalkStrip& S = GMore[More];
        OutFrom = FVector(S.X0, S.Y0, S.Z0);
        OutTo = FVector(S.X1, S.Y1, S.Z1);
        OutHalf = S.Half;
        return true;
    }
    bOutSand = OnSand >= 0;
    if (Which < 0 || OnSand >= int32(UE_ARRAY_COUNT(Marks))) return false;
    if (bOutSand)
    {
        const FMark& M = Marks[OnSand];
        if (M.Kind != KindFor(EPalmRole::Beachgoer)) return false;
        const FVector Way = FRotator(0.f, M.Yaw, 0.f).Vector();
        OutFrom = FVector(M.X, M.Y, M.Z) - Way * 220.;
        OutTo = FVector(M.X, M.Y, M.Z) + Way * 280.;
        OutHalf = 60.f;
        return true;
    }
    const FWalkStrip& S = Strips[Which];
    OutFrom = FVector(S.X0, S.Y0, S.Z0);
    OutTo = FVector(S.X1, S.Y1, S.Z1);
    OutHalf = S.Half;
    return true;
}

bool PalmBeachWalk::TakeOver(UWorld* World, const FVector& Ground, const FVector& Way, bool bWoman)
{
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!GActive || !GRosterEnded || !PC || CVarWalkFollow.GetValueOnGameThread() == 0) return false;
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!View(*PC, Eye, Looking, Fov)) return false;
    // He walks to and fro round this place: as far as the strip goes on both sides.
    double Free = 0.;
    for (const FWalkStrip& S : Strips)
    {
        const FVector2D A(S.X0, S.Y0), B(S.X1, S.Y1), P(Ground);
        if (FMath::Abs(S.Z0 - Ground.Z) < 200. && FVector2D::Distance(FMath::ClosestPointOnSegment2D(P, A, B), P) < 130.) Free = FMath::Max(Free, FMath::Min3(2000., FVector2D::Distance(A, P) - 40., FVector2D::Distance(B, P) - 40.));
    }
    bool bSand = false;
    for (const FMark& M : Marks) bSand |= M.Kind == KindFor(EPalmRole::Beachgoer) && FVector::DistSquared2D(FVector(M.X, M.Y, 0.), Ground) < FMath::Square(400.);
    const EPalmRole Role = bSand ? EPalmRole::Beachgoer : EPalmRole::Resident;
    if (bSand) Free = ExtentFor(Role, 0);
    else if (Free < 380.) return false;
    // Rather who is farthest away; six of them are looked at, for behind a car that drives fast the farthest are all in the picture.
    const auto Woman = [](const APalmPed& Ped)
    {
        for (const USceneComponent* const Part : Ped.GetMesh()->GetAttachChildren())
            if (const USkeletalMeshComponent* const Worn = Cast<USkeletalMeshComponent>(Part); Worn && Worn->GetSkeletalMeshAsset() && Worn->GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Female/"))) return true;
        return false;
    };
    FKnown* Who = nullptr;
    FKnown* Other = nullptr;        // unseen too, but it would be a man for a woman
    double Least = 1.e12;
    for (int32 Try = 0; Try < 6 && !Who; ++Try)
    {
        FKnown* Best = nullptr;
        double Most = FMath::Square(3500.);
        for (FKnown& K : GKnown)
        {
            const APalmPed* const Ped = K.Ped.Get();
            if (!Ped || K.Role != Role || !Ped->MayAsk()) continue;
            const double Far = FVector::DistSquared2D(Ped->GetActorLocation(), Eye);
            if (Far <= Most || Far >= Least || FVector::DistSquared2D(Ped->GetActorLocation(), Ground) < FMath::Square(4000.)) continue;
            Most = Far;
            Best = &K;
        }
        if (!Best) break;
        Least = Most;
        const bool bSame = Woman(*Best->Ped) == bWoman;
        if ((bSame || !Other) && !Sees(PC, Best->Ped->GetActorLocation())) (bSame ? Who : Other) = Best;
    }
    if (!Who) Who = Other;
    if (!Who) return false;
    APalmPed* const Ped = Who->Ped.Get();
    const FVector Place = PalmAction::Floor(World, Ground, 94.f, Ped);
    if (FMath::Abs(Place.Z - 94. - Ground.Z) > 60. || World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkPlace), false, Ped))) return false;
    Who->Home = Who->Last = Who->Prev = Place;
    Who->Along = Way;
    Who->Extent = float(Free);
    Who->Kind = bSand ? KindFor(Role) : kStrollKind;
    if (bSand) Who->bOffSand = false;
    Ped->Resettle(Place, Way);
    ++GMoved;
    GLastMove = World->GetTimeSeconds();
    return true;
}

APalmPed* PalmBeachWalk::StandIn(UWorld* World, const FVector& Ground, const FVector& Way, bool bWoman, double Away, bool bAny)
{
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    if (!GActive || !GRosterEnded || !PC || CVarWalkFollow.GetValueOnGameThread() == 0) return nullptr;
    FVector Eye;
    FRotator Looking;
    float Fov = 80.f;
    if (!View(*PC, Eye, Looking, Fov)) return nullptr;
    // The strip he is on. To and fro goes the new one round a place on it that leaves him room on both sides, also when he comes near the end of it.
    double Extent = 0.;
    FVector Home = Ground;
    EachStrip([&](const FWalkStrip& S)
    {
        const FVector A(S.X0, S.Y0, S.Z0), B(S.X1, S.Y1, S.Z1), Line = (B - A).GetSafeNormal2D();
        const double Long = FVector::Dist2D(A, B), U = FVector::DotProduct(Ground - A, Line), Side = FVector::DotProduct(Ground - A, FVector(-Line.Y, Line.X, 0.));
        const double Room = FMath::Min(2000., Long * .5 - 40.);
        if (FMath::Abs(S.Z0 - Ground.Z) > 200. || FMath::Abs(Side) > 130. || U < 0. || U > Long || Room < 450. || Room <= Extent) return;
        Extent = Room;
        Home = FMath::Lerp(A, B, FMath::Clamp(U, Room + 40., Long - Room - 40.) / Long) + FVector(-Line.Y, Line.X, 0.) * Side;
    });
    const int32 Sand = KindFor(EPalmRole::Beachgoer);
    bool bSand = false;
    if (Extent <= 0.) for (const FMark& M : Marks) bSand |= M.Kind == Sand && FVector::DistSquared2D(FVector(M.X, M.Y, 0.), Ground) < FMath::Square(400.);
    if (bSand) Extent = ExtentFor(EPalmRole::Beachgoer, 0);
    if (Extent <= 0.) return nullptr;
    const auto Woman = [](FKnown& K, const APalmPed& Ped)
    {
        if (K.Woman >= 0) return K.Woman != 0;
        bool bWears = false, bHers = false;
        for (const USceneComponent* const Part : Ped.GetMesh()->GetAttachChildren())
            if (const USkeletalMeshComponent* const Worn = Cast<USkeletalMeshComponent>(Part); Worn && Worn->GetSkeletalMeshAsset())
            {
                bWears = true;
                bHers |= Worn->GetSkeletalMeshAsset()->GetPathName().Contains(TEXT("/Female/"));
            }
        if (bWears) K.Woman = bHers ? 1 : 0;
        return bHers;
    };
    // The farthest first, and of those a woman for a woman; eight are looked for, and the place itself only when somebody can come. Who is a few dots high himself is not missed.
    const bool bDots = Fov > 50.f && !PalmCity::Now(World).bFilmed;
    struct FMay { FKnown* Man; double Far; bool bSame; };
    TArray<FMay, TInlineAllocator<48>> May;
    for (FKnown& K : GKnown)
    {
        const APalmPed* const Ped = K.Ped.Get();
        if (!Ped || (K.Role != EPalmRole::Resident && K.Role != EPalmRole::Beachgoer) || !Ped->MayAsk()) continue;
        const double Far = FVector::Dist2D(Ped->GetActorLocation(), Eye);
        if (Far < Away || FVector::DistSquared2D(Ped->GetActorLocation(), Ground) < FMath::Square(1500.)) continue;
        const bool bSame = Woman(K, *Ped) == bWoman;
        if (bSame || bAny) May.Add({&K, Far, bSame});
    }
    May.Sort([](const FMay& One, const FMay& Other) { return One.bSame != Other.bSame ? One.bSame : One.Far > Other.Far; });
    FKnown* Who = nullptr;
    for (int32 I = 0; I < FMath::Min(8, May.Num()) && !Who; ++I)
        if ((bDots && May[I].Far > kDots) || !Sees(PC, May[I].Man->Ped->GetActorLocation())) Who = May[I].Man;
    if (!Who) return nullptr;
    APalmPed* const Ped = Who->Ped.Get();
    const FVector Place = PalmAction::Floor(World, Ground, 94.f, Ped), Middle = PalmAction::Floor(World, Home, 94.f, Ped);
    if (FMath::Abs(Place.Z - 94. - Ground.Z) > 60. || FMath::Abs(Middle.Z - Place.Z) > 150. || World->OverlapBlockingTestByChannel(Place, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, 88.f), FCollisionQueryParams(SCENE_QUERY_STAT(PalmBeachWalkPlace), false, Ped))) return nullptr;
    Who->Home = Middle;
    Who->Last = Who->Prev = Place;
    Who->Along = Way;
    Who->Extent = float(Extent);
    Who->Kind = bSand ? Sand : kStrollKind;
    Who->Came = World->GetTimeSeconds();
    if (bSand) Who->bOffSand = false;
    Ped->Resettle(Middle, Way);
    Ped->SetActorLocation(Place, false, nullptr, ETeleportType::TeleportPhysics);
    ++GMoved;
    GLastMove = World->GetTimeSeconds();
    return Ped;
}

FVector PalmBeachWalk::Going(const APawn& Him)
{
    const APalmVehicle* const Car = Cast<APalmVehicle>(&Him);
    return Car ? Car->GetActorForwardVector() * Car->GetSignedSpeed() : Him.GetVelocity();
}

bool PalmBeachWalk::View(const APlayerController& PC, FVector& OutAt, FRotator& OutWay, float& OutFov)
{
    const APlayerCameraManager* const Lens = PC.PlayerCameraManager;
    if (!Lens) return false;
    const ACameraActor* const Films = Lens->BlendTimeToGo <= 0.f ? Cast<ACameraActor>(PC.GetViewTarget()) : nullptr;
    if (const UCameraComponent* const Camera = Films ? Films->GetCameraComponent() : nullptr)
    {
        OutAt = Camera->GetComponentLocation();
        OutWay = Camera->GetComponentRotation();
        OutFov = Camera->FieldOfView;
        return true;
    }
    OutAt = Lens->GetCameraLocation();
    OutWay = Lens->GetCameraRotation();
    OutFov = Lens->GetFOVAngle();
    return true;
}

bool PalmBeachWalk::FCutWatch::Jumps(const APlayerController& PC, double DeltaSeconds)
{
    FVector Eye;
    FRotator Looks;
    float Fov = 80.f;
    if (!View(PC, Eye, Looks, Fov)) return false;
    // More than a camera that rides along or swings round does in one frame, be it a long one.
    const APawn* const Him = PC.GetPawn();
    const double Moves = 250. + (1500. + (Him ? 2. * Going(*Him).Size() : 0.)) * DeltaSeconds, Turns = FMath::DegreesToRadians(FMath::Min(20. + 400. * DeltaSeconds, 90.));
    const FVector Ahead = Looks.Vector();
    const bool bFilms = PC.PlayerCameraManager->BlendTimeToGo <= 0.f && Cast<ACameraActor>(PC.GetViewTarget());
    const bool bJumps = bKnown && bFilms && (FVector::DistSquared(Eye, At) > FMath::Square(Moves) || FVector::DotProduct(Ahead, Way) < FMath::Cos(Turns));
    At = Eye;
    Way = Ahead;
    bKnown = true;
    return bJumps;
}

void PalmBeachWalk::FillAgain() { GWalkCue.bAgain = true; }

bool PalmBeachWalk::InFront(const UWorld* World, const FVector& Ground)
{
    const APlayerController* const PC = World ? World->GetFirstPlayerController() : nullptr;
    const APawn* const Him = PC ? PC->GetPawn() : nullptr;
    if (!GActive || !Him || CVarWalkFront.GetValueOnGameThread() == 0) return true;
    FVector Eye;
    FRotator Looks;
    float Fov = 80.f;
    const bool bLens = View(*PC, Eye, Looks, Fov);
    return IsOpen(World, Lookout(Him->GetActorLocation(), Eye, bLens), Ground + FVector(0., 0., 170.));
}

bool PalmBeachWalk::InSight(const UWorld* World, const FVector& Body)
{
    const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
    return PC && Sees(PC, Body);
}

float PalmBeachWalk::Extent(const FVector& Home, float Own)
{
    if (!GActive) return Own;
    for (const FKnown& K : GKnown)
        if (K.Home == Home) return K.Extent;
    if (!GStrolls) return Own;
    for (const FAssign& A : GAssign)
        if (A.bStroll && FVector::DistSquared2D(A.P, Home) < FMath::Square(80.)) return A.Extent;
    return Own;
}

void PalmBeachWalk::RosterEnded(UWorld* World, int32 Total)
{
    if (GRosterEnded) return;
    GRosterEnded = true;
    GPrefetch.Reset();
    int32 ByRole[8] = {};
    int32 ByKind[kKinds + 1] = {};
    int32 OnLongWays = 0;
    for (const FKnown& K : GKnown)
    {
        ++ByRole[FMath::Clamp(int32(K.Role), 0, 7)];
        if (K.Kind == kStrollKind) ++OnLongWays; else ++ByKind[K.Kind < 0 ? kKinds : FMath::Clamp(K.Kind, 0, kKinds - 1)];
    }

    int32 Pairs = 0, Cross = 0;
    for (int32 A = 0; A < GKnown.Num(); ++A)
        for (int32 B = A + 1; B < GKnown.Num(); ++B)
        {
            const FKnown& X = GKnown[A];
            const FKnown& Y = GKnown[B];
            ++Pairs;
            const double Apart = SegmentsApart2D(X.Home - X.Along * X.Extent, X.Home + X.Along * X.Extent, Y.Home - Y.Along * Y.Extent, Y.Home + Y.Along * Y.Extent);
            if (Apart >= 70.) continue;
            ++Cross;
            UE_LOG(LogTemp, Warning, TEXT("PALM_WALK ways_cross a=%d (%s kind %d row %d) b=%d (%s kind %d row %d) apart_cm=%.0f"),
                X.I, RoleName(X.Role), X.Kind, X.Row, Y.I, RoleName(Y.Role), Y.Kind, Y.Row, Apart);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK roster made=%d asked=%d of=%d not_made=%d plan=%d residents=%d terrace=%d beach=%d vendors=%d lifeguards=%d musicians=%d officers=%d swat=%d rows: start_row=%d long_way=%d strip_stand=%d terrace_place=%d beach_place=%d board=%d dune=%d junction=%d ways_checked_pairs=%d WAYS_THAT_CROSS=%d t=%.2f picture_cover=%.2f"),
        GKnown.Num(), GCount + GPolice, Total, GNotMade, GPlan, ByRole[int32(EPalmRole::Resident)], ByRole[int32(EPalmRole::Waiter)], ByRole[int32(EPalmRole::Beachgoer)], ByRole[int32(EPalmRole::Vendor)],
        ByRole[int32(EPalmRole::Lifeguard)], ByRole[int32(EPalmRole::Musician)], ByRole[int32(EPalmRole::Officer)], ByRole[int32(EPalmRole::Swat)],
        ByKind[kKinds], OnLongWays, ByKind[2], ByKind[13], ByKind[4], ByKind[7], ByKind[12], ByKind[15], Pairs, Cross, World ? World->GetTimeSeconds() : 0.f, World ? UPalmMapStage::Cover(World) : 0.f);
}

void PalmBeachWalk::PlacePickups(UWorld* World)
{
    if (!World) return;

    const FPalmMapRecord& Map = PalmMap::Of(World);
    struct FPick { const TCHAR* Type; FVector P; };
    TArray<FPick, TInlineAllocator<8>> Places;
    Places.Add(FPick{TEXT("medkit"), Map.Clinic + FVector(0., 300., 0.)});
    Places.Add(FPick{TEXT("vest"), Map.Police + FVector(0., -300., 0.)});
    const TCHAR* Types[] = {TEXT("cash"), TEXT("ammo"), TEXT("ammo"), TEXT("cash"), TEXT("medkit"), TEXT("cash")};
    const int32 Stands[] = {1, 6, 13, 20, 29, 40};
    TArray<int32> List;
    for (int32 J = 0; J < UE_ARRAY_COUNT(Marks); ++J)
        if (Marks[J].Kind == 2) List.Add(J);
    for (int32 K = 0; K < UE_ARRAY_COUNT(Stands) && List.Num(); ++K)
    {
        const FMark& M = Marks[List[Stands[K] % List.Num()]];
        Places.Add(FPick{Types[K], FVector(M.X, M.Y, M.Z)});
    }
    int32 Made = 0;
    for (const FPick& Entry : Places)
        if (APalmPickup* Pickup = World->SpawnActor<APalmPickup>(PalmAction::Floor(World, Entry.P, 58.f), FRotator::ZeroRotator))
        {
            Pickup->SetItem(FName(Entry.Type));
            ++Made;
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_WALK pickups made=%d of=%d (first-aid kit by the place a death ends, vest by the place an arrest ends, six on stands of the strip)"), Made, Places.Num());
}

void PalmBeachWalk::Tick(UWorld* World, const TArray<TObjectPtr<APalmPed>>& People, const AGulfCharacter* Hero, float DeltaSeconds)
{
    if (!GActive || !World) return;
    KeepRingOff();
    static const IConsoleVariable* const React = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.React"));      // with it they get out of the way of every car, not only his
    if (CVarWalkMakeWay.GetValueOnGameThread() != 0 && !(React && React->GetInt() != 0)) MakeWay(World);
    if (GRosterEnded && UPalmMapStage::Cover(World) < 1.f) MeasureWays(World, Hero, World->GetTimeSeconds());
    if (CVarWalkFollow.GetValueOnGameThread() != 0) { Follow(World); Cue(World, DeltaSeconds); }
    const float Every = CVarWalkCensus.GetValueOnGameThread();
    if (Every <= 0.f) return;
    for (FKnown& K : GKnown)
        if (const APalmPed* Ped = K.Ped.Get())
        {
            const FVector At = Ped->GetActorLocation();
            K.Travel += float(FVector::Dist2D(At, K.Prev));
            K.Prev = At;
        }
    const double Now = World->GetTimeSeconds();
    if (GNextCensus < 0.) GNextCensus = Now + Every;
    if (Now < GNextCensus) return;
    GNextCensus += Every;
    if (GNextCensus < Now) GNextCensus = Now + Every;
    Census(World, People, Hero);
}
