#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmRoster.generated.h"

class ACharacter;
class APalmVehicle;

// Every vehicle and everybody on foot of a world, in the order they were made. An actor iterator goes through all the tens of thousands of
// things of the city for each question (in the editor's program), and traffic, police and sounds ask dozens of times a frame.
// The pointers are weak: the entry of somebody who is gone is empty. Do not make cars or people while you walk through a list.
UCLASS()
class GULFPROTOTYPE_API UPalmRoster : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    static const TArray<TWeakObjectPtr<APalmVehicle>>& Cars(const UWorld* World);
    static const TArray<TWeakObjectPtr<ACharacter>>& People(const UWorld* World);

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void OnWorldBeginPlay(UWorld& World) override;
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    void Note(AActor* Made);

    TArray<TWeakObjectPtr<APalmVehicle>> AllCars;
    TArray<TWeakObjectPtr<ACharacter>> Everybody;
    FDelegateHandle Listening;
};
