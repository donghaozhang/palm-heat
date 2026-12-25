#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmMap.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"
#include "UObject/UObjectGlobals.h"

// The engine looks through all the objects of the game once a minute for those nobody needs any more, and in a city of this size one frame waits for it.
// This only chooses the moment: while the picture is black, paused or stands still it is done early, and in a chase it is put off for a while.

namespace
{
TAutoConsoleVariable<int32> CVarTidy(TEXT("palm.Tidy"), 1, TEXT("1 = memory is cleaned up while nothing moves in the picture, and not in a chase. 0 = once a minute, whatever happens, as the engine does it."));
TAutoConsoleVariable<float> CVarTidyLeast(TEXT("palm.Tidy.Least"), 12.f, TEXT("How many milliseconds the last clean-up has to have taken for its moment to be chosen."));
TAutoConsoleVariable<int32> CVarTidyChecks(TEXT("palm.Tidy.Checks"), 0, TEXT("1 = before every clean-up the engine also checks its own books, as it does in every program that is not the finished one; the picture waits for that too. 0 = it only cleans up, as in the finished program."));
// A walk down the street was swept once a minute, one frame of double length each time. He stops often enough on a walk, and a frame is missed less then.
TAutoConsoleVariable<float> CVarTidyPace(TEXT("palm.Tidy.Pace"), 100.f, TEXT("From how many centimetres a second on he counts as busy, so that the clean-up waits for him to stop, four minutes at most. 700 = only when he runs or drives, as before."));

constexpr double EarlyFrom = 30.;           // seconds since the last one: from then on a good moment is taken
constexpr double HeldFrom = 45.;            // from then on the engine might begin on its own, once in 61 s
constexpr double HeldTo = 240.;             // it is never put off for longer
constexpr double StillFor = 2.5;            // seconds neither he nor the camera has moved
constexpr uint64 LeastFree = 4ull << 30;    // bytes; with less than this nothing is put off

double SweptAt = 0., BeganAt = 0., MovedAt = 0.;
float TookMs = 0.f;
bool bHeld = false;
int32 Checks = -1, OwnChecks = 0;           // what was asked for last, and what the engine began with
FVector StoodAt = FVector::ZeroVector;
FRotator LookedTo = FRotator::ZeroRotator;

UWorld* GameWorld()
{
    if (GEngine)
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->HasBegunPlay()) return Context.World();
    return nullptr;
}

const TCHAR* GoodMoment(const UWorld& World, const APalmController* Controller, double Now)
{
    if (UPalmMapStage::Cover(&World) >= 1.f) return TEXT("covered");
    if (!Controller) return nullptr;
    // The menu has to be there already: it should not come late.
    if (Now - MovedAt < .75) return nullptr;
    if (World.IsPaused()) return TEXT("paused");
    return Now - MovedAt > StillFor && PalmCity::QuietFor(&World) > 15. ? TEXT("still") : nullptr;
}

bool IsBusy(const UWorld& World, const APalmController* Controller)
{
    const APawn* const Pawn = Controller ? Controller->GetPawn() : nullptr;
    const AGulfCharacter* const Hero = Controller ? Controller->GetHero() : nullptr;
    return PalmCity::QuietFor(&World) < 15. || PalmCity::Now(&World).bFilmed || (Hero && Hero->GetWantedLevel() > 0) || (Pawn && Pawn->GetVelocity().SizeSquared() > FMath::Square(CVarTidyPace.GetValueOnGameThread()));
}

void FollowChecks()
{
    const int32 Want = CVarTidyChecks.GetValueOnGameThread() ? 1 : 0;
    if (Want == Checks) return;
    static IConsoleVariable* const Var = IConsoleManager::Get().FindConsoleVariable(TEXT("gc.VerifyAssumptions"));
    if (!Var) return;
    if (Checks < 0) OwnChecks = Var->GetInt();
    Checks = Want;
    // Weaker than what somebody types into the console: that stays as it is.
    Var->Set(Want ? OwnChecks : 0, ECVF_SetByGameSetting);
    UE_LOG(LogTemp, Display, TEXT("PALM_TIDY checks=%d engine_had=%d now=%d"), Want, OwnChecks, Var->GetInt());
}

bool Look(float)
{
    FollowChecks();
    const double Now = FPlatformTime::Seconds();
    UWorld* const World = GameWorld();
    if (!World || !CVarTidy.GetValueOnGameThread() || FApp::UseFixedTimeStep())
    {
        SweptAt = MovedAt = 0.;
        return true;
    }
    if (SweptAt <= 0.) SweptAt = MovedAt = Now;
    const APalmController* const Controller = Cast<APalmController>(World->GetFirstPlayerController());
    if (Controller)
    {
        const APawn* const Pawn = Controller->GetPawn();
        const FVector At = Pawn ? Pawn->GetActorLocation() : StoodAt;
        const FRotator To = Controller->GetControlRotation();
        if (!World->IsPaused() && (!At.Equals(StoodAt, 5.) || !To.Equals(LookedTo, .2))) MovedAt = Now;
        StoodAt = At;
        LookedTo = To;
    }
    if (TookMs < CVarTidyLeast.GetValueOnGameThread()) return true;
    const double Since = Now - SweptAt;
    if (Since >= EarlyFrom && MovedAt > SweptAt)            // once for every time he stands still
        if (const TCHAR* const Why = GoodMoment(*World, Controller, Now))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_TIDY sweeps why=%s since_s=%.0f last_ms=%.1f held=%d"), Why, Since, TookMs, bHeld ? 1 : 0);
            SweptAt = Now;                  // asked for once, also if the engine takes some frames to begin
            GEngine->ForceGarbageCollection(false);
            return true;
        }
    if (Since < HeldFrom || Since > HeldTo || !IsBusy(*World, Controller)) return true;
    if (FPlatformMemory::GetStats().AvailablePhysical < LeastFree) return true;
    GEngine->SetTimeUntilNextGarbageCollection(8.f);
    bHeld = true;
    return true;
}

void Begins()
{
    if (IsInGameThread()) BeganAt = FPlatformTime::Seconds();
}

void Ends()
{
    if (BeganAt <= 0. || !IsInGameThread()) return;
    const double Now = FPlatformTime::Seconds();
    if (GameWorld())                        // the ones between two maps say nothing about those in the game
    {
        TookMs = float((Now - BeganAt) * 1000.);
        if (bHeld) UE_LOG(LogTemp, Display, TEXT("PALM_TIDY swept ms=%.1f since_s=%.0f after holding it back"), TookMs, Now - SweptAt);
        SweptAt = Now;
        bHeld = false;
    }
    BeganAt = 0.;
}

FDelayedAutoRegisterHelper GPalmTidyStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (!IsRunningGame() || !FApp::CanEverRender()) return;
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Look), .25f);
    FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddStatic(&Begins);
    FCoreUObjectDelegates::GetPostGarbageCollect().AddStatic(&Ends);
});
}
