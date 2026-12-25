#include "PalmTurns.h"

#include "AI/NavigationSystemBase.h"
#include "Animation/SkeletalMeshActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"
#include "Misc/DelayedAutoRegister.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"

namespace PalmTurnsDesk
{
TAutoConsoleVariable<int32> CVarTurns(TEXT("palm.Turns"), 1, TEXT("1 = cars that nobody sees take turns, and the engine leaves out four things nobody sees. 0 = everybody works in every frame, as before."));
TAutoConsoleVariable<int32> CVarCars(TEXT("palm.Turns.Cars"), 1, TEXT("1 = cars far off or out of the picture go in longer steps and not in every frame. 0 = all of them in every frame."));
TAutoConsoleVariable<float> CVarBudget(TEXT("palm.Turns.Budget"), 1000.f, TEXT("Microseconds a frame for those who take turns. Who comes when they are spent waits for the next frame, but never longer than an eighth of a second. 0 = no limit."));
TAutoConsoleVariable<int32> CVarNav(TEXT("palm.Turns.Nav"), 1, TEXT("1 = moving things are not looked up in the engine's books for finding a way, which this game never asks. 0 = they are."));
TAutoConsoleVariable<int32> CVarPhysics(TEXT("palm.Turns.Physics"), 1, TEXT("1 = the game thread does the physics by itself. 0 = it hands them to other threads and waits, as the engine does it."));
TAutoConsoleVariable<int32> CVarCloth(TEXT("palm.Turns.Cloth"), 1, TEXT("1 = the cloth of flags stands still while it is not in the picture. 0 = it always moves."));
TAutoConsoleVariable<int32> CVarIdle(TEXT("palm.Turns.Idle"), 1, TEXT("1 = cameras that came with the map and that nobody looks through do not tick. 0 = they do."));

constexpr double Metre = 100.;
constexpr double NearHim = 25. * Metre;             // about the player: he may be run over there, or run into it
constexpr double SeenWell = 60. * Metre, SeenFar = 220. * Metre;
constexpr double AsideNear = 40. * Metre, AsideFar = 90. * Metre;
constexpr double FlagsTo = 160. * Metre;            // further off nobody sees a flag move
constexpr float LongestWait = .125f;                // seconds
constexpr int32 AFew = 12;                          // with fewer than these nobody takes turns: there is nothing to save, and somebody has to keep the clock of the traffic going

struct FEye
{
    uint64 Frame = 0;
    bool bThere = false;
    FVector At = FVector::ZeroVector, Fwd = FVector::ForwardVector, Right = FVector::RightVector, Up = FVector::UpVector, Him = FVector::ZeroVector;
    double Half = .7, Lens = 1.;

    bool Sees(const FVector& P, double Reach, double Margin) const
    {
        const double H = FMath::Min(Half + Margin, 1.48), V = FMath::Min(FMath::Atan(FMath::Tan(Half) * .5625) + Margin, 1.48);
        const FVector To = P - At;
        const double Ahead = FVector::DotProduct(To, Fwd);
        return Ahead > -Reach && FMath::Abs(FVector::DotProduct(To, Right)) * FMath::Cos(H) - Ahead * FMath::Sin(H) < Reach
            && FMath::Abs(FVector::DotProduct(To, Up)) * FMath::Cos(V) - Ahead * FMath::Sin(V) < Reach;
    }
};

struct FOwed { float Dt = 0.f; uint64 Frame = 0; bool bNext = false; };        // bNext: it was his turn, and the frame had nothing left
struct FTally { int32 Frames = 0, Full = 0, Coarse = 0, Waits = 0, Late = 0; double Us = 0., MostUs = 0.; };

// The names of the map's own flags and cameras are nobody's business here: they are found by what they are, and by having come with the map.
struct FDesk
{
    TWeakObjectPtr<const UWorld> World;
    FEye Eye;
    uint64 Frame = 0;
    int32 Asked = 0, AskedBefore = 0;
    double SpentUs = 0.;
    TMap<uint32, FOwed> Owed;
    TArray<TWeakObjectPtr<ACameraActor>> Resting;
    TArray<TPair<TWeakObjectPtr<USkeletalMeshComponent>, bool>> Flags;          // bool: it stands still, and we have stopped it
    int32 Still = 0;
    double LookAt = 0., FindAt = 0., SayAt = 0.;
    FTally Now;
    bool bPhysics = false;                          // of this world: we do it by ourselves
    Chaos::EThreadingModeTemp PhysicsWas = Chaos::EThreadingModeTemp::TaskGraph;
} Desk;

bool bNavOff = false;                               // of the whole program, not of a world
FNavigationSystem::FSceneComponentBasedSignature MovedWas;
FNavigationSystem::FActorComponentBasedSignature DataWas;

bool On(const TAutoConsoleVariable<int32>& Var) { return CVarTurns.GetValueOnGameThread() != 0 && Var.GetValueOnGameThread() != 0; }

// The engine calls these two for every part that moves. They belong to the base of all the systems that find ways, for the use of its children.
struct FWays : public UNavigationSystemBase
{
    static FNavigationSystem::FSceneComponentBasedSignature& Moved() { return OnComponentTransformChangedDelegate(); }
    static FNavigationSystem::FActorComponentBasedSignature& Data() { return UpdateComponentDataDelegate(); }
};

void Ways(bool bOff)
{
    if (bOff == bNavOff) return;
    bNavOff = bOff;
    if (bOff)
    {
        MovedWas = FWays::Moved();
        DataWas = FWays::Data();
        FWays::Moved().BindLambda([](USceneComponent&) {});         // the engine calls them without asking whether anybody listens
        FWays::Data().BindLambda([](UActorComponent&) {});
        return;
    }
    FWays::Moved() = MovedWas;
    FWays::Data() = DataWas;
}

void Physics(UWorld& World, bool bOurs)
{
    if (bOurs == Desk.bPhysics) return;
    FPhysScene* const Scene = World.GetPhysicsScene();
    Chaos::FPhysicsSolver* const Solver = Scene ? Scene->GetSolver() : nullptr;
    if (!Solver) return;
    if (bOurs) Desk.PhysicsWas = Solver->GetThreadingMode();
    Solver->SetThreadingMode_External(bOurs ? Chaos::EThreadingModeTemp::SingleThread : Desk.PhysicsWas);       // waits for what is still under way
    Desk.bPhysics = bOurs;
}

FEye& Look(const UWorld& World)
{
    FEye& Eye = Desk.Eye;
    if (Eye.Frame == GFrameCounter) return Eye;
    Eye.Frame = GFrameCounter;
    const APlayerController* const PC = World.GetFirstPlayerController();
    const APlayerCameraManager* const Lens = PC ? PC->PlayerCameraManager.Get() : nullptr;
    Eye.bThere = Lens != nullptr;
    if (!Lens) return Eye;
    const FRotationMatrix Way(Lens->GetCameraRotation());
    Eye.At = Lens->GetCameraLocation();
    Eye.Fwd = Way.GetScaledAxis(EAxis::X); Eye.Right = Way.GetScaledAxis(EAxis::Y); Eye.Up = Way.GetScaledAxis(EAxis::Z);
    Eye.Half = FMath::DegreesToRadians(FMath::Clamp(double(Lens->GetFOVAngle()), 5., 160.)) * .5;
    Eye.Lens = FMath::Max(1., .7 / FMath::Tan(Eye.Half));           // 1 for the lens of the game and for wider ones
    const APawn* const Him = PC->GetPawn();
    Eye.Him = Him ? Him->GetActorLocation() : Eye.At;
    return Eye;
}

void Rest(const UWorld& World, bool bRest)
{
    const APlayerController* const PC = World.GetFirstPlayerController();
    const AActor* const Shown = PC ? PC->GetViewTarget() : nullptr;
    const auto Wake = [](ACameraActor& Camera)
    {
        Camera.SetActorTickEnabled(true);
        if (UCameraComponent* const Its = Camera.GetCameraComponent()) Its->SetComponentTickEnabled(true);
    };
    for (int32 I = Desk.Resting.Num() - 1; I >= 0; --I)
    {
        ACameraActor* const Camera = Desk.Resting[I].Get();
        if (Camera && bRest && Camera != Shown) continue;
        if (Camera) Wake(*Camera);
        Desk.Resting.RemoveAtSwap(I);
    }
    if (!bRest) return;
    for (TActorIterator<ACameraActor> It(&World); It; ++It)
    {
        UCameraComponent* const Its = It->GetCameraComponent();
        if (*It == Shown || !It->HasAnyFlags(RF_WasLoaded) || !It->IsActorTickEnabled() || !Its || !Its->IsComponentTickEnabled()) continue;
        It->SetActorTickEnabled(false);
        Its->SetComponentTickEnabled(false);
        Desk.Resting.Add(*It);
    }
}

void FindFlags(const UWorld& World)
{
    for (TActorIterator<ASkeletalMeshActor> It(&World); It; ++It)
    {
        USkeletalMeshComponent* const Cloth = It->GetSkeletalMeshComponent();
        if (!Cloth || !It->HasAnyFlags(RF_WasLoaded) || !Cloth->IsComponentTickEnabled() || !Cloth->CanSimulateClothing()) continue;
        if (!Desk.Flags.ContainsByPredicate([Cloth](const auto& Row) { return Row.Key.Get() == Cloth; })) Desk.Flags.Emplace(Cloth, false);
    }
}

void Wave(const UWorld& World, bool bSave)
{
    const FEye& Eye = Look(World);
    Desk.Still = 0;
    for (int32 I = Desk.Flags.Num() - 1; I >= 0; --I)
    {
        USkeletalMeshComponent* const Cloth = Desk.Flags[I].Key.Get();
        if (!Cloth) { Desk.Flags.RemoveAtSwap(I); continue; }
        bool& bStill = Desk.Flags[I].Value;
        const FBoxSphereBounds& Room = Cloth->Bounds;
        const double Reach = Room.SphereRadius + 100., Away = FVector::Dist(Eye.At, Room.Origin) - Reach;
        const bool bRest = bSave && Eye.bThere && Away > 12. * Metre && (Away > FlagsTo * Eye.Lens || !Eye.Sees(Room.Origin, Reach, .2));
        if (bRest != bStill)
        {
            bStill = bRest;
            Cloth->SetComponentTickEnabled(!bRest);             // the cloth goes with it, and keeps the folds it has
            if (!bRest) Cloth->ResumeClothingSimulation();      // from where it hangs, and not in one jump over the time that has passed
        }
        Desk.Still += bStill ? 1 : 0;
    }
}

void Say(const UWorld& World)
{
    const FTally& T = Desk.Now;
    const float Frames = float(FMath::Max(1, T.Frames));
    int32 Beat[4] = {};                             // who works in which of four frames: much the same in each, or every fourth frame is a long one
    for (const TPair<uint32, FOwed>& Each : Desk.Owed) ++Beat[Each.Key & 3];
    UE_LOG(LogTemp, Display, TEXT("PALM_TURNS t=%.0f on=%d nav_left_out=%d physics_here=%d cameras_resting=%d flags=%d still=%d asked=%d full=%.1f coarse=%.1f waits=%.1f late=%.2f work_us=%.0f most_us=%.0f budget_us=%.0f owed=%d beat=%d/%d/%d/%d"),
        World.GetTimeSeconds(), CVarTurns.GetValueOnGameThread(), bNavOff ? 1 : 0, Desk.bPhysics ? 1 : 0, Desk.Resting.Num(), Desk.Flags.Num(), Desk.Still, Desk.AskedBefore,
        T.Full / Frames, T.Coarse / Frames, T.Waits / Frames, T.Late / Frames, T.Us / Frames, T.MostUs, CVarBudget.GetValueOnGameThread(), Desk.Owed.Num(), Beat[0], Beat[1], Beat[2], Beat[3]);
}

void NewFrame()
{
    if (Desk.Frame == GFrameCounter) return;
    if (Desk.Asked > 0)
    {
        ++Desk.Now.Frames;
        Desk.Now.Us += Desk.SpentUs;
        Desk.Now.MostUs = FMath::Max(Desk.Now.MostUs, Desk.SpentUs);
    }
    Desk.Frame = GFrameCounter;
    Desk.AskedBefore = Desk.Asked;
    Desk.Asked = 0;
    Desk.SpentUs = 0.;
}

void Pass(UWorld* World, ELevelTick Tick, float)
{
    if (!World || !World->IsGameWorld() || Tick != LEVELTICK_All) return;
    if (Desk.World.Get() != World) { Desk = FDesk(); Desk.World = World; }
    NewFrame();
    Ways(On(CVarNav));
    Physics(*World, On(CVarPhysics));
    const double Now = FPlatformTime::Seconds();
    if (Now >= Desk.FindAt)
    {
        // Pieces of the map may still be on their way when it begins.
        Desk.FindAt = Now + (World->GetTimeSeconds() < 30. ? 1. : 10.);
        FindFlags(*World);
        Rest(*World, On(CVarIdle));
        for (auto It = Desk.Owed.CreateIterator(); It; ++It) if (GFrameCounter - It->Value.Frame > 600) It.RemoveCurrent();
    }
    if (Now >= Desk.LookAt)
    {
        Desk.LookAt = Now + .1;
        Wave(*World, On(CVarCloth));
        // At once when he asks for it, and when somebody looks through one of them after all.
        if (Desk.Resting.Num())
        {
            const APlayerController* const PC = World->GetFirstPlayerController();
            const AActor* const Shown = PC ? PC->GetViewTarget() : nullptr;
            if (!On(CVarIdle) || Desk.Resting.ContainsByPredicate([Shown](const TWeakObjectPtr<ACameraActor>& Each) { return Each.Get() == Shown && Shown; })) Rest(*World, On(CVarIdle));
        }
        else if (On(CVarIdle)) Desk.FindAt = FMath::Min(Desk.FindAt, Now + 1.);
    }
    if (Desk.SayAt <= 0.) Desk.SayAt = Now + 8.;
    if (Now >= Desk.SayAt)
    {
        Desk.SayAt = Now + 20.;
        Say(*World);
        Desk.Now = FTally();
    }
}

FAutoConsoleCommandWithWorldAndArgs CmdReport(TEXT("palm.Turns.Report"), TEXT("Writes a line to the log: who takes turns, how long their work takes in a frame, and what is left out."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World) { if (World && Desk.World.Get() == World) Say(*World); }));

FDelayedAutoRegisterHelper GStart(EDelayedRegisterRunPhase::EndOfEngineInit, []
{
    if (IsRunningGame()) FWorldDelegates::OnWorldPreActorTick.AddStatic(&Pass);
});
}

PalmTurns::EStep PalmTurns::Take(const AActor& Who, float Reach, bool bWatched, float& Dt)
{
    using namespace PalmTurnsDesk;
    const UWorld* const World = Who.GetWorld();
    if (!World || Desk.World.Get() != World || Dt <= 0.f) return EStep::Full;
    NewFrame();
    ++Desk.Asked;
    const uint32 Id = Who.GetUniqueID();
    int32 Every = 1;
    bool bCoarse = false;
    if (!bWatched && Desk.AskedBefore >= AFew && On(CVarCars) && !FApp::UseFixedTimeStep())
    {
        const FEye& Eye = Look(*World);
        const FVector At = Who.GetActorLocation();
        if (Eye.bThere && FVector::DistSquared(At, Eye.Him) > FMath::Square(NearHim + Reach))
        {
            const double Away = FMath::Max(0., FVector::Dist(At, Eye.At) - Reach) / Eye.Lens;
            if (Eye.Sees(At, Reach, .12))
            {
                bCoarse = Away > SeenWell;
                Every = Away > SeenFar ? 2 : 1;
            }
            else
            {
                bCoarse = true;
                Every = Away < AsideNear ? 1 : Away < AsideFar ? 2 : 4;
            }
        }
    }
    FOwed* Mine = Desk.Owed.Find(Id);
    if (Mine && GFrameCounter - Mine->Frame > 8) *Mine = FOwed();       // he has slept since, or somebody else has got his number: that time is nobody's
    const float Waited = Mine ? Mine->Dt : 0.f;
    if (bCoarse && Waited + Dt < LongestWait)
    {
        const bool bNotYet = (uint32(GFrameCounter) + Id) % uint32(Every) != 0 && !(Mine && Mine->bNext);
        const float Budget = CVarBudget.GetValueOnGameThread();
        const bool bSpent = !bNotYet && Budget > 0.f && Desk.SpentUs > Budget;
        if (bNotYet || bSpent)
        {
            if (!Mine) Mine = &Desk.Owed.Add(Id);
            Mine->Dt = Waited + Dt;
            Mine->Frame = GFrameCounter;
            Mine->bNext = bSpent;
            ++Desk.Now.Waits;
            if (bSpent) ++Desk.Now.Late;
            return EStep::Wait;
        }
    }
    if (Mine)
    {
        Dt += Mine->Dt;
        Mine->Dt = 0.f;
        Mine->Frame = GFrameCounter;
        Mine->bNext = false;
    }
    if (bCoarse) ++Desk.Now.Coarse; else ++Desk.Now.Full;
    return bCoarse ? EStep::Coarse : EStep::Full;
}

PalmTurns::FWork::FWork() : Began(FPlatformTime::Cycles64()) {}
PalmTurns::FWork::~FWork() { PalmTurnsDesk::Desk.SpentUs += (FPlatformTime::Cycles64() - Began) * FPlatformTime::GetSecondsPerCycle64() * 1.e6; }

bool PalmTurns::Sees(const UWorld* World, const FVector& At, float Reach, float Margin)
{
    using namespace PalmTurnsDesk;
    if (!World) return false;
    const FEye& Eye = Look(*World);
    return Eye.bThere && Eye.Sees(At, Reach, Margin);
}
