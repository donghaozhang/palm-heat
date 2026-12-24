#include "PalmRoadDynamics.h"

void FPalmRoadDynamics::Configure(const FString& Id, bool Bike, const FVector& Size)
{
    const bool Heavy = Size.X > 600.f || Size.Z > 240.f;
    const bool Sports = Id == TEXT("Ronin") || Id == TEXT("VantaGT") || Id == TEXT("ThresherGT") || Id == TEXT("Scythe");
    bPalmettoPrototype = Id == TEXT("Palmetto");
    if (bPalmettoPrototype)
    {

        FrontDriveShare = 0.f;
        TyreGrip = 840.f;
        RideFrequency = 8.8f;
        PitchCompliance = .0048f;
        RollCompliance = .0072f;
        const float CgHeight = float(Size.Z) * .34f;
        const float Track = FMath::Max(100.f, float(Size.Y) * .81f);
        const float Wheelbase = FrontAxle + RearAxle;
        LoadTransferRatio = FMath::Clamp(CgHeight / Wheelbase, .12f, .34f);
        ImpactPitchScale = FMath::RadiansToDegrees(.17f * CgHeight / (.27f * Wheelbase * Wheelbase));
        ImpactRollScale = FMath::RadiansToDegrees(.12f * CgHeight / (.32f * Track * Track));
    }
    if (Bike)
    {
        const bool Scooter = Id == TEXT("Scooter");
        MotorAcceleration = Scooter ? 360.f : 710.f;
        TopSpeed = Scooter ? 1750.f : 3200.f;
        BrakeDeceleration = 840.f;
        SteeringLock = 36.f;
    }
    else if (Heavy)
    {
        MotorAcceleration = 255.f;
        TopSpeed = 1900.f;
        BrakeDeceleration = 755.f;
        TyreGrip = 730.f;
        SteeringLock = 38.f;
    }
    else if (Sports)
    {
        MotorAcceleration = 630.f;
        TopSpeed = 3450.f;
        BrakeDeceleration = 1050.f;
        TyreGrip = 985.f;
    }
}

void FPalmRoadDynamics::ResetMotion()
{
    Velocity = FVector::ZeroVector;
    YawRate = SteerAngle = Power = Handbrake = 0.f;
    LongAcceleration = LateralAcceleration = 0.f;
    if (bPalmettoPrototype)
    {
        BodyPitch = BodyRoll = PitchRate = RollRate = 0.f;
        FrontCornering = RearCornering = 0.f;
    }
}

float FPalmRoadDynamics::Sliding(float Along, float Aside, float& OutBeta) const
{
    OutBeta = 0.f;
    if (!bHeld || Along < 150.f) return 0.f;                    // backwards the front wheels are the tail: nothing to catch there
    OutBeta = FMath::Atan2(Aside, Along);
    return FMath::SmoothStep(.12f, .6f, FMath::Abs(OutBeta));
}

void FPalmRoadDynamics::Step(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
    bool ParkBrake, float FrontContact, float RearContact, float Grade)
{
    if (bPalmettoPrototype)
    {
        StepPalmetto(Dt,Forward,Right,Pedal,Steering,ParkBrake,FrontContact,RearContact,Grade);
        return;
    }
    const float U = FVector::DotProduct(Velocity, Forward);
    const float V = FVector::DotProduct(Velocity, Right);
    const float Speed = FMath::Abs(U);
    const float Wheelbase = FrontAxle + RearAxle;
    const float FrontWeight = RearAxle / Wheelbase;
    const float RearWeight = 1.f - FrontWeight;
    const float Contact = FrontWeight * FrontContact + RearWeight * RearContact;
    const float Lock = FMath::Lerp(SteeringLock, 8.f, FMath::Clamp(Speed / 2800.f, 0.f, 1.f));
    float Beta = 0.f;
    const float Slide = Sliding(U, V, Beta);
    // With the tail out he turns the front wheels to where the car goes, unless it is he who throws it round with the hand brake.
    const float Catch = Slide * (1.f - Handbrake) * FMath::Clamp(Beta, -.5f, .5f) * .6f;
    const float Wants = FMath::DegreesToRadians(Steering * Lock), Full = FMath::DegreesToRadians(SteeringLock);
    const float TargetAngle = Slide > 0.f ? FMath::Clamp(Wants + Catch, -Full, Full) : Wants;           // he may do the same, and the wheels go no further than they can
    SteerAngle = FMath::FInterpConstantTo(SteerAngle, TargetAngle, Dt, FMath::DegreesToRadians(95.f));
    Handbrake = FMath::FInterpConstantTo(Handbrake, ParkBrake ? 1.f : 0.f, Dt, 7.f);

    const bool Opposing = Pedal * U < -5.f;
    const float DesiredPower = Opposing || ParkBrake ? 0.f : Pedal;
    Power = FMath::FInterpConstantTo(Power, DesiredPower, Dt, FMath::Abs(DesiredPower) > FMath::Abs(Power) ? 4.2f : 9.f);
    const float Limit = Power >= 0.f ? TopSpeed : 580.f;
    const float Torque = FMath::Clamp(1.f - FMath::Square(Speed / Limit), 0.f, 1.f);
    const float Drive = Power * Torque * MotorAcceleration * (Power < 0.f ? .58f : 1.f) * Contact;
    const float Rolling = 30.f + .000042f * Speed * Speed;
    const float HandBrake = 620.f - (bHeld ? 190.f * FMath::Max(Slide, FMath::Min(1.f, FMath::Abs(Steering))) : 0.f);      // in a turn it has only the rear wheels to pull with
    const float Brake = (Opposing ? BrakeDeceleration * FMath::Abs(Pedal) : 0.f) + Handbrake * HandBrake;

    const float Resistance = -FMath::Sign(U) * FMath::Min(Speed / Dt, (Rolling + Brake) * Contact);
    const float LongForce = Drive + Resistance - 980.f * Grade * Contact;

    float SinSteer, CosSteer;
    FMath::SinCos(&SinSteer, &CosSteer, SteerAngle);
    const float FrontSlip = (V + YawRate * FrontAxle) * CosSteer - U * SinSteer;
    const float RearSlip = V - YawRate * RearAxle;
    const float Transfer = bHeld ? FMath::Clamp(LongAcceleration * .00015f, -.16f, .16f) : FMath::Clamp(LongAcceleration * .000085f, -.11f, .11f);
    const float FrontGrip = TyreGrip * (FrontWeight - Transfer) * FrontContact;
    const float Spun = .42f * Slide * FMath::Max(0.f, Power) * (1.f - Handbrake);        // on the gas the tail stays out as long as he wants it to
    const float RearGrip = TyreGrip * (RearWeight + Transfer) * RearContact * (1.f - (bHeld ? .74f : .76f) * Handbrake) * (1.f - Spun);
    const float FrontForce = FMath::Clamp(-FrontSlip * 11.f * FrontWeight, -FrontGrip, FrontGrip);
    const float RearForce = FMath::Clamp(-RearSlip * 12.f * RearWeight, -RearGrip, RearGrip);
    const float LateralForce = FrontForce * CosSteer + RearForce;
    const FVector Accel = Forward * (LongForce - FrontForce * SinSteer) + Right * LateralForce;
    Velocity += Accel * Dt;
    const float YawInertia = .27f * Wheelbase * Wheelbase;
    // A slide that still grows is held more than one that comes back, so the hand brake turns the car round a corner and not round itself.
    const float Hold = Slide * (YawRate * V < 0.f ? 2.0f : 1.1f) + (bHeld ? .1f * Handbrake : 0.f);
    YawRate += ((FrontAxle * FrontForce * CosSteer - RearAxle * RearForce) / YawInertia - (.55f + Hold) * YawRate) * Dt;
    YawRate = FMath::Clamp(YawRate, -2.5f, 2.5f);
    if (Velocity.SizeSquared2D() < 5.f * 5.f && FMath::IsNearlyZero(DesiredPower) && FMath::Abs(Grade) < .02f)
    {
        Velocity = FVector::ZeroVector;
        YawRate = 0.f;
    }
    const float Follow = 1.f - FMath::Exp(-Dt * 7.f);
    LongAcceleration = FMath::Lerp(LongAcceleration, float(FVector::DotProduct(Accel, Forward)), Follow);
    LateralAcceleration = FMath::Lerp(LateralAcceleration, LateralForce, Follow);
}

void FPalmRoadDynamics::StepPalmetto(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
    bool ParkBrake, float FrontContact, float RearContact, float Grade)
{
    const float U = FVector::DotProduct(Velocity, Forward);
    const float V = FVector::DotProduct(Velocity, Right);
    const float Speed = FMath::Abs(U);
    const float Wheelbase = FrontAxle + RearAxle;
    const float FrontWeight = RearAxle / Wheelbase;
    const float RearWeight = 1.f - FrontWeight;
    const float Contact = FrontWeight * FrontContact + RearWeight * RearContact;
    const float Lock = FMath::Lerp(SteeringLock, 8.f, FMath::Clamp(Speed / 2800.f, 0.f, 1.f));
    float Beta = 0.f;
    const float Slide = Sliding(U, V, Beta);
    const float Catch = Slide * (1.f - Handbrake) * FMath::Clamp(Beta, -.5f, .5f) * .6f;
    const float Wants = FMath::DegreesToRadians(Steering * Lock), Full = FMath::DegreesToRadians(SteeringLock);
    const float TargetAngle = Slide > 0.f ? FMath::Clamp(Wants + Catch, -Full, Full) : Wants;
    const float ReturnSpeed = FMath::Lerp(95.f,138.f, FMath::Clamp(Speed / 1300.f, 0.f, 1.f));
    const bool bUnwinding = FMath::Abs(TargetAngle) < FMath::Abs(SteerAngle) || TargetAngle * SteerAngle < 0.f;
    SteerAngle = FMath::FInterpConstantTo(SteerAngle, TargetAngle, Dt, FMath::DegreesToRadians(bUnwinding ? ReturnSpeed : 95.f));
    Handbrake = FMath::FInterpConstantTo(Handbrake, ParkBrake ? 1.f : 0.f, Dt, 7.f);

    const bool Opposing = Pedal * U < -5.f;
    const float DesiredPower = Opposing || ParkBrake ? 0.f : Pedal;
    Power = FMath::FInterpConstantTo(Power, DesiredPower, Dt, FMath::Abs(DesiredPower) > FMath::Abs(Power) ? 4.2f : 9.f);
    const float Limit = Power >= 0.f ? TopSpeed : 580.f;
    const float Torque = FMath::Clamp(1.f - FMath::Square(Speed / Limit), 0.f, 1.f);
    const float Drive = Power * Torque * MotorAcceleration * (Power < 0.f ? .58f : 1.f);
    const float Rolling = 30.f + .000042f * Speed * Speed;
    const float ServiceBrake = Opposing ? BrakeDeceleration * FMath::Abs(Pedal) : 0.f;
    const float WheelBrake = ServiceBrake + Handbrake * 620.f;
    const float BrakeSign = -FMath::Sign(U);
    const float StopScale = WheelBrake > 0.f ? FMath::Min(1.f, Speed / (Dt*WheelBrake)) : 1.f;
    const float Transfer = FMath::Clamp(LongAcceleration / 980.f * LoadTransferRatio, -.21f, .21f);
    const float FrontLoad = FMath::Clamp(FrontWeight - Transfer, .15f, .85f);
    const float FrontGrip = TyreGrip * FrontLoad * FrontContact;
    const float RearGrip = TyreGrip * (1.f-FrontLoad) * RearContact;

    float SinSteer, CosSteer;
    FMath::SinCos(&SinSteer, &CosSteer, SteerAngle);
    const float FrontSlip = (V + YawRate * FrontAxle) * CosSteer - U * SinSteer;
    const float RearSlip = V - YawRate * RearAxle;

    const auto Cornering = [Speed,Dt](float Slip, float Grip, float Stiffness, float& Prior)
    {
        const float RollingSpeed = FMath::Max(390.f, Speed);
        const float SlipAngle = FMath::Atan(Slip / RollingSpeed);
        const float Curve = FMath::Clamp(SlipAngle * Stiffness,-4.f,4.f);
        const float Demand = -Grip * (2.f/(1.f+FMath::Exp(-2.f*Curve))-1.f);
        const float RelaxSeconds = FMath::Clamp(30.f / RollingSpeed,.022f,.075f);
        Prior = FMath::Lerp(Prior,Demand,1.f-FMath::Exp(-Dt/RelaxSeconds));
        return FMath::Clamp(Prior,-Grip,Grip);
    };
    const float FrontLongWant = Drive * FrontDriveShare + BrakeSign * ServiceBrake * .64f * StopScale;
    const float RearLongWant = Drive * (1.f-FrontDriveShare) + BrakeSign * (ServiceBrake*.36f + Handbrake*620.f) * StopScale;
    const float FrontLatWant = Cornering(FrontSlip,FrontGrip,7.2f,FrontCornering);
    const float RearLatWant = Cornering(RearSlip,RearGrip,9.1f,RearCornering)*(1.f-.76f*Handbrake);

    const auto Combined = [](float Long, float Lat, float Grip)
    {
        const float Scale = FMath::Min(1.f, Grip/FMath::Max(1.f,FMath::Sqrt(Long*Long + Lat*Lat)));
        return FVector2f(Long*Scale,Lat*Scale);
    };
    const FVector2f FrontForce = Combined(FrontLongWant,FrontLatWant,FrontGrip);
    const FVector2f RearForce = Combined(RearLongWant,RearLatWant,RearGrip);
    const float FrontLateral = FrontForce.X * SinSteer + FrontForce.Y * CosSteer;
    const float LateralForce = FrontLateral + RearForce.Y;
    const float Coasting = -FMath::Sign(U)*FMath::Min(Speed/Dt,Rolling*Contact);
    const float LongForce = FrontForce.X*CosSteer - FrontForce.Y*SinSteer + RearForce.X + Coasting - 980.f*Grade*Contact;
    const FVector Accel = Forward*LongForce + Right*LateralForce;
    Velocity += Accel * Dt;
    const float YawInertia = .27f * Wheelbase * Wheelbase;

    const float Straightening = 1.f-FMath::Clamp(FMath::Abs(SteerAngle)/FMath::DegreesToRadians(15.f),0.f,1.f);
    const float YawDamping = .55f + Straightening*FMath::Clamp(Speed/900.f,0.f,1.f)*1.15f + Slide * (YawRate * V < 0.f ? 2.f : 1.1f);
    YawRate += ((FrontAxle * FrontLateral - RearAxle * RearForce.Y) / YawInertia - YawDamping * YawRate) * Dt;
    YawRate = FMath::Clamp(YawRate, -2.5f, 2.5f);
    if (Velocity.SizeSquared2D() < 5.f * 5.f && FMath::IsNearlyZero(DesiredPower) && FMath::Abs(Grade) < .02f)
    {
        Velocity = FVector::ZeroVector;
        YawRate = 0.f;
    }
    const float Follow = 1.f - FMath::Exp(-Dt * 7.f);
    LongAcceleration = FMath::Lerp(LongAcceleration, float(FVector::DotProduct(Accel, Forward)), Follow);
    LateralAcceleration = FMath::Lerp(LateralAcceleration, LateralForce, Follow);

    if (bPalmettoPrototype)
    {

        const float TargetPitch = FMath::Clamp(float(FVector::DotProduct(Accel, Forward)) * PitchCompliance, -5.5f, 4.f);
        const float TargetRoll = FMath::Clamp(-LateralForce * RollCompliance, -6.5f, 6.5f);
        const float Stiffness = RideFrequency * RideFrequency;
        const float Damping = 2.f * .70f * RideFrequency;
        PitchRate += ((TargetPitch - BodyPitch) * Stiffness - PitchRate * Damping) * Dt;
        RollRate += ((TargetRoll - BodyRoll) * Stiffness - RollRate * Damping) * Dt;
        BodyPitch += PitchRate * Dt;
        BodyRoll += RollRate * Dt;
    }
}

void FPalmRoadDynamics::ApplyChassisImpulse(const FVector& VelocityChange, const FVector& Forward, const FVector& Right)
{
    if (!bPalmettoPrototype || VelocityChange.SizeSquared2D() < FMath::Square(24.f)) return;
    PitchRate = FMath::Clamp(PitchRate + float(FVector::DotProduct(VelocityChange, Forward)) * ImpactPitchScale, -75.f, 75.f);
    RollRate = FMath::Clamp(RollRate - float(FVector::DotProduct(VelocityChange, Right)) * ImpactRollScale, -65.f, 65.f);
}

bool FPalmRoadDynamics::HasSettled() const
{
    return !bPalmettoPrototype || (FMath::Abs(BodyPitch) + FMath::Abs(BodyRoll) < .045f &&
                            FMath::Abs(PitchRate) + FMath::Abs(RollRate) < .15f);
}

void FPalmRoadDynamics::ResolveImpact(const FVector& Normal, const FVector& ContactOffset)
{
    const FVector N = Normal.GetSafeNormal2D();
    const float Into = -FVector::DotProduct(Velocity, N);
    if (Into <= 0.f || N.IsNearlyZero()) return;
    const FVector Tangent = Velocity + N * Into;
    const float Slip = Tangent.Size2D();
    const float Drag = FMath::Min(Slip, .22f * Into);
    Velocity = Tangent - Tangent.GetSafeNormal2D() * Drag + N * (Into > 140.f ? .065f * Into : 0.f);
    const float Lever = FVector::CrossProduct(ContactOffset, N).Z;
    YawRate = FMath::Clamp(YawRate + Lever * Into / FMath::Square(FrontAxle + RearAxle), -1.9f, 1.9f);
}

void FPalmRoadDynamics::ResolveVehicleImpact(FPalmRoadDynamics& Other, const FVector& Normal,
    const FVector& Here, const FVector& There)
{
    const FVector N = Normal.GetSafeNormal2D();
    const FVector AroundA(-Here.Y, Here.X, 0.), AroundB(-There.Y, There.X, 0.);
    const FVector Relative = Velocity + AroundA * YawRate - Other.Velocity - AroundB * Other.YawRate;
    const float Closing = -FVector::DotProduct(Relative, N);
    if (Closing <= 0.f || N.IsNearlyZero()) return;

    const float InvMassA = 1.f / MassKg, InvMassB = 1.f / Other.MassKg;
    const float InvYawA = InvMassA / (.27f * FMath::Square(FrontAxle + RearAxle));
    const float InvYawB = InvMassB / (.27f * FMath::Square(Other.FrontAxle + Other.RearAxle));
    const FVector Tangent(-N.Y, N.X, 0.);
    auto EffectiveMass = [&](const FVector& Dir)
    {
        return 1. / (InvMassA + InvMassB + FMath::Square(FVector::DotProduct(AroundA, Dir)) * InvYawA
            + FMath::Square(FVector::DotProduct(AroundB, Dir)) * InvYawB);
    };
    const double NormalImpulse = Closing * (Closing > 140.f ? 1.08f : 1.f) * EffectiveMass(N);
    const double Friction = FMath::Clamp(-FVector::DotProduct(Relative, Tangent) * EffectiveMass(Tangent),
        -.24 * NormalImpulse, .24 * NormalImpulse);
    const FVector Impulse = NormalImpulse * N + Friction * Tangent;
    Velocity += Impulse * InvMassA;
    Other.Velocity -= Impulse * InvMassB;
    YawRate = FMath::Clamp(YawRate + float(FVector::DotProduct(AroundA, Impulse)) * InvYawA, -2.5f, 2.5f);
    Other.YawRate = FMath::Clamp(Other.YawRate - float(FVector::DotProduct(AroundB, Impulse)) * InvYawB, -2.5f, 2.5f);
}
