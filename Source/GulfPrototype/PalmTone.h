#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include <atomic>
#include "PalmTone.generated.h"

class USoundAttenuation;

// Sounds for which there is no recording; the program makes them itself.
//   Ring       the ringing in the ears after a blast close by
//   Crickets   three of them, by night, in the bushes
//   Rain       wide and in both ears; Shade 0 is rain in the open, 1 is rain that drums on a roof over your head
enum class EPalmTone : uint8 { Ring, Crickets, Rain };

// What the game tells the voice, which is mixed by another thread. Both hold it, so neither has to wait for the other.
struct FPalmToneDials
{
    std::atomic<float> Level{0.f}, Shade{0.f};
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

protected:
    virtual bool Init(int32& SampleRate) override;
    virtual ISoundGeneratorPtr CreateSoundGenerator(const FSoundGeneratorInitParams& Params) override;

private:
    EPalmTone Kind = EPalmTone::Ring;
    TSharedPtr<FPalmToneDials, ESPMode::ThreadSafe> Dials;
    double HeardAt = -10., TriedAt = -10.;
};
