#pragma once

#include "GameFramework/PlayerController.h"
#include "PalmSceneLighting.h"
#include "PalmController.generated.h"

class AGulfCharacter;
class APalmVehicle;
class UAudioComponent;
class USoundBase;
bool PalmTesterKey(const FInputKeyEventArgs& Params, const APawn* Pawn);
enum class EPalmScreen : uint8 { Title, Playing, Pause, Controls, Settings, Map };

UCLASS()
class GULFPROTOTYPE_API APalmController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaTime) override;
    virtual void Tick(float DeltaSeconds) override;
    // Everything that looks at a key gets it through here, so one test is enough to keep the keys that only compare versions of the
    // game from the player. -PalmDevKeys lets them through.
    using Super::InputKey;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override { return !PalmTesterKey(Params, GetPawn()) && Super::InputKey(Params); }
    EPalmScreen GetScreen() const { return Screen; }
    AGulfCharacter* GetHero() const;
    FString District() const;
    FString Street() const;
    int32 GetLightPhase() const { return LightPhase; }
    int32 GetMenuRow() const { return MenuRow; }
    int32 GetAmbiencePercent() const { return AmbiencePercent; }
    bool ShowsOverlay() const { return bOverlay; }
    static float Coast(float North);
private:
    EPalmScreen Screen = EPalmScreen::Title;
    UPROPERTY() TObjectPtr<UAudioComponent> Ambience;
    UPROPERTY() TObjectPtr<UAudioComponent> AmbienceBefore;     // still dies away while the next one comes up
    UPROPERTY() TObjectPtr<UAudioComponent> Air;                // quieter, over the first: gulls, people, wind
    UPROPERTY() TObjectPtr<UAudioComponent> AirBefore;
    UPROPERTY() TMap<FName,TObjectPtr<USoundBase>> Sounds;
    FName AmbientName, AirName;
    int32 LightPhase = 1;
    FPalmSceneLighting SceneLighting;
    int32 MenuRow = 0;
    int32 AmbiencePercent = 100;
    bool bOverlay = true;
    bool bHadFocus = false;
    float AudioClock = 0.f, WalkClock = 0.f;
    void StartPlay();
    void MenuUp();
    void MenuDown();
    void MenuLeft();
    void MenuRight();
    void AdjustSetting(int32 Direction);
    void ToggleOverlay();
    void NextMotionPlan();
    void ToggleMotionLeads();
    void ToggleBoardWalk();
    void CenterView();
    void TogglePause();
    void ToggleMap();
    void NextLight();
    void ApplyLight();
    void SetScreen(EPalmScreen Next);
    USoundBase* Sound(FName Name);
    void UpdateAudio(float Seconds);
    void SetLoop(TObjectPtr<UAudioComponent>& Channel, TObjectPtr<UAudioComponent>& Before, FName& Previous, FName Desired, float Volume);
};
