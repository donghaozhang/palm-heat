#include "PalmCoastMission.h"
#include "GulfCharacter.h"
#include "PalmController.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"

#include "Engine/World.h"
#include "InputCoreTypes.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace PalmEscape
{
using E = FPalmCoastRun::EPhase;

static uint64 Identity(const APalmVehicle* V)
{
    return V ? 1ull+uint64(V->GetUniqueID()) : 0ull;
}
static bool Road(const APalmVehicle* V)
{
    return V && (V->GetVehicleKind()==EPalmVehicleKind::Car || V->GetVehicleKind()==EPalmVehicleKind::Bike);
}
static const TCHAR* Name(E Phase)
{
    switch (Phase)
    {
        case E::Start: return TEXT("start");
        case E::Pursuit: return TEXT("pursuit");
        case E::Leave: return TEXT("stop");
        case E::Cover: return TEXT("cover");
        case E::Switch: return TEXT("switch");
        case E::Escape: return TEXT("escape");
        case E::Caught: return TEXT("caught");
        default: return TEXT("clear");
    }
}
}

APalmVehicle* FPalmCoastMission::GetRide() const { return Ride.Get(); }

void FPalmCoastMission::Tick(APalmController& PC, float Dt)
{
    using namespace PalmEscape;
    AGulfCharacter* Hero = PC.GetHero();
    if (!Hero || !PC.GetPawn() || Dt<=0.f) return;
    auto* Vehicle = Cast<APalmVehicle>(PC.GetPawn());
    const double Now = PC.GetWorld()->GetTimeSeconds();
    if (!bHere)
    {
        const FRotator Door(0.,180.,0.);
        bool Placed = false;
        if (PC.GetPawn()==Hero && !Hero->IsDead() && !Hero->IsBoardWalking())
        {
            // A single checked start. No relocation, input or camera
            // override once the player has taken control.
            Placed = Hero->TeleportTo(FVector(-313.,7008.,82.),Door);
            if (Placed)
            {
                Hero->GetCharacterMovement()->StopMovementImmediately();
                PC.SetControlRotation(Door);
            }
            if (Hero->GetArmor()<50.f) Hero->AddPickup(TEXT("vest"));
        }
        Life = Hero->GetRestarts();
        Fired = Hero->GetRoundsFired();
        Was = PC.GetPawn()->GetActorLocation();
        bHere = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_COAST phase=start placed=%d at=%s armour=%.0f t=%.3f"),
            int32(Placed),*Was.ToCompactString(),Hero->GetArmor(),Now);
    }

    FPalmCoastRun::FSample S;
    S.Dt = Dt;
    S.Foot = PC.GetPawn()==Hero && Hero->IsPlayerControlled() && !Hero->IsBoardWalking();
    S.Entering = Hero->IsBoardWalking() || (Vehicle && Vehicle->IsBoarding());
    S.Caught = Hero->IsDead() || Life!=Hero->GetRestarts();
    S.Vehicle = Road(Vehicle) ? Identity(Vehicle) : 0;
    S.Kmh = S.Vehicle ? Vehicle->GetSpeedKmh() : 0.;
    S.Fired = Hero->GetRoundsFired()-Fired;
    Fired = Hero->GetRoundsFired();
    const FVector At = PC.GetPawn()->GetActorLocation();
    S.Metres = FVector::Dist2D(Was,At)*.01;
    Was = At;

    // Another run can start in any part of the city. Never warp a player
    // back, repair their ride, remove heat, or refill their inventory.
    if (State.Finished())
    {
        const bool Released = !PC.IsInputKeyDown(EKeys::I);
        const bool ReadyNow = PC.GetScreen()==EPalmScreen::Playing && !S.Entering &&
            !Hero->IsDead() && !Hero->IsWeaponWheelOpen() && Hero->GetWantedLevel()==0 &&
            (S.Foot || (S.Vehicle && S.Kmh<2.));
        if (!ReadyNow) bMayRetry = false;
        else if (Released) bMayRetry = true;
        RetrySeconds = ReadyNow && bMayRetry && !Released
            ? FMath::Min(1.15f,RetrySeconds + FMath::Min(.1f,Dt)) : 0.f;
        if (RetrySeconds >= 1.15f)
        {
            State = FPalmCoastRun();
            RetrySeconds = 0.f;
            bCalled = bMayRetry = false;
            Life = Hero->GetRestarts();
            Ride.Reset();
            CheckAt = -1.;
            UE_LOG(LogTemp, Display, TEXT("PALM_COAST phase=start retry=1 at=%s t=%.3f"),
                *At.ToCompactString(), Now);
            return;
        }
    }
    SearchLeft = Hero->GetEscapeLeft();

    // Only the initial dispatch is requested. Subsequent sight loss, star
    // changes and any officer on foot come from the city's own simulation.
    if (!bCalled && !S.Caught && S.Vehicle && !S.Entering && S.Kmh>=12. && State.Phase==E::Start)
    {
        if (Hero->GetWantedLevel()<4) Hero->ReportCrime(200.f);
        bCalled = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_COAST dispatch stars=%d car=%s kmh=%.1f t=%.3f"),
            Hero->GetWantedLevel(), *Vehicle->GetDisplayName(),S.Kmh,Now);
    }
    S.Wanted = Hero->GetWantedLevel()>0;
    const auto Before = State.Phase;
    State.Update(S);
    if (State.Phase != Before)
    {
        UE_LOG(LogTemp,Display,TEXT("PALM_COAST phase=%s road=%.1f feet=%.2f rounds=%u other=%d free=%.1f stars=%d clock=%.2f at=%s t=%.3f"),
            Name(State.Phase),State.Road,State.Exposed,State.Responses,int32(S.Vehicle && S.Vehicle!=State.Left),
            State.Free,Hero->GetWantedLevel(),State.Clock,*At.ToCompactString(),Now);
        CheckAt = -1.;
    }
    if (State.Phase!=E::Switch || !S.Foot) { Ride.Reset(); return; }
    if (Now < CheckAt) return;
    CheckAt = Now+.33;
    double Best = 12500.;
    APalmVehicle* Pick = nullptr;
    for (const auto& Entry : UPalmRoster::Cars(PC.GetWorld()))
    {
        auto* V = Entry.Get();
        if (!Road(V) || V->IsHidden() || V->GetDriverCharacter() || V->IsBoarding() || V->GetSpeedKmh()>2.6f ||
            Identity(V)==State.Left || !V->GetActorEnableCollision() || V->IsInTraffic()) continue;
        const FVector To = V->GetActorLocation()-At;
        if (FMath::Abs(To.Z)>255.) continue;
        const double Cost = To.Size2D() + (V->IsResponding() ? 220. : 0.) - (V==Ride.Get() ? 320. : 0.);
        // Never call the player to a nearby door through the abandoned
        // car. Further away, let the marker guide a walk up the block.
        if (Cost >= Best || (To.SizeSquared2D()<FMath::Square(1550.) && !V->ClearBoardApproach(Hero))) continue;
        Pick = V;
        Best = Cost;
    }
    if (Pick && Ride.Get()!=Pick)
        UE_LOG(LogTemp,Display,TEXT("PALM_COAST getaway=%s at=%s distance_m=%.1f t=%.3f"),
            *Pick->GetDisplayName(), *Pick->GetActorLocation().ToCompactString(),
            (Pick->GetActorLocation()-At).Size2D()*.01, Now);
    Ride = Pick;
}

FString FPalmCoastMission::Prompt(bool Zh, const APalmVehicle* Current) const
{
    using namespace PalmEscape;
    switch (State.Phase)
    {
    case E::Start:
        if (bCalled) return Zh ? TEXT("此区域未启用通缉") : TEXT("Pursuit unavailable in this area");
        if (Current) return Zh ? TEXT("按 W 起步，触发四星追捕") : TEXT("W   Start the four-star pursuit");
        return Zh ? TEXT("按 F 上车，起步后触发四星追捕") : TEXT("F   Get in and drive to start");
    case E::Pursuit:
        if (!Current) return Zh ? TEXT("上车，继续突围") : TEXT("Get back on the road");
        return Zh ? FString::Printf(TEXT("驶离海滨   %d / 260 米"),int32(State.Road)) :
            FString::Printf(TEXT("Break away   %d / 260 m"),int32(State.Road));
    case E::Leave:
        return Zh ? TEXT("找掩体停车，按 F 下车") : TEXT("Stop near cover   F to exit");
    case E::Cover:
        if (Current) return Zh ? TEXT("按 F 下车，守住街角") : TEXT("F   Exit and hold the street");
        return Zh ? FString::Printf(TEXT("反击 %d / 3 发   或坚守 %d 秒"),FMath::Min(3,int32(State.Responses)),FMath::CeilToInt32(State.CoverTime-State.Exposed)) :
            FString::Printf(TEXT("Fire %d / 3   or hold %d s"),FMath::Min(3,int32(State.Responses)),FMath::CeilToInt32(State.CoverTime-State.Exposed));
    case E::Switch:
        if (Current && Identity(Current)!=State.Left) return Zh ? TEXT("按 W 驶离现场") : TEXT("W   Pull away");
        if (Current) return Zh ? TEXT("需要换车，按 F 下车") : TEXT("F   Leave this car for a different one");
        return Zh ? TEXT("走近另一辆车的车门，按 F 上车") : TEXT("Approach another car door   F to get in");
    case E::Escape:
        if (State.Free < State.Roll)
        {
            if (!Current || Identity(Current)==State.Left) return Zh ? TEXT("换车后驶离现场") : TEXT("Leave in a different vehicle");
            return Zh ? FString::Printf(TEXT("驶离现场   %d / 38 米"),int32(State.Free)) :
                FString::Printf(TEXT("Get clear   %d / 38 m"),int32(State.Free));
        }
        if (SearchLeft>=0.f)
            return Zh ? FString::Printf(TEXT("避开视线   还需 %d 秒"),FMath::CeilToInt(SearchLeft)) :
                FString::Printf(TEXT("Stay unseen   %d s"),FMath::CeilToInt(SearchLeft));
        return Zh ? TEXT("甩开警车，避开视线直到消星") : TEXT("Break sight and lose your stars");
    case E::Caught:
        if (bMayRetry) return Zh ? TEXT("突围失败   长按 I 原地再来") : TEXT("Stopped   Hold I to retry");
        return Zh ? TEXT("突围失败   已回到自由模式") : TEXT("Run failed   Free roam");
    default:
        if (bMayRetry && State.Age>=3.)
            return Zh ? TEXT("突围成功   长按 I 原地再来") : TEXT("Escaped   Hold I to retry");
        return Zh ? FString::Printf(TEXT("突围成功   用时 %.1f 秒"),State.Clock) :
            FString::Printf(TEXT("Escaped   %.1f s"),State.Clock);
    }
}

float FPalmCoastMission::Progress() const
{
    if (RetrySeconds>0.f) return RetryHold();
    using namespace PalmEscape;
    switch (State.Phase)
    {
        case E::Start: return 0.f;
        case E::Pursuit: return float(.31*State.Road/State.Goal);
        case E::Leave: return .31f;
        case E::Cover: return float(.36+.20*FMath::Max(State.Exposed/State.CoverTime,FMath::Min(1.,State.Responses/3.)));
        case E::Switch: return .56f;
        case E::Escape: return float(.75+.16*FMath::Min(State.Free/State.Roll,1.));
        case E::Clear: return 1.f;
        default: return 0.f;
    }
}
