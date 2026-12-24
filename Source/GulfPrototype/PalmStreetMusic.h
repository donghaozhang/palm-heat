#pragma once

#include "CoreMinimal.h"
#include "PalmTunes.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "PalmStreetMusic.generated.h"

class ACharacter;
class APalmVehicle;
class UAudioComponent;
class ULevel;
class UPalmTone;
class USceneComponent;
class USoundAttenuation;

// Music that belongs to a place: it comes out of the doors of the bars, the shops and the hotels, with the people who sit in them; the man with the
// guitar really plays; now and then a car goes by with the windows down. It goes on by the clock, so whoever comes back hears it further on.
// The doors are found by the signs of Config/DefaultPalmBeachOursSigns.ini. The two nearest sound, all others cost nothing.
//   palm.City.Music 0         none of it, as before
//   palm.City.MusicLevel      how loud it is, 1 is as made
//   palm.City.MusicLead 0     two pieces that are near are equally loud and get in each other's way, as before
//   palm.City.MusicSay 1      a line PALM_MUSIC every second instead of every twenty
UCLASS()
class GULFPROTOTYPE_API UPalmStreetMusic : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual void Tick(float Dt) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmStreetMusic, STATGROUP_Tickables); }
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FDoor
    {
        FVector At = FVector::ZeroVector;
        EPalmTune Tune = EPalmTune::Cafe;
        const TCHAR* Sign = nullptr;
    };
    // One that sounds: at a door, with the guitar, or in a car.
    struct FPlace
    {
        TWeakObjectPtr<UPalmTone> Tone;
        TWeakObjectPtr<USceneComponent> At;
        int32 Door = INDEX_NONE;
        EPalmTune Tune = EPalmTune::Cafe;
        float Now = 0.f, Want = 0.f, Shade = 0.f, Behind = 0.f, Yields = 0.f;
        bool bBehind = false;
    };
    enum EPlace { DoorA, DoorB, Strings, Passing, PlaceNum };

    void Begin();
    void Quiet();
    void ReadSigns();
    void LookForDoors(double Time);
    void Doors();
    void Player();
    void Car();
    void Choose(float Dt);
    void Guests(float Dt);
    void Voice(FPlace& Place, float Dt);
    void Say(double Time);

    UPROPERTY() TObjectPtr<AActor> Booth;
    UPROPERTY() TObjectPtr<USoundAttenuation> Placed;       // from its side, but as loud as it is told
    TArray<FDoor> Found;
    TMultiMap<FName, int32> Wanted;                         // the model of a sign, and which of ours it is
    TArray<TWeakObjectPtr<ULevel>> Unread;                  // levels nobody has looked through yet
    TSet<TObjectKey<ULevel>> Seen;
    int32 Next = 0;                                         // the actor of the first of them
    FPlace Places[PlaceNum];
    TWeakObjectPtr<UAudioComponent> Talk[2];                // the guests: in a cafe, and before a bar at night
    float TalkNow[2] = {0.f, 0.f}, TalkGiven[2] = {0.f, 0.f};
    double TalkAsked[2] = {-10., -10.};
    TWeakObjectPtr<ACharacter> Man;
    TWeakObjectPtr<APalmVehicle> Drives;
    FVector Ear = FVector::ZeroVector;
    double Began = -1., LevelsAt = -10., SaidAt = -1000., ManAt = -10., CarAt = -10., CarNotBefore = 0., Cost = 0.;
    float Dark = 0.f, StepIn = 0.f;
    int32 Frames = 0, Slot = 0, LookNext = 0, TalkDoor = INDEX_NONE, Leads = INDEX_NONE;
    bool bDevice = false, bRuns = false, bRead = false, bTalkMade = false;
};
