#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PalmPopulation.generated.h"

class AGulfCharacter;
class APalmPed; enum class EPalmRole : uint8;
struct FStreamableHandle;

UCLASS(Config=PalmPeople)
class GULFPROTOTYPE_API UPalmPeopleSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) int32 Enabled = 0;
    UPROPERTY(Config) int32 Ring = 28;
    UPROPERTY(Config) int32 Count = 88;
    UPROPERTY(Config) int32 Double = 0;
    UPROPERTY(Config) float Budget = 0.f;
    UPROPERTY(Config) float SeenFrom = 0.f;
    UPROPERTY(Config) int32 Room = 2;
    UPROPERTY(Config) int32 Twins = 1;
    UPROPERTY(Config) float StartClear = 0.f;
    UPROPERTY(Config) int32 StartFront = 1;
    UPROPERTY(Config) int32 NoHeroLook = 0;
    UPROPERTY(Config) int32 NoRoadWay = 0;
    UPROPERTY(Config) int32 Car = 1;
    UPROPERTY(Config) int32 Sight = 0;
    UPROPERTY(Config) int32 LaneEnd = 0;
};

UCLASS()
class GULFPROTOTYPE_API APalmPopulation : public AActor
{
    GENERATED_BODY()
public:
    APalmPopulation();
    static APalmPopulation* SpawnPopulation(UWorld* World);
    static APalmPopulation* Find(UWorld* World);
    UFUNCTION(BlueprintPure) int32 GetPedCount() const { return People.Num(); }
    APalmPed* Closest(const FVector& Location, float Radius) const;
    /** One more, who stands there: UPalmLife wants guests for the cafés. His looks must be in memory already, or he is not made. */
    APalmPed* Invite(int32 Preset, EPalmRole Role, const FVector& Place, const FVector& Way);
    void BroadcastAlarm(const FVector& Location);
    bool MayShout();                            // one officer at a time, and then a while nobody
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    UFUNCTION(BlueprintPure) FString GetPeopleState() const;
    UFUNCTION(BlueprintPure) FString GetPeopleRows() const;
private:
    UPROPERTY() TArray<TObjectPtr<APalmPed>> People;
    TWeakObjectPtr<AGulfCharacter> Hero;
    TSharedPtr<FStreamableHandle> PendingAppearance;
    float SpawnClock = 0.f;
    int32 NextIndex = 0;
    double NextScream = 0., NextPanic = 0., NextShout = 0.;
    bool bPickupsReady = false;
    void SpawnOne();
    void SpawnTick(float DeltaSeconds);
    void SpawnExtra();
    float ExtraClock = 0.f;
    int32 ExtraMade = 0;
    int32 LooksChanged = 0;
    int32 WaysMoved = 0, WaysKept = 0;
    void PlacePickups();
};
