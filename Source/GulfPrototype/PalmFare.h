#pragma once

#include "CoreMinimal.h"
#include "PalmGuest.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmFare.generated.h"

class AGulfCharacter;
class APalmPed;
class APalmVehicle;

// Lifts for money. While he drives an ordinary car and nobody is after him, somebody at the kerb ahead may wave. He stops beside them, they get in, say where
// to, and pay when they get out there: more for being early and for one good ride after another, less for every bump. palm.Fare 0 leaves it out.
UCLASS()
class GULFPROTOTYPE_API UPalmFare : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmFare, STATGROUP_Tickables); }
    static const UPalmFare* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmFare>() : nullptr; }

    /** For the map and the picture: the one who waves, or the place to go. False: neither. */
    bool Mark(FVector& At, bool& bPerson) const;
    /** For the line at the top while somebody rides with him: where to, the seconds left (below zero: late) and what it pays now. */
    bool Riding(FString& OutPlace, float& OutLeft, int32& OutPay) const;

    /** Somebody walks to his car, gets in or gets out: it has to stand. */
    bool Holds() const { return Stage == EStage::Comes || Stage == EStage::Leaves; }

    /** The pavement beside the lane that is nearest to a place, and which way that lane goes. False: there is no street here. */
    static bool Pavement(const FVector& From, FVector& OutWay, FVector& OutPlace);

    /** For a look at it: the nearest one stands so far ahead and waves; who rides gets out so far ahead. cm */
    void Ask(float Ahead);
    void Shorten(float Ahead);

private:
    enum class EStage : uint8 { None, Waves, Comes, Rides, Leaves };
    EStage Stage = EStage::None;
    UPROPERTY() TObjectPtr<AGulfCharacter> Hero;
    TWeakObjectPtr<APalmPed> Who;
    TWeakObjectPtr<APalmVehicle> Car;
    FPalmGuest Guest;                               // as they are seen in the car
    FVector Stop = FVector::ZeroVector, Kerb = FVector::ZeroVector;     // the place to go; where they get out
    FString Place;
    TArray<FVector, TInlineAllocator<4>> Path;      // round the car to its right door, in the car's own frame; afterwards from its left to the pavement
    FVector MovedFrom = FVector::ZeroVector;        // where they were at MovedAt, to see that they get on
    double Next = 0., LookAt = 0., Since = 0., GestureAt = 0., DoorAt = -1., Ends = 0., PaceAt = 0., MovedAt = 0.;
    float Pace = 0.f, Given = 1.f, Price = 0.f;     // the car's pace a tenth of a second ago; the seconds he was given; dollars for the way alone
    int32 Bumps = 0, Row = 0, Paid = 0, Tries = 0, Asides = 0;
    bool bHailed = false, bAfraid = false, bTold = false;
    FVector Waits = FVector::ZeroVector;    // where somebody who waves is to stand
    bool bAside = false;            // the first of Path is a step round something
    bool bOther = false;            // no room at the right door: they got out somewhere else

    void Go(EStage To);
    void Take(APalmPed& Ped);
    void Look(const APalmVehicle& Ride);
    void Wave(APalmPed& Ped, float DeltaSeconds);
    void Come(APalmPed& Ped);
    void Ride(APalmPed& Ped);
    void Arrive(bool bThere);
    void Leave(APalmPed& Ped);
    bool Choose(const FVector& From);
    int32 Pays() const;
    FVector DoorPlace(double Out) const;
    FVector StandsAt(APalmPed& Ped) const;
    void Out(APalmPed& Ped);
    void Free(const TCHAR* Why);
};
