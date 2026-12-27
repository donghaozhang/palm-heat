#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PalmGaitPeds.h"
#include "PalmMotion.h"
#include "PalmPortSeams.h"
#include "PalmRestraint.h"
#include "PalmPed.generated.h"

class AGulfCharacter;
class USkeletalMeshComponent;

UENUM()
enum class EPalmRole : uint8 { Resident, Beachgoer, Vendor, Lifeguard, Waiter, Musician, Officer, Swat };

UCLASS()
class GULFPROTOTYPE_API APalmPed : public ACharacter
{
    GENERATED_BODY()
public:
    APalmPed();
    bool InitializePed(int32 Preset, EPalmRole Role, FVector Along, AGulfCharacter* Hero);
    bool Scream(float Delay);                   // false: he has only just done so
    void Alarm(const FVector& Location);
    void Resettle(const FVector& Place, const FVector& Way);
    void Speak(AGulfCharacter* Hero, bool bFriendly);
    virtual void Tick(float DeltaSeconds) override;
    virtual float TakeDamage(float Value, const FDamageEvent& Event, AController* Source, AActor* Causer) override;
    UFUNCTION(BlueprintPure) int32 GetRosterIndex() const { return Index; }
    UFUNCTION(BlueprintPure) EPalmRole GetRole() const { return Role; }
    bool IsOfficer() const { return Role == EPalmRole::Officer || Role == EPalmRole::Swat; }
    float ArrestPressure(double Now) const { return bChasing && !bAtCar && IsAvailable() ? Restraint.Pressure(Now) : 0.f; }
    bool IsAvailable() const { return Stamina > 0.f; }
    /** Free to wave for a lift: on his feet, in sight, with nothing else on his mind. */
    bool MayAsk() const { return IsAvailable() && !bAsked && !bFollowing && FleeLeft <= 0.f && ReplyState == EReplyState::None && !IsHidden() && (Role == EPalmRole::Resident || Role == EPalmRole::Beachgoer) && !bTaken && !bScared; }
    bool IsAsked() const { return bAsked; }
    /** He has something to do in the life of the street, a seat or company: ask him for nothing else. */
    bool IsTaken() const { return bTaken; }
    FString ContextLabel() const;
private:
    friend struct FPalmFightPort; friend struct FPalmCrowdPort;
    friend struct FPalmFightState; friend struct FPalmCrowdState;
    friend struct FPalmPoliceFire;
    friend struct FPalmPoliceDoor;
    friend class UPalmFare;
    friend class UPalmReact;
    friend class UPalmDrivers;
    friend class UPalmLife;
    friend class UPalmFear;
    friend class UPalmSquad; friend struct FPalmSquadTalk; friend struct FPalmPoliceCrew;
    TSharedPtr<FPalmFightState> FightPort;
    TSharedPtr<FPalmCrowdState> CrowdPort;
    TSharedPtr<struct FPalmPoliceFireState> Fire;
    enum class EReplyState : uint8 { None, Stopping, Talking };
    EReplyState ReplyState = EReplyState::None;
    UPROPERTY(Transient) FPalmMotionDriver Motion;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Outfit;
    TWeakObjectPtr<AGulfCharacter> Player;
    EPalmRole Role = EPalmRole::Resident;
    FVector Home, Along, Goal, LastPosition;
    float Stamina = 100.f, ThinkTimer = 0.f, Phase = 0.f, FleeLeft = 0.f, Recovery = 0.f, Contact = 0.f;
    double QuietUntil = 0.;
    int32 Index = INDEX_NONE, Leg = 0;
    bool bChasing = false, bFollowing = false;
    bool bAtCar = false;                    // he has a place at the car the player sits in: FPalmPoliceDoor says so
    int32 CarPlace = INDEX_NONE;            // which one
    float RoundCar = 0.f;                   // seconds he has been looking for a way to the door
    float StopsAt = 115.f;                  // that near to Goal he comes to a stop when he is after somebody
    FVector Faces = FVector::ZeroVector;    // what he turns to while he stands, for so long: UPalmReact says it
    float FacesFor = 0.f;
    bool bAsked = false;            // for a lift: UPalmFare tells him where to go
    bool bTaken = false;            // UPalmLife tells him what to do, so long as nothing frightens him
    bool bSits = false;             // on a chair: he does not turn to who speaks to him
    bool bScared = false;           // UPalmFear tells him what to do
    int32 FearSlot = INDEX_NONE;    // his place in its list
    float Swerve = 0.f;             // degrees he keeps beside the straight way to Goal, to let somebody by
    FPalmGaitPed Gait;              // what he does about something in his way: palm.Gait.Peds
    float Pace = 1.f;               // of his walk, times the usual one
    float HalfWay = 0.f;            // so far to each side of Home he walks; 0: as far as his role does
    FPalmRestraint Restraint;
    double ReachUntil = -1.;
    double RecoverGripAt=-1.;
    FVector Sidestep=FVector::ZeroVector;
    void LoseGrip(const AGulfCharacter& Hero,double Now);
    void CheckHold();
    void Decide(float Step);
    void NextStop();
    void TurnToSpeaker(float DeltaSeconds);
};
