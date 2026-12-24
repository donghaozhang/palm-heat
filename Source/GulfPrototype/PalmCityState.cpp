#include "PalmCityState.h"
#include "PalmMapBeachLook.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"

namespace
{
FPalmCityState State;
TWeakObjectPtr<const UWorld> StateOf;
PalmCity::FCost Done[16];
int32 DoneAt = 0;

const UWorld* WorldOf(const UObject* Context)
{
    return GEngine && Context ? GEngine->GetWorldFromContextObject(Context, EGetWorldErrorMode::ReturnNull) : nullptr;
}

const TCHAR* KindName(EPalmEvent Kind)
{
    static const TCHAR* const Names[] = {TEXT("shot"), TEXT("blast"), TEXT("crash"), TEXT("down"), TEXT("collapse"), TEXT("thrown"), TEXT("lightning")};
    static_assert(UE_ARRAY_COUNT(Names) == int32(EPalmEvent::Lightning) + 1);
    return Names[int32(Kind)];
}
}

FPalmCityState& PalmCity::Write(const UObject* Context)
{
    checkSlow(IsInGameThread());
    const UWorld* const World = WorldOf(Context);
    if (!World || !World->IsGameWorld())
    {
        static FPalmCityState Nobody;       // what is written here is read by none
        Nobody = FPalmCityState();
        return Nobody;
    }
    if (StateOf.Get() != World)
    {
        // The serials go on, so that a Seen from the world before stays right; the frames are the machine's and not the world's.
        FPalmCityState Fresh;
        Fresh.Last = State.Last;
        Fresh.Late = State.Late;
        Fresh.Tier = State.Tier;
        State = Fresh;
        StateOf = World;
    }
    return State;
}

const FPalmCityState& PalmCity::Now(const UObject* Context)
{
    return Write(Context);
}

float PalmCity::Dark(const UObject* Context)
{
    const FPalmCityState& S = Now(Context);
    return S.bWeather ? S.Darkness : FPalmBeachLook::IsReferenceNight(WorldOf(Context)) ? 1.f : 0.f;
}

bool PalmCity::IsNight(const UObject* Context)
{
    return Dark(Context) > .5f;
}

double PalmCity::Clock(const UObject* Context)
{
    const UWorld* const World = WorldOf(Context);
    return World ? World->GetTimeSeconds() : 0.;
}

double PalmCity::QuietFor(const UObject* Context)
{
    return Clock(Context) - Now(Context).BangAt;
}

void PalmCity::Happened(const UObject* Context, EPalmEvent Kind, const FVector& Where, float Power, AActor* Who)
{
    FPalmCityState& S = Write(Context);
    FPalmEvent& Event = S.Events[++S.Last % FPalmCityState::Kept];
    Event.Serial = S.Last;
    Event.Kind = Kind;
    Event.Where = Where;
    Event.At = Clock(Context);
    Event.Power = Power;
    Event.Who = Who;
    if (Kind == EPalmEvent::Shot || Kind == EPalmEvent::Blast || Kind == EPalmEvent::Collapse)
    {
        S.BangWhere = Where;
        S.BangAt = Event.At;
    }
}

void PalmCity::Did(const TCHAR* Name, int32 Count)
{
    checkSlow(IsInGameThread());
    for (FCost& Each : Done) if (Each.Name == Name && Each.Frame == GFrameCounter) { Each.Count += Count; return; }
    Done[DoneAt] = {Name, Count, GFrameCounter};
    DoneAt = (DoneAt + 1) % UE_ARRAY_COUNT(Done);
}

TConstArrayView<PalmCity::FCost> PalmCity::Costs()
{
    return Done;
}

static FAutoConsoleCommandWithWorldAndArgs GPalmCityStateCommand(TEXT("palm.City.State"),
    TEXT("Writes one line to the log: what the parts of the city tell each other now (sky, camera, frames, the last event)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        const FPalmCityState& S = PalmCity::Now(World);
        const FPalmEvent& Newest = S.Events[S.Last % FPalmCityState::Kept];
        UE_LOG(LogTemp, Display, TEXT("PALM_CITYSTATE weather=%d hour=%.2f dark=%.2f rain=%.2f wet=%.2f cloud=%.2f roof=%d filmed=%d slow=%d late=%.2f tier=%d events=%u last=%s quiet_s=%.1f"),
            S.bWeather ? 1 : 0, S.Hour, PalmCity::Dark(World), S.Rain, S.Wet, S.Cloud, S.bRoof ? 1 : 0, S.bFilmed ? 1 : 0, S.bSlow ? 1 : 0, S.Late, S.Tier,
            S.Last, Newest.Serial ? KindName(Newest.Kind) : TEXT("none"), FMath::Min(PalmCity::QuietFor(World), 9999.));
    }));
