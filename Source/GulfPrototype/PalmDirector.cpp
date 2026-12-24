#include "PalmDirector.h"
#include "GulfCharacter.h"
#include "PalmCityState.h"
#include "PalmController.h"
#include "PalmLens.h"
#include "PalmMap.h"
#include "PalmRoster.h"
#include "PalmVehicle.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "ContentStreaming.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmDirector, Log, All);

using namespace PalmShots;

namespace
{
TAutoConsoleVariable<int32> CVarShots(TEXT("palm.Shots"), 1, TEXT("1 = while he plays by himself a director chooses the pictures: ten ways to film him, each tried out before the cut. 0 = the four simple ones."));

constexpr double Early = 1.2;           // so long before a cut it begins to think about the next picture
constexpr int32 Rays = 6, UrgentRays = 14;
}

bool UPalmDirector::Follow(APlayerController& PC, const AActor& InHim, bool bDrives, bool bMay)
{
    UPalmDirector* const Self = Of(PC.GetWorld());
    if (!Self) return false;
    if (CVarShots.GetValueOnGameThread() == 0)
    {
        if (Self->bFilms) Self->Home(PC, TEXT("off"), 3.);
        return false;
    }
    Self->Asked = bMay ? &InHim : nullptr;
    Self->bAskedCar = bDrives;
    Self->AskedFrame = GFrameCounter;
    if (!bMay && !Self->Only.IsValid() && Self->bFilms) Self->Home(PC, TEXT("game"), 3.);
    return true;
}

void UPalmDirector::Leave(APlayerController& PC)
{
    UPalmDirector* const Self = Of(PC.GetWorld());
    if (!Self) return;
    Self->Asked = nullptr;
    Self->Only = nullptr;
    if (Self->bFilms) Self->Home(PC, TEXT("game"), 3.);
}

bool UPalmDirector::Try(EKind Kind, const FString& Who)
{
    APlayerController* const PC = GetWorld()->GetFirstPlayerController();
    const APawn* const Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn || Kind == EKind::Count || CVarShots.GetValueOnGameThread() == 0) return false;
    const AActor* Best = nullptr;
    double Least = FMath::Square(7000.);
    const auto Nearer = [&](const AActor* Each)
    {
        const double Away = FVector::DistSquared2D(Each->GetActorLocation(), Pawn->GetActorLocation());
        if (Away < Least) { Least = Away; Best = Each; }
    };
    if (Who == TEXT("car"))
    {
        for (const float Quick : {24.f, 8.f})       // one that is well under way, if there is one
            if (!Best) for (const TWeakObjectPtr<APalmVehicle>& Each : UPalmRoster::Cars(GetWorld()))
                if (const APalmVehicle* const Car = Each.Get(); Car && Car != Pawn && Car->IsInTraffic() && Car->GetSpeedKmh() > Quick) Nearer(Car);
    }
    else if (Who == TEXT("ped"))
    {
        for (const TWeakObjectPtr<ACharacter>& Each : UPalmRoster::People(GetWorld()))
            if (const ACharacter* const Person = Each.Get(); Person && Person != Pawn && !Person->IsHidden() && !Cast<AGulfCharacter>(Person)) Nearer(Person);
    }
    else Best = Pawn;
    if (!Best) return false;
    Home(*PC, TEXT("asked"), 0.);           // the picture that runs would stand still while it thinks about this one
    Only = Best;
    OnlyKind = Kind;
    bOnlyDue = true;
    Failed = 0;
    return true;
}

bool UPalmDirector::Watch(const AActor& Who, bool bCar, float WorldStep)
{
    const FVector P = Who.GetActorLocation();
    const double Yaw = Who.GetActorRotation().Yaw;
    const APalmVehicle* const Ride = Cast<APalmVehicle>(&Who);
    const bool bSame = Him.Who == &Who;
    const bool bJump = bSame && FVector::DistSquared(P, Him.At) > FMath::Square(FMath::Max(900., 9000. * WorldStep));
    if (!bSame || bJump)
    {
        Him = FSubject();
        Him.Who = &Who;
        Him.bCar = bCar;
        Him.At = P;
        Him.Yaw = Yaw;
        Him.Going = Ride ? Ride->GetActorForwardVector() * Ride->GetSignedSpeed() : Who.GetVelocity();
        if (Ride) { Him.Half = Ride->GetHullExtentOld(); Him.Drop = Him.Half.Z; }
        else if (const ACharacter* const Person = Cast<ACharacter>(&Who)) Him.Drop = Person->GetSimpleCollisionHalfHeight();
        StillFor = MovesFor = WasStill = 0.;
        Plan = FPlan();
        return !bJump;
    }
    if (WorldStep > 1.e-4f)
    {
        const double Soon = 1. - FMath::Exp(-WorldStep / .14);
        Him.Going += ((P - Him.At) / WorldStep - Him.Going) * Soon;
        Him.Turning += (FMath::FindDeltaAngleDegrees(Him.Yaw, Yaw) / WorldStep - Him.Turning) * Soon;
        Him.At = P;
        Him.Yaw = Yaw;
        if (Him.Moves()) { if (MovesFor == 0.) WasStill = StillFor; MovesFor += WorldStep; StillFor = 0.; }
        else { StillFor += WorldStep; MovesFor = 0.; }
    }
    return true;
}

// Begins to look for the next picture, for so many seconds from now.
void UPalmDirector::Ask(const TCHAR* Reason, double Lead)
{
    if (const AActor* const Who = Him.Who.Get(); Who && Him.bCar)
    {
        FHitResult Floor;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmDirector), false, Who);
        if (GetWorld()->LineTraceSingleByObjectType(Floor, Him.At, Him.At - FVector(0., 0., 300.), FCollisionObjectQueryParams(ECC_WorldStatic), Query)) Him.Drop = Him.At.Z - Floor.ImpactPoint.Z;
    }
    Offer(Plan, Him, Before, Reason, FMath::Clamp(Lead, 0., Early), Only.IsValid() ? OnlyKind : EKind::Count);
    Plan.Made = Clock;
}

bool UPalmDirector::CanUse() const
{
    if (!Plan.bReady || !Plan.Found() || Clock > Plan.Made + Plan.Lead + 1.) return false;
    // It stands before him still, and he goes that way still.
    const FVector To = Plan.Chosen.From - Him.At;
    return !Plan.Chosen.bWorld || !Him.Moves() || FVector::DotProduct(To, Him.Going.GetSafeNormal2D()) > FMath::Max(300., .8 * Him.Going.Size2D());
}

void UPalmDirector::Show(const FVector& At, const FRotator& Way, float Fov, bool bCut)
{
    ACameraActor* const Its = Camera.Get();
    if (!Its) return;
    Its->SetActorLocationAndRotation(At, Way);
    Its->GetCameraComponent()->SetFieldOfView(Fov);
    if (UPalmLens* const Lens = UPalmLens::Of(GetWorld()))
    {
        FPalmLensLook Look;
        Look.FocusCm = float(FVector::Dist(At, Him.Heart()));
        Look.Blur = Rig.Shot().Blur;
        Look.Hand = Rig.Shot().Hand;
        Look.Bars = 1.f;
        Look.bCut = bCut;
        Lens->Wish(Look);
    }
}

bool UPalmDirector::CutTo(APlayerController& PC)
{
    Rig.Begin(Plan.Chosen, Him);
    FVector At = FVector::ZeroVector;
    FRotator Way = FRotator::ZeroRotator;
    float Fov = 50.f;
    if (Rig.Tick(Him, 0.f, At, Way, Fov) != nullptr) return false;
    if (!Camera.IsValid())
    {
        FActorSpawnParameters How;
        How.ObjectFlags |= RF_Transient;
        Camera = GetWorld()->SpawnActor<ACameraActor>(At, Way, How);
        if (!Camera.IsValid()) return false;
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    }
    if (AHUD* const Hud = PC.GetHUD())
    {
        if (!bFilms) bHud = Hud->bShowHUD;
        Hud->bShowHUD = false;
    }
    Show(At, Way, Fov, true);
    PC.SetViewTarget(Camera.Get());
    if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
    bFilms = true;
    bOnlyDue = false;
    PalmCity::Write(GetWorld()).bFilmed = true;
    ++Outside;
    Failed = 0;
    const EKind Kind = Plan.Chosen.Kind;
    Before.Earlier = Before.Last;
    Before.Last = Kind;
    Before.Way = (At - Him.Heart()).GetSafeNormal2D();
    const bool bSides = Kind == EKind::Kerb || Kind == EKind::Tele || Kind == EKind::Low;
    Before.Side = bSides && Him.Moves() ? FVector::CrossProduct(Him.Going.GetSafeNormal2D(), Before.Way).Z : 0.;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT cut kind=%s who=%s m=%.1f fov=%.0f s=%.1f score=%.1f why=%s"), PalmShots::Name(Kind), Him.bCar ? TEXT("car") : TEXT("walker"),
        FVector::Dist(At, Him.Heart()) * .01, Fov, Plan.Chosen.Seconds, Plan.Best, Why ? Why : TEXT("-"));
    Plan = FPlan();
    Why = nullptr;
    Urgent = 0.;
    return true;
}

void UPalmDirector::Home(APlayerController& PC, const TCHAR* Reason, double Seconds)
{
    Until = Clock + Seconds;
    Plan = FPlan();
    Why = nullptr;
    Urgent = 0.;
    Outside = 0;
    Before.Last = EKind::Count;             // his own view lies between
    Before.Side = 0.;
    bOnlyDue = false;
    if (!bFilms) return;
    bFilms = false;
    PalmCity::Write(GetWorld()).bFilmed = false;
    if (AHUD* const Hud = PC.GetHUD()) Hud->bShowHUD = bHud;
    if (UPalmLens* const Lens = UPalmLens::Of(GetWorld())) Lens->Cut();
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT cut kind=own why=%s"), Reason);
    if (PC.GetViewTarget() != Camera.Get()) return;         // the game has taken it already
    PC.SetViewTarget(PC.GetPawn());
    if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
}

void UPalmDirector::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UWorld* const World = GetWorld();
    APlayerController* const PC = World->GetFirstPlayerController();
    if (!PC) return;
    const APalmController* const Palm = Cast<APalmController>(PC);
    if (World->IsPaused() || (Palm && Palm->GetScreen() != EPalmScreen::Playing))
    {
        if (!bFilms) return;
        Only = nullptr;
        return Home(*PC, TEXT("menu"), 3.);
    }
    const float Step = float(FMath::Min(FApp::GetDeltaTime(), .1));
    Clock += Step;

    const AActor* Who = nullptr;
    bool bCar = false;
    const bool bBySelf = GFrameCounter <= AskedFrame + 2;
    if (Only.IsValid()) { Who = Only.Get(); bCar = Who->IsA<APalmVehicle>(); }
    else if (bBySelf) { Who = Asked.Get(); bCar = bAskedCar; }
    if (!Who || CVarShots.GetValueOnGameThread() == 0 || (Only.IsValid() && UPalmMapStage::Cover(World) > 0.f))
    {
        Only = nullptr;
        if (bFilms) Home(*PC, TEXT("nobody"), 3.);
        else Home(*PC, TEXT("nobody"), FMath::Max(Until - Clock, 2.));      // nothing of the last plan is left, nor the reason for it
        Him.Who = nullptr;                                  // where he is next time is no leap
        return;
    }
    if (bFilms && PC->GetViewTarget() != Camera.Get())      // the game has taken the picture, or a script has
    {
        Only = nullptr;
        return Home(*PC, TEXT("taken"), 3.);
    }
    const bool bOther = Him.Who != Who;                     // or he whom it filmed is gone
    if (bOnlyDue && !Only.IsValid()) Home(*PC, TEXT("gone"), 2.);   // the one of Try went away before the cut
    const AGulfCharacter* const Hero = Palm ? Palm->GetHero() : nullptr;
    const bool bThere = Watch(*Who, bCar, World->GetDeltaSeconds());
    Him.bChased = !Only.IsValid() && Hero && Hero->GetWantedLevel() >= 2;
    if (!bThere || (bFilms && bOther && !Only.IsValid()))
    {
        Only = nullptr;
        return Home(*PC, bThere ? TEXT("other") : TEXT("moved"), 2.);
    }

    // ---- the picture that runs
    if (bFilms && !bOnlyDue)
    {
        FVector At = FVector::ZeroVector;
        FRotator Way = FRotator::ZeroRotator;
        float Fov = 50.f;
        const EKind Kind = Rig.Shot().Kind;
        const TCHAR* Over = Rig.Tick(Him, Step, At, Way, Fov);
        Show(At, Way, Fov, false);
        if (Only.IsValid())
        {
            if (Over) { Only = nullptr; Home(*PC, Over, 3.); }
            return;
        }
        if (!Over && Rig.Age() > 2.2)
        {
            const bool bStands = Rig.Shot().bWorld;
            if (bCar && bStands && FMath::Abs(Him.Turning) > 25. && Him.Going.Size2D() > 400.) Over = TEXT("turn");
            else if (StillFor > 1.5 && StillFor < 3. && Kind != EKind::Push && Kind != EKind::Orbit && Kind != EKind::Crane) Over = TEXT("stop");
            else if (WasStill > 1.5 && MovesFor > .25 && MovesFor < 1.5 && Kind != EKind::Low) Over = TEXT("go");
        }
        if (Over && !Why)
        {
            Why = Over;
            if (Outside >= (Him.bChased ? 4 : 3)) return Home(*PC, Over, Him.bChased ? 2.4 : 4.);
        }
        if (!Why && Rig.Left() < Early && Outside < (Him.bChased ? 4 : 3) && !Plan.bBegun) Ask(nullptr, Rig.Left());
    }
    // ---- his own view, until there is something better
    else if (!Why)
    {
        if (Clock < Until - Early && !Only.IsValid()) return;
        if (!Plan.bBegun) Ask(StillFor > 1.5 ? TEXT("stop") : nullptr, Until - Clock);
        if (Clock >= Until) Why = Only.IsValid() ? TEXT("asked") : TEXT("own");
    }

    if (Plan.bBegun && !Plan.bReady && Think(Plan, Him, Before, Why ? UrgentRays : Rays) && Plan.Found())
        IStreamingManager::Get().AddViewLocation(Plan.Chosen.bWorld ? Plan.Chosen.From : Him.At, 1.f, false, 1.5f);     // so that its textures are there at the cut
    if (!Why) return;

    // ---- a cut is due
    if (!Plan.bBegun) { Ask(Why, .1); return; }
    if (!Plan.bReady) return;
    if (CanUse() && CutTo(*PC)) return;
    if (Plan.Found() && Urgent == 0.) { Urgent = Clock; Ask(Why, .1); return; }     // it was a good place a moment ago: once more
    ++Failed;
    UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=%d why=%s in_a_row=%d"), Plan.Tries.Num(), Plan.Found() ? TEXT("late") : TEXT("blocked"), Failed);
    if (Only.IsValid() && Failed < 5) { Urgent = 0.; Ask(Why, .1); return; }        // it was asked for: other places for the same picture
    Only = nullptr;
    Home(*PC, TEXT("none"), 2.5);
}

static FAutoConsoleCommandWithWorldAndArgs GPalmShotsTry(TEXT("palm.Shots.Try"),
    TEXT("palm.Shots.Try kerb|tele|low|nose|crane|shoulder|push|orbit|drone [hero|car|ped]: one picture by itself, of him, of the nearest car that drives or of the nearest walker"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& A, UWorld* World)
    {
        UPalmDirector* const Self = UPalmDirector::Of(World);
        const bool bDone = Self && A.Num() && Self->Try(Named(A[0]), A.Num() > 1 ? A[1] : FString(TEXT("hero")));
        if (!bDone) UE_LOG(LogPalmDirector, Display, TEXT("PALM_SHOT none tried=0 why=nobody"));
    }));
