#include "PalmStreetSight.h"

#include "PalmVehicle.h"
#include "Camera/CameraTypes.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/IConsoleManager.h"

namespace
{
TAutoConsoleVariable<int32> CVarStreetSight(TEXT("palm.StreetSight"), 1,
    TEXT("Keep the shoulder camera clear of traffic after getting out or taking cover."));
}

bool FPalmStreetSight::Covers(const APalmVehicle& Vehicle)
{
    if (CVarStreetSight.GetValueOnGameThread()==0 || Vehicle.GetVehicleKind()!=EPalmVehicleKind::Car ||
        Vehicle.IsTracked() || !Vehicle.GetActorEnableCollision()) return false;
    const auto* Root = Cast<UPrimitiveComponent>(Vehicle.GetRootComponent());
    return Root && Root->GetCollisionObjectType()==ECC_Pawn && Root->IsQueryCollisionEnabled();
}

void FPalmStreetSight::Resolve(const ACharacter& Player, FMinimalViewInfo& View, float Dt, bool bAim)
{
    UWorld* World = Player.GetWorld();
    const FVector Centre = Player.GetActorLocation();
    const FVector Pivot = Centre + FVector(0., 0., 56.);
    FVector Behind = View.Location - Pivot;
    float Range = float(Behind.Size2D());
    if (!World || Range < 55.f || Range > 450.f || CVarStreetSight.GetValueOnGameThread() == 0)
    {
        Reset();
        return;
    }
    if (Frame + 1 < GFrameCounter || FVector::DistSquared(Previous, Centre) > FMath::Square(175.)) Reset();
    const float Step = Frame == GFrameCounter ? 0.f : FMath::Clamp(Dt, 0.f, .1f);
    Frame = GFrameCounter;
    Previous = Centre;

    // At a stopped door the hero can entirely hide the officer. Move
    // around the pair on the free shoulder, retaining normal controller
    // rotation and respecting the same spring-arm and roof tests below.
    const double Now=World->GetTimeSeconds();
    const FVector To=Officer-Centre;
    const bool Recent=Now-HeldAt>=0. && Now-HeldAt<.14 && To.SizeSquared2D()<FMath::Square(160.);
    const bool InLine=FMath::Abs(To.GetSafeNormal2D() | Behind.GetSafeNormal2D())>.64;
    if (bAim) SideView=0.f;
    else SideView=FMath::FInterpConstantTo(SideView,(Recent && InLine)?1.f:0.f,Step,Recent?2.76f:1.74f);
    if (SideView>.002f)
    {
        const double Mix=FMath::SmoothStep(0.,1.,double(SideView));
        const FVector Sight=View.Location+View.Rotation.Vector()*427.;
        const FVector Pair=Pivot+To.GetClampedToMaxSize(142.)*.43-FVector(0.,0.,11.);
        const double Orbit=FMath::Lerp(double(Range),267.,Mix);
        const FVector Offset=Behind.GetSafeNormal2D().RotateAngleAxis(-59.*Mix,FVector::UpVector)*Orbit;
        const FVector Try=Pivot+Offset+FVector(0.,0.,FMath::Lerp(Behind.Z,107.,Mix));
        FCollisionQueryParams Test(SCENE_QUERY_STAT(PalmCuffCamera),false,&Player);
        FHitResult Hit;
        const bool Blocked=World->SweepSingleByChannel(Hit,Pivot,Try,FQuat::Identity,ECC_Camera,
            FCollisionShape::MakeSphere(15.f),Test);
        if (!Blocked || (!Hit.bStartPenetrating && Hit.Distance>=132.))
        {
            View.Location=Blocked?Hit.Location:Try;
            Behind=View.Location-Pivot;
            Range=FMath::Max(1.f,float(Behind.Size2D()));
            View.Rotation=(FMath::Lerp(Sight,Pair,Mix)-View.Location).Rotation();
            if (Recent && Mix>.80 && Now-ReportedAt>.78)
            {
                ReportedAt=Now;
                UE_LOG(LogTemp,Display,TEXT("PALM_CUFF view side=%.2f reach=%.1f block=%d t=%.3f"),
                    Mix,Range,Blocked?1:0,Now);
            }
        }
    }

    // Vehicle roots are low boxes. Sweep at waist height even while looking down,
    // then check the roof against the actual line from the shoulder to the lens.
    const FVector Flat(Behind.X, Behind.Y, 0.);
    const FVector Low = Centre - FVector(0., 0., 12.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmStreetSight), false, &Player);
    TArray<FHitResult> Across;
    World->SweepMultiByObjectType(Across, Low, Low + Flat, FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn),
        FCollisionShape::MakeSphere(32.f), Query);
    float Want = 0.f, Clear = Range, Above = 0.f;
    for (const FHitResult& One : Across)
    {
        const APalmVehicle* Car = Cast<APalmVehicle>(One.GetActor());
        if (!Car || Car->IsHidden() || !Covers(*Car)) continue;
        const double Offset = Car->GetHullExtentOld().Z + 19.;
        const double Roof = Car->GetActorLocation().Z + Offset * (1. / .48 - 1.) + 12.;
        // A sphere sweep meets the bumper before the centreline, and the
        // windscreen is set back still further. Avoid a singular pitch at
        // contact. At a door we have less distance than over the bonnet.
        const double Axial = FMath::Abs(Car->GetActorForwardVector() | (Flat / Range));
        const float Dist = FMath::Clamp(float(One.Distance + 26. + .40 * Car->GetHullExtentOld().X * Axial * Axial), 1.f, Range);
        const float Need = float(FMath::Max(Roof - View.Location.Z, (Roof - Pivot.Z) * Range / Dist - Behind.Z));
        if (Need < 1.f) continue;
        Clear = FMath::Min(Clear, FMath::Max(0.f, float(One.Distance) - 14.f));
        Above = FMath::Max(Above, float(Roof - Pivot.Z) + 24.f);
        Want = FMath::Max(Want, Need);
    }

    const float Limit = bAim ? 102.f : 133.f;
    float Reach = Range;
    if (Want > Limit)
    {
        // Keep the camera outside the head capsule. Minimise translation in
        // aim and preserve the shoulder offset as the lens comes forward.
        Reach = FMath::Min(Range, FMath::Max(bAim ? Range : 230.f, Range * Limit / Want));
        Want = FMath::Max(Limit, Above - float(Behind.Z) * Reach / Range);
    }
    Pull = FMath::Max(Range - Reach, Pull * FMath::Exp(-Step * 9.f));
    Lift = FMath::Max(Want, Lift * FMath::Exp(-Step * 8.f));
    if (Lift < .25f && Pull < .25f) return;

    const float Part = FMath::Clamp(1.f - Pull / Range, FMath::Min(1.f, 211.f / Range), 1.f);
    const FVector Side = FRotationMatrix(FRotator(0.,View.Rotation.Yaw,0.)).GetUnitAxis(EAxis::Y);
    const FVector Aim = View.Location + View.Rotation.Vector() * (bAim ? 685. : 562.);
    FVector Candidate = Pivot + Behind * Part + Side * ((Behind | Side) * (1.f - Part)) + FVector(0., 0., Lift);
    // Keep the near shoulder in shot when firing over a high bonnet.
    // Sweep the extended arm as well, so an adjacent wall still wins.
    if (bAim)
        Candidate -= FRotator(0., View.Rotation.Yaw, 0.).Vector() * FMath::Clamp((Lift - 30.f)*.78f,0.f,60.f);
    FHitResult Stop;
    if (World->SweepSingleByChannel(Stop, Pivot, Candidate, FQuat::Identity, ECC_Camera,
        FCollisionShape::MakeSphere(13.f), Query))
    {
        if (Stop.bStartPenetrating) return;
        Candidate = Stop.Location;
        if (Want > 0.f && (Candidate - Pivot).Size2D() < 95. && Clear > 95.f)
        {
            const FVector Before = Pivot + Behind * (Clear / Range);
            if (!World->SweepTestByChannel(Pivot,Before,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(13.f),Query)) Candidate = Before;
        }
    }
    View.Location = Candidate;
    const FRotator NewLook = (Aim - Candidate).Rotation();
    View.Rotation.Pitch = NewLook.Pitch;
    View.Rotation.Yaw = NewLook.Yaw;
    if (World->GetTimeSeconds() - LoggedAt > .7 && Want > 1.f)
    {
        LoggedAt = World->GetTimeSeconds();
        UE_LOG(LogTemp, Display, TEXT("PALM_STREETSIGHT aim=%d lift_cm=%.1f pull_cm=%.1f gap_cm=%.1f reach_cm=%.1f at=%s t=%.2f"),
            bAim ? 1 : 0, Lift, Pull, Clear, float((Candidate-Pivot).Size2D()), *Centre.ToCompactString(), LoggedAt);
    }
}
