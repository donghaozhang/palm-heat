#pragma once

#include "CoreMinimal.h"
#include "PalmShots.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDirector.generated.h"

class ACameraActor;
class APlayerController;

// Whoever films: it chooses the next picture while the last one still runs, cuts when there is a reason to, and gives the player his own view back now and then,
// where the way is easiest to follow. Now it films him while he plays by himself; palm.Shots 0 gives that back to the four pictures of FPalmAutoCam.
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

    /** Every frame: this one is to be filmed; bMay: nothing goes on for which the game wants the view. False: palm.Shots is 0, somebody else has to do it. */
    static bool Follow(APlayerController& PC, const AActor& Him, bool bDrives, bool bMay);
    /** The player's own view, now. */
    static void Leave(APlayerController& PC);
    /** One picture of somebody by itself, whether he plays by himself or not. Who: hero, car or ped, the nearest of them. */
    bool Try(PalmShots::EKind Kind, const FString& Who);

    bool Films() const { return bFilms; }

private:
    TWeakObjectPtr<const AActor> Asked, Only;           // only: the one of Try
    PalmShots::EKind OnlyKind = PalmShots::EKind::Count;
    bool bAskedCar = false, bOnlyDue = false;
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
    TWeakObjectPtr<ACameraActor> Camera;

    /** False: he has been put somewhere else. */
    bool Watch(const AActor& Who, bool bCar, float WorldStep);
    void Ask(const TCHAR* Reason, double Lead);
    bool CanUse() const;
    bool CutTo(APlayerController& PC);
    void Home(APlayerController& PC, const TCHAR* Reason, double Seconds);
    void Show(const FVector& At, const FRotator& Way, float Fov, bool bCut);
};
