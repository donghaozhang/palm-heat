#pragma once

#include "CoreMinimal.h"
#include "PalmCityState.h"
#include "PalmCut.h"
#include "PalmGreens.h"
#include "PalmShots.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDirector.generated.h"

class ACameraActor;
class UDirectionalLightComponent;
class APlayerController;

/** What he is about while he plays by himself, so that the film can follow it. */
struct FPalmBeat
{
    const AActor* With = nullptr;                               // whom he has to do with, or the car he gets into or out of
    bool bTalks = false, bBoards = false, bLooks = false;       // the two have something to say to each other; he gets in or out; he stands and looks at something
    int32 Act = 0;                                              // another number than before: he has just begun something, and nobody notices a cut in the middle of that
};

// Whoever films: it chooses the next picture while the last one still runs, cuts when there is a reason to, and gives the player his own view back now and then,
// where the way is easiest to follow. It films him while he plays by himself, what is asked for by name or by a way of its own, the great moments (a blast, a crash,
// a house that comes down, his own fall), his car while the player drives, if he asks for it, and the player who has let go of everything for a while. palm.Shots 0 gives all that back to the four pictures of FPalmAutoCam.
// With palm.Shots.Edit it cuts a film out of it by the rules of PalmCut, one picture after the other, and his own view comes only before the first.
UCLASS()
class GULFPROTOTYPE_API UPalmDirector : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return bFilms; }   // the menu is drawn over the player's own view, so that has to come back
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmDirector, STATGROUP_Tickables); }
    static UPalmDirector* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmDirector>() : nullptr; }

    /** Every frame: this one is to be filmed; bMay: nothing goes on for which the game wants the view; bMoments: a great moment may have it all the same.
        False: palm.Shots is 0, somebody else has to do it. */
    static bool Follow(APlayerController& PC, const AActor& Him, bool bDrives, bool bMay, bool bMoments = true);
    /** Every frame, before Follow. */
    static void Tell(const UWorld* World, const FPalmBeat& Beat);
    /** It films, and by the rules of PalmCut: neither palm.Shots nor palm.Shots.Edit is 0. */
    static bool Cuts();
    /** The player's own view, now. */
    static void Leave(APlayerController& PC);
    /** One picture of somebody by itself, whether he plays by himself or not. Who: hero, car or ped, the nearest of them. Side: 1 from his right, -1 from his left, 0 either. */
    bool Try(PalmShots::EKind Kind, const FString& Who, float Seconds = 0.f, double Side = 0.);
    /** The camera goes a way of its own through the world, at once. Who: the one it looks at, if the shot looks at somebody. */
    bool Go(const PalmShots::FShot& Shot, const FString& Who);
    /** The player drives and is filmed, or no longer. False: he does not sit at the wheel. */
    static bool Switch(APlayerController& PC);

    /** The player's own view is not to be had: with palm.Twin it always is. */
    bool Films() const { return bFilms && !Twin.IsValid(); }

private:
    TWeakObjectPtr<const AActor> Asked, Only;           // only: the one of Try
    PalmShots::EKind OnlyKind = PalmShots::EKind::Count;
    bool bAskedCar = false, bAskedMoments = false, bOnlyDue = false;
    uint64 AskedFrame = 0;

    PalmShots::FSubject Him;
    PalmShots::FBefore Before;
    PalmShots::FPlan Plan;
    PalmShots::FRig Rig;
    double Clock = 0., Until = 3.;                      // until then his own view
    double StillFor = 0., MovesFor = 0., WasStill = 0., Urgent = 0.;
    const TCHAR* Why = nullptr;
    int32 Outside = 0, Failed = 0;
    bool bFilms = false, bHud = true;
    bool bRides = false;                                // the player drives and has asked for the film camera
    bool bIdle = false;                                 // the player has let go for a while and nothing happens
    double Untouched = 0.;                              // for so many seconds
    float WasWell = 0.f;                                // his health a frame ago: whoever is hurt wants his own eyes back
    float OnlySeconds = 0.f;
    double OnlySide = 0., OnlyEnds = 0.;                // the side that was asked for; when the seconds are over, once it has begun

    struct FMoment { EPalmEvent Kind = EPalmEvent::Shot; FVector Where = FVector::ZeroVector; uint64 Frame = 0; int32 Try = 0; double Hand = 1.; };
    FMoment Moment;
    bool bDue = false, bMoment = false;                 // one has happened and wants a place for the camera; one is shown
    double LastMoment = -100., Quick = 0.;              // when; how fast he was a moment ago, cm a second
    uint32 Seen = 0;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<APlayerController> Twin;             // palm.Twin: the film has a picture of its own beside the player's, and never takes his
    TWeakObjectPtr<UDirectionalLightComponent> Sun;
    double SunAt = -100.;                               // when it was looked at last
    bool bShade = false;                                // it is day and he has no sun on him

    // ---- palm.Shots.Edit
    FPalmBeat Beat;
    TWeakObjectPtr<const AActor> With, Met;             // of the beat; of the scene
    uint64 ToldFrame = 0;
    double ActedAt = -100., NewFor = 0., KeptAt = -100., ReactedAt = -100., SlowAt = -100.;
    PalmCut::EScene Scene = PalmCut::EScene::Count;     // the one the picture that runs belongs to
    PalmCut::FTally Tally;
    FVector ShownAt = FVector::ZeroVector;              // where the camera was a frame ago
    float Tense = 0.f, LastMix = 0.f, Lit = 1.f;        // lit: how much burns in the picture that runs, after dark
    TArray<FVector> Burning, Counted;                   // the lamps within sight of him; those of the round that goes on
    int32 LampAt = 0;
    bool bCounted = false;                              // one round is done
    FPalmGreens Greens;                                 // hedges, bushes and the crowns of trees
    int32 Retaken = 0;                                  // so many frames in a row somebody else has taken the view
    TWeakObjectPtr<AActor> Theirs;                      // what the game wanted to be looked at when it took it last, and who he was then: whoever takes over gets that
    TWeakObjectPtr<const APawn> TheirsWith;
    TWeakObjectPtr<const AActor> Chaser;                // the nearest of those who are after him, and when it was looked for last
    double ChaserAt = -100.;

    /** False: he has been put somewhere else. */
    bool Watch(const AActor& Who, bool bCar, float WorldStep);
    void Ask(const TCHAR* Reason, double Lead);
    /** He has let go of everything, stands, and nobody is after him. */
    bool Idles(const APlayerController& PC, bool bBySelf, float Step);
    /** Where the sun is, and whether it reaches him in so many seconds. */
    void Light(double In);
    const AActor* Named(const FString& Who) const;
    void Listen(const APlayerController& PC, bool bBySelf);
    /** One place after the other, a few a frame. True: the picture is there. */
    bool Stage(APlayerController& PC);
    bool Suits(const PalmShots::FShot& Shot, const FVector& Sees, const AActor* But) const;
    bool CanUse() const;
    bool CutTo(APlayerController& PC);
    void Home(APlayerController& PC, const TCHAR* Reason, double Seconds);
    /** The second picture has come or gone. */
    void Twins(APlayerController& PC);
    void Show(const FVector& At, const FRotator& Way, float Fov, bool bCut);

    /** After dark: which lamps burn within sight of him. Some of all of them a frame, and round again. */
    void Lanterns();
    /** What the beat and the town say about him now. */
    void Knows(bool bBySelf, int32 Stars, float Step);
    /** Within six tenths of a second his car runs into something, and neither the brake nor the wheel can help it: Him.Meets is where. */
    bool Meets();
    double MeetsAt = -100.;                             // when that was seen last
    /** The car whose door he who plays walks to, gets in by or gets out by: he tells nobody of it. Asked for the door by name, the one he would take. */
    const APalmVehicle* Boards() const;
    bool bThrough = false;                              // he was in that door a frame ago
    double ThroughAt = -100.;                           // when he was last
    int32 GetsOut = 0;                                  // 1: the door has just been opened from within; 2: what runs shows it, and goes on until he is out; 3: it did not, and something else has been asked for
    /** A police car that is under way or close by, or an officer on his feet. */
    const AActor* Hunter() const;
    /** One frame of the film. */
    void Edit(APlayerController& PC, float Step);
    void AskNext(const APlayerController& PC, const TCHAR* Reason, double Lead, PalmCut::EScene Now);
    /** What the picture that runs will be like, seen from him, in so many seconds: the next one has to go with that. */
    void Outgoing(const APlayerController& PC, double Lead);
    /** Something else goes on than when this picture began: what, or nothing. */
    const TCHAR* Changes(PalmCut::EScene Now, float Step);
    /** Something has happened near him. */
    void Reacts(const FPalmEvent& What, const FVector& At);
    void Counts(const FVector& At);
    /** With a cut to the picture that was chosen he would go the other way through it. */
    bool Flips(const APlayerController& PC);
    int32 Blows = INDEX_NONE;                           // the last one his car has had
    double HitAt = -1.;                                 // when a hard one was, until it has been seen what it has done; below 0: there is none
    bool bFresh = false;                                // he has sat down, and has not driven off since
    bool bHid = false;                                  // he keeps still in his corner, and his face has been asked for
    double AwayFor = 0.;                                // seconds since he has turned his back on that lens
    double FlipsAt = -1., FlipsAsked = -1.;             // since when a cut waits for that; when another one was looked for last
};
