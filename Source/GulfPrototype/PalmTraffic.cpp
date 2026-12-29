#include "PalmTraffic.h"
#include "PalmCarPaint.h"
#include "PalmCityState.h"
#include "PalmDrivers.h"
#include "PalmVehicle.h"
#include "PalmMantisPawn.h"
#include "PalmCrossingRoom.h"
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
#include "PalmTrackBerth.h"
#include "PalmTrafficAhead.h"
#include "PalmTrafficManners.h"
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

int32 GPalmTrafficAhead = 1;
FAutoConsoleVariableRef CVarPalmTrafficAhead(TEXT("palm.Traffic.Ahead"), GPalmTrafficAhead,
    TEXT("1 = the drivers look along their lane. For a car that stands there for good, or somebody who stands in the street, they slow down in time, signal, let those pass who come the other way, and drive round it; ")
    TEXT("they keep to the right for one who comes round something towards them or on the wrong side of the street, brake for people on foot from afar, and a cab looks beside it before it leaves the kerb. 0 = they see three and a half metres, as before."));
int32 GPalmTrafficJam = 1;
FAutoConsoleVariableRef CVarPalmTrafficJam(TEXT("palm.Traffic.Jam"), GPalmTrafficJam,
    TEXT("1 = of cars that wait for each other in a ring one gives in: he drives on, or backs. And one that has stood for 24 s where the player does not see it goes on in another street. 0 = each for himself, as before, and 45 s."));

int32 GPalmTrafficForesee = 1;
FAutoConsoleVariableRef CVarPalmTrafficForesee(TEXT("palm.Traffic.Foresee"), GPalmTrafficForesee,
    TEXT("With palm.Traffic.Ahead: 1 = they ease off for a red light, a queue or a corner from forty metres on and brake evenly, and set off one after another; at a crossing without lights they work out from afar who is there first: ")
    TEXT("the side street lets the main one go, who turns left those who come at him, and nobody drives in who cannot get out; who turns lets those on foot cross. 0 = they brake at the last, as before."));
int32 GPalmTrafficOvertake = 1;
FAutoConsoleVariableRef CVarPalmTrafficOvertake(TEXT("palm.Traffic.Overtake"), GPalmTrafficOvertake,
    TEXT("With palm.Traffic.Ahead: 1 = who has to dawdle behind somebody signals, looks who comes and who is beside him, and passes on the left; the other one keeps to the right and eases off. 0 = he stays behind, as before."));
int32 GPalmTrafficHazard = 1;
FAutoConsoleVariableRef CVarPalmTrafficHazard(TEXT("palm.Traffic.Hazard"), GPalmTrafficHazard,
    TEXT("With palm.Traffic.Ahead: 1 = they see a car that was hit or left in the street from farther off, pass it slowly and with room to spare, slow down for it on the other side of the street too, sound the horn less, ")
    TEXT("and who stands long before a street that is full takes another one. 0 = as before."));
int32 GPalmTrafficPullOver = 1;
FAutoConsoleVariableRef CVarPalmTrafficPullOver(TEXT("palm.Traffic.PullOver"), GPalmTrafficPullOver,
    TEXT("With palm.Traffic.Siren: 1 = for a police car with its siren on they pull over as far as there is room and stand until it is by, and nobody drives into a crossing that it comes to. 0 = they only keep to the right, as before."));
int32 GPalmTrafficNear = 1;
FAutoConsoleVariableRef CVarPalmTrafficNear(TEXT("palm.Traffic.Near"), GPalmTrafficNear,
    TEXT("1 = every driver has a list of the cars round him, made anew three times a second, and feels for posts before his nose twenty times a second. 0 = he goes through all the cars of the town every frame, as before."));

int32 GPalmTrafficThink = 1;
FAutoConsoleVariableRef CVarPalmTrafficThink(TEXT("palm.Traffic.Think"), GPalmTrafficThink,
    TEXT("1 = a driver whom one sees from close by makes up his mind thirty times a second, one farther off twenty times, one whom nobody sees ten times and at a crossing twenty; in between he keeps his foot and his hands where they are, and they take turns. ")
    TEXT("0 = in every frame, and those far off in every other one (palm.Traffic.Rest), as before."));

int32 GPalmTrafficGawk = 1;
FAutoConsoleVariableRef CVarPalmTrafficGawk(TEXT("palm.Traffic.Gawk"), GPalmTrafficGawk,
    TEXT("1 = now and then one who has come past an accident pulls over behind it, puts his hazard lights on, gets out for a look back at it and drives on; one at a time, and only where one sees it. 0 = they all drive on, as before."));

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
int32 GPalmTrafficBerthGoesIn = 1;
FAutoConsoleVariableRef CVarPalmTrafficBerthGoesIn(TEXT("palm.Map.Traffic.BerthGoesIn"), GPalmTrafficBerthGoesIn,
    TEXT("1: a driver who is already in the way of a crawler rolls on as far to the side as there is street, also where that is not quite enough, and stands only then. 0: he stands wherever he happens to be. Default 1."));
int32 GPalmTrafficBerthBeyond = 1;
FAutoConsoleVariableRef CVarPalmTrafficBerthBeyond(TEXT("palm.Map.Traffic.BerthBeyond"), GPalmTrafficBerthBeyond,
    TEXT("1: who makes way for a crawler in a crossing, where nobody knows the kerb, goes by the kerbs of the street behind him and of the one beyond, and the nearer of both counts. 0: he keeps as far to the right as he was, also into a narrower street. Default 1."));
int32 GPalmTrafficBerthStands = 1;
FAutoConsoleVariableRef CVarPalmTrafficBerthStands(TEXT("palm.Map.Traffic.BerthStands"), GPalmTrafficBerthStands,
    TEXT("1: where a crawler fills the lane of a driver, so that there is no room for both however far he goes over, he brakes on his way to the side and stands when it is there. 0: he drives on towards it. Default 1."));
int32 GPalmTrafficBerthLog = 0;
FAutoConsoleVariableRef CVarPalmTrafficBerthLog(TEXT("palm.Map.Traffic.BerthLog"), GPalmTrafficBerthLog,
    TEXT("1: whoever makes way for a crawler says at each look what room he sees, and ten times a second where he is, how fast he wants to go and what holds him. Default 0."));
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
    float HeldRoom = 1.e6f;         // cm to where he stands for it
    float PastLine = 0.f;           // so far over the line he may wait, once he had to roll on out of the way of a crawler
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
    float ConvoyUntil = -1.f, ConvoySpace = 0.f;
    float LawFor = 0.f;             // seconds he has had one before him
    int32 LawBacks = 0;
    double LeavesKerb = -1.;        // so long he signals to the left: he pulls out again
    float CurbWait = 0.f;           // seconds he has waited at the kerb for a gap
    double StoodSince = 0.;         // when it last moved, by the clock of the world
    PalmAhead::FPlan Plan;          // what stands in his lane farther on, and how he gets past it
    float GoesUntil = 0.f;          // it is his turn: so long he gives way to nobody
    float BoxWait = 0.f;            // seconds he has waited for something in the middle of the crossing
    int32 PassedCars = 0, PassedFoot = 0, MadeRoom = 0, LetOne = 0, GaveIn = 0;
    float PassWait = 0.f, PassWaitMost = 0.f;       // seconds he has waited before things he passed, all in all and the longest
    float Owed = 0.f;               // seconds he has not looked about for
    float Every = 0.f, NextThought = -1.f;      // how long he leaves it at that, and when he looks about again

    PalmManners::FCrossing Crossing;            // the next one on his way
    PalmManners::FPass Pass;                    // one who dawdles before him, and how he gets by
    float LetsBy = -1.f, RightRoom = 0.f, NextRight = 0.f;      // somebody passes him: so long he keeps to the right, and by so many cm; when he looks again how many there are
    uint32 BehindId = 0;                        // the one he drives behind, how far before him and how fast
    float BehindRoom = 0.f, BehindGoes = 0.f;
    float StartsAt = 0.f;                       // when he sets off: a moment after the one before him
    bool bFootDown = false;                     // on the brake, for the lamps
    float FootFor = 0.f, FootSince = 0.f, FootAt = -1.f;        // seconds the pedal has said something else than that, since when it is so, and when this was last asked
    float CornerPace = 450.f, CornerTill = -1.f;    // how fast he takes the corner before him, or the one he is in
    float FullFor = 0.f, NextDetour = 0.f;      // seconds he has stood because the street he wants into is full
    bool bPullsOver = false, bWasOver = false, bFelt = false;
    bool bMadeWay = false;          // for a police car, on whichever side it comes
    float Out = 0.f;            // cm to the left of his own line, where he is and not where he wants to be
    float NextFeel = 0.f, NextTouch = 0.f;      // when he feels before his nose again, and when it is counted again whether two of them stand in each other
    float KerbWait = 0.f;                       // seconds he has stood there since it was by, for those who come up in the lane
    TArray<uint16> Near, Close;                 // places in the list of cars: those within a street's length of him, and those he could touch in a moment
    float NearTill = -1.f;
    uint32 NearOf = 0;
    float YieldsIn = -1.f, YieldPace = 0.f, YieldsFor = 0.f;    // he is beside his lane yet, and one from its other side goes in before him: till when, how fast, and how long he has stood for that
    int32 WasIn = INDEX_NONE;
    int32 Overtook = 0, LetBy = 0, GaveWay = 0, PulledOver = 0, Detours = 0, Crossed = 0, HardStops = 0;
    float HardFor = 0.f;
    float HornWait = 0.f, NextHorn = 0.f;
    int32 HornsThisStand = 0;

    FVector2D HurtAt = FVector2D::ZeroVector;   // an accident that is beside him just now, or was a moment ago
    uint32 HurtId = 0, GawksAt = 0;             // its number, and that of the last one he has made up his mind about
    float HurtTill = -1.f, NextGawk = 0.f;
    enum class EGawk : uint8 { No, Likes, Stops, Out } Gawk = EGawk::No;       // he would like a look at it; he stops at the kerb for it; somebody has got out

    // On the brake from the first touch, and off it when he has been so for a moment: the lamps do not flutter while he only keeps his distance.
    void Foot(float Pedal, float Speed, float Dt)
    {
        const bool bOn = Speed > 15.f ? Pedal < (bFootDown ? 0.f : -.07f) : Speed < -15.f ? Pedal > .12f : Pedal < .05f;
        FootAt = Now;
        FootFor = bOn != bFootDown ? FootFor + Dt : 0.f;
        if (bOn == bFootDown || !(bOn ? FootFor > .12f || (Speed > 15.f && Pedal < -.25f) : Now - FootSince > .3f && FootFor > (Pedal > .2f ? .1f : .5f))) return;
        bFootDown = bOn; FootFor = 0.f; FootSince = Now;
    }

    // He is somewhere else all at once: nothing he had in mind about the others holds any more.
    void Forgets()
    {
        Crossing = PalmManners::FCrossing(); Pass = PalmManners::FPass();
        ConvoyUntil = -1.f; ConvoySpace = 0.f;
        Gawk = EGawk::No;
        LetsBy = NearTill = CornerTill = HurtTill = -1.f; RightRoom = NextRight = StartsAt = FullFor = HardFor = 0.f; BehindId = 0; WasIn = INDEX_NONE;
        bPullsOver = bWasOver = bFelt = false; YieldsIn = -1.f; YieldsFor = 0.f;
    }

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

    static bool Stays(const APalmVehicle& X, const FPalmTrafficCar& Port, bool bHis, double Clock);
    static void LooksAhead(FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const UWorld& World, const FVector& At, const FVector& Dir, double Beside, double ToCorner);
    static uint32 InTheBox(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& Centre, double Reach);
    static bool Besides(const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, bool bPushes, bool* bGoesBefore = nullptr);
    static bool Hurt(const APalmVehicle& X, const FPalmTrafficCar& Port, double Clock);
    static void NearBy(FPalmTrafficCar& Me, const FPalmTrafficState& T, const FVector& At);
    static double RoomRight(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, double Most, double Ahead);
    static uint32 LetsFirst(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T);
    static uint32 ExitFull(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T);
    static uint32 LeftOver(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T);
    static bool LaneTaken(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside);
    static double FootAcross(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At);
    static void Overtakes(FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, double ToCorner);
    static bool Detour(FPalmTrafficCar& Me, APalmVehicle& V, const FPalmTrafficState& T);
    static bool CanBack(const APalmVehicle& V, const FPalmTrafficState& T, double Room);
    static float ThinksEvery(const FPalmTrafficState& T, const FVector& At, bool bCrossing);
    static void Unjam(FPalmTrafficState& T);
};

struct FPalmTrafficState
{
    struct FCar { TSharedPtr<FPalmTrafficCar> Port; pt::OtherCar Car; TWeakObjectPtr<APalmVehicle> Vehicle; };
    struct FOther { pt::ForeignBody Body; pt::Box Bounds; };
    struct FPerson { ph::EntityId Id = ph::kNoEntity; pt::Box Bounds; bool bLying = false; bool bHero = false; bool bStill = false; const ACharacter* Who = nullptr; };

    TArray<FCar> Cars;
    TArray<FOther> Foreign;
    TArray<FPerson> People;
    TWeakObjectPtr<APalmVehicle> Pursued;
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
    FVector Eye = FVector::ZeroVector, Look = FVector::ForwardVector;       // the camera, and where it looks
    double Sees = -1.;                      // the cosine of half of what it takes in
    int32 Rested = 0;
    double NextGawk = 0.;                   // when the next one may stop for a look at an accident
    int32 DroveOn = 0, Gawked = 0;          // who did not, since the last one who did; and those who did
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
    double NextUnjam = 0.;
    int32 Rings = 0;
    TArray<uint32> Order;           // the numbers of the cars as they stand in Cars
    uint32 Layout = 0;              // goes up when that changes: what anybody has noted down about places in Cars is worth nothing then
    double NextHorn = 0.;           // one horn at a time where nobody is to blame
    double FlowFrom = 0.;
    int32 FlowCrossed = 0, Touches = 0;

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

// The cars round him: those on his list, or all there are.
struct FPalmTrafficNear
{
    const FPalmTrafficState& T;
    const TArray<uint16>* List = nullptr;
    FPalmTrafficNear(const FPalmTrafficState& In, const FPalmTrafficCar& Me, bool bClose = false) : T(In), List(Me.NearTill >= Me.Now && Me.NearOf == In.Layout ? (bClose ? &Me.Close : &Me.Near) : nullptr) {}
    struct FAt
    {
        const FPalmTrafficNear& Of;
        int32 I;
        const FPalmTrafficState::FCar& operator*() const { return Of.T.Cars[Of.List ? int32((*Of.List)[I]) : I]; }
        FAt& operator++() { ++I; return *this; }
        bool operator!=(const FAt& O) const { return I != O.I; }
    };
    FAt begin() const { return {*this, 0}; }
    FAt end() const { return {*this, List ? List->Num() : T.Cars.Num()}; }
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
        Me.Phase = 0; Me.BlockedFor = 0.f; Me.Aside = 0.f; Me.RoundLeft = 0.f; Me.Plan = PalmAhead::FPlan(); Me.Forgets();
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
        // It comes there at speed: not right before somebody on foot.
        if (GPalmTrafficAhead != 0)
            for (const FPalmTrafficState::FPerson& P : T.People)
            {
                const ph::Vec3 To = P.Bounds.center - Spot;
                const float On = To.x * L.dir.x + To.z * L.dir.z, Off = FMath::Abs(To.x * L.dir.z - To.z * L.dir.x);
                if (On > -4.f && On < 24.f && Off < 2.5f) { bClear = false; break; }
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
        Me.Phase = 0; Me.BlockedFor = 0.f; Me.Aside = 0.f; Me.RoundLeft = 0.f; Me.Plan = PalmAhead::FPlan(); Me.Forgets();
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
        Me.StartAt = Place; Me.bFar = false; Me.Still = 0.f; Me.SleepsUntil = 0.f; Me.bHeld = false; Me.PastLine = 0.f;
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
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BERTH_RULES goes_in=%d beyond=%d stands=%d variables=palm.Map.Traffic.BerthGoesIn,palm.Map.Traffic.BerthBeyond,palm.Map.Traffic.BerthStands"),
            GPalmTrafficBerthGoesIn, GPalmTrafficBerthBeyond, GPalmTrafficBerthStands);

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
    const PalmAhead::FPlan* const Plan = V.TrafficPort.IsValid() && V.TrafficPort->Plan.Step == PalmAhead::EStep::Passes ? &V.TrafficPort->Plan : nullptr;
    for (double Gone = 0.; Gone <= Long; Gone += Step)
    {
        Out.Add(At);
        if (FVector2D::DistSquared(FVector2D(V.Route[Stop]), At) < Entry * Entry || FVector2D::DotProduct(At - From, Dir) > Length - 40.) { Stop = (Stop + 1) % Corners; Side(); }
        FVector2D To = From + Dir * FMath::Clamp(FVector2D::DotProduct(At - From, Dir) + 700., 0., Length) - At;
        if (Plan && Stop == V.NextStop && FVector2D::DotProduct(Plan->Far - At, Dir) > 0.) To += FVector2D(Dir.Y, -Dir.X) * double(Plan->Side);
        const double Turn = FMath::Clamp(FMath::Atan2(FVector2D::CrossProduct(Nose, To), FVector2D::DotProduct(Nose, To)), -Step / 430., Step / 430.);
        Nose = Nose.GetRotated(FMath::RadiansToDegrees(Turn));
        At += Nose * Step;
    }
    return true;
}

bool FPalmTrafficPort::Brakes(const APalmVehicle& V)
{
    if (const FPalmTrafficCar* const Me = V.TrafficPort.Get(); GPalmTrafficForesee != 0 && Me && V.IsInTraffic() && Me->Now - Me->FootAt < .3f) return Me->bFootDown;
    return V.Speed > 15.f ? V.Throttle < -.25f : V.Speed < -15.f ? V.Throttle > .12f : V.Throttle < .05f;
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
    if (Me.Plan.Step != PalmAhead::EStep::None && FMath::Abs(Me.Plan.Side) > 90.f && !Me.bHeld)       // out round it, and back in
        return (Me.Plan.Side > 0.f) == (Me.Plan.Step != PalmAhead::EStep::Returns) ? -1 : 1;
    if (Me.Pass.Step != PalmManners::EPass::None) return Me.Pass.Step == PalmManners::EPass::Back ? 1 : -1;     // out past one who dawdles, and back in
    if (Me.bPullsOver && Me.Now < Me.SirenUntil) return 1;
    if (Me.bWasOver) return -1;         // and out from the kerb again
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
    // Whom he passes just now is between him and the kerb: a cab that is hailed there would drive into its side.
    if (Me.Pass.Step != PalmManners::EPass::None || (GPalmTrafficHazard != 0 && Me.Plan.Step == PalmAhead::EStep::Passes)) return false;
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

// It stands there and will not drive off by itself. bHis: the player sits in it.
bool FPalmTrafficCar::Stays(const APalmVehicle& X, const FPalmTrafficCar& Port, bool bHis, double Clock)
{
    const double Stood = Clock - Port.StoodSince;
    if (Port.StoodSince <= 0. || Stood < 1.) return false;
    if (X.bDeserted) return true;
    if (bHis) return Stood > 3.;
    if (!Port.StruckRoute.IsEmpty()) return Stood > 6.;
    if (X.bPatrolUnit && X.bResponding) return X.bCrewOut;
    if (X.Route.IsEmpty()) return true;
    // One of the traffic that waits for nothing one can see.
    return Stood > 20. && Port.bTaken && !Port.bHeld && !Port.bWaiting && Port.Lead == 0 && Port.Phase == 0 && Port.Plan.Step == PalmAhead::EStep::None;
}

// Farther on than his nose: what stands in his lane and stays there, how he gets past it and whether he may go; who comes at him and needs a part of his lane;
// who is on foot in his way. Beside: cm he is to the left of his line, ToCorner: cm to the end of this side of his round.
void FPalmTrafficCar::LooksAhead(FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const UWorld& World, const FVector& At, const FVector& Dir, double Beside, double ToCorner)
{
    using namespace PalmAhead;
    FPlan& P = Me.Plan;
    const float Now = Me.Now;
    const bool bNear = FVector::DistSquared2D(At, T.Eye) < 15000. * 15000.;
    const FVector2D Way(Dir), ToLeft(Dir.Y, -Dir.X), Own(V.Dimensions.X * .5, V.Dimensions.Y * .5);
    const double Speed = FMath::Max(0., double(V.Speed)), Straight = FVector::DotProduct(V.GetActorForwardVector(), Dir), Slow = FMath::Max(300., double(V.Road.BrakeDeceleration * V.Road.StopShare()) * .55);
    const bool bPasses = P.Step == EStep::Passes, bWaits = P.Step == EStep::Waits;
    P.NextLook = Now + (bNear ? .1f : .3f);
    P.FootUntil = -1.f;

    TArray<FOther, TInlineAllocator<32>> Others;
    FOther Twin;                    // one that comes round the same thing on its other side, and wants into the same lane behind it
    double Shy = 0., ShyPace = 1.e6, Narrow = 1.e9, NarrowTill = 0., Gape = 1.e6;
    float NarrowStood = 0.f;
    uint32 NarrowId = 0, Lets = 0, BackFor = 0;
    double BackBy = 0.;
    double TracksEdge = 0., TracksOff = 0., TracksComes = 0., TracksAt = 0., TracksDrift = 0.;        // the near side of a crawler that comes at him, how far it is, what his flank has to it, and how fast it comes over to his side
    bool bTracks = false;
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (!X || X == &V || !Each.Port.IsValid() || !Each.Car.active) continue;
        const FVector To = X->GetActorLocation() - At;
        const double On = FVector::DotProduct(To, Dir);
        if (On < -4500. || On > 9000. || FMath::Abs(FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside) > 900. || FMath::Abs(To.Z) > 300.) continue;
        const FVector2D Its(X->GetActorForwardVector());
        FOther O;
        O.Span = SpanOf(FVector2D(To), Its, FVector2D(X->Dimensions.X * .5, X->Dimensions.Y * .5), Way, Beside);
        O.Goes = FVector2D::DotProduct(FVector2D(X->Road.Velocity), Way);
        if (FVector2D::DotProduct(Its, Way) > .3) O.Goes = FMath::Max(O.Goes, -50.);      // one that backs a little before him does not come the other way
        O.Id = Each.Car.id; O.bHis = Each.Car.hasDriver; O.bStays = Stays(*X, *Each.Port, O.bHis, T.WorldTime);
        if (GPalmTrafficHazard != 0 && FMath::Abs(X->Speed) < 120.f && O.Span.To > -Own.X - 200. && O.Span.From < Own.X + 5500. && Hurt(*X, *Each.Port, T.WorldTime))
        {
            // An accident: his foot off the gas from afar, and slowly past it, on whichever side of the street it is.
            O.bHurt = O.Span.Meets(0., Own.Y + 90.);
            if (O.bHurt || X->bDeserted || X->Road.Crash.LastHit > T.WorldTime - 45.)
            {
                Gape = FMath::Min(Gape, StopsIn(O.Span.From - Own.X - 450., double(Me.Mood.Brake), double(Me.Mood.Gapes) * (O.bHurt ? 1. : 1.25)));
                if (O.Span.To < Own.X * .6 && Each.Port->Gawk < EGawk::Stops) { Me.HurtAt = FVector2D(X->GetActorLocation()); Me.HurtId = O.Id; Me.HurtTill = Now + 3.f; }
            }
        }
        Others.Add(O);
        if (bPasses && GPalmTrafficHazard != 0 && X->IsInTraffic() && O.Goes > 60. && (Each.Port->Plan.Step == EStep::Passes || Each.Port->Plan.Step == EStep::Returns) && double(Each.Port->Plan.Side) * double(P.Side) < 0.
            && (O.Span.Left + O.Span.Right) * double(P.Side) < 0. && O.Span.To > -Own.X - 150. && O.Span.From < Own.X + 350.) Twin = O;
        // Already on the way in, or the queue stood and moves again: the same. Whose middle is ahead goes first, and the other one stays where he is till then.
        if (P.Step == EStep::Returns && GPalmTrafficHazard != 0 && X->IsInTraffic() && Each.Port->Phase == 0 && O.Goes > -50. && FVector2D::DotProduct(Its, Way) > .8 && FMath::Abs(Beside) > 60. && FMath::Abs(Each.Port->Out) > 60.f && Beside * double(Each.Port->Out) < 0.
            && (O.Span.From + O.Span.To > 1. || (O.Span.From + O.Span.To > -1. && O.Id < Me.Id)) && O.Span.From < Own.X + 120. + FMath::Max(0., Speed - O.Goes))
        {
            Me.YieldsIn = Now + (bNear ? .3f : .5f);
            Me.YieldPace = float(FMath::Max(0., O.Goes - 150.));
        }
        if (FVector2D::DotProduct(Its, Way) > -.7 || O.Span.To < -Own.X) continue;
        const double Between = O.Span.From - Own.X, Clear = O.Span.Right - Own.Y;
        const FPlan& Theirs = Each.Port->Plan;
        const bool bDrives = X->IsInTraffic() && T.WorldTime - Each.Port->LastWorldTime < 2.;       // left by its driver, or taken by the player, it comes round nothing any more, whatever it was about
        // Stopped on his way round it he waits again, but he is over the middle of the street all the same.
        const bool bRounds = Theirs.Step == EStep::Passes || (GPalmTrafficHazard != 0 && Theirs.Step == EStep::Waits && Each.Port->Out > 140.f);
        if (bDrives && Theirs.Side > 100.f && Straight > .9 && !bPasses && (bRounds || (Theirs.Step == EStep::Waits && Theirs.Stood > 2.5f)))
        {
            // It is about to come round something, or stands behind that: so far on he can stop short of it, if he still can.
            const double Room = FVector2D::DotProduct(Theirs.Far - FVector2D(At), Way) - Own.X - X->Dimensions.X - 450.;
            if (Room < Narrow && Room < 4000. && Room > (P.Lets == O.Id || (GPalmTrafficHazard != 0 && P.Lets != 0) ? -200. : Speed < 60. ? -80. : Speed * Speed / (2. * Slow) * 1.15 + 60.)) { Narrow = Room; NarrowId = O.Id; NarrowTill = O.Span.From; NarrowStood = bRounds ? 1.e3f : Theirs.Stood; }
        }
        if (GPalmTrafficHazard != 0 && bDrives && bRounds && Theirs.Side > 100.f && Each.Port->Out > 140.f && !bPasses && (P.Lets == O.Id ? Speed < 400. : Speed < 60. && Each.Port->Still > 2.f) && Between > 0. && Between < 1600. && O.Span.Meets(0., Own.Y + 20.))
        {
            // Half round it that one stands before his nose, and behind it the others have closed up: he takes himself back until it has room to come out, and stays there till it is by.
            const double Short = Own.X + X->Dimensions.X + 350. - FVector2D::DotProduct(Theirs.Far - FVector2D(At), Way);
            if (Short > BackBy) { BackBy = Short; BackFor = O.Id; }
        }
        if (bDrives && ((bRounds && Theirs.Side > 100.f) || Each.Port->Aside > 100.f || Each.Port->Phase == 2))
        {
            // It is on its way round something and has a part of this half of the street: a little to the right, and slowly.
            if (Between > 5000.) continue;
            Shy = FMath::Max(Shy, FMath::Clamp(130. - Clear, 0., 60.));
            if (Between < 2600.) ShyPace = FMath::Min(ShyPace, Clear < 15. && Between > 0. ? StopsIn(Between - 350., Slow) : Clear < 60. ? 330. : 560.);
        }
        else if (X->IsTracked() && O.Span.Right + O.Span.Left > -120. && !bPasses && Straight > .84 && Between < 8500. && (Between > 0. || Now < P.ShyUntil) && O.Span.Meets(0., Own.Y + 20.))
        {
            // A crawler, and it is wider than its half of the street. He goes by what its driver asks of it, so he has begun before it has got up speed, and he
            // rolls until his tail is in as well: one that stops halfway over stands across its way.
            const auto* const Tank = Cast<APalmMantisPawn>(X);
            const double Comes = FMath::Min(O.Goes, Tank ? FVector2D::DotProduct(Its, Way) * double(Tank->TrackApproach()) : 0.);
            const double Meets = Between / FMath::Max(1., Speed - Comes);
            // Once he is going over, and there is room, he goes through with it, also if the crawler stops: he would only pull in again right before it.
            const bool bKeeps = P.bTracks && P.bFits && !P.bFull && Now < P.ShyUntil && Comes < 60.;
            if ((Comes > -150. && !bKeeps) || Meets > 5.) continue;
            Shy = FMath::Max(Shy, FMath::Clamp(Own.Y + 80. - O.Span.Right, 60., 260.));
            bTracks = true;
            TracksDrift = Tank ? -FVector2D::DotProduct(Its, ToLeft) * double(Tank->TrackApproach()) : 0.;
            TracksEdge = O.Span.Right; TracksComes = -Comes; TracksAt = Between;
            TracksOff = O.Span.Right - FPalmTrackBerth::Flank(Beside, Straight, FVector2D::DotProduct(FVector2D(V.GetActorForwardVector()), ToLeft), Own.X, Own.Y);
            P.bHorn |= O.bHis && Meets < 3.;
        }
        else if (!X->IsInTraffic() && O.Goes < -250. && Straight > .9 && !bPasses && Between < 8500. && (Between > 0. || Now < P.ShyUntil) && O.Span.Meets(0., Own.Y + 20.))
        {
            // It comes at him on his own side of the street: over to the right until it is by, as far as there is street. He must roll for that, so he stops only at the last.
            const double Meets = Between / (Speed - O.Goes);
            if (Meets > 5.) continue;
            if (O.Span.Right + O.Span.Left > -120.) Shy = FMath::Max(Shy, FMath::Clamp(Own.Y + 80. - O.Span.Right, 60., 260.));
            ShyPace = FMath::Min(ShyPace, O.Span.Right - Beside - Own.Y > 20. ? 560. : Meets < 1. ? 0. : 500.);
            P.bHorn |= O.bHis && Meets < 3.;
        }
    }
    P.Gape = float(Gape); P.GapeUntil = Gape < 1.e5 ? Now + .5f : -1.f;
    bool bFull = false;
    if (Narrow < 1.e8)
    {
        // He lets it through if it comes already, if it has stood there for long because all drive on who come this way, or if he would only come to stand beside it.
        for (const FOther& O : Others) bFull |= O.Goes > -60. && O.Goes < 150. && O.Span.From > Own.X && O.Span.From < NarrowTill + 2. * Own.X + 200. && O.Span.Meets(0., Own.Y);
        if (bFull && P.FullSince < 0.f) P.FullSince = Now;
        bFull &= Now - P.FullSince < 20.f;
        const bool bLets = Now < P.LetsTill;
        if (NarrowStood < 1.e3f && NarrowStood > 9.f && !bLets && Now > P.NextLet) { P.LetsTill = Now + 9.f + float(Narrow / FMath::Max(400., Speed)); P.NextLet = P.LetsTill + 20.f; ++Me.LetOne; }
        if (NarrowStood >= 1.e3f || bFull || Now < P.LetsTill) { ShyPace = FMath::Min(ShyPace, StopsIn(Narrow, Slow * .8)); Lets = NarrowId; }
    }
    if (BackFor != 0)
    {
        ShyPace = 0.; Lets = BackFor;
        if (BackBy > 60. && Me.Still > 2.5f && Me.Phase == 0 && Now >= P.NextBack)
        {
            P.NextBack = Now + 1.5f;
            if (FPalmTrafficCar::CanBack(V, T, 200.)) { Me.Phase = 1; Me.PhaseUntil = Now + FMath::Clamp(float(BackBy) / 150.f + .8f, 1.4f, 9.f); Me.bRegain = Me.bStraightBack = true; ++Me.LetOne; }
            else { Me.WantsRoomUntil = Now + 3.f; Me.bForHim = true; }
        }
    }
    P.Lets = Lets;
    if (!bFull && Narrow > 1.e8) P.FullSince = -1.f;
    if (ShyPace < 1.e6 || Shy > 0.)
    {
        const double Kerb = PalmBeachTraffic::KerbRoom(At - FVector(ToLeft * Beside, 0.), Dir);
        // Where nobody knows the kerb he goes by what he knew a moment ago, or he would stop for a gap in the map with his tail out.
        const double Unknown = GPalmTrafficBerthGoesIn != 0 && bTracks && P.bTracks && Now < P.ShyUntil ? FMath::Max(60., double(P.Shy)) : 60.;
        double Behind = 0., Beyond = 0.;       // the kerbs before and after the crossing he is in
        if (Kerb <= 0. && bTracks && GPalmTrafficBerthBeyond != 0)
            for (double Off = 400.; Off <= 3600. && !FPalmTrackBerth::Between(Behind, Beyond); Off += 400.)
            {
                const FVector OnLine = At - FVector(ToLeft * Beside, 0.);
                if (Behind <= 0.) Behind = PalmBeachTraffic::KerbRoom(OnLine - Dir * Off, Dir);
                if (Beyond <= 0.) Beyond = PalmBeachTraffic::KerbRoom(OnLine + Dir * Off, Dir);
            }
        const bool bKnows = Kerb > 0. || FPalmTrackBerth::Between(Behind, Beyond);
        Shy = FMath::Min(Shy, Kerb > 0. ? FMath::Max(0., Kerb - Own.Y - 40.) : FPalmTrackBerth::Room(Behind, Beyond, Own.Y, Unknown));
        const double ShyByKerb = Shy;
        for (const FOther& O : Others)        // the parked cars at the kerb
            if (FMath::Abs(O.Goes) < 60. && O.Span.Left < -Own.Y && O.Span.To > -Own.X && O.Span.From < Own.X + 2500.) Shy = FMath::Min(Shy, FMath::Max(0., -O.Span.Left - Own.Y - 25.));
        bool bFits = false, bFills = false;
        if (bTracks)
        {
            Shy = FPalmTrackBerth::Berth(TracksEdge, Shy, Own.Y);
            // Out past somebody, or on his way to the kerb, he does not go over for it yet: then he stops for it as he always did.
            const bool bOutYet = Me.Pass.Step == PalmManners::EPass::Beside || (Me.Pass.Step == PalmManners::EPass::Back && Me.Pass.bOut);
            // One that comes slantwise takes the room away as he looks at it. He holds back for that, unless it is upon him already.
            const bool bStays = TracksDrift < 110. || (P.bTracks && P.bFits && Now < P.ShyUntil && TracksAt < 1.2 * FMath::Max(1., Speed + TracksComes));
            const bool bCan = !bOutYet && Me.Phase == 0 && T.WorldTime >= V.CurbUntil;
            bFits = bCan && bStays && FPalmTrackBerth::Fits(TracksEdge, Shy, Own.Y);
            // He is in its way as it is, and only rolling brings a car to the side.
            const bool bGoesIn = GPalmTrafficBerthGoesIn != 0 && !bFits && bCan && FPalmTrackBerth::GoesIn(TracksOff, Beside, Shy, bStays);
            bFills = GPalmTrafficBerthStands != 0 && bKnows && FPalmTrackBerth::Full(TracksEdge, Shy, Own.Y, TracksDrift, FMath::Max(0., TracksAt) / FMath::Max(1., Speed + TracksComes), P.bFull && Now < P.ShyUntil);
            // Beside the one he passes he goes on, and faster, if that brings him in before it is there.
            bool bThrough = false;
            if (bOutYet && !bFills && GPalmTrafficBerthGoesIn != 0)
                for (const FOther& O : Others)
                    if (O.Id == Me.Pass.What) bThrough = FPalmTrackBerth::GetsBy(O.Span.To + Own.X + FPalmTrackBerth::Tail(O.Goes), O.Goes, .5 * (Speed + double(Me.Pass.Fast)), TracksAt, TracksComes);
            if (GPalmTrafficBerthLog != 0)
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BERTH_SEES number=%u beside=%.0f shy=%.0f kerb=%.0f by_kerb=%.0f edge=%.0f off=%.0f drift=%.0f comes=%.0f ahead=%.0f speed=%.0f out=%d stays=%d fits=%d goes_in=%d t=%.2f y=%.0f behind=%.0f beyond=%.0f full=%d through=%d"),
                    Me.Id, Beside, Shy, Kerb, ShyByKerb, TracksEdge, TracksOff, TracksDrift, TracksComes, TracksAt, Speed, int32(bOutYet), int32(bStays), int32(bFits), int32(bGoesIn), Now, At.Y, Behind, Beyond, int32(bFills), int32(bThrough));
            bFits |= bGoesIn;
            ShyPace = FMath::Min(ShyPace, bFits ? FMath::Min(FPalmTrackBerth::Pace(TracksAt, TracksComes, Beside + Shy, TracksOff), TracksComes < 150. ? 560. : 1000.)
                : bThrough ? double(Me.Pass.Fast) : TracksEdge - Beside - Own.Y > 20. ? 560. : TracksAt < FMath::Max(1., Speed + TracksComes) ? 0. : 500.);
            if (bFills) ShyPace = FMath::Min(ShyPace, FPalmTrackBerth::Stands(TracksAt, TracksComes));
            if (!P.bTracks || Now > P.ShyUntil)
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BERTH car=%s number=%u beside=%.0f shy=%.0f edge=%.0f gap=%.0f ahead=%.0f kmh=%.1f pace=%.0f fits=%d t=%.2f at=(%.0f,%.0f) full=%d"),
                    *Me.Name, Me.Id, Beside, Shy, TracksEdge, TracksOff, TracksAt, Speed * .036, ShyPace, int32(bFits), Now, At.X, At.Y, int32(bFills));
        }
        P.bTracks = bTracks; P.bFits = bFits; P.bFull = bFills; P.TracksClear = bTracks ? float(TracksOff) : 1.e6f;
        if (Now > P.ShyUntil && bNear) ++Me.MadeRoom;
        P.Shy = float(Shy); P.ShyPace = float(ShyPace); P.ShyUntil = Now + .5f;
    }

    const double Path = bPasses ? double(P.Side) : 0.;
    double Foot = 1.e9;
    bool bWalker = false;       // somebody walks where he would pull in again
    const auto Before = [&](double From, double Goes, bool bMan = false, bool bLies = false)
    {
        if (From >= Foot) return;
        Foot = From;
        P.Foot = FVector2D(At) + Way * From; P.FootGoes = float(FMath::Max(0., Goes)); P.FootUntil = Now + .45f;
        P.bFootMan = bMan; P.bFootLies = bLies;
    };
    for (const FPalmTrafficState::FPerson& Each : T.People)
    {
        const FVector To = PH::ToUE(Each.Bounds.center) - At;
        const double On = FVector::DotProduct(To, Dir), Side = FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside;
        if (On < -Own.X || On > 4500. || FMath::Abs(Side) > 600. || FMath::Abs(To.Z) > 250.) continue;
        const double R = Each.bLying ? 70. : double(Each.Bounds.extents.x) * 100.;
        const FVector2D Moves(Each.Who && !Each.bLying ? Each.Who->GetVelocity() : FVector::ZeroVector);
        FOther O;
        O.Span = {On - R, On + R, Side - R, Side + R};
        O.Id = Each.Id; O.bFoot = true; O.bHis = Each.bHero;
        const bool bWalks = Moves.SizeSquared() > 35. * 35., bRoundHim = bPasses && O.Id == P.What;
        if (bWalks)
        {
            // Who walks into his way counts as in it a second and a half before he is.
            const double Across = FVector2D::DotProduct(Moves, ToLeft), Soon = FMath::Clamp((On - Own.X) / FMath::Max(300., Speed), .5, 1.5);
            if (Across > 0.) O.Span.Left += Across * Soon; else O.Span.Right += Across * Soon;
            bWalker |= O.Span.To > -Own.X - 60. && O.Span.From < Own.X + 150. && O.Span.Meets(0., Own.Y + 20.);
        }
        if (!bWalks || bRoundHim) { O.bStays = true; Others.Add(O); }       // he whom he drives round just now does not walk out of his mind
        if (O.Span.To > Own.X && (bWalks || !bRoundHim) && (O.Span.Meets(Path, Own.Y + 25.) || (Shy > 80. && O.Span.Meets(-Shy, Own.Y + 25.)))) Before(O.Span.From, 0., !bWalks, Each.bLying);
    }
    for (const FPalmTrafficState::FOther& Each : T.Foreign)
    {
        const FVector To = PH::ToUE(Each.Bounds.center) - At;
        const double On = FVector::DotProduct(To, Dir);
        if (On < -Own.X || On > 5000. || FMath::Abs(FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside) > 600. || FMath::Abs(To.Z) > 250.) continue;
        FOther O;
        O.Span = SpanOf(FVector2D(To), FVector2D(1., 0.), FVector2D(Each.Bounds.extents.z, Each.Bounds.extents.x) * 100., Way, Beside);
        O.Goes = FVector::DotProduct(PH::DirToUE(Each.Body.velocity), Dir) * 100.;
        O.Id = Each.Body.id;
        const FPalmTrafficCar* const Port = T.Find(Each.Body.id);
        O.bStays = Port && Port->StoodSince > 0. && T.WorldTime - Port->StoodSince > 3.;
        Others.Add(O);
        if (O.Goes > -60. && O.Span.To > Own.X && !(bPasses && O.Id == P.What) && O.Span.Meets(Path, Own.Y + 15.)) Before(O.Span.From + 200., O.Goes);
    }

    // The nearest in his lane, and all that stands so close beyond it that there is no going back between.
    const FOther* First = nullptr;
    for (const FOther& O : Others)
    {
        if (bPasses && !O.bStays) continue;
        if (O.Goes < -60. || O.Span.To < (bPasses ? -Own.X - 60. : Own.X * .6) || O.Span.From > FMath::Min(ToCorner, bPasses ? Own.X + 1400. : 1.e6)) continue;
        if (!O.Span.Meets(0., Own.Y + (bPasses || bWaits ? 20. : 10.) + (O.bFoot ? 20. : 0.))) continue;
        if (!First || O.Span.From < First->Span.From) First = &O;
    }
    if (bPasses && !First)
    {
        if (bWalker) { P.Pace = 320.f; return; }
        // He is past it. Or it has driven off, and may be beside him still: then not back in, but behind it or before it.
        const FOther* Next = nullptr;
        for (const FOther& O : Others) if (!O.bFoot && O.Span.Meets(0., Own.Y + 10.) && O.Span.To > -Own.X - 100. && O.Span.From < Own.X + 150.) Next = &O;
        if (!Next && Twin.Id != 0) Next = &Twin;        // whoever of the two is ahead goes in first, and it knows that, too
        if (!Next) { P.Step = EStep::Returns; P.Until = Now + 2.2f; P.What = 0; }
        else { P.What = Next->Id; P.Pace = Next->Goes > 60. && Next->Span.From + Next->Span.To > 0. ? float(FMath::Max(0., Next->Goes - 250.)) : 900.f; }
        return;
    }
    const auto Nothing = [&P, bPasses] { if (P.Step == EStep::Waits || bPasses) { P.Step = EStep::None; P.What = 0; } };
    if (!First || (!bPasses && (!First->bStays || Straight < .9 || First->Span.From > Own.X + 1400. + Speed * (First->bHurt ? 4.4 : 3.2) || (First->bHis && !First->bFoot && Me.bHeld)))) { Nothing(); return; }
    FSpan Thing = First->Span;
    for (bool bMore = true; bMore;)
    {
        bMore = false;
        for (const FOther& O : Others)
            if (O.bStays && O.Span.To > Thing.To && O.Span.From < Thing.To + 2. * Own.X + 450. && O.Span.From < ToCorner && O.Span.Meets(0., Own.Y + 10.)) { Thing.Take(O.Span); bMore = true; }
    }

    // By how much on either side, and whether the street goes so far there.
    const double Berth = First->bFoot ? 100. : First->bHurt && P.Stood < 3.f ? 75. : 40., ByLeft = Thing.Left + Berth + Own.Y, ByRight = Thing.Right - Berth - Own.Y;
    const FVector Middle = At + Dir * ((Thing.From + Thing.To) * .5) - FVector(ToLeft * Beside, 0.), Edge = Middle + FVector(ToLeft * (ByLeft + Own.Y + 10.), 0.);
    double MostRight = PalmBeachTraffic::KerbRoom(Middle, Dir) - Own.Y - 35.;
    bool bAtCrossing = false;       // the player may wait there to turn: he gets more time
    for (int32 J = 0; J < ph::map::JunctionCount; ++J)
    {
        const double Away = FVector::Dist2D(PalmBeachTraffic::JunctionCentre(J), Middle);
        if (Away < PalmBeachTraffic::Reach(J)) MostRight = 170.;
        bAtCrossing |= !PalmBeachTraffic::IsBend(J) && Away < PalmBeachTraffic::Reach(J) + 900.;
    }
    const bool bCorner = ToCorner < Thing.To + Own.X + 400.;       // he turns right behind it
    const bool bLeftIs = PalmBeachTraffic::OnCarriageway(Edge.X, Edge.Y) && (ByLeft < 130. || !bCorner), bRightIs = -ByRight <= MostRight && (ByRight > -130. || !bCorner);
    if (!bLeftIs && !bRightIs) { if (!bPasses || Thing.From - Own.X > 250.) Nothing(); return; }       // beside it already he drives on
    const bool bPressed = P.Stood > 4.f + Me.Mood.Horn * 1.5f || T.WorldTime < V.HurryUntil;        // he has waited long enough: a narrow gap will do, slowly
    const auto PaceBy = [&](double Side) { return First->bFoot ? 320. : First->bHurt ? FMath::Min(bPressed ? 330. : 700., double(Me.Mood.Gapes)) : FMath::Abs(Side) < 130. ? 900. : bPressed ? 330. : 700.; };
    const auto Free = [&](double Side)
    {
        if (Me.bHeld && double(Me.LineAhead) + Own.X < Thing.To + 2. * Own.X + 100.) return false;     // the light is red, and beyond it there is no room to wait
        return IsFree(Others, Thing, Side, Beside, Own, Speed, PaceBy(Side), bPressed ? 22. : 60.);
    };
    const auto Set = [&](double Side)
    {
        P.What = First->Id; P.bFoot = First->bFoot; P.bHim = First->bHis;
        P.Side = float(Side); P.Pace = float(PaceBy(Side));
        const FVector2D OnLine = FVector2D(At) - ToLeft * Beside;
        P.Near = OnLine + Way * Thing.From; P.Far = OnLine + Way * Thing.To;
    };
    if (bPasses)
    {
        const bool bLeft = P.Side > 0.f;
        const double Side = bLeft ? FMath::Max(double(P.Side), ByLeft) : FMath::Min(double(P.Side), ByRight);
        // Somebody comes after all, and he is not beside it yet: he waits.
        if (Thing.From - Own.X > 250. && !Free(Side)) { P.Step = EStep::Waits; P.bFree = false; P.StopAt = 420.f; }
        Set(Side);
        return;
    }
    const bool bLeftFree = bLeftIs && Free(ByLeft), bRightFree = bRightIs && Free(ByRight);
    const bool bShorter = -ByRight < ByLeft - 20.;
    const bool bRight = bRightIs && (!bLeftIs || (bRightFree != bLeftFree ? bRightFree : bShorter));
    const double Side = bRight ? ByRight : ByLeft, Room = Thing.From - Own.X;
    if (P.Step != EStep::Waits || P.What != First->Id) P.Stood = 0.f;
    P.Step = EStep::Waits;
    P.Need = First->bHis ? (First->bFoot || FMath::Abs(Side) > 130. ? 2.5f + Me.Mood.Horn : 0.f) + (bAtCrossing && !First->bFoot ? 8.f : 0.f) : First->bFoot ? 2.5f : 0.f;
    P.bFree = (bRight ? bRightFree : bLeftFree) && P.Stood >= P.Need;
    P.StopAt = First->bFoot ? 460.f : FMath::Abs(Side) < 130. ? 330.f : First->bHis ? 460.f : FMath::Abs(Side) < 330. ? 680.f : 780.f;
    P.Swing = float(FMath::Clamp(FMath::Abs(Side - Beside) * 1.65, 120., 620.));
    Set(Side);
    if (!P.bFree || Room > 900. + Speed * 1.7 || Room < double(P.Swing)) return;

    // Out he goes, if no post or hedge is there of which the cars know nothing. Only what stops a man counts: a volume that everybody walks through is a static thing, too.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficPast), false, &V);
    FCollisionResponseContainer Solid(ECR_Ignore);
    Solid.SetResponse(ECC_WorldStatic, ECR_Block);
    const FVector Beside2 = Middle + FVector(ToLeft * Side, 75. - double(V.GroundOffset));
    if (World.OverlapBlockingTestByChannel(Beside2, Dir.ToOrientationQuat(), ECC_Pawn, FCollisionShape::MakeBox(FVector((Thing.To - Thing.From) * .5 + 150., Own.Y + 10., 35.)), Query, FCollisionResponseParams(Solid)))
    {
        P.Step = EStep::None; P.What = 0; P.NextLook = Now + 1.5f;
        return;
    }
    P.Step = EStep::Passes; P.Tight = 0.f;
    ++(First->bFoot ? Me.PassedFoot : Me.PassedCars);
    Me.PassWait += P.Stood; Me.PassWaitMost = FMath::Max(Me.PassWaitMost, P.Stood);
    if (bNear) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_PASS car=%s number=%u what=%s side_cm=%.0f waited_s=%.1f room_m=%.1f kmh=%.1f t=%.1f at=(%.0f,%.0f)"), *Me.Name, Me.Id,
        First->bFoot ? (First->bHis ? TEXT("him") : TEXT("foot")) : First->bHis ? TEXT("his-car") : TEXT("car"), Side, P.Stood, Room * .01, V.Speed * .036f, Now, At.X, At.Y);
}

// Something stands in the middle of the crossing on his way over it: its number. If he goes straight on and has a plan for it he drives round it, as anywhere.
uint32 FPalmTrafficCar::InTheBox(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& Centre, double Reach)
{
    TArray<FVector2D> Way;
    const bool bTurns = FVector2D::DotProduct(Me.WayIn, Me.WayOut) < .7;
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (!X || X == &V || !Each.Car.active || Each.Car.speedMs > 1.f || (Each.Car.id == Me.Plan.What && !bTurns) || !Each.Port.IsValid() || T.WorldTime - Each.Port->StoodSince < .7) continue;
        const FVector2D Its(X->GetActorLocation()), Nose(X->GetActorForwardVector());
        if (FVector2D::DistSquared(Its, FVector2D(Centre)) > Reach * Reach) continue;
        if (Way.Num() == 0) FPalmTrafficPort::Way(V, 2800., Way);
        for (const FVector2D& Point : Way)
        {
            const FVector2D To = Point - Its;
            const double Long = FMath::Max(0., FMath::Abs(FVector2D::DotProduct(To, Nose)) - X->Dimensions.X * .5), Wide = FMath::Max(0., FMath::Abs(FVector2D::CrossProduct(Nose, To)) - X->Dimensions.Y * .5);
            if (Long * Long + Wide * Wide < FMath::Square(V.Dimensions.Y * .5 + (bTurns ? 55. : 15.))) return Each.Car.id;
        }
    }
    return 0;
}

// Somebody is beside him in the lane he wants back into, or will be in a moment. One who pushes in minds only those who are beside him now.
bool FPalmTrafficCar::Besides(const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, bool bPushes, bool* bGoesBefore)
{
    const FVector2D Way(Dir), Own(V.Dimensions.X * .5, V.Dimensions.Y * .5);
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, *V.TrafficPort))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (!X || X == &V || !Each.Car.active) continue;
        const FVector To = X->GetActorLocation() - At;
        if (To.SizeSquared2D() > 5000. * 5000. || FMath::Abs(To.Z) > 300.) continue;
        const PalmAhead::FSpan S = PalmAhead::SpanOf(FVector2D(To), FVector2D(X->GetActorForwardVector()), FVector2D(X->Dimensions.X * .5, X->Dimensions.Y * .5), Way, Beside);
        const double Goes = FVector2D::DotProduct(FVector2D(X->Road.Velocity), Way);
        if (Goes < -60. || S.From > Own.X + 80. || !S.Meets(0., Own.Y + 15.)) continue;
        // It has come up behind his tail and stands there: it lets him out. If he waited for it to pass, and it for his tail to be gone, both would stand.
        const bool bStands = GPalmTrafficPullOver != 0 && FMath::Abs(Goes) < 30. && ((Each.Car.aiControlled && Each.Port->Still > 1.2f) || V.TrafficPort->CurbWait > 4.f);
        if (bStands && S.To < 100. - Own.X) continue;
        if (S.To + (bPushes ? 0. : FMath::Max(0., Goes - FMath::Max(0., double(V.Speed))) * 2.2) <= -Own.X - (bPushes ? 30. : 150.)) continue;
        // Its nose has come beside his tail and does not get by him: he goes before it, along the kerb, until his tail is out of its way.
        const bool bBefore = bStands && bGoesBefore && S.To < Own.X - 120.;
        if (bGoesBefore) *bGoesBefore = bBefore;
        if (!bBefore) return true;
    }
    return bGoesBefore && *bGoesBefore;
}

// Room behind him for so many cm, over the whole of his width: the ball that looks there passes by whoever stands half beside his tail.
bool FPalmTrafficCar::CanBack(const APalmVehicle& V, const FPalmTrafficState& T, double Room)
{
    const FVector2D Nose(V.GetActorForwardVector()), Own(V.Dimensions.X * .5, V.Dimensions.Y * .5);
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, *V.TrafficPort))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (!X || X == &V || !Each.Car.active || FVector::DistSquared2D(X->GetActorLocation(), V.GetActorLocation()) > 1200. * 1200.) continue;
        const PalmAhead::FSpan S = PalmAhead::SpanOf(FVector2D(X->GetActorLocation() - V.GetActorLocation()), FVector2D(X->GetActorForwardVector()), FVector2D(X->Dimensions.X * .5, X->Dimensions.Y * .5), Nose, 0.);
        if (S.Meets(0., Own.Y + 10.) && S.From < -Own.X && S.To > -Own.X - Room) return false;
    }
    return true;
}

// Twice a second: those that wait for each other in a ring. One of them gives in, the others drive, and he after them.
void FPalmTrafficCar::Unjam(FPalmTrafficState& T)
{
    if (GPalmTrafficJam == 0 || T.Clock < T.NextUnjam) return;
    T.NextUnjam = T.Clock + .5;
    TArray<PalmAhead::FWaits> All;
    TArray<int32> Index;
    for (int32 I = 0; I < T.Cars.Num(); ++I)
    {
        const APalmVehicle* const V = T.Cars[I].Vehicle.Get();
        if (!V || !T.Cars[I].Port.IsValid() || !V->IsInTraffic()) continue;
        const FPalmTrafficCar& Me = *T.Cars[I].Port;
        // Far from the line it is not the red light that he waits for, but the car before him: it may be one that wants past something and stands nose to nose with him.
        const bool bAtLight = Me.bHeld && (GPalmTrafficHazard == 0 || Me.LineAhead < 600.f);
        if (!Me.bTaken || Me.Lead == 0 || bAtLight || Me.Phase != 0 || Me.StruckAt >= 0. || Me.Still < 2.5f || T.WorldTime - Me.LastWorldTime > 2.) continue;
        PalmAhead::FWaits W;
        W.Id = Me.Id; W.For = Me.Lead; W.Still = Me.Still; W.bAtLine = Me.bWaiting && Me.LeadM > 900.f;
        All.Add(W); Index.Add(I);
    }
    TArray<int32, TInlineAllocator<12>> Ring;
    TArray<uint32, TInlineAllocator<24>> Done;
    for (int32 First = 0; First < All.Num(); ++First)
    {
        bool bWas = false;
        for (const uint32 Id : Done) bWas |= Id == All[First].Id;
        if (bWas || !PalmAhead::RingOf(All, First, Ring)) continue;
        float Least = 1.e9f;
        for (const int32 I : Ring)
        {
            Done.Add(All[I].Id);
            Least = FMath::Min(Least, All[I].Still);
            All[I].bCanBack = CanBack(*T.Cars[Index[I]].Vehicle, T, 260.);
        }
        if (Least < (Ring.Num() == 2 ? 2.5f : 4.f)) continue;
        const int32 Who = PalmAhead::GivesIn(All, Ring);
        FPalmTrafficCar& Me = *T.Cars[Index[Who == INDEX_NONE ? Ring[0] : Who]].Port;
        if (Who == INDEX_NONE)       // nobody can: those behind one of them first, or behind every one of them, for behind the first there may be only a wall
        {
            for (const int32 I : Ring)
            {
                FPalmTrafficCar& Asks = *T.Cars[Index[I]].Port;
                if (GPalmTrafficHazard != 0 || &Asks == &Me) { Asks.WantsRoomUntil = Asks.Now + 3.f; Asks.bForHim = true; }
            }
            continue;
        }
        ++T.Rings; ++Me.GaveIn;
        if (All[Who].bAtLine) Me.GoesUntil = Me.Now + 5.f;
        else { Me.Phase = 1; Me.PhaseUntil = Me.Now + 2.4f; Me.bRegain = Me.bStraightBack = true; Me.SleepsUntil = Me.Now + 5.5f; }
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_JAM ring=%d gives_in=%s number=%u does=%s stood_s=%.1f t=%.1f at=(%.0f,%.0f)"), Ring.Num(), *Me.Name, Me.Id, All[Who].bAtLine ? TEXT("goes") : TEXT("backs"), Me.Still, Me.Now, Me.At.X, Me.At.Y);
    }
}

// It was hit a while ago, or whoever drove it has run off: an accident, and not somebody who has only stopped.
bool FPalmTrafficCar::Hurt(const APalmVehicle& X, const FPalmTrafficCar& Port, double Clock)
{
    return X.bDeserted || Port.StruckAt >= 0. || (X.Route.IsEmpty() && !X.bPatrolUnit && (X.Road.Crash.LastHit > Clock - 60. || X.GetBodyDamage() > .35f));
}

// Which of all the cars are near enough to matter for the next third of a second.
void FPalmTrafficCar::NearBy(FPalmTrafficCar& Me, const FPalmTrafficState& T, const FVector& At)
{
    if (Me.NearTill >= Me.Now && Me.NearOf == T.Layout) return;
    Me.Near.Reset(); Me.Close.Reset();
    for (int32 I = 0; I < T.Cars.Num(); ++I)
    {
        const double Away = FVector::DistSquared2D(PH::ToUE(T.Cars[I].Car.position), At);
        if (Away > 10500. * 10500.) continue;
        Me.Near.Add(uint16(I));
        if (Away < 2700. * 2700.) Me.Close.Add(uint16(I));
    }
    Me.NearTill = Me.Now + .3f;
    Me.NearOf = T.Layout;
}

// Seconds from one look about to the next. Close by one sees every touch of the wheel; of a car that nobody sees it is enough that it keeps to its lane, and at a
// crossing, where they all pass close to each other, that it gets through.
float FPalmTrafficCar::ThinksEvery(const FPalmTrafficState& T, const FVector& At, const bool bCrossing)
{
    const FVector To = At - T.Eye;
    const double Away = To.Size();
    if (Away < 3000. || (T.Player.exists && ph::Distance(PH::UnityPos(At), T.Player.position) < 40.f)) return .033f;
    return Away > 32000. || FVector::DotProduct(To, T.Look) < Away * T.Sees ? (bCrossing ? .049f : .098f) : Away < 9000. ? .033f : .049f;
}

// So many cm he can go to the right of his line here and on the next metres: as far as the kerb, and what stands before it.
double FPalmTrafficCar::RoomRight(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, double Most, double Ahead)
{
    const FVector2D Way(Dir), ToLeft(Dir.Y, -Dir.X), Own(V.Dimensions.X * .5, V.Dimensions.Y * .5);
    double Out = FMath::Clamp(PalmBeachTraffic::KerbRoom(At - FVector(ToLeft * Beside, 0.), Dir) - Own.Y - 45., 0., Most);
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (Out <= 0.) return 0.;
        if (!X || X == &V || !Each.Car.active) continue;
        const FVector To = X->GetActorLocation() - At;
        if (To.SizeSquared2D() > FMath::Square(Ahead + 1200.) || FMath::Abs(To.Z) > 300.) continue;
        const PalmAhead::FSpan S = PalmAhead::SpanOf(FVector2D(To), FVector2D(X->GetActorForwardVector()), FVector2D(X->Dimensions.X * .5, X->Dimensions.Y * .5), Way, Beside);
        if (S.To < -Own.X - 60. || S.From > Own.X + Ahead || S.Left > -Own.Y * .4) continue;
        Out = FMath::Min(Out, FMath::Max(0., -S.Left - Own.Y - 30.));
    }
    for (const FPalmTrafficState::FPerson& Each : T.People)
    {
        const FVector To = PH::ToUE(Each.Bounds.center) - At;
        const double On = FVector::DotProduct(To, Dir), Side = FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside;
        if (On > -Own.X && On < Own.X + Ahead && Side < 0. && Side > -Own.Y - Out - 60. && FMath::Abs(To.Z) < 250.) Out = FMath::Min(Out, FMath::Max(0., -Side - Own.Y - 80.));
    }
    return Out;
}

// He stands at the side and wants back into the lane: somebody is beside him in it, or comes up from behind.
bool FPalmTrafficCar::LaneTaken(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside)
{
    const FVector Left(Dir.Y, -Dir.X, 0.);
    for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Other.Vehicle.Get();
        if (!X || X == &V || !Other.Car.active || FVector::DotProduct(X->GetActorForwardVector(), Dir) < .7) continue;
        const FVector To = X->GetActorLocation() - At;
        const double On = FVector::DotProduct(To, Dir), Halves = (V.Dimensions.X + X->Dimensions.X) * .5, Goes = FVector::DotProduct(X->Road.Velocity, Dir);
        if (FMath::Abs(FVector::DotProduct(To, Left) + Beside) > 160. || FMath::Abs(To.Z) > 300. || On > Halves + 120.) continue;
        if (-On - Halves > -100. && FMath::Abs(Goes) < 30. && ((Other.Car.aiControlled && Other.Port->Still > 1.2f) || Me.KerbWait > 4.f)) continue;      // it stands behind his tail: it lets him out
        if (-On - Halves < 140. + (Goes > 40. ? Goes * 3.3 : 0.)) return true;
    }
    return false;
}

// At a crossing without lights: the number of the one he lets go first, or 0 when it is his turn. Everybody sees everybody from a good way off, and all go by the same rule.
uint32 FPalmTrafficCar::LetsFirst(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T)
{
    using namespace PalmManners;
    const FCrossing& C = Me.Crossing;
    const FVector2D Centre(PalmBeachTraffic::JunctionCentre(C.J));
    const double Reach = PalmBeachTraffic::Reach(C.J), Speed = FMath::Max(0., double(V.Speed)), Comes = FMath::Max(0., double(C.Room)) / FMath::Max(380., Speed);
    const double Mine = Clears(C.Room, Reach, V.Dimensions.X, Speed, GoesOn(C) ? 720. : 470.);
    // The longer he has stood there, the smaller a gap will do. And then it is his turn, as soon as those who come are far enough off to stop for him.
    const double Spare = double(Me.Mood.Spare) - FMath::Clamp(double(C.Waited) - 1.5, 0., 16.) * .15;
    const bool bMyTurn = Me.Now < C.Turn || C.Waited > 6.f + float(Me.Id % 4);
    for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Other.Vehicle.Get();
        if (!X || X == &V || !Other.Car.active || !Other.Port.IsValid()) continue;
        const FPalmTrafficCar& Them = *Other.Port;
        const FVector2D Its(X->GetActorLocation()), Nose(X->GetActorForwardVector());
        const double Fast = double(Other.Car.speedMs) * 100.;
        const bool bDrives = X->IsInTraffic() && Them.bTaken && T.WorldTime - Them.LastWorldTime < 2.;
        FCrossing O;
        bool bIn = false;
        if (bDrives && Them.Crossing.J == C.J) O = Them.Crossing;
        else if (bDrives && Them.WayJunction == C.J) { O.In = Them.WayIn; O.Out = Them.WayOut; bIn = true; }
        else if (!bDrives && Fast > 200.)
        {
            // The player, or a police car: nobody knows where he wants to go, and it is wiser to let him.
            const FVector2D To = Centre - Its;
            const double On = FVector2D::DotProduct(To, Nose);
            if (On < -500. || On > 6500. || FMath::Abs(FVector2D::CrossProduct(Nose, To)) > 700.) continue;
            O.In = O.Out = Nose; O.bMain = true; O.Room = float(On - Reach - X->Dimensions.X * .5);
        }
        else continue;
        if (!Meet(C, O)) continue;
        if (bIn || O.Room < -60.f)
        {
            // In the middle of it already: gone when it has left the middle behind it.
            const double Left = 650. + X->Dimensions.X * .5 - FVector2D::DotProduct(Its - Centre, O.Out);
            if (Left <= 0. || (Fast < 60. && Them.Still > 6.f) || Comes > Left / FMath::Max(Fast, 330.) + .2) continue;
            return Other.Car.id;
        }
        if (Me.Now < C.Till) continue;       // it is his turn
        if (bDrives && Them.Now < Them.Crossing.Turn && O.Room < 500.f && (Me.Now >= C.Turn || Them.Crossing.Turn < C.Turn) && (double(C.Room) > Speed * Speed / 400. || Speed < 60.)) return Other.Car.id;      // it has waited long enough
        if (Them.bWaiting && Fast < 60. && Them.Still > 1.5f) continue;       // it waits for somebody else
        if (bMyTurn && bDrives && double(O.Room) > Fast * Fast / 400. + 150.) continue;
        const int32 Mine2 = Rank(C), Theirs = Rank(O);
        if (Mine2 > Theirs) continue;
        if (Mine2 == Theirs)
        {
            const double Late = Comes - FMath::Max(0., double(O.Room)) / FMath::Max(380., Fast);
            if (Late < -.3 || (Late < .3 && Me.Id < Them.Id)) continue;
        }
        const double ItComes = FMath::Max(0., double(O.Room) + Reach - 500.) / FMath::Max(Fast, 320.);
        if (ItComes < Mine + Spare) return Other.Car.id;
    }
    return 0;
}

// At the lights: somebody from the street that had its green before him is still in the middle, and their ways cross. It gets out first.
uint32 FPalmTrafficCar::LeftOver(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T)
{
    const PalmManners::FCrossing& C = Me.Crossing;
    const FVector2D Centre(PalmBeachTraffic::JunctionCentre(C.J));
    // When he would be where their ways cross, if he drives off now.
    const double Reach = PalmBeachTraffic::Reach(C.J), Goes = FMath::Max(0., double(V.Speed)), Comes = (FMath::Sqrt(Goes * Goes + 600. * (FMath::Max(0., double(C.Room)) + FMath::Max(0., Reach - 500.))) - Goes) / 300.;
    for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Other.Vehicle.Get();
        if (!X || X == &V || !Other.Car.active || !Other.Port.IsValid() || !X->IsInTraffic()) continue;
        const FPalmTrafficCar& Them = *Other.Port;
        if (!Them.bTaken || Them.WayJunction != C.J || Them.Phase != 0 || T.WorldTime - Them.LastWorldTime > 2. || FMath::Abs(FVector2D::DotProduct(Them.WayIn, C.In)) > .3) continue;
        PalmManners::FCrossing O;
        O.In = Them.WayIn; O.Out = Them.WayOut;
        if (!PalmManners::Meet(C, O)) continue;
        const FVector2D Rel = FVector2D(X->GetActorLocation()) - Centre;
        if (FVector2D::DotProduct(Rel, O.In) + Reach + X->Dimensions.X * .5 < 60.) continue;       // behind its line
        const double Left = 400. + X->Dimensions.X * .5 - FVector2D::DotProduct(Rel, O.Out), Fast = double(Other.Car.speedMs) * 100.;
        if (Left <= 0. || (Fast < 60. && Them.Still > 25.f) || Comes > Left / FMath::Max(Fast, 330.) + (Fast < 60. ? 1.2 : .2)) continue;
        return Other.Car.id;
    }
    return 0;
}

// The street he wants into has no room for him: whoever stands there last.
uint32 FPalmTrafficCar::ExitFull(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T)
{
    const PalmManners::FCrossing& C = Me.Crossing;
    const FVector2D Centre(PalmBeachTraffic::JunctionCentre(C.J)), OutRight(-C.Out.Y, C.Out.X);
    // Out of the way of those who cross is enough: where the lines are far back he need not get as far as the one on the other side.
    const double Need = FMath::Min(PalmBeachTraffic::Reach(C.J), 1000.) + 250. + V.Dimensions.X;
    for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
    {
        if (Other.Car.id == Me.Id || !Other.Car.active || !Other.Car.aiControlled || Other.Car.speedMs > 1.2f) continue;
        if (const APalmVehicle* X = Other.Vehicle.Get(); X && Other.Port.IsValid() && Hurt(*X, *Other.Port, T.WorldTime)) continue;      // it will not make room: he goes round it
        const FVector2D Rel = FVector2D(PH::ToUE(Other.Car.position)) - Centre;
        const double Along = FVector2D::DotProduct(Rel, C.Out);
        if (Along < 250. || Along - double(Other.Car.length) * 50. > Need || FMath::Abs(FVector2D::DotProduct(Rel, OutRight) - 240.) > 190.) continue;
        if (FVector2D::DotProduct(FVector2D(PH::DirToUE(Other.Car.forward)), C.Out) > .5) return Other.Car.id;
    }
    return 0;
}

// He turns, and somebody walks over the street he comes from or the one he turns into, in his half of it or on the way there: so far it is from his nose to
// where he waits for them. 1e9: nobody.
double FPalmTrafficCar::FootAcross(const FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At)
{
    const FVector2D Centre(PalmBeachTraffic::JunctionCentre(Me.WayJunction)), Nose(V.GetActorForwardVector()), Front = FVector2D(At) + Nose * (V.Dimensions.X * .5);
    double Till = 1.e9;
    const auto Look = [&](const FVector2D& Way, double From, double To)
    {
        const FVector2D ToRight(-Way.Y, Way.X);
        const double Has = FVector2D::DotProduct(Front - Centre, Way);
        double Line = 1.e9;
        for (const FPalmTrafficState::FPerson& Each : T.People)
        {
            if (Each.bLying || Each.bStill || !Each.Who) continue;
            const FVector There = PH::ToUE(Each.Bounds.center);
            const FVector2D Rel = FVector2D(There) - Centre;
            const double On = FVector2D::DotProduct(Rel, Way), Off = FVector2D::DotProduct(Rel, ToRight) - 240.;
            if (On < From || On > To || On < Has + 30. || FMath::Abs(Off) > 900. || FMath::Abs(There.Z - At.Z) > 250.) continue;
            const double Goes = FVector2D::DotProduct(FVector2D(Each.Who->GetVelocity()), ToRight);
            if (FMath::Abs(Goes) < 40. || FMath::Abs(Off) > 170. + (Off * Goes < 0. ? 3.2 * FMath::Abs(Goes) : 0.) || !PalmBeachTraffic::OnCarriageway(There.X, There.Y)) continue;
            Line = FMath::Min(Line, On);
        }
        if (Line > 1.e8) return;
        Line -= 190.;
        Till = FMath::Min(Till, Has >= Line ? 0. : FVector2D::DotProduct(Nose, Way) > .9 ? Line - Has : FVector2D::Distance(Front, Centre + Way * Line + ToRight * 240.));
    };
    if (FVector2D::DotProduct(Nose, Me.WayIn) > .9) Look(Me.WayIn, -1500., -350.);
    Look(Me.WayOut, 350., 1500.);
    return Till;
}

// Somebody before him dawdles, and the street is straight and clear for long enough: he signals, looks again, drives past on the left and pulls in before it.
void FPalmTrafficCar::Overtakes(FPalmTrafficCar& Me, const APalmVehicle& V, const FPalmTrafficState& T, const FVector& At, const FVector& Dir, double Beside, double ToCorner)
{
    using namespace PalmManners;
    FPass& P = Me.Pass;
    const float Now = Me.Now;
    if (P.Step != EPass::None && P.Stop != V.NextStop) { P.Step = EPass::None; P.Next = Now + 2.f; }
    // Something stands in the lane, too, and he drives round it already: that keeps him out there as long as it takes, and the one he was passing waits behind it.
    if (P.Step != EPass::None && Me.Plan.Step == PalmAhead::EStep::Passes && GPalmTrafficHazard != 0) { P.Step = EPass::None; P.Behind = 0.f; P.Next = Now + 3.f; }
    if (Now < P.NextLook) return;
    const float Gone = FMath::Clamp(Now - P.NextLook + .1f, .1f, .5f);
    P.NextLook = Now + .1f;
    const auto Leaves = [&P, Now](float Rest) { P.Step = EPass::None; P.Behind = 0.f; P.Next = Now + Rest; };
    const double Speed = FMath::Max(0., double(V.Speed)), Free = double(V.TrafficSpeed) * double(Me.Mood.Pace);
    if (P.Step == EPass::None)
    {
        // Something to pass at all? The one before him rolls, and well below what he would drive himself.
        const bool bDawdles = Me.BehindId != 0 && Me.BehindRoom < 1100.f + Me.BehindGoes && Me.BehindGoes > 110.f && double(Me.BehindGoes) < Free * .8 - 30. && FVector::DotProduct(V.GetActorForwardVector(), Dir) > .985;
        // The more slowly it goes, the sooner he has had enough of it.
        P.Behind = bDawdles ? P.Behind + Gone * float(FMath::Clamp((Free - double(Me.BehindGoes)) / (Free * .3), 1., 2.6)) : FMath::Max(0.f, P.Behind - Gone);
        if (!bDawdles || P.Behind < Me.Mood.Bears || Now < P.Next || Me.bHeld || Now < Me.SirenUntil || Now < Me.LetsBy || Me.Plan.Step != PalmAhead::EStep::None || Now < Me.Plan.ShyUntil || T.WorldTime < V.CurbUntil || Now < Me.Plan.FootUntil) return;
    }
    const FVector2D Way(Dir), ToLeft(Dir.Y, -Dir.X), Own(V.Dimensions.X * .5, V.Dimensions.Y * .5);
    const uint32 Who = P.Step == EPass::None ? Me.BehindId : P.What;
    TArray<PalmAhead::FOther, TInlineAllocator<32>> Others;
    PalmAhead::FOther Slow;
    FPalmTrafficCar* Its = nullptr;
    bool bRoundIt = false, bItMoves = false, bWreck = false;
    double Keeps = -1.e9;       // where its left side is in the middle of its lane: it moves over for him, but may have to come back beside a parked one
    for (const FPalmTrafficState::FCar& Each : FPalmTrafficNear(T, Me))
    {
        const APalmVehicle* const X = Each.Vehicle.Get();
        if (!X || X == &V || !Each.Port.IsValid() || !Each.Car.active) continue;
        const FVector To = X->GetActorLocation() - At;
        const double On = FVector::DotProduct(To, Dir);
        if (On < -4500. || On > 10000. || FMath::Abs(FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside) > 900. || FMath::Abs(To.Z) > 300.) continue;
        PalmAhead::FOther O;
        O.Span = PalmAhead::SpanOf(FVector2D(To), FVector2D(X->GetActorForwardVector()), FVector2D(X->Dimensions.X * .5, X->Dimensions.Y * .5), Way, Beside);
        O.Goes = FVector2D::DotProduct(FVector2D(X->Road.Velocity), Way);
        O.Id = Each.Car.id;
        O.bDrives = X->IsInTraffic() && Each.Port->bTaken;
        Others.Add(O);
        bWreck |= GPalmTrafficHazard != 0 && On > -Own.X && FMath::Abs(X->Speed) < 120.f && Hurt(*X, *Each.Port, T.WorldTime);
        bRoundIt |= O.Goes < -60. && On > 0. && (Each.Port->Plan.Side > 100.f || Each.Port->Phase == 2);        // it comes round something, and needs more than its half
        if (O.Id != Who) continue;
        Slow = O; Its = Each.Port.Get(); Keeps = X->IsInTraffic() ? X->Dimensions.Y * .5 - 25. : -1.e9;
        // One that goes slowly because of a light, a corner or others before it will not be passed: it waits, as he will.
        bItMoves = X->IsInTraffic() ? Its->Phase == 0 && !Its->bHeld && !Its->bWaiting && Its->Pass.Step == EPass::None && (Its->BehindId == 0 || Its->BehindRoom > 1500.f + float(V.Dimensions.X)) && T.WorldTime > X->CurbUntil : O.Goes > 90.;
    }
    if (Slow.Id == 0) { if (P.Step == EPass::None) P.Behind = 0.f; else if (P.Step != EPass::Back) { P.Step = EPass::Back; P.bOut = true; P.Since = Now; } }
    // It has to be done before the next crossing, and before those who may stand in line there.
    const double Straight = FMath::Min(ToCorner - Own.X - 1200., Me.Crossing.J != INDEX_NONE ? double(Me.Crossing.Room) - (Me.Crossing.bLights ? 1500. : 600.) : 1.e9);
    const double Fast = FMath::Clamp(Free * 1.25, Slow.Goes + 620., FMath::Max(Slow.Goes + 620., 1420.));
    // By so much to the left as it takes; the centre line is 2.4 m from his own.
    const double Side = FMath::Max(double(P.Step == EPass::Beside ? P.Side : 0.f), FMath::Max(Slow.Span.Left, Keeps) + 45. + Own.Y);
    const double More = P.Step == EPass::Beside ? 0. : 850.;
    const auto Clear = [&]
    {
        // Past an accident they all go slowly, he as well: he would come to a stand beside it, out on the centre line.
        if (bWreck || Side > 300. || Takes(Slow.Span, Slow.Goes, Own.X, Fast, Speed).Road + More * .5 > Straight) return false;
        if (Side + Own.Y > 235. && bRoundIt) return false;
        const FVector Edge = At + FVector(ToLeft * (Side + Own.Y - Beside + 20.), 0.);
        if (!PalmBeachTraffic::OnCarriageway(Edge.X, Edge.Y)) return false;
        for (const FPalmTrafficState::FPerson& Each : T.People)
        {
            const FVector To = PH::ToUE(Each.Bounds.center) - At;
            const double On = FVector::DotProduct(To, Dir), Off = FVector2D::DotProduct(FVector2D(To), ToLeft) + Beside;
            if (On > -Own.X && On < 4500. && Off > -150. && Off < Side + Own.Y + 170. && FMath::Abs(To.Z) < 250.) return false;
        }
        return MayPass(Others, Slow, Side, Own, Speed, Fast, More);
    };
    switch (P.Step)
    {
    case EPass::None:
        if (Slow.Id == 0 || !bItMoves || !Clear()) return;
        P.Step = EPass::Signals; P.What = Slow.Id; P.Stop = V.NextStop; P.Since = Now;
        break;
    case EPass::Signals:
        if (Slow.Id == 0 || !bItMoves || Me.bHeld || Now < Me.SirenUntil || Me.Plan.Step != PalmAhead::EStep::None || Now < Me.Plan.ShyUntil || Slow.Goes > Free * .92 || !Clear()) { Leaves(3.f); return; }
        if (Its && Now > P.Since + .5f) Its->LetsBy = Its->Now + .8f;       // it has seen his signal, and makes room
        if (Now < P.Since + 1.5f || Slow.Span.From - Own.X < 220.) return;
        P.Step = EPass::Beside; P.Since = Now; P.Side = float(Side); P.Fast = float(Fast);
        ++Me.Overtook;
        if (FVector::DistSquared2D(At, T.Eye) < 15000. * 15000.) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_OVERTAKE car=%s number=%u passes=%u his=%d side_cm=%.0f kmh=%.1f its_kmh=%.1f behind_s=%.1f t=%.1f at=(%.0f,%.0f)"),
            *Me.Name, Me.Id, Slow.Id, Its && !Its->bTaken ? 1 : 0, Side, V.Speed * .036f, Slow.Goes * .036, P.Behind, Now, At.X, At.Y);
        break;
    case EPass::Beside:
    {
        if (Its) Its->LetsBy = Its->Now + .8f;
        // With a crawler coming at him out here he pulls in as soon as that one is clear of his tail.
        const bool bSoon = GPalmTrafficBerthGoesIn != 0 && Now < Me.Plan.ShyUntil && Me.Plan.bTracks && Me.Plan.TracksClear < FPalmTrackBerth::Least;
        if (Slow.Span.To < -Own.X - (bSoon ? FPalmTrackBerth::Tail(Slow.Goes) : 380.) || Now > P.Since + 14.f) { P.Step = EPass::Back; P.bOut = true; P.Since = Now; break; }
        // Not beside it yet, and it will not do after all: he drops back behind it.
        if (Slow.Span.From > Own.X - 120. ? !Clear() : Slow.Span.To > -Own.X * .3 && Takes(Slow.Span, Slow.Goes, Own.X, Fast, Speed).Road > Straight + 500.) { P.Step = EPass::Back; P.bOut = true; P.Since = Now; P.Next = Now + 5.f; break; }
        P.Side = float(FMath::Min(Side, 300.)); P.Fast = float(Fast);
        break;
    }
    case EPass::Back:
    {
        // Back into the lane. Of him and whoever is beside him there, the one whose middle is ahead goes first, and the other one lets him: they do the same sum.
        double First = 1.e9;
        bool bThere = false;
        for (const PalmAhead::FOther& O : Others)
        {
            // One who stands or crawls before the gap is nearer than it looks: he comes up to it while he pulls in.
            if (O.Goes < -60. || !O.Span.Meets(0., Own.Y + 15.) || O.Span.To < -Own.X - 160. || O.Span.From > Own.X + 160. + FMath::Max(0., Speed - O.Goes) * 1.2) continue;
            bThere = true;
            if (O.Span.From + O.Span.To > 0. || !O.bDrives) First = FMath::Min(First, O.Goes);
        }
        if (Its && Slow.Id != 0 && Slow.Span.To > -Own.X - 160.) Its->LetsBy = Its->Now + .8f;
        P.Fast = float(First < 1.e8 ? FMath::Max(0., First - 260.) : FMath::Max3(double(P.Fast), Free, Slow.Goes + 260.));
        P.bOut = bThere;
        if (bThere) return;
        if (Now > P.Since + 1.3f && Beside < 30.) Leaves(2.5f);
        break;
    }
    }
}

// He has stood for long because the street he wants into is full, or something stands across it: another way round that begins with the street he is in.
bool FPalmTrafficCar::Detour(FPalmTrafficCar& Me, APalmVehicle& V, const FPalmTrafficState& T)
{
    const FVector2D At(V.GetActorLocation()), Nose(V.GetActorForwardVector());
    int32 Best = INDEX_NONE, BestStop = 0;
    double Least = 1.e9;
    for (int32 I = 0; I < PalmBeachTraffic::RoundCount(); ++I)
    {
        if (I == Me.Round) continue;
        const TArray<FVector>& Corners = PalmBeachTraffic::RoundCorners(I);
        for (int32 K = 0; K < Corners.Num(); ++K)
        {
            const FVector2D A(Corners[K]), B(Corners[(K + 1) % Corners.Num()]), C(Corners[(K + 2) % Corners.Num()]), Side = (B - A).GetSafeNormal(), To = At - A;
            const double On = FVector2D::DotProduct(To, Side);
            if (FVector2D::DotProduct(Side, Nose) < .97 || FMath::Abs(FVector2D::CrossProduct(Side, To)) > 120. || On < 300. || On > FVector2D::Distance(A, B) - 700.) continue;
            // It has to leave the crossing before him by another street than he wanted.
            const FVector2D Centre(PalmBeachTraffic::JunctionCentre(Me.Crossing.J));
            const FVector2D Out = FVector2D::DistSquared(B, Centre) < 500. * 500. ? (C - B).GetSafeNormal() : Side;
            if (FVector2D::DotProduct(Out, Me.Crossing.Out) > .7) continue;
            double Full = 0.;
            for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
            {
                const FVector2D Rel = FVector2D(PH::ToUE(Other.Car.position)) - Centre;
                const double Along = FVector2D::DotProduct(Rel, Out);
                if (Other.Car.speedMs < 1.5f && Along > 200. && Along < 5000. && FMath::Abs(FVector2D::CrossProduct(Out, Rel) - 240.) < 200.) Full += Along < 2600. ? 10. : 1.;
            }
            if (Full < Least) { Least = Full; Best = I; BestStop = (K + 1) % Corners.Num(); }
            break;
        }
    }
    if (Best == INDEX_NONE || Least >= 10.) return false;
    V.Route = PalmBeachTraffic::RoundCorners(Best);
    V.NextStop = BestStop;
    Me.Round = Best;
    PalmTrafficFindCircuit(Me, V.Route);        // or he would be put back on a street of the round he left
    ++Me.Detours;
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
        PalmLights::bShortAmber = GPalmTrafficAhead != 0;
        T.Cars.Reset(); T.Foreign.Reset(); T.People.Reset(); T.Law.Reset(); T.Pursued.Reset();
        const ACharacter* Seated = nullptr;
        bool bSeatedInCar = false, bOtherOrder = false;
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
            if (Port.StoodSince <= 0. || X.Road.Velocity.SizeSquared2D() > 40. * 40.) Port.StoodSince = T.WorldTime;
            if (X.Driver) { Seated = X.Driver; bSeatedInCar = X.Kind == EPalmVehicleKind::Car; }
            if (X.Kind == EPalmVehicleKind::Car && X.IsHidden()) continue;
            if (X.Kind == EPalmVehicleKind::Car)
            {
                Port.CarIndex = T.Cars.Num();
                FPalmTrafficState::FCar& Entry = T.Cars.AddDefaulted_GetRef();
                Entry.Port = X.TrafficPort;
                Entry.Car = ReadCar(X);
                Entry.Vehicle = &X;
                if (!T.Order.IsValidIndex(Port.CarIndex)) T.Order.Add(0);
                if (T.Order[Port.CarIndex] != Port.Id) { T.Order[Port.CarIndex] = Port.Id; bOtherOrder = true; }
                if (X.IsResponding() && !X.Driver) T.Law.Add(&X);
                if (const AGulfCharacter* Driver=Cast<AGulfCharacter>(X.Driver); Driver && Driver->GetWantedLevel()>0)
                    T.Pursued=&X;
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
        if (T.Order.Num() != T.Cars.Num()) { T.Order.SetNum(T.Cars.Num()); bOtherOrder = true; }
        if (bOtherOrder) ++T.Layout;
        T.Player = pt::PlayerInfo{};
        if (const APlayerController* const Watcher = World->GetFirstPlayerController(); Watcher && Watcher->PlayerCameraManager)
        {
            T.Eye = Watcher->PlayerCameraManager->GetCameraLocation();
            T.Look = Watcher->PlayerCameraManager->GetCameraRotation().Vector();
            T.Sees = FMath::Cos(FMath::DegreesToRadians(FMath::Min(double(Watcher->PlayerCameraManager->GetFOVAngle()) * .5 + 9., 100.)));
        }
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
                    T.Order.Add(X->TrafficPort->Id); ++T.Layout;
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

    // Between two thoughts he keeps his foot and his hands where they are, and the next one is for all the time since. By the clock and not by the number of the
    // frame: he may not be asked in every one.
    const bool bThinks = GPalmTrafficThink != 0 && !bLane && PalmBeachTraffic::Active();
    if (!bThinks) Me.NextThought = -1.f, Me.Every = 0.f;
    else if (Now + Dt * .5f < Me.NextThought && Me.Owed < .15f && !bFresh && !V.bDeserted && Me.StruckAt < 0.)
    {
        Me.Owed += Dt;
        ++T.Rested;
        T.FrameCycles += FPlatformTime::Cycles64() - Began;
        return true;
    }
    else
    {
        const float Every = FPalmTrafficCar::ThinksEvery(T, V.GetActorLocation(), Me.WayJunction != INDEX_NONE || Me.Phase != 0);
        Me.NextThought = Now + (Every == Me.Every ? Every : Every * float(Me.Id % 6 + 1) / 6.f);       // from the first on each at another moment
        Me.Every = Every;
    }
    // Far off, and not at a crossing, he does so for one frame.
    if (!bThinks && GPalmTrafficRest != 0 && !bLane && !bFresh && !V.bDeserted && Me.Phase == 0 && Me.WayJunction == INDEX_NONE && Me.StruckAt < 0. && Me.Owed + Dt < .045f && ((GFrameCounter + Me.Id) & 1) != 0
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
    if (GPalmTrafficValve != 0 && Me.Still > (GPalmTrafficJam != 0 && !Me.bHeld ? 24.f : 45.f) && Now >= Me.NextValve)
    {
        Me.NextValve = Now + .25f;
        const FVector From = V.GetActorLocation();

        const ph::Vec3 Him = T.Player.exists ? T.Player.position : PalmBeachTraffic::Active() ? PalmBeachTraffic::PlayerStart() : ph::map::PlayerStart;

        if (ph::Distance(PH::UnityPos(From), Him) > (Me.Still > 45.f ? 30.f : 60.f) && !PalmTrafficSeen(*World, From, 400.))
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
        Me.Why = TEXT("Deserted"); Me.At = V.GetActorLocation(); Me.Kmh = V.Speed * .036f; Me.Phase = 0; Me.BlockedFor = 0.f; Me.bHeld = false; Me.PastLine = 0.f;
        T.FrameCycles += FPlatformTime::Cycles64() - Began;
        return true;
    }
    bool bHornNow = false;

    if (!bLane)
    {

        const int32 Corners = V.Route.Num();
        const FVector At = V.GetActorLocation(), Nose = V.GetActorForwardVector();
        const FVector Right(-Nose.Y, Nose.X, 0.);
        if (GPalmTrafficNear != 0) FPalmTrafficCar::NearBy(Me, T, At); else Me.NearTill = -1.f;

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
        // What he passes just before the corner is beside him yet: he turns when he is past it.
        const bool bBesideIt = !bPast && Me.Phase == 0 && Me.Plan.Step == PalmAhead::EStep::Passes && Me.Plan.Stop == V.NextStop
            && FVector2D::DotProduct(Me.Plan.Far - FVector2D(At), FVector2D(V.Route[V.NextStop] - V.Route[(V.NextStop + Corners - 1) % Corners]).GetSafeNormal()) > -V.Dimensions.X * .5 - 20.;
        if ((Delta.SizeSquared2D() < FMath::Square(TurnEntry) && !bBesideIt) || bPast) V.NextStop = (V.NextStop + 1) % Corners;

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
        const bool bAhead = GPalmTrafficAhead != 0 && PalmBeachTraffic::Active() && GPalmTrafficTurns >= 2 && !bHeavy && !bStruckBook;
        if (!bAhead) Me.Plan = PalmAhead::FPlan();
        else if (Me.Plan.Stop != V.NextStop || FVector::DistSquared2D(At, Me.At) > 1000. * 1000.) { Me.Plan = PalmAhead::FPlan(); Me.Plan.Stop = V.NextStop; }
        // What the summary says about how it flows: crossings behind him, stamps on the brake, and somebody inside of whose body his own is.
        if (Me.WasIn != INDEX_NONE && Me.WayJunction != Me.WasIn) ++Me.Crossed;
        Me.WasIn = Me.WayJunction;
        Me.HardFor = V.Throttle < -.7f && V.Speed > 300.f ? Me.HardFor + Dt : 0.f;
        if (Me.HardFor >= .12f && Me.HardFor - Dt < .12f) ++Me.HardStops;
        if (Now >= Me.NextTouch)
        {
            Me.NextTouch = Now + .5f;
            for (const FPalmTrafficState::FCar& Other : T.Cars)
            {
                const APalmVehicle* const X = Other.Vehicle.Get();
                if (!X || X == &V || Other.Car.id < Me.Id || !Other.Car.active || !X->IsInTraffic() || FVector::DistSquared2D(X->GetActorLocation(), At) > 900. * 900. || FMath::Abs(X->GetActorLocation().Z - At.Z) > 250.) continue;
                const FVector2D Rel(X->GetActorLocation() - At), Its(X->GetActorForwardVector()), Mine2(Nose);
                const auto Apart = [&](const FVector2D& Axis)
                {
                    const auto Half = [&Axis](const FVector2D& N, const APalmVehicle& Of) { return FMath::Abs(FVector2D::DotProduct(N, Axis)) * (Of.Dimensions.X * .5 - 12.) + FMath::Abs(FVector2D::CrossProduct(N, Axis)) * (Of.Dimensions.Y * .5 - 12.); };
                    return FMath::Abs(FVector2D::DotProduct(Rel, Axis)) > Half(Mine2, V) + Half(Its, *X);
                };
                if (!Apart(Mine2) && !Apart(FVector2D(-Mine2.Y, Mine2.X)) && !Apart(Its) && !Apart(FVector2D(-Its.Y, Its.X))) ++T.Touches;
            }
        }
        const bool bForesees = bAhead && GPalmTrafficForesee != 0, bHazards = bAhead && GPalmTrafficHazard != 0;
        if (!bAhead || GPalmTrafficOvertake == 0 || Me.Phase != 0 || FVector::DistSquared2D(At, Me.At) > 1000. * 1000.) { Me.Pass = PalmManners::FPass(); Me.LetsBy = -1.f; }
        // The next crossing on this street: how he comes, how he leaves, and how far it is to the line.
        if (!bAhead || (GPalmTrafficForesee | GPalmTrafficOvertake | GPalmTrafficHazard | GPalmTrafficPullOver) == 0) Me.Crossing = PalmManners::FCrossing();
        else
        {
            int32 Found = INDEX_NONE;
            double Before = 13000.;
            for (int32 J = 0; J < ph::map::JunctionCount; ++J)
            {
                const FVector To = PalmBeachTraffic::JunctionCentre(J) - At;
                const double On = FVector::DotProduct(To, Dir);
                if (On < -200. || On > Before || FMath::Abs(FVector::DotProduct(To, Left)) > 700. || PalmBeachTraffic::IsBend(J)) continue;
                Found = J; Before = On;
            }
            PalmManners::FCrossing& C = Me.Crossing;
            if (C.J != Found) { C = PalmManners::FCrossing(); C.J = Found; }
            if (Found != INDEX_NONE)
            {
                if (Me.WayJunction == Found) { C.In = Me.WayIn; C.Out = Me.WayOut; }
                else
                {
                    C.In = FVector2D(Dir);
                    C.Out = FVector::DistSquared2D(Next, PalmBeachTraffic::JunctionCentre(Found)) < 400. * 400. ? FVector2D(V.Route[(V.NextStop + 1) % Corners] - Next).GetSafeNormal() : FVector2D(Dir);
                }
                C.Room = float(Before - PalmBeachTraffic::Reach(Found) - V.Dimensions.X * .5);
                C.bMain = PalmBeachTraffic::IsMain(Found, C.In);
                C.bLights = GPalmTrafficLights != 0 && PalmBeachTraffic::HasLights(Found);
            }
        }
        const bool bPasses = Me.Plan.Step == PalmAhead::EStep::Passes && Me.Phase == 0;
        const bool bDodges = bAhead && !bPasses && Me.Phase == 0 && Now < Me.Plan.ShyUntil && Me.Plan.Shy > 80.f;       // somebody comes at him on the wrong side of the street
        const bool bBerths = bAhead && !bPasses && Me.Phase == 0 && Now < Me.Plan.ShyUntil && Me.Plan.bTracks && Me.Plan.bFits;     // and it is a crawler, with room for both
        // Round something he steers shorter than along the street: from a standstill he has seven metres to get out.
        const double RoomToIt = bPasses ? FVector2D::DotProduct(Me.Plan.Near - FVector2D(At), FVector2D(Dir)) - V.Dimensions.X * .5 : 0.;
        const bool bYielding = Now < Me.ConvoyUntil && Me.Phase==0 && Me.WayJunction==INDEX_NONE;
        const double Farther = bPasses ? FMath::Clamp(FMath::Min(double(V.Speed) * .7 + 230., RoomToIt > 0. ? RoomToIt * .7 + 200. : 700.), 400., 700.) : bBerths ? (GPalmTrafficBerthGoesIn != 0 ? FPalmTrackBerth::Aim(double(V.Speed), double(Me.HeldRoom)) : FPalmTrackBerth::Aim(double(V.Speed))) : bDodges ? FMath::Clamp(double(V.Speed) * .5 + 200., 380., 700.)
            : Me.Gawk >= FPalmTrafficCar::EGawk::Stops ? FMath::Clamp(double(V.Speed) * .6 + 170., 320., 700.)
            : bYielding ? FMath::Clamp(double(V.Speed)*.44+172.,375.,606.)
            : Me.Pass.Step == PalmManners::EPass::Beside ? FMath::Clamp(double(V.Speed) * .7 + 200., 420., 700.) : 700.;
        const FVector Aim = Behind + Dir * FMath::Clamp(Along + Farther, 0., Length) + Left * double(Me.Aside);
        Delta = Aim - At; Delta.Z = 0;
        const float Turn = FMath::FindDeltaAngleDegrees(V.GetActorRotation().Yaw, Delta.Rotation().Yaw);
        V.Steering = FMath::Clamp(Turn / 35.f, -1.f, 1.f);

        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTrafficAhead), false, &V);
        FHitResult Obstacle;
        const FVector Start = At + Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
        bool bBlocked = false;
        APalmVehicle* Car = nullptr;
        double Corner = 1.e9;       // what he drives round is in the strip his body will cover, so far on: he has not got round its corner yet
        bool bHoldsWheel = false;   // beside it, and he turns in no more than his flank has room for
        if (bPasses)
        {
            for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me)) if (Other.Car.id == Me.Plan.What && Other.Vehicle.IsValid()) Query.AddIgnoredActor(Other.Vehicle.Get());
            for (const FPalmTrafficState::FPerson& P : T.People) if (P.Id == Me.Plan.What && P.Who) Query.AddIgnoredActor(P.Who);
        }

        const bool bPill = GPalmTrafficLook >= 1 && V.GroundOffset > 61.f;
        const float PillHalf = bPill ? (V.GroundOffset - 60.f) * .5f : 0.f;
        const FVector LookStart = bPill ? Start - FVector(0., 0., double(PillHalf)) : Start;
        const FCollisionShape LookShape = bPill ? FCollisionShape::MakeCapsule(32.f, PillHalf + 32.f) : FCollisionShape::MakeSphere(32.f);
        // Cars and people he finds by plain geometry below: this is for posts and the like, and while there was none it will do twenty times a second.
        // By his own clock and not by the number of the frame, for it is not said that he drives in every one of them.
        const bool bFeels = GPalmTrafficNear == 0 || Me.bFelt || Me.Phase != 0 || bPasses || bStruckBook || Now >= Me.NextFeel;
        if (bFeels) Me.NextFeel = Now + (FVector::DistSquared2D(At, T.Eye) < 6000. * 6000. ? .042f : .075f) + .003f * float(Me.Id % 4);
        for (int32 Look = 0; Look < (bFeels ? 3 : 0); ++Look)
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
        if (bFeels) Me.bFelt = bBlocked;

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

            const auto BeforeOn = [&At, &Nose, &Right, RearAxle](const double Curve, const FVector& P, double NoseAt, double Half) -> double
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
            const auto Before = [&BeforeOn, Curve](const FVector& P, double NoseAt, double Half) { return BeforeOn(Curve, P, NoseAt, Half); };
            double Nearest = 1.e9;
            APalmVehicle* Found = nullptr;
            const double Level = At.Z - V.GroundOffset;
            for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me, true))
            {
                APalmVehicle* X = Other.Vehicle.Get();
                if (!X || X == &V || !X->Hull) continue;
                const FVector There = X->GetActorLocation();
                const FVector Size = X->Hull->GetUnscaledBoxExtent();
                if (FVector::DistSquared2D(There, At) > FMath::Square(NoseBox + Reach + Size.X + Size.Y + 80.)) continue;
                if (FMath::Abs(There.Z - X->GroundOffset - Level) > 300.) continue;
                const FVector Their = X->GetActorForwardVector();

                const double Slant = bAhead && Other.Car.speedMs < 1.f ? X->Dimensions.X * .5 * FMath::Abs(FVector::DotProduct(Their, Right)) : 0.;       // one that stands askew has a corner farther over than its middle says
                if (!bStruckRound && FVector::DotProduct(Their, Nose) <= -.5 && FMath::Abs(FVector::DotProduct(There - At, Right)) >= (V.Dimensions.Y + X->Dimensions.Y) * .5 + 25. + Slant) continue;

                const FVector TheirRight(-Their.Y, Their.X, 0.);

                const int32 Long = FMath::Max(2, FMath::CeilToInt32(Size.X * 2. / 45.)), Across = FMath::Max(2, FMath::CeilToInt32(Size.Y * 2. / 45.));
                const bool bRoundIt = bPasses && Other.Car.id == Me.Plan.What;
                const auto Try = [&](double AlongIt, double AcrossIt)
                {

                    const double Gap = Before(There + Their * AlongIt + TheirRight * AcrossIt, NoseBox, HalfBox + CarSpare);

                    if (bRoundIt) { if (Gap >= -60. && Gap <= Reach) Corner = FMath::Min(Corner, Gap); return; }
                    if (Gap >= -60. && Gap <= Reach && Gap < Nearest) { Nearest = Gap; Found = X; }
                };
                for (int32 I = 0; I <= Long; ++I) { const double A = Size.X * (2. * I / Long - 1.); Try(A, -Size.Y); Try(A, Size.Y); }
                for (int32 I = 1; I < Across; ++I) { const double B = Size.Y * (2. * I / Across - 1.); Try(-Size.X, B); Try(Size.X, B); }
                // His nose is past its near end, and with the wheel where he wants it his flank would touch: he takes it back toward him only so far as there is room.
                // Else he turns in, stops for the corner, turns away, turns in again, and stands there for good with the whole street behind him.
                if (bRoundIt && bHazards && RoomToIt < 0. && FMath::Abs(V.Speed) < 400.f)
                {
                    const auto Clears = [&](double Wheel)
                    {
                        const double Bend = FMath::Tan(FMath::Clamp(FMath::DegreesToRadians(Wheel * double(V.Road.SteeringLock)), -.75, .75)) / Wheelbase;
                        const auto Meets = [&](double AlongIt, double AcrossIt) { const double Gap = BeforeOn(Bend, There + Their * AlongIt + TheirRight * AcrossIt, NoseBox, HalfBox + CarSpare); return Gap >= -60. && Gap <= Reach; };
                        for (int32 I = 0; I <= Long; ++I) { const double A = Size.X * (2. * I / Long - 1.); if (Meets(A, -Size.Y) || Meets(A, Size.Y)) return false; }
                        for (int32 I = 1; I < Across; ++I) { const double B = Size.Y * (2. * I / Across - 1.); if (Meets(-Size.X, B) || Meets(Size.X, B)) return false; }
                        return true;
                    };
                    const double Off = Me.Plan.Side > 0.f ? -1. : 1.;
                    for (int32 I = 0; I <= 10; ++I)
                    {
                        const double Wheel = FMath::Lerp(double(V.Steering), Off, I * .1);
                        if (!Clears(Wheel)) continue;
                        V.Steering = float(Wheel); bHoldsWheel = I > 0;
                        break;
                    }
                }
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
                if (bPasses && P.Id == Me.Plan.What && Ahead > 90.) { Corner = FMath::Min(Corner, Ahead - 40.); continue; }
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
            // His tail is still in the way of a crawler: the line is not where he stops, but where he would like to.
            const bool bRollsOn = GPalmTrafficBerthGoesIn != 0 && bBerths && !Me.Plan.bFull;
            if (GPalmTrafficLights != 0 && PalmBeachTraffic::Active() && Me.Phase == 0 && T.WorldTime > V.HurryUntil && FVector::DotProduct(Nose, Dir) > .8)
                for (int32 J = 0; J < ph::map::JunctionCount; ++J)
                {
                    if (!PalmBeachTraffic::HasLights(J)) continue;
                    const FVector To = PalmBeachTraffic::JunctionCentre(J) - At;
                    const double On = FVector::DotProduct(To, Dir), Room = On - PalmBeachTraffic::Reach(J) - V.Dimensions.X * .5;
                    if (On < 0. || On > 7000. || FMath::Abs(FVector::DotProduct(To, Left)) > 700.) continue;
                    const double Past = bRollsOn ? FPalmTrackBerth::Past(double(Me.Plan.TracksClear), Room) : 0.;
                    if (Past > 0. && bWas) Me.PastLine = 600.f;
                    const PalmLights::ELight Light = PalmLights::LightAt(PalmLights::FPlan(), T.WorldTime, 0., FVector2D(Dir));
                    const bool bRed = Light == PalmLights::ELight::Red;
                    if (WasAhead == J && Me.LineAhead >= -150.f && Room < -150. && Room > double(Me.LineAhead) - 200. && bRed) ++Me.OverRed;
                    Me.LightAhead = J;
                    Me.LineAhead = float(Room);
                    // Only just over the line, and he has not got away while it was amber: now the others have their green, and he waits for his next one.
                    const bool bLate = bAhead && bRed && Room > -200. - double(Me.PastLine) && FMath::Abs(V.Speed) < 30.f && PalmLights::LightAt(PalmLights::FPlan(), T.WorldTime - 3., 0., FVector2D(Dir)) == PalmLights::ELight::Red;
                    if (Room < (bWas || Me.PastLine > 0.f ? -150. - double(Me.PastLine) : -20.) && !bLate) break;
                    // At the amber who is over the line in a moment drives on, the others stop, and stay with that: asked anew all the way up to the line, one who has
                    // begun to roll out finds himself too near it at last, and drives over it just before the red.
                    const double Late = FMath::Max(FMath::Square(double(V.Speed)) / 700., bAhead ? double(V.Speed) * 1.3 : 0.);
                    if (bRed || (Light == PalmLights::ELight::Amber && ((bAhead && bWas && WasAhead == J) || Room > Late)))
                    {
                        Me.bHeld = true;
                        LightRoom = FMath::Max(0., Room + Past - 20.);
                    }
                    break;
                }
            Me.HeldRoom = Me.bHeld ? float(LightRoom) : 1.e6f;
            if (!Me.bHeld && Me.Phase != 1) Me.PastLine = 0.f;      // backing a little over the line he still waits for his green
            if (Me.bHeld) Me.SleepsUntil = 0.f;
            else if (bWas && Mood.Wakes > 0.f && FMath::Abs(V.Speed) < 30.f) Me.SleepsUntil = Now + Mood.Wakes;
        }
        if (Me.bHeld && Car && Car->Driver) Me.BlockedFor = 0.f;        // the player before him waits for the light, too: how long he is in the way counts from the green on
        // Farther on than his nose: what he passes, and how fast he may come up to it.
        float AheadPace = 1.e6f;
        bool bYieldsIn = false;
        Me.Out = Beside * 100.f;
        if (bAhead)
        {
            PalmAhead::FPlan& P = Me.Plan;
            if (Me.Phase == 2) P.Step = PalmAhead::EStep::None;
            else if (Me.Phase == 0 && Now >= P.NextLook) FPalmTrafficCar::LooksAhead(Me, V, T, *World, At, Dir, double(Beside) * 100., Length - Along);
            // Back in the lane, and not only two seconds older: when the queue stands he stands beside it yet.
            const bool bBesideYet = bHazards && Me.Phase == 0 && P.Side * Beside > 0.f && FMath::Abs(Beside) > .8f && Now < P.Until + 20.f;
            if (P.Step == PalmAhead::EStep::Returns && Now > P.Until && !bBesideYet) P.Step = PalmAhead::EStep::None;
            bYieldsIn = bHazards && P.Step == PalmAhead::EStep::Returns && Now < Me.YieldsIn && Me.YieldsFor < 9.f;
            Me.YieldsFor = bYieldsIn ? Me.YieldsFor + (FMath::Abs(V.Speed) < 30.f ? Dt : 0.f) : FMath::Max(0.f, Me.YieldsFor - Dt);
            if (bYieldsIn) AheadPace = FMath::Min(AheadPace, Me.YieldPace);
            const double Slow = (bForesees ? double(Mood.Brake) * 1.25 : FMath::Max(300., double(V.Road.BrakeDeceleration) * .55)) * V.Road.StopShare(), Front = V.Dimensions.X * .5;
            const bool bStandsNow = FMath::Abs(V.Speed) < 60.f, bWaits = P.Step == PalmAhead::EStep::Waits;
            const auto RoomBehind = [&]
            {
                FCollisionQueryParams RearPlan(SCENE_QUERY_STAT(PalmTrafficRearPlan), false, &V);
                FHitResult Behind2;
                const FVector Tail = At - Nose * (V.Hull->GetUnscaledBoxExtent().X + 12.f);
                return FPalmTrafficCar::CanBack(V, T, 230.) && !World->SweepSingleByChannel(Behind2, Tail, Tail - Nose * 220.f, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), RearPlan);
            };
            if (bWaits || P.Step == PalmAhead::EStep::Passes)
            {
                const double Room = FVector2D::DotProduct(P.Near - FVector2D(At), FVector2D(Dir)) - Front;
                AheadPace = float(bWaits && !P.bFree ? PalmAhead::StopsIn(Room - double(P.StopAt), Slow) : PalmAhead::StopsIn(Room - 300., Slow, double(P.Pace)));
                // Still so far from the line he needs that he would come to its corner first: slower.
                if (P.Step == PalmAhead::EStep::Passes && Room > -100. && Room < PalmAhead::SlowTill(double(P.Side) - double(Beside) * 100.)) AheadPace = FMath::Min(AheadPace, float(PalmAhead::SwingPace));
                P.Stood = bWaits ? (bStandsNow && !Me.bHeld ? P.Stood + Dt : P.Stood) : 0.f;
                if (!bBlocked && bStandsNow) Me.Why = bWaits ? TEXT("Ahead") : TEXT("Passing");
                // So near to it he does not get his nose past it: he backs, those behind him first.
                if (bWaits && Me.Phase == 0 && bStandsNow && !Me.bHeld && Room < double(P.Swing) && P.Stood > P.Need + 1.f && Now >= P.NextBack)
                {
                    P.NextBack = Now + 1.5f;
                    if (RoomBehind()) { Me.Phase = 1; Me.PhaseUntil = Now + 2.8f; Me.bRegain = Me.bStraightBack = true; }
                    else { Me.WantsRoomUntil = Now + 3.f; Me.bForHim = true; }
                }
            }
            else P.Stood = 0.f;
            if (bHoldsWheel) AheadPace = FMath::Min(AheadPace, Corner > 50. ? 150.f : 0.f);
            else if (bPasses && Corner < 1.e8)
            {
                V.Steering = P.Side > 0.f ? -1.f : 1.f;
                AheadPace = FMath::Min(AheadPace, Corner > 50. ? 150.f : 0.f);
            }
            // Not round its corner, or nose to nose with one who has the right of way on that side: he takes it back, and tries again.
            const bool bFaced = bPasses && bBlocked && Car && FVector::DotProduct(Car->GetActorForwardVector(), Nose) < -.5;
            P.Tight = bPasses && bStandsNow && !Me.bHeld ? P.Tight + Dt * (Corner <= 50. ? 1.f : bFaced ? .32f : .14f) : 0.f;
            if (P.Tight > .8f && Now >= P.NextBack)
            {
                P.NextBack = Now + 1.5f;
                if (RoomBehind()) { Me.Phase = 1; Me.PhaseUntil = Now + 2.2f; Me.bRegain = Me.bStraightBack = true; P.Step = PalmAhead::EStep::Waits; P.Tight = 0.f; P.NextLook = Now + 2.4f; }
                else { Me.WantsRoomUntil = Now + 3.f; Me.bForHim = true; }
            }
            if (Now < P.FootUntil)
            {
                // No way round him, at a corner or askew in the street: after four seconds he creeps past who lies there, as he always did,
                // and up to who stands there he rolls until the rules above see him, and those sound the horn.
                const bool bEnough = P.FootStood > 4.f;
                P.FootStood = P.bFootMan && P.Step == PalmAhead::EStep::None && !Me.bHeld && (bEnough || bStandsNow) ? P.FootStood + Dt : 0.f;
                const double Room = FVector2D::DotProduct(P.Foot - FVector2D(At), FVector2D(Dir)) - Front;
                AheadPace = FMath::Min(AheadPace, bEnough && P.bFootLies ? 200.f : float(PalmAhead::StopsIn(Room - (bEnough ? 120. : 380.), Slow, double(P.FootGoes))));
                if (!bBlocked && bStandsNow && !bWaits) Me.Why = TEXT("Person");
            }
            else P.FootStood = 0.f;
            if (Now < P.ShyUntil) AheadPace = FMath::Min(AheadPace, P.ShyPace);
            if (P.bHorn && Now >= Me.NextHorn) { Me.NextHorn = Now + 5.f; bHornNow = true; }
            P.bHorn = false;
        }
        // Past an accident, where one sees it: the more have driven on already the sooner the next one stops, and some are more curious than others.
        using EGawk = FPalmTrafficCar::EGawk;
        if (Me.Gawk >= EGawk::Stops && T.WorldTime > V.CurbUntil) Me.Gawk = EGawk::No;
        if (GPalmTrafficGawk != 0 && bAhead && Me.Phase == 0 && Me.Gawk < EGawk::Stops && Now < Me.HurtTill && Now >= Me.NextGawk && T.WorldTime > T.NextGawk && !bHeavy && !V.bPatrolUnit && V.ModelId != TEXT("PalmCab")
            && T.WorldTime > V.CurbUntil && T.WorldTime > V.HurryUntil && Now > Me.SirenUntil && FVector::DistSquared2D(At, T.Eye) < 9000. * 9000.)
        {
            Me.NextGawk = Now + .2f;
            if (Me.GawksAt != Me.HurtId)
            {
                Me.GawksAt = Me.HurtId;
                const int32 Dice = int32((Me.Id * 2654435761u >> 9) % 100), Many = (Mood.Gapes < 400.f ? 70 : Mood.Gapes > 540.f ? 20 : 50) + 30 * T.DroveOn;
                Me.Gawk = Dice < Many ? EGawk::Likes : EGawk::No;
                T.DroveOn = Dice < Many ? 0 : T.DroveOn + 1;
            }
            if (Me.Gawk == EGawk::Likes && (Me.Plan.Step == PalmAhead::EStep::None || Me.Plan.Step == PalmAhead::EStep::Returns)       // his tail is past it, too
                && !(Beside > .6f && FPalmTrafficCar::Besides(V, T, At, Dir, double(Beside) * 100., false)))
                for (const double More : {0., 500., 1100.})        // so far on that he comes to stand along the kerb, and not with his nose at it
                    if (FPalmTrafficPort::Curb(V, 1750. + FMath::Max(0., Beside * 100.) * 2.1 + More))
                    {
                        V.CurbUntil = T.WorldTime + 13.;
                        T.NextGawk = T.WorldTime + 50.;
                        Me.Gawk = EGawk::Stops;
                        ++T.Gawked;
                        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_GAWK car=%s number=%u stops=(%.0f,%.0f) for=(%.0f,%.0f) kmh=%.1f t=%.1f"), *Me.Name, Me.Id, V.CurbAt.X, V.CurbAt.Y, Me.HurtAt.X, Me.HurtAt.Y, V.Speed * .036f, Now);
                        break;
                    }
        }
        else if (Me.Gawk == EGawk::Stops && T.WorldTime < V.CurbUntil - 1. && FMath::Abs(V.Speed) < 15.f && FVector::DistSquared2D(At, V.CurbAt) < 110. * 110. && Now >= Me.NextGawk)
        {
            Me.NextGawk = Now + .4f;
            if (UPalmDrivers* const Drivers = UPalmDrivers::Of(World); Drivers && Drivers->Gawk(V, FVector(Me.HurtAt, At.Z))) Me.Gawk = EGawk::Out;
        }
        else if (Me.Gawk == EGawk::Likes && Now >= Me.HurtTill) { Me.Gawk = EGawk::No; ++T.DroveOn; }       // no room at the kerb
        if (bAhead && GPalmTrafficOvertake != 0 && Me.Phase == 0) FPalmTrafficCar::Overtakes(Me, V, T, At, Dir, double(Beside) * 100., Length - Along);

        // Who has to wait at the line, seen from afar: he rolls up to it, and if it is his turn by then he has not stopped at all.
        bool bLineWait = false, bLineFull = false, bFootStands = false, bDetours = false;
        uint32 LineFor = 0;
        if ((bForesees || bHazards) && Me.Phase == 0 && Me.Crossing.J != INDEX_NONE && Me.Crossing.Room > -60.f && Me.Crossing.Room < 5000.f && T.WorldTime > V.HurryUntil && FVector::DotProduct(Nose, Dir) > .9)
        {
            PalmManners::FCrossing& C = Me.Crossing;
            if (Now >= C.Seen)
            {
                C.Seen = Now + (C.Room < 1500.f ? .1f : .2f);
                C.For = bForesees && C.Room < 1600.f && !Me.bHeld ? FPalmTrafficCar::ExitFull(Me, V, T) : 0;
                C.bFull = C.For != 0;
                C.bStands = false;
                if (C.Room < 2000.f)
                    for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
                        if (Other.Car.id != Me.Id && Other.Car.active && Other.Car.speedMs < .5f && FVector::DistSquared2D(PH::ToUE(Other.Car.position), PalmBeachTraffic::JunctionCentre(C.J)) < 900. * 900. && !(Other.Port.IsValid() && Other.Port->bTaken && Other.Port->Still < 4.f)) { C.bStands = true; break; }
                if (bForesees && C.For == 0 && !C.bLights) C.For = FPalmTrafficCar::LetsFirst(Me, V, T);
                else if (bForesees && C.For == 0 && !Me.bHeld && C.Room < 900.f && C.Waited < 6.f) C.For = FPalmTrafficCar::LeftOver(Me, V, T);
                if (C.For == 0 && C.Room < 500.f && Now > C.Till) { C.Till = Now + 2.f; if (C.Waited > 6.f) C.Turn = Now + 4.f; }
                else if (C.For != 0 && !C.bFull && !C.bLights && C.Waited > 6.f + float(Me.Id % 4) && Now >= C.Turn) C.Turn = Now + 6.f;      // enough: whoever can still stop does
            }
            bLineWait = C.For != 0 && Now >= Me.GoesUntil && (!C.bFull || C.Waited < 12.f);
            bLineFull = bLineWait && C.bFull;
            LineFor = C.For;
            const bool bAtLine = bLineWait && FMath::Abs(V.Speed) < 40.f && C.Room < 350.f;
            C.Waited = bAtLine ? C.Waited + Dt : C.Waited;
            if (bLineWait) AheadPace = FMath::Min(AheadPace, C.Room < 45.f ? 0.f : float(PalmManners::RollsUp(double(C.Room) - 40., double(Mood.Brake) * 1.1)));
            if (bAtLine && C.Waited > .5f && C.Waited - Dt <= .5f) ++Me.GaveWay;
            // The street he wants into does not move: there are others.
            Me.FullFor = bAtLine && bLineFull ? Me.FullFor + Dt : FMath::Max(0.f, Me.FullFor - Dt);
            bDetours = bHazards && Me.FullFor > 7.f + float(Me.Id % 5) && Now >= Me.NextDetour;
        }
        else Me.FullFor = 0.f;
        if (bForesees && Me.Phase == 0 && Me.WayJunction != INDEX_NONE && T.WorldTime > V.HurryUntil && FVector2D::DotProduct(Me.WayIn, Me.WayOut) < .7)
            if (const double Till = FPalmTrafficCar::FootAcross(Me, V, T, At); Till < 1.e8)
            {
                AheadPace = FMath::Min(AheadPace, Till < 25. ? 0.f : float(PalmManners::RollsUp(Till, double(Mood.Brake) * 1.15)));
                if (!bBlocked && FMath::Abs(V.Speed) < 60.f) { Me.Why = TEXT("Person"); bFootStands = true; }
            }

        const auto Stands = [Clock = T.WorldTime](const FPalmTrafficCar* Whose) { return Whose && Whose->bHeld && Clock - Whose->LastWorldTime < .5; };      // at a red light: he is in nobody's way
        bool bGiveWay = false, bNoRoom = false, bGapWait = false, bLineStands = false;
        double GiveRoom = 0.;       // cm he has to stop in, where he gives way close to the middle of the crossing
        double RollsOut = 0.;       // cm he may still roll out over his line while he waits to turn left
        for (int32 J = 0; GPalmTrafficTurns != 0 && J < ph::map::JunctionCount && !bGiveWay; ++J)
        {

            if (PalmBeachTraffic::Active() ? PalmBeachTraffic::IsBend(J) : pt::IsBend(J)) continue;
            const FVector Centre = PalmBeachTraffic::Active() ? PalmBeachTraffic::JunctionCentre(J) : PH::ToUE(ph::map::Junctions[static_cast<std::size_t>(J)]);

            const double MineAway = FVector::Dist2D(At, Centre);
            if (MineAway > 1700. || MineAway < 1000. || FVector::DotProduct(Centre - At, Nose) <= 0.) continue;
            const bool bByWay = GPalmTrafficTurns >= 2 && Me.WayJunction == J && Me.Phase == 0;
            for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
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
                for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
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
                    if (On < FMath::Max(Fast, 350.) * Seconds + 300.) { bGiveWay = bGapWait = true; RollsOut = MineAway - 1080.; Me.Lead = Other.Car.id; break; }
                }
            }
            if (bByWay && !bGiveWay)
            {

                const FVector2D Middle(Centre), Out = Me.WayOut, OutRight(-Out.Y, Out.X);
                const double Need = 700. + V.Dimensions.X;
                for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
                {
                    if (Other.Car.id == Me.Id || !Other.Car.active || !Other.Car.aiControlled || Other.Car.speedMs > 1.5f) continue;
                    const FVector2D Rel = FVector2D(PH::ToUE(Other.Car.position)) - Middle;
                    const double Along2 = FVector2D::DotProduct(Rel, Out), Beside2 = FVector2D::DotProduct(Rel, OutRight) - 163.;
                    if (Along2 < 250. || Along2 - double(Other.Car.length) * 50. > Need || FMath::Abs(Beside2) > 190.) continue;
                    bGiveWay = true; bNoRoom = true; Me.Lead = Other.Car.id;
                    break;
                }
            }
            if (bAhead && bByWay && !bGiveWay && Me.BoxWait < 18.f)
                if (const uint32 In = FPalmTrafficCar::InTheBox(Me, V, T, Centre, PalmBeachTraffic::Reach(J))) { bGiveWay = true; bNoRoom = true; Me.Lead = In; Me.BoxWait += Dt; }
        }
        if (Me.WayJunction == INDEX_NONE) Me.BoxWait = 0.f;
        if (bForesees && bGiveWay && Me.WayJunction != INDEX_NONE) GiveRoom = FVector::Dist2D(At, PalmBeachTraffic::JunctionCentre(Me.WayJunction)) - 1020.;
        if (bGiveWay && Now < Me.GoesUntil) bGiveWay = bNoRoom = bGapWait = false;
        // Over the line already, and out of the way of those who cross: he turns when the others get their red, and holds up nobody behind him for another round of the lights.
        const bool bRollsOut = bAhead && bGapWait && RollsOut > 0. && !bBlocked && !Me.bHeld && Me.Phase == 0 && Me.LightAhead != INDEX_NONE;
        Me.LeftWait = bGapWait ? Me.LeftWait + Dt : FMath::Max(0.f, Me.LeftWait - Dt);
        if (Me.bHeld && !bBlocked && LightRoom < 300.) Me.Why = TEXT("Red");
        if (bGiveWay && !bBlocked) Me.Why = bNoRoom ? TEXT("NoRoom") : TEXT("GivingWay");
        if (bLineWait && !bGiveWay && !bBlocked && FMath::Abs(V.Speed) < 60.f && Me.Crossing.Room < 350.f) { Me.Why = bLineFull ? TEXT("NoRoom") : TEXT("GivingWay"); Me.Lead = LineFor; bLineStands = true; }
        if (bGiveWay && !Me.bWaiting) { if (bNoRoom) ++Me.NoRoom; else ++Me.Waits; }
        Me.bWaiting = bGiveWay || bLineStands || bFootStands;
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
            const bool bForPlan = bAhead && Me.Plan.Step == PalmAhead::EStep::Waits && Me.Plan.bHim && !Me.bHeld && FMath::Abs(V.Speed) < 60.f;
            const bool bInTheWay = bForPlan || (bBlocked && FMath::Abs(V.Speed) < 60.f && (bHeroAhead || (bSeated && !Me.bHeld) || bNobodys));       // the player waits for the light like everybody
            Me.HornWait = bInTheWay ? Me.HornWait + Dt : 0.f;
            if (!bInTheWay) Me.HornsThisStand = 0;
            const bool bNoUse = bHazards && !bHeroAhead && !bSeated && !bForPlan;        // nobody sits in it whom a horn could move: once, by the one or the other
            if (GPalmTrafficTurns >= 2 && Me.HornWait > Mood.Horn + (bNoUse ? 2.5f : 0.f) && Me.HornsThisStand < (bHeroAhead || bSeated || bForPlan ? 3 : bNoUse ? 1 : 2) && Now >= Me.NextHorn && (!bNoUse || T.Clock >= T.NextHorn))
            {
                Me.NextHorn = Now + 7.f; ++Me.HornsThisStand; bHornNow = true;
                if (bNoUse) T.NextHorn = T.Clock + 3.;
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
        {
            // A passing unit across the street must not cancel the lane
            // needed by one closing from the rear. Rank by lane and time
            // to reach us, using travel direction even in a three-point turn.
            const APalmVehicle* Urgent = nullptr;
            const double Going = FVector::DotProduct(V.Road.Velocity, Dir);
            double FirstSiren = UE_BIG_NUMBER;
            for (const APalmVehicle* W : T.Law)
            {
                if (W == &V || W->bCrewOut || FMath::Abs(W->Speed) < 350.f) continue;
                const FVector To = W->GetActorLocation() - At;
                const double On = FVector::DotProduct(To, Dir), Same = FVector::DotProduct(W->GetActorForwardVector(), Dir);
                const double Coming = FVector::DotProduct(W->Road.Velocity, Dir), Over = FVector::DotProduct(To, Left);
                // A fast convoy catches stopped traffic before it can pull
                // over. Allow time for a steering input and a lane change.
                const double Notice = FMath::Clamp((Coming - Going)*2.6 + 620., 4500., 7450.);
                const bool bBehind = Same > .7 && On < -350. && On > -Notice && Coming > 150.;
                const bool bComes = Same < -.7 && On > 0. && On < 5500. && Coming < -150.;
                if ((!bBehind && !bComes) || FMath::Abs(To.Z) > 300. || FMath::Abs(Over) > 750.) continue;
                const double Closing = bBehind ? Coming - Going : Going - Coming;
                if (bBehind && Closing < -120. && On < -1500.) continue;
                const bool bInLane = FMath::Abs(Over + double(Beside) * 100.) < 260.;
                const double Seconds = FMath::Abs(On) / FMath::Max(Closing, 300.);
                const double Priority = Seconds + (bInLane ? 0. : bBehind ? .7 : 3.);
                if (Priority < FirstSiren) { FirstSiren = Priority; Urgent = W; }
            }
            if (Urgent)
            {
                const FVector To = Urgent->GetActorLocation() - At;
                const double On = FVector::DotProduct(To, Dir);
                const bool bBehind = On < 0., bComes = !bBehind;
                if (Now > Me.SirenUntil)
                {
                    ++T.Yielded;
                    if (T.Yielded % 20 == 1) UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_LAW aside car=%s number=%u t=%.1f from=%s far_m=%.0f so_far=%d"), *Me.Name, Me.Id, Now, bBehind ? TEXT("behind") : TEXT("ahead"), FMath::Abs(On) * .01, T.Yielded);
                }
                Me.SirenUntil = Now + 1.5f;
                Me.bSirenBehind = bBehind;
                Me.SirenAside = float(FMath::Clamp(PalmBeachTraffic::KerbRoom(At, Dir) - V.Dimensions.Y * .5 - 45., 0., 90.));       // no farther: beyond the line stand parked cars
                if (bAhead && GPalmTrafficPullOver != 0)
                {
                    // Over as far as there is street, and there he stands until it is by; then one after another they pull out again.
                    if (Now >= Me.NextRight) { Me.NextRight = Now + .25f; Me.RightRoom = float(FPalmTrafficCar::RoomRight(Me, V, T, At, Dir, double(Beside) * 100., 250., 1100.)); }
                    Me.SirenAside = Me.RightRoom;
                    Me.bMadeWay = true;
                    Me.SirenUntil = Now + 1.1f + .35f * float(Me.Id % 4);
                    const bool bMyHalf = bComes && FMath::Abs(FVector::DotProduct(To, Left) + double(Beside) * 100.) < 260.;
                    const bool bWas = Me.bPullsOver;
                    // No room to pull over, or no more time for it before the line: then on with it, until there is some. In the crossing nobody pulls over.
                    const double ToLine = Me.Crossing.J == INDEX_NONE ? 1.e6 : double(Me.Crossing.Room);
                    // A narrow shoulder permits a sidestep, not a stop in
                    // front of the convoy. Leave space for both hulls. A
                    // stopped car already on the edge waits for a safe merge.
                    const double Clear = bBehind ? .5 * (V.Dimensions.Y + Urgent->Dimensions.Y) + 18. : 70.;
                    const bool bWaiting = bWas && Beside < -.7f && V.Speed < 85.f;
                    Me.bPullsOver = (bBehind || bMyHalf) && (bWaiting || Me.RightRoom >= Clear) &&
                        (bWas || ToLine > FMath::Square(double(V.Speed)) / (3. * double(Mood.Brake)) + 40.);
                    if (!Me.bPullsOver && ToLine < 1500.) Me.SirenAside = FMath::Min(Me.SirenAside, 90.f);        // the street beyond may be narrower
                    if (bBehind && !Me.bPullsOver) Me.bSirenBehind = false;
                    Me.bWasOver |= Me.bPullsOver;
                    if (Me.bPullsOver && !bWas) ++Me.PulledOver;
                }
            }
        }

        // The first fast car reaches the queue before the sirens do. A driver
        // with the pursuit visible in the mirror uses the available shoulder
        // early, instead of moving into the gap between the two cars.
        const bool bMayYield = bAhead && GPalmTrafficSiren && GPalmTrafficPullOver &&
            !T.Law.IsEmpty() && Me.Phase==0 && !bPasses && !bDodges && T.WorldTime>=V.CurbUntil &&
            Me.WayJunction==INDEX_NONE && (Dir|Nose)>.85 && FMath::Abs(Beside)<4.5f;
        if (const APalmVehicle* Lead=T.Pursued.Get(); Lead && Lead!=&V && bMayYield)
        {
            const FVector Rel=At-Lead->GetActorLocation();
            const double Long=Rel|Dir, Pace=Lead->Road.Velocity|Dir;
            const double Cross=FMath::Abs((Rel|Left)-Beside*100.);
            const double Closing=Pace-(V.Road.Velocity|Dir);
            const double Reach=FMath::Clamp(2100.+Pace*2.7,3900.,9300.);
            if (Long>0. && Long<Reach && FMath::Abs(Rel.Z)<225. && Cross<470. &&
                Pace>470. && Closing>-145. && (Lead->GetActorForwardVector()|Dir)>.77)
            {
                const bool bHears=T.Law.ContainsByPredicate([Lead](const APalmVehicle* Unit)
                {
                    return !Unit->bCrewOut && FVector::DistSquared2D(Lead->GetActorLocation(),Unit->GetActorLocation())<FMath::Square(9500.);
                });
                if (bHears)
                {
                    const double LineRoom=Me.Crossing.J==INDEX_NONE ? 1.e6 : Me.Crossing.Room;
                    const double Clear=.5*(V.Dimensions.Y+Lead->Dimensions.Y)+26.;
                    const double Need=FMath::Square(double(V.Speed))/(2.*FMath::Max(200.,double(Mood.Brake)))+315.;
                    if (bYielding || (LineRoom>Need && Long>760. && V.Speed>125.f))
                    {
                        const double Room=FPalmTrafficCar::RoomRight(Me,V,T,At,Dir,Beside*100.,314.,
                            FMath::Clamp(Need+500.,1080.,2330.));
                        if (Room>=Clear)
                        {
                            if (!bYielding)
                                UE_LOG(LogTemp,Display,TEXT("PALM_TRAFFIC_CONVOY car=%s id=%u range=%.0f closing=%.0f room=%.0f line=%.0f t=%.2f"),
                                       *Me.Name,Me.Id,Long,Closing,Room,LineRoom,Now);
                            Me.ConvoyUntil=Now+1.72f;
                            Me.ConvoySpace=float(FMath::Min(Room,Clear+55.));
                        }
                        else if (Room<Clear-10.) Me.ConvoyUntil=-1.f;
                    }
                }
            }
        }
        if (!bMayYield || !T.Pursued.IsValid()) Me.ConvoyUntil=-1.f;
        if (Me.ConvoyUntil>Now)
        {
            // A pedestrian, parked car or tighter bend can take the space
            // away from him, even while the pursuit is alongside.
            const double Room=FPalmTrafficCar::RoomRight(Me,V,T,At,Dir,Beside*100.,Me.ConvoySpace,890.);
            Me.SirenUntil=FMath::Max(Me.SirenUntil,Me.ConvoyUntil);
            Me.SirenAside=float(Room);
            Me.bPullsOver=Room>=Me.ConvoySpace-25.f || Beside<-2.2f;
            Me.bMadeWay=Me.bWasOver=true;
            Me.bSirenBehind=false;
        }
        // Before he pulls out again he looks who comes up in the lane.
        if (!Me.bPullsOver) Me.KerbWait = 0.f;
        else if (Now >= Me.SirenUntil && Me.Aside < -60.f && Me.KerbWait < 10.f && FPalmTrafficCar::LaneTaken(Me, V, T, At, Dir, double(Beside) * 100.)) { Me.SirenUntil = Now + .2f; Me.KerbWait += .2f; }
        if (Now >= Me.SirenUntil)
        {
            if (Me.bMadeWay && Me.Aside < -60.f) Me.LeavesKerb = T.WorldTime + 2.2;        // and goes on looking till he is out, as a cab does: the one behind him pulls out as well, and is faster
            Me.bPullsOver = Me.bMadeWay = false; Me.bWasOver &= Me.Aside < -30.f && Me.Phase == 0;
        }
        // It comes to the crossing before him from another street: he stays at the line, whatever the light says.
        if (bAhead && GPalmTrafficPullOver != 0 && T.Law.Num() > 0 && Me.Phase == 0 && Me.Crossing.J != INDEX_NONE && Me.Crossing.Room > -60.f && Me.Crossing.Room < 2600.f)
            for (const APalmVehicle* W : T.Law)
            {
                if (W == &V || W->bCrewOut || FMath::Abs(W->Speed) < 450.f) continue;
                const FVector2D To = FVector2D(PalmBeachTraffic::JunctionCentre(Me.Crossing.J) - W->GetActorLocation()), Its(W->GetActorForwardVector());
                const double On = FVector2D::DotProduct(To, Its);
                if (On < -300. || On > 6500. || FMath::Abs(FVector2D::CrossProduct(Its, To)) > 900. || FVector2D::DotProduct(Its, FVector2D(Dir)) > .7) continue;
                AheadPace = FMath::Min(AheadPace, Me.Crossing.Room < 45.f ? 0.f : float(PalmManners::RollsUp(double(Me.Crossing.Room) - 40., double(Mood.Brake) * 1.5)));
                if (!bBlocked && FMath::Abs(V.Speed) < 60.f) Me.Why = TEXT("Siren");
                break;
            }

        const bool bLetsBack = Car && Car->Driver && Car->Throttle < -.04f && Car->Speed < 15.f;         // the player before him wants to back: no way round him now
        if (Me.Phase != 1 && Me.Plan.Step != PalmAhead::EStep::Passes && Me.BlockedFor > 6.f && bBlocked && !bPerson && bMayRound && !bLetsBack && !bLaw && (!Me.bHeld || bLocked) && (!Car || FMath::Abs(Car->Speed) < 60.f) && Now >= Me.NextTry)
        {
            Me.NextTry = Now + 1.f;
            bool bFree = true;
            for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
            {
                if (Other.Car.id == Me.Id || (Car && Car->TrafficPort.IsValid() && Other.Car.id == Car->TrafficPort->Id)) continue;
                const FVector To = PH::ToUE(Other.Car.position) - At;
                const double Ahead = FVector::DotProduct(To, Nose), ToLeft = -FVector::DotProduct(To, Right);
                if (bAhead && Ahead > 900.)
                {
                    const double Goes = FVector::DotProduct(PH::DirToUE(Other.Car.velocity), Nose) * 100.;        // it drives away from him, stands well beyond, or comes, but not in time
                    if (Goes > 200. || (Goes > -60. && Ahead > 2000.) || Ahead + Goes * 7. > 1500.) continue;
                }
                if (Ahead > -600. && Ahead < 4500. && ToLeft > 60. && ToLeft < 560.) { bFree = false; break; }
            }
            Me.bRegain = (bWaitsToo && bOncoming) || bLocked;
            // The one before him stands behind others: round it there is nowhere to go.
            if (bHazards && bFree && Car && !bOncoming)
                for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
                {
                    if (Other.Vehicle.Get() == Car || Other.Car.id == Me.Id || !Other.Car.active || Other.Car.speedMs > 1.f) continue;
                    const FVector To = PH::ToUE(Other.Car.position) - Car->GetActorLocation();
                    const double On = FVector::DotProduct(To, Dir) - double(Other.Car.length) * 50. - Car->Dimensions.X * .5;
                    if (On > -100. && On < V.Dimensions.X + 500. && FMath::Abs(FVector::DotProduct(To, Right)) < 170.) { bFree = false; Me.NextTry = Now + 4.f; break; }
                }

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
            const bool bBehind = World->SweepSingleByChannel(Thing, Tail, Tail - Nose * (Me.bStraightBack && GPalmTrafficTurns < 3 ? 120.f : 220.f), FQuat::Identity, ECC_Pawn, FCollisionShape::MakeSphere(60.f), Rear)
                || (bAhead && !FPalmTrafficCar::CanBack(V, T, 120.));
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
            // Before the cab leaves the kerb he looks who comes along beside him, and until it is out. When he has waited long enough he goes as soon as nobody is right
            // beside him, and whoever comes lets him in: but not into the side of one who drives by.
            bool bLooksFirst = false, bGoesBefore = false;
            const bool bOut = bAhead && T.WorldTime < Me.LeavesKerb && Beside < -.9f && !bPasses;       // the wheel is over long before the car is
            if (bOut) Me.LeavesKerb = FMath::Max(Me.LeavesKerb, T.WorldTime + .3);
            if ((Me.Aside > -60.f && !bOut) || bCurb) Me.CurbWait = 0.f;
            else if (bAhead && T.WorldTime < Me.LeavesKerb && !bPasses)
            {
                bLooksFirst = FPalmTrafficCar::Besides(V, T, At, Dir, double(Beside) * 100., Me.CurbWait > 14.f, &bGoesBefore);
                if (bGoesBefore) Me.Aside = FMath::Min(Me.Aside, Beside * 100.f);
                if (bLooksFirst) { Me.CurbWait += Dt; Me.LeavesKerb = T.WorldTime + 2.2; if (!bBlocked) Me.Why = TEXT("Kerb"); }
            }
            const bool bShy = bAhead && Now < Me.Plan.ShyUntil;
            // Somebody passes him: a little to the right. And he himself stays out until he is by, and nobody is beside him any more.
            if (Now < Me.LetsBy && Now >= Me.SirenUntil && Now >= Me.NextRight) { Me.NextRight = Now + .25f; Me.RightRoom = float(FPalmTrafficCar::RoomRight(Me, V, T, At, Dir, double(Beside) * 100., 140., 1500.)); }
            const bool bBeside = Me.Pass.Step == PalmManners::EPass::Beside || (Me.Pass.Step == PalmManners::EPass::Back && Me.Pass.bOut);
            Me.AsideTarget = Me.Phase == 2 ? 310.f : bCurb && ToCurb < 2300. ? -V.CurbAside : bLooksFirst ? Me.Aside : bPasses ? Me.Plan.Side : bYieldsIn ? Me.Out : bCreep ? CreepAside : bBeside ? Me.Pass.Side : bShy ? -Me.Plan.Shy : Now < Me.SirenUntil ? -Me.SirenAside : Now < Me.LetsBy ? -Me.RightRoom : 0.f;
            // A rear impact can carry a car onto the shoulder. The
            // short recovery controller has no overtaking plan. Use the
            // measured space still free along that edge until the car at
            // its rear quarter has passed, then rejoin on the usual arc.
            if (bStruckBook && Me.Phase == 0 && T.WorldTime - Me.StruckFreeAt < 5. &&
                Beside < -.78f && !bCurb && !bPasses && !bShy && Me.WayJunction == INDEX_NONE &&
                Along > 600. && Length - Along > 1800. && FVector::DotProduct(Dir, Nose) > .86 &&
                FPalmTrafficCar::Besides(V,T,At,Dir,100.*Beside,false,nullptr))
            {
                const double Room = FPalmTrafficCar::RoomRight(Me,V,T,At,Dir,100.*Beside,250.,1550.);
                if (Room > 70.)
                {
                    Me.AsideTarget = -float(FMath::Min(Room,-100.*Beside));
                    Me.bSirenBehind = false;
                }
            }
            // Out round something: as briskly as the room before it asks for.
            const float Brisk = !bPasses ? (bAhead && (Me.Plan.Step == PalmAhead::EStep::Returns || Me.Gawk >= EGawk::Stops) ? FMath::Clamp(V.Speed * .32f, 160.f, 300.f) : bBerths ? float(GPalmTrafficBerthGoesIn != 0 ? FPalmTrackBerth::Rate(double(V.Speed), double(Me.AsideTarget - Me.Aside), double(Me.HeldRoom)) : FPalmTrackBerth::Rate(double(V.Speed))) : bDodges ? FMath::Clamp(Me.Plan.Shy * 2.f, 160.f, 420.f) : 160.f) : float(FMath::Clamp(FMath::Abs(double(Me.AsideTarget - Me.Aside)) / FMath::Max(.35, (RoomToIt - 350.) / FMath::Max(200., double(V.Speed))), V.Speed < 350.f ? 330. : 160., 420.));
            const bool bCalmly = bAhead && !bPasses && !bShy && Me.Phase == 0 && (Me.Pass.Step != PalmManners::EPass::None || Now < Me.LetsBy);
            Me.Aside = FMath::FInterpConstantTo(Me.Aside, Me.AsideTarget, Dt, Me.ConvoyUntil>Now ? 260.f : !bCalmly ? Brisk : Me.Pass.Step == PalmManners::EPass::Beside ? 210.f : 120.f);

            FVector ToCorner = V.Route[V.NextStop] - At; ToCorner.Z = 0;
            const float Pace = Me.Phase == 2 ? .7f : !bForesees && (ToCorner.SizeSquared2D() < FMath::Square(TurnEntry + 500.f)) ? .5f : 1.f;
            // Into the corner at a town's pace, and the foot off the gas for it in good time.
            float Corner2 = 1.e6f;
            if (bForesees && Me.Phase == 0)
            {
                const double Away = ToCorner.Size2D();
                if (Away < 2500.)
                {
                    // To the right it is a tight one, to the left he has the whole crossing.
                    const FVector2D Out = FVector2D(V.Route[(V.NextStop + 1) % Corners] - Next).GetSafeNormal();
                    const double Own = double(V.TrafficSpeed) * double(Mood.Pace);
                    Me.CornerPace = Me.Crossing.bStands ? 300.f : float(FVector2D::CrossProduct(FVector2D(Dir), Out) > 0. ? FMath::Clamp(Own * .5, 400., 500.) : FMath::Clamp(Own * .62, 480., 640.));
                    if (Away < double(TurnEntry) + 300.) Me.CornerTill = Now + 5.f;
                }
                Corner2 = float(PalmAhead::StopsIn(Away - double(TurnEntry) - 120., double(Mood.Brake), Away < 2500. ? double(Me.CornerPace) : 450.));
            }

            bool bKeepRoom = false;
            if (GPalmTrafficTurns >= 2 && Me.Phase == 0)
            {
                const bool bAll = GPalmTrafficTurns >= 3;       // else only for the player, when he stands and wants to go backwards
                const double HalfMine = V.Dimensions.X * .5;
                for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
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
                const double Slow = (bForesees ? double(Mood.Brake) * 1.15 : FMath::Max(300., double(V.Road.BrakeDeceleration) * .55)) * V.Road.StopShare();       // sooner in the rain
                const double Gap2 = double(Mood.Gap) + (bForesees ? 95. : 0.);        // between the bodies as they are drawn it is less
                Me.BehindId = 0;
                const FVector Mine2 = V.Hull->GetUnscaledBoxExtent();
                // The street he turns into: he sees who stands there before his nose points at it. The same while he is on his way back to his line, and points past the one who stands on it.
                const double Till = Length - Along;
                const bool bTurnsSoon = bAhead && !bPasses && Till < 2600., bTurnsNow = bAhead && !bPasses && FVector::DotProduct(Nose, Dir) < .9985;
                const FVector2D Leg = bTurnsSoon ? FVector2D(V.Route[(V.NextStop + 1) % Corners] - Next).GetSafeNormal() : FVector2D(Dir);
                for (const FPalmTrafficState::FCar& Other : FPalmTrafficNear(T, Me))
                {
                    const APalmVehicle* W = Other.Vehicle.Get();
                    if (!W || W == &V || !W->Hull) continue;
                    const FVector To = W->GetActorLocation() - At, Its = W->Hull->GetUnscaledBoxExtent();
                    // Beside him and a little ahead, somebody wants back into the lane: he lets him in.
                    if (Other.Port.IsValid() && Other.Port->Pass.Step == PalmManners::EPass::Back && Other.Port->bTaken && FMath::Abs(To.Z) < 300. && FVector::DotProduct(W->GetActorForwardVector(), Dir) > .9)
                    {
                        const double On = FVector::DotProduct(To, Dir), Room = On - Its.X - Mine2.X - Gap2, Goes = FMath::Max(0., FVector::DotProduct(W->Road.Velocity, Dir));
                        if (On > 0. && Room < 1500. && FMath::Abs(FVector::DotProduct(To, Left) + double(Beside) * 100.) < 420.) Follow = FMath::Min(Follow, float(Room > 0. ? FMath::Sqrt(Goes * Goes + 2. * Slow * Room) : FMath::Max(0., Goes - 260.)));
                    }
                    for (int32 Street = bTurnsNow && !(Me.Pass.Step == PalmManners::EPass::Beside && Other.Car.id == Me.Pass.What) ? 0 : 1; Street < (bTurnsSoon ? 2 : 1); ++Street)
                    {
                        const FVector2D Runs = Street == 0 ? FVector2D(Dir) : Leg, Rel = Street == 0 ? FVector2D(To) + FVector2D(Left) * double(Beside) * 100. : FVector2D(W->GetActorLocation() - Next);
                        if (FVector2D::DotProduct(FVector2D(W->GetActorForwardVector()), Runs) < .8 || FMath::Abs(FVector2D::CrossProduct(Runs, Rel)) > Mine2.Y + Its.Y - 20. || FMath::Abs(To.Z) > 300.) continue;
                        const double On = FVector2D::DotProduct(Rel, Runs) - Its.X;
                        if (On < (Street == 0 ? 0. : -200.) || On > 3000.) continue;
                        const double Goes = FMath::Max(0., FVector2D::DotProduct(FVector2D(W->Road.Velocity), Runs)), Room = (Street == 0 ? On : Till + On - 250.) - Mine2.X - Gap2;
                        const float Pace3 = float(FMath::Sqrt(Goes * Goes + 2. * Slow * FMath::Max(0., Room)));
                        if (Pace3 < Follow) { Follow = Pace3; bAtEdge = false; }
                    }
                    const double Before = FVector::DotProduct(To, Nose);
                    if (Before <= 0. || Before > 5000. || FMath::Abs(To.Z) > 300.) continue;
                    // Askew it takes more of the width and less of the length.
                    const double Same = FVector::DotProduct(W->GetActorForwardVector(), Nose), Askew = bManners ? FMath::Sqrt(FMath::Max(0., 1. - Same * Same)) : 0.;
                    const double Wide = bManners ? Its.Y * FMath::Abs(Same) + Its.X * Askew : Its.Y, Deep = bManners ? Its.X * FMath::Abs(Same) + Its.Y * Askew : Its.X;
                    if (FMath::Abs(FVector::DotProduct(To, Right)) > Mine2.Y + Wide + 15. || (!bManners && Same < .5)) continue;
                    if (bPasses)
                    {
                        // How wide it is along the street counts, not before his nose, which points across it by now.
                        const double Same2 = FVector::DotProduct(W->GetActorForwardVector(), Dir), Wide2 = Its.Y * FMath::Abs(Same2) + Its.X * FMath::Sqrt(FMath::Max(0., 1. - Same2 * Same2));
                        if (Other.Car.id == Me.Plan.What || FMath::Abs(FVector::DotProduct(To, Left) + double(Beside) * 100. - double(Me.Plan.Side)) > Mine2.Y + Wide2 + 10.) continue;
                    }
                    if (bBerths && GPalmTrafficBerthGoesIn != 0)
                    {
                        // On his way over for a crawler his nose points at the kerb, and he goes past who is parked there.
                        const PalmAhead::FSpan Span = PalmAhead::SpanOf(FVector2D(To), FVector2D(W->GetActorForwardVector()), FVector2D(W->Dimensions.X * .5, W->Dimensions.Y * .5), FVector2D(Dir), double(Beside) * 100.);
                        if (!FPalmTrackBerth::Crosses(Span.Right, Span.Left, double(Beside) * 100., double(Me.Plan.Shy), V.Dimensions.Y * .5)) continue;
                    }
                    const double Goes = FMath::Max(0., FVector::DotProduct(W->Road.Velocity, Nose));
                    // So much more than when both stand as he drives in most of a second, by his temper: he follows, and does not ride up and brake.
                    // The one he pulls out to pass: he picks up speed while he moves over, and not when he is over.
                    const bool bHim = Me.Pass.Step == PalmManners::EPass::Beside && Other.Car.id == Me.Pass.What;
                    const double Room = Before - Mine2.X - Deep - (bHim ? 150. : Gap2), Want = bAhead && !bHim ? (.35 + double(Mood.Gap) * .004) * FMath::Clamp(double(V.Speed), 0., Goes) : 0.;
                    float Pace2 = float(Want > 0. && Room < Want ? Goes * FMath::Clamp(.6 + .4 * Room / Want, .5, 1.) : FMath::Sqrt(Goes * Goes + 2. * Slow * FMath::Max(0., Room - Want)));
                    // Up to one that stands across his way he creeps, until he has it before his nose: only then does he begin to look for a way round it.
                    if (bManners && Same < .8) Pace2 = FMath::Max(Pace2, 150.f);
                    if (Pace2 < Follow) bAtEdge = FMath::Abs(FVector::DotProduct(To, Right)) > Mine2.Y + Wide - 12.;
                    if (Same > .9 && (Me.BehindId == 0 || Room < double(Me.BehindRoom))) { Me.BehindId = Other.Car.id; Me.BehindRoom = float(Room); Me.BehindGoes = float(Goes); }
                    Follow = FMath::Min(Follow, Pace2);
                }
                for (int32 J = 0; J < ph::map::JunctionCount; ++J)
                {
                    if (PalmBeachTraffic::Active() ? PalmBeachTraffic::IsBend(J) : pt::IsBend(J)) continue;
                    const FVector To = (PalmBeachTraffic::Active() ? PalmBeachTraffic::JunctionCentre(J) : PH::ToUE(ph::map::Junctions[static_cast<std::size_t>(J)])) - At;
                    const double Away = To.Size2D();
                    if (Away < 1000. || Away > 5000. || FVector::DotProduct(To, Nose) <= 0. || FMath::Abs(FVector::DotProduct(To, Right)) > 700.) continue;
                    // With the right of way, or on green, and nobody in the way, he need not come down to a walk.
                    const double Over = bForesees && J == Me.Crossing.J && !Me.bHeld && !bLineWait && PalmManners::GoesOn(Me.Crossing) && (Me.Crossing.bLights || Me.Crossing.bMain) && !Me.Crossing.bStands ? 860. : bForesees && Me.Crossing.bStands ? 480. : 680.;
                    Follow = FMath::Min(Follow, float(FMath::Sqrt(Over * Over + 2. * Slow * FMath::Max(0., Away - 1700.))));
                }
            }
            // The strip before his own body is free, and still he stands: the other one is beside his way rather than in it. He creeps on, and stops for whatever comes
            // before his nose.
            const bool bEdge = GPalmTrafficEdge != 0 && bAtEdge && Me.Phase == 0 && !bBlocked && !Me.bHeld && !bGiveWay && !bKeepRoom && !bCurb && Follow < 60.f && FMath::Abs(V.Speed) < 60.f;
            if (Follow < 60.f && !bAtEdge && !bBlocked && (!Me.bHeld || LightRoom >= 300.) && !bGiveWay && !bKeepRoom && FMath::Abs(V.Speed) < 60.f) Me.Why = TEXT("Line");       // behind others that stand
            Me.EdgeWait = bEdge ? Me.EdgeWait + Dt : 0.f;
            if (Me.EdgeWait > 4.f) { Me.EdgeWait = 0.f; Me.EdgeUntil = Now + 5.f; }
            if (Now < Me.EdgeUntil && bAtEdge) Follow = FMath::Max(Follow, 170.f);
            if (bCurb) Follow = ToCurb < 25. ? 0.f : FMath::Min(Follow, float(FMath::Sqrt(2. * (Me.Gawk >= EGawk::Stops ? 130. : 260.) * ToCurb)));
            if (Me.bHeld) Follow = LightRoom < 30. ? 0.f : FMath::Min(Follow, bForesees ? float(PalmManners::RollsUp(LightRoom - 20., double(Mood.Brake))) : float(FMath::Sqrt(2. * 420. * LightRoom)));
            if (Now < Me.SirenUntil && Me.bSirenBehind) Follow = FMath::Min(Follow, V.TrafficSpeed * .7f);
            // Over first, then he stands: an even foot on the brake all the way.
            // He stays behind the line, over or not: one that rolled on until he was over far enough came to a stand out in the crossing.
            const bool bLineNear = Me.bPullsOver && Me.Crossing.J != INDEX_NONE && Me.Crossing.Room < 2600.f;
            if (Me.bPullsOver)
            {
                const bool bCrossingLane = Beside * 100.f > 40.f - Me.SirenAside && !(bLineNear && Me.Crossing.Room < 45.f);
                // A car steering toward a free shoulder still needs forward travel.
                // Keep some rolling speed until the rear quarter clears the lane.
                // Never raise an existing traffic, obstacle or braking speed limit.
                const bool bCoastAside = Me.ConvoyUntil > Now && !bLineNear && !bBlocked && !bGiveWay &&
                    !bKeepRoom && !Me.bHeld && !bCurb && !bShy && Me.SirenAside >= Me.ConvoySpace - 25.f;
                const float RollLimit = bCoastAside ? FMath::Clamp(V.Speed,260.f,510.f) : 260.f;
                const float PullOverLimit = bCrossingLane ? FMath::Max(RollLimit,V.Speed-55.f) :
                    V.Speed>110.f ? V.Speed-55.f : 0.f;
                Follow = FMath::Min(Follow,PullOverLimit);
            }
            if (bLineNear && Me.Crossing.Room >= 45.f) Follow = FMath::Min(Follow, float(PalmManners::RollsUp(double(Me.Crossing.Room) - 40., double(Mood.Brake) * 1.5)));
            Follow = FMath::Min(Follow, Corner2);
            if (bHazards && Now < Me.Plan.GapeUntil) Follow = FMath::Min(Follow, Me.Plan.Gape);
            if (Now < Me.LetsBy) Follow = FMath::Min(Follow, V.TrafficSpeed * Mood.Pace * .86f);
            if (Me.Pass.Step == PalmManners::EPass::Beside || Me.Pass.Step == PalmManners::EPass::Back) Follow = FMath::Min(Follow, Me.Pass.Fast);
            Follow = FMath::Min(Follow, !bLooksFirst ? AheadPace : bGoesBefore ? FMath::Min(AheadPace, 240.f) : 0.f);
            if (bRollsOut) Follow = FMath::Min(Follow, FMath::Min(220.f, float(FMath::Sqrt(2. * 260. * RollsOut))));
            const float Drives = V.TrafficSpeed * (T.WorldTime < V.HurryUntil ? 1.9f : Mood.Pace) * Pace * FMath::Lerp(1.f, .28f, FMath::Clamp(FMath::Abs(Turn) / 85.f, 0.f, 1.f));
            const float FreeSpeed = FMath::Min(Follow, bForesees && Me.Phase == 0 ? FMath::Max3(Drives, Now < Me.CornerTill && FMath::Abs(Turn) < 100.f ? Me.CornerPace * .92f : FMath::Abs(Turn) < 75.f ? 330.f : 0.f, Me.Pass.Step == PalmManners::EPass::Beside ? Me.Pass.Fast : 0.f) : Me.Pass.Step == PalmManners::EPass::Beside ? FMath::Max(Drives, Me.Pass.Fast) : Drives);
            // The one before him rolls: he rolls behind it.
            const bool bRolls = bAhead && bBlocked && !bPerson && Me.Phase == 0 && Car && Obstacle.Distance > 80.f && FVector::DotProduct(Car->GetActorForwardVector(), Nose) > .8 && FVector::DotProduct(Car->Road.Velocity, Nose) > 90.;
            // Up to one that stands or crawls before him in his own lane he rolls evenly, too, instead of a stop as soon as it is within reach.
            const bool bEases = bForesees && bBlocked && !bPerson && Me.Phase == 0 && Car && (Car->IsInTraffic() || Car->Driver) && FVector::DotProduct(Car->GetActorForwardVector(), Nose) > .85;
            float TargetSpeed = (bBlocked && !bRolls && !bEases) || (bGiveWay && !bRollsOut) || bKeepRoom || bLaw || Now < Me.SleepsUntil || T.WorldTime < V.HaltUntil || UPalmHotelLobby::Holds(V) ? 0.f : bCreep ? FMath::Min(FreeSpeed, 140.f) : FreeSpeed;
            if (bGiveWay && !bRollsOut && GiveRoom > 15. && !bBlocked && !bKeepRoom && !bLaw && T.WorldTime >= V.HaltUntil && Now >= Me.SleepsUntil && !UPalmHotelLobby::Holds(V)) TargetSpeed = FMath::Min(FreeSpeed, float(PalmManners::RollsUp(GiveRoom, 340.)));
            if (bEases) TargetSpeed = FMath::Min(TargetSpeed, float(PalmManners::RollsUp(double(Obstacle.Distance) - double(Mood.Gap) - 95., double(Mood.Brake) * 1.15, FMath::Max(0., FVector::DotProduct(Car->Road.Velocity, Nose)))));
            if (bForesees)
            {
                // One after another they set off: a moment after the one before him has.
                const bool bStandsStill = FMath::Abs(V.Speed) < 15.f;
                if (bStandsStill && TargetSpeed < 45.f) Me.StartsAt = Now + (Me.bHeld ? 0.f : Mood.Starts);
                if (bStandsStill && Now < Me.StartsAt) TargetSpeed = 0.f;
            }

            // The crawler's nose can reach this lane before the ordinary
            // lead-car ray sees it. Give it enough space to finish a turn.
            // This is a lower speed ceiling, never a steering or position edit.
            // One that comes along the street is no cross traffic: askew on his way over
            // he would take it for that, and stand with his tail out.
            if (Me.Phase==0 && TargetSpeed>0.f && V.Hull && !bBerths)
            {
                const APlayerController* TrackPilot=World->GetFirstPlayerController();
                const auto* Tracked=TrackPilot ? Cast<APalmMantisPawn>(TrackPilot->GetPawn()) : nullptr;
                if (Tracked && FVector::DistSquared2D(Tracked->GetActorLocation(),At)<FMath::Square(6000.))
                {
                    const FVector OffsetToTracks=Tracked->GetActorLocation()-At;
                    if (FMath::Abs(OffsetToTracks.Z)<250.)
                    {
                        const FVector Approach=Tracked->GetActorForwardVector()*Tracked->TrackApproach();
                        const FVector BodyHalf=V.Hull->GetScaledBoxExtent();
                        const FVector AcrossRoad=V.GetActorRightVector();
                        const double ClearToTurn=FPalmCrossingRoom::Reserve(OffsetToTracks|Nose,OffsetToTracks|AcrossRoad,
                            Approach|Nose,Approach|AcrossRoad,BodyHalf.X,BodyHalf.Y,V.Speed);
                        if (ClearToTurn>=0.)
                        {
                            const float LimitForTracks=ClearToTurn<45. ? 0.f :
                                float(PalmManners::RollsUp(ClearToTurn-40.,double(Mood.Brake)*.94));
                            if (LimitForTracks<TargetSpeed)
                            {
                                TargetSpeed=LimitForTracks;
                                Me.Why=TEXT("Tracks");
                                if ((GFrameCounter+Me.Id)%30==0)
                                    UE_LOG(LogTemp,Display,TEXT("PALM_TRAFFIC_TRACKS car=%u gap=%.1f pace=%.1f cap=%.1f t=%.2f"),
                                        Me.Id,ClearToTurn,V.Speed,TargetSpeed,Now);
                            }
                        }
                    }
                }
            }
            if (GPalmTrafficLog && T.Pursued.IsValid() && !T.Law.IsEmpty() &&
                FVector::DistSquared2D(At,T.Pursued->GetActorLocation())<FMath::Square(5500.) && (Me.Id+GFrameCounter)%10==0)
                UE_LOG(LogTemp,Display,TEXT("PALM_TRAFFIC_MIRROR id=%u xy=%.0f,%.0f side=%.0f aim=%.0f speed=%.0f want=%.0f line=%.0f waiting=%d yield=%d clear=%d obstacle=%d t=%.2f"),
                    Me.Id,At.X,At.Y,100.*Beside,Me.Aside,V.Speed,TargetSpeed,Me.Crossing.Room,int32(Me.bHeld),
                    int32(Me.bPullsOver),int32(Me.ConvoyUntil>Now),int32(bBlocked),Now);
            if (GPalmTrafficBerthLog != 0 && Me.Plan.bTracks && Now < Me.Plan.ShyUntil && GFrameCounter % 3 == 0)
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_BERTH_ROLLS number=%u beside=%.0f aside=%.0f to=%.0f turn=%.1f speed=%.0f wants=%.0f shy_pace=%.0f berths=%d held=%d line=%.0f clear=%.0f blocked=%d gives=%d keeps=%d law=%d halt=%d before=%s at_cm=%.0f t=%.2f y=%.0f"),
                    Me.Id, FVector2D::DotProduct(FVector2D(At - Behind), FVector2D(Left)), Me.Aside, Me.AsideTarget, Turn, V.Speed, TargetSpeed, Me.Plan.ShyPace, int32(bBerths), int32(Me.bHeld), Me.HeldRoom, Me.Plan.TracksClear, int32(bBlocked), int32(bGiveWay), int32(bKeepRoom), int32(bLaw),
                    int32(T.WorldTime < V.HaltUntil), *GetNameSafe(Obstacle.GetActor()), Obstacle.Distance, Now, At.Y);
            const float Was = V.Throttle, Wants = FMath::Clamp((TargetSpeed - V.Speed) / 180.f, -1.f, T.WorldTime < V.HurryUntil ? 1.f : Me.Pass.Step == PalmManners::EPass::Beside ? FMath::Max(Mood.Foot, .9f) : Mood.Foot);
            // The foot goes from the one pedal to the other, and does not stamp unless it must.
            V.Throttle = bForesees && Wants > -.6f && Me.Phase == 0 ? FMath::FInterpConstantTo(FMath::Clamp(Was, -1.f, 1.f), Wants, Dt, 3.4f) : Wants;
            if (TargetSpeed <= 0.f && V.Speed < 8.f) V.Throttle = GPalmTrafficJam != 0 && V.Speed < -12.f ? .7f : 0.f;      // he has backed: he stops it rather than roll on into the one behind him

            if (bStruckBook && TargetSpeed <= 0.f && V.Speed < -15.f) V.Throttle = 1.f;

        }
        if (bDetours)       // last of all: whatever is above goes by the corners of the old round
        {
            Me.NextDetour = Now + 4.f;
            if (FPalmTrafficCar::Detour(Me, V, T))
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_DETOUR car=%s number=%u stood_s=%.1f round=%d t=%.1f at=(%.0f,%.0f)"), *Me.Name, Me.Id, Me.FullFor, Me.Round, Now, At.X, At.Y);
                Me.FullFor = 0.f; Me.Crossing.Seen = Now; Me.Crossing.Waited = 0.f; Me.NextDetour = Now + 30.f;
            }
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
        Me.Foot(V.Throttle, V.Speed, Dt);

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

    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC start value=%d source=%s driver=%s bus=%d roam=%d seed=%d valve=%d lanes=%d junctions=%d lights=%s through=%d rest=%d count=%d heavy_share=%.2f turns=%d look=%d ahead=%d jam=%d"),
        GPalmTraffic, *State->Source, GPalmTraffic == 0 ? TEXT("as-before") : GPalmTraffic == 1 ? TEXT("corner-repaired") : TEXT("lane"),
        GPalmTrafficBus, GPalmTrafficRoam, GPalmTrafficSeed, GPalmTrafficValve, ph::map::LaneCount, ph::map::JunctionCount, GPalmTrafficLights != 0 && PalmBeachTraffic::Active() ? TEXT("on") : TEXT("off"), PalmBeachTraffic::GoesThrough() ? 1 : 0, GPalmTrafficRest, GPalmTrafficCount, GPalmTrafficHeavyShare, GPalmTrafficTurns, GPalmTrafficLook, GPalmTrafficAhead, GPalmTrafficJam);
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
    if (PalmBeachTraffic::Active()) FPalmTrafficCar::Unjam(*State);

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
    const double ToMs = FPlatformTime::GetSecondsPerCycle64() * 1000., Step = T.CostFrames ? double(T.CostSum) * ToMs / T.CostFrames : 0.;
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC t=%.0f value=%d cars=%d at_its_stop=%d moving=%d mean_kmh=%.1f m_driven=%.0f least_laps=%d lapped_in_10_min=%d longest_stand_s=%.1f stander=%s why=%s honks=%d rounds=%d backs=%d lanes_found=%d resumed=%d replaced=%d left_of_line_m=%.2f right_of_line_m=%.2f step_ms_per_frame=%.3f worst_frame_ms=%.3f frames=%d roam=%d wanted=%d made=%d woken=%d asleep=%d turns=%d waits=%d no_room=%d room_kept=%d room_made=%d look=%d looks=%d wide_looks=%d walkers_passed=%d backed_off=%d held=%d over_red=%d rested=%d near_him=%d gathered=%d law_backs=%d in_picture=%d"),
        T.Clock, GPalmTraffic, Cars, Standing, Moving, Cars ? Kmh / Cars : 0.f, Metres, Cars ? MinLaps : 0, Lapped, Longest, Stander ? *Stander->Name : TEXT("-"),
        Stander ? Stander->Why : TEXT("-"), Honks, Rounds, Backs, LanesFound, Resumed, T.Replaced, WorstLeft, WorstRight,
        T.CostFrames ? double(T.CostSum) * ToMs / T.CostFrames : 0., double(T.CostMax) * ToMs, T.CostFrames, GPalmTrafficRoam, T.Wanted, T.Made, T.Woken, T.Asleep.Num(), GPalmTrafficTurns, Waits, NoRoom, RoomKept, RoomMade, GPalmTrafficLook, Looks, WideLooks, Passes, BackOffs, Held, OverRed, T.Rested, T.NearHim, T.Gathered, LawBacks, T.InPicture);
    T.Rested = 0;
    T.CostSum = T.CostMax = 0; T.CostFrames = 0;
    {
        int32 Crossed = 0, Overtook = 0, GaveWay = 0, PulledOver = 0, Detours = 0, HardStops = 0, Stood = 0, Over = 0, Lines = 0, Gapes = 0;
        for (const TWeakPtr<FPalmTrafficCar>& Weak : T.Driven)
            if (const TSharedPtr<FPalmTrafficCar> Car = Weak.Pin(); Car.IsValid())
            {
                Crossed += Car->Crossed; Overtook += Car->Overtook; GaveWay += Car->GaveWay; PulledOver += Car->PulledOver; Detours += Car->Detours; HardStops += Car->HardStops;
                if (T.WorldTime - Car->LastWorldTime > 2. || Car->bStands) continue;
                Stood += Car->Still > 20.f; Over += Car->bPullsOver; Lines += Car->bWaiting; Gapes += Car->Now < Car->Plan.GapeUntil;
            }
        const double Minutes = FMath::Max(.01, (T.Clock - T.FlowFrom) / 60.);
        UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_FLOW t=%.0f foresee=%d overtake=%d hazard=%d pull_over=%d near=%d think=%d gawk=%d crossed_per_min=%.1f mean_kmh=%.1f stood_20s_now=%d inside_each_other=%d hard_brakes=%d overtook=%d gave_way=%d waits_at_line_now=%d pulled_over=%d over_now=%d slow_past_wreck_now=%d detours=%d gawked=%d step_ms=%.3f"),
            T.Clock, GPalmTrafficForesee, GPalmTrafficOvertake, GPalmTrafficHazard, GPalmTrafficPullOver, GPalmTrafficNear, GPalmTrafficThink, GPalmTrafficGawk, (Crossed - T.FlowCrossed) / Minutes, Cars ? Kmh / Cars : 0.f, Stood, T.Touches, HardStops, Overtook, GaveWay, Lines, PulledOver, Over, Gapes, Detours, T.Gawked, Step);
        T.FlowFrom = T.Clock; T.FlowCrossed = Crossed;
    }
    if (GPalmTrafficAhead == 0 && GPalmTrafficJam == 0) return;
    int32 PassedCars = 0, PassedFoot = 0, MadeRoom = 0, LetOne = 0, Now1 = 0, Now2 = 0, Stood20 = 0;
    float Waited = 0.f, Most = 0.f;
    for (const TWeakPtr<FPalmTrafficCar>& Weak : T.Driven)
        if (const TSharedPtr<FPalmTrafficCar> Car = Weak.Pin(); Car.IsValid() && T.WorldTime - Car->LastWorldTime < 2.)
        {
            PassedCars += Car->PassedCars; PassedFoot += Car->PassedFoot; MadeRoom += Car->MadeRoom; LetOne += Car->LetOne;
            Now1 += Car->Plan.Step == PalmAhead::EStep::Waits; Now2 += Car->Plan.Step == PalmAhead::EStep::Passes; Stood20 += Car->Still > 20.f;
            Waited += Car->PassWait; Most = FMath::Max(Most, Car->PassWaitMost);
        }
    UE_LOG(LogTemp, Display, TEXT("PALM_TRAFFIC_AHEAD t=%.0f ahead=%d jam=%d passed_cars=%d passed_on_foot=%d waited_s_mean=%.1f waited_s_most=%.1f waits_now=%d passes_now=%d made_room=%d let_through=%d rings=%d stood_20s_now=%d longest_stand_s=%.1f"),
        T.Clock, GPalmTrafficAhead, GPalmTrafficJam, PassedCars, PassedFoot, Waited / FMath::Max(1, PassedCars + PassedFoot), Most, Now1, Now2, MadeRoom, LetOne, T.Rings, Stood20, Longest);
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
