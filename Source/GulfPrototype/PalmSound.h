#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmSound.generated.h"

class UAudioComponent;
class USceneComponent;
class USoundAttenuation;
class USoundBase;
class USoundClass;
class USoundConcurrency;
struct FPalmHeard;
struct FStreamableHandle;

// The sounds of /Game/PalmHeat/Audio that happen somewhere in the world. They come from their own side and grow fainter with the
// distance, only so many of a kind sound at once, and where a sound was recorded more than once (x, x_2, x_3...) another recording
// is taken each time. The ones the game needs often are read in the background when the level begins and stay in memory until it ends.
//   palm.Sound.Flat 1    as before: equally loud everywhere, from no side
UCLASS()
class GULFPROTOTYPE_API UPalmSound : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    // How far a sound carries: hands and steps; voices and doors; engines and tyres that go by; horns; shots and sirens; blasts. Its name says which.
    enum EReach { Near, Voice, Passing, Street, Shot, Blast, ReachNum };

    static void Play(const UObject* World, FName Name, const FVector& At, float Volume = 1.f, float Pitch = 1.f);
    static void Play(const UObject* World, FName Name, const FVector& At, float Volume, float Pitch, EReach Reach);   // carries farther than its name says
    static USoundBase* Find(const UObject* World, FName Name);          // the first recording, as a loop, for a component of your own
    static USoundBase* Take(const UObject* World, FName Name);          // one of the recordings, for something that is heard once; null: there is none
    // A sound that goes on until it is stopped, sitting on that part of an actor: silent until you tell it to play or to fade in.
    // It fades with the distance as the others do, but nobody counts these: whoever makes them keeps their number small.
    static UAudioComponent* Loop(USceneComponent* On, FName Name);

    static UPalmSound* Of(const UObject* World);
    // Somebody who listens to all that Play is asked for, before it is heard. True: he plays it himself, later, with Emit.
    TFunction<bool(const FPalmHeard&)> Before;
    // Without the listener. Fall and Few: another way to fade with the distance, and another limit, than those of its reach.
    void Emit(const FPalmHeard& What, USoundAttenuation* Fall = nullptr, USoundConcurrency* Few = nullptr);
    // Every recording belongs to what is outside; what you hear of your own car from its seat is inside. So the world can be muffled as a whole.
    static USoundClass* Outside();
    static USoundClass* Inside();
    // The sirens that were made with Loop and are still there, sounding or not.
    void Sirens(TArray<UAudioComponent*, TInlineAllocator<8>>& Out);

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FTakes { TArray<USoundBase*, TInlineAllocator<5>> Sounds; EReach Reach = Near; int32 Last = -1; bool bGun = false; };

    static EReach ReachOf(const FString& Name);
    static TArray<FSoftObjectPath> Recordings(const FString& Name);
    FTakes& Takes(FName Name);

    TMap<FName, FTakes> Known;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> Kept;                    // what Known points to
    UPROPERTY() TArray<TObjectPtr<USoundAttenuation>> Falloff;          // one per reach
    UPROPERTY() TArray<TObjectPtr<USoundConcurrency>> Limit;
    TArray<TWeakObjectPtr<UAudioComponent>> Wailing;
    TSharedPtr<FStreamableHandle> Loading;
};

// One sound that is about to be heard.
struct FPalmHeard
{
    USoundBase* Sound = nullptr;            // the recording that was chosen
    FName Name;
    FVector At = FVector::ZeroVector;
    float Volume = 1.f, Pitch = 1.f;
    UPalmSound::EReach Reach = UPalmSound::Near;
};
