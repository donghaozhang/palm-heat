#include "PalmMantisPawn.h"
#include "GulfCharacter.h"
#include "PalmMantisParts.h"
#include "PalmRiftTank.h"
#include "PalmSound.h"

#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"

bool APalmMantisPawn::Board(AGulfCharacter& Player, const TSharedPtr<FPalmRiftTank>& Exhibit)
{
    APlayerController* PC = Cast<APlayerController>(Player.GetController());
    UWorld* World = Player.GetWorld();
    if (!PC || !World || !Exhibit || !Exhibit->CanDrive() || !Exhibit->InReach(Player.GetActorLocation())
        || !Exhibit->Foundation() || !Exhibit->Moving->Ready() || Player.IsDead() || Player.IsWeaponWheelOpen()
        || !Player.GetCharacterMovement()->IsMovingOnGround()) return false;
    FCollisionQueryParams Entry(SCENE_QUERY_STAT(PalmMantisBoard), false, &Player);
    FHitResult Reach;
    if (!World->LineTraceSingleByChannel(Reach, Player.GetActorLocation() + FVector(0., 0., 30.),
        Exhibit->Place(FVector(0.,0.,115.)), ECC_Visibility, Entry) || !Exhibit->Owns(Reach.GetComponent()))
        return false;

    const FVector Base = Exhibit->Dock.GetLocation();
    const FQuat Orientation = Exhibit->Dock.GetRotation() * FRotator(0.,180.,0.).Quaternion();
    const FVector Centre = Base + Orientation.GetUpVector() * Belly;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    APalmMantisPawn* Unit = World->SpawnActor<APalmMantisPawn>(Centre, Orientation.Rotator(), Spawn);
    if (!Unit) return false;
    Unit->Stand = Exhibit;
    Unit->Foot = Base;
    Unit->Grade = Orientation.Rotator();
    Unit->Heading = Unit->Grade.Yaw;
    Unit->SightPitch = -3.85;
    Unit->ModelId = TEXT("Mantis07");
    Unit->DisplayName = TEXT("Mantis 07");
    Unit->Dimensions = FVector(628.,332.,261.);
    Unit->HullExtentOld = FVector(301.,164.,79.);
    Unit->Hull->SetBoxExtent(Unit->HullExtentOld);
    Unit->Hull->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Unit->ModelRoot->SetRelativeLocation(FVector(0., 0., -Belly));
    Unit->Road.Configure(TEXT("SwatTruck"), false, Unit->Dimensions);
    Unit->Road.MassKg = 14400.f;
    Unit->Road.TopSpeed = PalmCrawler::Top;
    if (!Unit->Assemble(*Exhibit->Moving))
    {
        Unit->Stand.Reset();
        Unit->Destroy();
        return false;
    }

    Unit->Parking = MakeShared<FPalmMantisPark>();
    Unit->Driver = &Player;
    Unit->BoardingController = PC;
    Unit->ExitCapsule = Player.GetActorLocation();
    Unit->bDriverTickWasEnabled = Player.IsActorTickEnabled();
    Unit->ExitUnlockTime = World->GetTimeSeconds()+.42f;
    // On its original pedestal the nose faces a wall. A short powered
    // pivot lines the tracks up with the exit. Steering cancels the pivot.
    Unit->bPresenting = FVector::Dist2D(Base, Exhibit->Foundation()->GetComponentLocation()) < 40.
        && FMath::Abs(FMath::FindDeltaAngleDegrees(Unit->Heading, 90.)) < 3.;
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.GetCharacterMovement()->DisableMovement();
    Player.SetActorEnableCollision(false);
    Player.AttachToComponent(Unit->Hull, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Player.SetActorHiddenInGame(true);
    Exhibit->Parked(false, Exhibit->Dock);
    Unit->SetActorTickInterval(0.f);
    Unit->SetActorTickEnabled(true);
    PC->Possess(Unit);
    if (PC->GetPawn() != Unit)
    {
        Unit->Destroy(); // EndPlay restores the previous pawn and its collision
        return false;
    }
    Unit->Boom->SetComponentTickEnabled(false);
    UPalmSound::Play(Unit, TEXT("car_start"), Centre, .64f, .66f);
    Unit->Bass = UPalmSound::Loop(Unit->Hull, TEXT("truck_engine_low"));
    Unit->Growl = UPalmSound::Loop(Unit->Hull, TEXT("truck_engine_high"));
    Unit->Tracks = UPalmSound::Loop(Unit->Hull, TEXT("tire_roll_loop"));
    Unit->Animate(0.f);
    UE_LOG(LogTemp, Display, TEXT("PALM_MANTIS drive=1 foot=%s yaw=%.2f pivot=%d loops=%d%d%d t=%.2f"),
        *Base.ToCompactString(), Unit->Heading, int32(Unit->bPresenting), int32(Unit->Bass.IsValid()),
        int32(Unit->Growl.IsValid()), int32(Unit->Tracks.IsValid()), World->GetTimeSeconds());
    return true;
}

void APalmMantisPawn::SetupPlayerInputComponent(UInputComponent* In)
{
    APawn::SetupPlayerInputComponent(In);
    In->BindAxis(TEXT("GulfForward"), this, &APalmMantisPawn::Pedal);
    In->BindAxis(TEXT("GulfRight"), this, &APalmMantisPawn::TurnTrack);
    In->BindAxisKey(EKeys::MouseX, this, &APalmMantisPawn::LookSide);
    In->BindAxisKey(EKeys::MouseY, this, &APalmMantisPawn::LookHigh);
    In->BindKey(EKeys::F, IE_Pressed, this, &APalmMantisPawn::Park);
    In->BindKey(EKeys::SpaceBar, IE_Pressed, this, &APalmMantisPawn::BrakeOn);
    In->BindKey(EKeys::SpaceBar, IE_Released, this, &APalmMantisPawn::BrakeOff).bExecuteWhenPaused=true;
    In->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &APalmMantisPawn::Fire);
    In->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &APalmMantisPawn::AimOn);
    In->BindKey(EKeys::RightMouseButton, IE_Released, this, &APalmMantisPawn::AimOff).bExecuteWhenPaused=true;
    In->BindKey(EKeys::C, IE_Pressed, this, &APalmMantisPawn::BackOn);
    In->BindKey(EKeys::C, IE_Released, this, &APalmMantisPawn::BackOff).bExecuteWhenPaused=true;
    In->BindKey(EKeys::Home, IE_Pressed, this, &APalmMantisPawn::Align);
    In->BindKey(EKeys::V, IE_Pressed, this, &APalmMantisPawn::Align);
}

void APalmMantisPawn::Pedal(float V) { Throttle = FMath::IsFinite(V) ? FMath::Clamp(V,-1.f,1.f) : 0.f; }
void APalmMantisPawn::TurnTrack(float V) { Steering = FMath::IsFinite(V) ? FMath::Clamp(V,-1.f,1.f) : 0.f; }
void APalmMantisPawn::BrakeOn() { bBrake = true; bPresenting = false; }
void APalmMantisPawn::BrakeOff() { bBrake = false; }
void APalmMantisPawn::AimOn() { bScope = true; }
void APalmMantisPawn::AimOff() { bScope = false; }
void APalmMantisPawn::BackOn() { bRear = true; LensReach = -1.f; Trail.Cut(); }
void APalmMantisPawn::BackOff() { bRear = false; LensReach = -1.f; Trail.Cut(); }
void APalmMantisPawn::Align() { SightYaw = 0.; SightPitch = bParking ? 0. : -3.85; }
void APalmMantisPawn::LookSide(float V)
{
    if (!bRear && !bParking && FMath::IsFinite(V) && FMath::Abs(V)<150.f)
        SightYaw = FMath::UnwindDegrees(SightYaw + V*(bScope ? .19 : .55));
}
void APalmMantisPawn::LookHigh(float V)
{
    if (!bRear && !bParking && FMath::IsFinite(V) && FMath::Abs(V)<150.f)
        SightPitch = FMath::Clamp(SightPitch - V*(bScope ? .13 : .28), -11., 18.);
}

void APalmMantisPawn::Park()
{
    if (GetWorld()->GetTimeSeconds()<ExitUnlockTime) return;
    if (bParking) { bParking = false; return; }
    bParking = true;
    bPresenting = bScope = bRear = false;
    Align();
}

bool APalmMantisPawn::FindExit(FVector& At, FRotator& Facing) const
{
    if (!Driver) return false;
    const UCapsuleComponent* Capsule = Driver->GetCapsuleComponent();
    const float Half = Capsule->GetScaledCapsuleHalfHeight(), Radius = Capsule->GetScaledCapsuleRadius();
    const FRotator Level(0.,Heading,0.);
    FCollisionQueryParams Test(SCENE_QUERY_STAT(PalmMantisExit), false, this);
    Test.AddIgnoredActor(Driver);
    const auto Fits = [&](FVector Offset)
    {
        const FVector Spot = Foot + Level.RotateVector(Offset);
        FHitResult Floor;
        if (!Ground(Spot,115.f,178.f,Floor) || Floor.ImpactNormal.Z < .77 || FMath::Abs(Floor.ImpactPoint.Z - Foot.Z) > 98.) return false;
        At = Floor.ImpactPoint + FVector(0.,0.,Half + 4.);
        if (GetWorld()->OverlapBlockingTestByChannel(At, FQuat::Identity, ECC_Pawn,
            FCollisionShape::MakeCapsule(Radius+2.f,Half), Test)) return false;
        // No dismount through the other side of a fence or a parked car.
        const FVector Lip = Foot + Level.RotateVector(Offset.GetSafeNormal2D() * 145.) + FVector(0.,0.,134.);
        if (GetWorld()->SweepTestByChannel(Lip, At+FVector(0.,0.,21.), FQuat::Identity, ECC_Pawn,
            FCollisionShape::MakeSphere(24.f), Test)) return false;
        // At the usual dismount he looks square across the track from
        // slightly left of the joint. Keep the cut visible above his right
        // shoulder, even after the chassis has been turned round.
        const bool Alongside = FMath::Abs(Offset.Y) >= 265. && FMath::Abs(Offset.X) <= 90.;
        const double Look = Alongside ? Heading - FMath::Sign(Offset.Y) * 90. :
            (Foot-At).Rotation().Yaw;
        Facing = FRotator(0., FMath::UnwindDegrees(Look), 0.);
        return true;
    };
    // Same lateral relation to the seam as the original bag practice
    // stance. A wall or an occupied landing spot still vetoes this side.
    for (double Side : {1.,-1.})
        if (Fits(FVector(-84.*Side,286.*Side,0.))) return true;
    for (double Pad : {269., 319., 366.})
        for (double Side : {1.,-1.})
            for (double X : {0.,-130.,139.,-233.,225.})
                if (Fits(FVector(X,Side*Pad,0.))) return true;
    for (double Y : {0.,115.,-115.}) if (Fits(FVector(-405.,Y,0.))) return true;
    return false;
}

bool APalmMantisPawn::TryExit()
{
    if (!Driver || bLeaving || !Stand || GetWorld()->GetTimeSeconds() < ExitUnlockTime) return false;
    if (FMath::Abs(Transmission.Speed)>2. || FMath::Abs(Transmission.YawRate)>.002 ||
        FMath::Abs(Azimuth)>.1 || FMath::Abs(Elevation)>.1)
    {
        bParking = true;
        bPresenting = false;
        Align();
        return false;
    }
    auto* PC = Cast<APlayerController>(GetController());
    FVector Exit;
    FRotator Face;
    if (!PC || !FindExit(Exit, Face))
    {
        bParking = false;
        RefusedUntil = GetWorld()->GetTimeSeconds()+2.;
        UE_LOG(LogTemp, Display, TEXT("PALM_MANTIS exit=blocked foot=%s"), *Foot.ToCompactString());
        return false;
    }
    bLeaving = true;
    ACharacter* Player = Driver;
    Driver = nullptr;
    Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Stand->Parked(true, FTransform(Grade.Quaternion()*FRotator(0.,180.,0.).Quaternion(),Foot));
    Stand.Reset();
    Player->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Player->SetActorLocationAndRotation(Exit,Face,false,nullptr,ETeleportType::TeleportPhysics);
    Player->SetActorHiddenInGame(false);
    Player->SetActorEnableCollision(true);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    PC->Possess(Player);
    if (AGulfCharacter* Hero = Cast<AGulfCharacter>(Player)) Hero->OnVehicleExit();
    PC->SetControlRotation(Face);
    PC->SetViewTarget(Player);
    // No receipt on a blocked exit, a forced dismount, or EndPlay's
    // emergency restoration. Record the real parking and landing locations.
    if (Parking && PC->GetPawn() == Player && Player->GetActorEnableCollision() && !Player->IsHidden()
        && !Player->GetAttachParentActor() && FVector::Dist(Player->GetActorLocation(), Exit) < 2.)
    {
        Parking->ParkedAt = Foot;
        Parking->LandedAt = Exit;
        Parking->OnFoot = Player;
    }
    UPalmSound::Play(Player,TEXT("weapon_switch"),Exit,.55f,.72f);
    UE_LOG(LogTemp, Display, TEXT("PALM_MANTIS drive=0 exit=%s foot=%s yaw=%.2f metres=%.2f bumps=%d restored=%d t=%.2f"),
        *Exit.ToCompactString(),*Foot.ToCompactString(),Heading,Driven*.01,Impacts,
        int32(PC->GetPawn()==Player && Player->GetActorEnableCollision() && !Player->IsHidden()),GetWorld()->GetTimeSeconds());
    Destroy();
    return true;
}

void APalmMantisPawn::EndPlay(const EEndPlayReason::Type Reason)
{
    for (const auto& Voice : {Bass,Growl,Tracks}) if (Voice.IsValid()) Voice->Stop();
    if (Stand && Reason == EEndPlayReason::Destroyed && Stand->Piloted())
    {
        FVector Spot;
        FRotator Face;
        if (FindExit(Spot,Face)) ExitCapsule = Spot;
        Stand->Parked(true, FTransform(Grade.Quaternion()*FRotator(0.,180.,0.).Quaternion(),Foot));
    }
    Stand.Reset();
    Super::EndPlay(Reason);
}

FVector APalmMantisPawn::GetVelocity() const { return Road.Velocity; }

float APalmMantisPawn::TakeDamage(float Amount, const FDamageEvent& Event, AController* By, AActor* Causer)
{
    // A tracked hull has neither the deformable windows nor the wheel slots
    // of a street car. Large impacts still pass through to the driver.
    if (Amount < 45.f || !Driver) return 0.f;
    return Driver->TakeDamage(Amount*.12f,Event,By,Causer);
}

void APalmMantisPawn::Tick(float Dt)
{
    APawn::Tick(Dt);
    if (const auto* PC=Cast<APlayerController>(GetController()); PC && PC->IsLocalController() && !PC->IsPaused())
    {
        const float Seconds=FMath::Clamp(Dt,0.f,.05f);
        LookSide(PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX)*Seconds*232.f);
        LookHigh(-PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY)*Seconds*216.f);
    }
    if (!Stand || !Driver || bLeaving || Dt <= 0.f) return;
    const auto* Hero = Cast<AGulfCharacter>(Driver);
    if (Hero && Hero->IsDead()) { bParking = true; bPresenting = false; Align(); }
    Motor(FMath::Min(Dt,.14f));
    Animate(Dt);
    Wake(Dt);
    if (bParking) TryExit();
}
