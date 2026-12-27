#include "PalmStreetSight.h"

#include "PalmVehicle.h"
#include "Camera/CameraTypes.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarStreetSight(TEXT("palm.StreetSight"), 1,
    TEXT("Keep the shoulder camera clear of traffic after getting out or taking cover."));
}

void FPalmStreetSight::Resolve(const ACharacter& Player, FMinimalViewInfo& View, float Dt, bool bAim)
{
    UWorld* World = Player.GetWorld();
    const FVector Centre = Player.GetActorLocation();
    const FVector Pivot = Centre + FVector(0., 0., 43.);
    const FVector Behind = View.Location - Pivot;
    const float Range = float(Behind.Size2D());
    if (!World || Range < 55.f || Range > 450.f || CVarStreetSight.GetValueOnGameThread() == 0)
    {
        Reset();
        return;
    }
    if (Frame + 1 < GFrameCounter || FVector::DistSquared(Previous, Centre) > FMath::Square(175.)) Reset();
    const float Step = Frame == GFrameCounter ? 0.f : FMath::Clamp(Dt, 0.f, .1f);
    Frame = GFrameCounter;
    Previous = Centre;

    // Vehicle roots are low boxes. Sweep at waist height even while looking down,
    // then check the roof against the actual line from the shoulder to the lens.
    const FVector Flat(Behind.X, Behind.Y, 0.);
    const FVector Low = Centre - FVector(0., 0., 12.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetSight), false, &Player);
    TArray<FHitResult> Across;
    World->SweepMultiByObjectType(Across, Low, Low + Flat, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
        FCollisionShape::MakeSphere(32.f), Query);
    float Want = 0.f, Clear = Range;
    for (const FHitResult& One : Across)
    {
        const APalmVehicle* Car = Cast<APalmVehicle>(One.GetActor());
        if (!Car || Car->IsHidden() || Car->GetVehicleKind() != EPalmVehicleKind::Car) continue;
        const double Offset = Car->GetHullExtentOld().Z + 19.;
        const double Roof = Car->GetActorLocation().Z + Offset * (1. / .48 - 1.) + 20.;
        const float Dist = FMath::Max(1.f, One.Distance);
        // The person need only be seen from the shoulder up when beside a door.
        const float Need = float(FMath::Max(Roof - View.Location.Z, (Roof - Pivot.Z) * Range / Dist - Behind.Z));
        if (Need < 1.f) continue;
        Clear = FMath::Min(Clear, FMath::Max(0.f, Dist - 16.f));
        Want = FMath::Max(Want, Need);
    }

    const float Limit = bAim ? 42.f : 139.f;
    float Reach = Range;
    auto Room = [&](const FVector& To)
    {
        return !World->SweepTestByChannel(Pivot, To, FQuat::Identity, ECC_Camera,
            FCollisionShape::MakeSphere(13.f), Query);
    };
    // In a low garage or flush against a van, use a tighter shoulder instead.
    const bool bTight = Want > Limit || (Want > 0.f && !Room(View.Location + FVector(0., 0., Want)));
    if (bTight)
    {
        Reach = FMath::Min(Range, FMath::Max(50.f, Clear));
        Want = FMath::Clamp(Want, 28.f, Limit);
    }
    Pull = FMath::Max(Range - Reach, Pull * FMath::Exp(-Step * 9.f));
    Lift = FMath::Max(Want, Lift * FMath::Exp(-Step * 8.f));
    if (Lift < .25f && Pull < .25f) return;

    const float Part = FMath::Clamp(1.f - Pull / Range, .1f, 1.f);
    const FVector Aim = View.Location + View.Rotation.Vector() * (bAim ? 1800. : 636.);
    FVector Candidate = Pivot + Behind * Part + FVector(0., 0., Lift * Part);
    FHitResult Stop;
    if (World->SweepSingleByChannel(Stop, Pivot, Candidate, FQuat::Identity, ECC_Camera,
        FCollisionShape::MakeSphere(13.f), Query))
    {
        if (Stop.bStartPenetrating) return;
        Candidate = Stop.Location;
    }
    View.Location = Candidate;
    const FRotator NewLook = (Aim - Candidate).Rotation();
    View.Rotation.Pitch = NewLook.Pitch;
    View.Rotation.Yaw = NewLook.Yaw;
    if (World->GetTimeSeconds() - LoggedAt > .7 && Want > 1.f)
    {
        LoggedAt = World->GetTimeSeconds();
        UE_LOG(LogTemp, Display, TEXT("PALM_STREETSIGHT aim=%d lift_cm=%.1f pull_cm=%.1f gap_cm=%.1f t=%.2f"),
            bAim ? 1 : 0, Lift, Pull, Clear, LoggedAt);
    }
}
