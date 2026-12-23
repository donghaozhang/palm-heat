#include "PalmRoster.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "PalmVehicle.h"

const TArray<TWeakObjectPtr<APalmVehicle>>& UPalmRoster::Cars(const UWorld* World)
{
    static const TArray<TWeakObjectPtr<APalmVehicle>> None;
    const UPalmRoster* Self = World ? World->GetSubsystem<UPalmRoster>() : nullptr;
    return Self ? Self->AllCars : None;
}

const TArray<TWeakObjectPtr<ACharacter>>& UPalmRoster::People(const UWorld* World)
{
    static const TArray<TWeakObjectPtr<ACharacter>> None;
    const UPalmRoster* Self = World ? World->GetSubsystem<UPalmRoster>() : nullptr;
    return Self ? Self->Everybody : None;
}

void UPalmRoster::Note(AActor* Made)
{
    const auto Gone = [](const auto& Entry) { return !Entry.IsValid(); };
    if (APalmVehicle* Car = Cast<APalmVehicle>(Made)) { AllCars.RemoveAll(Gone); AllCars.AddUnique(Car); }
    else if (ACharacter* Person = Cast<ACharacter>(Made)) { Everybody.RemoveAll(Gone); Everybody.AddUnique(Person); }
}

void UPalmRoster::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Listening = GetWorld()->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UPalmRoster::Note));
}

void UPalmRoster::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    for (TActorIterator<APawn> It(&World); It; ++It) Note(*It);         // those that came with the level instead of being spawned
}

void UPalmRoster::Deinitialize()
{
    GetWorld()->RemoveOnActorSpawnedHandler(Listening);
    Super::Deinitialize();
}
