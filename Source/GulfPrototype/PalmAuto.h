#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "PalmAutoCam.h"
#include "PalmAutoDay.h"
#include "PalmAutoDrive.h"
#include "PalmAutoFight.h"
#include "PalmAutoFlee.h"
#include "PalmAutoHands.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmAuto.generated.h"

class APalmController;

// He plays by himself: strolls and greets people, takes a car, sometimes somebody else's, drives round the streets, gives lifts, makes trouble and gets away from it. He has only what a
// player has, the keys, the left stick and the view, so what goes wrong with him goes wrong for a player, and a film of him shows it. Any key of a player
// takes over. palm.Auto 1, F8 or -PalmAuto=1 begins it; palm.Auto.Do says what comes next.
UCLASS()
class GULFPROTOTYPE_API UPalmAuto : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool IsTickableWhenPaused() const override { return bOn; }      // the title page is a pause
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmAuto, STATGROUP_Tickables); }
    static UPalmAuto* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmAuto>() : nullptr; }

    bool IsOn() const { return bOn; }
    void Set(bool bTo, const TCHAR* Why);
    /** A key went down. If it was not one of his own, the player plays from here on. */
    void Touched(const FKey& Key);
    /** Seconds since he began, for the line on the screen; below zero while a player plays. */
    float Since() const;
    /** stroll, car, drive, leave, trouble, away, rob, flee, fight, live, or an errand by its name: beach, sunset, cone, friend, sights, coins, music, fares, cruise, race. */
    void Do(const FString& What);
    /** While he drives by himself: how far his line turns between there and there, cm before him, in degrees to the right. */
    double Bends(double From, double To) const { return bDriving ? Drive.Bends(From, To) : 0.; }
    /** What he has in mind, for a few seconds after he has thought of it, and for how long already. Null: nothing new. */
    const TCHAR* GetThought(float& OutAge) const;
    static constexpr float ThoughtLasts = 3.5f;

private:
    enum class EDoing : uint8 { Strolls, ToCar, Boards, Drives, Leaves, Trouble, Away, Robs, Flees, Lives, Fights, Lies };
    EDoing Doing = EDoing::Strolls;
    bool bOn = false, bSending = false;
    bool bStickRests = false;                       // the player has just taken over: the stick goes back to the middle
    double Clock = 0., Began = 0., OnAt = 0.;       // his own clock: it goes on in the pause of the title page
    double Lasts = 0.;                              // how long this one goes on
    int32 Outings = 0;

    UPROPERTY() TObjectPtr<APalmController> PC;
    UPROPERTY() TObjectPtr<AGulfCharacter> Hero;

    TSet<FKey> Down;
    struct FTap { FKey Key; double Until; };
    TArray<FTap> Taps;
    double PressedAt = -10.;
    FKey Again;                                     // pressed once more, it closes what he opened
    double FidgetAt = 0.;

    // on foot
    FVector Near = FVector::ZeroVector, End = FVector::ZeroVector;
    FVector LastWay = FVector::ZeroVector;          // the way he went last, where there is no pavement
    TArray<int32> Walked;
    bool bOnWay = false, bHasWay = false;
    float Bend = 0.f, BendTo = 0.f, Lean = 1.f;
    int32 Pushes = 0;
    double LeanUntil = 0., LookAt = 0., GreetAt = 0., MovedAt = 0., StepAsideUntil = 0., OutAt = -10.;
    FVector NearTo = FVector::ZeroVector;           // what he walks to, how near to it he has come, and when
    double Nearest = 0., NearAt = 0.;
    float Swings = 0.f;                             // how fast his view turns, degrees a second
    double LookedAt = 0.;
    double GlanceAt = 0., GlanceEnds = 0.;
    double OutsideAt = 0., OutsideEnds = 0.;
    float OutsideTurn = 0.f, OutsideLong = 1.f;     // so far to the side, and for so long he turns, s
    FVector2D GlanceTo = FVector2D::ZeroVector;
    FVector MovedFrom = FVector::ZeroVector;
    // Where he does not get on: a jump and a step aside, then back the way he came, then to the nearest path, then something else.
    TArray<FVector> Track;                          // where he has walked, a step and a half apart
    FVector WedgedAt = FVector::ZeroVector, WayOut = FVector::ZeroVector;
    double WedgedWhen = -100., WayOutUntil = 0.;
    int32 Wedged = 0;
    TWeakObjectPtr<const AActor> With;              // he stands and talks with this one
    double WithUntil = 0., LookAt2 = 0.;
    TWeakObjectPtr<APalmVehicle> Car;
    TArray<TWeakObjectPtr<APalmVehicle>> Bad;       // he did not get into these, or they did not get away
    struct FJam { FVector At; double When; };
    TArray<FJam> Jams;                              // where that was
    double WalkedAt = -10., WalksSince = 0., WentYaw = 0.;                          // his last step, his first one, and where to
    double PondersFrom = 0., LivedAt = -10., WentOn = 0.;       // since when he thinks about the way; the last time he was on an errand; so long he has walked on meanwhile
    double Rests = UE_BIG_NUMBER;                   // so far to the place where he will stop, cm
    TWeakObjectPtr<const AActor> Officer;           // stands at the door of his car
    double OfficerAt = 0.;

    FPalmAutoCam Pictures;

    // at the wheel
    FPalmAutoDrive Drive;
    double SaidAt = 0.;
    bool bDriving = false;
    FVector StoodAt = FVector::ZeroVector;          // the car has not come away from there since
    double StoodSince = 0.;
    bool bRacing = false;
    double RaceFrom = 0., RaceUntil = 0.;
    float RaceDamage = 0.f;
    bool bPullsIn = false;          // leaves the car at the side of the road, not where it is

    // away from the police on foot
    FPalmAutoNet Net;
    FPalmAutoFlee Flee;
    bool bHides = false;            // he leaves the car to run and hide, and brakes hard for it
    bool bLow = false;              // he has crouched himself, and gets up again
    bool bAsksFlee = false;         // asked for before the net stood
    FPalmAutoFight Fight;
    bool bAsksFight = false;
    bool bCornered = false;         // no corner was any good
    bool bBrave = false, bChased = false;           // whether he feels like a fight this time
    double NoFightUntil = 0.;
    double ChoosesAt = 0., NoFleeUntil = 0., LowAt = 0., ChasedFrom = 0.;

    // his day
    FPalmAutoDay Day;
    FString Asks;                   // an errand asked for by name, until he is on foot and the net stands
    FPalmAutoHands Hands;
    UPROPERTY(Transient) TArray<TObjectPtr<UObject>> Things;        // the shapes and paints of what he holds
    EPalmPose Pose = EPalmPose::None;
    EPalmProp Prop = EPalmProp::None;
    double SnackUntil = 0., WavesUntil = 0.;
    const TCHAR* Thought = TEXT("");
    double ThoughtAt = -100.;
    bool bHeard = false;            // the driver he has run into shouts at him

    // trouble
    TWeakObjectPtr<AActor> Target;
    FVector TargetAt = FVector::ZeroVector;
    FVector LaneWay = FVector::ForwardVector;       // the lane at whose kerb he waits for a car
    int32 Act = 0;
    double ActAt = 0.;

    void Go(EDoing To, const TCHAR* Why, double Seconds = 0.);
    void Fails(const TCHAR* What);          // a player would have been stuck here: there is a film of it
    void Key(const FKey& Which, bool bDown);
    void Tap(const FKey& Which);
    void Stick(double Right, double Forward);
    /** Nobody is after him and nothing is in a hurry: he begins to walk and he stops as people do. */
    bool Eases() const;
    /** So much of his pace in this frame, from his first step to his last. */
    double Paces();
    /** The film hears from him what he is about. */
    void Tells(const APalmVehicle* Ride);
    void LetGo();
    void Fidget(bool bDrives);

    bool Walk(const FVector& To, double Within, float Dt, bool bLook = true);
    /** He has pushed and stayed where he is. */
    void Wedge(const FVector& At);
    bool IsFree(const FVector& From, const FVector& Way, double Long) const;
    /** Where there is no pavement: a little way over free ground, off the road if there is one. */
    bool SomeWay(const FVector& From, FVector& OutEnd) const;
    void Look(const FRotator& To, float Dt, double Quick);
    /** Walking along he looks about him now and then, up at the houses or out to the other side. How far to the side of his way, and how high. */
    FVector2D Glance(double Goes, double Far);
    void Stroll(float Dt);
    void Greet();
    /** He stands with whoever he has greeted. */
    bool Chats(float Dt);
    bool HasDay() const;
    /** So long he drives before he gets out again, s. */
    double DriveLasts() const;
    /** The next errand. False: he has no day to plan, and goes on as before. */
    bool NextErrand(const TCHAR* Why);
    void SetOut(EPalmErrand What, const TCHAR* Why);
    void Live(float Dt);
    void Thinks(const TCHAR* Line);
    bool ChooseCar(double Within);
    /** An empty car to shoot at from there, in sight and neither too near nor too far. */
    APalmVehicle* FindTarget(const FVector& From, const AActor* NotThis) const;
    bool WantsTrouble() const;
    bool CanGo(const APalmVehicle& Ride) const;
    /** How many stand in the way before it, further off. */
    int32 Before(const APalmVehicle& Ride) const;
    /** Somebody drives by on the side where he gets out. */
    bool IsPassed(const APalmVehicle& Ride) const;
    void WalkToCar(float Dt);
    void AtWheel(APalmVehicle& Ride, float Dt);
    /** At the wheel, too: at a red light or on a quiet stretch the picture swings out to the side for a moment, and comes back by itself. */
    void LooksOut(APalmVehicle& Ride, float Dt, bool bMay);
    void MakeTrouble(float Dt);
    void GetAway(float Dt);
    bool WantsFight() const;
    bool BeginFight(const TCHAR* Why, bool bAnyhow);
    void Battle(float Dt);
    /** Now and then, with nobody after him and nobody in the car, he puts his foot down. */
    void Race(const APalmVehicle& Ride, bool bMay);
    bool MayFlee() const;
    /** With the police after him and on foot: a car close by that none of them stands at, or a corner to hide in. False: neither. */
    bool Chooses();
    void BeginFlee(const TCHAR* Why);
    void RunAndHide(float Dt);
    /** At the wheel, with the police after him: is this the place to leave the car and run? */
    bool IsPlaceToRun(const APalmVehicle& Ride) const;
    void Obey(const FPalmAutoWish& Wish, float Dt);
    /** On his feet again, or crouched. */
    void Crouch(bool bTo);
    /** The next car on the lane beside a place. */
    APalmVehicle* ComesBy(const FVector& Kerb) const;
    void Rob(float Dt);
};
