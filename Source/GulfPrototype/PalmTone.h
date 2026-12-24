#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include <atomic>
#include "PalmTone.generated.h"

class USoundAttenuation;
struct FPalmReel;

// Sounds for which there is no recording; the program makes them itself.
//   Ring       the ringing in the ears after a blast close by
//   Crickets   three of them, by night, in the bushes
//   Rain       wide and in both ears; Shade 0 is rain in the open, 1 is rain that drums on a roof over your head
//   Music      a piece of PalmTunes, round and round; Shade 0 is before the loudspeaker, 1 is from behind a wall or out of a closed car
//   Thunder    silent until Strike; Shade 0 is right overhead, 1 is far away
//   Alarm      of a parked car: the horn, on and off
//   Boom       silent until Strike: what a blast does to the chest, under the recording of it; Shade 0 is close by, 1 is some streets away
enum class EPalmTone : uint8 { Ring, Crickets, Rain, Music, Thunder, Alarm, Boom };

// What the game tells the voice, which is mixed by another thread. Both hold it, so neither has to wait for the other.
struct FPalmToneDials
{
    std::atomic<float> Level{0.f}, Shade{0.f};
    std::atomic<float> From{0.f};                       // where the piece goes on, in seconds, when the voice begins
    std::atomic<int32> Strikes{0};                      // one more: one more thunder
    TSharedPtr<const FPalmReel, ESPMode::ThreadSafe> Reel;      // set before the voice begins and never after
};

UCLASS()
class GULFPROTOTYPE_API UPalmTone : public USynthComponent
{
    GENERATED_BODY()
public:
    UPalmTone(const FObjectInitializer& Initializer);

    /** Silent until Set. Without a sound device there is none. Fall: how it fades and from where it comes; null: equally in both ears. */
    static UPalmTone* Make(USceneComponent* On, EPalmTone Kind, USoundAttenuation* Fall, USoundClass* Class);

    /** As often as you like. A second after the last level above 0 the voice is given back, there are only so many. */
    void Set(float Level, float Shade = 0.f);

    /** The piece this one plays from now on. False: he still plays another; turn it down first and ask again. */
    bool Load(const TSharedPtr<const FPalmReel, ESPMode::ThreadSafe>& Reel);
    void Strike();

protected:
    virtual bool Init(int32& SampleRate) override;
    virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
    EPalmTone Kind = EPalmTone::Ring;
    TSharedPtr<FPalmToneDials, ESPMode::ThreadSafe> Dials;
    double HeardAt = -10., TriedAt = -10.;
};
