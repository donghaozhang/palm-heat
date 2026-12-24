#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmCitySound.generated.h"

class UAudioComponent;
class UPalmTone;
class USceneComponent;
class USoundAttenuation;

// What the city sounds like when nothing happens: the surf, nearer and farther and from the side where the water is, the traffic of the
// street you are in, people who are really there, gulls by day, crickets by night, the leaves of the nearest palms, rain. It is heard where
// the camera is. After a shot the living fall silent for a while. On the beach map it takes the place of the two loops of the controller.
//   palm.City.Sound 0     those two loops, as before
//   palm.City.Level       how loud all of it is, 1 is as made
//   palm.City.Lively 0    streets, people and leaves as faint as they were first, some five decibels less
//   palm.City.Rain        0 to 1 to try the rain, -1: as the weather says
//   palm.City.Recorded    0: the short loops the game always had instead of the long recordings of PalmNightSound
//   palm.City.Say 1       a line PALM_CITY every second instead of every twenty
// Recordings amb_rain, amb_rain_roof and amb_crickets are taken when they are there; without them the program makes these sounds.
UCLASS()
class GULFPROTOTYPE_API UPalmCitySound : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    /** What is heard over the streets, music, horns, dogs, has to rise with them: by palm.City.Lively. */
    static float Lift();

    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float Dt) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmCitySound, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    enum EBed { SurfA, SurfB, Traffic, Hum, Alley, Park, Crowd, Gulls, PalmA, PalmB, RainOpen, RainRoof, Bugs, Walkers, BedNum };
    struct FBed
    {
        TWeakObjectPtr<UAudioComponent> Voice;
        TWeakObjectPtr<UPalmTone> Tone;                 // instead of a recording
        TWeakObjectPtr<USceneComponent> At;
        float Now = 0.f, Want = 0.f, Slow = 1.5f;       // how loud, and in how many seconds it gets there
        float Cut = 20000.f, Shade = 0.f;
        float Gain = 1.f;                               // over the numbers above, by palm.City.Lively
        float Given = 0.f, GivenCut = 20000.f;          // what the voice was told last
        double TunedAt = 0., AskedAt = -10.;
        int32 Tree = INDEX_NONE;
        float Long = 6.f;                               // it begins somewhere in these seconds
        bool bMade = false, bRecorded = false;          // the second: with the long recording
    };

    void Run(bool bRun);
    void Make(EBed Which);
    void Tune(EBed Which, double Time);
    void Forget(EBed Which);
    void Survey();
    double ShoreAt(double Y) const;
    void Water(double Time);
    void Cars();
    void People();
    void Birds(double Time);
    void Leaves(double Time);
    void Weigh(double Time);
    void Say(double Time);

    UPROPERTY() TObjectPtr<AActor> Booth;
    UPROPERTY() TObjectPtr<USoundAttenuation> Placed;       // from its side, but as loud as it is told
    FBed Beds[BedNum];
    TArray<float> Shore;                                    // where the water begins, one row for every twenty metres
    FString Zone;
    FVector Ear = FVector::ZeroVector, Folk = FVector::ZeroVector;
    double Away = 1.e6, HushAt = -1000., BangSeen = -1.e6, StartledTill = -1., SaidAt = -1000., CarsAt = -10., FolkAt = -10.;
    float Dark = 0.f, Rain = 0.f, Calm = 1.f, Low = 1.f, Master = 0.f, Total = 0.f, Busy = 0.f;
    double Cost = 0.;
    int32 Frames = 0, Slot = 0, Around = 0, Driving = 0, SoundBefore = 1;
    bool bDevice = false, bRuns = false, bLong = false;
};
