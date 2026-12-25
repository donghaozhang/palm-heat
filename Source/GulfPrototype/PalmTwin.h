#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "Subsystems/WorldSubsystem.h"
#include "PalmTwin.generated.h"

class ULocalPlayer;

/** Whoever looks at the right half of palm.Twin. He has no keys, no figure and no score, and he hears what the player hears. */
UCLASS(NotPlaceable, NotBlueprintable, Transient)
class APalmTwinEye : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void InitPlayerState() override {}
    virtual void ReceivedPlayer() override;
    virtual void AddCheats(bool bForce = false) override {}
    virtual void PlayerTick(float DeltaTime) override {}
    virtual void GetAudioListenerPosition(FVector& OutLocation, FVector& OutFrontDir, FVector& OutRightDir) const override;
    virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
};

// One moment, twice in one window: on the left the player's own view with all that is drawn on it, on the right the film camera's, which the director leads while the
// player plays on. A second player of the engine looks at the right half. He never logs in to the game, so the first controller, the pawn, the city around it and
// every rule that asks for the player are what they are without him. For a window twice as wide as a picture: 3840x1080 or 2560x720.
UCLASS()
class GULFPROTOTYPE_API UPalmTwin : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }
    virtual void Tick(float DeltaTime) override;
    virtual void Deinitialize() override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmTwin, STATGROUP_Tickables); }

    /** The controller of the right half; null while there is one picture. */
    static APlayerController* Eye(const UWorld* World);

private:
    TWeakObjectPtr<ULocalPlayer> Second;
    TWeakObjectPtr<APalmTwinEye> Looks;
    TArray<TArray<FPerPlayerSplitscreenData>> Was;      // how the engine lays its players out without this
    double Again = 0., ToldAt = 0.;
    uint64 Began = 0;

    bool Begin();
    void End(const TCHAR* Why);
    void Split(bool bOn);
};
