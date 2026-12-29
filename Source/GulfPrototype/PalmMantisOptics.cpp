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
#include "HAL/IConsoleManager.h"

namespace PalmMantisOptics
{
constexpr double Cycle = 2.35;
constexpr double Flight = 3300.*3.; // match APalmArcadeProjectile's straight flight

TAutoConsoleVariable<int32> CVarBoom(TEXT("palm.Mantis.Boom"),1,
    TEXT("The lens behind the Mantis. 1: it knows a corner before the turret swings it there, comes in and goes out without a leap, and rides softly over kerbs. 0: as before."));
TAutoConsoleVariable<int32> CVarPeek(TEXT("palm.Mantis.Peek"),1,
    TEXT("1: the lens comes in slowly where a low roof keeps hiding the hull of a tank that stands. 0: it stays out."));
TAutoConsoleVariable<int32> CVarTrace(TEXT("palm.Mantis.Trace"),0,
    TEXT("1: one line in the log for every frame of the lens behind the Mantis (measurement only)."));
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
    const bool bBoom = PalmMantisOptics::CVarBoom.GetValueOnGameThread()!=0;
    float Want = Scope ? 155.f : float(1120.+Pace*99.-Canopy*153.);
    // A sudden stop can take the whole speed bonus away in one frame.
    // Ease that request before the boom tests for obstructions. Otherwise it
    // mistakes the shorter request for a post and also dodges sideways.
    if (bBoom && !Scope && Canopy <= 0. && Trail.Reach > Want)
    {
        const double Step = FMath::Clamp(420. * double(Dt), 0., 14.);
        Want = float(FMath::Max(double(Want), Trail.Reach - Step));
    }
    const double Lift = Scope ? 30. : 285.-Canopy*174.;
    const FVector Away = -FRotator(0.,Yaw,0.).Vector() + FVector::UpVector*(Lift/Want);
    const FVector Delta = Want*Away;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmTreadView),false,this);
    if (Driver) Q.AddIgnoredActor(Driver);
    const float Whole = Want;
    if (bBoom)
    {
        // Where the turret will be is known: it follows the sight. Only the lens uses this. SightPoint and Fire never ask for it.
        FPalmMantisBoom::FAsk Ask;
        Ask.Foot = Foot;
        Ask.Drift = FVector(Road.Velocity.X,Road.Velocity.Y,0.);
        Ask.Yaw = Yaw;
        Ask.Spin = FMath::RadiansToDegrees(Transmission.YawRate);
        Ask.Slew = bRear ? 0. : FMath::FindDeltaAngleDegrees(Azimuth,SightYaw);
        Ask.Want = Want;
        Ask.Lift = Lift;
        Ask.Rise = Scope ? 0. : 80.-48.*Canopy;
        Ask.bScope = Scope;
        Ask.bPeek = !Scope && !bRear && PalmMantisOptics::CVarPeek.GetValueOnGameThread()!=0;
        View.Location = Trail.Move(Ask,Dt,[&](const FVector& From,const FVector& To,bool bCars,FVector* Moves)
        {
            FHitResult Hit;
            if (!GetWorld()->SweepSingleByChannel(Hit,From,To,FQuat::Identity,bCars ? ECC_Pawn : ECC_Camera,
                FCollisionShape::MakeSphere(24.f),Q)) return 1.;
            if (Moves) *Moves = Hit.GetActor() ? Hit.GetActor()->GetVelocity() : FVector::ZeroVector;
            return Hit.bStartPenetrating ? -1. : double(Hit.Time);
        });
        LensReach = float(Trail.Reach);
    }
    else
    {
    Trail.Cut();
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
    View.Location = Anchor + Away*LensReach;
    }
    LensFov = FMath::FInterpTo(LensFov,TargetFov,Dt,11.f);
    // Keep the track shoes above the lower HUD when following the hull.
    // When a wall shortens the boom move the composition towards the sight.
    const double Space = FMath::SmoothStep(175.,745.,double(LensReach));
    const double Pitch = bRear ? -16.5*Space : (Scope ? Elevation+1.2 :
        FMath::Lerp(Elevation+1.6,-16.4 + Canopy*2.7 + FMath::Clamp((Elevation+3.8)*.60,-4.3,13.),Space));
    const double Bow = bBoom && !Scope ? Trail.Bow() : 0.; // over the turret, from a little higher
    View.Rotation = FRotator(Pitch-Bow+Kick*(Scope ? 2.4 : .95),Yaw,.22*Kick);
    View.FOV = LensFov;
    View.bConstrainAspectRatio = false;
    WatchLens(Dt,View.Location,Whole,float(Lift),float(Pitch-Bow));
    if (PalmMantisOptics::CVarTrace.GetValueOnGameThread()!=0)
    {
        const FVector From = View.Location-Foot;
        UE_LOG(LogTemp,Display,TEXT("PALM_MANTISLENS from=%.2f,%.2f,%.2f hull=%.3f yaw=%.3f pitch=%.3f reach=%.2f scope=%d t=%.3f aside=%.2f loft=%.2f"),
            From.X,From.Y,From.Z,Heading,View.Rotation.Yaw,View.Rotation.Pitch,LensReach,int32(Scope),GetWorld()->GetTimeSeconds(),bBoom ? Trail.Aside : 0.,bBoom ? Trail.Lofted() : 0.);
    }
}

// One line when the lens has moved of its own accord, twice a second at most, the same for both booms. In centimetres and degrees of one frame.
void APalmMantisPawn::WatchLens(float Dt, const FVector& Lens, float Want, float Lift, float Pitch)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Watch.bTold)
    {
        Watch.bTold = true;
        UE_LOG(LogTemp,Display,TEXT("PALM_MANTISCAM boom=%d looks=%d ahead=%.2f hold=%.2f rise=80 t=%.2f"),
            PalmMantisOptics::CVarBoom.GetValueOnGameThread(),FPalmMantisBoom::Looks,FPalmMantisBoom::Soon[FPalmMantisBoom::Looks-1],FPalmMantisBoom::Hold,Now);
    }
    // The height without what the boom itself does: only the bumps are left.
    const FVector Eye(Foot.X,Foot.Y,Lens.Z-Lift*LensReach/FMath::Max(Want,1.f));
    if (Watch.Reach>=0.f && LensReach>=0.f && Dt>0.f && Watch.bScope==Zooming() && FVector::DistSquared2D(Eye,Watch.Eye)<300.*300.)
    {
        const float Step = FMath::Abs(LensReach-Watch.Reach);
        Watch.Pull = FMath::Max(Watch.Pull,Step);
        Watch.Bob = FMath::Max(Watch.Bob,float(FMath::Abs(Eye.Z-Watch.Eye.Z)));
        Watch.Nod = FMath::Max(Watch.Nod,FMath::Abs(Pitch-Watch.Pitch));
        if (Step>6000.f*Dt) ++Watch.Leaps; // sixty metres a second: a leap and no longer a movement
    }
    Watch.Eye = Eye; Watch.Reach = LensReach; Watch.Pitch = Pitch; Watch.bScope = Zooming();
    if (Now-Watch.Said<.5 || (Watch.Pull<3.f && Watch.Bob<1.5f)) return;
    Watch.Said = Now;
    UE_LOG(LogTemp,Display,TEXT("PALM_MANTISCAM boom=%d reach=%.0f/%.0f pull=%.1f bob=%.2f nod=%.2f leaps=%d late=%d lifted=%.0f sweeps=%d gun=%.1f ms=%.1f t=%.2f"),
        PalmMantisOptics::CVarBoom.GetValueOnGameThread(),LensReach,Want,Watch.Pull,Watch.Bob,Watch.Nod,Watch.Leaps,Trail.Late,Trail.Lifted,Trail.Swept,Azimuth,Dt*1000.f,Now);
    Watch.Pull = Watch.Bob = Watch.Nod = 0.f;
}
