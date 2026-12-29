#include "PalmRoadDynamics.h"

void FPalmRoadDynamics::Configure(const FString& Id, bool Bike, const FVector& Size)
{
    const bool Heavy = Size.X > 600.f || Size.Z > 240.f;
    const bool Sports = Id == TEXT("Ronin") || Id == TEXT("VantaGT") || Id == TEXT("ThresherGT");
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
    else if (Id == TEXT("Cybertruck") || Id == TEXT("SU7") || Id == TEXT("ModelS"))
    {
        // Game tuning, not factory specifications. Keep the same load transfer,
        // wet braking, crash, traction and steering model under manual and assisted input.
        const bool Pickup = Id == TEXT("Cybertruck"), Coupe = Id == TEXT("SU7");
        MotorAcceleration = Pickup ? 768.f : Coupe ? 982.f : 1010.f;
        TopSpeed = Pickup ? 5030.f : Coupe ? 5850.f : 5940.f;
        BrakeDeceleration = Pickup ? 1040.f : Coupe ? 1240.f : 1210.f;
        TyreGrip = Pickup ? 936.f : Coupe ? 1197.f : 1120.f;
        FrontDriveShare = Pickup ? .47f : Coupe ? .31f : .39f;
        SteeringLock = Pickup ? 35.f : Coupe ? 31.f : 32.f;
        RideFrequency = Pickup ? 9.4f : 11.9f;
        RollCompliance = Pickup ? .0047f : .0031f;
        PitchCompliance = Pickup ? .0038f : .00275f;
    }
    else if (Id == TEXT("Calima"))
    {
        // Long wheelbase and rear-biased drive. Leave normal wet grip and the speed-sensitive lock on.
        MotorAcceleration = 897.f;
        TopSpeed = 5480.f;
        BrakeDeceleration = 1270.f;
        TyreGrip = 1190.f;
        FrontDriveShare = .23f;
        SteeringLock = 29.f;
        RideFrequency = 12.7f;
        RollCompliance = .0029f;
        PitchCompliance = .00255f;
    }
    else if (Id == TEXT("Meteora") || Id == TEXT("Scythe") || Id == TEXT("Vespera"))
    {
        // Street gearing, in cm/s. Preserve the engine's high-speed steering
        // falloff and wet grip curve. The lightest chassis changes direction
        // fastest, the long-legged Vespera trades launch for top end.
        const bool Sprint = Id == TEXT("Scythe");
        const bool Touring = Id == TEXT("Vespera");
        MotorAcceleration = Sprint ? 918.f : Touring ? 774.f : 855.f;
        TopSpeed = Sprint ? 5140.f : Touring ? 5560.f : 5350.f;
        BrakeDeceleration = Sprint ? 1290.f : Touring ? 1160.f : 1220.f;
        TyreGrip = Sprint ? 1190.f : Touring ? 1100.f : 1150.f;
        FrontDriveShare = Sprint ? .07f : Touring ? .16f : .32f;
        SteeringLock = Sprint ? 34.f : Touring ? 30.f : 32.f;
        RideFrequency = Sprint ? 13.6f : Touring ? 11.7f : 12.8f;
        RollCompliance = Sprint ? .00265f : Touring ? .0036f : .0031f;
        PitchCompliance = Sprint ? .0022f : Touring ? .0031f : .0026f;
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
    Tyres.Rolls[0] = Tyres.Rolls[1] = Tyres.Loose[0] = Tyres.Loose[1] = Tyres.Floats = Tyres.Asks = 0.f;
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
    if (Tyres.bOn && (bHeld || Tyres.Wet > 0.f))
    {
        StepTyres(Dt, Forward, Right, Pedal, Steering, ParkBrake, FrontContact, RearContact, Grade);
        return;
    }
    if (Tyres.bOn)          // the drivers of the streets on a dry road: as ever
    {
        Tyres.Loose[0] = Tyres.Loose[1] = Tyres.Floats = Tyres.Asks = 0.f;
        Tyres.Rolls[0] = float(FVector::DotProduct(Velocity, Forward));
        Tyres.Rolls[1] = Handbrake > .35f ? 0.f : Tyres.Rolls[0];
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

void FPalmRoadDynamics::Grips(float (&OutHolds)[2])
{
    const float Pace = float(Velocity.Size2D());
    const float Film = FMath::Clamp(Tyres.Wet, 0.f, 1.f) * FMath::Lerp(.45f, .56f, FMath::SmoothStep(700.f, 2400.f, Pace)), Climbs = FMath::SmoothStep(850.f, 1900.f, Pace);
    for (int32 I = 0; I < 2; ++I)
    {
        const float Lift = FMath::Clamp(Tyres.Pool[I], 0.f, 1.f) * Climbs;
        OutHolds[I] = (1.f - Film) * (1.f - (I == 0 ? .8f : .55f) * Lift);          // the rear wheels run in the lane the front ones have cut
        if (I == 0) Tyres.Floats = Lift;
    }
}

/** How fast the wheels go round. They follow what became of their grip a little later, and that lag is what one sees: a wheel locks in a sixth of a second. */
void FPalmRoadDynamics::Turns(float Dt, float Along, float Drive)
{
    const float Front = Along * (1.f - Tyres.Loose[0]) * (1.f - .3f * Tyres.Floats);
    // A strong car that leaves with the foot down turns its rear wheels faster than it goes, on a dry road as well, until it has caught up with them.
    const float Leaves = TopSpeed >= 3400.f ? FMath::Clamp(Power * 2.f - 1.f, 0.f, 1.f) * (1.f - FMath::SmoothStep(120.f, 520.f, FMath::Abs(Along))) : 0.f;
    const float Ahead = FMath::Sign(Drive) * FMath::Max((260.f + 1050.f * FMath::Abs(Power)) * Tyres.Loose[1], 640.f * Leaves);
    const float Rear = Handbrake > .35f ? 0.f : Tyres.Asks > 0.f ? Along * (1.f - .12f * Tyres.Asks) : Along + Ahead;
    Tyres.Rolls[0] = FMath::FInterpConstantTo(Tyres.Rolls[0], Front, Dt, FMath::Abs(Front) < FMath::Abs(Tyres.Rolls[0]) ? 9500.f : 7000.f);
    Tyres.Rolls[1] = FMath::FInterpConstantTo(Tyres.Rolls[1], Rear, Dt, FMath::Abs(Rear) < FMath::Abs(Tyres.Rolls[1]) ? 11000.f : 7000.f);
}

void FPalmRoadDynamics::StepTyres(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
    bool ParkBrake, float FrontContact, float RearContact, float Grade)
{
    const float U = FVector::DotProduct(Velocity, Forward);
    const float V = FVector::DotProduct(Velocity, Right);
    const float Speed = FMath::Abs(U);
    const float Wheelbase = FrontAxle + RearAxle;
    const float FrontWeight = RearAxle / Wheelbase;
    const float RearWeight = 1.f - FrontWeight;
    const float Contact = FrontWeight * FrontContact + RearWeight * RearContact;
    const float Wet = FMath::Clamp(Tyres.Wet, 0.f, 1.f);
    float Holds[2];
    Grips(Holds);

    const float Lock = FMath::Lerp(SteeringLock, 8.f, FMath::Clamp(Speed / 2800.f, 0.f, 1.f));
    float Beta = 0.f;
    float Slide = Sliding(U, V, Beta);
    if (Slide > 0.f || Beta != 0.f) Slide = FMath::Max(Slide, Wet * (1.f - Handbrake) * FMath::SmoothStep(.05f, .3f, FMath::Abs(Beta)) * (1.f - FMath::SmoothStep(.62f, .85f, FMath::Abs(Beta))));        // who drives in the rain is quicker with his hands
    const float Catch = Slide * (1.f - Handbrake) * FMath::Clamp(Beta, -.6f, .6f) * FMath::Lerp(.6f, 1.f, Wet);      // on a wet road only wheels that point where the car goes find a hold again
    const float Wants = FMath::DegreesToRadians(Steering * Lock), Full = FMath::DegreesToRadians(SteeringLock);
    const float TargetAngle = Slide > 0.f ? FMath::Clamp(Wants + Catch, -Full, Full) : Wants;
    SteerAngle = FMath::FInterpConstantTo(SteerAngle, TargetAngle, Dt, FMath::DegreesToRadians(95.f + 60.f * FMath::Max(Tyres.Floats, Slide * Wet)));        // on water the wheel turns by itself
    Handbrake = FMath::FInterpConstantTo(Handbrake, ParkBrake ? 1.f : 0.f, Dt, 7.f);

    const bool Opposing = Pedal * U < -5.f;
    const float DesiredPower = Opposing || ParkBrake ? 0.f : Pedal;
    Power = FMath::FInterpConstantTo(Power, DesiredPower, Dt, FMath::Abs(DesiredPower) > FMath::Abs(Power) ? 4.2f : 9.f);
    const float Limit = Power >= 0.f ? TopSpeed : 580.f;
    const float Torque = FMath::Clamp(1.f - FMath::Square(Speed / Limit), 0.f, 1.f);
    const float Drive = Power * Torque * MotorAcceleration * (Power < 0.f ? .58f : 1.f) * Contact;

    // What presses each axle to the road goes to the front on the brake and to the back on the gas. The brakes may ask for what they were built for: on a dry road that is just there.
    const float Transfer = bHeld ? FMath::Clamp(LongAcceleration * .00015f, -.16f, .16f) : FMath::Clamp(LongAcceleration * .000085f, -.11f, .11f);
    const float Load[2] = { (FrontWeight - Transfer) * FrontContact, (RearWeight + Transfer) * RearContact };
    const float Bite = 1.22f * FMath::Max(TyreGrip, BrakeDeceleration), Rubs = FMath::Lerp(.92f, .72f, Wet);        // a tyre that slides holds less than one that is about to, on a wet road much less
    const float Can[2] = { FMath::Max(1.f, Bite * Holds[0] * Load[0]), FMath::Max(1.f, Bite * Holds[1] * Load[1]) };

    // The foot brake: two thirds of it in front, and the rear wheels get no more than they can use, or every stop would end across the road.
    const float Service = Opposing ? BrakeDeceleration * FMath::Abs(Pedal) * Contact : 0.f;
    const float AskFront = .66f * Service, AskRear = FMath::Min(.34f * Service, .92f * Can[1]);
    const float HandHold = (620.f - (bHeld ? 190.f * FMath::Max(Slide, FMath::Min(1.f, FMath::Abs(Steering))) : 0.f)) * Handbrake * Holds[1] * Contact;
    // The gas: a small share goes to the front wheels.
    const float GasFront = Drive * FrontDriveShare, GasRear = Drive * (1.f - FrontDriveShare);

    // Whoever stands on the brake locks the front wheels, and with too much gas the rear ones spin. The drivers of the streets have a lighter foot: theirs stop short of it.
    const float OverFront = AskFront / Can[0], OverRear = FMath::Abs(GasRear) / Can[1];
    const float Locks = bHeld && Speed > 60.f ? FMath::SmoothStep(.98f, 1.12f, OverFront) : 0.f;
    const float Spins = Handbrake > .35f && Speed > 60.f ? 1.f : bHeld ? FMath::SmoothStep(FMath::Lerp(.96f, .8f, Wet), FMath::Lerp(1.35f, 1.7f, Wet), OverRear) : 0.f;
    Tyres.Loose[0] = FMath::FInterpConstantTo(Tyres.Loose[0], Locks, Dt, Locks > Tyres.Loose[0] ? 7.f : 4.5f);
    Tyres.Loose[1] = FMath::FInterpConstantTo(Tyres.Loose[1], Spins, Dt, Spins > Tyres.Loose[1] ? 6.f : 3.5f);
    const float MostFront = Can[0] * FMath::Lerp(bHeld ? 1.f : .95f, Rubs, Tyres.Loose[0]), MostRear = Can[1] * FMath::Lerp(bHeld ? 1.f : .95f, Rubs, Tyres.Loose[1]);
    const float Brakes = FMath::Min(AskFront, MostFront) + AskRear + HandHold;
    const float Gas = GasFront * (1.f - .5f * Tyres.Loose[0]) + GasRear * (1.f - .05f * Tyres.Loose[1]);       // wheels that spin still pull, or the rain would only make the car slow: what they lose is the hold sideways

    // Water that stands holds the wheels back, on one side it pulls the car there.
    const float Plough = (.5f * (Tyres.Pool[0] + Tyres.Pool[1])) * (30.f + .000062f * Speed * Speed);
    const float Rolling = 30.f + .000042f * Speed * Speed;
    const float Resistance = -FMath::Sign(U) * FMath::Min(Speed / Dt, (Rolling + Plough) * Contact + Brakes);
    const float LongForce = Gas + Resistance - 980.f * Grade * Contact;

    float SinSteer, CosSteer;
    FMath::SinCos(&SinSteer, &CosSteer, SteerAngle);
    const float FrontSlip = (V + YawRate * FrontAxle) * CosSteer - U * SinSteer;
    const float RearSlip = V - YawRate * RearAxle;

    // What a tyre gives along the car it has no more to give across it: on the brake the nose pushes on straight, on the gas the tail comes out. A wheel that is locked does not steer at all.
    const auto Left = [Wet](float Used, float Can, float Loose, float Keeps)
    {
        const float Share = FMath::Lerp(.62f, .88f, Wet) * FMath::Min(1.f, Used / Can);
        return FMath::Sqrt(1.f - Share * Share) * FMath::Lerp(1.f, Keeps, Loose);
    };
    const float Spun = .42f * Slide * FMath::Max(0.f, Power) * (1.f - Handbrake);
    // The others take their bends as fast as ever: in the rain a police car ran wide at the corner and stood against a palm. Theirs is only the longer way to stop.
    const float Side[2] = { bHeld ? Holds[0] : FMath::Lerp(Holds[0], 1.f, .8f), bHeld ? Holds[1] : FMath::Lerp(Holds[1], 1.f, .8f) };
    // In the rain the front wheels, which cut the lane, keep more hold than the rear ones, or the car would only push on straight where it is to come round.
    const float FrontGrip = TyreGrip * FMath::Lerp(1.f, 1.28f, Wet * (1.f - Tyres.Floats)) * Side[0] * Load[0] * Left(FMath::Min(AskFront, MostFront) + FMath::Abs(GasFront), Can[0], Tyres.Loose[0], FMath::Lerp(.5f, .3f, Wet));
    const float RearGrip = TyreGrip * Side[1] * Load[1] * (1.f - (bHeld ? .74f : .76f) * Handbrake) * (1.f - Spun)
        * (Handbrake > .35f ? 1.f : Left(AskRear + FMath::Lerp(1.f, .84f, Wet) * FMath::Min(FMath::Abs(GasRear), MostRear), Can[1], Tyres.Loose[1], FMath::Lerp(.85f, .72f, Wet)));
    // Pushed further sideways than it can hold, a tyre lets go bit by bit: the front ones first, which only makes the bend wider, then those in the rear, and there comes the tail.
    const auto Across = [](float Slip, float Stiff, float Grip, float Falls)
    {
        const float Asks = FMath::Abs(Slip * Stiff), Over = Asks / FMath::Max(1.f, Grip);
        return -FMath::Sign(Slip) * FMath::Min(Asks, Grip * FMath::Lerp(1.f, Falls, FMath::SmoothStep(1.4f, 6.f, Over)));
    };
    const float FrontForce = Across(FrontSlip, 11.f * FrontWeight, FrontGrip, FMath::Lerp(.95f, .86f, Wet));
    const float RearForce = Across(RearSlip, 12.f * RearWeight, RearGrip, FMath::Lerp(.90f, .78f, Wet));
    const float LateralForce = FrontForce * CosSteer + RearForce;
    const FVector Accel = Forward * (LongForce - FrontForce * SinSteer) + Right * LateralForce;
    Velocity += Accel * Dt;
    const float YawInertia = .27f * Wheelbase * Wheelbase;
    const float Hold = Slide * (YawRate * V < 0.f ? 2.0f : 1.1f) * FMath::Lerp(1.f, .72f, Wet) + (bHeld ? .1f * Handbrake : 0.f);
    const float Pull = Tyres.Leans * Plough * 40.f * FMath::Sign(U);
    // Off the gas the car comes round behind its front wheels again; with the foot down it hangs there.
    const float Lets = Wet * (1.f - Handbrake) * (1.f - FMath::Min(1.f, FMath::Abs(Steering) * 1.5f)) * (1.f - FMath::SmoothStep(.62f, .85f, FMath::Abs(Beta)));      // nobody turns the wheel: it wants to go straight
    const float Comes = Wet * Slide * (1.f - Handbrake) * (1.f - .75f * FMath::Max(0.f, Power)) * (1.f - FMath::SmoothStep(.62f, .85f, FMath::Abs(Beta))) * 7.f * Beta + Lets * 7.f * Beta;
    // The hand brake throws the car round on a wet road as well as on a dry one: there is less to hold the nose, but also less to hold the tail. What differs is how far it goes on like that.
    const float Throws = bHeld ? 1.4f * Wet * Handbrake * Steering * FMath::SmoothStep(300.f, 900.f, Speed) : 0.f;
    const float Stays = Wet * Handbrake * 1.5f * (1.f - FMath::SmoothStep(250.f, 1000.f, float(Velocity.Size2D())));       // and it does not turn on the spot when it has all but stopped
    YawRate += ((FrontAxle * FrontForce * CosSteer - RearAxle * RearForce + Pull) / YawInertia + Comes + Throws - (.55f + Hold + 3.4f * Lets + Stays) * YawRate) * Dt;
    YawRate = FMath::Clamp(YawRate, -2.5f, 2.5f);
    if (Velocity.SizeSquared2D() < 5.f * 5.f && FMath::IsNearlyZero(DesiredPower) && FMath::Abs(Grade) < .02f)
    {
        Velocity = FVector::ZeroVector;
        YawRate = 0.f;
    }
    Tyres.Asks = Opposing ? FMath::Abs(Pedal) : 0.f;
    Turns(Dt, U, GasRear);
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
    float Holds[2] = { 1.f, 1.f };
    if (Tyres.bOn) Grips(Holds);
    const float FrontGrip = TyreGrip * FrontLoad * FrontContact * Holds[0];
    const float RearGrip = TyreGrip * (1.f-FrontLoad) * RearContact * Holds[1];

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
    if (Tyres.bOn)
    {
        // Its circle of grip sees to the rest: here only which wheels stand and which spin.
        const float Wet = FMath::Clamp(Tyres.Wet, 0.f, 1.f);
        const float Locks = bHeld && Opposing && Speed > 60.f ? FMath::SmoothStep(1.25f, 1.6f, FMath::Abs(FrontLongWant) / FMath::Max(1.f, FrontGrip)) : 0.f;
        const float Spins = Handbrake > .35f && Speed > 60.f ? 1.f : bHeld && !Opposing ? FMath::SmoothStep(FMath::Lerp(1.f, .62f, Wet), FMath::Lerp(1.4f, 1.1f, Wet), FMath::Abs(RearLongWant) / FMath::Max(1.f, RearGrip)) : 0.f;
        Tyres.Loose[0] = FMath::FInterpConstantTo(Tyres.Loose[0], Locks, Dt, Locks > Tyres.Loose[0] ? 7.f : 4.5f);
        Tyres.Loose[1] = FMath::FInterpConstantTo(Tyres.Loose[1], Spins, Dt, Spins > Tyres.Loose[1] ? 6.f : 3.5f);
        Tyres.Asks = Opposing ? FMath::Abs(Pedal) : 0.f;
        Turns(Dt, U, Drive);
    }
    const FVector2f FrontForce = Combined(FrontLongWant * (1.f - .28f * Tyres.Loose[0] * Tyres.Wet),FrontLatWant,FrontGrip);
    FVector2f RearForce = Combined(RearLongWant,RearLatWant,RearGrip);
    if (Tyres.bOn && !Opposing && Handbrake < .35f) RearForce.X = FMath::Lerp(RearForce.X, RearLongWant * (1.f - .05f * Tyres.Loose[1]), FMath::Clamp(Tyres.Wet, 0.f, 1.f));     // wheels that spin still pull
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
