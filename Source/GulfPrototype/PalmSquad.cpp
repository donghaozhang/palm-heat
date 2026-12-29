#include "PalmSquad.h"
#include "GulfCharacter.h"
#include "PalmBelief.h"
#include "PalmAction.h"
#include "PalmPed.h"
#include "PalmPoliceFire.h"
#include "PalmPoliceNear.h"
#include "PalmRoster.h"
#include "PalmRun2B.h"
#include "PalmVehicle.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/PackageName.h"

namespace PalmLaw { FVector Way(const APalmPed& Man, const FVector& Goal); }

namespace
{
TAutoConsoleVariable<int32> CVarSquad(TEXT("palm.Squad"), 1, TEXT("0: every officer runs straight at him on his own (as before)"));
TAutoConsoleVariable<int32> CVarSquadSteps(TEXT("palm.Squad.Steps"), 1, TEXT("0: an officer who finds no better place stands in the open like a post (as before). 1: every few seconds he goes some steps aside, the gun on him, and nearer if he is far off"));
TAutoConsoleVariable<int32> CVarSquadRuns(TEXT("palm.Squad.Runs"), 1, TEXT("0: the police run at the old share of the pace plan's sprint, 2.4 m/s, slower than they jog while they search (as before). 1: at that share of the sprint he really has, 4.5 m/s"));
TAutoConsoleVariable<int32> CVarSquadAside(TEXT("palm.Squad.Aside"), 1, TEXT("0: police on foot run in the middle of the road before their own cars, which crawl along behind them (as before). 1: they make room"));
#if ENABLE_DRAW_DEBUG
TAutoConsoleVariable<int32> CVarSquadDraw(TEXT("palm.Squad.Draw"), 0, TEXT("1: draws the place of each of the police, what he does and who may shoot"));
#endif

constexpr float Beat = .2f;             // seconds between two thoughts of the squad
constexpr double Far = 2800.;           // from here on they run, in centimetres
constexpr double Apart = 350.;          // between the places of two of them
constexpr double Nearest = 700.;
constexpr double Near1 = 320.;          // with one star they stand round him while one of them takes him
constexpr float Patience = 3.5f;        // seconds he keeps a place at the least

const TCHAR* const Duties[] = { TEXT("None"), TEXT("Run"), TEXT("Arrest"), TEXT("Hold"), TEXT("Move"), TEXT("Duck"), TEXT("Peek"), TEXT("Search"), TEXT("Look"), TEXT("Flee") };
static_assert(UE_ARRAY_COUNT(Duties) == int32(EPalmDuty::Num), "One name for each duty");

// Where they stand, in degrees from the middle of them. The last hundred and ten behind him nobody takes: his way out.
constexpr int32 MostSides = 6;
constexpr float Sides[MostSides][MostSides] = {
    {0.f}, {-25.f, 65.f}, {-70.f, 0.f, 70.f}, {-100.f, -30.f, 30.f, 100.f}, {-115.f, -60.f, 0.f, 60.f, 115.f}, {-125.f, -75.f, -25.f, 25.f, 75.f, 125.f} };

FVector Turned(const FVector& Way, double Degrees) { return Way.RotateAngleAxis(Degrees, FVector::UpVector); }
double SideOf(const FVector& From, const FVector& Way, const FVector& P) { return FMath::FindDeltaAngleDegrees(Way.Rotation().Yaw, (P - From).Rotation().Yaw); }
// How fast he runs, and how fast he goes with the gun up, his eyes on the player and not on the way: always slower than he runs, whatever pace is chosen for everybody.
// The plan's sprint has been slowed down since these numbers were chosen, and his own was made fast again, theirs was not: whoever ran from them only had to jog.
float PlanOf(const APalmPed& P) { return (P.GetRole() == EPalmRole::Swat ? 500.f : 450.f) * UPalmMotionLibrary::ActivePlan().SprintSpeed / 690.f; }
float RunOf(const APalmPed& P)
{
    if (CVarSquadRuns.GetValueOnGameThread() == 0) return PlanOf(P);
    const float Plan = UPalmMotionLibrary::ActivePlan().SprintSpeed;
    return FMath::Min(490.f, PlanOf(P) * FMath::Max(1.f, PalmRun2B::SprintSpeed(Plan) / FMath::Max(Plan, 1.f)) * (.93f + .035f * float(P.GetRosterIndex() % 5)));       // not all of them in step
}
float StalkOf(const APalmPed& P, const FVector& Where, const FVector& Him)
{
    const FVector Here = P.GetActorLocation();
    const double Turn = (Where - Here).GetSafeNormal2D() | (Him - Here).GetSafeNormal2D();
    return PlanOf(P) * (Turn > .5 ? .8f : Turn < -.5 ? .5f : .65f);
}
float StepOf(const APalmPed& P) { return FMath::Min(230.f, .8f * PlanOf(P)); }      // a few careful steps
double FeetOf(const APalmPed& P) { return P.GetActorLocation().Z - P.GetCapsuleComponent()->GetScaledCapsuleHalfHeight(); }

#if !UE_BUILD_SHIPPING
FAutoConsoleCommandWithWorldAndArgs CmdSquadTry(TEXT("palm.Squad.Try"), TEXT("palm.Squad.Try N S [swat]: N officers stand before him, sixteen to twenty-four metres off, and he has S stars"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmSquad* const Squad = World ? World->GetSubsystem<UPalmSquad>() : nullptr;       // also with palm.Squad 0, to compare the two
        if (Squad) Squad->Try(Args.Num() > 0 ? FCString::Atoi(*Args[0]) : 3, Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 3, Args.Num() > 2 && Args[2] == TEXT("swat"));
    }));
#endif
}

bool UPalmSquad::IsOn() { return CVarSquad.GetValueOnGameThread() != 0; }
float UPalmSquad::RunsAt(const APalmPed& Man) { return RunOf(Man); }

UPalmSquad* UPalmSquad::Of(const UWorld* World)
{
    return World && IsOn() ? World->GetSubsystem<UPalmSquad>() : nullptr;
}

void UPalmSquad::OnWorldBeginPlay(UWorld& World)
{
    Super::OnWorldBeginPlay(World);
    // Read now: in the middle of a fight it would stop the picture.
    TArray<FSoftObjectPath> Paths;
    for (const TCHAR* Name : { TEXT("/Game/Characters/Mannequins/Anims/Pistol/MM_Pistol_Reload"), TEXT("/Game/Characters/Mannequins/Anims/Rifle/MM_Rifle_Reload") })
        if (FPackageName::DoesPackageExist(Name)) Paths.Emplace(FString(Name) + TEXT(".") + FPackageName::GetShortName(Name));
    if (!Paths.IsEmpty()) Loading = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
}

void UPalmSquad::Deinitialize()
{
    Loading.Reset();
    Men.Reset();
    Lookers.Reset();
    Eyes.Reset();
    Rests.Reset();
    Sights.Reset();
    Map.Reset();
    Super::Deinitialize();
}

UPalmSquad::FMan* UPalmSquad::Find(const APalmPed& Man)
{
    return Men.FindByPredicate([&Man](const FMan& M) { return M.Ped.Get() == &Man; });
}

const AActor* UPalmSquad::CoverOf(const APalmPed& Man) const
{
    const FMan* const M = Men.FindByPredicate([&Man](const FMan& Each) { return Each.Ped.Get() == &Man; });
    return M && M->Duty == EPalmDuty::Peek ? M->Cover.Behind.Get() : nullptr;
}

void UPalmSquad::Forget(int32 Index)
{
    if (APalmPed* const Man = Men[Index].Ped.Get())
    {
        if (Man->IsCrouched() || Men[Index].bShy || Men[Index].bKneels || Men[Index].Duty == EPalmDuty::Duck || Men[Index].Duty == EPalmDuty::Flee)
        {
            Man->UnCrouch();
            Man->GetCharacterMovement()->UnCrouch(false);       // at once: whoever falls does so from his full height
        }
        Man->StopsAt = 115.f;
    }
    Men.RemoveAt(Index);
}

void UPalmSquad::Leave(APalmPed& Man)
{
    const int32 Index = Men.IndexOfByPredicate([&Man](const FMan& M) { return M.Ped.Get() == &Man; });
    if (Index == INDEX_NONE) return;
    if (const AGulfCharacter* const Hero = bWasLost && RestOn() ? Player.Get() : nullptr; Hero && !Hero->IsDead())
    {
        if (Hero->GetWantedLevel() <= 0) BeginRest(GetWorld()->GetTimeSeconds());
        else if (Hero->GetWantedLevel() < 4 && Man.GetRole() == EPalmRole::Swat) FPalmPoliceFire::PutAway(Man, .6f);      // those with the heavy guns go home first
    }
    bManFell |= !Man.IsAvailable();
    Forget(Index);
}

void UPalmSquad::Arrives(APalmPed& Man, double Seconds)
{
    AGulfCharacter* const Hero = Man.Player.Get();
    if (!Hero || !Hero->IsPlayerControlled() || Hero->IsDead() || !FPalmPoliceFire::HaveGuns(*Hero) || Find(Man)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    Player = Hero;
    bGuns = true;
    if (Men.IsEmpty()) Him = Hero->GetLastKnownPosition();
    Man.bChasing = true;
    FMan& M = Men.AddDefaulted_GetRef();
    M.Ped = &Man;
    JoinedAt = Now;
    Stand(M, Seconds, Now);
}

void UPalmSquad::Set(FMan& M, EPalmDuty Duty, double Now)
{
    if (M.Duty == Duty) return;
    APalmPed& P = *M.Ped;
    if (M.Duty == EPalmDuty::Duck || M.Duty == EPalmDuty::Flee || M.bShy) P.UnCrouch();
    M.bShy = false;
    if (M.bKneels) { M.bKneels = false; P.UnCrouch(); }
    if (Duty != EPalmDuty::Search) { M.bLow = M.bHolstered = M.bSuspects = false; M.Mate = M.Asks = nullptr; }
    M.Duty = Duty;
    M.Since = Now;
    M.OpenSince = 0.;
    M.bThere = false;
    M.Exposed = 0.f;
    M.WentAt = Now;
    M.WentFrom = P.GetActorLocation();
    if (Duty != EPalmDuty::Hold && Duty != EPalmDuty::Peek) M.bMayFire = false;
    if (Duty != EPalmDuty::Hold) M.bRough = false;
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD man=%d duty=%s at=(%.0f,%.0f) to=(%.0f,%.0f) dist=%.0f side=%.0f cover=%s rounds=%d t=%.2f"), P.GetRosterIndex(), Duties[int32(Duty)],
        P.GetActorLocation().X, P.GetActorLocation().Y, M.Spot.X, M.Spot.Y, FVector::Dist2D(P.GetActorLocation(), Him), M.Bearing, *GetNameSafe(M.Cover.Behind.Get()), FPalmPoliceFire::Rounds(P), Now);
    if (Duty != EPalmDuty::Search && Duty != EPalmDuty::Flee) FPalmBelief::Note(*GetWorld(), Duties[int32(Duty)], P.GetRosterIndex());
}

bool UPalmSquad::MakesRoom() { return CVarSquadAside.GetValueOnGameThread() != 0; }

// While they search, a car of the traffic stops for whoever walks about before it, and behind that one the whole street. After a moment he steps out of its lane and lets it go.
bool UPalmSquad::LetsBy(FMan& M, FVector& There, double Now)
{
    APalmPed& P = *M.Ped;
    if (M.Duty != EPalmDuty::Search || M.bKneels) return false;
    const FVector Here = P.GetActorLocation();
    double Ahead = 0., Side = 0.;
    FVector Its, Right;
    const auto Measure = [&](const APalmVehicle& V)
    {
        const UBoxComponent* const Box = Cast<UBoxComponent>(V.GetRootComponent());
        const FVector To = Here - V.GetActorLocation(), Fwd = V.GetActorForwardVector().GetSafeNormal2D();
        Its = Box ? Box->GetUnscaledBoxExtent() : V.GetHullExtentOld();
        Right = FVector(-Fwd.Y, Fwd.X, 0.);
        Ahead = (To | Fwd) - Its.X;
        Side = To | Right;
    };
    if (const APalmVehicle* const Car = Cast<APalmVehicle>(M.Lets.Get()); Car && Now < M.LetsUntil)
    {
        Measure(*Car);
        There = M.LetsFrom;
        if (Ahead > -2. * Its.X - 80. && Ahead < 600.) return true;
    }
    if (M.Lets.IsValid()) { M.Lets = nullptr; M.WaitsAt = Now; }
    const APalmVehicle* Waits = nullptr;
    for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
    {
        const APalmVehicle* const Car = Each.Get();
        if (!Car || FVector::DistSquared2D(Car->GetActorLocation(), Here) > FMath::Square(750.) || !Car->IsInTraffic() || FMath::Abs(Car->GetSpeedKmh()) > 2.f) continue;
        Measure(*Car);
        if (Ahead > -30. && Ahead < 380. && FMath::Abs(Side) < Its.Y + 40.) { Waits = Car; break; }
    }
    if (!Waits) { M.WaitsAt = Now; return false; }
    if (Now - M.WaitsAt < 1.2) return false;
    M.WaitsAt = Now + 2.;               // not again before then if there is no room for him
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadLetsBy), false, &P);
    for (const double Hand : { Side < 0. ? -1. : 1., Side < 0. ? 1. : -1. })
    {
        FHitResult Hit;
        There = Here + Right * (Hand * (Its.Y + 95.) - Side);
        if (GetWorld()->SweepSingleByChannel(Hit, Here, There, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(30.f, 60.f), Query)) continue;
        M.Lets = const_cast<APalmVehicle*>(Waits);
        M.LetsFrom = There;
        M.LetsUntil = Now + 5.;
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD man=%d lets by car=%s at=(%.0f,%.0f) to=(%.0f,%.0f) t=%.2f"), P.GetRosterIndex(), *Waits->GetName(), Here.X, Here.Y, There.X, There.Y, Now);
        return true;
    }
    return false;
}

// The road is for the car that comes after him: he runs on beside its way until it is past.
bool UPalmSquad::Aside(FMan& M, const FVector& Goal)
{
    APalmPed& P = *M.Ped;
    const double Now = GetWorld()->GetTimeSeconds();
    FVector There;
    if (!MakesRoom()) return false;
    const bool bOwn = FPalmPoliceNear::ComesUpon(P, Goal, There);
    if (!bOwn && !LetsBy(M, There, Now)) return false;
    P.Phase = 0.f;
    P.Goal = There;
    P.StopsAt = 20.f;
    P.GetCharacterMovement()->MaxWalkSpeed = bOwn ? RunOf(P) : 190.f;
    if (!bOwn) return true;
    if (Now > M.AsideAt + 3.) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD man=%d makes room at=(%.0f,%.0f) to=(%.0f,%.0f) t=%.2f"), P.GetRosterIndex(), P.GetActorLocation().X, P.GetActorLocation().Y, There.X, There.Y, Now);
    M.AsideAt = Now;
    return true;
}

void UPalmSquad::Halt(FMan& M)
{
    APalmPed& P = *M.Ped;
    if (Aside(M, P.GetActorLocation())) return;
    P.Goal = P.GetActorLocation();
    P.Phase = .5f;
    P.StopsAt = 34.f;
}

void UPalmSquad::Go(FMan& M, const FVector& Where, float Stops, float Pace, double Now)
{
    APalmPed& P = *M.Ped;
    P.Phase = 0.f;
    P.StopsAt = Stops;
    // Round the cars that stand in between. Now and then is enough, they do not move.
    if (Now >= M.WayAt || FVector::DistSquared2D(Where, M.WayTo) > FMath::Square(40.))
    {
        M.WayAt = Now + .3;
        M.WayTo = Where;
        M.Way = PalmLaw::Way(P, Where);
    }
    P.Goal = M.Way;                                     // each time: his own thoughts have just said something else
    // He slows down before he is there, or he would run past it and come back.
    const float Left = float(FMath::Max(0., FVector::Dist2D(P.GetActorLocation(), Where) - .7 * Stops));
    P.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(Pace, 90.f + 2.f * Left);
    Aside(M, M.Way);
}

void UPalmSquad::Tell(FMan& M, AGulfCharacter& Hero, int32 Pose)
{
    M.bLow = Pose == FPalmPoliceOrder::Run || !bGuns;
    FPalmPoliceOrder Order;
    Order.Pose = FPalmPoliceOrder::EPose(Pose);
    Order.bFire = M.bMayFire;
    Order.Chance = Pose == FPalmPoliceOrder::Walk ? .5f : 1.f;
    Order.At = Him;
    if (M.Duty == EPalmDuty::Search && SearchOn()) Order.At = M.LooksAt;
    else if (M.Duty == EPalmDuty::Search && M.bThere)       // he looks round, away from the others
    {
        const FVector Here = M.Ped->GetActorLocation(), Out = (Here - Him).GetSafeNormal2D();
        Order.At = Here + Turned(Out.IsNearlyZero() ? M.Ped->GetActorForwardVector() : Out, 60. * FMath::Sin(GetWorld()->GetTimeSeconds() * 1.3 + M.Bearing)) * 600.;
    }
    FPalmPoliceFire::Order(*M.Ped, Hero, Order, M.bSees);
}

void UPalmSquad::Call(EPalmLine Line, AGulfCharacter& Hero, const APalmPed* Not)
{
    APalmPed* Best = nullptr;
    double Least = MAX_dbl;
    for (const FMan& M : Men)
        if (APalmPed* const P = M.Ped.Get(); P && P != Not && P->IsAvailable())
            if (const double Away = FVector::DistSquared2D(P->GetActorLocation(), Hero.GetActorLocation()); Away < Least) { Least = Away; Best = P; }
    if (Best) Talk.Say(*Best, Hero, Line);
}

// Somebody has his gun on him: only then may another one change his place.
bool UPalmSquad::IsHeld(const FMan* Except, double Now) const
{
    for (const FMan& M : Men)
        if (&M != Except && M.bThere && (M.Duty == EPalmDuty::Hold || M.Duty == EPalmDuty::Peek) && Now - M.SawAt < 1.) return true;
    return false;
}

bool UPalmSquad::MayMove(const FMan& M, const AGulfCharacter& Hero, double Now) const
{
    int32 Goes = 0, All = 0;
    for (const FMan& Each : Men)
    {
        if (Each.Duty == EPalmDuty::None || Each.Duty == EPalmDuty::Run) continue;
        ++All;
        Goes += &Each != &M && (Each.Duty == EPalmDuty::Move || Each.bAsks);
    }
    if (Now - M.SawAt > 2.) return true;                // from here he is no use to anybody
    if (All < 2) return !Hero.IsAiming();
    return Goes < FMath::Max(1, All / 2) && IsHeld(&M, Now);
}

void UPalmSquad::Ask(FMan& M, double Now)
{
    if (M.bAsks || Now < M.AskAt) return;
    M.bAsks = true;
    M.Asked = 0;
    M.Covers.Reset();
}

void UPalmSquad::Stand(FMan& M, double Seconds, double Now)
{
    M.Cover = FPalmCover();
    M.Spot = M.Ped->GetActorLocation();
    M.HimAt = Him;
    M.Until = Now + Seconds;
    Set(M, EPalmDuty::Hold, Now);
    M.Since = Now;
    M.bRough = M.bThere = true;
}

// Looks at one place for him: whether he can walk there and sees the player from it. The ones that fall out by reckoning alone cost nothing, so it goes on until
// one of them has been looked at for real.
void UPalmSquad::Look(FMan& M, AGulfCharacter& Hero, double Now)
{
    struct FTry { float Reach, Turn; };
    static constexpr FTry Tries[] = { {1.f, 0.f}, {.8f, 0.f}, {1.25f, 0.f}, {1.f, 18.f}, {1.f, -18.f}, {1.2f, 34.f}, {1.2f, -34.f}, {.8f, 50.f}, {.8f, -50.f} };
    APalmPed& P = *M.Ped;
    UWorld* const World = GetWorld();
    const FVector Here = P.GetActorLocation(), Way = Turned(Axis, M.Bearing);
    const double Reach = P.GetRole() == EPalmRole::Swat ? 1400. : 1100., Feet = FeetOf(P);
    if (M.Asked == 0 && PalmSquadCover::On()) PalmSquadCover::Find(*World, Him, Him + Way * Reach, Here, 900., M.Covers);

    for (; M.Asked < M.Covers.Num() + UE_ARRAY_COUNT(Tries);)
    {
        const int32 I = M.Asked++;
        const bool bCover = I < M.Covers.Num();
        FVector Place, Eye;
        const AActor* Behind = nullptr;
        if (bCover) { Place = M.Covers[I].Duck; Eye = M.Covers[I].Peek; Behind = M.Covers[I].Behind.Get(); }
        else
        {
            const FTry& Try = Tries[I - M.Covers.Num()];
            Place = Eye = Him + Turned(Way, Try.Turn) * FMath::Max(Nearest, Reach * Try.Reach);
        }
        if (bCover && !Behind) continue;
        if (Now < M.RefusedUntil && FVector::DistSquared2D(Place, M.Refused) < FMath::Square(150.)) continue;
        bool bFree = true;
        for (const FMan& Other : Men)
        {
            if (&Other == &M || !Other.Ped.IsValid()) continue;
            const bool bHasPlace = Other.Duty == EPalmDuty::Move || Other.Duty == EPalmDuty::Hold || Other.Duty == EPalmDuty::Duck || Other.Duty == EPalmDuty::Peek;
            const FVector His = bHasPlace ? Other.Spot : Other.Ped->GetActorLocation();
            if (FVector::DistSquared2D(His, Place) < Apart * Apart || FVector::DistSquared2D(His, Eye) < Apart * Apart) { bFree = false; break; }
        }
        if (!bFree || (!bCover && PalmSquadCover::IsCar(*World, Place))) continue;

        ++Sweeps;
        Place.Z = Eye.Z = Feet;
        const double Ground = PalmAction::Floor(World, Place, 0.f, &P).Z;
        if (FMath::Abs(Ground - Feet) > 60.) return;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadPlace), false, &P);
        Query.AddIgnoredActor(&Hero);
        const FCollisionShape Body = FCollisionShape::MakeCapsule(28.f, 50.f);
        const FCollisionObjectQueryParams Walls(ECC_WorldStatic);
        const FVector Up(0., 0., 97.);                  // over a kerb
        FHitResult Hit;
        if (World->SweepSingleByObjectType(Hit, FVector(Here.X, Here.Y, Feet) + Up, FVector(Place.X, Place.Y, Ground) + Up, FQuat::Identity, Walls, Body, Query)) return;
        if (bCover && World->SweepSingleByObjectType(Hit, FVector(Place.X, Place.Y, Ground) + Up, FVector(Eye.X, Eye.Y, Ground) + Up, FQuat::Identity, Walls, Body, Query)) return;
        if (Behind) Query.AddIgnoredActor(Behind);
        if (World->LineTraceSingleByChannel(Hit, FVector(Eye.X, Eye.Y, Ground + 138.), Him + FVector(0., 0., 40.), ECC_Visibility, Query) && !Cast<ACharacter>(Hit.GetActor())) return;

        M.bAsks = false;
        M.Cover = bCover ? M.Covers[I] : FPalmCover();
        M.Spot = FVector(Eye.X, Eye.Y, Here.Z);
        M.HimAt = Him;
        const bool bRound = FMath::Abs(FMath::FindDeltaAngleDegrees(SideOf(Him, Axis, Here), SideOf(Him, Axis, M.Spot))) > 35.;
        if (M.Duty == EPalmDuty::Move) M.Duty = EPalmDuty::None;        // so that it counts as a new walk
        Set(M, EPalmDuty::Move, Now);
        if (bRound && Men.Num() > 1) Call(SideOf(Him, Axis, M.Spot) > SideOf(Him, Axis, Here) ? EPalmLine::Left : EPalmLine::Right, Hero, &P);
        return;
    }

    // Nothing for him.
    M.bAsks = false;
    M.AskAt = Now + 1.5;
    if (Now - M.SawAt < 1.) Stand(M, 1.5, Now);
    else if (M.Duty != EPalmDuty::Run) { M.Cover = FPalmCover(); Set(M, EPalmDuty::Run, Now); }
}

// He has stood in the open long enough: some steps round the player, towards the side that is his; whoever is far off comes nearer by it.
bool UPalmSquad::Steps(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation();
    if (M.StoodSince <= 0. || Now < M.StoodSince || FVector::DistSquared2D(Here, M.StoodAt) > FMath::Square(110.)) { M.StoodAt = Here; M.StoodSince = Now; M.StepsTo = 0.f; return false; }
    // One officer may change angle when blocked, or on seeing a reload.
    // He still needs a safe path and another officer watching the street.
    const bool Obstructed = M.ObstructedAt>=0. && Now-M.ObstructedAt>.48;
    const bool Change = M.bSees && Now-M.SawAt<.28 && Hero.GetReloadEnds()-Now>.36
        && !Hero.IsSearching() && Hero.GetWantedLevel()>=3 && Men.Num()>1 && !M.bMayFire;
    const bool Shift = (Obstructed || Change) && Now>=ShiftAfter && IsHeld(&M,Now);
    const double Delay = Shift ? .65 : 5. + 1.3*(P.GetRosterIndex()%4);
    if (CVarSquadSteps.GetValueOnGameThread() == 0 || bGivesUp || M.bAsks || Now < M.StepsAt || (Now < M.Until && !M.bRough && !Shift) || Now - M.StoodSince < Delay
        || FPalmPoliceFire::IsReloading(P) || !MayMove(M, Hero, Now)) return false;
    M.StepsAt = Now + .5;
    const double Away = FVector::Dist2D(Here, Him);
    if (Away < 300. || Away > Far) return false;
    if (M.StepsTo == 0.f)
    {
        const double Lacks = FMath::FindDeltaAngleDegrees(SideOf(Him, Axis, Here), double(M.Bearing));
        M.StepsTo = FMath::Abs(Lacks) > 20. ? (Lacks > 0. ? 1.f : -1.f) : FMath::RandBool() ? 1.f : -1.f;
    }
    else M.StepsTo = -M.StepsTo;                        // that way there was no room
    const double Aside = Shift ? FMath::FRandRange(236.,341.) : FMath::FRandRange(190.,290.);
    const double Nearer = Away > 1300. ? (Shift ? 195. : 320.) : Away < Nearest ? -90. : 0.;
    FVector Place = Him + Turned((Here - Him).GetSafeNormal2D(), M.StepsTo * FMath::RadiansToDegrees(Aside / Away)) * (Away - Nearer);
    UWorld* const World = GetWorld();
    for (const FMan& Other : Men)
        if (&Other != &M && Other.Ped.IsValid() && (FVector::DistSquared2D(Other.Ped->GetActorLocation(), Place) < FMath::Square(260.) || (Other.Duty == EPalmDuty::Move && FVector::DistSquared2D(Other.Spot, Place) < FMath::Square(260.)))) return false;
    if (PalmSquadCover::IsCar(*World, Place)) return false;
    ++Sweeps;
    const double Feet = FeetOf(P);
    Place.Z = Feet;
    const double Ground = PalmAction::Floor(World, Place, 0.f, &P).Z;
    if (FMath::Abs(Ground - Feet) > 60.) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmSquadSteps), false, &P);
    Query.AddIgnoredActor(&Hero);
    const FVector Up(0., 0., 97.);                      // over a kerb
    FHitResult Hit;
    if (World->SweepSingleByChannel(Hit,FVector(Here.X,Here.Y,Feet)+Up,FVector(Place.X,Place.Y,Ground)+Up,
        FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(32.f,73.f),Query)) return false;
    if (World->LineTraceSingleByChannel(Hit,FVector(Place.X,Place.Y,Ground+135.),Him+FVector(0.,0.,30.),ECC_Visibility,Query)) return false;
    if (Shift)
    {
        ShiftAfter = Now+1.14;
        M.ObstructedAt = -1.;
        M.bMayFire = false;
        UE_LOG(LogTemp,Display,TEXT("PALM_SQUAD shift man=%d why=%s at=(%.0f,%.0f) to=(%.0f,%.0f) t=%.2f"),
            P.GetRosterIndex(),Obstructed ? TEXT("blocked") : TEXT("reload"),Here.X,Here.Y,Place.X,Place.Y,Now);
    }
    M.Cover = FPalmCover();
    M.Spot = FVector(Place.X, Place.Y, Here.Z);
    M.HimAt = Him;
    M.StepsTo = 0.f;
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD steps man=%d stood=%.1f aside=%.0f nearer=%.0f t=%.2f"), P.GetRosterIndex(), Now - M.StoodSince, Aside, Nearer, Now);
    M.StoodSince = 0.;
    M.StepsAt = Now + 4.;
    const double Open = M.Since;
    Set(M, EPalmDuty::Move, Now);
    M.OpenSince = Open;                                 // so few steps do not count as another place
    return true;
}

void UPalmSquad::Fight(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    const FVector Here = P.GetActorLocation();
    const double Away = FVector::Dist2D(Here, Him);
    const bool bSawNow = Now - M.SawAt < 1.;
    const float Runs = RunOf(P);

    // Whoever took him before, or searched, thinks anew.
    if (M.Duty == EPalmDuty::Arrest || M.Duty == EPalmDuty::Search || M.Duty == EPalmDuty::Look) { M.Cover = FPalmCover(); Set(M, EPalmDuty::None, Now); }
    if (M.Cover.Behind.IsStale() || (M.Cover.Behind.IsValid() && (!PalmSquadCover::On() || !PalmSquadCover::Holds(M.Cover, Him))))
    {
        // It has driven off, or he has come round it.
        M.Cover = FPalmCover();
        if (M.Duty == EPalmDuty::Duck || M.Duty == EPalmDuty::Peek || M.Duty == EPalmDuty::Move) { M.AskAt = 0.; Stand(M, .4, Now); }
    }
    if (!PalmSquadCover::On()) FPalmPoliceFire::Refill(P);

    const auto Blocked = [&]() -> bool
    {
        // On his way and yet still at the same spot: something low is in the way that the look at it did not find.
        if (FVector::DistSquared2D(Here, M.WentFrom) > FMath::Square(20.)) { M.WentFrom = Here; M.WentAt = Now; return false; }
        if (Now - M.WentAt < .8) return false;
        M.Refused = M.Duty == EPalmDuty::Move && M.Cover.Behind.IsValid() ? M.Cover.Duck : M.Spot;
        M.RefusedUntil = Now + 6.;
        M.AskAt = 0.;
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD man=%d stuck at=(%.0f,%.0f) to=(%.0f,%.0f) t=%.2f"), P.GetRosterIndex(), Here.X, Here.Y, M.Refused.X, M.Refused.Y, Now);
        Stand(M, .4, Now);
        return true;
    };

    // He runs away from them: nobody comes after him step by step with the gun up.
    const bool bFlees = CVarSquadRuns.GetValueOnGameThread() != 0 && bSawNow && Away > 1100. && (Hero.GetVelocity() | (Him - Here).GetSafeNormal2D()) > 300.;
    switch (M.Duty)
    {
    case EPalmDuty::None:
    case EPalmDuty::Run:
        if (Away < Far && bSawNow && !IsHeld(&M, Now)) { Stand(M, 1.6, Now); break; }      // the first one who sees him holds him, wherever he stands
        if (Away < Far && (bSawNow || Now - SeenAt < 1.) && Now > JoinedAt + .5) Ask(M, Now);          // once it is known how many they are
        if (M.Duty == EPalmDuty::None) Set(M, EPalmDuty::Run, Now);
        if (bSawNow && Away < Nearest) { Halt(M); Tell(M, Hero, FPalmPoliceOrder::Aim); }
        else if (bSawNow && Away < Far && !bFlees) { Go(M, Him, 115.f, StalkOf(P, Him, Him), Now); Tell(M, Hero, FPalmPoliceOrder::Walk); }
        else { Go(M, Him, 115.f, Runs, Now); Tell(M, Hero, FPalmPoliceOrder::Run); }
        return;

    case EPalmDuty::Move:
    {
        const FVector To = M.Cover.Behind.IsValid() ? M.Cover.Duck : M.Spot;
        if (FVector::Dist2D(Here, To) < 50.)
        {
            if (M.Cover.Behind.IsValid()) { M.Until = Now + FMath::FRandRange(.8, 1.8); Set(M, EPalmDuty::Duck, Now); }
            else
            {
                const double Open = M.OpenSince;
                M.Until = Now + Patience;
                Set(M, EPalmDuty::Hold, Now);
                if (Open > 0.) M.Since = Open;
                M.bThere = true;
                P.ThinkTimer = FMath::Min(P.ThinkTimer, .05f);
            }
            break;
        }
        if (Blocked()) break;
        if (FVector::DistSquared2D(Him, M.HimAt) > FMath::Square(800.) && Now - M.Since > 1.) { M.AskAt = 0.; Ask(M, Now); }
        const bool bRuns = bFlees || (!bSawNow && Now - SeenAt > 1.5) || Away > Far || FVector::DistSquared2D(Here, To) > FMath::Square(1600.);      // he gets away from them
        Go(M, To, 34.f, bRuns ? Runs : StalkOf(P, To, Him), Now);
        Tell(M, Hero, bRuns ? FPalmPoliceOrder::Run : FPalmPoliceOrder::Walk);
        return;
    }
    default: break;
    }

    if (M.Duty == EPalmDuty::Hold)
    {
        M.bThere = true;
        const bool bOff = M.bRough || FMath::Abs(FMath::FindDeltaAngleDegrees(M.Bearing, SideOf(Him, Axis, Here))) > 55.;
        const bool bPoor = bOff || Away < 500. || Away > Far || !bSawNow || FVector::DistSquared2D(Him, M.HimAt) > FMath::Square(600.);
        const bool bLong = !bPoor && Now - M.Since > 8. + P.GetRosterIndex() % 4;       // nobody stands in the open for ever
        if (Now > M.Until && (bPoor || bLong) && !M.bAsks && MayMove(M, Hero, Now))
        {
            if (bLong) { M.Refused = M.Spot; M.RefusedUntil = Now + 6.; }
            Ask(M, Now);
        }
        if (Steps(M, Hero, Now)) return;
        if (FPalmPoliceFire::Rounds(P) <= 0 && !FPalmPoliceFire::IsReloading(P)) { FPalmPoliceFire::Reload(P); Talk.Say(P, Hero, EPalmLine::CoverMe); }
        Halt(M);
        Tell(M, Hero, FPalmPoliceOrder::Aim);
        return;
    }
    if (M.Duty == EPalmDuty::Duck)
    {
        const double Left = FVector::Dist2D(Here, M.Cover.Duck);
        if (!M.bThere && Left >= 50.)
        {
            if (Blocked()) return;
            Go(M, M.Cover.Duck, 34.f, StalkOf(P, M.Cover.Duck, Him), Now);        // back behind it, the gun still on him
            Tell(M, Hero, FPalmPoliceOrder::Walk);
            return;
        }
        if (!M.bThere) { M.bThere = true; M.Until = FMath::Max(M.Until, Now + FMath::FRandRange(.8, 1.8)); }
        Halt(M);
        P.Crouch();
        if (FPalmPoliceFire::Rounds(P) <= 0 && !FPalmPoliceFire::IsReloading(P)) { FPalmPoliceFire::Reload(P); Talk.Say(P, Hero, EPalmLine::CoverMe); }
        Tell(M, Hero, FPalmPoliceOrder::Duck);
        if (M.Exposed > .6f) { M.Refused = M.Cover.Duck; M.RefusedUntil = Now + 6.; M.AskAt = 0.; Stand(M, .2, Now); return; }
        if (Now < M.Until || FPalmPoliceFire::IsReloading(P)) return;
        M.Until = 0.;
        Set(M, EPalmDuty::Peek, Now);
        return;
    }
    if (M.Duty == EPalmDuty::Peek)
    {
        if (!M.bThere && FVector::Dist2D(Here, M.Spot) >= 45.)
        {
            if (Blocked()) return;
            Go(M, M.Spot, 34.f, StepOf(P), Now);
            Tell(M, Hero, FPalmPoliceOrder::Walk);
            return;
        }
        if (!M.bThere)
        {
            M.bThere = true;
            M.Until = Now + FMath::FRandRange(2.4, 3.6);
            P.ThinkTimer = FMath::Min(P.ThinkTimer, .05f);      // he looks at once
        }
        Halt(M);
        Tell(M, Hero, FPalmPoliceOrder::Aim);
        if (bGivesUp) return;
        const bool bEmpty = FPalmPoliceFire::Rounds(P) <= 0;
        if (M.ObstructedAt>=0. && Now-M.ObstructedAt>.85 && MayMove(M,Hero,Now))
        {
            M.Refused = M.Cover.Duck;
            M.RefusedUntil = Now+5.;
            M.AskAt = 0.;
            Stand(M,.15,Now);
            Ask(M,Now);
            return;
        }
        if (!bEmpty && Now < M.Until) return;
        // Nothing to see from here, or he has gone elsewhere: another place. Else down again.
        const bool bPoor = !bEmpty && (Now - M.SawAt > 1.5 || Away > Far || FVector::DistSquared2D(Him, M.HimAt) > FMath::Square(900.)
            || FMath::Abs(FMath::FindDeltaAngleDegrees(M.Bearing, SideOf(Him, Axis, Here))) > 65.);
        if (bPoor && MayMove(M, Hero, Now)) { Stand(M, 0., Now); Ask(M, Now); return; }
        M.Until = Now;
        Set(M, EPalmDuty::Duck, Now);
        return;
    }
}

// A clear sight line over a roof is not a walkable route. Only the
// designated arresting officer needs these short, capsule-width tests.
// They use the squad's last sighting and never relocate either character.
namespace PalmArrestWalk
{
bool Approach(const APalmPed& Man, const AGulfCharacter& Player, const FVector& Last,
              FVector& Next, bool& Around, int32& Probes)
{
    const FVector Here = Man.GetActorLocation();
    const double Gap = FVector::Dist2D(Here,Last);
    if (Gap > 920. || FMath::Abs(Here.Z-Last.Z) > 68.) return false;
    UWorld* World = Man.GetWorld();
    if (!World) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmArrestWalk),false,&Man);
    Query.AddIgnoredActor(&Player);
    const double Radius = Man.GetCapsuleComponent()->GetScaledCapsuleRadius();
    const FCollisionShape Body = FCollisionShape::MakeCapsule(float(FMath::Max(15.,Radius-1.5)),70.f);
    const FVector Lift(0.,0.,12.);
    auto Clear = [&](const FVector& A,const FVector& B,FHitResult& Block)
    {
        ++Probes;
        return !World->SweepSingleByChannel(Block,A+Lift,B+Lift,FQuat::Identity,ECC_Pawn,Body,Query);
    };
    FHitResult Hit;
    Next = Last;
    Around = false;
    if (Clear(Here,Last,Hit)) return true;
    const auto* Car = Cast<APalmVehicle>(Hit.GetActor());
    const auto* CarBox = Car ? Cast<UBoxComponent>(Car->GetRootComponent()) : nullptr;
    if (!CarBox) return false;

    const FVector Centre = CarBox->GetComponentLocation();
    const FVector Forward = CarBox->GetForwardVector().GetSafeNormal2D();
    const FVector Side(-Forward.Y,Forward.X,0.);
    const FVector Size = CarBox->GetScaledBoxExtent();
    // Visit a corner rather than stopping an arm's length short of it.
    // Each segment is tested against the actual second row of traffic.
    double Best = MAX_dbl;
    for (double Extra : {26.,10.})
    {
        const FVector L = Forward*(Size.X+Radius+Extra);
        const FVector W = Side*(Size.Y+Radius+Extra);
        FVector Points[] = {Centre+L+W,Centre+L-W,Centre-L-W,Centre-L+W};
        bool Reach[4]{}, Finish[4]{};
        for (int32 K=0; K<4; ++K)
        {
            auto& Corner = Points[K];
            Corner.Z = Here.Z;
            Reach[K] = FVector::DistSquared2D(Here,Corner)>FMath::Square(9.) && Clear(Here,Corner,Hit);
            Finish[K] = Clear(Corner,Last,Hit);
        }
        for (int32 I=0; I<4; ++I)
        {
            if (!Reach[I]) continue;
            const double First = FVector::Dist2D(Here,Points[I]);
            for (int32 Shift : {0,1,3})
            {
                const int32 J = (I+Shift)%4;
                if (!Finish[J]) continue;
                const double Cost = First+FVector::Dist2D(Points[I],Points[J])+FVector::Dist2D(Points[J],Last);
                if (Cost>=Best || (J!=I && !Clear(Points[I],Points[J],Hit))) continue;
                Best = Cost;
                Next = Points[I];
                Around = true;
            }
        }
        if (Around) break;
    }
    return Around;
}
}

void UPalmSquad::Step(FMan& M, AGulfCharacter& Hero, double Now)
{
    APalmPed& P = *M.Ped;
    if (P.ThinkTimer > .4f || P.bAtCar) return;         // he jumps out of the way of a car (UPalmReact), or stands at one
    const FVector Here = P.GetActorLocation(), Out = Turned(Axis, M.Bearing);
    const float Runs = RunOf(P);
    const bool bTakes = Taker.Get() == &P;

    if (Fears(M, Hero, Now)) return;
    if (Lacks(M, Hero, Now))
    {
        if (HuntOn()) return Hunt(M, Hero, Now);
        if (M.bKneels) { M.bKneels = false; P.UnCrouch(); }
        if (SearchOn()) return Search(M, Hero, Now);
        // Nobody has seen him for three seconds. Each to his own side of the place where he was.
        M.bAsks = false;
        M.Cover = FPalmCover();
        M.Spot = Him + Out * 450.;
        Set(M, EPalmDuty::Search, Now);
        const double Left = FVector::Dist2D(Here, M.Spot);
        if (!M.bThere && (Left < 90. || (Left < 900. && Now - M.WentAt > 1.2))) M.bThere = true;
        if (FVector::DistSquared2D(Here, M.WentFrom) > FMath::Square(25.)) { M.WentFrom = Here; M.WentAt = Now; }
        if (M.bThere && Left > 700.) M.bThere = false;
        if (M.bThere) { Halt(M); Tell(M, Hero, FPalmPoliceOrder::Aim); }
        else { Go(M, M.Spot, 60.f, Left < 1400. ? StepOf(P) : Runs, Now); Tell(M, Hero, Left < 1400. ? FPalmPoliceOrder::Walk : FPalmPoliceOrder::Run); }
        return;
    }
    if (!Hero.IsPlayerControlled()) return;             // found, and he sits in a car: the next thought of each of them sees to that
    if (bGuns && !(bGivesUp && bTakes)) return Fight(M, Hero, Now);

    // One of them takes him; the gun stays on him till then.
    M.bAsks = false;
    M.Cover = FPalmCover();
    if (bTakes)
    {
        Set(M, EPalmDuty::Arrest, Now);
        if (!bGuns) return;                             // with one star as it always was: APalmPed runs to him
        bool Around = false;
        int32 Probes = 0;
        const FVector LastOrder = P.Goal;
        FVector NextStep = Him;
        const bool Short = PalmArrestWalk::Approach(P, Hero, Him, NextStep, Around, Probes);
        Sweeps += Probes;
        if (Short)
        {
            P.Phase = 0.f;
            P.Goal = NextStep;
            P.StopsAt = Around ? 9.f : 99.f;
            const double Room = FMath::Max(0., FVector::Dist2D(Here, NextStep) - P.StopsAt);
            P.GetCharacterMovement()->MaxWalkSpeed = FMath::Min(StepOf(P), float(92.+2.*Room));
            if (!Around) Aside(M, NextStep);
        }
        else Go(M, Him, 115.f, StepOf(P), Now);
        if (Probes && (!LastOrder.Equals(P.Goal, 20.) || Now-M.Since<.2))
        {
            UE_LOG(LogTemp,Display,TEXT("PALM_REACH who=%d at=(%.0f,%.0f) goal=(%.0f,%.0f) gap=%.0f sees=%d path=%s queries=%d t=%.2f"),
                P.GetRosterIndex(),Here.X,Here.Y,P.Goal.X,P.Goal.Y,FVector::Dist2D(Here,Him),int32(M.bSees),
                Around?TEXT("corner"):Short?TEXT("direct"):TEXT("street"),Probes,Now);
        }
        Tell(M, Hero, FPalmPoliceOrder::Walk);
        return;
    }
    // The others stand round him.
    M.Spot = Him + Out * Near1;
    Set(M, EPalmDuty::Hold, Now);
    const double Left = FVector::Dist2D(Here, M.Spot);
    M.bThere = Left < (M.bThere ? 170. : 70.);
    if (M.bThere) Halt(M); else Go(M, M.Spot, 50.f, Runs, Now);
}

bool UPalmSquad::Decide(APalmPed& Man, AGulfCharacter& Hero, APawn* Current, float Distance, bool bSees)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Hero.GetWantedLevel() <= 0) { Leave(Man); return false; }      // taken a moment ago
    Player = &Hero;
    bGuns = FPalmPoliceFire::HaveGuns(Hero);
    const bool bOnFoot = Current == &Hero;
    bSees |= SightOn() && Spots(Man, Now);
    if (!bSees && SightOn() && Now - SeenAt > 1.) Man.Goal = Hero.GetLastKnownPosition();      // whoever goes on by himself goes there and not to where he really is
    const bool bSeeks = !bOnFoot && !bSees && HuntOn() && (Hero.IsSearching() || (SightOn() && !Knows(Man, Now)));     // they do not know that he has got into a car, or into which
    if (!bOnFoot && !bSeeks)
    {
        // He drives. Whoever is near runs after him as before; from afar it is no use, he looks after him over his gun.
        const APalmVehicle* const Car = Cast<APalmVehicle>(Current);
        if (!Car || !bGuns || !bSees || Distance < 2500.f || Car->GetSpeedKmh() < 30.f) { Leave(Man); return false; }
    }
    FMan* M = Find(Man);
    if (!M)
    {
        M = &Men.AddDefaulted_GetRef();
        M->Ped = &Man;
        JoinedAt = Now;
    }
    M->bSees = bSees;
    if (bSees)
    {
        M->SawAt = SeenAt = Now;
        Him = Current->GetActorLocation();
        if (const FVector Goes = Hero.GetVelocity(); bOnFoot && Goes.SizeSquared2D() > FMath::Square(80.)) GoesTo = Goes.GetSafeNormal2D();
    }
    else if (Men.Num() == 1) Him = Hero.GetLastKnownPosition();
    M->Exposed = M->Duty == EPalmDuty::Duck && M->bThere && Man.IsCrouched() && bSees ? M->Exposed + .37f : 0.f;
    if (!bOnFoot && !bSeeks)
    {
        M->bAsks = false;
        M->Cover = FPalmCover();
        Set(*M, EPalmDuty::Look, Now);
        M->bMayFire = false;
        Halt(*M);
        Tell(*M, Hero, FPalmPoliceOrder::Aim);
        Talk.Say(Man, Hero, EPalmLine::Away);
        return true;
    }
    if (bSees && !bGreeted && Distance < 2800.f)
        bGreeted = Talk.Say(Man, Hero, Hero.GetEquippedSlot() > 0 || Hero.IsGrenadeInHand() ? EPalmLine::DropIt : EPalmLine::Stop);
    if (!Taker.IsValid() && !bGuns) Taker = &Man;
    Step(*M, Hero, Now);
    return bGuns || Taker.Get() != &Man || Hero.IsSearching() || (HuntOn() && M->Duty == EPalmDuty::Search);
}

// Who comes from which side. The one who already stands farthest to the left gets the place farthest to the left, so nobody crosses another one's way.
void UPalmSquad::Plan(const AGulfCharacter& Hero, double Now)
{
    TArray<int32, TInlineAllocator<8>> Close;
    FVector Middle = FVector::ZeroVector;
    for (int32 I = 0; I < Men.Num(); ++I)
    {
        const FVector P = Men[I].Ped->GetActorLocation();
        if (FVector::DistSquared2D(P, Him) > FMath::Square(5000.)) { Men[I].Bearing = 0.f; continue; }
        Close.Add(I);
        Middle += (P - Him).GetSafeNormal2D();          // each counts the same, however far away he is
    }
    if (Close.IsEmpty()) { PlannedFor = 0; return; }
    if (Close.Num() == PlannedFor && FVector::DistSquared2D(Him, AxisAt) < FMath::Square(1200.) && Now - PlannedAt < 15.) return;
    const FVector Was = Axis;
    Axis = Middle.GetSafeNormal2D();
    if (Axis.IsNearlyZero()) Axis = Was.IsNearlyZero() ? FVector::ForwardVector : Was;
    AxisAt = Him;
    PlannedAt = Now;
    PlannedFor = Close.Num();
    Close.Sort([&](int32 A, int32 B) { return SideOf(Him, Axis, Men[A].Ped->GetActorLocation()) < SideOf(Him, Axis, Men[B].Ped->GetActorLocation()); });
    const int32 Row = FMath::Min(Close.Num(), MostSides) - 1;
    FString Said;
    for (int32 I = 0; I < Close.Num(); ++I)
    {
        FMan& M = Men[Close[I]];
        const float Old = M.Bearing;
        M.Bearing = Sides[Row][FMath::Min(I, Row)];
        if (M.Duty == EPalmDuty::Move && FMath::Abs(M.Bearing - Old) > 30.f) { M.AskAt = 0.; Ask(M, Now); }      // on his way to a side that is another one's now
        Said += FString::Printf(TEXT("%s%.0f"), I ? TEXT("/") : TEXT(""), Men[Close[I]].Bearing);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD plan men=%d level=%d him=(%.0f,%.0f) axis=%.0f bearings=%s t=%.2f"), Close.Num(), Hero.GetWantedLevel(), Him.X, Him.Y, Axis.Rotation().Yaw, *Said, Now);
}

// Who may shoot: only so many at a time, and in turn.
void UPalmSquad::Turns(const AGulfCharacter& Hero, double Now)
{
    const int32 Level = Hero.GetWantedLevel();
    // Eye-height awareness and a clear firing line are separate tests.
    // A hood or a colleague can block the gun even during a valid peek.
    // Keep the impact on a suddenly closed gap, then offer another angle.
    for (FMan& M : Men)
    {
        if (!M.Ped.IsValid() || !bGuns || bGivesUp || Hero.IsSearching() || !Hero.IsPlayerControlled() ||
            !M.bThere || (M.Duty!=EPalmDuty::Hold && M.Duty!=EPalmDuty::Peek) || Now-M.SawAt>.8)
        {
            M.ObstructedAt = -1.;
            continue;
        }
        if (Now < M.MuzzleTestAt) continue;
        M.MuzzleTestAt = Now + .19;
        FVector Muzzle;
        if (!FPalmPoliceFire::Muzzle(*M.Ped,Muzzle)) { M.ObstructedAt = -1.; continue; }
        FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmSquadFiringLane),false,M.Ped.Get());
        Q.AddIgnoredActor(&Hero);
        const FVector Shoulder = M.Ped->GetActorLocation()+FVector(0.,0.,44.);
        const bool Shut = GetWorld()->LineTraceTestByChannel(Shoulder,Muzzle,ECC_Visibility,Q)
            || GetWorld()->LineTraceTestByChannel(Muzzle,Him+FVector(0.,0.,30.),ECC_Visibility,Q);
        if (!Shut) M.ObstructedAt = -1.;
        else if (M.ObstructedAt<0.) M.ObstructedAt = Now;
    }
    const auto Fit = [&](const FMan& M, bool bAlsoWalks)
    {
        const bool bStands = (M.Duty == EPalmDuty::Hold || M.Duty == EPalmDuty::Peek) && M.bThere;
        const bool bWalks = bAlsoWalks && M.Duty == EPalmDuty::Move && M.Ped->GetRole() == EPalmRole::Swat;
        if (M.ObstructedAt>=0. && Now-M.ObstructedAt>.34) return false;
        return (bStands || bWalks) && !M.bShy && Now - M.SawAt < .8 && FPalmPoliceFire::Rounds(*M.Ped) > 0 && !FPalmPoliceFire::IsReloading(*M.Ped);
    };
    int32 Room = !bGuns || bGivesUp || Now < HoldFireUntil || Hero.IsSearching() ? 0 : Level >= 4 ? 3 : Level == 3 ? 2 : 1;
    if (Room > 0 && Now >= TurnsAt)
    {
        TurnsAt = Now + FMath::FRandRange(2.5, 4.);
        for (FMan& M : Men) M.bMayFire = false;
    }
    for (FMan& M : Men)
    {
        M.bMayFire = M.bMayFire && Room > 0 && Fit(M, true);
        Room -= M.bMayFire;
    }
    for (int32 Pass = 0; Pass < 2; ++Pass)
        while (Room > 0)
        {
            FMan* Best = nullptr;
            for (FMan& M : Men) if (!M.bMayFire && Fit(M, Pass > 0) && (!Best || M.FiredAt < Best->FiredAt)) Best = &M;
            if (!Best) break;
            Best->bMayFire = true;
            Best->FiredAt = Now;
            --Room;
        }
}

void UPalmSquad::Think(AGulfCharacter& Hero, double Now)
{
    const int32 Level = Hero.GetWantedLevel();
    const bool bSearching = Hero.IsSearching();
    Him = !bSearching && Now - SeenAt < 1. ? Hero.GetActorLocation() : Hero.GetLastKnownPosition();
    // For a moment they reckon on from there; what those in the cars have seen counts for them too.
    if (FPalmBelief::On()) if (const FPalmBelief& B = FPalmBelief::Of(*GetWorld()); B.How != FPalmBelief::EHow::Nobody) Him = B.At;
    Plan(Hero, Now);

    // The four-star arrival used to rule out an arrest entirely. Require
    // a full stop at high heat. Keep the three-second cooling-off period
    // even if the player puts the gun away immediately after a shot. This
    // decision is visual and must still work when dialogue is disabled.
    const bool bHigh = Level >= 4;
    const bool bMild = Hero.IsPlayerControlled() && bGuns && !bSearching && Now-SeenAt < .8 &&
        Hero.CanYieldToPolice(Now) && Hero.GetVelocity().Size() < (bHigh ? 42. : 166.);
    if (bMild) HoldFireUntil = FMath::Max(HoldFireUntil, Now + .28);
    Quiet = bMild ? Quiet + Beat : 0.f;
    const bool bWas = bGivesUp;
    bGivesUp = Quiet >= (bHigh ? 1.4f : 1.2f);
    if (bWas && !bGivesUp) HoldFireUntil = Now + (Hero.CanYieldToPolice(Now) ? .7 : .16);
    if (bWas != bGivesUp) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD gives_up=%d t=%.2f"), bGivesUp ? 1 : 0, Now);

    if (bGivesUp || !bGuns)
    {
        // The nearest one; another only when he is much nearer.
        const APalmPed* const Old = Taker.Get();
        APalmPed* Best = nullptr;
        double Least = MAX_dbl;
        for (const FMan& M : Men)
        {
            const double Blind = bGivesUp && (!M.bSees || Now-M.SawAt > .65) ? 480. : 0.;
            const double Away = FVector::Dist2D(M.Ped->GetActorLocation(), Him) + Blind - (M.Ped.Get() == Old ? 200. : 0.);
            if (Away < Least) { Least = Away; Best = M.Ped.Get(); }
        }
        Taker = Best;
    }
    else Taker = nullptr;
    Turns(Hero, Now);

    if (bGivesUp && !bWas && Taker.IsValid() && FPalmSquadTalk::On()) Talk.Say(*Taker, Hero, EPalmLine::HandsUp);
    if (bSearching != bSearched)
    {
        bSearched = bSearching;
        Places.Reset();
        if (bSearching && SearchOn() && !HuntOn()) BeginSearch(Hero, Now);
        if (!bSearching) HoldFireUntil = Now + .7;
        Call(bSearching ? EPalmLine::Lost : EPalmLine::There, Hero);
    }
    if (Level >= 3 && LevelWas < 3) Call(EPalmLine::Backup, Hero);
    LevelWas = Level;
    if (bGuns && !bSearching && !bGivesUp && Hero.GetEquippedSlot() > 0 && Now > NagAt && Now - SeenAt < 1.)
    {
        if (NagAt > 0.) Call(EPalmLine::DropIt, Hero);
        NagAt = Now + FMath::FRandRange(9., 14.);
    }

    if (Now > ToldAt && Men.Num() > 1)
    {
        double Least = MAX_dbl;
        int32 Shoots = 0;
        for (int32 I = 0; I < Men.Num(); ++I)
        {
            Shoots += Men[I].bMayFire;
            for (int32 J = I + 1; J < Men.Num(); ++J) Least = FMath::Min(Least, FVector::Dist2D(Men[I].Ped->GetActorLocation(), Men[J].Ped->GetActorLocation()));
        }
        ToldAt = Now + 2.;
        UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD apart least=%.0f men=%d fire=%d level=%d t=%.2f"), Least, Men.Num(), Shoots, Level, Now);
    }
}

void UPalmSquad::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const uint64 Began = FPlatformTime::Cycles64();
    Watch(GetWorld()->GetTimeSeconds());
    Scan(DeltaSeconds, GetWorld()->GetTimeSeconds());
    if (!Rests.IsEmpty()) KeepRest(GetWorld()->GetTimeSeconds());
    Torches(DeltaSeconds);
    bool bFell = bManFell;
    bManFell = false;
    if (Men.IsEmpty()) { if (bGreeted || bSearched) { Places.Reset(); Grenades.Reset(); bGreeted = bSearched = bGivesUp = false; LevelWas = 0; NagAt = 0.; Quiet = 0.f; Taker = nullptr; } ListenIdly(GetWorld()->GetTimeSeconds()); return; }
    Lookers.Reset();                                    // they have something better to do now
    AGulfCharacter* const Hero = Player.Get();
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bOver = CVarSquad.GetValueOnGameThread() == 0 || !Hero || Hero->IsDead() || Hero->GetWantedLevel() <= 0;
    for (int32 I = Men.Num() - 1; I >= 0; --I)
    {
        const APalmPed* const P = Men[I].Ped.Get();
        if (!bOver && P && P->IsAvailable() && P->bChasing && !P->IsHidden() && !P->bAsked) continue;
        bFell |= P && !P->IsAvailable();
        Forget(I);
    }
    if (Men.IsEmpty() || !Hero) return;
    if (bFell)
    {
        Call(EPalmLine::ManDown, *Hero);
        PlannedFor = 0;
    }
    const bool bHunts = HuntOn() && (Hero->IsSearching() || Men.ContainsByPredicate([](const FMan& M) { return M.Duty == EPalmDuty::Search; }));
    if (Hero->IsPlayerControlled() || bHunts)           // in a car the officers think for themselves, unless they have lost it
    {
        bGuns = FPalmPoliceFire::HaveGuns(*Hero);
        if (Now >= ThinkAt) { ThinkAt = Now + Beat; Think(*Hero, Now); }
        if (Now >= StepAt) { StepAt = Now + .1; Listen(*Hero, Now); for (FMan& M : Men) Step(M, *Hero, Now); }
        if (bHunts) Survey(DeltaSeconds);
        else if (Hero->IsSearching() && SearchOn()) CheckPlaces();
        for (int32 I = 0; I < Men.Num(); ++I)
        {
            Next = (Next + 1) % Men.Num();
            if (!Men[Next].bAsks) continue;
            Look(Men[Next], *Hero, Now);
            break;
        }
        // With no gun to point nobody else turns them to him while they stand.
        if (!bGuns || bHunts)
            for (const FMan& M : Men)
                if (const bool bLooks = M.Duty == EPalmDuty::Search && SearchOn(); (M.Duty == EPalmDuty::Hold || bLooks) && M.bThere && (!bGuns || (bLooks && M.bLow)))
                    M.Ped->SetActorRotation(FRotator(0., FMath::FixedTurn(M.Ped->GetActorRotation().Yaw, ((bLooks ? M.LooksAt : Him) - M.Ped->GetActorLocation()).Rotation().Yaw, 260. * DeltaSeconds), 0.));
#if ENABLE_DRAW_DEBUG
        if (CVarSquadDraw.GetValueOnGameThread() != 0) Draw(*Hero);
#endif
    }

    const float Ms = float(FPlatformTime::ToMilliseconds64(FPlatformTime::Cycles64() - Began));
    Worst = FMath::Max(Worst, Ms);
    Spent += Ms;
    ++Frames;
    if (Now < CostAt) return;
    if (CostAt > 0. && Now < CostAt + 5.) UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD think ms=%.3f worst=%.3f sweeps=%d men=%d t=%.2f"), Spent / Frames, Worst, Sweeps, Men.Num(), Now);
    CostAt = Now + 5.;
    Worst = Spent = 0.f;
    Frames = Sweeps = 0;
}

void UPalmSquad::Draw(const AGulfCharacter& Hero) const
{
#if ENABLE_DRAW_DEBUG
    for (const FMan& M : Men)
    {
        const FVector Here = M.Ped->GetActorLocation();
        const FColor Shade = M.bMayFire ? FColor::Red : M.Duty == EPalmDuty::Move ? FColor::Yellow : FColor::Green;
        DrawDebugLine(GetWorld(), Here, M.Spot, Shade);
        DrawDebugCircle(GetWorld(), M.Spot - FVector(0., 0., 85.), 40.f, 16, Shade, false, -1.f, 0, 2.f, FVector::ForwardVector, FVector::RightVector, false);
        DrawDebugString(GetWorld(), FVector(0., 0., 110.), FString::Printf(TEXT("%d %s"), M.Ped->GetRosterIndex(), Duties[int32(M.Duty)]), M.Ped.Get(), Shade, 0.f);
    }
    DrawDebugLine(GetWorld(), Him, Him + Axis * 600., FColor::Cyan);
#endif
}

void UPalmSquad::Try(int32 Number, int32 Stars, bool bSwat)
{
    UWorld* const World = GetWorld();
    const APlayerController* const PC = World->GetFirstPlayerController();
    // Possession moves to the car while the driver stays seated. Staging
    // an encounter from the road must still reach the same wanted system.
    APawn* const OccupiedPawn = PC ? PC->GetPawn() : nullptr;
    const APalmVehicle* const Car = Cast<APalmVehicle>(OccupiedPawn);
    if (Car && Car->GetVehicleKind() != EPalmVehicleKind::Car) return;
    AGulfCharacter* const Hero = Car ? Cast<AGulfCharacter>(Car->GetDriverCharacter()) : Cast<AGulfCharacter>(OccupiedPawn);
    if (!Hero) return;
    TArray<APalmPed*> Police;
    for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(World))
        if (APalmPed* const P = Cast<APalmPed>(Each.Get()); P && P->IsOfficer() && P->IsAvailable() && !P->IsHidden() && !P->bAsked) Police.Add(P);
    const EPalmRole First = bSwat ? EPalmRole::Swat : EPalmRole::Officer;
    Police.StableSort([First](const APalmPed& A, const APalmPed& B) { return (A.GetRole() == First) > (B.GetRole() == First); });
    Number = FMath::Clamp(Number, 1, 8);
    const FVector Here = OccupiedPawn->GetActorLocation(), Ahead = OccupiedPawn->GetActorForwardVector().GetSafeNormal2D();
    int32 Put = 0;
    for (int32 I = 0; I < Police.Num() && Put < Number; ++I)
    {
        const double Turn = Number > 1 ? -28. + 56. * Put / (Number - 1) : 0.;
        for (const double Aside : { 0., 8., -8., 16., -16. })
        {
            const FVector Way = Turned(Ahead, Turn + Aside);
            const FVector Place = PalmAction::Floor(World, Here + Way * (Put % 2 ? 2300. : 1700.), 94.f, Police[I]);
            if (FMath::Abs(Place.Z - Here.Z) > 120. || PalmSquadCover::IsCar(*World, Place) || !Police[I]->TeleportTo(Place, (-Way).Rotation())) continue;
            Police[I]->GetCharacterMovement()->StopMovementImmediately();
            Police[I]->ThinkTimer = .05f * Put;
            ++Put;
            break;
        }
    }
    constexpr float Heat[] = { 15.f, 45.f, 110.f, 200.f, 320.f };
    Hero->ReportCrime(Heat[FMath::Clamp(Stars, 1, 5) - 1]);
    UE_LOG(LogTemp, Display, TEXT("PALM_SQUAD try asked=%d put=%d of=%d level=%d"), Number, Put, Police.Num(), Hero->GetWantedLevel());
}
