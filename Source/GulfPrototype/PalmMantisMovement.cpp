#include "PalmMantisPawn.h"
#include "PalmCrashFx.h"
#include "PalmCrawlerSlip.h"
#include "PalmRiftTank.h"
#include "PalmSound.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"

bool APalmMantisPawn::Ground(const FVector& Probe, float Up, float Down, FHitResult& Hit) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PalmTreadFloor),false,this);
    if (Driver) Query.AddIgnoredActor(Driver);
    const FVector A = Probe+FVector(0.,0.,Up), B = Probe-FVector(0.,0.,Down);
    bool Found = GetWorld()->LineTraceSingleByObjectType(Hit,A,B,FCollisionObjectQueryParams(ECC_WorldStatic),Query)
        && !Hit.bStartPenetrating;
    // The stepped display plinth is movable, never mistake passing cars or
    // people for a support surface. The shop and the stand have one owner.
    if (UStaticMeshComponent* Deck = Stand ? Stand->Foundation() : nullptr;
        Deck && FVector::DistSquared2D(Probe,Deck->GetComponentLocation()) < 560.*560.)
    {
        FHitResult Top;
        if (Deck->LineTraceComponent(Top,A,B,Query) && !Top.bStartPenetrating &&
            (!Found || Top.ImpactPoint.Z>Hit.ImpactPoint.Z)) { Hit = Top; Found = true; }
    }
    return Found;
}

bool APalmMantisPawn::Support(const FVector& At, double Yaw, FVector& Point, FRotator& Attitude, bool* Retreat) const
{
    // Six contact patches, three on each run. Fit the longitudinal and
    // transverse slope, then keep the full track above the highest residual.
    const FRotator Level(0.,Yaw,0.);
    const FRotator Here(0.,Heading,0.);
    bool bHigh = false;
    double H[6] = {};
    for (int32 I=0; I<6; ++I)
    {
        const FVector Corner((I/2-1)*212., I%2 ? 130. : -130., 0.);
        FHitResult Floor;
        if (!Ground(At+Level.RotateVector(Corner), 84.f, 162.f, Floor) || Floor.ImpactNormal.Z < .65) return false;
        H[I] = Floor.ImpactPoint.Z;
        if (H[I] < At.Z-111.) return false;
        if (H[I] > At.Z+43.)
        {
            // On a steep grade the uphill contact is already this high, and a
            // plain refusal would also refuse the way back down. Let it pass
            // only while that same contact goes no higher than it stands now.
            FHitResult Now;
            if (!Retreat || !Ground(Foot+Here.RotateVector(Corner), 84.f, 162.f, Now) || H[I] > Now.ImpactPoint.Z) return false;
            bHigh = true;
        }
    }
    const double Slope = (H[4]+H[5]-H[0]-H[1])/(4.*212.);
    const double Bank = (H[1]+H[3]+H[5]-H[0]-H[2]-H[4])/(6.*130.);
    if (FMath::Abs(Slope)>.254 || FMath::Abs(Bank)>.243) return false;
    double Top = -1.e9, Bottom = 1.e9;
    for (int32 I=0; I<6; ++I)
    {
        const double BaseZ = H[I] - (I/2-1)*212.*Slope - (I%2 ? 130. : -130.)*Bank;
        Top = FMath::Max(Top,BaseZ);
        Bottom = FMath::Min(Bottom,BaseZ);
    }
    if (Top-Bottom > 74.) return false;
    if (bHigh && Top+.75 > Foot.Z) return false;
    if (Retreat) *Retreat = bHigh;
    Point = FVector(At.X,At.Y,Top+.75);
    Attitude = FRotator(FMath::RadiansToDegrees(FMath::Atan(Slope)),Yaw,-FMath::RadiansToDegrees(FMath::Atan(Bank)));
    return true;
}

bool APalmMantisPawn::Room(const FVector& Point, const FRotator& Attitude, double TraverseDeg, double PitchDeg, FHitResult& Hit, bool TurretOnly) const
{
    const FQuat Tilt = Attitude.Quaternion();
    const FQuat Ring = Tilt*FRotator(0.,TraverseDeg,0.).Quaternion();
    FCollisionQueryParams Q(SCENE_QUERY_STAT(PalmTreadRoom),false,this);
    if (Driver) Q.AddIgnoredActor(Driver);
    if (Stand && Stand->Foundation()) Q.AddIgnoredComponent(Stand->Foundation());
    const auto Blocked = [&](const FVector& At, const FQuat& Turn, const FVector& Half)
    {
        return GetWorld()->SweepSingleByChannel(Hit, At, At+FVector(0.,0.,.1), Turn, ECC_Pawn,
            FCollisionShape::MakeBox(Half), Q);
    };
    // A bumper can come to rest against the stationary skirt. Levelling
    // for dismount moves only the upper assembly. Still sweep the turret
    // and the entire barrel and recheck the hull on every actual step.
    FHitResult Rubbed;
    if (!TurretOnly && Blocked(Point+Tilt.GetUpVector()*97., Tilt, FVector(307.,166.,61.)))
    {
        // A car that rubs the skirt must not pin it. Along that side or away
        // from it the step is free. Everything else is still in the way, and
        // so is the same car for the turret and the barrel.
        const auto* Beside = Cast<APalmVehicle>(Hit.GetActor());
        const UBoxComponent* Body = Beside ? Beside->Hull.Get() : nullptr;
        if (!Body || Hit.GetComponent()!=Body) return false;
        const auto Plate = [](const FVector& At, const FQuat& Turn, const FVector& Half)
        {
            const FVector F = Turn.GetForwardVector(), R = Turn.GetRightVector(), U = Turn.GetUpVector();
            return PalmCrawlerSlip::FPlate{{At.X,At.Y,At.Z},{{F.X,F.Y,F.Z},{R.X,R.Y,R.Z},{U.X,U.Y,U.Z}},{Half.X,Half.Y,Half.Z}};
        };
        const FQuat Was = FRotator(Grade.Pitch,Heading,Grade.Roll).Quaternion();
        const FVector Box(307.,166.,61.);
        if (!PalmCrawlerSlip::Leaves(Plate(Foot+Was.GetUpVector()*97.,Was,Box), Plate(Point+Tilt.GetUpVector()*97.,Tilt,Box),
            Plate(Body->GetComponentLocation(),Body->GetComponentQuat(),Body->GetScaledBoxExtent()))) return false;
        FCollisionQueryParams Rest = Q;
        Rest.AddIgnoredComponent(Body);
        const FVector Middle = Point+Tilt.GetUpVector()*97.;
        FHitResult Else;
        if (GetWorld()->SweepSingleByChannel(Else, Middle, Middle+FVector(0.,0.,.1), Tilt, ECC_Pawn,
            FCollisionShape::MakeBox(FVector(307.,166.,61.)), Rest))
        {
            Hit = Else;
            return false;
        }
        Rubbed = Hit;
    }
    if (Blocked(Point+Ring.RotateVector(FVector(-15.,0.,198.)), Ring, FVector(167.,125.,48.))) return false;
    // The tube protrudes beyond the front and can also catch a wall to
    // the side, even when the hull has plenty of room to turn.
    const FVector Pivot = Point+Ring.RotateVector(FVector(149.,0.,185.));
    const FVector Dir = Ring.RotateVector(FRotator(PitchDeg + 3.205,0.,0.).Vector());
    if (GetWorld()->SweepSingleByChannel(Hit,Pivot,Pivot+Dir*408.,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(17.f),Q)) return false;
    // The step is free, but it still touched a car. Hand that back so it is
    // counted. Without it a car that runs into the side leaves no trace.
    if (Rubbed.bBlockingHit) Hit = Rubbed;
    return true;
}

bool APalmMantisPawn::MoveOne(PalmCrawler::FStep Step, double Dt, FHitResult& Obstacle)
{
    const double Angle = FMath::RadiansToDegrees(Step.Turn);
    const double Yaw = FMath::UnwindDegrees(Heading + Angle);
    const FVector Next = Foot + FRotator(0., Heading + Angle*.5,0.).Vector()*Step.Travel;
    FVector Supported;
    FRotator Tilt;
    bool bRetreat = false;
    if (!Support(Next,Yaw,Supported,Tilt,&bRetreat)) return false;
    if (Supported.Z > Ceiling+Slack)
    {
        // Across a trough every way out can be a hair above the mark. Give a
        // little while he keeps trying, but never more than this in all.
        Slack = FMath::Min(6.,Slack+2.*Dt);
        return false;
    }
    const double Rise = FMath::Tan(FMath::DegreesToRadians(Tilt.Pitch)), Lean = FMath::Tan(FMath::DegreesToRadians(Tilt.Roll));
    const bool bGentle = Rise*Rise+Lean*Lean < .12*.12;
    // Damp small changes of grade across the kerb. Uphill the lift cannot
    // lag behind the support plane. Downhill limit the drop per second.
    const double Blend = 1.-FMath::Exp(-Dt*16.);
    const double Pitch = FMath::Lerp(Grade.Pitch,Tilt.Pitch,Blend);
    const double Roll = FMath::Lerp(Grade.Roll,Tilt.Roll,Blend);
    Supported.Z += 212.*FMath::Abs(FMath::DegreesToRadians(Tilt.Pitch-Pitch))
        + 130.*FMath::Abs(FMath::DegreesToRadians(Tilt.Roll-Roll));
    Supported.Z = FMath::Max(Supported.Z,Foot.Z - 245.*Dt);
    Tilt.Pitch = Pitch;
    Tilt.Roll = Roll;
    if (!Room(Supported,Tilt,Azimuth,Elevation,Obstacle)) return false;
    if (bRetreat && Foot.Z < Ceiling) { Ceiling = Foot.Z; Slack = 0.; }
    else if (!bRetreat && bGentle) { Ceiling = 1.e9; Slack = 0.; }
    Grade = Tilt;
    Heading = Yaw;
    Foot = Supported;
    Transmission.Accept(Step);
    Driven += FMath::Abs(Step.Travel);
    return true;
}

void APalmMantisPawn::Bump(const FHitResult& Hit, double Pace)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now-LastImpact < .75)
    {
        // One pause is shared by everything the tank meets. Whatever else it
        // runs into meanwhile is not counted, so at least name it.
        // Only in a scripted run: nobody reads it in an ordinary game.
        static const bool bTold = FCString::Strifind(FCommandLine::Get(),TEXT("-PalmPlaytest=")) != nullptr;
        const UPrimitiveComponent* Second = Hit.GetComponent();
        const TPair<const void*,int32> Which(Second,Hit.Item);
        if (bTold && Hit.bBlockingHit && Second && Which != LastTouched)
        {
            double& Told = Untold.FindOrAdd(Which,-30.);
            if (Now-Told >= .75)
            {
                Told = Now;
                UE_LOG(LogTemp, Display, TEXT("PALM_TANKMISS by=%s part=%s car=%d at=%s hit=%s speed=%.1f since=%.3f t=%.3f bumps=%d item=%d"),
                    *GetNameSafe(Hit.GetActor()), *GetNameSafe(Second), int32(Hit.GetActor() && Hit.GetActor()->IsA<APalmVehicle>()),
                    *Foot.ToCompactString(), *Hit.ImpactPoint.ToCompactString(), Pace, Now-LastImpact, Now, Impacts, Hit.Item);
            }
        }
        return;
    }
    LastImpact = Now;
    LastTouched = TPair<const void*,int32>(Hit.GetComponent(),Hit.Item);
    LastObstruction = Hit.bBlockingHit ? GetNameSafe(Hit.GetComponent()) : TEXT("surface");
    ++Impacts;
    const auto* Surface = Cast<UStaticMeshComponent>(Hit.GetComponent());
    const UStaticMesh* Mesh = Surface ? Surface->GetStaticMesh() : nullptr;
    UE_LOG(LogTemp, Display, TEXT("PALM_MANTIS stop by=%s part=%s at=%s hit=%s speed=%.1f yaw=%.2f t=%.2f mesh=%s item=%d"),
        *GetNameSafe(Hit.GetActor()), *LastObstruction, *Foot.ToCompactString(), *Hit.ImpactPoint.ToCompactString(), Pace, Heading, Now, *GetNameSafe(Mesh), Hit.Item);
    if (const auto* Touched=Cast<APalmVehicle>(Hit.GetActor()))
    {
        const FVector Trace=Hit.TraceStart-Foot;
        UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS body model=%s traffic=%d patrol=%d seized=%d board=%d walker=%d kg=%.0f trace=%s normal=%s gap=%s v=%s"),
            *Touched->ModelId,int32(Touched->IsInTraffic()),int32(Touched->bPatrolUnit),int32(Touched->IsTracked()),
            int32(Touched->IsBoarding()),int32(Touched->IsBoardWalkTarget()),Touched->Road.MassKg,*Trace.ToCompactString(),
            *Hit.ImpactNormal.ToCompactString(),*(Touched->GetActorLocation()-Foot).ToCompactString(),
            *Touched->Road.Velocity.ToCompactString());
    }
    if (Pace < 122. || !Hit.bBlockingHit) return;
    UPalmSound::Play(this,TEXT("car_crash_heavy"),Hit.ImpactPoint,float(FMath::Clamp(Pace*.0008,.15,.78)),.73f);
    if (auto* Sparks = UPalmCrashFx::In(this))
        Sparks->Sparks(Hit.ImpactPoint,(-GetActorForwardVector() + FVector::UpVector)*.71,
            float(Pace*.32),156.f,FMath::Clamp(FMath::RoundToInt(Pace*.017),3,19),float(Foot.Z));
}

void APalmMantisPawn::Sync()
{
    const FQuat Q = Grade.Quaternion();
    SetActorLocationAndRotation(Foot + Q.GetUpVector()*Belly,Q,false,nullptr,ETeleportType::None);
    Speed = float(Transmission.Speed);
    Road.Velocity = Q.GetForwardVector()*Transmission.Speed;
    Road.YawRate = float(Transmission.YawRate);
    Hull->ComponentVelocity = Road.Velocity;
}

void APalmMantisPawn::Motor(float Dt)
{
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt*90.f),1,14);
    const double StepDt = double(Dt)/Steps;
    bBlocked = false;
    if (FMath::Abs(Steering)>.18f || Throttle<-.1f || bBrake || bParking) bPresenting = false;
    // Cars and the crawler are kinematic. Transfer momentum into the
    // existing road simulation, then wait for its own swept move. Advancing
    // the tracks into a car before it moves can trap a bumper inside the hull.
    APalmVehicle* Waiting = nullptr;
    const auto ShareImpact = [&](const FHitResult& Touch, const PalmCrawler::FStep& Step)
    {
        APalmVehicle* Other = Cast<APalmVehicle>(Touch.GetActor());
        if (!Other || !Touch.bBlockingHit || FMath::Abs(Step.Travel)<.0001 ||
            !Other->Hull || Touch.GetComponent()!=Other->Hull || !Other->IsInTraffic() ||
            Other->IsTracked() || Other->bPatrolUnit || Other->IsBoarding() || Other->IsBoardWalkTarget() ||
            Other->Road.MassKg<520.f || Other->Road.MassKg>3950.f) return false;
        // Reject the upper box and barrel. A scrape from a traversing gun
        // can stop traverse but must never launch a passing vehicle.
        const FVector Across = Touch.TraceStart-Foot;
        if (Across.Z<65. || Across.Z>124. || Across.SizeSquared2D()>100.*100.) return false;
        if (Waiting) return Waiting==Other;
        const double Pace = Transmission.Speed;
        if (FMath::Abs(Pace)<75. || bPresenting) return false;
        const FVector Front = FRotator(0.,Heading,0.).Vector();
        const FVector Way = Front * FMath::Sign(Step.Travel);
        const FVector Gap = Other->Hull->GetComponentLocation()-Foot;
        const double Along = FVector::DotProduct(Gap,Way);
        if (Along<245.) return false;
        const FVector A = Touch.ImpactPoint-(Foot+Grade.Quaternion().GetUpVector()*Belly);
        const FVector B = Touch.ImpactPoint-Other->GetActorLocation();
        const FVector Size=Other->Hull->GetScaledBoxExtent();
        if (A.SizeSquared2D()>405.*405. || B.SizeSquared2D()>FMath::Square(Size.Size2D()+45.))
            return false;

        // Room tests the target pose with a vertical sweep. At the very
        // corner its shortest separation can point sideways even when a
        // full track step has reached the oncoming bumper. Estimate the
        // bevel normal from their common width, never from camera or lane.
        const FVector Lateral(-Way.Y,Way.X,0.);
        const double Offset=FVector::DotProduct(Gap,Lateral);
        const FQuat Orientation=Other->Hull->GetComponentQuat();
        const double Width=FMath::Abs(FVector::DotProduct(Orientation.GetForwardVector(),Lateral))*Size.X+
            FMath::Abs(FVector::DotProduct(Orientation.GetRightVector(),Lateral))*Size.Y+
            FMath::Abs(FVector::DotProduct(Orientation.GetUpVector(),Lateral))*Size.Z;
        const double Band=166.+Width-FMath::Abs(Offset);
        const double End=FVector::DotProduct(A,Way);
        const double Edge=FVector::DotProduct(A,Lateral)*FMath::Sign(Offset);
        const bool Clip=End>267. && Edge>117. && Band>=-4. && Band<56.;
        FVector Normal=Touch.ImpactNormal.GetSafeNormal2D();
        if (Clip)
        {
            const double Weight=FMath::SmoothStep(0.,1.,FMath::Clamp(Band/56.,0.,1.));
            const double Nose=.41+.59*Weight;
            Normal=-Way*Nose-Lateral*(FMath::Sign(Offset)*FMath::Sqrt(FMath::Max(0.,1.-Nose*Nose)));
        }
        else if (Normal.IsNearlyZero() && End>285.) Normal=-Way;
        if (FVector::DotProduct(Normal,Way)>-.14) return false;
        const FVector Before = Other->Road.Velocity;
        Road.Velocity = Pace*Front;
        Road.YawRate = float(Transmission.YawRate);
        Road.ResolveVehicleImpact(Other->Road,Normal,A,B);
        const FVector Delta = Other->Road.Velocity-Before;
        if (Delta.SizeSquared2D()<.01)
        {
            // On the first frame of separation, leave a moving car time
            // to clear the corner. Room must still pass on the next step.
            if (!Clip || FVector::DotProduct(Before-Road.Velocity,Normal)>=0.) return false;
            Waiting=Other;
            return true;
        }
        const double Keeps = FMath::Clamp(FVector::DotProduct(Road.Velocity,Way),0.,FMath::Abs(Pace));
        Transmission.Speed = FMath::Sign(Pace)*Keeps;
        Transmission.YawRate += FMath::Clamp(double(Road.YawRate)-Transmission.YawRate,-.095,.095);
        Other->Road.ApplyChassisImpulse(Delta,Other->GetActorForwardVector(),Other->GetActorRightVector());
        Other->SetActorTickEnabled(true);
        Waiting = Other;
        if (GetWorld()->GetTimeSeconds()-LastImpact>=.75)
            UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS contact car=%s model=%s speed=%.2f retained=%.2f car_delta=%.2f lever=%.1f mass=%.0f metres=%.2f corner=%d common=%.1f normal=%s"),
                *Other->GetName(),*Other->ModelId,Pace,Transmission.Speed,Delta.Size2D(),B.Size2D(),
                Other->Road.MassKg,Driven*.01,int32(Clip),Band,*Normal.ToCompactString());
        return true;
    };
    bool Settled = false;
    for (int32 I=0; I<Steps; ++I)
    {
        const double Remains = FMath::FindDeltaAngleDegrees(Heading,PalmCrawler::ExitHeading);
        const PalmCrawler::FStep Step = bPresenting
            ? Transmission.LeaveStand(Remains,StepDt,bPresenting)
            : Transmission.Advance({Throttle,Steering,bBrake || bParking},StepDt);
        const bool Travels = FMath::Abs(Step.Travel)>.0001, Turns = FMath::Abs(Step.Turn)>.000001;
        FHitResult Obstacle;
        if (Travels || Turns || !Settled)
        {
            if (!MoveOne(Step, StepDt, Obstacle))
            {
                const double Pace = FMath::Abs(Transmission.Speed);
                bool KeptTurn = false, KeptDrive = false;
                if (Travels && Turns)
                {
                    FHitResult Other;
                    KeptTurn = MoveOne({0., Step.Turn}, StepDt, Other);
                    if (!KeptTurn) KeptDrive = MoveOne({Step.Travel, 0.}, StepDt, Other);
                }
                const bool Yielding = !KeptDrive && ShareImpact(Obstacle,Step);
                Transmission.Block(!KeptDrive && !Yielding, !KeptTurn && !Yielding);
                if (Travels || Turns)
                {
                    bBlocked = true;
                    bPresenting = false;
                    Bump(Obstacle, Pace);
                }
            }
            else if ((Travels || Turns) && Obstacle.bBlockingHit) Bump(Obstacle, FMath::Abs(Transmission.Speed));
            Settled = true;
        }
        const double Sweep = FMath::Clamp(FMath::FindDeltaAngleDegrees(Azimuth,SightYaw),-84.*StepDt,84.*StepDt);
        const double NewYaw = FMath::UnwindDegrees(Azimuth+Sweep);
        const double NewPitch = PalmCrawler::FDrive::Towards(Elevation,SightPitch,37.*StepDt);
        if (FMath::Abs(Sweep)>.00001 || FMath::Abs(NewPitch-Elevation)>.00001)
        {
            FHitResult Touch;
            if (Room(Foot,Grade,NewYaw,NewPitch,Touch,true))
            {
                Azimuth = NewYaw;
                Elevation = NewPitch;
            }
            else
            {
                SightYaw = Azimuth;
                SightPitch = Elevation;
                bBlocked = true;
                Bump(Touch,0.);
                if (bParking)
                {
                    bParking = false;
                    RefusedUntil = GetWorld()->GetTimeSeconds()+2.;
                UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS park=turret_blocked by=%s"),
                    *GetNameSafe(Touch.GetActor()));
                }
            }
        }
    }
    Sync();
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now-LastReport>=.37)
    {
        LastReport = Now;
        UE_LOG(LogTemp,Display,TEXT("PALM_MANTIS foot=(%.1f,%.1f,%.1f) yaw=%.1f grade=%.1f,%.1f kmh=%.2f turn=%.3f gun=%.1f,%.1f run=%.1f,%.1f metres=%.2f gas=%.2f hand=%.2f brake=%d blocked=%d t=%.2f"),
            Foot.X,Foot.Y,Foot.Z,Heading,Grade.Pitch,Grade.Roll,Speed*.036,Transmission.YawRate,
            Azimuth,Elevation,Transmission.LeftRun,Transmission.RightRun,Driven*.01,Throttle,Steering,int32(bBrake || bParking),int32(bBlocked),Now);
    }
}
