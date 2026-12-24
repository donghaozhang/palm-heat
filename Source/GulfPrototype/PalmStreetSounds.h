#pragma once

#include "CoreMinimal.h"
#include "PalmSound.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmStreetSounds.generated.h"

class APalmVehicle;
class UAudioComponent;
class UPalmTone;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;

// What is heard once and then not again for a while: a horn a street away, a dog, somebody who laughs, a boat out at sea, volleyball on the sand; the thunder
// after the lightning; and what a bang does to a street, the alarms of the parked cars and the dogs.
//   palm.City.Events 0      no horns, dogs, boats and games, as before
//   palm.City.Storm 0       lightning without thunder, as before
//   palm.City.Alarms 0      a blast leaves the parked cars and the dogs cold, as before
//   palm.City.Strike 800    a thunder now, from lightning so many metres away
//   palm.City.FarSiren 0    no police car on its way to somebody else, many streets away, as before
//   palm.City.SkySound 0    the small plane with the banner and the airliners fly without a sound, as before
//   palm.City.Event horn    that one now: horn, dog, laugh, bell, bus, boat, game, alarm, siren
UCLASS()
class GULFPROTOTYPE_API UPalmStreetSounds : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float Dt) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStreetSounds, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

    void Strike(const FVector& Where, float Power);
    bool Event(const FString& What);

private:
    // Something that is heard a little later.
    struct FSoon { double Due = 0.; FName Name; FVector At = FVector::ZeroVector; float Volume = 1.f, Pitch = 1.f; UPalmSound::EReach Reach = UPalmSound::ReachNum; };
    struct FRoll { double Due = 0.; FVector Way = FVector::ForwardVector; float Far = 0.f, Power = 1.f; };
    struct FAlarm { TWeakObjectPtr<APalmVehicle> Car; TWeakObjectPtr<UAudioComponent> Voice; TWeakObjectPtr<UPalmTone> Tone; double From = 0., Until = 0.; bool bBegun = false; };

    void Listen();
    void Thunder(double Time);
    void Alarms(double Time);
    bool FarSiren();
    UAudioComponent* Hang(USoundBase* Sound, float Priority);
    void Wail(double Time);
    void Overhead(double Time);
    void Wake(const FVector& Where, double Within, int32 Most);
    void Wake(const FVector& Where, double Within, int32 Most, bool bStruck);           // struck: by another car, not by a bang
    void Bark(const FVector& Where, double Chance);
    void Chance(double Time);
    bool There(double Near, double Far, FVector& Out);
    void Soon(const TCHAR* Name, const FVector& At, float Volume, float Pitch, double In);
    void Soon(const TCHAR* Name, const FVector& At, float Volume, float Pitch, double In, UPalmSound::EReach Reach);   // carries farther than its name says
    bool Has(const TCHAR* Name) const;

    UPROPERTY() TObjectPtr<AActor> Booth;
    UPROPERTY() TObjectPtr<USoundAttenuation> Sky;          // from its side, as loud as it is told
    UPROPERTY() TObjectPtr<USoundAttenuation> Horns;        // of the alarms that are made here
    UPROPERTY() TObjectPtr<USoundConcurrency> Few;
    // What flies over the town: the part that is seen, and the voice that is heard from there.
    struct FFlies { TWeakObjectPtr<USceneComponent> Seen; TWeakObjectPtr<UAudioComponent> Voice; FVector Was = FVector::ZeroVector; double WasAt = -1., AskedAt = -10.; float Loud = 0.f; };
    FFlies Flies[2];
    double FliesAt = -10.;
    TWeakObjectPtr<UPalmTone> Made;                         // the thunder without a recording
    TWeakObjectPtr<UAudioComponent> Afar;                   // the siren many streets away
    TArray<FSoon> Later;
    TArray<FRoll> Rolls;
    FAlarm Ringing[2];
    FVector Ear = FVector::ZeroVector, Look = FVector::ForwardVector;
    double NextAt = 0., BarkedAt = -100., WokeAt = -100., MadeUntil = -1., AfarFrom = 0., AfarUntil = 0., AfarLast = -100.;
    float AfarTurn = 0.f, AfarBy = 0.f;
    float StepIn = 0.f, MadeLoud = 0.f, MadeFar = 0.f;
    uint32 Heard = 0;
    int32 Last = -1;
    bool bDevice = false;
};
