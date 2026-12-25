#pragma once

#include "CoreMinimal.h"
#include "PalmMapBeachWk.h"
#include "PalmPose.h"
#include "PalmProp.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PalmLife.generated.h"

class ACameraActor;
class APalmPopulation;
class APalmVehicle;
class ULevel;
class UStaticMeshComponent;
struct FStreamableHandle;

// What people do with their evening: they sit at the tables of the cafes and on the benches, talk, drink and read; two waiters carry trays; the musicians play;
// who stops on his way reads the paper, takes a picture or folds his arms; some walk with a cup or an ice cream. A bang, and they are up and away.
// After dark the street fills: more guests, groups before the doors, couples on the pavement. A musician plays and people stop to listen. In the morning light some
// jog. When it rains they get up from under the open sky and some have an umbrella; after a bang some duck where they are. Some go into the houses and others come
// out, and the wings of those doors swing: for them, and for the player.
// Two to four go together and talk on their way; at the lights some stop at the kerb, look left and right and cross; who has no umbrella runs under a roof.
// It finds the chairs and the doors of the map by itself. Nobody appears or disappears before the player's eyes: who is seen walks to his chair.
// palm.Life 0 leaves the street as it was without it.
UCLASS()
class GULFPROTOTYPE_API UPalmLife : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmLife, STATGROUP_Tickables); }
    static UPalmLife* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmLife>() : nullptr; }

    void Report();
    /** For films: a camera before the nearest who do that (cafe, bench, read, guitar, coffee, stand, tray, door, talk, busker, pair, jog, duck, enter); makes some do it when nobody does. Else it goes away.
        group and cross leave the camera where it is: some come past it, or cross the road before it. */
    void Film(const FString& What);
    /** For who makes the sounds: where the nearest street musician with people round him stands, and whether he plays just now. False: there is none. */
    bool Busker(FVector& At, bool& bPlays) const;

    /** For the simple figures far off (UPalmFarCrowd): some free chair between Least and Most cm from Eye, rather one beside somebody; the floor under it, where he looks who sits there and how high the seat is.
        It is lent until GiveBack, or until IsLent says no: one of the real guests has taken it, or it rains on it. INDEX_NONE: none was found with this Dice. */
    int32 LendSeat(const FVector& Eye, double Least, double Most, uint32 Dice, FVector& OutAt, float& OutYaw, float& OutHeight);
    bool IsLent(int32 Seat) const;
    void GiveBack(int32 Seat);

    /** For UPalmFear. He runs into the nearest house whose door is not towards the danger, and stays there until it is quiet. False: there is none, or no free way to it. */
    bool Shelter(APalmPed& Ped, const FVector& Danger);
    bool IsSheltered(const APalmPed& Ped) const;        // in a house, or on the run into one
    /** The chair he ran away from, so long as nobody else has it; and to sit down there again, from close by. */
    bool HasLeftSeat(const APalmPed& Ped, FVector& OutAt) const;
    bool SitAgain(APalmPed& Ped);
    /** palm.Life.Resume: a group keeps its place while a scare lasts, and who stood there comes back to it. */
    static bool Resumes();
    /** He is on his feet with nothing in his hands, and it does not rain: he may take out his telephone. */
    bool HasFreeHands(const APalmPed& Ped) const;
    /** Who walks with him; OutLeads: he goes ahead of the other. */
    APalmPed* MateOf(const APalmPed& Ped, bool& bOutLeads) const;
    /** He is on the road between two kerbs, or steps on to it now: the drivers may want to know. */
    bool IsCrossing(const APalmPed& Ped) const;
    /** By how many degrees he has to turn aside for something that stands in his way within Ahead cm: 0 for nothing, or for no way round it. */
    float Around(const APalmPed& Ped, const FVector& Goes, double Ahead) const;
    /** He sits on a chair, or is on his way to one. */
    bool HasSeat(const APalmPed& Ped) const { return Guests.ContainsByPredicate([&Ped](const FGuest& Each) { return Each.Ped.Get() == &Ped; }); }
    /** For films: two who lean on the wall nearest to a place, one or two before them, and a radio on the ground. */
    void Hang(const FVector& Where);

private:
    friend class UPalmFear;
    enum class EStage : uint8 { Comes, Sinks, Sits, Rises };
    enum class EJob : uint8 { None, Comes, Stands, Strolls, Ducks, Calls, Crosses, Shelters };       // beside those who sit: PalmLifeStreet.cpp, PalmLifeDoors.cpp, PalmLifeCross.cpp
    struct FSeat
    {
        TWeakObjectPtr<UStaticMeshComponent> Of;
        FVector At = FVector::ZeroVector;       // the middle of the seat; once looked at, the floor under it
        float Yaw = 0.f;                        // where he looks who sits there
        float Height = 0.f, TableZ = 0.f;       // above that floor
        uint8 Known = 0;                        // 0 not looked at, 1 good, 2 no use
        bool bBench = false, bTaken = false, bRoof = false, bLent = false;
    };
    struct FDoor
    {
        TWeakObjectPtr<UStaticMeshComponent> Of;
        FVector At = FVector::ZeroVector, Out = FVector::ForwardVector;      // the threshold, and the way to the street
        uint8 Known = 0;                        // as of a chair
    };
    struct FWing
    {
        TWeakObjectPtr<UStaticMeshComponent> Wood, Pane;
        FRotator Shut = FRotator::ZeroRotator;
        FVector Reach = FVector::ForwardVector;     // from the hinge along the shut wing
        float Open = 0.f, Side = 1.f;               // 0 to 1, and which way it turns
        double Until = 0.;                          // somebody holds it open
    };
    struct FEntry                               // a door with two wings and a room behind it
    {
        FWing Wings[2];
        FVector At = FVector::ZeroVector, Out = FVector::ForwardVector;
        double Deep = 0.;                       // so far in one can stand
        TArray<FVector, TInlineAllocator<6>> Spots;     // and the places in the room to which one can go on from there, those the street does not see first
        int32 Unseen = 0;                       // so many of them are of that kind
        bool bLooked = false;                   // for them
        uint8 Known = 0;                        // as of a chair
        double Again = 0.;                      // nobody else comes out of it before that
        bool bMoves = false;
        TArray<TWeakObjectPtr<UPrimitiveComponent>, TInlineAllocator<4>> Frame;     // it reaches into the way for the physics, though not for the eye: the player finds that door shut
    };
    struct FCall
    {
        TWeakObjectPtr<APalmPed> Ped;
        int32 Entry = INDEX_NONE;
        uint8 Step = 0;                         // to the door, through it, on into the room, in the room
        bool bOut = false, bLoose = false;      // bLoose: the door is no obstacle for him just now
        double Until = 0.;
        bool bFlees = false;                    // from a bang
        int32 Spot = INDEX_NONE;                // of the room, and when he goes to another
        double NextSpot = 0.;
    };
    enum class EScene : uint8 { Door, Talk, Music, Wall, Count };       // Wall: they lean on one, with a radio on the ground
    struct FPlace
    {
        FVector At = FVector::ZeroVector;       // on the floor
        float Yaw = 0.f;
        bool bRoof = false, bTalks = true;
        float Behind = 0.f;                     // so far behind it is the wall he leans on; 0: he stands
        TWeakObjectPtr<APalmPed> Ped;
    };
    struct FScene
    {
        EScene Kind = EScene::Talk;
        FVector At = FVector::ZeroVector;
        TArray<FPlace, TInlineAllocator<7>> Places;     // with music the first is the musician's
        double Since = 0., NextWord = 0., Turns = 0.;       // when the song or the rest after it ends
        double KeptUntil = 0., NextCall = 0.;               // they ran away from it, and may come back until then
        uint32 Id = 0;
        bool bPlays = false, bCheered = false, bSet = false, bFront = false;       // bSet: a film wants it there; bFront: made for the picture, see Front
        FVector Radio = FVector::ZeroVector;    // on the ground at the wall, and which way it looks
        float RadioYaw = 0.f;
        FPalmHeld Box;                          // the open case of the guitar, or the radio
    };
    struct FPair
    {
        TWeakObjectPtr<APalmPed> Leads, With;
        FVector Way = FVector::ForwardVector;
        float Side = 1.f;                       // 0: behind him, where it is narrow
        double NextLook = 0., NextWord = 0.;
        bool bStood = false, bWord = false;
        // In a group of two to four, one of these for each who follows: his place to the right of him and behind him, and where he stands when they stop.
        float Out = 74.f, Back = 0.f, Seed = 0.f;
        bool bFile = false, bSpot = false;
        FVector Spot = FVector::ZeroVector;
        double NextTurn = 0., Holds = 0., Stops = 0.;       // of his head; he stays where he is until then; when the others stopped
    };
    struct FParty                               // those of Pairs who follow the same one
    {
        TWeakObjectPtr<APalmPed> Leads, Tells;  // Tells: whose turn it is to talk
        FVector Way = FVector::ForwardVector, Sight = FVector::ZeroVector;      // Sight: the window they look at
        double NextWord = 0., NextTurn = 0., NextSight = 0., SightUntil = 0., PointsAt = 0.;
        bool bStood = false, bWord = false;
        FVector Was = FVector::ZeroVector;      // where he was the last time: a leap means that PalmBeachWalk has taken him along
    };
    struct FCrossing                            // from one kerb to the other, beside a junction with lights
    {
        FVector Middle = FVector::ZeroVector, Way = FVector::ForwardVector, Road = FVector::RightVector;       // Way: across. Road: as its cars go
        FVector Kerb[2], Before[2];             // where they wait, and the place on the pavement from which they come to it
        int32 Junction = INDEX_NONE;
        uint8 Known = 0;                        // as of a chair
    };
    struct FCross
    {
        TWeakObjectPtr<APalmPed> Ped;           // alone, or he leads others
        int32 Which = INDEX_NONE, From = 0;
        uint8 Step = 0;                         // to the kerb in two legs, waits, goes over, on along the pavement
        double Since = 0., Until = 0., NextTurn = 0., GoesAt = 0., Waits = 3., Halted = 0., Moved = 0., Sure = 0.;        // Sure: he has made up his mind to be past the next lane, until then
        float Side = -1.f, Speed = 150.f, Keeps = 0.f;          // Keeps: so far to the right of the middle of the way over, for others come from there
        bool bBack = false, bHurries = false;
    };
    struct FWet                                 // who stands under a roof until the rain is over
    {
        TWeakObjectPtr<APalmPed> Ped;
        FVector At = FVector::ZeroVector;
        float Yaw = 0.f;
        uint8 Step = 0;                         // runs there, stands
        double Until = 0., NextTurn = 0.;
    };
    struct FMan
    {
        TWeakObjectPtr<APalmPed> Ped;
        FPalmHeld Held;
        EPalmPose Pose = EPalmPose::None;       // while he does not sit
        EPalmProp Carries = EPalmProp::None;    // on his way
        EPalmProp Lost = EPalmProp::None;       // what he let go of in his fright: a minute later he has another, if nobody looks
        double LostAt = 0.;
        EPalmPose Shown = EPalmPose::None;
        double ShownAt = 0., NotBefore = 0.;    // no chair before that
        uint32 Hash = 0;
        float Seed = 0.f, Scale = 1.f;
        int32 Leg = -1;
        bool bServes = false, bGuest = false, bAtOnce = false;
        EJob Job = EJob::None;
        bool bJogs = false, bFar = false, bRays = true, bMoved = false, bWalked = false;       // bWalked: he has a way of his own along the pavement, instead of the few steps beside a table
        double Until = 0., SwerveUntil = 0., NotDuck = 0.;
        double NotIn = 0.;                      // he has been in a house: into none before that
        double NotOver = 0., NotWet = 0.;       // nor over the road; nor does he look for a roof
        EPalmPose Adds = EPalmPose::None;       // his hands while he talks with those he walks with
        int32 Left = INDEX_NONE;                // the chair from which he ran away
        uint32 LeftScene = 0;                   // or the group, and his place in it
        int32 LeftPlace = INDEX_NONE;
        float Behind = 46.f;                    // the wall behind him
        double PassUntil = 0., SlowUntil = 0.;  // he goes past somebody, on the side PassSide; or stays behind him with the speed Slow instead of Full
        float PassSide = 0.f, Slow = 0.f, Full = 0.f;
        const void* Clothes = nullptr;          // the figure for which bLight was found out: what he wears is light enough to jog in
        bool bLight = false;
        FVector Home = FVector::ZeroVector, Along = FVector::ForwardVector;     // of a musician who was moved
    };
    struct FGuest
    {
        TWeakObjectPtr<APalmPed> Ped;
        int32 Seat = INDEX_NONE;
        EStage Stage = EStage::Sits;
        EPalmPose Pose = EPalmPose::Sit;
        FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
        float YawFrom = 0.f, YawTo = 0.f;
        float Steps = 0.f;                      // seconds on his feet from beside the chair to before it, or back
        double Since = 0., Until = 0.;
        bool OnChair(double Now) const { return Stage == EStage::Sits || (Stage == EStage::Sinks && Now >= Since + Steps * .75); }       // with the last step he begins to sit down
    };

    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Kept;     // the shapes and paints of the shop
    UPROPERTY(Transient) TObjectPtr<AActor> Lantern;           // at the feet of the musician after dark: one for the whole city
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> LanternKept;
    UPROPERTY(Transient) TObjectPtr<class UPointLightComponent> LanternLight;
    bool bLanternTried = false;
    FPalmPropShop Shop;
    bool bShopDone = false;
    double LensAt = -1.e6;          // when the camera last jumped, if only by some metres
    TArray<TWeakObjectPtr<ULevel>> Levels;                      // not looked through yet
    TSet<TObjectKey<UStaticMeshComponent>> Knows;               // a level that goes and comes again brings the same chairs
    TArray<FSeat> Seats;
    TArray<FMan> Men;
    TArray<FGuest> Guests;
    TSharedPtr<FStreamableHandle> Looks;                        // of the next one to be invited
    TWeakObjectPtr<APalmPopulation> People;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<APalmPed> Subject;
    TArray<TWeakObjectPtr<APalmPed>> Down;                      // on the ground when their measure was to change: once they are up
    FVector FilmAt = FVector::ZeroVector;
    FDelegateHandle LevelAdded;
    FVector Eyes = FVector::ZeroVector;
    FVector Gaze = FVector::ForwardVector;      // where the picture looks, and the cosine to its left and right edge
    double GazeEdge = 0.;
    double NextThought = 0., NextSeat = 0., NextWord = 0., NextGuest = 0., FilmBegan = 0.;
    int32 WentPast = 0, HeldUp = 0;             // people behind slower ones
    int32 ActorAt = 0, Quarter = 0, Turn = 0, Invited = 0, Waiters = 0, NoRoom = 0, Dropped = 0, RoundNo = 0;
    bool bAwake = false, bSeatsSaid = false, bShopTried = false, bHeights = false;
    uint64 Cycles = 0, MostCycles = 0;
    int32 Frames = 0;

    void LookForSeats(double Seconds);
    void AddSeat(UStaticMeshComponent& Part, const FTransform& Where, int32 Kind);
    bool Check(FSeat& Seat) const;
    bool MayAppear(const FSeat& Seat) const;
    double Wide() const { return FMath::Tan(FMath::Acos(FMath::Clamp(GazeEdge, .1, .9999))) / .84; }        // as Zoom, but of the picture that is about to be taken: Zoom is still the last one's in the frame of a cut
    bool InPicture(const FVector& At) const { return FVector::DotProduct((At - Eyes).GetSafeNormal2D(), Gaze) > GazeEdge && FVector::DistSquared2D(At, Eyes) > FMath::Square(350.); }      // walls do not count, nor who would fill it
    bool Stands(const FSeat& Seat) const;
    int32 Mates(int32 Seat) const;
    int32 BestSeat(const FVector& At, const FVector& Ahead, double Least, double Most, const TArray<int32, TInlineAllocator<16>>& Not, int32 Bench = INDEX_NONE) const;     // Least from At, Most from Ahead. Bench: 1 only benches, 0 only chairs
    bool FreeSpot(const FSeat& Seat, const APalmPed& For, FVector& Out, bool bThrough = false) const;       // bThrough: past others at the table if need be, as in a fright

    // PalmLifeStreet.cpp: who stands, strolls and ducks.
    TArray<FDoor> Doors;
    TArray<FScene> Scenes;
    TArray<FPair> Pairs;
    double Blind = 1.e9;                    // from so far off nobody is seen to come or go
    double NextScene = 0., NextPass = 0., NextRoom = 0., NextThin = 0., NextJog = 0., Zoom = 1., NextWall = 0., NextFront = 0.;
    uint32 SeenEvents = 0;
    int32 SceneNo = 0, Joined = 0, Ducked = 0;
    float Room = 1.f;                       // how many of the night's guests the frames allow
    bool bRains = false, bLate = false;
    int32 Umbrellas = 4;                        // so many of ten have one with them
    bool bFilmGoes = false;
    int32 CutFrames = 0;
    bool bCut = false;                      // the picture has just jumped to somewhere else: nobody has seen who was there
    int32 LensFrames = 0;
    bool bNewLens = false;                  // another film camera, be it only a few steps from the last: for those before the lens, and for who goes with somebody who was put into its picture
    PalmBeachWalk::FCutWatch Watch;
    FVector LastEyes = FVector::ZeroVector, LastGaze = FVector::ForwardVector;     // of the picture before that
    double LastEdge = 1.;
    double NextRound = 0.;
    int32 Rounds = 0, RoundHim[3] = {};      // for the report: how many were within 15, 25 and 40 m of the player, looked at once a second
    FVector EyesWas = FVector::ZeroVector, Soon = FVector::ZeroVector;     // Soon: where he will be in some seconds, or where the camera beside him looks
    FVector StillAt = FVector::ZeroVector, StillGaze = FVector::ForwardVector;      // the picture has not moved much from there since then
    double StillSince = 0.;
    bool Hidden(const FVector& Body) const;
    // Who is about where the player is belongs there: he is not fetched for something that goes on farther off, or it is lonely round the player while the street is full.
    bool IsWantedHere(const FVector& Where, const FVector& For) const;
    int32 Wanted() const;
    void Weigh(double Now);
    void AddDoor(UStaticMeshComponent& Part);
    bool Check(FDoor& Door) const;
    bool Standable(const FVector& At, double Floor, FVector& Out, bool bPeopleToo = true, double Kerb = 55.) const;      // Kerb: so far from the road at least
    bool Roofed(const FVector& Floor) const;
    bool IsIdle(const FMan& Man, double Now) const;
    int32 Standing(bool bGuests) const;
    void Plant(APalmPed& Ped, float Yaw);
    void Enter(FMan& Man, FPlace& Place, bool bAtOnce, double Now);
    void Quit(APalmPed& Ped, bool bMoves);
    bool Make(EScene Kind, const FVector& At, const FVector& Ahead, bool bForce, double Now, bool bFront = false);
    bool Front(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    bool BeforeLens(const FVector& Him, uint32 Dice, FVector& Out, FVector& OutWay) const;
    bool AtWall(const FVector& P, const FVector& Off, uint32 Dice, FScene& New) const;
    bool Suits(const FMan& Man, const FPlace& Place) const;
    void Crowd(FScene& Scene, double Now, bool bAnybody = true);
    void End(int32 Which);
    FPlace* OpenPlace(bool bForce);
    bool Join(bool bForce, double Now);
    void Direct(double Now);
    const FPlace* LeftPlaceOf(const FMan& Man) const;
    void CallBack(FScene& Scene, double Now);
    FMan* Walker(const FVector& At, bool bForce, double Now, FVector& OutBeside);
    bool Pair(FMan& Leads, APalmPed& With, const FVector& Beside, double Now);
    bool Company(const FVector& At, bool bForce, double Now);
    void Stroll(double Now);
    void Pass(double Now);
    bool Duck(FMan& Man, double Now);
    void Mind(double Now);
    void Cheap(bool bOn);
    void Street(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    void LightSong();
    void StreetOver();
    void ReportStreet() const;
    bool FilmStreet(const FString& What, TArray<const APalmPed*, TInlineAllocator<8>>& Who, double Now);

    // PalmLifeGroups.cpp: two to four who go together.
    TArray<FParty> Parties;
    int32 GroupNo = 0;
    static bool Groups();
    int32 MostParties() const;
    bool Gather(const FVector& At, bool bForce, double Now, int32 Count = 0);
    void Together(double Now);
    bool Walk(FParty& Party, double Now);
    void OwnPace(FMan& Leads) const;                    // the others are gone: he need not wait for them any more
    static bool Shares();                                   // palm.Life.Share
    bool IsUnder(const FPair& Its) const { return bRains && Shares() && Its.Out > 30.f && Its.Back < 60.f; }        // he is on that side where the first one holds the umbrella
    void Along(const APalmPed& Leads, double Now);      // to where he has been put
    const FDoor* WindowBeside(const FVector& At, const FVector& Way);
    bool StageGroup(double Now);
    FMan* CastOf(int32 Count, const FVector& Place, const FVector& Way, double Now);

    // PalmLifeCross.cpp: over the road, and out of the rain.
    TArray<FCrossing> Crossings;
    TArray<FCross> Crossers;
    TArray<FWet> Wets;
    double NextCross = 0., NextWet = 0.;
    int32 CrossNo = 0, WetNo = 0, Crossed = 0, Hurried = 0, TurnedBack = 0, WentUnder = 0;
    bool bCrossingsFound = false;
    void FindCrossings();
    bool Check(FCrossing& Its) const;
    bool MayGo(const FCrossing& Its, double Needs) const;
    double CarBefore(const FCrossing& Its, const FVector& At, const FVector& Goes, double Speed, double& OutAhead, const APalmVehicle** OutCar = nullptr) const;
    bool SendOver(FMan& Man, int32 Which, int32 From, double Now);
    void Bring(FMan& Leads, const FVector& Place, const FVector& Way);
    void Cross(const FVector& At, double Now);
    bool Over(FCross& One, double Now);
    bool StageCross(double Now);
    bool ComeFrom(const FCrossing& Its, int32 From, FVector& Out) const;
    bool Under(FMan& Man, double Now);
    void Rain(double Now);

    // PalmLifeDoors.cpp: who goes in and comes out, and the wings of the doors.
    TArray<TWeakObjectPtr<UStaticMeshComponent>> Panes;         // the glass of the doors, until each has found its wing
    TArray<FEntry> Entries;
    TArray<FCall> Calls;
    TOptional<FVector> FilmFrom;
    double NextCall = 0., NextHand = 0.;
    int32 DoorsSeen = 0, CallNo = 0, WentIn = 0, CameOut = 0;
    void FindEntries();
    bool Check(FEntry& Entry) const;
    void LookInside(FEntry& Entry) const;
    bool ThroughGlass(const FVector& From, const FVector& To, FCollisionQueryParams& Query) const;
    bool Unseen(const FVector& Body) const;
    bool InRoom(FCall& Call, const FEntry& Entry, FMan& Man, double Now);
    int32 EntryNear(const FVector& At, double Least, double Most, uint32 Dice, const TArray<int32, TInlineAllocator<8>>& Not) const;
    void Hold(FEntry& Entry, const FVector& Lane, const FVector& Goes, double Seconds);
    void HandsOn(const ACharacter& Who, double Now);
    void Swing(double Now, float DeltaSeconds);
    void Loosen(FCall& Call, bool bLoose);
    FCall& Send(FMan& Man, int32 Entry, bool bOut, bool bAtOnce, double Now);
    bool NewCall(const FVector& At, const FVector& Ahead, double Now);
    void Visit(const FVector& At, const FVector& Ahead, double Now);
    void DoorsOver();
    bool FilmDoor(const FVector& Here, TArray<const APalmPed*, TInlineAllocator<8>>& Who, double Now);

    FMan* ManOf(const APalmPed* Ped);
    FGuest* GuestOf(const APalmPed* Ped);
    FMan& Meet(APalmPed& Ped, bool bGuest);
    void MeetAll();
    void Measure(FMan& Man);
    void Repace(FMan& Man);
    bool HasUmbrella(const FMan& Man) const { return int32(Man.Hash % 10) < Umbrellas; }
    static bool HasBag(const FMan& Man);        // or a radio, by its handle
    void Mend();
    void Alone(double Now);
    void Fill(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    bool Invite(const FVector& At, const FVector& Ahead, bool bCovered, double Now);
    void Put(APalmPed& Ped, int32 Seat, double Now);
    void Sit(FGuest& Guest, double Now);
    void Hold(APalmPed& Ped);
    void Free(APalmPed& Ped, bool bMoves);
    void Settle(APalmPed& Ped) const;
    void Drop(const APalmPed& Ped);
    void Thin(int32 Want);
    void Keep(double Now);
    void Talk(double Now);
    void Show(double Now, bool bPoses);
    void Leave();
    void Roll(double Now, float DeltaSeconds);
};
