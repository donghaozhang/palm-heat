#include "PalmTwin.h"
#include "PalmCarRig.h"
#include "PalmDirector.h"
#include "PalmMap.h"
#include "PalmShots.h"
#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmTwin, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarTwin(TEXT("palm.Twin"), 0, TEXT("1 = one moment twice in one window: left the player's own view, right the film camera's. For a window of 3840x1080 or 2560x720. palm.Twin.Cut name asks for a picture on the right. 0 = one picture, as ever."));

// The ways in which the engine may lay out one player or two. All of them become side by side, so it does not matter what its settings say.
constexpr ESplitScreenType::Type Ways[] = { ESplitScreenType::None, ESplitScreenType::TwoPlayer_Horizontal, ESplitScreenType::TwoPlayer_Vertical };
}

// The engine's own would give him a figure that flies about and is in the way.
void APalmTwinEye::ReceivedPlayer()
{
    if (Player) Player->ReceivedPlayerController(this);
}

void APalmTwinEye::GetAudioListenerPosition(FVector& OutLocation, FVector& OutFrontDir, FVector& OutRightDir) const
{
    const APlayerController* const First = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (First && First != this) First->GetAudioListenerPosition(OutLocation, OutFrontDir, OutRightDir);
    else Super::GetAudioListenerPosition(OutLocation, OutFrontDir, OutRightDir);
}

// Who stands right before this lens is left out of the picture, as he is out of the player's.
void APalmTwinEye::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    APlayerController* const First = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (First && First != this) First->UpdateHiddenComponents(ViewLocation, HiddenComponents);
}

APlayerController* UPalmTwin::Eye(const UWorld* World)
{
    const UPalmTwin* const Self = World ? World->GetSubsystem<UPalmTwin>() : nullptr;
    return Self ? Self->Looks.Get() : nullptr;
}

void UPalmTwin::Split(bool bOn)
{
    UGameViewportClient* const Window = GetWorld()->GetGameViewport();
    if (!Window) return;
    Was.SetNum(UE_ARRAY_COUNT(Ways));
    for (int32 I = 0; I < UE_ARRAY_COUNT(Ways); ++I)
    {
        if (!Window->SplitscreenInfo.IsValidIndex(Ways[I])) continue;
        TArray<FPerPlayerSplitscreenData>& Its = Window->SplitscreenInfo[Ways[I]].PlayerData;
        if (!bOn) { if (Was[I].Num()) Its = Was[I]; Was[I].Reset(); continue; }
        Was[I] = Its;
        Its.Reset();
        Its.Add(FPerPlayerSplitscreenData(.5f, 1.f, 0.f, 0.f));
        Its.Add(FPerPlayerSplitscreenData(.5f, 1.f, .5f, 0.f));
    }
    if (!GetWorld()->bIsTearingDown) Window->LayoutPlayers();
}

bool UPalmTwin::Begin()
{
    UWorld& World = *GetWorld();
    UGameInstance* const Game = World.GetGameInstance();
    UGameViewportClient* const Window = World.GetGameViewport();
    APlayerController* const First = World.GetFirstPlayerController();
    if (!Game || !Window || !First || !First->GetPawn() || Game->GetNumLocalPlayers() != 1) return false;
    FString Wrong;
    ULocalPlayer* const One = Game->CreateLocalPlayer(1, Wrong, false);     // without a controller: the game would log him in and make him a hero of his own
    if (!One)
    {
        UE_LOG(LogPalmTwin, Warning, TEXT("PALM_TWIN no second player: %s"), *Wrong);
        return false;
    }
    FActorSpawnParameters How;
    How.ObjectFlags |= RF_Transient;
    How.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APalmTwinEye* const Its = World.SpawnActor<APalmTwinEye>(First->GetPawn()->GetActorLocation(), First->GetControlRotation(), How);
    if (!Its)
    {
        Game->RemoveLocalPlayer(One);
        return false;
    }
    Its->SetPlayer(One);
    Second = One;
    Looks = Its;
    Split(true);
    Began = GFrameCounter;
    FVector2D Size(0., 0.);
    Window->GetViewportSize(Size);
    UE_LOG(LogPalmTwin, Display, TEXT("PALM_TWIN on window=%.0fx%.0f each=%.0fx%.0f first=%s players=%d%s"), Size.X, Size.Y, Size.X * .5, Size.Y, *GetNameSafe(World.GetFirstPlayerController()), Game->GetNumLocalPlayers(),
        Size.X < Size.Y * 2.6 ? TEXT(" narrow: 3840x1080 or 2560x720 is meant") : TEXT(""));
    return true;
}

void UPalmTwin::End(const TCHAR* Why)
{
    UGameInstance* const Game = GetWorld()->GetGameInstance();
    ULocalPlayer* const One = Second.Get();
    Looks = nullptr;
    Second = nullptr;
    if (Game && One && Game->GetLocalPlayers().Contains(One)) Game->RemoveLocalPlayer(One);
    Split(false);
    // The engine takes no ear away again. His would stay where it was last, and what goes on there would be heard from anywhere: it goes where it is never the nearest.
    if (UWorld* const World = GetWorld(); !World->bIsTearingDown)
        if (FAudioDeviceHandle Sound = World->GetAudioDevice()) Sound->SetListener(World, 1, FTransform(FVector(0., 0., -1.e8)), 0.f);
    UE_LOG(LogPalmTwin, Display, TEXT("PALM_TWIN off why=%s frames=%llu"), Why, GFrameCounter - Began);
}

void UPalmTwin::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const UWorld* const World = GetWorld();
    const bool bWants = CVarTwin.GetValueOnGameThread() != 0;
    if (!Second.IsValid())
    {
        const double Now = FPlatformTime::Seconds();
        if (!bWants || Now < Again || UPalmMapStage::Cover(World) > 0.f) return;
        Again = Now + 1.;
        Begin();
        return;
    }
    if (!bWants || !Looks.IsValid()) return End(bWants ? TEXT("gone") : TEXT("asked"));
    if (const double Now = World->GetTimeSeconds(); Now < ToldAt || Now > ToldAt + 5.)
    {
        ToldAt = Now;
        const APlayerController* const First = World->GetFirstPlayerController();
        const auto At = [](const APlayerController* PC) { return PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector::ZeroVector; };
        UE_LOG(LogPalmTwin, Display, TEXT("PALM_TWIN runs own=%s film=%s apart_m=%.1f fov=%.0f/%.0f"), *GetNameSafe(First ? First->GetViewTarget() : nullptr), *GetNameSafe(Looks->GetViewTarget()),
            FVector::Dist(At(First), At(Looks.Get())) * .01, First && First->PlayerCameraManager ? First->PlayerCameraManager->GetFOVAngle() : 0.f, Looks->PlayerCameraManager ? Looks->PlayerCameraManager->GetFOVAngle() : 0.f);
    }
}

// The next world must not find him: it would make him a hero.
void UPalmTwin::Deinitialize()
{
    if (Second.IsValid()) End(TEXT("world"));
    Super::Deinitialize();
}

static FAutoConsoleCommandWithWorldAndArgs GPalmTwinCut(TEXT("palm.Twin.Cut"),
    TEXT("palm.Twin.Cut low|tail|side|front|pass|kerb|tele|nose|crane|shoulder|push|orbit|drone|mount|wide|trail|door [seconds] [left|right]: this picture of him on the right half, then the director goes on by itself"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        using PalmShots::EKind;
        static constexpr EKind Kinds[] = {EKind::Count, EKind::Low, EKind::Trail, EKind::Side, EKind::Nose, EKind::Tele};
        static_assert(UE_ARRAY_COUNT(Kinds) == int32(PalmCarRig::EMove::Count));
        EKind Kind = A.Num() ? PalmShots::Named(A[0]) : EKind::Count;
        if (Kind == EKind::Count && A.Num()) Kind = Kinds[int32(PalmCarRig::Named(A[0]))];
        float Seconds = 0.f;
        double Side = 0.;
        for (int32 I = 1; I < A.Num(); ++I)
        {
            if (A[I].IsNumeric()) Seconds = FMath::Clamp(FCString::Atof(*A[I]), .5f, 120.f);
            else if (A[I] == TEXT("left") || A[I] == TEXT("right")) Side = A[I] == TEXT("right") ? 1. : -1.;
        }
        UPalmDirector* const Films = UPalmDirector::Of(World);
        const bool bDone = UPalmTwin::Eye(World) && Films && Kind != EKind::Count && Films->Try(Kind, TEXT("hero"), Seconds, Side);
        UE_LOG(LogPalmTwin, Display, TEXT("PALM_TWIN cut %s %s"), A.Num() ? *A[0] : TEXT("-"), bDone ? TEXT("asked") : TEXT("not understood, or palm.Twin is 0"));
    }));
