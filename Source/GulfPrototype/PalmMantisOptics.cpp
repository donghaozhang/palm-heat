#include "PalmMantisPawn.h"
#include "GulfCharacter.h"
#include "PalmAction.h"
#include "PalmRiftTank.h"
#include "PalmSound.h"
#include "PalmText.h"

#include "Camera/CameraTypes.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

namespace PalmMantisOptics
{
constexpr double Cycle = 2.35;
constexpr double Flight = 3300.*3.; // match APalmArcadeProjectile's straight flight
}

FVector APalmMantisPawn::TubeEnd(FVector& Way) const
{
    if (!Barrel.IsValid())
    {
        Way = GetActorForwardVector();
        return GetActorLocation();
    }
    const FTransform& Trunnion = Barrel->GetComponentTransform();
    Way = Trunnion.TransformVectorNoScale(FRotator(3.205,0.,0.).Vector());
    return Trunnion.GetLocation()+Way*407.;
}

FVector APalmMantisPawn::SightPoint() const
{
    FVector Way;
    const FVector Start = TubeEnd(Way);
    // Same sweep radius as the game projectile, starting at the barrel.
    // A nearby railing can sit below the player's high chase camera.
    const FVector Last = Start+Way*(PalmMantisOptics::Flight+18.);
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmTreadGun),false,this);
    if (Driver) Q.AddIgnoredActor(Driver);
    FHitResult Hit;
    if (GetWorld()->SweepSingleByChannel(Hit,Start,Last,FQuat::Identity,ECC_WorldDynamic,
        FCollisionShape::MakeSphere(8.f),Q)) return Hit.Location;
    return Last;
}

float APalmMantisPawn::Charge() const
{
    return FMath::Clamp(float((GetWorld()->GetTimeSeconds()-FiredAt)/PalmMantisOptics::Cycle),0.f,1.f);
}

void APalmMantisPawn::Fire()
{
    auto* Hero = Cast<AGulfCharacter>(Driver);
    if (!CanShoot() || !Hero || Hero->IsDead() || !Barrel.IsValid()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    FVector Way;
    const FVector Mouth = TubeEnd(Way);
    const FVector From = Mouth + Way*18.;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmMantisMuzzle),false,this);
    Q.AddIgnoredActor(Hero);
    if (GetWorld()->SweepTestByChannel(Barrel->GetComponentLocation(),From+Way*18.,FQuat::Identity,
        ECC_WorldDynamic,FCollisionShape::MakeSphere(9.f),Q))
    {
        LastWarn = Now;
        return;
    }

    FiredAt = Now;
    const TArray<AActor*> Clear{this};
    UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS shot from=%s aim=%s turret=%.2f,%.2f t=%.3f"),
        *From.ToCompactString(),*SightPoint().ToCompactString(),Azimuth,Elevation,Now);
    APalmArcadeProjectile::Launch(Hero,From,Way,false,&Clear);
    UPalmSound::Play(this,TEXT("rocket_launch"),Mouth,.83f,.77f,UPalmSound::Blast);
    PalmAction::Effect(this,TEXT("MuzzleBig"),Mouth,Way,.2f);
    Hero->ReportCrime(65.f);
}

FString APalmMantisPawn::Status() const
{
    const bool Zh = PalmText::Chinese();
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now<RefusedUntil) return Zh ? TEXT("下车受阻") : TEXT("No exit");
    if (bParking) return Zh ? TEXT("停车中") : TEXT("Parking");
    if (bPresenting) return Zh ? TEXT("转向中") : TEXT("Turning");
    if (Now-LastWarn < .9) return Zh ? TEXT("炮口受阻") : TEXT("Blocked");
    if (bBlocked) return Zh ? TEXT("前路受阻") : TEXT("Blocked");
    if (bRear) return Zh ? TEXT("后视") : TEXT("Rear");
    if (Charge()<.9999f) return Zh ? TEXT("装填中") : TEXT("Cycling");
    return Zh ? TEXT("就绪") : TEXT("Ready");
}

void APalmMantisPawn::CalcCamera(float Dt, FMinimalViewInfo& View)
{
    const double Age = FMath::Max(0.,double(GetWorld()->GetTimeSeconds())-FiredAt);
    const double Kick = FMath::Exp(-Age*6.6)*FMath::Sin(Age*25.);
    const double Pace = FMath::Clamp(FMath::Abs(Transmission.Speed)/PalmCrawler::Top,0.,1.);
    const double Yaw = Heading+(bRear ? 180. : Azimuth);
    const bool Scope = Zooming();
    const FVector Anchor = Foot+FVector(0.,0.,288.);
    const float TargetFov = Scope ? 37.f : float(70.+Pace*5.);
    // The palm over the display has an open trunk collider.
    // Start below its low fronds. Gradually recover height and distance
    // as the tracks leave the plinth, in either direction.
    const auto* Pad = Stand ? Stand->Foundation() : nullptr;
    const double Canopy = (Pad && !Scope && !bRear)
        ? 1. - FMath::SmoothStep(65.,745.,FVector::Dist2D(Foot,Pad->GetComponentLocation())) : 0.;
    float Want = Scope ? 155.f : float(1120.+Pace*99.-Canopy*153.);
    const double Lift = Scope ? 30. : 285.-Canopy*174.;
    const FVector Away = -FRotator(0.,Yaw,0.).Vector() + FVector::UpVector*(Lift/Want);
    const FVector Delta = Want*Away;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmTreadView),false,this);
    if (Driver) Q.AddIgnoredActor(Driver);
    // Cars can yield to the camera channel. Keep the second test so a van
    // behind us or a police car closing the gap cannot cover the sight.
    for (auto Channel : {ECC_Camera,ECC_Pawn})
    {
        FHitResult Wall;
        if (GetWorld()->SweepSingleByChannel(Wall,Anchor,Anchor+Delta,FQuat::Identity,Channel,
            FCollisionShape::MakeSphere(24.f),Q))
            Want = FMath::Min(Want,FMath::Max(0.f,Wall.Time*float(Delta.Size2D())-10.f));
    }
    LensReach = LensReach<0.f || Want<LensReach ? Want : FMath::FInterpTo(LensReach,Want,Dt,Scope ? 12.f : 4.3f);
    LensFov = FMath::FInterpTo(LensFov,TargetFov,Dt,11.f);
    View.Location = Anchor + Away*LensReach;
    // Keep the track shoes above the lower HUD when following the hull.
    // When a wall shortens the boom move the composition towards the sight.
    const double Space = FMath::SmoothStep(175.,745.,double(LensReach));
    const double Pitch = bRear ? -16.5*Space : (Scope ? Elevation+1.2 :
        FMath::Lerp(Elevation+1.6,-16.4 + Canopy*2.7 + FMath::Clamp((Elevation+3.8)*.60,-4.3,13.),Space));
    View.Rotation = FRotator(Pitch+Kick*(Scope ? 2.4 : .95),Yaw,.22*Kick);
    View.FOV = LensFov;
    View.bConstrainAspectRatio = false;
}
