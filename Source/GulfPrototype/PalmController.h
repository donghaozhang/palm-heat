#pragma once

#include "GameFramework/PlayerController.h"
#include "PalmSceneLighting.h"
#include "PalmPad.h"
#include "PalmPlaces.h"
#include "PalmController.generated.h"
namespace PalmMapBeachMM { struct FGuidance; }
class AGulfCharacter;
struct FPalmCoastMission;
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
    virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents) override;
    // Everything that looks at a key gets it through here, so one test is enough to keep the keys that only compare versions of the
    // game from the player. -PalmDevKeys lets them through.
    using Super::InputKey;
    virtual bool InputKey(const FInputKeyEventArgs& Params) override
    {
        // The second half of a double click must not reach what the first half opened: another row of a menu, or the trigger.
        const bool bLateClick = Screen!=EPalmScreen::Map && Params.Key==EKeys::LeftMouseButton && Params.Event!=IE_Released && FPlatformTime::Seconds()-ScreenAt<.3;
        if (bLateClick || PalmTesterKey(Params, GetPawn())) return false;
        if (HandleNavigation(Params) || HandlePad(Params)) return true;
        if (Params.Event==IE_Pressed) NoteKey(Params.Key);
        return Super::InputKey(Params);
    }
    EPalmScreen GetScreen() const { return Screen; }
    bool UsesPad() const { return Pad.bActive; }
    bool ReadTrip(PalmMapBeachMM::FGuidance& Out, bool Chinese) const;
    void ForgetTrip();
    const TArray<PalmPlaces::FPlace>& MapPlaces() const { return Places; }
    int32 MapSelection() const { return PlaceIndex; }
    FVector2D MapCursor() const { return CursorUV; }
    bool CursorVisible() const { return bMapPoint; }
    bool MapRejected() const { return FPlatformTime::Seconds()<RejectUntil; }
    AGulfCharacter* GetHero() const;
    const FPalmCoastMission* GetCoastRun() const { return CoastRun.Get(); }
    FString District() const;
    FString Street() const;
    int32 GetLightPhase() const { return LightPhase; }
    void StepLight(int32 Direction);
    int32 GetMenuRow() const { return MenuRow; }

    /** The menu pages: the HUD draws their rows here, and the mouse looks for them here. */
    static float MenuScale(float W, float H) { return FMath::Clamp(FMath::Min(W/1400.f,H/850.f),.55f,1.55f); }
    static float MenuRowStep(EPalmScreen Page) { return Page==EPalmScreen::Settings ? 35.f : 54.f; }
    static float MenuRowY(EPalmScreen Page, int32 Row, float H, float S) { return H*.23f+(120+Row*MenuRowStep(Page))*S; }
    static constexpr float MenuValue = 290.f;       // the middle of a setting's value, counted from the left edge of the rows
    static constexpr float MenuWidth = 430.f;       // and where a row ends
    static int32 MenuRows(EPalmScreen Page);
    bool PointsAtBack() const { return bOnBack; }
    bool AsksToQuit() const { return FPlatformTime::Seconds()-QuitAskedAt<3.; }
    bool ShowsOverlay() const { return bOverlay; }
    static float Coast(float North);
private:
    FPalmPadState Pad;
    bool HandlePad(const FInputKeyEventArgs& Params);
    void TickPad(float Dt);
    void ReleasePad();

    TSharedPtr<struct FPalmNavigation> Trip;
    FVector2D CursorUV = FVector2D(.5,.5), MapStick = FVector2D::ZeroVector;
    bool bMapPoint = false;
    double RejectUntil = 0.;
    void OpenNavigator();
    void TickNavigation(float Dt);
    bool HandleNavigation(const FInputKeyEventArgs& Params);
    bool PointWithMouse(bool Click);
    TArray<PalmPlaces::FPlace> Places;
    TArray<FString> Favourites;
    bool bReadFavourites=false;
    int32 PlaceIndex=INDEX_NONE;
    void FocusPlace(int32 Index);
    void SavePlace();
    void ConfirmDestination(bool bAssist=false);
    TSharedPtr<FPalmCoastMission> CoastRun;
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
    double ScreenAt = -100.;
    bool bOnBack = false;
    double QuitAskedAt = -100.;
    FVector2D MouseWas = FVector2D(-1., -1.);
    bool bOverlay = true;
    bool bHadFocus = false;
    float AudioClock = 0.f, WalkClock = 0.f;
    void StartPlay();
    void MenuUp();
    void MenuDown();
    void MoveRow(int32 Step);
    void MenuLeft();
    void MenuRight();
    void MenuClick();
    int32 RowUnderMouse(int32& Side) const;
    void AdjustSetting(int32 Direction);
    void ToggleOverlay();
    void NextMotionPlan();
    void ToggleMotionLeads();
    void ToggleBoardWalk();
    void CenterView();
    void KeepFilm();
    void ToggleAuto();
    void NoteKey(const FKey& Key);
    void TogglePause();
    void ToggleMap();
    void NextLight();
    void ApplyLight();
    void SetScreen(EPalmScreen Next);
    USoundBase* Sound(FName Name);
    void UpdateAudio(float Seconds);
    void SetLoop(TObjectPtr<UAudioComponent>& Channel, TObjectPtr<UAudioComponent>& Before, FName& Previous, FName Desired, float Volume);
};
