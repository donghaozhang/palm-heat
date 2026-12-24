#include "PalmTraffic.h"
#include "PalmCarPaint.h"
#include "PalmCityState.h"
#include "PalmDrivers.h"
#include "PalmVehicle.h"
#include "PalmPed.h"
#include "GulfCharacter.h"
#include "Algo/MinElement.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

THIRD_PARTY_INCLUDES_START
#include "ph/TrafficJunctions.h"
THIRD_PARTY_INCLUDES_END
#include "PHConv.h"

#include "PalmHotelLobby.h"
#include "PalmLightPlan.h"
#include "PalmMapBeachTraffic.h"

#include "PalmMap.h"
#include "PalmMapBeachCar.h"
#include "PalmRoster.h"
#include "PalmTemper.h"
#include "PalmVehicleCabin.h"

namespace pt = ph::traffic;

namespace
{
int32 GPalmTraffic = 0;
FAutoConsoleVariableRef CVarPalmTraffic(TEXT("palm.Traffic"), GPalmTraffic,
    TEXT("Traffic that keeps driving. 0 = the traffic cars are steered as before (corner to corner, a stop for anything ahead). ")
    TEXT("1 = the same corner driver, repaired: he keeps to his lane line, an oncoming car in the other lane is not an obstacle, a car ")
    TEXT("blocked longer than 6 s by a standing car backs up and steers round. 2 = the lane driver of the Unity game: curves through ")
    TEXT("junctions, turns taken in order, a gap to the car in front, a stop for people, the horn, a way round a car nobody will move. ")
    TEXT("Start switch -PalmTraffic=, environment PALM_TRAFFIC."));
int32 GPalmTrafficRoam = 0;
FAutoConsoleVariableRef CVarPalmTrafficRoam(TEXT("palm.Traffic.Roam"), GPalmTrafficRoam,
    TEXT("With palm.Traffic 2: 0 = every traffic car keeps the circuit it has today (the four corners of its route). ")
    TEXT("1 = at every junction a car takes any lane that leaves it, as in the Unity game."));
int32 GPalmTrafficSeed = 1977;
FAutoConsoleVariableRef CVarPalmTrafficSeed(TEXT("palm.Traffic.Seed"), GPalmTrafficSeed,
    TEXT("With palm.Traffic 1 or 2: the seed of the drivers' random numbers (a stream per car, made from this number and the car's place in the fleet). Read when a car is taken over."));
int32 GPalmTrafficLog = 0;
FAutoConsoleVariableRef CVarPalmTrafficLog(TEXT("palm.Traffic.Log"), GPalmTrafficLog,
    TEXT("With palm.Traffic 1 or 2: 0 = one PALM_TRAFFIC line every 20 s (and one for every car that is put back on its circuit). 1 = also a line for every horn, way round, backing out, lost lane and a line per car with every summary."));
int32 GPalmTrafficHorn = 1;
FAutoConsoleVariableRef CVarPalmTrafficHorn(TEXT("palm.Traffic.Horn"), GPalmTrafficHorn,
    TEXT("With palm.Traffic 2, and with palm.Traffic 1 and palm.Traffic.Turns 2 (the horn at the player who stands in the way): 1 = a driver's horn is heard within 90 m of the camera (louder when near). 0 = no sound."));
int32 GPalmTrafficValve = 1;
FAutoConsoleVariableRef CVarPalmTrafficValve(TEXT("palm.Traffic.Valve"), GPalmTrafficValve,
    TEXT("With palm.Traffic 1 or 2: 1 = a traffic car that has stood for 45 s, more than 30 m from the player and out of view, is put back on a free lane of its circuit (the same car). 0 = never."));
int32 GPalmTrafficBus = 0;
FAutoConsoleVariableRef CVarPalmTrafficBus(TEXT("palm.Traffic.Bus"), GPalmTrafficBus,
    TEXT("With palm.Traffic 2, the long bus: 0 = it stands at the kerb of Collins Avenue (the lane driver swings a 10.6 m bus's nose over the stop line ")
    TEXT("of the oncoming lane on a right turn: the staged take failed). 1 = the corner driver of palm.Traffic 1 drives it among the lane-driven cars. ")
    TEXT("2 = the lane driver drives it, heavy and long as in the Unity game."));
int32 GPalmTrafficTurns = 2;
FAutoConsoleVariableRef CVarPalmTrafficTurns(TEXT("palm.Traffic.Turns"), GPalmTrafficTurns,
    TEXT("With palm.Traffic 1, the corner driver's manners at a junction. 0 = nobody gives way (as before). 1 = he does not drive into a junction while ANY other car moves through it, ")
    TEXT("and of two cars that come to it together the nearer goes first (states 0 and 1 of the track). 2 = by way (state 2): he waits only for a car whose way meets his (straight across, or into the ")
    TEXT("same lane); he does not drive into a junction while a traffic car stands in the lane he would leave by; he stops for a person over the whole width of his body; he goes round ")
    TEXT("only a car that nobody drives, looking along both sides of his own body. 3 = 2 and room for the car in front (TRIED, NOT THE DEFAULT): behind a car that waits for something that will not move by itself, ")
    TEXT("the next car stays 6.5 m back and backs up if it stands closer, so that the first can back up and go round; after three tries at one place he waits half a minute. ")
    TEXT("File value Turns, start switch -PalmTrafficTurns=, environment PALM_TRAFFIC_TURNS."));
int32 GPalmTrafficLook = 0;
FAutoConsoleVariableRef CVarPalmTrafficLook(TEXT("palm.Traffic.Look"), GPalmTrafficLook,
    TEXT("With palm.Traffic 1, what the corner driver sees ahead. 0 = one ball of 32 cm swept 3.4 m along the nose at the height of the car's own middle (states 0 to 3: ")
    TEXT("the bus and the trucks, whose middle is 145 cm above the road, look over a low car and push it). 1 = state 4: the ball is an upright pill from 28 cm above the road ")
    TEXT("to the top of that ball, and every car is looked for by plain geometry, whatever its height, in the strip the body will cover over the next 3.5 m at the ")
    TEXT("present angle of the front wheels (colliding box against colliding box + 8 cm). 2 = 1 and every person in that strip (the drawn body + 12 cm); he passes a walker who ")
    TEXT("stays at the edge of his way after 4 s at walking pace and backs off from a walker who walks into his nose (tried, not the default). ")
    TEXT("File value Look, start switch -PalmTrafficLook=, environment PALM_TRAFFIC_LOOK."));
float GPalmTrafficEntry = 1.5f;
FAutoConsoleVariableRef CVarPalmTrafficEntry(TEXT("palm.Traffic.Entry"), GPalmTrafficEntry,
    TEXT("With palm.Traffic 1: how far before a corner of his circuit the corner driver turns in, as a factor on today's distance (1.28 wheelbases, 265 to 620 cm). ")
    TEXT("At 1 he ends a right turn up to two metres left of his line, in the oncoming lane; he also comes to the corner at half pace."));
int32 GPalmTrafficCount = 8;
FAutoConsoleVariableRef CVarPalmTrafficCount(TEXT("palm.Traffic.Count"), GPalmTrafficCount,
    TEXT("With palm.Traffic 1 or 2: how many cars drive. 8 = the fleet's eight and nobody else (as before). Above 8 the port makes the others when the session starts, ")
    TEXT("hidden, and puts each on a lane of its own circuit where the player does not look, one every quarter second (the Unity game drives 28). Read when the session starts. ")
    TEXT("File value Count, start switch -PalmTrafficCount=, environment PALM_TRAFFIC_COUNT."));
float GPalmTrafficHeavyShare = .15f;
FAutoConsoleVariableRef CVarPalmTrafficHeavyShare(TEXT("palm.Traffic.HeavyShare"), GPalmTrafficHeavyShare,
    TEXT("With palm.Traffic.Count above 8: the share of trucks (and the bus) among the driving cars, 0 to 0.4 (the Unity game's 0.15). They keep to Bay Road and Collins Avenue. Read when the session starts."));

int32 GPalmTrafficLights = 1;
FAutoConsoleVariableRef CVarPalmTrafficLights(TEXT("palm.Traffic.Lights"), GPalmTrafficLights,
    TEXT("On the Beach City map: 1 = the drivers stop for the red lights of the four crossings that have them (palm.Traffic 1). 0 = nobody minds them, first come, first served. ")
    TEXT("With this and palm.Traffic.Through 0 the traffic drives as before."));
int32 GPalmTrafficRest = 1;
FAutoConsoleVariableRef CVarPalmTrafficRest(TEXT("palm.Traffic.Rest"), GPalmTrafficRest,
    TEXT("1 = a driver more than 90 m from the camera and the player looks about every other frame, while there are more than 40 of them a second. 0 = every frame."));
int32 GPalmTrafficLawRoom = 1;
FAutoConsoleVariableRef CVarPalmTrafficLawRoom(TEXT("palm.Traffic.LawRoom"), GPalmTrafficLawRoom,
    TEXT("1 = a car of the traffic with a police car on a call nose to nose before it stands still, and if that one cannot get on it backs, and so do those behind it. 0 = it goes about its way, as before."));
int32 GPalmTrafficNight = 34;
FAutoConsoleVariableRef CVarPalmTrafficNight(TEXT("palm.Traffic.Night"), GPalmTrafficNight,
    TEXT("After dark on the Beach City map: so many of the traffic's cars are to be within 160 m of the player. Those far off and out of his sight go on nearer to him, out of his sight, too; there are no more cars than before. 0 = as they come."));
int32 GPalmTrafficDay = 24;
FAutoConsoleVariableRef CVarPalmTrafficDay(TEXT("palm.Traffic.Day"), GPalmTrafficDay,
    TEXT("What palm.Traffic.Night is after dark, by day and in the evening. And if hardly a car is to be seen in the picture, some more are sent into it. 0 = as they come."));
int32 GPalmTrafficSiren = 1;
FAutoConsoleVariableRef CVarPalmTrafficSiren(TEXT("palm.Traffic.Siren"), GPalmTrafficSiren,
    TEXT("1 = with a police car on a call behind them or coming at them the drivers keep to the right edge of their lane, and slow down for one that wants to pass. 0 = they take no notice, as before."));
int32 GPalmTrafficEdge = 1;
FAutoConsoleVariableRef CVarPalmTrafficEdge(TEXT("palm.Traffic.Edge"), GPalmTrafficEdge,
    TEXT("1 = who stands behind a car that is only a hand's breadth in his way creeps past it after four seconds. 0 = he stands there until it drives on, as before."));
int32 GPalmTrafficTemper = 1;
FAutoConsoleVariableRef CVarPalmTrafficTemper(TEXT("palm.Traffic.Temper"), GPalmTrafficTemper,
    TEXT("1 = the drivers differ: some are slow off the mark and keep their distance, some are in a hurry and quick with the horn. 0 = all alike."));

bool GPalmBeachPump = false;

float GPalmTrafficStruckHold = 2.f;
FAutoConsoleVariableRef CVarPalmTrafficStruckHold(TEXT("palm.Map.Traffic.StruckHold"), GPalmTrafficStruckHold,
    TEXT("BEACH TR5, on a map whose record has bTrafficStruck: seconds a car of the traffic stands on the car track's hand brake after a blow of 20 km/h and more (default 2; it stays held while a driven car still presses on it). ")
    TEXT("Then its driver goes on: forward if his way is free, else he backs up and goes round by the traffic's own rule. 0 = build 50 (the struck car is not held)."));
int32 GPalmTrafficStruckFoot = 1;
FAutoConsoleVariableRef CVarPalmTrafficStruckFoot(TEXT("palm.Map.Traffic.StruckFoot"), GPalmTrafficStruckFoot,
    TEXT("BEACH TR5: 1 (default) = while a struck car of the traffic is held and still rolls, its driver also stands on the foot brake (the road model's own service brake, as this port's Hold does; full pedal against the motion, none under 0.5 km/h). ")
    TEXT("0 = the car track's hand brake alone (measured: it cannot stop a car that is shoved from behind)."));
const float PalmTrafficStruckKmh = 20.f;

int32 GPalmTrafficStruckLetGo = 1;
FAutoConsoleVariableRef CVarPalmTrafficStruckLetGo(TEXT("palm.Map.Traffic.StruckLetGo"), GPalmTrafficStruckLetGo,
    TEXT("BEACH TR6: 1 (default) = a struck car of the traffic is held for palm.Map.Traffic.StruckHold seconds after the blow WHATEVER PUSHES, then its driver has the car again: forward if his way is free; ")
    TEXT("if a car stands before him he backs up and goes round it by the traffic's own rule, with a berth (palm.Map.Traffic.StruckBerth), and stands on his foot brake while that car pushes him backwards. ")
    TEXT("0 = build 51: the hold lasts while a driven car presses on it, and the way round is the traffic's own to the letter."));
float GPalmTrafficStruckBerth = 30.f;
FAutoConsoleVariableRef CVarPalmTrafficStruckBerth(TEXT("palm.Map.Traffic.StruckBerth"), GPalmTrafficStruckBerth,
    TEXT("BEACH TR6: centimetres a struck car of the traffic keeps between its body's way and the car it goes round after its blow (default 30; the traffic's own rule: 8, and none for an oncoming car beside its nose)."));

float GroundDistSq(ph::Vec3 P, ph::Vec3 A, ph::Vec3 B)
{
    const float Abx = B.x - A.x, Abz = B.z - A.z;
    const float LenSq = Abx * Abx + Abz * Abz;
    const float S = LenSq > 1.e-6f ? ph::Clamp01(((P.x - A.x) * Abx + (P.z - A.z) * Abz) / LenSq) : 0.f;
    const float Dx = A.x + Abx * S - P.x, Dz = A.z + Abz * S - P.z;
    return Dx * Dx + Dz * Dz;
}

const TCHAR* WhyText(pt::Why Value)
{
    static const TCHAR* const Names[] = { TEXT("None"), TEXT("Junction"), TEXT("JunctionRed"), TEXT("JunctionCrossing"), TEXT("Car"), TEXT("GivingWay"),
        TEXT("VehicleNotMine"), TEXT("Body"), TEXT("Person"), TEXT("PersonNear"), TEXT("EasingOver"), TEXT("PushingPast"), TEXT("PlayerAtDoor") };
    const int32 Index = int32(Value);
    return Index >= 0 && Index < UE_ARRAY_COUNT(Names) ? Names[Index] : TEXT("?");
}

bool PalmTrafficSeen(const UWorld& World, const FVector& Point, double Radius)
{
    const APlayerController* Player = World.GetFirstPlayerController();
    if (!Player || !Player->PlayerCameraManager) return false;
    const FVector To = Point + FVector(0., 0., 100.) - Player->PlayerCameraManager->GetCameraLocation();
    const double Away = To.Size();
    if (Away > 32000.) return false;
    if (Away <= Radius) return true;

    if (PalmBeachTraffic::Active() && PalmBeachTraffic::Hidden(World, Player->PlayerCameraManager->GetCameraLocation(), Point)) return false;

    const double Half = FMath::DegreesToRadians(double(Player->PlayerCameraManager->GetFOVAngle()) * .5 + 4.) + FMath::Asin(Radius / Away);
    return FVector::DotProduct(To, Player->PlayerCameraManager->GetCameraRotation().Vector()) / Away > FMath::Cos(FMath::Min(Half, double(UE_PI)));
}
}

struct FPalmTrafficCar
{
    uint32 Id = 0;
    FString Name, Display;
    int32 CarIndex = INDEX_NONE;

    bool bTaken = false;
    ph::NetRandom Rng{ 0 };
    uint64 Frame = 0;
    float Elapsed = 0.f, Now = 0.f;
    double LastWorldTime = -1.e9;
    bool bCircuit = false;
    uint64 OnCircuit = 0;
    uint8 Hops[ph::map::LaneCount] = {};

    int32 Phase = 0;
    float BlockedFor = 0.f, PhaseUntil = 0.f, RoundLeft = 0.f, NextTry = 0.f, Aside = 0.f;
    uint32 BlockedBy = 0;
    bool bRegain = false;
    float WorstLeft = 0.f, WorstRight = 0.f;
    int32 WayJunction = INDEX_NONE;
    FVector2D WayIn = FVector2D::ZeroVector, WayOut = FVector2D::ZeroVector;
    int32 Waits = 0, NoRoom = 0;
    int32 Looks = 0, WideLooks = 0;
    bool bSaw = false;
    float WalkerWait = 0.f, PassUntil = 0.f;
    int32 Passes = 0, BackOffs = 0;
    float NoseWait = 0.f;
    bool bWaiting = false;
    bool bHeld = false;             // by a red light
    float EdgeWait = 0.f, EdgeUntil = 0.f;      // seconds he has kept his distance to something that is not before his nose; so long he creeps past it
    float LeftWait = 0.f;           // seconds he has waited at a crossing for a gap to turn left
    int32 LightAhead = INDEX_NONE, OverRed = 0;
    float LineAhead = 0.f;          // cm from his nose to the line there
    float LawWait = 0.f, NextLaw = 0.f;     // seconds a police car on a call has stood nose to nose with him; when he next makes room for it
    FPalmTemper Mood;               // who drives it
    int32 MoodFor = INDEX_NONE;     // palm.Traffic.Temper when that was asked
    float NagWait = 0.f;            // seconds the one before him has slept
    float SleepsUntil = 0.f;        // the light is green, and he has not noticed yet
    float SirenUntil = 0.f, SirenAside = 0.f;       // so long he keeps to the right for a police car, and by so many cm
    bool bSirenBehind = false;
    float LawFor = 0.f;             // seconds he has had one before him
    int32 LawBacks = 0;
    double LeavesKerb = -1.;        // so long he signals to the left: he pulls out again
    float Owed = 0.f;               // seconds he has not looked about for
    float HornWait = 0.f, NextHorn = 0.f;
    int32 HornsThisStand = 0;

    float WantsRoomUntil = 0.f;
    bool bForHim = false;           // so that the player's car before it can back
    bool bKeepsRoom = false, bStraightBack = false;
    int32 RoomKept = 0, RoomMade = 0, Tries = 0;
    FVector TryAt = FVector::ZeroVector;

    TUniquePtr<pt::DriverState> Driver;
    double LastLaneTime = -1.e9;
    float RouteOffset = 0.f, NextLook = 0.f, PrevNextRelocalize = 0.f;
    bool bHeavySecond = false;
    int32 PlacedLane = INDEX_NONE;
    float PlacedAlong = 0.f;

    FVector StartAt = FVector::ZeroVector, At = FVector::ZeroVector;
    float Kmh = 0.f, Metres = 0.f, Still = 0.f, NextValve = 0.f, StandLogged = 0.f, LeadM = 999.f, PersonM = 999.f, AsideTarget = 0.f;
    double LastLapAt = -1.e9;
    int32 Laps = 0, Honks = 0, Rounds = 0, Backs = 0, LanesFound = 0, Resumed = 0, Granted = 0, Replaced = 0, Lane = INDEX_NONE, Holding = INDEX_NONE;
    uint32 Lead = 0;
    const TCHAR* Why = TEXT("None");
    bool bFar = false, bHorn = false, bRound = false, bReversing = false;
    bool bStands = false;

    bool bExtra = false;
    static APalmVehicle* MakeCar(UWorld& World, FPalmTrafficState& T, const TCHAR* Id, float South, float North, float West, float East, int32 Slot);
    static bool PutOnLane(APalmVehicle& V, FPalmTrafficCar& Me, FPalmTrafficState& T, UWorld& World, float AwayM, int32& OutLane, FVector& OutPlace, float& OutPlayerM);
    static void Fill(UWorld& World, FPalmTrafficState& T);
    static void Show(APalmVehicle& V);

    static bool PutOnLaneBeach(APalmVehicle& V, FPalmTrafficCar& Me, FPalmTrafficState& T, UWorld& World, float AwayM, int32& OutLane, FVector& OutPlace, float& OutPlayerM, float WithinM = 0.f, const FVector* Toward = nullptr);
    static void BeachPump(UWorld& World, FPalmTrafficState& T);

    int32 Round = INDEX_NONE;       // which way round a block it drives, if it is one of the cars that go with the player
    static void SetRound(APalmVehicle& V, int32 Which);
    static TArray<float> TooMany(const UWorld& World, const FPalmTrafficState& T, int32 Coming);
    static void Follow(UWorld& World, FPalmTrafficState& T);
    static void Gather(UWorld& World, FPalmTrafficState& T);

    TArray<FVector> StruckRoute;
    double StruckSeen = -1.e9;
    double StruckAt = -1., StruckUntil = -1., StruckFreeAt = -1.;
    FVector StruckPlace = FVector::ZeroVector;
    int32 StruckBlows = 0, StruckSaid = 0;
    static void Struck(UWorld& World, FPalmTrafficState& T);

    float StruckStraightUntil = 0.f;

};

struct FPalmTrafficState
{
    struct FCar { TSharedPtr<FPalmTrafficCar> Port; pt::OtherCar Car; TWeakObjectPtr<APalmVehicle> Vehicle; };
    struct FOther { pt::ForeignBody Body; pt::Box Bounds; };
    struct FPerson { ph::EntityId Id = ph::kNoEntity; pt::Box Bounds; bool bLying = false; bool bHero = false; bool bStill = false; const ACharacter* Who = nullptr; };

    TArray<FCar> Cars;
    TArray<FOther> Foreign;
    TArray<FPerson> People;
    TArray<const APalmVehicle*, TInlineAllocator<4>> Law;       // police cars on a call, of this frame
    pt::PlayerInfo Player;

    pt::JunctionState Junctions[ph::map::JunctionCount];
    pt::LyingTable Lying;

    TArray<TWeakPtr<FPalmTrafficCar>> ById;
    TArray<TWeakPtr<FPalmTrafficCar>> Driven;
    uint32 NextId = 0;

    uint64 Frame = MAX_uint64;
    double Clock = 0., FrameBase = 0.;
    double WorldTime = 0.;
    FVector Eye = FVector::ZeroVector;      // the camera
    int32 Rested = 0;
    double NextSummary = 20.;
    uint64 FrameCycles = 0, CostSum = 0, CostMax = 0;
    int32 CostFrames = 0, Replaced = 0;
    FString Source = TEXT("code");

    bool bFilled = false;
    TArray<TWeakObjectPtr<APalmVehicle>> Asleep;
    double NextWake = 0.;
    int32 Wanted = 8, Made = 0, Woken = 0, WakeTries = 0;

    double NextMove = 0., LastMove = 0.;
    int32 Moved = 0, MoveFrom = 0, NotNow = INDEX_NONE;
    double NextGather = 0.;
    int32 Gathered = 0, GatherFrom = 0, NearHim = 0, InPicture = 0, Yielded = 0;

    FPalmTrafficCar* Find(ph::EntityId Id) const
    {
        const int32 Index = int32(Id) - 1;
        return ById.IsValidIndex(Index) ? ById[Index].Pin().Get() : nullptr;
    }

    bool Alive(ph::EntityId Id) const
    {
        const FPalmTrafficCar* Port = Find(Id);
        return Port && Port->Driver.IsValid() && Port->Driver->enabled && WorldTime - Port->LastLaneTime < 2.;
    }
};

struct FPalmTrafficWorld
{
    FPalmTrafficState& T;
    FPalmTrafficCar& Me;
    const pt::SelfCar& Self;
    UWorld& World;
    const AActor* Body;
    float Now;

    float Value() { return float(Me.Rng.NextDouble()); }
    float Range(float A, float B) { return A + (B - A) * Value(); }

    int RangeInt(int A, int B)
    {
        const pt::DriverState& S = *Me.Driver;
        if (GPalmTrafficRoam == 0 && Me.bCircuit && A == 0 && B > 0 && S.tailLane >= 0 && S.tailLane < ph::map::LaneCount)
        {
            const pt::GraphLane& Tail = pt::Lane(S.tailLane);
            int Wide[ph::map::LaneMaxNext] = {};
            int WideCount = 0;
            for (int I = 0; I < Tail.nextCount && I < ph::map::LaneMaxNext; I++)
            {
                if (pt::HeavyOk(pt::Lane(Tail.next[static_cast<std::size_t>(I)]))) { Wide[WideCount++] = I; }
            }
            const bool bSecond = S.heavy && Me.bHeavySecond;
            Me.bHeavySecond = S.heavy && !bSecond && WideCount > 0;
            if (bSecond && B == WideCount)
            {
                int Best = 0;
                for (int K = 1; K < WideCount; K++)
                {
                    if (Me.Hops[Tail.next[static_cast<std::size_t>(Wide[K])]] < Me.Hops[Tail.next[static_cast<std::size_t>(Wide[Best])]]) { Best = K; }
                }
                return Best;
            }
            if (!bSecond && B == Tail.nextCount)
            {
                int Best = 0;
                for (int I = 1; I < B; I++)
                {
                    if (Me.Hops[Tail.next[static_cast<std::size_t>(I)]] < Me.Hops[Tail.next[static_cast<std::size_t>(Best)]]) { Best = I; }
                }
                return Best;
            }
        }
        Me.bHeavySecond = false;
        return B > A ? A + Me.Rng.Next(B - A) : A;
    }

    int CarCount() const { return T.Cars.Num(); }
    pt::OtherCar Car(int I) const { return T.Cars[I].Car; }
    bool FindCar(ph::EntityId Id, pt::OtherCar& Out) const
    {
        const FPalmTrafficCar* Port = T.Find(Id);
        if (!Port || !T.Cars.IsValidIndex(Port->CarIndex) || T.Cars[Port->CarIndex].Car.id != Id) { return false; }
        Out = T.Cars[Port->CarIndex].Car;
        return true;
    }
    bool DriverOf(ph::EntityId Id, pt::OtherDriver& Out) const
    {
        if (!T.Alive(Id)) { return false; }
        const FPalmTrafficCar* Port = T.Find(Id);
        Out.leadCar = Port->Driver->leadCar; Out.routeOffset = Port->RouteOffset; Out.instanceId = int(Port->Id);
        return true;
    }

    int ForeignCount() const { return T.Foreign.Num(); }
    pt::ForeignBody Foreign(int I) const { return T.Foreign[I].Body; }
    bool FindForeign(ph::EntityId Id, pt::ForeignBody& Out) const
    {
        for (const FPalmTrafficState::FOther& O : T.Foreign) { if (O.Body.id == Id) { Out = O.Body; return true; } }
        return false;
    }
    int ForeignBoxes(ph::EntityId Id, pt::Box* Out, int Max) const
    {
        for (const FPalmTrafficState::FOther& O : T.Foreign) { if (O.Body.id == Id && Max > 0) { Out[0] = O.Bounds; return 1; } }
        return 0;
    }

    int OverlapVehicles(ph::Vec3 A, ph::Vec3 B, float Radius, pt::VehicleHit* Out, int Max) const
    {
        int Count = 0;
        for (const FPalmTrafficState::FOther& O : T.Foreign)
        {
            const ph::Vec3 Lo = O.Bounds.center - O.Bounds.extents, Hi = O.Bounds.center + O.Bounds.extents;
            bool bHit = false;
            for (int K = 0; K <= 4 && !bHit; K++)
            {
                const ph::Vec3 P = A + (B - A) * (float(K) * .25f);
                const ph::Vec3 Q{ ph::Clamp(P.x, Lo.x, Hi.x), ph::Clamp(P.y, Lo.y, Hi.y), ph::Clamp(P.z, Lo.z, Hi.z) };
                bHit = ph::SqrMagnitude(P - Q) <= Radius * Radius;
            }
            if (!bHit) { continue; }
            if (Count >= Max) { break; }
            pt::VehicleHit& Hit = Out[Count++];
            Hit.body = O.Body.id; Hit.trafficCar = false;
            Hit.closestToStart = { ph::Clamp(A.x, Lo.x, Hi.x), ph::Clamp(A.y, Lo.y, Hi.y), ph::Clamp(A.z, Lo.z, Hi.z) };
        }
        return Count;
    }

    bool Touches(const FPalmTrafficState::FPerson& P, ph::Vec3 A, ph::Vec3 B, float Radius) const
    {
        const float Reach = Radius + ph::Max(P.Bounds.extents.x, P.Bounds.extents.z);
        if (GroundDistSq(P.Bounds.center, A, B) > Reach * Reach) { return false; }
        return ph::Abs(P.Bounds.center.y - (A.y + B.y) * .5f) <= Radius + P.Bounds.extents.y;
    }
    int OverlapPeople(ph::Vec3 A, ph::Vec3 B, float Radius, pt::PersonHit* Out, int Max) const
    {
        int Count = 0;
        for (const FPalmTrafficState::FPerson& P : T.People)
        {
            if (!Touches(P, A, B, Radius)) { continue; }
            if (Count >= Max) { break; }
            pt::PersonHit& Hit = Out[Count++];
            Hit = pt::PersonHit{};
            Hit.collider = P.Id; Hit.lyingKey = P.Id; Hit.bounds = P.Bounds;
            if (P.bLying) { Hit.hasBody = true; Hit.ragdollLayer = true; }
        }
        return Count;
    }
    bool WalkersIn(ph::Vec3 A, ph::Vec3 B, float Radius) const
    {
        for (const FPalmTrafficState::FPerson& P : T.People) { if (!P.bLying && Touches(P, A, B, Radius)) { return true; } }
        return false;
    }

    bool SolidBehind(ph::Vec3 Center, ph::Vec3 HalfExtents, ph::Quat Rotation) const
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficBehind), false, Body);
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic); Objects.AddObjectTypesToQuery(ECC_WorldDynamic); Objects.AddObjectTypesToQuery(ECC_Pawn);
        Objects.AddObjectTypesToQuery(ECC_PhysicsBody); Objects.AddObjectTypesToQuery(ECC_Vehicle); Objects.AddObjectTypesToQuery(ECC_Destructible);
        const FVector Extent(HalfExtents.z * 100., HalfExtents.x * 100., HalfExtents.y * 100.);
        return World.OverlapAnyTestByObjectType(PH::ToUE(Center), PH::ToUE(Rotation).GetNormalized(), Objects, FCollisionShape::MakeBox(Extent), Query);
    }

    bool RequestJunction(int Junction, int FromLane, int ToLane, ph::Vec3)
    {
        if (Junction < 0 || Junction >= ph::map::JunctionCount) { return true; }
        const FPalmTrafficState& State = T;
        const bool bIn = pt::RequestJunction(T.Junctions[Junction], Me.Id, Self.length > 6.5f, FromLane, ToLane, pt::SignalNow::None, Now,
            [&State](ph::EntityId Who) { return State.Alive(Who); });
        if (bIn) { ++Me.Granted; }
        return bIn;
    }
    void ReleaseJunction(int Junction)
    {
        if (Junction >= 0 && Junction < ph::map::JunctionCount) { pt::ReleaseJunction(T.Junctions[Junction], Me.Id); }
    }
    bool ForeignCrossing(int Junction, ph::Vec3 Heading, bool bTurning) const
    {
        const FPalmTrafficState& State = T;
        return pt::ForeignCrossing(Junction, Heading, bTurning, Me.Id, T.Foreign.Num(), [&State](int I) { return State.Foreign[I].Body; });
    }
    bool IsRed(int, ph::Vec3) const { return false; }

    pt::LyingTable& Lying() { return T.Lying; }
    void PassOver(ph::EntityId, float) {}
    pt::PlayerInfo Player() const { return T.Player; }
};

namespace
{

void PalmTrafficFindCircuit(FPalmTrafficCar& Me, const TArray<FVector>& Corners)
{

    if (PalmBeachTraffic::Active()) { Me.OnCircuit = PalmBeachTraffic::CircuitMask(Corners, Me.bCircuit); FMemory::Memzero(Me.Hops, sizeof(Me.Hops)); return; }

    Me.bCircuit = false; Me.OnCircuit = 0;
    const pt::Graph& Graph = pt::Get();
    if (Corners.Num() >= 3)
    {
        for (const pt::GraphLane& L : Graph.lanes)
        {
            const ph::Vec3 Mid = (L.a + L.b) * .5f;
            for (int32 I = 0; I < Corners.Num(); ++I)
            {
                const ph::Vec3 A = PH::UnityPos(Corners[I]), B = PH::UnityPos(Corners[(I + 1) % Corners.Num()]);
                ph::Vec3 Side = B - A; Side.y = 0.f;
                const float Length = ph::Length(Side);
                if (Length < 1.f || ph::Dot(L.dir, Side / Length) < .9f || GroundDistSq(Mid, A, B) > 3.f * 3.f) { continue; }
                Me.OnCircuit |= uint64(1) << L.id;
                break;
            }
        }
    }

    bool bClosed = Me.OnCircuit != 0;
    for (const pt::GraphLane& L : Graph.lanes)
    {
        if (((Me.OnCircuit >> L.id) & 1) == 0) { continue; }
        int32 Next = 0;
        for (int I = 0; I < L.nextCount; I++) { if (((Me.OnCircuit >> L.next[static_cast<std::size_t>(I)]) & 1) != 0) { ++Next; } }
        bClosed = bClosed && Next == 1;
    }
    for (const pt::GraphLane& L : Graph.lanes) { Me.Hops[L.id] = uint8(((Me.OnCircuit >> L.id) & 1) != 0 ? 0 : 200); }
    for (int32 Pass = 0; Pass < ph::map::LaneCount; ++Pass)
    {
        for (const pt::GraphLane& L : Graph.lanes)
        {
            for (int I = 0; I < L.nextCount; I++)
            {
                const uint8 Via = Me.Hops[L.next[static_cast<std::size_t>(I)]];
                if (Via + 1 < Me.Hops[L.id]) { Me.Hops[L.id] = uint8(Via + 1); }
            }
        }
    }
    Me.bCircuit = bClosed;
}
}

bool FPalmTrafficCar::PutOnLane(APalmVehicle& V, FPalmTrafficCar& Me, FPalmTrafficState& T, UWorld& World, float AwayM, int32& OutLane, FVector& OutPlace, float& OutPlayerM)
{

    if (PalmBeachTraffic::Active()) return PutOnLaneBeach(V, Me, T, World, AwayM, OutLane, OutPlace, OutPlayerM);

    const bool bHeavy = V.Dimensions.X > 650.;
    const ph::Vec3 Him = T.Player.exists ? T.Player.position : ph::map::PlayerStart;
    for (int32 Attempt = 0; Attempt < 8; ++Attempt)
    {
        const pt::GraphLane& L = pt::Lane(Me.Rng.Next(ph::map::LaneCount));
        if (L.len < 20.f || (bHeavy && !pt::HeavyOk(L))) continue;
        if (GPalmTrafficRoam == 0 && Me.bCircuit && ((Me.OnCircuit >> L.id) & 1) == 0) continue;
        const float Along = 6.f + float(Me.Rng.NextDouble()) * (FMath::Max(7.f, L.len - 14.f) - 6.f);
        const ph::Vec3 Spot = L.a + L.dir * Along;
        if (ph::Distance(Spot, Him) < AwayM) continue;
        FVector Place = PH::ToUE(Spot);
        if (PalmTrafficSeen(World, Place, 400.)) continue;
        const float ClearM = bHeavy ? 22.f : 16.f;
        bool bClear = true;
        for (const FPalmTrafficState::FCar& Other : T.Cars)
        {
            if (Other.Car.id != Me.Id && Other.Car.active && ph::SqrMagnitude(Other.Car.position - Spot) < ClearM * ClearM) { bClear = false; break; }
        }
        if (!bClear) continue;
        FHitResult Floor;
        Place.Z = (V.Surface(Place, Floor) ? Floor.ImpactPoint.Z : 0.) + V.GroundOffset + 2.;
        const FVector Along3 = PH::DirToUE(L.dir);
        const FRotator Facing(0., Along3.Rotation().Yaw, 0.);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficPlace), false, &V);
        if (World.OverlapBlockingTestByChannel(Place + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(V.Hull->GetUnscaledBoxExtent()), Query)) continue;
        V.SetActorLocationAndRotation(Place, Facing, false, nullptr, ETeleportType::TeleportPhysics);
        V.Road.ResetMotion();
        V.Road.Velocity = Along3 * double(V.TrafficSpeed * .75f);
        V.Speed = V.TrafficSpeed * .75f; V.VerticalSpeed = 0.f; V.Throttle = V.Steering = 0.f;

        for (int32 I = 0; I < V.Route.Num(); ++I)
        {
            const FVector A = V.Route[I], B = V.Route[(I + 1) % V.Route.Num()];
            if (FVector::DotProduct((B - A).GetSafeNormal2D(), Along3) > .9 && FMath::PointDistToSegmentSquared(FVector(Place.X, Place.Y, A.Z), A, B) < 300. * 300.) { V.NextStop = (I + 1) % V.Route.Num(); }
        }
        Me.Phase = 0; Me.BlockedFor = 0.f; Me.Aside = 0.f; Me.RoundLeft = 0.f;
        Me.PlacedLane = L.id; Me.PlacedAlong = Along;
        V.bDeserted = false;
        OutLane = L.id; OutPlace = Place; OutPlayerM = ph::Distance(Spot, Him);
        return true;
    }
    return false;
}

bool FPalmTrafficCar::PutOnLaneBeach(APalmVehicle& V, FPalmTrafficCar& Me, FPalmTrafficState& T, UWorld& World, float AwayM, int32& OutLane, FVector& OutPlace, float& OutPlayerM, float WithinM, const FVector* Toward)
{
    const bool bHeavy = V.Dimensions.X > 650.;
    const ph::Vec3 Him = T.Player.exists ? T.Player.position : PalmBeachTraffic::PlayerStart();
    const int32 Own = GPalmTrafficRoam == 0 && Me.bCircuit ? PalmBeachTraffic::CountOfMask(Me.OnCircuit) : 0;
    for (int32 Attempt = 0; Attempt < 8; ++Attempt)
    {
        const pt::GraphLane& L = PalmBeachTraffic::Lane(Own > 0 ? PalmBeachTraffic::LaneOfMask(Me.OnCircuit, Me.Rng.Next(Own)) : Me.Rng.Next(PalmBeachTraffic::LaneCount()));
        if (L.len < 20.f || L.exit || L.entry || (bHeavy && !PalmBeachTraffic::HeavyOk(L.id))) continue;
        float First = 6.f, Last = FMath::Max(7.f, L.len - 14.f);
        if (WithinM > 0.f)
        {
            const ph::Vec3 ToHim = Him - L.a;
            const float Beside = ToHim.x * L.dir.x + ToHim.z * L.dir.z;
            First = FMath::Max(First, Beside - WithinM);
            Last = FMath::Min(Last, Beside + WithinM);
            if (Last < First) continue;
        }
        const float Along = First + float(Me.Rng.NextDouble()) * (Last - First);
        const ph::Vec3 Spot = L.a + L.dir * Along;
        if (ph::Distance(Spot, Him) < AwayM || (WithinM > 0.f && ph::Distance(Spot, Him) > WithinM)) continue;
        FVector Place = PH::ToUE(Spot);
        if (Toward && FVector::DotProduct(PH::DirToUE(L.dir), (*Toward - Place).GetSafeNormal2D()) < .6) continue;       // it is to come into the picture
        if (PalmTrafficSeen(World, Place, 400.)) continue;
        const float ClearM = bHeavy ? 22.f : 16.f;
        bool bClear = true;
        for (const FPalmTrafficState::FCar& Other : T.Cars)
        {
            if (Other.Car.id != Me.Id && Other.Car.active && ph::SqrMagnitude(Other.Car.position - Spot) < ClearM * ClearM) { bClear = false; break; }
        }
        if (!bClear) continue;
        FHitResult Floor;
        const bool bFloor = V.Surface(Place, Floor);
        if (!PalmBeachTraffic::RoadUnder(bFloor, bFloor ? Floor.ImpactPoint.Z : 0.)) continue;
        Place.Z = Floor.ImpactPoint.Z + V.GroundOffset + 2.;
        const FVector Along3 = PH::DirToUE(L.dir);
        const FRotator Facing(0., Along3.Rotation().Yaw, 0.);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficPlaceBeach), false, &V);
        if (World.OverlapBlockingTestByChannel(Place + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(V.Hull->GetUnscaledBoxExtent()), Query)) continue;
        V.SetActorLocationAndRotation(Place, Facing, false, nullptr, ETeleportType::TeleportPhysics);
        V.Road.ResetMotion();
        V.Road.Velocity = Along3 * double(V.TrafficSpeed * .75f);
        V.Speed = V.TrafficSpeed * .75f; V.VerticalSpeed = 0.f; V.Throttle = V.Steering = 0.f;
        for (int32 I = 0; I < V.Route.Num(); ++I)
        {
            const FVector A = V.Route[I], B = V.Route[(I + 1) % V.Route.Num()];
            if (FVector::DotProduct((B - A).GetSafeNormal2D(), Along3) > .9 && FMath::PointDistToSegmentSquared(FVector(Place.X, Place.Y, A.Z), A, B) < 300. * 300.) { V.NextStop = (I + 1) % V.Route.Num(); }
        }
        Me.Phase = 0; Me.BlockedFor = 0.f; Me.Aside = 0.f; Me.RoundLeft = 0.f;
        Me.PlacedLane = L.id; Me.PlacedAlong = Along;
        V.bDeserted = false;
        OutLane = L.id; OutPlace = Place; OutPlayerM = ph::Distance(Spot, Him);
        return true;
    }
    return false;
}

APalmVehicle* FPalmTrafficCar::MakeCar(UWorld& World, FPalmTrafficState& T, const TCHAR* Id, float South, float North, float West, float East, int32 Slot)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Shelf(32000. + 1400. * double(Slot % 8), 32000. + 1400. * double(Slot / 8), -3000.);
    APalmVehicle* V = World.SpawnActor<APalmVehicle>(APalmVehicle::StaticClass(), Shelf, FRotator::ZeroRotator, Params);
    if (!V) return nullptr;
    V->SetActorHiddenInGame(true);
    V->SetActorEnableCollision(false);
    V->SetActorTickEnabled(false);
    if (!V->Configure(Id)) { V->Destroy(); return nullptr; }
    constexpr float Lane = 163.f;
    V->Route = { FVector(South + Lane, West + Lane, 0.), FVector(North - Lane, West + Lane, 0.), FVector(North - Lane, East - Lane, 0.), FVector(South + Lane, East - Lane, 0.) };
    V->NextStop = 1;
    V->TrafficSpeed = V->Dimensions.X > 650. ? 480.f : 680.f;

    {
        static int32 PacesAsked = -1;
        if (PacesAsked < 0) { PacesAsked = 0; FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficPaces="), PacesAsked); }
        static const float PaceKmh[] = { 26.f, 38.f, 31.f, 44.f, 23.f, 35.f, 41.f, 28.f, 33.f, 45.f, 24.f, 39.f, 29.f, 42.f, 36.f, 22.f };
        if (PacesAsked == 1 && V->Dimensions.X <= 650.) V->TrafficSpeed = PaceKmh[FMath::Abs(Slot) % int32(UE_ARRAY_COUNT(PaceKmh))] / .036f;
    }

    V->TrafficPort = MakeShared<FPalmTrafficCar>();
    FPalmTrafficCar& Port = *V->TrafficPort;
    Port.Id = ++T.NextId;
    Port.Name = V->ModelId; Port.Display = V->DisplayName;
    Port.bExtra = true;
    Port.Rng = ph::NetRandom(GPalmTrafficSeed + 7919 * int32(Port.Id));
    PalmTrafficFindCircuit(Port, V->Route);
    T.ById.Add(V->TrafficPort);
    return V;
}

void FPalmTrafficCar::Show(APalmVehicle& V)
{
    V.SetActorEnableCollision(true);
    V.SetActorHiddenInGame(false);
    V.SetActorTickEnabled(true);
}

void FPalmTrafficCar::Fill(UWorld& World, FPalmTrafficState& T)
{
    int32 Driving = 0, Heavy = 0;
    TMap<FString, int32> Worn;
    FPalmCarPaint Paint;
    const bool bLate = World.GetTimeSeconds() > 10.f;
    for (TActorIterator<APalmVehicle> It(&World); It; ++It)
    {
        if (It->Kind != EPalmVehicleKind::Car || It->Route.IsEmpty()) continue;
        ++Driving; ++Worn.FindOrAdd(It->ModelId);
        if (It->Dimensions.X > 650.) ++Heavy;
        if (!bLate) Paint.Dress(**It);
    }

    int32 TrafficCap = 40;
    { int32 Asked = 0; if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficCap="), Asked)) TrafficCap = FMath::Clamp(Asked, 40, 80); }
    T.Wanted = FMath::Clamp(GPalmTrafficCount, 0, TrafficCap);

    const int32 More = T.Wanted - Driving;
    if (More <= 0 || bLate)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC fill wanted=%d fleet_drives=%d made=0 why=%s"), T.Wanted, Driving, More <= 0 ? TEXT("nobody-asked-for") : TEXT("switched-on-in-mid-play"));
        return;
    }
    const int32 HeavyMore = FMath::Clamp(FMath::CeilToInt(float(T.Wanted) * FMath::Clamp(GPalmTrafficHeavyShare, 0.f, .4f)) - Heavy, 0, More);
    struct FBlock { float South, North, West, East; };

    static const FBlock Civil[] = {
        { -15000.f, 15000.f, -10100.f, 0.f }, { 0.f, 15000.f, -16000.f, -10100.f }, { -15000.f, 0.f, -16000.f, -10100.f }, { 0.f, 19200.f, -10100.f, 0.f },
        { -19200.f, 0.f, -10100.f, 0.f }, { 0.f, 15000.f, -10100.f, 0.f }, { -15000.f, 0.f, -10100.f, 0.f }, { -15000.f, 15000.f, -16000.f, 0.f },
        { 0.f, 15000.f, -16000.f, 0.f }, { -15000.f, 0.f, -16000.f, 0.f }, { 0.f, 19200.f, -16000.f, -10100.f }, { -19200.f, 0.f, -16000.f, -10100.f },
        { -19200.f, 19200.f, -10100.f, 0.f }, { -19200.f, 19200.f, -16000.f, 0.f }, { -15000.f, 15000.f, -16000.f, -10100.f }, { -19200.f, 15000.f, -10100.f, 0.f } };
    static const FBlock Wide[] = { { -19200.f, 19200.f, -16000.f, -10100.f }, { -15000.f, 15000.f, -16000.f, -10100.f }, { 0.f, 19200.f, -16000.f, -10100.f }, { -19200.f, 0.f, -16000.f, -10100.f } };
    static const TCHAR* const CivilIds[] = { TEXT("Palmetto"), TEXT("Meteora"), TEXT("Scythe"), TEXT("ThresherGT"), TEXT("VantaGT"), TEXT("GladesXL"), TEXT("Drover"),
        TEXT("Brisa"), TEXT("Cabana"), TEXT("Vespera"), TEXT("Pico"), TEXT("Packhorse"), TEXT("PalmCab") };
    static const TCHAR* const HeavyIds[] = { TEXT("BoxTruck"), TEXT("GarbageTruck") };
    int32 CivilMade = 0, HeavyMade = 0, Failed = 0;
    FString Models;
    for (int32 I = 0; I < More; ++I)
    {
        const bool bHeavyCar = HeavyMore > 0 && ((I + 1) * HeavyMore) / More > (I * HeavyMore) / More;
        const TCHAR* const* Ids = bHeavyCar ? HeavyIds : CivilIds;
        const int32 IdCount = bHeavyCar ? int32(UE_ARRAY_COUNT(HeavyIds)) : int32(UE_ARRAY_COUNT(CivilIds));
        int32 Best = 0;
        for (int32 K = 1; K < IdCount; ++K)
        {
            // The own body of this one is an open car: everybody would see that nobody drives it.
            if (FCString::Strcmp(Ids[K], TEXT("Cabana")) == 0 && !PalmVehicleCabin::FindPackRow(Ids[K])) continue;
            // The one that lacks most of its share. With equal shares: the one there are fewest of.
            if (float(2 * Worn.FindRef(Ids[K]) + 1) / FPalmCarPaint::Share(Ids[K]) < float(2 * Worn.FindRef(Ids[Best]) + 1) / FPalmCarPaint::Share(Ids[Best])) Best = K;
        }

        static const int32 SouthOrder[] = { 4, 12, 15, 6, 4, 13, 12, 15 };
        static int32 SouthAsked = -1;
        if (SouthAsked < 0) { SouthAsked = 0; FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficSouth="), SouthAsked); }
        const FBlock& B = bHeavyCar ? Wide[HeavyMade % int32(UE_ARRAY_COUNT(Wide))]
            : SouthAsked == 1 ? Civil[SouthOrder[CivilMade % int32(UE_ARRAY_COUNT(SouthOrder))]] : Civil[CivilMade % int32(UE_ARRAY_COUNT(Civil))];

        APalmVehicle* V = MakeCar(World, T, Ids[Best], B.South, B.North, B.West, B.East, I);

        if (V && !bHeavyCar && PalmBeachTraffic::RoundCount() > 0)
        {
            const TArray<float> Over = TooMany(World, T, 1);
            SetRound(*V, int32(Algo::MinElement(Over) - Over.GetData()));
        }
        else if (V && PalmBeachTraffic::Active())
        {
            FString Loop;
            if (PalmBeachTraffic::Circuit(bHeavyCar, bHeavyCar ? HeavyMade : CivilMade, V->Route, Loop))
            {
                V->NextStop = 1;
                PalmTrafficFindCircuit(*V->TrafficPort, V->Route);
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BEACH car=%s number=%u loop=%s corners=%d circuit=%s circuit_lanes=%d"), Ids[Best], V->TrafficPort->Id, *Loop, V->Route.Num(),
                    V->TrafficPort->bCircuit ? TEXT("closed") : TEXT("NOT-CLOSED"), PalmBeachTraffic::CountOfMask(V->TrafficPort->OnCircuit));
            }
        }

        if (!V) { ++Failed; continue; }
        Paint.Dress(*V);
        if (bHeavyCar) ++HeavyMade; else ++CivilMade;
        ++Worn.FindOrAdd(Ids[Best]);
        ++T.Made;
        T.Asleep.Add(V);
        Models += FString::Printf(TEXT("%s%s"), Models.IsEmpty() ? TEXT("") : TEXT(","), Ids[Best]);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC fill wanted=%d fleet_drives=%d made=%d trucks_made=%d failed=%d heavy_share=%.2f models=%s"),
        T.Wanted, Driving, T.Made, HeavyMade, Failed, GPalmTrafficHeavyShare, *Models);
    Paint.Tell();
    PalmCity::Did(TEXT("cars made"), T.Made);
    { int32 South = 0; if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficSouth="), South) && South == 1) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC south=1: the added cars drive the blocks 4, 12, 15, 6, 4, 13, 12, 15 of the list in turn"));
    }
    { int32 Paces = 0; if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficPaces="), Paces) && Paces == 1) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC paces=1: the added cars drive, in the order made, 26 38 31 44 23 35 41 28 33 45 24 39 29 42 36 22 km/h (a truck 17, the fleet's eight 24)"));
    }
}

void FPalmTrafficCar::BeachPump(UWorld& World, FPalmTrafficState& T)
{
    if (!T.bFilled) { T.bFilled = true; Fill(World, T); T.NextWake = T.Clock; }
    if (T.Frame != GFrameCounter)
    {
        APalmVehicle* Sleeper = nullptr;
        for (const TWeakObjectPtr<APalmVehicle>& Weak : T.Asleep) { if (Weak.IsValid()) { Sleeper = Weak.Get(); break; } }
        if (Sleeper)
        {
            GPalmBeachPump = true;
            FPalmTrafficPort::Drive(*Sleeper, 1.f / 60.f);
            GPalmBeachPump = false;
        }
    }
    PalmBeachTraffic::Summary(T.Clock, T.Woken, T.Asleep.Num(), T.Made);
}

void FPalmTrafficCar::SetRound(APalmVehicle& V, int32 Which)
{
    V.Route = PalmBeachTraffic::RoundCorners(Which);
    V.NextStop = 1;
    V.TrafficPort->Round = Which;
    PalmTrafficFindCircuit(*V.TrafficPort, V.Route);
}

// How many cars each round has above its share while he is where he is, with so many more still to come.
TArray<float> FPalmTrafficCar::TooMany(const UWorld& World, const FPalmTrafficState& T, int32 Coming)
{
    TArray<int32> On;
    On.SetNumZeroed(PalmBeachTraffic::RoundCount());
    for (const TWeakObjectPtr<APalmVehicle>& Entry : UPalmRoster::Cars(&World))
    {
        const APalmVehicle* V = Entry.Get();
        if (V && V->TrafficPort.IsValid() && On.IsValidIndex(V->TrafficPort->Round) && !V->Route.IsEmpty()) { ++On[V->TrafficPort->Round]; ++Coming; }
    }
    TArray<float> Out = PalmBeachTraffic::RoundShares(PH::ToUE(T.Player.exists ? T.Player.position : PalmBeachTraffic::PlayerStart()), Coming);
    for (int32 I = 0; I < On.Num(); ++I) Out[I] = float(On[I]) - Out[I];
    return Out;
}

// He takes the traffic along: a car far from him that he does not see changes to the round that lacks cars most, and starts there by the rules by which
// every car is put on a street. At most four a second.
void FPalmTrafficCar::Follow(UWorld& World, FPalmTrafficState& T)
{
    if (PalmBeachTraffic::RoundCount() == 0 || T.Clock < T.NextMove || !T.Player.exists) return;
    T.NextMove = T.Clock + .25;
    if (T.Moved > 0 && T.Clock > T.LastMove + 5.)
    {
        TArray<int32> On;
        On.SetNumZeroed(PalmBeachTraffic::RoundCount());
        for (const FPalmTrafficState::FCar& Car : T.Cars) if (On.IsValidIndex(Car.Port->Round)) ++On[Car.Port->Round];
        FString Where;
        for (int32 I = 0; I < On.Num(); ++I) Where += FString::Printf(TEXT(" %s:%d"), *PalmBeachTraffic::RoundName(I), On[I]);
        const FVector Him = PH::ToUE(T.Player.position);
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_FOLLOW t=%.1f moved=%d him=(%.0f,%.0f) cars on%s"), T.Clock, T.Moved, Him.X, Him.Y, *Where);
        T.Moved = 0;
    }

    TArray<float> Over = TooMany(World, T, 0);
    if (T.NotNow != INDEX_NONE) Over[T.NotNow] = 0.f;
    T.NotNow = INDEX_NONE;
    const int32 To = int32(Algo::MinElement(Over) - Over.GetData());
    if (Over[To] > -1.f) return;
    const TArray<TWeakObjectPtr<APalmVehicle>>& Cars = UPalmRoster::Cars(&World);
    for (int32 K = 0, First = T.MoveFrom, Looks = 0; K < Cars.Num() && Looks < 4; ++K)
    {
        const int32 Index = (First + K) % Cars.Num();
        APalmVehicle* V = Cars[Index].Get();
        if (!V || !V->TrafficPort.IsValid() || V->Route.IsEmpty() || V->Driver || V->IsHidden()) continue;
        FPalmTrafficCar& Me = *V->TrafficPort;
        const FVector From = V->GetActorLocation();
        if (!Over.IsValidIndex(Me.Round) || Over[Me.Round] < 1.f || ph::Distance(PH::UnityPos(From), T.Player.position) < 180.f) continue;
        ++Looks;
        T.MoveFrom = Index + 1;
        if (PalmTrafficSeen(World, From, 400.)) continue;

        const int32 Was = Me.Round, Stop = V->NextStop;
        SetRound(*V, To);
        int32 Lane = INDEX_NONE; FVector Place = From; float PlayerM = 0.f;
        if (PutOnLane(*V, Me, T, World, 85.f, Lane, Place, PlayerM))
        {
            Me.StartAt = Place; Me.bFar = false; Me.Still = 0.f;
            ++T.Moved; T.LastMove = T.Clock;
        }
        else { SetRound(*V, Was); V->NextStop = Stop; T.NotNow = To; }  // the streets there are full, or he looks at them: another round comes first
        return;
    }
}

// After dark one looks along a lit street, and it should not be an empty one: a car far off that he does not see goes on along its own round from a place near
// him, which he does not see either. Two a second at most.
void FPalmTrafficCar::Gather(UWorld& World, FPalmTrafficState& T)
{
    if (T.Clock < T.NextGather) return;
    T.NextGather = T.Clock + .5;
    T.NearHim = 0;
    if (PalmBeachTraffic::RoundCount() == 0 || !T.Player.exists) return;
    constexpr float Within = 160.f, Off = 230.f;
    const APlayerController* const PC = World.GetFirstPlayerController();
    const FVector Look = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Vector().GetSafeNormal2D() : FVector::ZeroVector;
    // Counted also when nothing is done about it: the log line is to tell the one from the other.
    int32 InPicture = 0;
    for (const FPalmTrafficState::FCar& Car : T.Cars)
    {
        if (Car.Port->Round == INDEX_NONE) continue;
        T.NearHim += ph::Distance(Car.Car.position, T.Player.position) < Within;
        const FVector To = PH::ToUE(Car.Car.position) - T.Eye;
        InPicture += To.SizeSquared2D() < 11000. * 11000. && FVector::DotProduct(To.GetSafeNormal2D(), Look) > .75;
    }
    T.InPicture = InPicture;
    int32 Want = PalmCity::Dark(&World) < .5f ? GPalmTrafficDay : GPalmTrafficNight;
    if (Want <= 0 || T.Asleep.Num() > 0) return;
    const bool bEmpty = GPalmTrafficDay > 0 && InPicture < 5 && !Look.IsNearlyZero();
    if (bEmpty) Want += 8;
    if (T.NearHim >= Want) return;
    const FVector Toward = T.Eye + Look * 5000.;
    const TArray<TWeakObjectPtr<APalmVehicle>>& Cars = UPalmRoster::Cars(&World);
    for (int32 K = 0, First = T.GatherFrom, Looks = 0; K < Cars.Num() && Looks < 3; ++K)
    {
        const int32 Index = (First + K) % Cars.Num();
        APalmVehicle* const V = Cars[Index].Get();
        if (!V || !V->IsInTraffic() || !V->TrafficPort.IsValid()) continue;
        FPalmTrafficCar& Me = *V->TrafficPort;
        const FVector From = V->GetActorLocation();
        if (Me.Round == INDEX_NONE || Me.StruckAt >= 0. || ph::Distance(PH::UnityPos(From), T.Player.position) < Off) continue;
        ++Looks;
        T.GatherFrom = Index + 1;
        if (PalmTrafficSeen(World, From, 400.)) continue;
        int32 Lane = INDEX_NONE; FVector Place = From; float PlayerM = 0.f;
        if (!PutOnLaneBeach(*V, Me, T, World, 70.f, Lane, Place, PlayerM, Within, bEmpty ? &Toward : nullptr)) continue;
        Me.StartAt = Place; Me.bFar = false; Me.Still = 0.f; Me.SleepsUntil = 0.f; Me.bHeld = false;
        ++T.Gathered;
        return;
    }
}

void FPalmTrafficCar::Struck(UWorld& World, FPalmTrafficState& T)
{
    if (!PalmMap::Of(&World).bTrafficStruck) return;
    const double Now = World.GetTimeSeconds();
    static TWeakObjectPtr<const UWorld> Said;
    if (Said.Get() != &World)
    {
        Said = &World;
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK start map=%s switch=1 hold_s=%.2f blow_kmh=%.0f foot_brake=%d hold=the car track's hand brake (palm.Map.CarStreet.Hold) variables=palm.Map.Traffic.StruckHold,palm.Map.Traffic.StruckFoot"),
            *World.GetMapName(), GPalmTrafficStruckHold, PalmTrafficStruckKmh, GPalmTrafficStruckFoot);

        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK lets_go switch=%d berth_cm=%.0f (the hold ends hold_s after the blow whatever pushes; then its driver drives on or goes round with that berth) variables=palm.Map.Traffic.StruckLetGo,palm.Map.Traffic.StruckBerth"),
            GPalmTrafficStruckLetGo, GPalmTrafficStruckBerth);

    }
    const auto Take = [&](APalmVehicle& V, double BlowAt, float BlowKmh, const APalmVehicle& By) -> bool
    {
        if (!V.TrafficPort.IsValid()) return false;
        FPalmTrafficCar& Me = *V.TrafficPort;
        if (!Me.bTaken || BlowAt <= Me.StruckSeen) return false;
        Me.StruckSeen = BlowAt;

        if (V.Kind != EPalmVehicleKind::Car || V.Driver || V.IsBoarding() || (V.Route.IsEmpty() && Me.StruckRoute.IsEmpty())) return false;
        Me.StruckAt = Now; Me.StruckPlace = V.GetActorLocation(); Me.StruckFreeAt = -1.; Me.StruckSaid = 0;
        ++Me.StruckBlows;
        if (GPalmTrafficStruckHold > 0.f)
        {
            if (!V.Route.IsEmpty()) { Me.StruckRoute = MoveTemp(V.Route); V.Route.Reset(); }
            Me.StruckUntil = Now + double(GPalmTrafficStruckHold);
            V.Throttle = 0.f; V.Steering = 0.f;
            V.SetActorTickEnabled(true);
        }
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK blow car=%s number=%u blow_kmh=%.1f by=%s by_driver=%d hold_s=%.2f kmh=%.1f at=(%.0f,%.0f) n=%d t=%.2f frame=%llu"),
            *Me.Name, Me.Id, BlowKmh, *By.ModelId, By.Driver ? 1 : 0, GPalmTrafficStruckHold, float(V.Road.Velocity.Size2D()) * .036f, Me.StruckPlace.X, Me.StruckPlace.Y,
            Me.StruckBlows, Now, (unsigned long long)GFrameCounter);
        return true;
    };
    UPalmDrivers* const Drivers = UPalmDrivers::Of(&World);
    for (const FPalmTrafficState::FCar& Entry : T.Cars)
    {
        APalmVehicle* X = Entry.Vehicle.Get();
        if (!X) continue;

        const auto& Blow = X->Road.Crash;
        if (Blow.Serial != 0 && Blow.Kmh >= PalmTrafficStruckKmh && Now - Blow.Time < 1.)
        {
            const bool bTook = Take(*X, Blow.Time, Blow.Kmh, *X);
            if (Blow.Other != 0)
                for (const FPalmTrafficState::FCar& Other : T.Cars)
                    if (APalmVehicle* Y = Other.Vehicle.Get())
                        if (Y != X && Y->GetUniqueID() == Blow.Other)
                        {
                            const bool bItToo = Take(*Y, Blow.Time, Blow.Kmh, *X);
                            if (Drivers && bTook && Y->Driver) Drivers->Crashed(*X, *Y, Blow.Kmh);
                            if (Drivers && bItToo && X->Driver) Drivers->Crashed(*Y, *X, Blow.Kmh);
                            break;
                        }
        }
    }
    for (const FPalmTrafficState::FCar& Entry : T.Cars)
    {
        APalmVehicle* X = Entry.Vehicle.Get();
        if (!X || !X->TrafficPort.IsValid() || X->TrafficPort->StruckAt < 0.) continue;

        FPalmTrafficCar& Me = *X->TrafficPort;
        const float Kmh = float(X->Road.Velocity.Size2D()) * .036f, Since = float(Now - Me.StruckAt);
        const float Moved = float(FVector::Dist2D(X->GetActorLocation(), Me.StruckPlace)) * .01f;
        if (!(Me.StruckSaid & 1) && Since > .3f && Kmh < .5f)
        {
            Me.StruckSaid |= 1;
            UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK rest car=%s number=%u after_s=%.2f moved_m=%.2f held=%d at=(%.0f,%.0f)"), *Me.Name, Me.Id, Since, Moved, Me.StruckRoute.IsEmpty() ? 0 : 1, X->GetActorLocation().X, X->GetActorLocation().Y);
        }
        if (!(Me.StruckSaid & 2) && Since >= 5.f)
        {
            Me.StruckSaid |= 2;
            UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK at5 car=%s number=%u moved_m=%.2f kmh=%.1f held=%d at=(%.0f,%.0f)"), *Me.Name, Me.Id, Moved, Kmh, Me.StruckRoute.IsEmpty() ? 0 : 1, X->GetActorLocation().X, X->GetActorLocation().Y);
        }
        if (!Me.StruckRoute.IsEmpty())
        {
            if (X->Driver || X->IsBoarding())
            {
                Me.StruckRoute.Reset(); Me.StruckAt = -1.;
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK boarded car=%s number=%u after_s=%.2f (his car now: its circuit is dropped, as for any traffic car he boards)"), *Me.Name, Me.Id, Since);
                continue;
            }

            const bool bPressed = X->BeachCar.IsValid() && Now - X->BeachCar->LeanLast < .25;
            if (Now >= Me.StruckUntil && (GPalmTrafficStruckLetGo != 0 || !bPressed))

            {
                X->Route = MoveTemp(Me.StruckRoute); Me.StruckRoute.Reset();
                if (!X->Route.IsValidIndex(X->NextStop)) X->NextStop = 0;
                Me.BlockedFor = 6.f;
                Me.StruckFreeAt = Now;
                X->SetActorTickEnabled(true);
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK goes_on car=%s number=%u held_s=%.2f moved_m=%.2f kmh=%.1f at=(%.0f,%.0f) t=%.2f"), *Me.Name, Me.Id, Since, Moved, Kmh, X->GetActorLocation().X, X->GetActorLocation().Y, Now);

                if (bPressed) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK lets_go car=%s number=%u pressed=1 held_s=%.2f kmh=%.1f (a driven car still presses on it: its driver has the car again all the same)"), *Me.Name, Me.Id, Since, Kmh);

            }
        }
        else if (Me.StruckFreeAt >= 0. && !(Me.StruckSaid & 4) && FMath::Abs(X->Speed) > 140.f && !X->Route.IsEmpty())
        {
            Me.StruckSaid |= 4;
            UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_STRUCK drives car=%s number=%u after_release_s=%.2f after_blow_s=%.2f kmh=%.1f why=%s phase=%d at=(%.0f,%.0f)"), *Me.Name, Me.Id, float(Now - Me.StruckFreeAt), Since, X->Speed * .036f, Me.Why, Me.Phase, X->GetActorLocation().X, X->GetActorLocation().Y);
        }
        if (Me.StruckRoute.IsEmpty() && Since > 40.f) Me.StruckAt = -1.;
    }
}

bool APalmVehicle::Startle(const FVector& Danger)
{
    if (Kind != EPalmVehicleKind::Car || Route.IsEmpty() || Driver || bPatrolUnit || IsHidden()) return false;
    const FVector To = Danger - GetActorLocation();
    const double Away = To.Size2D(), Now = GetWorld()->GetTimeSeconds();
    if (Away > 6500.) return false;
    if (UPalmDrivers* const Drivers = UPalmDrivers::Of(GetWorld())) Drivers->Frighten(*this, Danger);
    const bool bCalm = Now > HurryUntil && Now > HaltUntil;
    // Nobody drives straight at it: he stands until it has been quiet for a while. Whoever has it beside him or behind makes off.
    if (FVector::DotProduct(To.GetSafeNormal2D(), GetActorForwardVector()) > .8)
    {
        HaltUntil = FMath::Max(HaltUntil, Now + FMath::FRandRange(4., 8.));
        HurryUntil = -1.;
    }
    else if (Now > HaltUntil) HurryUntil = FMath::Max(HurryUntil, Now + FMath::FRandRange(9., 16.));
    return bCalm;
}

bool FPalmTrafficPort::Way(const APalmVehicle& V, double Long, TArray<FVector2D>& Out)
{
    Out.Reset();
    const int32 Corners = V.Route.Num();
    if (!V.IsInTraffic() || Corners < 2 || !V.Route.IsValidIndex(V.NextStop)) return false;
    constexpr double Step = 150.;
    const double Entry = FMath::Clamp((V.Road.FrontAxle + V.Road.RearAxle) * 1.28f * GPalmTrafficEntry, 265.f, 1000.f);
    FVector2D At(V.GetActorLocation()), Nose = FVector2D(V.GetActorForwardVector()).GetSafeNormal(), From, Dir;
    int32 Stop = V.NextStop;
    double Length = 0.;
    const auto Side = [&] { From = FVector2D(V.Route[(Stop + Corners - 1) % Corners]); Dir = FVector2D(V.Route[Stop]) - From; Length = Dir.Size(); Dir /= FMath::Max(1., Length); };
    Side();
    for (double Gone = 0.; Gone <= Long; Gone += Step)
    {
        Out.Add(At);
        if (FVector2D::DistSquared(FVector2D(V.Route[Stop]), At) < Entry * Entry || FVector2D::DotProduct(At - From, Dir) > Length - 40.) { Stop = (Stop + 1) % Corners; Side(); }
        const FVector2D To = From + Dir * FMath::Clamp(FVector2D::DotProduct(At - From, Dir) + 700., 0., Length) - At;
        const double Turn = FMath::Clamp(FMath::Atan2(FVector2D::CrossProduct(Nose, To), FVector2D::DotProduct(Nose, To)), -Step / 430., Step / 430.);
        Nose = Nose.GetRotated(FMath::RadiansToDegrees(Turn));
        At += Nose * Step;
    }
    return true;
}

int32 FPalmTrafficPort::Turns(const APalmVehicle& V, double& OutAway)
{
    OutAway = 0.;
    if (V.Kind != EPalmVehicleKind::Car || V.Driver || !V.TrafficPort.IsValid()) return 0;
    const FPalmTrafficCar& Me = *V.TrafficPort;
    if (V.bDeserted || !Me.StruckRoute.IsEmpty()) return 2;
    const int32 Corners = V.Route.Num();
    if (!V.IsInTraffic() || Corners < 3 || !V.Route.IsValidIndex(V.NextStop)) return 0;
    if (V.CurbUntil > 0. && Me.LastWorldTime < V.CurbUntil) return FMath::Abs(V.Speed) < 15.f ? 2 : 1;      // to the kerb, or at it
    if (Me.LeavesKerb > 0. && Me.LastWorldTime < Me.LeavesKerb) return -1;
    if (Me.Phase != 0) return Me.Phase == 1 ? 2 : -1;      // back a little, then past it on the left
    const auto Side = [&V, Corners](int32 To) { return FVector2D(V.Route[To % Corners] - V.Route[(To + Corners - 1) % Corners]).GetSafeNormal(); };
    const auto Bend = [&Side](int32 Corner) { const double Turn = FVector2D::CrossProduct(Side(Corner), Side(Corner + 1)); return Turn > .35 ? 1 : Turn < -.35 ? -1 : 0; };
    const FVector2D At(V.GetActorLocation());
    // He heads for the next corner as soon as he turns in at this one: until the car is straight again he is still at this one.
    const int32 Last = (V.NextStop + Corners - 1) % Corners;
    if (FVector2D::DistSquared(At, FVector2D(V.Route[Last])) < 2200. * 2200. && FVector2D::DotProduct(FVector2D(V.GetActorForwardVector()).GetSafeNormal(), Side(V.NextStop)) < .96) return Bend(Last);
    OutAway = FVector2D::Distance(At, FVector2D(V.Route[V.NextStop]));
    return Bend(V.NextStop);
}

bool FPalmTrafficPort::Curb(APalmVehicle& V, double Ahead)
{
    UWorld* const World = V.GetWorld();
    const int32 Corners = V.Route.Num();
    if (!World || !PalmBeachTraffic::Active() || !V.IsInTraffic() || !V.TrafficPort.IsValid() || Corners < 3 || !V.Route.IsValidIndex(V.NextStop) || !V.Hull) return false;
    const FPalmTrafficCar& Me = *V.TrafficPort;
    if (Me.Phase != 0 || Me.bHeld || Me.StruckAt >= 0. || Me.LightAhead != INDEX_NONE || V.Speed < 250.f) return false;
    const FVector At = V.GetActorLocation(), Behind = V.Route[(V.NextStop + Corners - 1) % Corners];
    FVector Dir = V.Route[V.NextStop] - Behind;
    Dir.Z = 0.;
    const double Length = Dir.Size(), Along = FVector::DotProduct(At - Behind, Dir / FMath::Max(1., Length));
    if (Along < 1500. || Along + Ahead + 2500. > Length) return false;
    Dir /= Length;
    if (FVector::DotProduct(V.GetActorForwardVector(), Dir) < .98) return false;
    const FVector Right(-Dir.Y, Dir.X, 0.), On(Behind.X + Dir.X * (Along + Ahead), Behind.Y + Dir.Y * (Along + Ahead), At.Z);
    for (int32 J = 0; J < ph::map::JunctionCount; ++J) if (FVector::DistSquared2D(PalmBeachTraffic::JunctionCentre(J), On) < 3800. * 3800.) return false;
    const double Aside = FMath::Min(PalmBeachTraffic::KerbRoom(On, Dir) - V.Dimensions.Y * .5 - 45., 290.);
    if (Aside < 170.) return false;
    // Room for the car where it is to stand, and for its way in and out.
    const FVector Box(V.Dimensions.X * .5 + 40., V.Dimensions.Y * .5 + 15., 45.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficCurb), false, &V);
    for (const double Step : {0., -1240., -620., 560.})
        if (World->OverlapBlockingTestByChannel(On + Right * Aside + Dir * Step + FVector(0., 0., 25.), Dir.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(Box), Query)) return false;
    V.CurbAt = On + Right * Aside;
    V.CurbAside = float(Aside);
    V.CurbUntil = World->GetTimeSeconds() + 16.;
    return true;
}

bool FPalmTrafficPort::Drive(APalmVehicle& V, float Dt)
{
    if (GPalmTraffic == 0) return false;

    if (GPalmTraffic >= 2 && PalmBeachTraffic::Active()) GPalmTraffic = 1;

    if (GPalmTrafficStruckFoot != 0 && V.Kind == EPalmVehicleKind::Car && V.Route.IsEmpty() && !V.Driver && V.TrafficPort.IsValid() && !V.TrafficPort->StruckRoute.IsEmpty())
    {
        V.Throttle = V.Speed > 15.f ? -1.f : (V.Speed < -15.f ? 1.f : 0.f); V.Steering = 0.f;
        return true;
    }

    if (V.Kind != EPalmVehicleKind::Car || V.Route.IsEmpty() || V.Driver || Dt <= 0.f) return false;
    UWorld* World = V.GetWorld();
    UPalmTrafficSubsystem* Subsystem = World ? World->GetSubsystem<UPalmTrafficSubsystem>() : nullptr;
    if (!Subsystem || !Subsystem->State.IsValid()) return false;
    const uint64 Began = FPlatformTime::Cycles64();
    FPalmTrafficState& T = *Subsystem->State;

    const auto ReadCar = [](APalmVehicle& X) -> pt::OtherCar
    {
        pt::OtherCar O;
        O.id = X.TrafficPort->Id;
        O.active = !X.IsHidden();
        const FVector Where = X.GetActorLocation();
        O.position = PH::UnityPos(FVector(Where.X, Where.Y, Where.Z - X.GroundOffset));
        O.forward = PH::UnityDir(X.GetActorForwardVector());
        O.velocity = PH::UnityDir(X.Road.Velocity) * .01f;
        O.length = float(X.Dimensions.X) * .01f; O.width = float(X.Dimensions.Y) * .01f;
        O.speedMs = ph::Length(O.velocity);
        O.hasDriver = X.Driver != nullptr || X.IsBoarding();
        O.driverIsPlayer = O.hasDriver;
        O.isPolice = X.bPatrolUnit;

        O.aiControlled = !O.hasDriver && !X.TrafficPort->bStands && !X.bDeserted && (!X.Route.IsEmpty() || (X.bPatrolUnit && X.bResponding));
        return O;
    };

    if (T.Frame != GFrameCounter)
    {
        T.Frame = GFrameCounter;
        if (T.FrameCycles > 0) { T.CostSum += T.FrameCycles; T.CostMax = FMath::Max(T.CostMax, T.FrameCycles); ++T.CostFrames; T.FrameCycles = 0; }
        T.FrameBase = T.Clock;
        T.Clock += FMath::Min(World->GetDeltaSeconds(), .2f);
        T.WorldTime = World->GetTimeSeconds();
        T.Cars.Reset(); T.Foreign.Reset(); T.People.Reset(); T.Law.Reset();
        const ACharacter* Seated = nullptr;
        bool bSeatedInCar = false;
        for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(World))
        {
            if (!Each.IsValid()) continue;
            APalmVehicle& X = *Each;
            if (!X.TrafficPort.IsValid())
            {
                X.TrafficPort = MakeShared<FPalmTrafficCar>();
                X.TrafficPort->Id = ++T.NextId;
                X.TrafficPort->Name = X.ModelId;
                X.TrafficPort->Display = X.DisplayName;
                T.ById.Add(X.TrafficPort);
            }
            FPalmTrafficCar& Port = *X.TrafficPort;
            Port.CarIndex = INDEX_NONE;
            if (X.Driver) { Seated = X.Driver; bSeatedInCar = X.Kind == EPalmVehicleKind::Car; }
            if (X.Kind == EPalmVehicleKind::Car && X.IsHidden()) continue;
            if (X.Kind == EPalmVehicleKind::Car)
            {
                Port.CarIndex = T.Cars.Num();
                FPalmTrafficState::FCar& Entry = T.Cars.AddDefaulted_GetRef();
                Entry.Port = X.TrafficPort;
                Entry.Car = ReadCar(X);
                Entry.Vehicle = &X;
                if (X.IsResponding() && !X.Driver) T.Law.Add(&X);
            }
            else if (X.Kind == EPalmVehicleKind::Bike || X.Kind == EPalmVehicleKind::Helicopter)
            {
                FPalmTrafficState::FOther& Entry = T.Foreign.AddDefaulted_GetRef();
                const FVector Where = X.GetActorLocation();
                Entry.Body.id = Port.Id;
                Entry.Body.position = PH::UnityPos(FVector(Where.X, Where.Y, Where.Z - X.GroundOffset));
                Entry.Body.centerOfMass = PH::UnityPos(Where);
                const FVector Velocity = X.Kind == EPalmVehicleKind::Bike ? X.Road.Velocity : X.GetActorForwardVector() * X.Speed + FVector(0., 0., X.VerticalSpeed);
                Entry.Body.velocity = PH::UnityDir(Velocity) * .01f;
                Entry.Body.upY = float(X.GetActorUpVector().Z);
                Entry.Body.mass = X.Road.MassKg;
                const FBoxSphereBounds Bounds = X.Hull->Bounds;
                Entry.Bounds.center = PH::UnityPos(Bounds.Origin);
                Entry.Bounds.extents = { float(Bounds.BoxExtent.Y) * .01f, float(Bounds.BoxExtent.Z) * .01f, float(Bounds.BoxExtent.X) * .01f };
            }
        }
        T.Player = pt::PlayerInfo{};
        if (const APlayerController* const Watcher = World->GetFirstPlayerController(); Watcher && Watcher->PlayerCameraManager) T.Eye = Watcher->PlayerCameraManager->GetCameraLocation();
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        {
            ACharacter* Person = Each.Get();
            const UCapsuleComponent* Capsule = Person ? Person->GetCapsuleComponent() : nullptr;
            if (!Capsule) continue;
            const float Radius = Capsule->GetScaledCapsuleRadius() * .01f, Half = Capsule->GetScaledCapsuleHalfHeight() * .01f;
            const FVector Where = Person->GetActorLocation();
            const ph::EntityId Id = 0x40000000u | uint32(Person->GetUniqueID());
            if (const AGulfCharacter* Hero = Cast<AGulfCharacter>(Person))
            {
                const bool bSeated = Person == Seated;
                if (!bSeated && !Person->IsPlayerControlled()) continue;
                T.Player.exists = true; T.Player.dead = Hero->IsDead(); T.Player.inVehicle = bSeated; T.Player.drivesTrafficCar = bSeated && bSeatedInCar;
                T.Player.position = PH::UnityPos(FVector(Where.X, Where.Y, Where.Z - Half * 100.));
                if (bSeated || Person->IsHidden()) continue;
                FPalmTrafficState::FPerson& Entry = T.People.AddDefaulted_GetRef();
                Entry.Id = Id; Entry.Bounds.center = PH::UnityPos(Where); Entry.Bounds.extents = { Radius, Half, Radius };
                Entry.bHero = true; Entry.Who = Person;
            }
            else if (const APalmPed* Walker = Cast<APalmPed>(Person))
            {
                if (Person->IsHidden()) continue;
                FPalmTrafficState::FPerson& Entry = T.People.AddDefaulted_GetRef();
                Entry.Id = Id; Entry.Who = Person; Entry.bStill = Person->GetVelocity().SizeSquared2D() < 20. * 20.;
                if (Walker->IsAvailable()) { Entry.Bounds.center = PH::UnityPos(Where); Entry.Bounds.extents = { Radius, Half, Radius }; }
                else
                {

                    Entry.bLying = true;
                    Entry.Bounds.center = PH::UnityPos(FVector(Where.X, Where.Y, Where.Z - Half * 100. + 30.));
                    Entry.Bounds.extents = { .6f, .3f, .6f };
                }
            }
        }

        if (!T.bFilled) { T.bFilled = true; FPalmTrafficCar::Fill(*World, T); T.NextWake = T.Clock; }
        if (T.Asleep.Num() > 0 && T.Clock >= T.NextWake)
        {
            T.NextWake = T.Clock + .25;
            APalmVehicle* X = T.Asleep[0].Get();
            T.Asleep.RemoveAt(0);
            if (X && X->TrafficPort.IsValid())
            {
                int32 Lane = INDEX_NONE; FVector Place = FVector::ZeroVector; float PlayerM = 0.f;
                ++T.WakeTries;
                if (FPalmTrafficCar::PutOnLane(*X, *X->TrafficPort, T, *World, 85.f, Lane, Place, PlayerM))
                {
                    FPalmTrafficCar::Show(*X);
                    ++T.Woken;
                    X->TrafficPort->CarIndex = T.Cars.Num();
                    FPalmTrafficState::FCar& Entry = T.Cars.AddDefaulted_GetRef();
                    Entry.Port = X->TrafficPort;
                    Entry.Car = ReadCar(*X);
                    Entry.Vehicle = X;
                    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC woke car=%s number=%u t=%.1f lane=%d at=(%.0f,%.0f) player_m=%.0f awake=%d asleep=%d tries=%d"),
                        *X->TrafficPort->Name, X->TrafficPort->Id, T.Clock, Lane, Place.X, Place.Y, PlayerM, T.Woken, T.Asleep.Num(), T.WakeTries);
                }
                else T.Asleep.Add(X);
            }
        }
    }

    if (GPalmBeachPump) return false;

    if (!V.TrafficPort.IsValid()) return false;
    FPalmTrafficCar& Me = *V.TrafficPort;

    const bool bFresh = !Me.bTaken;
    if (bFresh)
    {
        Me.bTaken = true;
        Me.Rng = ph::NetRandom(GPalmTrafficSeed + 7919 * int32(Me.Id));
        Me.StartAt = Me.At = V.GetActorLocation();
        PalmTrafficFindCircuit(Me, V.Route);
        T.Driven.Add(V.TrafficPort);
        uint32 CircuitLanes = 0;
        for (int32 I = 0; I < ph::map::LaneCount; ++I) { CircuitLanes += uint32((Me.OnCircuit >> I) & 1); }
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC car=%s number=%u driver=%s circuit=%s circuit_lanes=%u cap_ms=%.2f length_m=%.2f width_m=%.2f wheelbase_m=%.2f at=(%.0f,%.0f)"),
            *Me.Name, Me.Id, GPalmTraffic >= 2 ? TEXT("lane") : TEXT("corner"), Me.bCircuit ? TEXT("kept") : TEXT("none"), CircuitLanes, V.TrafficSpeed * .01f,
            V.Dimensions.X * .01, V.Dimensions.Y * .01, (V.Road.FrontAxle + V.Road.RearAxle) * .01f, Me.StartAt.X, Me.StartAt.Y);
    }

    if (Me.Frame != T.Frame) { Me.Frame = T.Frame; Me.Elapsed = 0.f; }
    Me.Elapsed += Dt;
    const float Now = float(T.FrameBase + double(Me.Elapsed));
    Me.Now = Now;
    Me.LastWorldTime = T.WorldTime;
    const bool bHeavy = V.Dimensions.X > 650.;

    const bool bLane = GPalmTraffic >= 2 && (!bHeavy || GPalmTrafficBus >= 2);
    const bool bStand = GPalmTraffic >= 2 && bHeavy && GPalmTrafficBus <= 0;
    if (bStand != Me.bStands)
    {
        Me.bStands = bStand;
        if (bStand)
        {

            FVector Stop(5120., -10550., V.GetActorLocation().Z);
            const FRotator Facing(0., 180., 0.);
            FHitResult Floor;
            Stop.Z = (V.Surface(Stop, Floor) ? Floor.ImpactPoint.Z : 0.) + V.GroundOffset + 2.;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficStop), false, &V);
            const bool bOccupied = World->OverlapBlockingTestByChannel(Stop + FVector(0., 0., 12.), Facing.Quaternion(), ECC_Pawn, FCollisionShape::MakeBox(V.Hull->GetUnscaledBoxExtent()), Query);
            const FVector From = V.GetActorLocation();
            if (!bOccupied)
            {
                V.SetActorLocationAndRotation(Stop, Facing, false, nullptr, ETeleportType::TeleportPhysics);
                V.Road.ResetMotion();
                V.Speed = 0.f; V.VerticalSpeed = 0.f;
            }
            UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC bus car=%s t=%.1f stands=%s from=(%.0f,%.0f) at=(%.0f,%.0f)"), *Me.Name, Now,
                bOccupied ? TEXT("where-it-was") : TEXT("at-the-kerb"), From.X, From.Y, V.GetActorLocation().X, V.GetActorLocation().Y);
        }
    }
    if (bStand)
    {
        V.Throttle = V.Speed > 15.f ? -.6f : (V.Speed < -15.f ? .6f : 0.f); V.Steering = 0.f;
        if (T.Cars.IsValidIndex(Me.CarIndex)) { T.Cars[Me.CarIndex].Car = ReadCar(V); }
        Me.Why = TEXT("Stands"); Me.At = V.GetActorLocation(); Me.Kmh = V.Speed * .036f; Me.Still = 0.f;
        T.FrameCycles += FPlatformTime::Cycles64() - Began;
        return true;
    }

    // Far off, and not at a crossing, he keeps his foot and his hands where they are for a frame, and the next look is for both.
    if (GPalmTrafficRest != 0 && !bLane && !bFresh && !V.bDeserted && Me.Phase == 0 && Me.WayJunction == INDEX_NONE && Me.StruckAt < 0. && Me.Owed + Dt < .045f && ((GFrameCounter + Me.Id) & 1) != 0
        && FVector::DistSquared(V.GetActorLocation(), T.Eye) > 9000. * 9000. && T.Player.exists && ph::Distance(PH::UnityPos(V.GetActorLocation()), T.Player.position) > 90.f)
    {
        Me.Owed += Dt;
        ++T.Rested;
        T.FrameCycles += FPlatformTime::Cycles64() - Began;
        return true;
    }
    Dt += Me.Owed;
    Me.Owed = 0.f;

    Me.Still = FMath::Abs(V.Speed) < 40.f ? Me.Still + Dt : 0.f;
    if (GPalmTrafficValve != 0 && Me.Still > 45.f && Now >= Me.NextValve)
    {
        Me.NextValve = Now + .25f;
        const FVector From = V.GetActorLocation();

        const ph::Vec3 Him = T.Player.exists ? T.Player.position : PalmBeachTraffic::Active() ? PalmBeachTraffic::PlayerStart() : ph::map::PlayerStart;

        if (ph::Distance(PH::UnityPos(From), Him) > 30.f && !PalmTrafficSeen(*World, From, 400.))
        {
            int32 Lane = INDEX_NONE; FVector Place = From; float PlayerM = 0.f;
            if (FPalmTrafficCar::PutOnLane(V, Me, T, *World, 85.f, Lane, Place, PlayerM))
            {
                ++Me.Replaced; ++T.Replaced;
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC replaced car=%s t=%.0f stood_s=%.0f why=%s from=(%.0f,%.0f) to=(%.0f,%.0f) lane=%d player_m=%.0f count=%d"),
                    *Me.Name, Now, Me.Still, Me.Why, From.X, From.Y, Place.X, Place.Y, Lane, PlayerM, T.Replaced);
                Me.Still = 0.f;
            }
        }
    }

    const pt::OtherCar Mine = ReadCar(V);
    if (T.Cars.IsValidIndex(Me.CarIndex)) { T.Cars[Me.CarIndex].Car = Mine; }
    if (V.bDeserted)        // it stands where its driver left it, until it is needed in another street
    {
        V.Throttle = V.Speed > 15.f ? -.6f : V.Speed < -15.f ? .6f : 0.f;
        V.Steering = 0.f;
        Me.Why = TEXT("Deserted"); Me.At = V.GetActorLocation(); Me.Kmh = V.Speed * .036f; Me.Phase = 0; Me.BlockedFor = 0.f; Me.bHeld = false;
        T.FrameCycles += FPlatformTime::Cycles64() - Began;
        return true;
    }
    bool bHornNow = false;

    if (!bLane)
    {

        const int32 Corners = V.Route.Num();
        const FVector At = V.GetActorLocation(), Nose = V.GetActorForwardVector();
        const FVector Right(-Nose.Y, Nose.X, 0.);

        const bool bStruckBook = GPalmTrafficStruckLetGo != 0 && GPalmTrafficStruckHold > 0.f && Me.StruckAt >= 0. && Me.StruckFreeAt >= 0. && Me.StruckRoute.IsEmpty();
        const bool bStruckRound = bStruckBook && Me.Phase == 2;
        const double CarSpare = bStruckRound ? FMath::Max(8., double(GPalmTrafficStruckBerth)) : 8.;

        FVector Delta = V.Route[V.NextStop] - At; Delta.Z = 0;
        const float TurnEntry = FMath::Clamp((V.Road.FrontAxle + V.Road.RearAxle) * 1.28f * GPalmTrafficEntry, 265.f, 1000.f);
        bool bPast = false;
        {
            const FVector Side = V.Route[V.NextStop] - V.Route[(V.NextStop + Corners - 1) % Corners];
            const double SideLength = Side.Size2D();
            bPast = SideLength > 1. && FVector::DotProduct(At - V.Route[(V.NextStop + Corners - 1) % Corners], Side.GetSafeNormal2D()) > SideLength - 40.;
        }
        if (Delta.SizeSquared2D() < FMath::Square(TurnEntry) || bPast) V.NextStop = (V.NextStop + 1) % Corners;

        Me.WayJunction = INDEX_NONE;
        for (int32 J = 0; J < ph::map::JunctionCount && Corners >= 3; ++J)
        {

            const FVector Centre = PalmBeachTraffic::Active() ? PalmBeachTraffic::JunctionCentre(J) : PH::ToUE(ph::map::Junctions[static_cast<std::size_t>(J)]);

            if (FVector::DistSquared2D(At, Centre) > 1700. * 1700.) continue;
            const int32 Prev = (V.NextStop + Corners - 1) % Corners, Prev2 = (V.NextStop + Corners - 2) % Corners, After = (V.NextStop + 1) % Corners;
            const auto Side = [&V](int32 A, int32 B) { return FVector2D(V.Route[B] - V.Route[A]).GetSafeNormal(); };
            if (FVector::DistSquared2D(V.Route[V.NextStop], Centre) < 400. * 400.) { Me.WayIn = Side(Prev, V.NextStop); Me.WayOut = Side(V.NextStop, After); }
            else if (FVector::DistSquared2D(V.Route[Prev], Centre) < 400. * 400.) { Me.WayIn = Side(Prev2, Prev); Me.WayOut = Side(Prev, V.NextStop); }
            else { Me.WayIn = Me.WayOut = Side(Prev, V.NextStop); }
            Me.WayJunction = J;
            break;
        }

        const FVector Behind = V.Route[(V.NextStop + Corners - 1) % Corners], Next = V.Route[V.NextStop];
        FVector Line = Next - Behind; Line.Z = 0;
        const double Length = Line.Size();
        const FVector Dir = Length > 1. ? Line / Length : Nose;
        const FVector Left(Dir.Y, -Dir.X, 0.);
        const double Along = FVector::DotProduct(At - Behind, Dir);
        const float Beside = float(FVector::DotProduct(At - Behind, Left)) * .01f;
        if (Me.Phase == 0 && Along > 600.) { Me.WorstLeft = FMath::Max(Me.WorstLeft, Beside); Me.WorstRight = FMath::Max(Me.WorstRight, -Beside); }
        Me.RouteOffset = Beside;
        const FVector Aim = Behind + Dir * FMath::Clamp(Along + 700., 0., Length) + Left * double(Me.Aside);
        Delta = Aim - At; Delta.Z = 0;
        const float Turn = FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, Delta.Rotation().Yaw);
        V.Steering = FMath::Clamp(Turn / 35.f, -1.f, 1.f);

        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficAhead), false, &V);
        FHitResult Obstacle;
        const FVector Start = At + Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
        bool bBlocked = false;
        APalmVehicle* Car = nullptr;

        const bool bPill = GPalmTrafficLook >= 1 && V.GroundOffset > 61.f;
        const float PillHalf = bPill ? (V.GroundOffset - 60.f) * .5f : 0.f;
        const FVector LookStart = bPill ? Start - FVector(0., 0., double(PillHalf)) : Start;
        const FCollisionShape LookShape = bPill ? FCollisionShape::MakeCapsule(32.f, PillHalf + 32.f) : FCollisionShape::MakeSphere(32.f);
        for (int32 Look = 0; Look < 3; ++Look)
        {
            bBlocked = World->SweepSingleByChannel(Obstacle, LookStart, LookStart + Nose * 340.f, FQuat::Identity, ECC_Pawn, LookShape, Query);
            Car = bBlocked ? Cast<APalmVehicle>(Obstacle.GetActor()) : nullptr;

            if (!Car || FVector::DotProduct(Car->GetActorForwardVector(), Nose) > -.5) break;

            if (bStruckRound) break;

            const double Apart = FMath::Abs(FVector::DotProduct(Car->GetActorLocation() - At, Right));
            if (Apart < (V.Dimensions.Y + Car->Dimensions.Y) * .5 + 25.) break;
            Query.AddIgnoredActor(Car);
            Car = nullptr; bBlocked = false;
        }

        if (GPalmTrafficTurns >= 2 && Me.Phase == 2 && !bBlocked)
        {
            const double Half = FMath::Max(30., V.Dimensions.Y * .5 - 25.);
            for (const double Beside2 : { -Half, Half })
            {
                FHitResult Edge;
                const FVector From = Start + Right * Beside2;
                if (!World->SweepSingleByChannel(Edge, From, From + Nose * 260.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(28.f), Query)) continue;
                bBlocked = true; Obstacle = Edge; Car = Cast<APalmVehicle>(Edge.GetActor());
                break;
            }
        }

        bool bPersonWide = false, bHeroAhead = false;
        float PersonAhead = 0.f;

        bool bWide = false, bWideStill = false  , bWideStands = false, bCreep = false;
        float CreepAside = 0.f;
        const ACharacter* WideWho = nullptr;
        const TCHAR* WideKind = TEXT("-");
        if (GPalmTrafficLook >= 1 && !bBlocked && Me.Phase != 1 && V.Hull)
        {
            const double RearAxle = double(V.Road.RearAxle);
            const double NoseBox = RearAxle + double(V.Hull->GetUnscaledBoxExtent().X), NoseDrawn = RearAxle + V.Dimensions.X * .5;
            const double HalfBox = double(V.Hull->GetUnscaledBoxExtent().Y), HalfDrawn = V.Dimensions.Y * .5;
            const double Wheelbase = FMath::Max(120., double(V.Road.FrontAxle + V.Road.RearAxle));
            const double Curve = FMath::Tan(FMath::Clamp(double(V.Road.SteerAngle), -.75, .75)) / Wheelbase;
            const double Reach = 352.;

            const auto Before = [&At, &Nose, &Right, RearAxle, Curve](const FVector& P, double NoseAt, double Half) -> double
            {
                const FVector To = P - At;
                const double X = FVector::DotProduct(To, Nose) + RearAxle, Y = FVector::DotProduct(To, Right);
                if (FMath::Abs(Curve) < 2.e-5) return FMath::Abs(Y) <= Half ? X - NoseAt : -1.e9;
                const double Radius = 1. / FMath::Abs(Curve), Dy = Radius - (Curve > 0. ? Y : -Y);
                const double Rho2 = X * X + Dy * Dy, Inner = FMath::Max(1., Radius - Half);
                if (Rho2 < Inner * Inner || Rho2 > FMath::Square(Radius + Half) + NoseAt * NoseAt) return -1.e9;
                const double Edge = Rho2 <= Inner * Inner + NoseAt * NoseAt
                    ? FMath::Atan2(FMath::Sqrt(FMath::Max(0., Rho2 - Inner * Inner)), Inner)
                    : FMath::Atan2(NoseAt, FMath::Sqrt(FMath::Max(0., Rho2 - NoseAt * NoseAt)));
                return (FMath::Atan2(X, Dy) - Edge) * FMath::Sqrt(Rho2);
            };
            double Nearest = 1.e9;
            APalmVehicle* Found = nullptr;
            const double Level = At.Z - V.GroundOffset;
            for (const FPalmTrafficState::FCar& Other : T.Cars)
            {
                APalmVehicle* X = Other.Vehicle.Get();
                if (!X || X == &V || !X->Hull) continue;
                const FVector There = X->GetActorLocation();
                const FVector Size = X->Hull->GetUnscaledBoxExtent();
                if (FVector::DistSquared2D(There, At) > FMath::Square(NoseBox + Reach + Size.X + Size.Y + 80.)) continue;
                if (FMath::Abs(There.Z - X->GroundOffset - Level) > 300.) continue;
                const FVector Their = X->GetActorForwardVector();

                if (!bStruckRound && FVector::DotProduct(Their, Nose) <= -.5 && FMath::Abs(FVector::DotProduct(There - At, Right)) >= (V.Dimensions.Y + X->Dimensions.Y) * .5 + 25.) continue;

                const FVector TheirRight(-Their.Y, Their.X, 0.);

                const int32 Long = FMath::Max(2, FMath::CeilToInt32(Size.X * 2. / 45.)), Across = FMath::Max(2, FMath::CeilToInt32(Size.Y * 2. / 45.));
                const auto Try = [&](double AlongIt, double AcrossIt)
                {

                    const double Gap = Before(There + Their * AlongIt + TheirRight * AcrossIt, NoseBox, HalfBox + CarSpare);

                    if (Gap >= -60. && Gap <= Reach && Gap < Nearest) { Nearest = Gap; Found = X; }
                };
                for (int32 I = 0; I <= Long; ++I) { const double A = Size.X * (2. * I / Long - 1.); Try(A, -Size.Y); Try(A, Size.Y); }
                for (int32 I = 1; I < Across; ++I) { const double B = Size.Y * (2. * I / Across - 1.); Try(-Size.X, B); Try(Size.X, B); }
            }
            bool bWidePerson = false, bWideHero = false;
            for (const FPalmTrafficState::FPerson& P : T.People)
            {
                if (GPalmTrafficLook < 2) break;
                if (P.bLying) continue;
                const FVector There = PH::ToUE(P.Bounds.center);
                if (FMath::Abs(There.Z - At.Z) > 250.) continue;
                const double Gap = Before(There, NoseDrawn, HalfDrawn + double(P.Bounds.extents.x) * 100. + 12.);
                if (Gap < -60. || Gap > Reach) continue;
                if (!P.bHero && Now < Me.PassUntil)
                {
                    const double Beside2 = FVector::DotProduct(There - At, Right);
                    const float Need = float(FMath::Clamp(HalfDrawn + double(P.Bounds.extents.x) * 100. + 30. - FMath::Abs(Beside2), 0., 90.));
                    CreepAside = Beside2 >= 0. ? FMath::Max(CreepAside, Need) : FMath::Min(CreepAside, -Need);
                    bCreep = true;
                    continue;
                }
                if (Gap >= Nearest) continue;
                Nearest = Gap; Found = nullptr; bWidePerson = true; bWideHero = P.bHero; bWideStill = !P.bHero; bWideStands = P.bStill; WideWho = P.Who;
            }
            if (Nearest < 1.e8)
            {
                bBlocked = true; bWide = true;
                Obstacle = FHitResult();
                Obstacle.Distance = float(FMath::Max(0., Nearest));
                Car = Found;
                if (bWidePerson) { bPersonWide = true; bHeroAhead = bWideHero; PersonAhead = float(FMath::Max(0., Nearest)); WideKind = bWideHero ? TEXT("hero") : bWideStands ? TEXT("walker-standing") : TEXT("walker"); }
                else { bWideStill = false; WideWho = nullptr; WideKind = Found && Found->Driver ? TEXT("players-car") : Found && !Found->Route.IsEmpty() ? TEXT("traffic-car") : TEXT("standing-car"); }
            }
        }
        if (GPalmTrafficTurns >= 2 && !bBlocked)
        {

            const double HalfWidth = V.Dimensions.Y * .5, Front = GPalmTrafficTurns >= 2 ? V.Dimensions.X * .5 : double(V.Hull->GetUnscaledBoxExtent().X);
            const double Sees = T.WorldTime < V.HurryUntil ? FMath::Max(352., 250. + FMath::Square(double(V.Speed)) / 1100.) : 352.;     // in a hurry he needs longer to stop
            for (const FPalmTrafficState::FPerson& P : T.People)
            {
                if (P.bLying) continue;
                const FVector To = PH::ToUE(P.Bounds.center) - At;
                const double Ahead = FVector::DotProduct(To, Nose) - Front, Aside2 = FMath::Abs(FVector::DotProduct(To, Right));
                if (Ahead < -60. || Ahead > Sees || Aside2 > HalfWidth + double(P.Bounds.extents.x) * 100. + 12. || FMath::Abs(To.Z) > 250.) continue;
                bBlocked = true; bPersonWide = true; bHeroAhead = P.bHero; PersonAhead = float(FMath::Max(0., Ahead));
                break;
            }
        }
        const bool bPerson = bPersonWide || (bBlocked && Cast<ACharacter>(Obstacle.GetActor()) != nullptr);
        if (!bPersonWide && bBlocked && Cast<AGulfCharacter>(Obstacle.GetActor()) != nullptr) bHeroAhead = true;
        Me.BlockedFor = bBlocked && FMath::Abs(V.Speed) < 60.f ? Me.BlockedFor + Dt : FMath::Max(0.f, Me.BlockedFor - 2.f * Dt);
        Me.Why = !bBlocked ? TEXT("None") : bPerson ? TEXT("Person") : Car ? TEXT("Car") : TEXT("Thing");

        if (bBlocked && !Me.bSaw)
        {
            ++Me.Looks;
            if (bWide) ++Me.WideLooks;
            if (GPalmTrafficLog != 0)
            {
                const TCHAR* Kind = bWide ? WideKind : bPerson ? (bHeroAhead ? TEXT("hero") : TEXT("walker"))
                    : Car ? (Car->Driver ? TEXT("players-car") : !Car->Route.IsEmpty() ? TEXT("traffic-car") : TEXT("standing-car")) : TEXT("thing");
                const AActor* Seen = WideWho ? WideWho : Obstacle.GetActor();
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC look car=%s t=%.1f part=%s kind=%s by=%s gap_m=%.2f kmh=%.1f steer_deg=%.1f phase=%d at=(%.0f,%.0f) seen_at=(%.0f,%.0f)"),
                    *Me.Name, Now, bWide ? TEXT("wide") : TEXT("ball"), Kind, Car ? *Car->ModelId : Seen ? *Seen->GetName() : TEXT("-"),
                    bPersonWide ? PersonAhead * .01f : float(Obstacle.Distance) * .01f, V.Speed * .036f, FMath::RadiansToDegrees(V.Road.SteerAngle), Me.Phase, At.X, At.Y,
                    Car ? Car->GetActorLocation().X : Seen ? Seen->GetActorLocation().X : 0., Car ? Car->GetActorLocation().Y : Seen ? Seen->GetActorLocation().Y : 0.);
            }
        }
        Me.bSaw = bBlocked;

        {
            const float PersonGap = bPersonWide ? PersonAhead : float(Obstacle.Distance);
            const bool bAgainst = GPalmTrafficLook >= 2 && bBlocked && bPerson && !bHeroAhead && Me.Phase == 0 && FMath::Abs(V.Speed) < 30.f && PersonGap < 60.f;
            Me.NoseWait = bAgainst ? Me.NoseWait + Dt : 0.f;
            if (Me.NoseWait > 3.f && Now >= Me.NextTry)
            {
                Me.NextTry = Now + 8.f; Me.NoseWait = 0.f;
                FCollisionQueryParams Rear2(SCENE_QUERY_STAT(PalmTrafficRear2), false, &V);
                FHitResult Thing2;
                const FVector Tail2 = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
                const bool bBehind2 = World->SweepSingleByChannel(Thing2, Tail2, Tail2 - Nose * 220.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Rear2);
                if (!bBehind2) { Me.Phase = 1; Me.PhaseUntil = Now + 2.f; Me.bRegain = true; Me.bStraightBack = true; ++Me.BackOffs; }
                if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC backoff car=%s t=%.1f walker_gap_m=%.2f backs=%s at=(%.0f,%.0f)"), *Me.Name, Now, PersonGap * .01f,
                    bBehind2 ? TEXT("no-something-behind") : TEXT("yes"), At.X, At.Y);
            }
        }
        Me.WalkerWait = bWide && bPersonWide && bWideStill && FMath::Abs(V.Speed) < 60.f ? Me.WalkerWait + Dt : 0.f;
        if (Me.WalkerWait > 4.f)
        {
            Me.WalkerWait = 0.f; Me.PassUntil = Now + 12.f; ++Me.Passes;
            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC pass car=%s t=%.1f walker=%s walker_at=(%.0f,%.0f) at=(%.0f,%.0f)"), *Me.Name, Now,
                WideWho ? *WideWho->GetName() : TEXT("-"), WideWho ? WideWho->GetActorLocation().X : 0., WideWho ? WideWho->GetActorLocation().Y : 0., At.X, At.Y);
        }
        Me.Lead = Car && Car->TrafficPort.IsValid() ? Car->TrafficPort->Id : 0;
        Me.BlockedBy = Me.Lead;

        // The light at the end of the street. He rolls up to the line and stands there; whoever is over it already drives on, whatever it shows.
        const bool bManners = PalmBeachTraffic::GoesThrough() || (GPalmTrafficLights != 0 && PalmBeachTraffic::Active());
        const int32 Differ = GPalmTrafficTemper != 0 && PalmBeachTraffic::Active() && !bHeavy;
        if (Me.MoodFor != Differ) { Me.MoodFor = Differ; Me.Mood = Differ ? FPalmTemper::Of(Me.Id, V.ModelId) : FPalmTemper(); Me.SleepsUntil = 0.f; }
        const FPalmTemper& Mood = Me.Mood;
        double LightRoom = 1.e9;
        {
            const bool bWas = Me.bHeld;
            const int32 WasAhead = Me.LightAhead;
            Me.bHeld = false;
            Me.LightAhead = INDEX_NONE;
            if (GPalmTrafficLights != 0 && PalmBeachTraffic::Active() && Me.Phase == 0 && T.WorldTime > V.HurryUntil && FVector::DotProduct(Nose, Dir) > .8)
                for (int32 J = 0; J < ph::map::JunctionCount; ++J)
                {
                    if (!PalmBeachTraffic::HasLights(J)) continue;
                    const FVector To = PalmBeachTraffic::JunctionCentre(J) - At;
                    const double On = FVector::DotProduct(To, Dir), Room = On - PalmBeachTraffic::Reach(J) - V.Dimensions.X * .5;
                    if (On < 0. || On > 7000. || FMath::Abs(FVector::DotProduct(To, Left)) > 700.) continue;
                    const PalmLights::ELight Light = PalmLights::LightAt(PalmLights::FPlan(), T.WorldTime, 0., FVector2D(Dir));
                    const bool bRed = Light == PalmLights::ELight::Red;
                    if (WasAhead == J && Me.LineAhead >= -150.f && Room < -150. && Room > double(Me.LineAhead) - 200. && bRed) ++Me.OverRed;
                    Me.LightAhead = J;
                    Me.LineAhead = float(Room);
                    if (Room < (bWas ? -150. : -20.)) break;
                    if (bRed || (Light == PalmLights::ELight::Amber && Room > FMath::Square(double(V.Speed)) / 700.))
                    {
                        Me.bHeld = true;
                        LightRoom = FMath::Max(0., Room - 20.);
                    }
                    break;
                }
            if (Me.bHeld) Me.SleepsUntil = 0.f;
            else if (bWas && Mood.Wakes > 0.f && FMath::Abs(V.Speed) < 30.f) Me.SleepsUntil = Now + Mood.Wakes;
        }
        if (Me.bHeld && Car && Car->Driver) Me.BlockedFor = 0.f;        // the player before him waits for the light, too: how long he is in the way counts from the green on
        const auto Stands = [Clock = T.WorldTime](const FPalmTrafficCar* Whose) { return Whose && Whose->bHeld && Clock - Whose->LastWorldTime < .5; };      // at a red light: he is in nobody's way
        bool bGiveWay = false, bNoRoom = false, bGapWait = false;
        for (int32 J = 0; GPalmTrafficTurns != 0 && J < ph::map::JunctionCount && !bGiveWay; ++J)
        {

            if (PalmBeachTraffic::Active() ? PalmBeachTraffic::IsBend(J) : pt::IsBend(J)) continue;
            const FVector Centre = PalmBeachTraffic::Active() ? PalmBeachTraffic::JunctionCentre(J) : PH::ToUE(ph::map::Junctions[static_cast<std::size_t>(J)]);

            const double MineAway = FVector::Dist2D(At, Centre);
            if (MineAway > 1700. || MineAway < 1000. || FVector::DotProduct(Centre - At, Nose) <= 0.) continue;
            const bool bByWay = GPalmTrafficTurns >= 2 && Me.WayJunction == J && Me.Phase == 0;
            for (const FPalmTrafficState::FCar& Other : T.Cars)
            {
                if (Other.Car.id == Me.Id || Other.Car.speedMs < 1.f) continue;
                const FVector Theirs = PH::ToUE(Other.Car.position);
                const double TheirAway = FVector::Dist2D(Theirs, Centre);
                if (TheirAway > 1700.) continue;
                const bool bComing = FVector::DotProduct(Centre - Theirs, PH::DirToUE(Other.Car.forward)) > 0.;
                const bool bFirst = TheirAway < MineAway - 50. || (TheirAway < MineAway + 50. && Other.Car.id < Me.Id);
                const FPalmTrafficCar* Them = Other.Port.Get();
                if (Stands(Them)) continue;
                if (bByWay && Them && Them->bTaken && Them->WayJunction == J && Them->Phase == 0 && T.WorldTime - Them->LastWorldTime < 2.)
                {
                    const double Ins = FVector2D::DotProduct(Me.WayIn, Them->WayIn);
                    const bool bStraight = FVector2D::DotProduct(Me.WayIn, Me.WayOut) > .7, bTheirsStraight = FVector2D::DotProduct(Them->WayIn, Them->WayOut) > .7;
                    const bool bMerge = Ins < .7 && FVector2D::DotProduct(Me.WayOut, Them->WayOut) > .7;
                    const bool bCross = FMath::Abs(Ins) < .3 && bStraight && bTheirsStraight;
                    // Of two cars that turn, one at least to the left, the one that leaves the way the other comes in drives across the other's path.
                    const bool bAcross = !bStraight && !bTheirsStraight
                        && FMath::Min(FVector2D::CrossProduct(Me.WayIn, Me.WayOut), FVector2D::CrossProduct(Them->WayIn, Them->WayOut)) < -.7
                        && FMath::Max(FVector2D::DotProduct(Me.WayOut, Them->WayIn), FVector2D::DotProduct(Them->WayOut, Me.WayIn)) > .7;
                    const bool bLeft = FVector2D::CrossProduct(Me.WayIn, Me.WayOut) < -.7, bTheirsLeft = FVector2D::CrossProduct(Them->WayIn, Them->WayOut) < -.7;
                    const bool bOneLeft = bManners && !bMerge && ((bLeft && bTheirsStraight) || (bTheirsLeft && bStraight));
                    if (bOneLeft && Ins < -.7) continue;        // they come at each other: the one who turns looks out for the other below, and from farther off
                    if (!bMerge && !bCross && !bAcross && !(bOneLeft && FMath::Abs(Ins) < .3)) continue;
                    if (bMerge && !bCross && bStraight != bTheirsStraight)
                    {

                        if (bStraight ? TheirAway < 1000. : (TheirAway < 1000. || bComing)) { bGiveWay = true; Me.Lead = Other.Car.id; break; }
                        continue;
                    }
                    // One that waits there itself holds up nobody with a lower number: three cars could wait for each other in a ring.
                    if (Them->bWaiting && Me.Id < Them->Id && TheirAway >= 1000.) continue;
                }
                if (TheirAway < 1000. || (bComing && bFirst)) { bGiveWay = true; Me.Lead = Other.Car.id; break; }
            }
            // Who turns left lets those pass who come at him, unless they are far enough away still. The longer he waits, the smaller a gap will do.
            if (bManners && bByWay && !bGiveWay && FVector2D::CrossProduct(Me.WayIn, Me.WayOut) < -.7)
            {
                const double Seconds = FMath::Lerp(4.5, 2.7, FMath::Clamp((double(Me.LeftWait) - 6.) / 19., 0., 1.));
                for (const FPalmTrafficState::FCar& Other : T.Cars)
                {
                    const FPalmTrafficCar* Them = Other.Port.Get();
                    if (Other.Car.id == Me.Id || !Other.Car.active || Stands(Them)) continue;
                    const FVector2D To = FVector2D(PH::ToUE(Other.Car.position)) - FVector2D(Centre);
                    const double On = FVector2D::DotProduct(To, Me.WayIn), Beside2 = FVector2D::CrossProduct(Me.WayIn, To);
                    if (On < -500. || On > 6500. || Beside2 > 0. || Beside2 < -700. || FVector2D::DotProduct(FVector2D(PH::DirToUE(Other.Car.forward)), Me.WayIn) > -.7) continue;
                    const bool bDrives = Them && Them->bTaken && T.WorldTime - Them->LastWorldTime < 2.;       // one of the traffic: of the others nothing below is kept up to date
                    if (bDrives && Them->WayJunction == J && FVector2D::DotProduct(Them->WayIn, Them->WayOut) < .7) continue;      // it turns, too: see above
                    const double Fast = double(Other.Car.speedMs) * 100.;
                    if (Fast < 100. && (On > 2300. || !bDrives || Them->Still > 3.f)) continue;       // it stands
                    if (On < FMath::Max(Fast, 350.) * Seconds + 300.) { bGiveWay = bGapWait = true; Me.Lead = Other.Car.id; break; }
                }
            }
            if (bByWay && !bGiveWay)
            {

                const FVector2D Middle(Centre), Out = Me.WayOut, OutRight(-Out.Y, Out.X);
                const double Need = 700. + V.Dimensions.X;
                for (const FPalmTrafficState::FCar& Other : T.Cars)
                {
                    if (Other.Car.id == Me.Id || !Other.Car.active || !Other.Car.aiControlled || Other.Car.speedMs > 1.5f) continue;
                    const FVector2D Rel = FVector2D(PH::ToUE(Other.Car.position)) - Middle;
                    const double Along2 = FVector2D::DotProduct(Rel, Out), Beside2 = FVector2D::DotProduct(Rel, OutRight) - 163.;
                    if (Along2 < 250. || Along2 - double(Other.Car.length) * 50. > Need || FMath::Abs(Beside2) > 190.) continue;
                    bGiveWay = true; bNoRoom = true; Me.Lead = Other.Car.id;
                    break;
                }
            }
        }
        Me.LeftWait = bGapWait ? Me.LeftWait + Dt : FMath::Max(0.f, Me.LeftWait - Dt);
        if (Me.bHeld && !bBlocked && LightRoom < 300.) Me.Why = TEXT("Red");
        if (bGiveWay && !bBlocked) Me.Why = bNoRoom ? TEXT("NoRoom") : TEXT("GivingWay");
        if (bGiveWay && !Me.bWaiting) { if (bNoRoom) ++Me.NoRoom; else ++Me.Waits; }
        Me.bWaiting = bGiveWay;
        Me.LeadM = bPersonWide ? PersonAhead * .01f : bBlocked ? float(Obstacle.Distance) * .01f : 999.f;

        const FPalmTrafficCar* Theirs = Car && Car->TrafficPort.IsValid() ? Car->TrafficPort.Get() : nullptr;
        const bool bWaitsToo = Theirs && Theirs->bTaken && !Car->bDeserted && T.WorldTime - Theirs->LastWorldTime < 2.;

        const bool bOncoming = Car && FVector::DotProduct(Car->GetActorForwardVector(), Nose) < -.3;

        // Two that stand nose to flank and wait for each other: after a while either backs up to its own line.
        const bool bLocked = bManners && bWaitsToo && Theirs->BlockedBy == Me.Id && Me.BlockedFor > 14.f;
        const bool bMayRound = bLocked || !bWaitsToo || bOncoming || (Theirs->BlockedBy == Me.Id && Me.Id < Theirs->Id) || (GPalmTrafficTurns < 2 && Theirs->Still > 30.f);

        {
            const bool bSeated = Car && Car->Driver != nullptr;
            const bool bNobodys = Car && !bSeated && !bWaitsToo && !Car->bPatrolUnit && FMath::Abs(Car->Speed) < 60.f;
            const bool bInTheWay = bBlocked && FMath::Abs(V.Speed) < 60.f && (bHeroAhead || (bSeated && !Me.bHeld) || bNobodys);       // the player waits for the light like everybody
            Me.HornWait = bInTheWay ? Me.HornWait + Dt : 0.f;
            if (!bInTheWay) Me.HornsThisStand = 0;
            if (GPalmTrafficTurns >= 2 && Me.HornWait > Mood.Horn && Me.HornsThisStand < (bHeroAhead || bSeated ? 3 : 2) && Now >= Me.NextHorn)
            {
                Me.NextHorn = Now + 7.f; ++Me.HornsThisStand; bHornNow = true;
            }
            // The light is green, and the one before him sleeps.
            const bool bSleeps = Theirs && bWaitsToo && Theirs->SleepsUntil > Theirs->Now && !Me.bHeld;
            Me.NagWait = bSleeps ? Me.NagWait + Dt : 0.f;
            if (Me.NagWait > Mood.Nags && Now >= Me.NextHorn) { Me.NextHorn = Now + 7.f; bHornNow = true; }
        }

        if (bStruckBook && Me.Phase == 0 && Car && Car->Driver && FMath::Abs(Car->Throttle) > .2f) Me.NextTry = FMath::Max(Me.NextTry, Now + .25f);

        // A police car on a call that overtook somebody and now stands nose to nose with him gets no farther, and it is he who has room behind him: he stays
        // where he is while it comes at him, and when it stands he backs, those behind him first.
        bool bLaw = false;
        if (GPalmTrafficLawRoom != 0 && T.Law.Num() > 0)
        {
            bool bStuck = false;
            for (const APalmVehicle* W : T.Law)
            {
                if (W == &V || W->bCrewOut || !W->Hull || FVector::DotProduct(W->GetActorForwardVector(), Nose) > -.5) continue;
                const FVector To = W->GetActorLocation() - At, Its = W->Hull->GetUnscaledBoxExtent(), Own = V.Hull->GetUnscaledBoxExtent();
                const double Gap = FVector::DotProduct(To, Nose) - Own.X - Its.X;
                if (Gap < -80. || Gap > 2200. || FMath::Abs(To.Z) > 300. || FMath::Abs(FVector::DotProduct(To, Right)) > Own.Y + Its.Y + 40.) continue;
                bLaw = true;
                bStuck |= Gap < 850. && FMath::Abs(W->Speed) < 150.f;
            }
            // One that stays for good, because what it came for is here, he goes round in the end like everything else.
            Me.LawFor = bLaw ? Me.LawFor + Dt : 0.f;
            if (Me.LawFor > 14.f) bLaw = bStuck = false;
            Me.LawWait = bStuck && FMath::Abs(V.Speed) < 60.f ? Me.LawWait + Dt : 0.f;
            if (Me.LawWait > 1.5f && Me.Phase != 1 && Now >= Me.NextLaw)
            {
                FCollisionQueryParams RearLaw(SCENE_QUERY_STAT(PalmTrafficRearLaw), false, &V);
                FHitResult Behind2;
                const FVector Tail = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
                if (World->SweepSingleByChannel(Behind2, Tail, Tail - Nose * 220.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), RearLaw))
                {
                    Me.NextLaw = Now + .5f; Me.WantsRoomUntil = Now + 3.f; Me.bForHim = true;
                }
                else
                {
                    Me.NextLaw = Now + 3.f; Me.Phase = 1; Me.PhaseUntil = Now + 2.4f; Me.bRegain = Me.bStraightBack = true;
                    if (Me.LawBacks++ % 4 == 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_LAW room car=%s number=%u t=%.1f stood_s=%.1f at=(%.0f,%.0f)"), *Me.Name, Me.Id, Now, Me.LawWait, At.X, At.Y);
                }
            }
        }
        else Me.LawWait = Me.LawFor = 0.f;
        if (GPalmTrafficSiren != 0 && PalmBeachTraffic::Active() && T.Law.Num() > 0 && Me.Phase == 0 && Me.WayJunction == INDEX_NONE && FVector::DotProduct(Nose, Dir) > .95)
            for (const APalmVehicle* W : T.Law)
            {
                if (W == &V || W->bCrewOut || FMath::Abs(W->Speed) < 350.f) continue;
                const FVector To = W->GetActorLocation() - At;
                const double On = FVector::DotProduct(To, Dir), Same = FVector::DotProduct(W->GetActorForwardVector(), Dir);
                const bool bBehind = Same > .7 && On < -350. && On > -4500., bComes = Same < -.7 && On > 0. && On < 5500.;
                if ((!bBehind && !bComes) || FMath::Abs(To.Z) > 300. || FMath::Abs(FVector::DotProduct(To, Left)) > 750.) continue;
                if (Now > Me.SirenUntil)
                {
                    ++T.Yielded;
                    if (T.Yielded % 20 == 1) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_LAW aside car=%s number=%u t=%.1f from=%s far_m=%.0f so_far=%d"), *Me.Name, Me.Id, Now, bBehind ? TEXT("behind") : TEXT("ahead"), FMath::Abs(On) * .01, T.Yielded);
                }
                Me.SirenUntil = Now + 1.5f;
                Me.bSirenBehind = bBehind;
                Me.SirenAside = float(FMath::Clamp(PalmBeachTraffic::KerbRoom(At, Dir) - V.Dimensions.Y * .5 - 45., 0., 90.));       // no farther: beyond the line stand parked cars
                break;
            }

        const bool bLetsBack = Car && Car->Driver && Car->Throttle < -.04f && Car->Speed < 15.f;         // the player before him wants to back: no way round him now
        if (Me.Phase != 1 && Me.BlockedFor > 6.f && bBlocked && !bPerson && bMayRound && !bLetsBack && !bLaw && (!Me.bHeld || bLocked) && (!Car || FMath::Abs(Car->Speed) < 60.f) && Now >= Me.NextTry)
        {
            Me.NextTry = Now + 1.f;
            bool bFree = true;
            for (const FPalmTrafficState::FCar& Other : T.Cars)
            {
                if (Other.Car.id == Me.Id || (Car && Car->TrafficPort.IsValid() && Other.Car.id == Car->TrafficPort->Id)) continue;
                const FVector To = PH::ToUE(Other.Car.position) - At;
                const double Ahead = FVector::DotProduct(To, Nose), ToLeft = -FVector::DotProduct(To, Right);
                if (Ahead > -600. && Ahead < 4500. && ToLeft > 60. && ToLeft < 560.) { bFree = false; break; }
            }
            Me.bRegain = (bWaitsToo && bOncoming) || bLocked;

            if ((bFree || Me.bRegain) && GPalmTrafficTurns >= 2)
            {
                FCollisionQueryParams Rear0(SCENE_QUERY_STAT(PalmTrafficRear0), false, &V);
                FHitResult Thing0;
                const FVector Tail0 = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
                if (World->SweepSingleByChannel(Thing0, Tail0, Tail0 - Nose * 220.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Rear0))
                {
                    bFree = false; Me.bRegain = false; Me.NextTry = Now + 3.f;
                    Me.WantsRoomUntil = Now + 8.f; Me.bForHim = false;
                }
            }
            if ((bFree || Me.bRegain) && GPalmTrafficTurns >= 3)
            {

                if (FVector::DistSquared2D(At, Me.TryAt) > 1500. * 1500.) { Me.TryAt = At; Me.Tries = 0; }
                if (++Me.Tries > 3) { Me.Tries = 0; Me.NextTry = Now + 30.f; bFree = false; Me.bRegain = false; }
            }
            if (bFree || Me.bRegain)
            {
                Me.bStraightBack = false;
                Me.Phase = 1; Me.PhaseUntil = Now + 2.6f;
                Me.RoundLeft = (bPersonWide ? PersonAhead : float(Obstacle.Distance)) + (Car ? float(Car->Dimensions.X) : 300.f) + V.Hull->GetUnscaledBoxExtent().X + 1200.f;

                if (bStruckBook && Car) { Me.PhaseUntil = Now + 4.f; Me.StruckStraightUntil = Now + 1.4f; Me.RoundLeft += 220.f; }

                ++Me.Backs;
                if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC back car=%s t=%.1f blocked_s=%.1f by=%s at=(%.0f,%.0f)"), *Me.Name, Now, Me.BlockedFor, Me.Why, At.X, At.Y);
            }
        }
        if (Me.Phase == 1)
        {

            FCollisionQueryParams Rear(SCENE_QUERY_STAT(PalmTrafficRear), false, &V);
            FHitResult Thing;
            const FVector Tail = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
            const bool bBehind = World->SweepSingleByChannel(Thing, Tail, Tail - Nose * (Me.bStraightBack && GPalmTrafficTurns < 3 ? 120.f : 220.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Rear);
            if (bBehind || Now > Me.PhaseUntil)
            {
                Me.BlockedFor = 0.f;
                if (Me.bRegain) { Me.Phase = 0; } else { Me.Phase = 2; ++Me.Rounds; }
            }
            else
            {
                V.Throttle = V.Speed > -160.f ? -.8f : 0.f;

                V.Steering = Me.bStraightBack ? 0.f : !Me.bRegain ? .7f : (Beside > 0.f ? -.7f : .7f);

                if (bStruckBook && Now < Me.StruckStraightUntil) V.Steering = 0.f;
                if (bStruckBook && V.Speed < -230.f) V.Throttle = 1.f;

                Me.Why = TEXT("Backing"); Me.bReversing = true;
            }
        }
        if (Me.Phase != 1)
        {
            Me.bReversing = false;
            if (Me.Phase == 2)
            {
                Me.RoundLeft -= FMath::Max(0.f, V.Speed) * Dt;
                if (Me.RoundLeft <= 0.f) Me.Phase = 0;
                if (!bBlocked) Me.Why = TEXT("Round");
            }
            // A cab that lets somebody out: over to the kerb, and there it stands.
            const bool bCurb = Me.Phase == 0 && T.WorldTime < V.CurbUntil;
            const double ToCurb = bCurb ? FVector::DotProduct(V.CurbAt - At, Dir) : 0.;
            if (bCurb) Me.LeavesKerb = T.WorldTime + 2.2;
            Me.AsideTarget = Me.Phase == 2 ? 310.f : bCurb && ToCurb < 2300. ? -V.CurbAside : bCreep ? CreepAside : Now < Me.SirenUntil ? -Me.SirenAside : 0.f;
            Me.Aside = FMath::FInterpConstantTo(Me.Aside, Me.AsideTarget, Dt, 160.f);

            FVector ToCorner = V.Route[V.NextStop] - At; ToCorner.Z = 0;
            const float Pace = Me.Phase == 2 ? .7f : (ToCorner.SizeSquared2D() < FMath::Square(TurnEntry + 500.f) ? .5f : 1.f);

            bool bKeepRoom = false;
            if (GPalmTrafficTurns >= 2 && Me.Phase == 0)
            {
                const bool bAll = GPalmTrafficTurns >= 3;       // else only for the player, when he stands and wants to go backwards
                const double HalfMine = V.Dimensions.X * .5;
                for (const FPalmTrafficState::FCar& Other : T.Cars)
                {
                    const FPalmTrafficCar* Head = Other.Port.Get();
                    const APalmVehicle* const His = Other.Vehicle.Get();
                    const bool bPlayers = His && His->Driver;
                    if (!Head || Other.Car.id == Me.Id || (!bPlayers && (!Head->bTaken || T.WorldTime - Head->LastWorldTime > 2.))) continue;
                    const bool bAsks = bPlayers ? His->Throttle < -.04f && His->Speed < 15.f : Head->WantsRoomUntil > Head->Now && (bAll || Head->bForHim);
                    if (!bAsks && (bPlayers || !bAll || (Head->HornWait <= 0.f && Head->Phase == 0))) continue;
                    const FVector ToHead = PH::ToUE(Other.Car.position) - At;
                    const double Gap = FVector::DotProduct(ToHead, Nose) - HalfMine - double(Other.Car.length) * 50.;
                    if (Gap < -100. || Gap > 650. || FMath::Abs(FVector::DotProduct(ToHead, Right)) > 160.) continue;
                    bKeepRoom = true;
                    if (Gap < 300. && (bAsks || Head->HornWait > 3.f) && FMath::Abs(V.Speed) < 30.f && Now >= Me.NextTry)
                    {
                        Me.NextTry = Now + 6.f;
                        FCollisionQueryParams Rear1(SCENE_QUERY_STAT(PalmTrafficRear1), false, &V);
                        FHitResult Thing1;
                        const FVector Tail1 = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
                        if (World->SweepSingleByChannel(Thing1, Tail1, Tail1 - Nose * (bPlayers || Head->bForHim ? 120.f : 220.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Rear1))
                        {
                            Me.WantsRoomUntil = Now + 8.f; Me.bForHim = bPlayers || Head->bForHim;
                            if (Me.bForHim) Me.NextTry = Now + 2.f;
                        }
                        else
                        {
                            Me.Phase = 1; Me.PhaseUntil = Now + 2.f; Me.bRegain = true; Me.bStraightBack = true; ++Me.RoomMade;
                            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC room car=%s t=%.1f gap_m=%.1f for=%s at=(%.0f,%.0f)"), *Me.Name, Now, Gap * .01, *Head->Name, At.X, At.Y);
                        }
                    }
                    break;
                }
            }
            if (bKeepRoom && !Me.bKeepsRoom) ++Me.RoomKept;
            Me.bKeepsRoom = bKeepRoom;
            if (bKeepRoom && !bBlocked && !bGiveWay) Me.Why = TEXT("Room");

            static const bool bGap = []
            {
                int32 Gap = -1, Paces = 0, Hud = 0;
                if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficGap="), Gap)) return Gap != 0;
                FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficPaces="), Paces); FParse::Value(FCommandLine::Get(), TEXT("-PalmClipHud="), Hud);
                return Paces == 1 && Hud == 0;
            }();
            float Follow = 1.e6f;
            bool bAtEdge = false;       // who sets it is before the edge of his car at most, and not before his nose
            if (bGap && Me.Phase == 0)
            {
                const double Slow = FMath::Max(300., double(V.Road.BrakeDeceleration) * .55);
                const FVector Mine2 = V.Hull->GetUnscaledBoxExtent();
                for (const FPalmTrafficState::FCar& Other : T.Cars)
                {
                    const APalmVehicle* W = Other.Vehicle.Get();
                    if (!W || W == &V || !W->Hull) continue;
                    const FVector To = W->GetActorLocation() - At, Its = W->Hull->GetUnscaledBoxExtent();
                    const double Before = FVector::DotProduct(To, Nose);
                    if (Before <= 0. || Before > 5000. || FMath::Abs(To.Z) > 300.) continue;
                    // Askew it takes more of the width and less of the length.
                    const double Same = FVector::DotProduct(W->GetActorForwardVector(), Nose), Askew = bManners ? FMath::Sqrt(FMath::Max(0., 1. - Same * Same)) : 0.;
                    const double Wide = bManners ? Its.Y * FMath::Abs(Same) + Its.X * Askew : Its.Y, Deep = bManners ? Its.X * FMath::Abs(Same) + Its.Y * Askew : Its.X;
                    if (FMath::Abs(FVector::DotProduct(To, Right)) > Mine2.Y + Wide + 15. || (!bManners && Same < .5)) continue;
                    const double Goes = FMath::Max(0., FVector::DotProduct(W->Road.Velocity, Nose));
                    float Pace2 = float(FMath::Sqrt(Goes * Goes + 2. * Slow * FMath::Max(0., Before - Mine2.X - Deep - double(Mood.Gap))));
                    // Up to one that stands across his way he creeps, until he has it before his nose: only then does he begin to look for a way round it.
                    if (bManners && Same < .8) Pace2 = FMath::Max(Pace2, 150.f);
                    if (Pace2 < Follow) bAtEdge = FMath::Abs(FVector::DotProduct(To, Right)) > Mine2.Y + Wide - 12.;
                    Follow = FMath::Min(Follow, Pace2);
                }
                for (int32 J = 0; J < ph::map::JunctionCount; ++J)
                {
                    if (PalmBeachTraffic::Active() ? PalmBeachTraffic::IsBend(J) : pt::IsBend(J)) continue;
                    const FVector To = (PalmBeachTraffic::Active() ? PalmBeachTraffic::JunctionCentre(J) : PH::ToUE(ph::map::Junctions[static_cast<std::size_t>(J)])) - At;
                    const double Away = To.Size2D();
                    if (Away < 1000. || Away > 5000. || FVector::DotProduct(To, Nose) <= 0. || FMath::Abs(FVector::DotProduct(To, Right)) > 700.) continue;
                    Follow = FMath::Min(Follow, float(FMath::Sqrt(680. * 680. + 2. * Slow * FMath::Max(0., Away - 1700.))));
                }
            }
            // The strip before his own body is free, and still he stands: the other one is beside his way rather than in it. He creeps on, and stops for whatever comes
            // before his nose.
            const bool bEdge = GPalmTrafficEdge != 0 && bAtEdge && Me.Phase == 0 && !bBlocked && !Me.bHeld && !bGiveWay && !bKeepRoom && !bCurb && Follow < 60.f && FMath::Abs(V.Speed) < 60.f;
            if (Follow < 60.f && !bAtEdge && !bBlocked && (!Me.bHeld || LightRoom >= 300.) && !bGiveWay && !bKeepRoom && FMath::Abs(V.Speed) < 60.f) Me.Why = TEXT("Line");       // behind others that stand
            Me.EdgeWait = bEdge ? Me.EdgeWait + Dt : 0.f;
            if (Me.EdgeWait > 4.f) { Me.EdgeWait = 0.f; Me.EdgeUntil = Now + 5.f; }
            if (Now < Me.EdgeUntil && bAtEdge) Follow = FMath::Max(Follow, 170.f);
            if (bCurb) Follow = ToCurb < 25. ? 0.f : FMath::Min(Follow, float(FMath::Sqrt(2. * 260. * ToCurb)));
            if (Me.bHeld) Follow = LightRoom < 30. ? 0.f : FMath::Min(Follow, float(FMath::Sqrt(2. * 420. * LightRoom)));
            if (Now < Me.SirenUntil && Me.bSirenBehind) Follow = FMath::Min(Follow, V.TrafficSpeed * .7f);
            const float FreeSpeed = FMath::Min(Follow, V.TrafficSpeed * (T.WorldTime < V.HurryUntil ? 1.9f : Mood.Pace) * Pace * FMath::Lerp(1.f, .28f, FMath::Clamp(FMath::Abs(Turn) / 85.f, 0.f, 1.f)));
            const float TargetSpeed = bBlocked || bGiveWay || bKeepRoom || bLaw || Now < Me.SleepsUntil || T.WorldTime < V.HaltUntil || UPalmHotelLobby::Holds(V) ? 0.f : bCreep ? FMath::Min(FreeSpeed, 140.f) : FreeSpeed;

            V.Throttle = FMath::Clamp((TargetSpeed - V.Speed) / 180.f, -1.f, T.WorldTime < V.HurryUntil ? 1.f : Mood.Foot);
            if (TargetSpeed <= 0.f && V.Speed < 8.f) V.Throttle = 0.f;

            if (bStruckBook && TargetSpeed <= 0.f && V.Speed < -15.f) V.Throttle = 1.f;

        }
        Me.Lane = V.NextStop; Me.Holding = INDEX_NONE; Me.PersonM = bPerson ? Me.LeadM : 999.f;
        Me.PlacedLane = INDEX_NONE;
    }
    else
    {

        pt::SelfCar Self;
        Self.id = Me.Id; Self.instanceId = int(Me.Id);
        Self.position = Mine.position;
        Self.rotation = PH::UnityRot(V.GetActorQuat());
        Self.speedMs = Mine.speedMs;
        const float AlongSpeed = float(FVector::DotProduct(V.Road.Velocity, V.GetActorForwardVector()));
        Self.speedKmh = AlongSpeed * .036f;
        Self.length = Mine.length; Self.width = Mine.width;
        Self.wheelbase = (V.Road.FrontAxle + V.Road.RearAxle) * .01f;

        Self.steerLockDeg = FMath::Lerp(V.Road.SteeringLock, 8.f, FMath::Clamp(FMath::Abs(AlongSpeed) / 2800.f, 0.f, 1.f));
        Self.destroyed = false; Self.hasDriver = false; Self.aiControlled = true;

        const bool bNew = !Me.Driver.IsValid();
        if (bNew) Me.Driver = MakeUnique<pt::DriverState>();
        pt::DriverState& S = *Me.Driver;
        S.speedCap = V.TrafficSpeed * .01f;
        S.heavy = bHeavy;
        FPalmTrafficWorld Road{ T, Me, Self, *World, &V, Now };
        pt::Driver<FPalmTrafficWorld> Driver{ S, Self, Road, Now };
        if (bNew)
        {
            Driver.Start();
            float Along = 0.f;
            const int Lane = pt::Nearest(Self.position, Self.Forward(), Along, 60.f);
            if (Lane >= 0) { Driver.StartOnLane(Lane, Along); }
            UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC lane car=%s t=%.1f first lane=%d along_m=%.1f heavy=%d"), *Me.Name, Now, Lane, Along, S.heavy ? 1 : 0);
        }
        else if (Me.PlacedLane != INDEX_NONE)
        {
            Driver.ReleaseJunction();
            Driver.ResetForReuse();
            S.heavy = bHeavy;
            Driver.StartOnLane(Me.PlacedLane, Me.PlacedAlong);
        }
        else if (T.WorldTime - Me.LastLaneTime > 1.5)
        {

            Driver.QAForget();
            Driver.Relocalize();
            ++Me.Resumed;
            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC resumed car=%s t=%.1f after_s=%.1f lane=%d"), *Me.Name, Now, T.WorldTime - Me.LastLaneTime, S.tailLane);
        }
        Me.PlacedLane = INDEX_NONE;
        Me.LastLaneTime = T.WorldTime;

        const auto Step = Driver.Step(Dt);
        const auto Hold = [&V]() { return V.Speed > 15.f ? -.6f : (V.Speed < -15.f ? .6f : 0.f); };
        if (!Step.drives)
        {

            if (S.routeCount < 2 && Now > Me.NextLook) { Me.NextLook = Now + 2.f; Driver.Relocalize(); }
            V.Throttle = Hold(); V.Steering = 0.f;
        }
        else
        {

            V.Throttle = Step.input.handbrake || UPalmHotelLobby::Holds(V) ? Hold() : FMath::Clamp(Step.input.throttle, -1.f, 1.f);
            V.Steering = FMath::Clamp(Step.input.steer, -1.f, 1.f);
            bHornNow = Step.input.horn;
        }
        Me.RouteOffset = Driver.RouteOffset();

        if (V.Route.Num() >= 2)
        {
            const FVector At = V.GetActorLocation(), Ahead = V.GetActorForwardVector();
            double Nearest = 1.e30;
            for (int32 I = 0; I < V.Route.Num(); ++I)
            {
                const FVector A = V.Route[I], B = V.Route[(I + 1) % V.Route.Num()];
                if (FVector::DotProduct((B - A).GetSafeNormal2D(), Ahead) < .3) continue;
                const double Away = FMath::PointDistToSegmentSquared(FVector(At.X, At.Y, A.Z), A, B);
                if (Away < Nearest) { Nearest = Away; V.NextStop = (I + 1) % V.Route.Num(); }
            }
        }

        Me.Why = WhyText(S.why); Me.Lane = S.curLane; Me.Holding = S.holding; Me.Lead = S.leadCar; Me.LeadM = S.leadDist; Me.PersonM = S.pedDist;
        Me.Aside = S.bypass * 100.f; Me.AsideTarget = S.bypassTarget * 100.f; Me.BlockedFor = S.blockedTime; Me.bReversing = Now < S.reverseUntil;
        const bool bRound = S.bypassTarget != 0.f;
        if (bRound && !Me.bRound)
        {
            ++Me.Rounds;
            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC round car=%s t=%.1f aside_m=%.1f for_m=%.0f at=(%.0f,%.0f)"), *Me.Name, Now, S.bypassTarget, S.bypassLeft, V.GetActorLocation().X, V.GetActorLocation().Y);
        }
        Me.bRound = bRound;
        if (S.stuckCount != Me.Backs)
        {
            Me.Backs = S.stuckCount;
            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC back car=%s t=%.1f count=%d at=(%.0f,%.0f)"), *Me.Name, Now, S.stuckCount, V.GetActorLocation().X, V.GetActorLocation().Y);
        }
        if (S.nextRelocalize != Me.PrevNextRelocalize)
        {
            Me.PrevNextRelocalize = S.nextRelocalize; ++Me.LanesFound;
            if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC lane car=%s t=%.1f found lane=%d off_m=%.1f at=(%.0f,%.0f)"), *Me.Name, Now, S.tailLane, Me.RouteOffset, V.GetActorLocation().X, V.GetActorLocation().Y);
        }
    }

    if (bHornNow && !Me.bHorn)
    {
        ++Me.Honks;
        float Volume = 0.f;
        if (GPalmTrafficHorn != 0)
        {
            const APlayerController* Player = World->GetFirstPlayerController();
            if (Player && Player->PlayerCameraManager)
            {
                const float Away = float(FVector::Dist(Player->PlayerCameraManager->GetCameraLocation(), V.GetActorLocation()));
                Volume = Away < 13000.f ? .6f : 0.f;                  // UPalmSound makes it fainter with the distance
                if (Volume > 0.f) V.PlayCue(TEXT("car_horn_short"), Volume);
            }
        }
        if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC horn car=%s t=%.1f why=%s volume=%.2f at=(%.0f,%.0f)"),
            *Me.Name, Now, Me.Why, Volume, V.GetActorLocation().X, V.GetActorLocation().Y);
    }
    Me.bHorn = bHornNow;

    {
        const FVector At = V.GetActorLocation();
        const double Moved = FVector::Dist2D(At, Me.At);
        if (!bFresh && Moved < 3000.) Me.Metres += float(Moved) * .01f;
        Me.At = At; Me.Kmh = V.Speed * .036f;

        if (PalmBeachTraffic::Active())
        {
            FVector Wheels[4]; float Support[4]; int32 Count = 0;
            for (const auto& Wheel : V.RoadWheels)
            {
                if (Count >= 4) break;
                Wheels[Count] = V.GetActorTransform().TransformPositionNoScale(Wheel.Rest - FVector(0., 0., double(V.GroundOffset)));
                Support[Count] = Wheel.SupportNormal.IsZero() ? -1.e6f : float(Wheel.SupportPoint.Z);
                ++Count;
            }
            const FVector Box = V.Hull ? V.Hull->GetUnscaledBoxExtent() : FVector(V.Dimensions.X * .43, V.Dimensions.Y * .43, 0.);
            PalmBeachTraffic::Watch(Me.Id, Me.Name, Wheels, Support, Count, Me.Still, T.Clock, At, V.GetActorForwardVector(), FVector2D(Box.X, Box.Y));
        }

        const double FromStart = FVector::Dist2D(At, Me.StartAt);
        if (FromStart > 3000.) Me.bFar = true;
        else if (Me.bFar && FromStart < 400.) { Me.bFar = false; ++Me.Laps; Me.LastLapAt = T.Clock; }

        if (Me.Still < 1.f) Me.StandLogged = 0.f;
        else if (Me.Still > 60.f && Me.StandLogged == 0.f)
        {
            Me.StandLogged = Me.Still;
            UE_LOG(LogTemp, Warning, TEXT("PALM_TRAFFIC standing car=%s t=%.1f still_s=%.0f why=%s lane=%d holding=%d lead=%u lead_m=%.1f at=(%.0f,%.0f)"),
                *Me.Name, Now, Me.Still, Me.Why, Me.Lane, Me.Holding, Me.Lead, Me.LeadM, At.X, At.Y);
        }
    }
    T.FrameCycles += FPlatformTime::Cycles64() - Began;
    return true;
}

bool UPalmTrafficSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UPalmTrafficSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    State = MakeShared<FPalmTrafficState>();

    int32 Value = 0;
    const UPalmTrafficSettings* File = GetDefault<UPalmTrafficSettings>();
    if (File && File->Loaded != 0)
    {
        State->Source = TEXT("config");
        CVarPalmTraffic->Set(FMath::Clamp(File->TrafficDefault, 0, 2), ECVF_SetByProjectSetting);
        CVarPalmTrafficCount->Set(File->Count, ECVF_SetByProjectSetting);
        CVarPalmTrafficHeavyShare->Set(File->HeavyShare, ECVF_SetByProjectSetting);
        CVarPalmTrafficTurns->Set(File->Turns, ECVF_SetByProjectSetting);
        CVarPalmTrafficLook->Set(File->Look, ECVF_SetByProjectSetting);
    }
    bool bAsked = false;
    const FString Environment = FPlatformMisc::GetEnvironmentVariable(TEXT("PALM_TRAFFIC")).TrimStartAndEnd();
    if (Environment.IsNumeric()) { Value = FCString::Atoi(*Environment); State->Source = TEXT("environment"); bAsked = true; }
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTraffic="), Value)) { State->Source = TEXT("commandline"); bAsked = true; }
    if (bAsked) CVarPalmTraffic->Set(FMath::Clamp(Value, 0, 2), ECVF_SetByCommandline);

    const auto Lesser = [](const TCHAR* EnvironmentName, const TCHAR* Switch, IConsoleVariable* Variable)
    {
        int32 Number = 0;
        const FString Text = FPlatformMisc::GetEnvironmentVariable(EnvironmentName).TrimStartAndEnd();
        bool bGiven = Text.IsNumeric();
        if (bGiven) { Number = FCString::Atoi(*Text); }
        if (FParse::Value(FCommandLine::Get(), Switch, Number)) { bGiven = true; }
        if (bGiven) { Variable->Set(Number, ECVF_SetByCommandline); }
    };
    Lesser(TEXT("PALM_TRAFFIC_ROAM"), TEXT("-PalmTrafficRoam="), &*CVarPalmTrafficRoam);
    Lesser(TEXT("PALM_TRAFFIC_SEED"), TEXT("-PalmTrafficSeed="), &*CVarPalmTrafficSeed);
    Lesser(TEXT("PALM_TRAFFIC_LOG"), TEXT("-PalmTrafficLog="), &*CVarPalmTrafficLog);
    Lesser(TEXT("PALM_TRAFFIC_HORN"), TEXT("-PalmTrafficHorn="), &*CVarPalmTrafficHorn);
    Lesser(TEXT("PALM_TRAFFIC_VALVE"), TEXT("-PalmTrafficValve="), &*CVarPalmTrafficValve);
    Lesser(TEXT("PALM_TRAFFIC_TURNS"), TEXT("-PalmTrafficTurns="), &*CVarPalmTrafficTurns);
    Lesser(TEXT("PALM_TRAFFIC_LOOK"), TEXT("-PalmTrafficLook="), &*CVarPalmTrafficLook);
    Lesser(TEXT("PALM_TRAFFIC_BUS"), TEXT("-PalmTrafficBus="), &*CVarPalmTrafficBus);
    Lesser(TEXT("PALM_TRAFFIC_COUNT"), TEXT("-PalmTrafficCount="), &*CVarPalmTrafficCount);
    float Share = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficHeavy="), Share)) CVarPalmTrafficHeavyShare->Set(Share, ECVF_SetByCommandline);
    float Entry = 0.f;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmTrafficEntry="), Entry)) CVarPalmTrafficEntry->Set(Entry, ECVF_SetByCommandline);

    PalmBeachTraffic::Begin(InWorld);
    if (PalmBeachTraffic::Active()) GPalmTrafficHeavyShare = PalmBeachTraffic::HeavyShare();

    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC start value=%d source=%s driver=%s bus=%d roam=%d seed=%d valve=%d lanes=%d junctions=%d lights=%s through=%d rest=%d count=%d heavy_share=%.2f turns=%d look=%d"),
        GPalmTraffic, *State->Source, GPalmTraffic == 0 ? TEXT("as-before") : GPalmTraffic == 1 ? TEXT("corner-repaired") : TEXT("lane"),
        GPalmTrafficBus, GPalmTrafficRoam, GPalmTrafficSeed, GPalmTrafficValve, ph::map::LaneCount, ph::map::JunctionCount, GPalmTrafficLights != 0 && PalmBeachTraffic::Active() ? TEXT("on") : TEXT("off"), PalmBeachTraffic::GoesThrough() ? 1 : 0, GPalmTrafficRest, GPalmTrafficCount, GPalmTrafficHeavyShare, GPalmTrafficTurns, GPalmTrafficLook);
}

void UPalmTrafficSubsystem::Deinitialize()
{

    PalmBeachTraffic::End();

    State.Reset();
    Super::Deinitialize();
}

bool UPalmTrafficSubsystem::IsTickable() const
{

    if (PalmBeachTraffic::Active() && GPalmTraffic != 0 && State.IsValid()) return true;

    return GPalmTraffic != 0 && State.IsValid() && State->Driven.Num() > 0;
}

TStatId UPalmTrafficSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmTrafficSubsystem, STATGROUP_Tickables);
}

void UPalmTrafficSubsystem::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (GPalmTraffic == 0 || !State.IsValid()) return;

    if (PalmBeachTraffic::Active() && GetWorld()) FPalmTrafficCar::BeachPump(*GetWorld(), *State);

    if (PalmBeachTraffic::Active() && GetWorld()) FPalmTrafficCar::Struck(*GetWorld(), *State);
    if (PalmBeachTraffic::Active() && GetWorld()) FPalmTrafficCar::Follow(*GetWorld(), *State);
    if (PalmBeachTraffic::Active() && GetWorld()) FPalmTrafficCar::Gather(*GetWorld(), *State);

    FPalmTrafficState& T = *State;
    if (T.Clock < T.NextSummary) return;
    T.NextSummary = T.Clock + 20.;
    int32 Cars = 0, Moving = 0, Honks = 0, Rounds = 0, Backs = 0, LanesFound = 0, Resumed = 0, MinLaps = MAX_int32, Lapped = 0, Standing = 0, Waits = 0, NoRoom = 0, RoomKept = 0, RoomMade = 0, Looks = 0, WideLooks = 0, Passes = 0, BackOffs = 0, Held = 0, OverRed = 0, LawBacks = 0;
    float Kmh = 0.f, Longest = 0.f, Metres = 0.f, WorstLeft = 0.f, WorstRight = 0.f;
    const FPalmTrafficCar* Stander = nullptr;
    for (const TWeakPtr<FPalmTrafficCar>& Weak : T.Driven)
    {
        const TSharedPtr<FPalmTrafficCar> Car = Weak.Pin();
        if (!Car.IsValid() || T.WorldTime - Car->LastWorldTime > 2.) continue;
        if (Car->bStands) { ++Standing; continue; }
        ++Cars; Kmh += Car->Kmh; Metres += Car->Metres;
        if (Car->Kmh > 1.f) ++Moving;
        Honks += Car->Honks; Rounds += Car->Rounds; Backs += Car->Backs; LanesFound += Car->LanesFound; Resumed += Car->Resumed;
        Waits += Car->Waits; NoRoom += Car->NoRoom; RoomKept += Car->RoomKept; RoomMade += Car->RoomMade;
        Looks += Car->Looks; WideLooks += Car->WideLooks; Passes += Car->Passes; BackOffs += Car->BackOffs;
        Held += Car->bHeld; OverRed += Car->OverRed; LawBacks += Car->LawBacks;
        MinLaps = FMath::Min(MinLaps, Car->Laps);
        if (T.Clock - Car->LastLapAt < 600.) ++Lapped;
        if (Car->Still > Longest) { Longest = Car->Still; Stander = Car.Get(); }
        if (GPalmTrafficLog != 0) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC   car=%s kmh=%.1f m=%.0f laps=%d lane=%d why=%s still_s=%.1f holding=%d aside_cm=%.0f lead_m=%.1f honks=%d rounds=%d backs=%d lanes_found=%d replaced=%d left_of_line_m=%.2f right_of_line_m=%.2f at=(%.0f,%.0f)"),
            *Car->Name, Car->Kmh, Car->Metres, Car->Laps, Car->Lane, Car->Why, Car->Still, Car->Holding, Car->Aside, Car->LeadM, Car->Honks, Car->Rounds,
            Car->Backs, Car->LanesFound, Car->Replaced, Car->WorstLeft, Car->WorstRight, Car->At.X, Car->At.Y);
        WorstLeft = FMath::Max(WorstLeft, Car->WorstLeft); WorstRight = FMath::Max(WorstRight, Car->WorstRight);
        Car->WorstLeft = Car->WorstRight = 0.f;
    }
    const double ToMs = FPlatformTime::GetSecondsPerCycle64() * 1000.;
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC t=%.0f value=%d cars=%d at_its_stop=%d moving=%d mean_kmh=%.1f m_driven=%.0f least_laps=%d lapped_in_10_min=%d longest_stand_s=%.1f stander=%s why=%s honks=%d rounds=%d backs=%d lanes_found=%d resumed=%d replaced=%d left_of_line_m=%.2f right_of_line_m=%.2f step_ms_per_frame=%.3f worst_frame_ms=%.3f frames=%d roam=%d wanted=%d made=%d woken=%d asleep=%d turns=%d waits=%d no_room=%d room_kept=%d room_made=%d look=%d looks=%d wide_looks=%d walkers_passed=%d backed_off=%d held=%d over_red=%d rested=%d near_him=%d gathered=%d law_backs=%d in_picture=%d"),
        T.Clock, GPalmTraffic, Cars, Standing, Moving, Cars ? Kmh / Cars : 0.f, Metres, Cars ? MinLaps : 0, Lapped, Longest, Stander ? *Stander->Name : TEXT("-"),
        Stander ? Stander->Why : TEXT("-"), Honks, Rounds, Backs, LanesFound, Resumed, T.Replaced, WorstLeft, WorstRight,
        T.CostFrames ? double(T.CostSum) * ToMs / T.CostFrames : 0., double(T.CostMax) * ToMs, T.CostFrames, GPalmTrafficRoam, T.Wanted, T.Made, T.Woken, T.Asleep.Num(), GPalmTrafficTurns, Waits, NoRoom, RoomKept, RoomMade, GPalmTrafficLook, Looks, WideLooks, Passes, BackOffs, Held, OverRed, T.Rested, T.NearHim, T.Gathered, LawBacks, T.InPicture);
    T.Rested = 0;
    T.CostSum = T.CostMax = 0; T.CostFrames = 0;
}

FString UPalmTrafficSubsystem::Describe(const UObject* WorldContext)
{
    const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
    const UPalmTrafficSubsystem* Subsystem = World ? World->GetSubsystem<UPalmTrafficSubsystem>() : nullptr;
    FString Out = FString::Printf(TEXT("{\"value\":%d,\"roam\":%d,\"seed\":%d,\"cars\":["), GPalmTraffic, GPalmTrafficRoam, GPalmTrafficSeed);
    double Clock = 0.;
    uint32 PlayerCar = 0;
    int32 Listed = 0, Replaced = 0;
    if (Subsystem && Subsystem->State.IsValid())
    {
        const FPalmTrafficState& T = *Subsystem->State;
        Clock = T.Clock;
        Listed = T.Cars.Num();
        Replaced = T.Replaced;
        for (const FPalmTrafficState::FCar& Entry : T.Cars) { if (Entry.Car.hasDriver) { PlayerCar = Entry.Car.id; } }
        bool bFirst = true;
        for (const TWeakPtr<FPalmTrafficCar>& Weak : T.Driven)
        {
            const TSharedPtr<FPalmTrafficCar> Car = Weak.Pin();
            if (!Car.IsValid()) continue;
            Out += FString::Printf(TEXT("%s{\"name\":\"%s\",\"display\":\"%s\",\"number\":%u,\"driven\":%s,\"x\":%.1f,\"y\":%.1f,\"kmh\":%.2f,\"m\":%.1f,\"laps\":%d,\"lane\":%d,\"why\":\"%s\",")
                TEXT("\"still_s\":%.2f,\"holding\":%d,\"aside_m\":%.2f,\"aside_target_m\":%.2f,\"lead\":%u,\"lead_m\":%.2f,\"person_m\":%.2f,\"blocked_s\":%.2f,")
                TEXT("\"honks\":%d,\"rounds\":%d,\"backs\":%d,\"lanes_found\":%d,\"resumed\":%d,\"junctions\":%d,\"replaced\":%d,\"horn\":%s,\"reversing\":%s,\"off_lane_m\":%.2f}"),
                bFirst ? TEXT("") : TEXT(","), *Car->Name, *Car->Display, Car->Id, T.WorldTime - Car->LastWorldTime < 2. ? TEXT("true") : TEXT("false"),
                Car->At.X, Car->At.Y, Car->Kmh, Car->Metres, Car->Laps, Car->Lane, Car->Why, Car->Still, Car->Holding, Car->Aside * .01f, Car->AsideTarget * .01f,
                Car->Lead, Car->LeadM, Car->PersonM, Car->BlockedFor, Car->Honks, Car->Rounds, Car->Backs, Car->LanesFound, Car->Resumed, Car->Granted, Car->Replaced,
                Car->bHorn ? TEXT("true") : TEXT("false"), Car->bReversing ? TEXT("true") : TEXT("false"), Car->RouteOffset);
            bFirst = false;
        }
    }
    int32 Wanted = 8, Made = 0, Woken = 0, Asleep = 0;
    if (Subsystem && Subsystem->State.IsValid()) { Wanted = Subsystem->State->Wanted; Made = Subsystem->State->Made; Woken = Subsystem->State->Woken; Asleep = Subsystem->State->Asleep.Num(); }
    Out += FString::Printf(TEXT("],\"t\":%.2f,\"player_car\":%u,\"cars_listed\":%d,\"replaced\":%d,\"wanted\":%d,\"made\":%d,\"woken\":%d,\"asleep\":%d}"), Clock, PlayerCar, Listed, Replaced, Wanted, Made, Woken, Asleep);

    if (PalmBeachTraffic::Active()) { Out.LeftChopInline(1); Out += TEXT(",\"beach\":") + PalmBeachTraffic::Describe() + TEXT("}"); }

    return Out;
}
