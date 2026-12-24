#pragma once

#include "CoreMinimal.h"
#include "PalmCityState.h"
#include "PalmShots.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDirector.generated.h"

class ACameraActor;
class UDirectionalLightComponent;
class APlayerController;

// Whoever films: it chooses the next picture while the last one still runs, cuts when there is a reason to, and gives the player his own view back now and then,
// where the way is easiest to follow. It films him while he plays by himself, what is asked for by name or by a way of its own, the great moments (a blast, a crash,
// a house that comes down, his own fall), his car while the player drives, if he asks for it, and the player who has let go of everything for a while. palm.Shots 0 gives all that back to the four pictures of FPalmAutoCam.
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
    /** The player's own view, now. */
    static void Leave(APlayerController& PC);
    /** One picture of somebody by itself, whether he plays by himself or not. Who: hero, car or ped, the nearest of them. */
    bool Try(PalmShots::EKind Kind, const FString& Who, float Seconds = 0.f);
    /** The camera goes a way of its own through the world, at once. Who: the one it looks at, if the shot looks at somebody. */
    bool Go(const PalmShots::FShot& Shot, const FString& Who);
    /** The player drives and is filmed, or no longer. False: he does not sit at the wheel. */
    static bool Switch(APlayerController& PC);

    bool Films() const { return bFilms; }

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

    struct FMoment { EPalmEvent Kind = EPalmEvent::Shot; FVector Where = FVector::ZeroVector; uint64 Frame = 0; int32 Try = 0; double Hand = 1.; };
    FMoment Moment;
    bool bDue = false, bMoment = false;                 // one has happened and wants a place for the camera; one is shown
    double LastMoment = -100., Quick = 0.;              // when; how fast he was a moment ago, cm a second
    uint32 Seen = 0;
    TWeakObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<UDirectionalLightComponent> Sun;
    double SunAt = -100.;                               // when it was looked at last
    bool bShade = false;                                // it is day and he has no sun on him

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
    void Show(const FVector& At, const FRotator& Way, float Fov, bool bCut);
};
