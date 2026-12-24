#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSoundRoom.generated.h"

class UAudioComponent;
class UPalmTone;
class USoundAttenuation;
class USoundBase;
class USoundConcurrency;
class USoundEffectSubmixPreset;
struct FPalmHeard;

// What the place where you stand does to a sound, and what a blast does to your ears.
//   palm.Sound.Room    shots and blasts come back from the walls around you, a street rings longer than the beach, and what is far away is seen
//                      before it is heard
//   palm.Sound.Ears    after a blast close by it rings in your ears and the world is dull for some seconds
//   palm.Sound.Cabin   with the windows up the street is quieter and duller, most of all when you look out of the car
//   palm.Sound.Siren   a siren sounds higher while it comes nearer and lower when it has gone by, and is dull behind a house
//   palm.Sound.Slow    while the time runs slowly the world around is dull and deep, and clears as it comes back
//   palm.Sound.Boom    a blast has a low push under the recording, felt more than heard
//   palm.Sound.Limit   shots, blasts and thunder that fall together are held just below the loudest the device can play, or they would crackle
// Without a sound device nothing of this is made.
UCLASS()
class GULFPROTOTYPE_API UPalmSoundRoom : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static UPalmSoundRoom* Of(const UObject* World);
    /** 0 in the open, 1 with a roof over your head: that of a house or that of a car you look out of. */
    float Covered() const { return FMath::Max(InCar, bRoof ? 1.f : 0.f); }
    /** You sit in a closed car and hear with its ears: 0 to 1. */
    float InCabin() const { return Cabin; }

    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float Dt) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmSoundRoom, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    // A sound on its way: the sound itself from far away, or its echo.
    struct FLate { double Due = 0.; TWeakObjectPtr<USoundBase> Sound; FVector At; float Volume = 0.f, Pitch = 1.f; uint8 Reach = 0; bool bEcho = false; };
    struct FSiren
    {
        TWeakObjectPtr<UAudioComponent> Voice;
        FVector Was = FVector::ZeroVector, Moves = FVector::ZeroVector;
        float Base = 1.f, Clear = 1.f, Lowest = 1.f, Highest = 1.f;
        bool bHeard = false, bBehind = false, bTuned = false;
    };
    static constexpr int32 Ways = 8, MostLate = 32;

    bool Heard(const FPalmHeard& What);
    void Keep(const FLate& New);
    void Echo(const FPalmHeard& What, double Delay);
    void Probe();
    void Reverb(float Dt);
    void Muffle(float Dt);
    void Limit();
    void Boom(double Now);
    void Sirens(float Dt);

    UPROPERTY() TObjectPtr<AActor> Booth;
    UPROPERTY() TObjectPtr<UPalmTone> Ring;
    UPROPERTY() TObjectPtr<UPalmTone> Push;                                 // under a blast
    UPROPERTY() TObjectPtr<USoundAttenuation> EchoFall;
    UPROPERTY() TObjectPtr<USoundConcurrency> EchoFew;
    UPROPERTY() TObjectPtr<USoundEffectSubmixPreset> Lid;                   // over everything that is mixed
    TArray<FLate> Late;
    TArray<FSiren> Wails;
    FVector WallAt[Ways];
    float Wall[Ways];
    FVector Ear = FVector::ZeroVector, EarWas = FVector::ZeroVector, EarMoves = FVector::ZeroVector;
    float Closed = 0.f, Cabin = 0.f, InCar = 0.f, Deaf = 0.f, DeafHold = 0.f, DeafFor = 1.f;
    float Slowly = 0.f;                                     // how much the slow time is heard
    float Dull = 0.f, DullIn = 0.f;                         // how muffled the world is by it: a moment later than the ringing
    float RoomFor = 0.f, SendIn = 0.f, Sent[4] = {20000.f, 1.f, 20000.f, 1.f};
    int32 Ray = 0, Room = -1, RoomNext = -1, NextLook = 0;
    double GunEchoAt = -10., SaidAt = -10., PushAt = -1., PushUntil = -1.;
    float PushLoud = 0.f, PushFar = 0.f;
    float LookIn = 0.f;
    bool bOn = false, bRoof = false, bSkip = false, bInCarWas = false, bLid = false;
};
