#pragma once

#include "CoreMinimal.h"
#include "PalmSquadCover.h"
#include "PalmSquadTalk.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSquad.generated.h"

class AActor;
class AGulfCharacter;
class APalmPed;
class APawn;
struct FPalmHunt;
struct FStreamableHandle;

/** What one of the police does at the moment. */
enum class EPalmDuty : uint8
{
    None,
    Run,            // still far off, or a wall is between them
    Arrest,         // goes to him and takes him
    Hold,           // stands with his gun on him
    Move,           // to his place, while another one holds him
    Duck,           // down behind a car
    Peek,           // beside it, to shoot
    Search,         // round the place where he was last seen
    Look,           // after a car that has got away
    Flee,           // from a grenade
    Num
};

/** What he does while they search, one thing after the other (PalmSquadHunt.cpp). */
enum class EPalmHunt : uint8
{
    Rush,           // to where he was last seen
    Look,           // stands and looks round
    Go,             // to a corner, a passage or a car he could be behind
    Check,          // stands before it, his gun on it
    Under,          // down on his knee: is he under the car?
    Ask,            // somebody who walks by
    Meet,           // the two of them have found nothing
    Guard,          // at the corner of the passage into which another one goes
    Num
};

// The one who thinks for all the police that are after him on foot. Each of them comes from a side of his own, one or two keep their guns on him while the others
// change place, only so many shoot at the same time, and whoever finds a car to hide behind does so. Behind him about a third of the circle stays open.
// The officers ask from their own thoughts (APalmPed::Decide) and are told where to stand (Goal) and how (FPalmPoliceFire::Order).
//   palm.Squad 0         each runs straight at him, as before
//   palm.Squad.Cover 0   no hiding and no reloading
//   palm.Squad.Talk 0    no words, and they shoot at somebody who has put his gun away
//   palm.Squad.Steps 0   whoever finds no better place stands in the open like a post
//   palm.Squad.Search 0  whoever has lost him stands round the place where he was, and sees him on every side (PalmSquadSearch.cpp)
//   palm.Squad.Sight 0   one look at the middle of him is enough, and what one has seen all of them know at once (PalmSquadSight.cpp)
//   palm.Squad.Hunt 0    each searches for himself and only where he can go straight ahead (PalmSquadHunt.cpp)
//   palm.Squad.Map 0     the map in the corner does not show which way they look (PalmSquadMap.cpp)
//   palm.Squad.Rest 0    once they have given up all of them turn away in the same moment, the guns gone from their hands (PalmSquadRest.cpp)
//   palm.Squad.Fear 0    neither grenades nor bullets impress them (PalmSquadFear.cpp)
//   palm.Squad.Torch 0   no lamps in the dark (PalmSquadTorch.cpp)
UCLASS()
class GULFPROTOTYPE_API UPalmSquad : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSquad, STATGROUP_Tickables); }

    /** Nothing while palm.Squad is 0. */
    static UPalmSquad* Of(const UWorld* World);

    /** One thought of an officer who is after him and has no place at a car. True: he has been told where to go and how; false: he goes on by himself. */
    bool Decide(APalmPed& Man, AGulfCharacter& Hero, APawn* Current, float Distance, bool bSees);
    /** The car he leans out from behind: he sees past it. */
    const AActor* CoverOf(const APalmPed& Man) const;
    /** He has fallen, or somebody else tells him what to do now. */
    void Leave(APalmPed& Man);
    /** He has just got out of the patrol car: he stands at its door for a while, the gun up, before he looks for a better place. */
    void Arrives(APalmPed& Man, double Seconds);
    /** He has been hit and still stands. */
    void Hurt(APalmPed& Man);

    /** While they search they see only what is before them. Whether he could be noticed by this one at all, asked before anybody looks for a wall in between; */
    bool MayNotice(APalmPed& Man, AGulfCharacter& Hero, const FVector& Target);
    /** and, once nothing is in between, whether this one is sure by now. */
    bool Notices(APalmPed& Man, const AGulfCharacter& Hero, const FVector& Target, float Step);
    /** The same for a car: so many degrees to each side. */
    static bool InView(const FVector& From, const FVector& Ahead, const AGulfCharacter& Hero, const FVector& Target, double Wide);
    /** One thought of an officer whom nobody has called. True: he has heard something and goes to look. */
    bool Curious(APalmPed& Man);
    static bool SearchOn();                     // palm.Squad.Search
    static bool FearOn();                       // palm.Squad.Fear
    static bool SightOn();                      // palm.Squad.Sight, and with it the search
    static bool HuntOn();                       // palm.Squad.Hunt, and with it the search
    static bool RestOn();                       // palm.Squad.Rest
    static bool TorchOn();                      // palm.Squad.Torch

    /** For the map in the corner, while they look for him: which way each of them looks and how far off he would know him, up to the next wall. */
    struct FView
    {
        static constexpr int32 Beams = 7;
        TWeakObjectPtr<const AActor> Who;       // on foot, or a patrol car
        FVector2D At = FVector2D::ZeroVector;
        float Yaw = 0.f, Wide = 60.f, Reach = 0.f, Sure = 0.f;      // Wide: degrees to each side; Sure: 0 to 1, that somebody is there
        float Far[Beams] = {}, Free[Beams] = {};    // from left to right: as it is shown, and up to the wall as he looked last
        bool bLooked = false;
    };
    /** Around and Wide: the ground on which they look for him by now. Shown: 0 to 1, it comes and goes. Nobody looks at walls for it unless somebody asks. */
    const TArray<FView>& Views(FVector2D& Around, float& Wide, float& Shown) const;
    static bool MapOn();                        // palm.Squad.Map

    /** For a look at it: so many of the police stand before him, sixteen to twenty-four metres off, and he has so many stars. */
    void Try(int32 Number, int32 Stars, bool bSwat);
    /** For a look at the search: nobody notices him for so long. */
    void Lose(float Seconds);
    bool IsBlind() const;

private:
    struct FMan
    {
        TWeakObjectPtr<APalmPed> Ped;
        EPalmDuty Duty = EPalmDuty::None;
        FVector Spot = FVector::ZeroVector;     // where he stands, or steps out to
        FPalmCover Cover;                       // Behind is empty: he has none
        FVector HimAt = FVector::ZeroVector;    // where the player was when this place was chosen
        FVector Refused = FVector::ZeroVector, WentFrom = FVector::ZeroVector;
        double RefusedUntil = 0., WentAt = 0.;
        double Since = 0., Until = 0.;          // of this duty; not before then does he think of another
        double SawAt = -100., AskAt = 0., FiredAt = -100., WayAt = 0.;
        double MuzzleTestAt = 0., ObstructedAt = -1.;
        FVector WayTo = FVector::ZeroVector, Way = FVector::ZeroVector;     // where to in the end, and the next corner on the way
        float Bearing = 0.f;                    // degrees from Axis: his side
        float Exposed = 0.f;                    // seconds the player has looked at him behind his cover
        bool bSees = false, bThere = false, bMayFire = false;
        bool bRough = false;                    // stands where he happened to be, so that somebody holds the player
        bool bAsks = false;                     // for a place: each frame looks at one for one of them
        FVector StoodAt = FVector::ZeroVector;  // he has stood about here in the open, and since when
        double StoodSince = 0., StepsAt = 0.;
        float StepsTo = 0.f;                    // 1 or -1: the side he tries next
        double OpenSince = 0.;                  // on such steps: Since of the duty before, or he would never look for a better place again
        int32 Asked = 0;                        // that many it has looked at
        TArray<FPalmCover> Covers;

        // He searches.
        int32 Place = INDEX_NONE;               // of Places
        bool bVia = false;                      // first to where the player was: the straight way is walled up
        FVector LooksAt = FVector::ZeroVector, Glimpse = FVector::ZeroVector;
        double GlimpseUntil = 0., NoticedAt = -100.;
        float Noticed = 0.f;                    // seconds he has seen somebody there

        // He searches with another one (PalmSquadHunt.cpp).
        EPalmHunt Act = EPalmHunt::Rush;
        double ActAt = 0., ActFor = 0.;
        TWeakObjectPtr<APalmPed> Mate, Asks;    // the other one of the two; who has just come by
        bool bLeads = true;                     // the other one goes behind him and covers him
        bool bLow = false;                      // the gun hangs in his hand, or he has none in it
        bool bKneels = false, bSuspects = false, bSaid = false, bJogs = false, bHolstered = false;
        int32 Hide = INDEX_NONE, Leg = 0;       // of the places of the hunt; of Route
        TArray<FVector> Route, Trail;           // the corners before him, and where he has just been
        double RouteAt = 0.;
        bool bGuess = false;                    // that way leads over ground nobody has looked at yet
        TWeakObjectPtr<APalmPed> Past;          // somebody he squeezes past, and until when
        double PastUntil = 0.;
        double AsideAt = -10.;                  // when he last made room for a police car
        TWeakObjectPtr<AActor> Lets;            // a car of the traffic that stood there for him: he lets it go by, from that place
        FVector LetsFrom = FVector::ZeroVector;
        double LetsUntil = 0., WaitsAt = 0.;    // since when one stands there
        FVector RoundFrom = FVector::ZeroVector;        // he has walked about here, since when, and when he walked last
        double RoundSince = 0., WalkedAt = -10.;
        FVector StuckAt = FVector::ZeroVector;

        // He is afraid.
        FVector FleesFrom = FVector::ZeroVector;
        double FleesAt = 0., ShyUntil = 0., ShyNext = 0.;
        bool bShy = false, bBacks = false;
    };
    struct FPlace { FVector At = FVector::ZeroVector; bool bChecked = false, bDone = false, bCar = false; };        // where he might be
    struct FLook { TWeakObjectPtr<APalmPed> Ped; FVector Where, Spot; double Since = 0., There = -1.; };             // goes to see what the noise was
    struct FGrenade { TWeakObjectPtr<AActor> Who; FVector From; double Since; uint32 Told; };
    struct FEye                                 // what one of them has seen himself
    {
        TWeakObjectPtr<APalmPed> Ped;
        float Aware = 0.f;                      // 0 to 1: how sure he is
        double At = -100., SawAt = -100.;       // his last look, and when it was him
        double KnowsAt = 0.;                    // not before then has he heard where he is
        double CallsAt = 0.;                    // not before then does he call out at a shadow again
        bool bSpots = false;
    };
    struct FRest                                // it is over: what he still does before he goes back to his beat
    {
        TWeakObjectPtr<APalmPed> Ped, Mate;
        double Since = 0., GoesAt = 0., WentAt = 0.;
        FVector WentFrom = FVector::ZeroVector, Turns = FVector::ZeroVector;    // Turns: which way he looks first
        int32 Rank = 0, Leg = 0;
        bool bSaid = false, bGoes = false, bPose = false;
        TArray<FVector> Route;
    };
    TArray<FMan> Men;
    TWeakObjectPtr<AGulfCharacter> Player;
    TWeakObjectPtr<APalmPed> Taker;             // goes to arrest him
    FPalmSquadTalk Talk;
    TSharedPtr<FStreamableHandle> Loading;      // the two ways to reload, kept for the whole level

    FVector Him = FVector::ZeroVector;          // where they think he is
    FVector Axis = FVector::ForwardVector, AxisAt = FVector::ZeroVector;    // from him to the middle of them, and where he was then
    double ShiftAfter = 0.;    // stagger changes of firing position
    double PlannedAt = -100., ThinkAt = 0., StepAt = 0., TurnsAt = 0., SeenAt = -100., HoldFireUntil = 0., NagAt = 0., ToldAt = 0., CostAt = 0., JoinedAt = -100.;
    int32 PlannedFor = 0, Next = 0, Sweeps = 0, LevelWas = 0;
    float Quiet = 0.f;                          // seconds he has been standing there without a gun
    float Worst = 0.f, Spent = 0.f;
    int32 Frames = 0;
    bool bGivesUp = false, bSearched = false, bGuns = false, bGreeted = false;
    TArray<FPlace> Places;
    double BlindUntil = -1.;
    FVector GoesTo = FVector::ZeroVector;       // which way he went when they last saw him
    double SearchedAt = 0.;
    int32 Rings = 0;                            // so often they have begun a wider round
    TArray<FGrenade> Grenades;
    TArray<FLook> Lookers;
    double LookedAt = 0.;
    uint32 Heard = 0;                           // of the events of the city
    bool bManFell = false;                      // since the last frame: he has left them before they look round for him

    TArray<FEye> Eyes;
    TWeakObjectPtr<const APawn> KnownIn;        // himself or the car they have seen him in
    FVector KnownAt = FVector::ZeroVector;
    double CrowdAt = 0.;
    bool bCrowd = false, bWasLost = false;
    TSharedPtr<FPalmHunt> Map;                  // the ground round the place where they lost him
    TArray<TWeakObjectPtr<APalmPed>> Asked;     // passers-by
    double PairsAt = 0., AskedAt = -100.;
    TArray<FView> Sights;
    FVector2D SightsFrom = FVector2D::ZeroVector;
    double LostAt = 0., SightsAt = 0.;
    mutable double SightsAsked = -100.;
    float SightsWide = 0.f, SightsShown = 0.f;
    int32 SightsNext = 0;
    TArray<FRest> Rests;

    FMan* Find(const APalmPed& Man);
    void Forget(int32 Index);
    void Think(AGulfCharacter& Hero, double Now);
    void Plan(const AGulfCharacter& Hero, double Now);
    void Turns(const AGulfCharacter& Hero, double Now);
    void Step(FMan& M, AGulfCharacter& Hero, double Now);
    void Fight(FMan& M, AGulfCharacter& Hero, double Now);
    void Look(FMan& M, AGulfCharacter& Hero, double Now);
    bool Steps(FMan& M, AGulfCharacter& Hero, double Now);
    bool MayMove(const FMan& M, const AGulfCharacter& Hero, double Now) const;
    bool IsHeld(const FMan* Except, double Now) const;
    void Set(FMan& M, EPalmDuty Duty, double Now);
    void Stand(FMan& M, double Seconds, double Now);
    void Ask(FMan& M, double Now);
    void Go(FMan& M, const FVector& Where, float Stops, float Pace, double Now);
    void Halt(FMan& M);
    bool Aside(FMan& M, const FVector& Goal);
    bool LetsBy(FMan& M, FVector& There, double Now);
    static bool MakesRoom();
    void Tell(FMan& M, AGulfCharacter& Hero, int32 Pose);
    void Call(EPalmLine Line, AGulfCharacter& Hero, const APalmPed* Not = nullptr);
    void Draw(const AGulfCharacter& Hero) const;
    static bool IsOn();                    // palm.Squad
    static float RunsAt(const APalmPed& Man);   // how fast he runs

    void BeginSearch(const AGulfCharacter& Hero, double Now);
    void CheckPlaces();
    int32 PickPlace(const FMan& M) const;
    void Search(FMan& M, AGulfCharacter& Hero, double Now);

    int32 EyeOf(const APalmPed& Man);           // of Eyes
    bool Gaze(APalmPed& Man, AGulfCharacter& Hero, const FVector& Target);
    static FVector EyesOf(const APalmPed& Man);  // which way he looks
    double KnownFrom(const AGulfCharacter& Hero) const;
    void Scan(float DeltaSeconds, double Now);
    float Catches(const FVector& From, const FVector& Ahead, const AGulfCharacter& Hero, const FVector& Target, double Wide, bool bKnows);
    bool Knows(const APalmPed& Man, double Now) const;
    bool Spots(const APalmPed& Man, double Now) const;
    bool Lacks(const FMan& M, const AGulfCharacter& Hero, double Now) const;     // he does not know where he is
    void Word(const APalmPed* From, double Now);
    void Watch(double Now);

    void BeginHunt(const AGulfCharacter& Hero, double Now);
    void Hunt(FMan& M, AGulfCharacter& Hero, double Now);
    void Follows(FMan& M, FMan& Lead, AGulfCharacter& Hero, float Calm, double Now);
    void Onward(FMan& M, AGulfCharacter& Hero, float Calm, double Now);
    void Begin(FMan& M, EPalmHunt Act, double Seconds, double Now);
    void Pairs(double Now);
    void Posts(double Now);
    int32 PickHide(const FMan& M, float Calm) const;
    void FindRoute(FMan& M, const FVector& To, double Now);
    double Along(FMan& M, float Pace, double Now);
    FVector Slips(FMan& M, const FVector& To, double Now);
    void Carry(FMan& M, AGulfCharacter& Hero, int32 Pose);
    bool Witness(FMan& M, double Now);
    void Asking(FMan& M, AGulfCharacter& Hero, double Now);
    void Noise(const FVector& Where, double Now);
    float CalmOf(const AGulfCharacter& Hero, double Now) const;
    void Survey(float DeltaSeconds);
    void WayHome(const APalmPed& P, TArray<FVector>& Out) const;

    void BeginRest(double Now);
    bool Resting(APalmPed& Man, double Now);
    void KeepRest(double Now);
    void EndRest(int32 Index);

    void ListenIdly(double Now);
    void Listen(AGulfCharacter& Hero, double Now);
    void Shy(FMan& M, double Seconds, double Now);
    bool Fears(FMan& M, AGulfCharacter& Hero, double Now);

    bool Shines(const APalmPed& P, FVector& At, FVector& Way) const;
    void Torches(float DeltaSeconds);
};
