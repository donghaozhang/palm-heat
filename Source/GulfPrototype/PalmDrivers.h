#pragma once

#include "CoreMinimal.h"
#include "PalmGuest.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmDrivers.generated.h"

class AGulfCharacter;
class APalmPed;
class APalmVehicle;

// Somebody at the wheel. The traffic drives by itself, and from afar nobody sees that its seats are empty; the few cars near the camera have a driver. Who has
// a gun pointed at them, or a bang beside them and no way to drive off, leaves the car and runs, and so does whoever sits in the car he takes. Whose car he
// runs into gets out, looks at the dent, tells him what they think of him, gets in again and drives on. Who has pulled over behind an accident gets out as well
// and has a look back at it. palm.Drivers 0 leaves all seats empty.
UCLASS()
class GULFPROTOTYPE_API UPalmDrivers : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmDrivers, STATGROUP_Tickables); }
    static UPalmDrivers* Of(const UWorld* World) { return World ? World->GetSubsystem<UPalmDrivers>() : nullptr; }

    /** Shots or a blast over there. If the car cannot get away, whoever drives it soon does so on foot. */
    void Frighten(const APalmVehicle& Car, const FVector& Danger);

    /** He has driven into this car. Whoever sits in it may want a word with him. */
    void Crashed(const APalmVehicle& Car, const APalmVehicle& His, float Kmh);

    /** This car stands at the kerb because of what is over there. Whoever sits in it gets out, goes behind it, looks at that for a while and drives on. False: there
     *  is nobody in it, or they have something else in mind. */
    bool Gawk(const APalmVehicle& Car, const FVector& What);

    /** Whoever drove this car has run from it, or does so just now: -1 by the left door, 1 by the right one. 0: they sit in it, or only have a word with him. */
    float LeftBy(const APalmVehicle& Car) const;

    /** Somebody in the street who is free, and whom nobody sees just now; Rather, or one who looks the same, if possible. */
    APalmPed* StandIn(const APalmPed* Rather) const;
    bool IsSeen(const AActor& What) const;
    bool IsSeen(const FVector& Place, const AActor* What = nullptr) const;

    /** One who sits in a car, and is therefore nowhere in the street, is put back where they came from as soon as nobody looks there. */
    void SendHome(APalmPed& Ped, const FVector& At, const FVector& Home, const FVector& Along);
    /** Out of the street: they are in a car now. */
    static void PutAway(APalmPed& Ped);

    /** Nobody else needs them meanwhile; and then they stand there, and walk on along the street. */
    static void Keep(APalmPed& Ped, bool bKeep);
    static void SetDown(APalmPed& Ped, const FVector& At, double Yaw, const FVector& Along);

    /** One who is kept goes there, at this pace; true: he is there, and stands. */
    static bool Lead(APalmPed& Ped, const FVector& To, float Pace, double Near);
    /** He stands and turns to it, and waves if he is to. */
    static void FaceTo(APalmPed& Ped, const FVector& What, bool bWave);
    /** Nothing has frightened or hurt him. */
    static bool IsCalm(const APalmPed& Ped);
    /** He has got into a car as a passenger: out of the street, and back at his place later, when nobody looks there. */
    void Seated(APalmPed& Ped);

    /** For a look at it: the nearest driver's car stands still, and he stands at the driver's door ("take"), at the other one ("other") or before it with his eyes
     *  on the driver ("gun"). "crash": he, in his car, stands so far behind it that he can run into it. */
    void Try(const FString& What);

private:
    enum class EStage : uint8 { Sits, GetsOut, Argues, Returns, GetsIn, Gone };
    struct FDriver
    {
        TWeakObjectPtr<APalmVehicle> Car;
        TWeakObjectPtr<APalmPed> Who;           // whose looks these are; once they get out, the one who stands there then
        FPalmGuest Body;
        EStage Stage = EStage::Sits;
        double Since = 0., AfraidUntil = -1., MindsAt = 0.;     // of this stage, or when a police car came to a stand; so long afraid; when the next bang counts
        double TriesUntil = 0.;                 // after a bang they try to get away by car first
        float Side = -1.f, Aimed = 0.f;         // the door they get out at; seconds with a gun pointed at them
        bool bAngry = false;                    // stays to tell him what they think of him
        bool bLaw = false;                      // an officer, also when the call is over and the car is one of the traffic: leaves it to nobody
        bool bStays = false;                    // he takes the car and there is no way out for them: gone when he bends down to get in, and not before
        FVector Stands = FVector::ZeroVector, From = FVector::ZeroVector;       // beside the car; what they run from

        // He ran into the car.
        bool bQuarrels = false, bOut = false;   // they want a word with him; the one who stands in for them is in the street, and is ours
        FVector Dent = FVector::ZeroVector;     // where it is, in the car's own frame
        FVector WasAt = FVector::ZeroVector, WasHome = FVector::ZeroVector, WasAlong = FVector::ForwardVector;      // the one who stands in for them, before
        double CrashAt = 0., StoodAt = 0., NextWord = 0.;
        double WalksUntil = 0.;                 // to his window; below zero: they are there, or stay where they are
        int32 Words = 0;
        float Health = 0.f;
        bool bGawks = false;                    // it is not his doing: they have stopped for a look at an accident, and that is a quarrel without a word
        FVector Sight = FVector::ZeroVector;    // where that is

        void Calm() { bQuarrels = bGawks = false; }
    };
    TArray<FDriver> Drivers;
    double LookAt = 0., AimAt = 0., AskedUntil = 0.;
    FString Asked;
    double QuarrelAt = 0.;          // not before then: once in a while is enough
    struct FAway { TWeakObjectPtr<APalmPed> Who; FVector At, Home, Along; double Since; };
    TArray<FAway> Away;             // who is to go home
    FVector Eye = FVector::ZeroVector, View = FVector::ForwardVector;

    void Seat(int32 Most);
    void Aim(AGulfCharacter& Hero, float Passed, double Now);
    int32 LeftBehind() const;
    bool Show(AGulfCharacter& Hero);
    bool GetOut(FDriver& Driver, float Side, const FVector& From, const TCHAR* Why);
    bool Step(FDriver& Driver, double Now);
    bool Quarrel(FDriver& Driver, double Now);
    void Release(FDriver& Driver);
    void Home(double Now);
};
