#include "PalmAutoCam.h"
#include "PalmDirector.h"
#include "GulfCharacter.h"
#include "PalmVehicle.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmAutoCam, Log, All);

namespace
{
TAutoConsoleVariable<int32> CVarCamera(TEXT("palm.Auto.Camera"), 1, TEXT("1 = while he plays by himself, pictures from beside the road too. 0 = always from behind him."));

FCollisionQueryParams Without(const AActor& Him)
{
    FCollisionQueryParams Query(NAME_None, false, &Him);
    if (const APalmVehicle* const Ride = Cast<APalmVehicle>(&Him)) Query.AddIgnoredActor(Ride->GetDriverCharacter());
    return Query;
}

FVector Heart(const AActor& Him, bool bDrives) { return Him.GetActorLocation() + FVector(0., 0., bDrives ? 35. : 42.); }

bool Sees(const AActor& Him, const FVector& From, const FVector& At)
{
    FHitResult Hit;
    return !Him.GetWorld()->LineTraceSingleByChannel(Hit, From, At, ECC_Visibility, Without(Him));
}

double SpeedOf(const AActor& Him)
{
    const APalmVehicle* const Ride = Cast<APalmVehicle>(&Him);
    return Ride ? FMath::Abs(double(Ride->GetSignedSpeed())) : Him.GetVelocity().Size2D();
}

// So wide that he fills his part of the picture.
float Wide(double Away, bool bDrives)
{
    const double Half = bDrives ? 780. : 330.;
    return float(FMath::Clamp(FMath::RadiansToDegrees(2. * FMath::Atan(Half / FMath::Max(100., Away))), 17., bDrives ? 66. : 60.));
}
}

bool FPalmAutoCam::Begin(EShot Which, APlayerController& PC, const AActor& Him, bool bDrives)
{
    UWorld& World = *Him.GetWorld();
    const FVector P = Him.GetActorLocation(), Nose = Him.GetActorForwardVector().GetSafeNormal2D(), Right(-Nose.Y, Nose.X, 0.), Mid = Heart(Him, bDrives);
    const APalmVehicle* const Ride = Cast<APalmVehicle>(&Him);
    const FVector Half = Ride ? Ride->GetHullExtentOld() : FVector(35., 35., 92.);
    const double Hand = FMath::RandBool() ? 1. : -1.;
    FVector At = P;
    bool bFound = false;
    switch (Which)
    {
    case EShot::Kerb:           // he comes, passes and goes
        for (int32 Try = 0; Try < 16 && !bFound; ++Try)
        {
            const double Side = Try % 2 ? Hand : -Hand;
            const double Ahead = bDrives ? FMath::Clamp(SpeedOf(Him) * FMath::FRandRange(2.2, 3.4), 1500., 4500.) : FMath::FRandRange(650., 1300.);
            const double Beside = !bDrives ? FMath::FRandRange(160., 420.) : Side > 0. ? FMath::FRandRange(600., 950.) : FMath::FRandRange(950., 1400.);
            At = P + Nose * Ahead + Right * Side * Beside;
            FHitResult Floor;
            if (!World.LineTraceSingleByObjectType(Floor, At + FVector(0., 0., 350.), At - FVector(0., 0., 600.), FCollisionObjectQueryParams(ECC_WorldStatic), Without(Him))) continue;
            if (FMath::Abs(Floor.ImpactPoint.Z - P.Z) > 260.) continue;         // a roof, or down some stairs
            At.Z = Floor.ImpactPoint.Z + FMath::FRandRange(50., 210.);
            if (World.OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(38.f), Without(Him))) continue;
            bFound = Sees(Him, At, Mid) && Sees(Him, At, Mid + Nose * Ahead * .55);
        }
        Place = At;
        break;
    case EShot::Nose: Place = bDrives ? FVector(Half.X + 430., 95. * Hand, 42.) : FVector(330., 55. * Hand, 46.); break;
    case EShot::Wheel: Place = bDrives ? FVector(-Half.X - 210., Half.Y + 55., -12.) : FVector(-190., 95. * Hand, 30.); break;
    case EShot::Crane: Place = bDrives ? FVector(-1150., 260. * Hand, 860.) : FVector(-420., 140. * Hand, 430.); break;
    default: return false;
    }
    Yaw = Him.GetActorRotation().Yaw;
    if (Which != EShot::Kerb)
    {
        At = P + FRotator(0., Yaw, 0.).RotateVector(Place);
        bFound = Sees(Him, At, Mid);
    }
    if (!bFound) return false;

    if (!Camera.IsValid())
    {
        FActorSpawnParameters How;
        How.ObjectFlags |= RF_Transient;
        Camera = World.SpawnActor<ACameraActor>(At, FRotator::ZeroRotator, How);
        if (!Camera.IsValid()) return false;
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    }
    Fov = Wide(FVector::Dist(At, Mid), bDrives);
    Camera->SetActorLocationAndRotation(At, (Mid - At).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
    if (AHUD* const Hud = PC.GetHUD())
    {
        if (Shot == EShot::Own) bHud = Hud->bShowHUD;
        Hud->bShowHUD = false;
    }
    PC.SetViewTarget(Camera.Get());
    if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
    Shot = Which;
    Began = Clock;
    Until = Clock + (Which == EShot::Kerb ? 10. : Which == EShot::Crane ? 6. : 4.6);
    Unseen = 0.f;
    static const TCHAR* const Names[] = {TEXT("own"), TEXT("kerb"), TEXT("nose"), TEXT("wheel"), TEXT("crane")};
    UE_LOG(LogPalmAutoCam, Display, TEXT("PALM_AUTO camera %s away_m=%.1f"), Names[int32(Which)], FVector::Dist(At, Mid) * .01);
    return true;
}

bool FPalmAutoCam::Goes(const AActor& Him, bool bDrives, float DeltaSeconds)
{
    ACameraActor* const Its = Camera.Get();
    if (!Its || Clock > Until) return false;
    const FVector P = Him.GetActorLocation(), Mid = Heart(Him, bDrives);
    FVector At = Place;
    if (Shot != EShot::Kerb)
    {
        Yaw += FMath::FindDeltaAngleDegrees(Yaw, Him.GetActorRotation().Yaw) * (1. - FMath::Exp(-3.2 * DeltaSeconds));
        At = P + FRotator(0., Yaw, 0.).RotateVector(Place);
    }
    else if (FVector::DotProduct(P - Place, Him.GetActorForwardVector()) > (bDrives ? 2600. : 650.) || FVector::DistSquared(P, Place) > FMath::Square(7000.)) return false;
    Unseen = Sees(Him, At, Mid) ? 0.f : Unseen + DeltaSeconds;
    if (Unseen > (Shot == EShot::Kerb ? .9f : .25f)) return false;
    const FRotator To = (Mid - At).Rotation();
    const FRotator Aim = Shot == EShot::Kerb ? FMath::RInterpTo(Its->GetActorRotation(), To, DeltaSeconds, 9.f) : To;
    Fov = FMath::FInterpTo(Fov, Wide(FVector::Dist(At, Mid), bDrives), DeltaSeconds, 2.2f);
    Its->SetActorLocationAndRotation(At, Aim);
    Its->GetCameraComponent()->SetFieldOfView(Fov);
    return true;
}

void FPalmAutoCam::Back(APlayerController& PC)
{
    UPalmDirector::Leave(PC);
    Home(PC);
}

void FPalmAutoCam::Home(APlayerController& PC)
{
    if (Shot == EShot::Own) return;
    Shot = EShot::Own;
    if (AHUD* const Hud = PC.GetHUD()) Hud->bShowHUD = bHud;
    if (PC.GetViewTarget() != Camera.Get()) return;         // the game has taken it already
    PC.SetViewTarget(PC.GetPawn());
    if (PC.PlayerCameraManager) PC.PlayerCameraManager->SetGameCameraCutThisFrame();
}

void FPalmAutoCam::Tick(APlayerController& PC, const AActor& Him, bool bDrives, bool bMay, float DeltaSeconds)
{
    Clock += DeltaSeconds;
    const bool bPictures = CVarCamera.GetValueOnGameThread() != 0;
    if (UPalmDirector::Follow(PC, Him, bDrives, bMay && bPictures, bPictures)) return Home(PC);
    if (!bMay || !bPictures || (Shot != EShot::Own && PC.GetViewTarget() != Camera.Get()))
    {
        Back(PC);
        Until = FMath::Max(Until, Clock + 3.);
        return;
    }
    if (Shot != EShot::Own ? Goes(Him, bDrives, DeltaSeconds) : Clock < Until) return;

    // The next picture; after two of them behind him again for a while, where the streets are easiest to follow.
    static const EShot Ways[] = {EShot::Kerb, EShot::Nose, EShot::Own, EShot::Kerb, EShot::Wheel, EShot::Own, EShot::Crane, EShot::Kerb, EShot::Own};
    for (int32 Try = 0; Try < 3; ++Try)
    {
        const EShot Which = Ways[Turn++ % UE_ARRAY_COUNT(Ways)];
        if (Which == EShot::Own) break;
        if (Begin(Which, PC, Him, bDrives)) return;
    }
    Back(PC);
    Until = Clock + FMath::FRandRange(5., 8.);
}
