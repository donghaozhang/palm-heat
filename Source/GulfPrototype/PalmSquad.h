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
    Num
};

// The one who thinks for all the police that are after him on foot. Each of them comes from a side of his own, one or two keep their guns on him while the others
// change place, only so many shoot at the same time, and whoever finds a car to hide behind does so. Behind him about a third of the circle stays open.
// The officers ask from their own thoughts (APalmPed::Decide) and are told where to stand (Goal) and how (FPalmPoliceFire::Order).
//   palm.Squad 0         each runs straight at him, as before
//   palm.Squad.Cover 0   no hiding and no reloading
//   palm.Squad.Talk 0    no words, and they shoot at somebody who has put his gun away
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

    /** For a look at it: so many of the police stand before him, sixteen to twenty-four metres off, and he has so many stars. */
    void Try(int32 Number, int32 Stars, bool bSwat);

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
        FVector WayTo = FVector::ZeroVector, Way = FVector::ZeroVector;     // where to in the end, and the next corner on the way
        float Bearing = 0.f;                    // degrees from Axis: his side
        float Exposed = 0.f;                    // seconds the player has looked at him behind his cover
        bool bSees = false, bThere = false, bMayFire = false;
        bool bRough = false;                    // stands where he happened to be, so that somebody holds the player
        bool bAsks = false;                     // for a place: each frame looks at one for one of them
        int32 Asked = 0;                        // that many it has looked at
        TArray<FPalmCover> Covers;
    };
    TArray<FMan> Men;
    TWeakObjectPtr<AGulfCharacter> Player;
    TWeakObjectPtr<APalmPed> Taker;             // goes to arrest him
    FPalmSquadTalk Talk;
    TSharedPtr<FStreamableHandle> Loading;      // the two ways to reload, kept for the whole level

    FVector Him = FVector::ZeroVector;          // where they think he is
    FVector Axis = FVector::ForwardVector, AxisAt = FVector::ZeroVector;    // from him to the middle of them, and where he was then
    double PlannedAt = -100., ThinkAt = 0., StepAt = 0., TurnsAt = 0., SeenAt = -100., HoldFireUntil = 0., NagAt = 0., ToldAt = 0., CostAt = 0., JoinedAt = -100.;
    int32 PlannedFor = 0, Next = 0, Sweeps = 0, LevelWas = 0;
    float Quiet = 0.f;                          // seconds he has been standing there without a gun
    float Worst = 0.f, Spent = 0.f;
    int32 Frames = 0;
    bool bGivesUp = false, bSearched = false, bGuns = false, bGreeted = false;
    bool bManFell = false;                      // since the last frame: he has left them before they look round for him

    FMan* Find(const APalmPed& Man);
    void Forget(int32 Index);
    void Think(AGulfCharacter& Hero, double Now);
    void Plan(const AGulfCharacter& Hero, double Now);
    void Turns(const AGulfCharacter& Hero, double Now);
    void Step(FMan& M, AGulfCharacter& Hero, double Now);
    void Fight(FMan& M, AGulfCharacter& Hero, double Now);
    void Look(FMan& M, AGulfCharacter& Hero, double Now);
    bool MayMove(const FMan& M, const AGulfCharacter& Hero, double Now) const;
    bool IsHeld(const FMan* Except, double Now) const;
    void Set(FMan& M, EPalmDuty Duty, double Now);
    void Stand(FMan& M, double Seconds, double Now);
    void Ask(FMan& M, double Now);
    void Go(FMan& M, const FVector& Where, float Stops, float Pace, double Now);
    void Halt(FMan& M);
    void Tell(FMan& M, AGulfCharacter& Hero, int32 Pose);
    void Call(EPalmLine Line, AGulfCharacter& Hero, const APalmPed* Not = nullptr);
    void Draw(const AGulfCharacter& Hero) const;
};
