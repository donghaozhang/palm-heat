#pragma once

#include "CoreMinimal.h"

struct FPalmRoadDynamics
{
    FVector Velocity = FVector::ZeroVector;
    float YawRate = 0.f;
    float SteerAngle = 0.f;
    float BodyPitch = 0.f, BodyRoll = 0.f;
    float PitchRate = 0.f, RollRate = 0.f;
    float RideFrequency = 10.2f, PitchCompliance = .0037f, RollCompliance = .0048f;
    float ImpactPitchScale = .03f, ImpactRollScale = .045f;
    bool bPalmettoPrototype = false;
    float FrontAxle = 130.f, RearAxle = 130.f;
    float MassKg = 1500.f;
    float TopSpeed = 2650.f, MotorAcceleration = 435.f, BrakeDeceleration = 920.f;
    float TyreGrip = 900.f, SteeringLock = 34.f;
    float LongAcceleration = 0.f, LateralAcceleration = 0.f;
    float Power = 0.f, Handbrake = 0.f;
    float FrontDriveShare = .17f, LoadTransferRatio = .18f;
    float FrontCornering = 0.f, RearCornering = 0.f;
    bool bHeld = false;                 // somebody at the wheel who catches a slide, see PalmRide.h; the drivers of the streets are not asked

    /**
     * What the tyres run on, and what becomes of them there. UPalmTyres (PalmTyre.h) says the first once a frame and shows the second. As long as nobody says
     * anything (palm.Tyre 0) every road is dry and the car drives as it did before there was such a thing.
     */
    struct FTyres
    {
        bool bOn = false;
        float Wet = 0.f;                        // 0 dry, 1 black with rain
        float Pool[2] = { 0.f, 0.f };           // how much of the front axle, of the rear one runs through water that stands
        float Leans = 0.f;                      // and on which side: -1 only the left wheels, 1 only the right ones

        float Rolls[2] = { 0.f, 0.f };          // cm/s: how fast the tread of the front wheels, of the rear ones goes round. Locked it stands, and with too much gas it is ahead of the car
        float Loose[2] = { 0.f, 0.f };          // 0 they grip, 1 they are locked or they spin
        float Floats = 0.f;                     // how far the front ones ride up on the water
        float Asks = 0.f;                       // how hard he stands on the brake
    } Tyres;
    /** How much of what it brakes on a dry road is left to it here, 0 to 1. For whoever plans ahead where he will stand. */
    float StopShare() const { return Tyres.bOn ? FMath::Min(1.f, 1.15f * (1.f - .52f * FMath::Clamp(Tyres.Wet, 0.f, 1.f))) : 1.f; }

    struct FCrash
    {
        bool bActive = false;
        uint64 Frame0 = 0;
        int32 Frames = 0, Steps = 0;
        float Into0 = 0.f;
        float Budget = 0.f, Travel = 0.f;
        FVector2D Normal = FVector2D::ZeroVector;
        FVector2D Patch = FVector2D::ZeroVector;
        float Lo = 0.f, Hi = 0.f;
        int32 Axis = 0;
        float Sign = 1.f;
        uint32 Thing = 0, Other = 0;
        double LastHit = -100.;
        float Slaps = 0.f;
        FVector FullExtent = FVector::ZeroVector;
        FVector2D Given = FVector2D::ZeroVector;
        double NextRoom = 0.;

        int32 Serial = 0;
        double Time = -100.;
        float Kmh = 0.f;
        float Lever = 0.f;
    } Crash;

    void Configure(const FString& ModelId, bool Bike, const FVector& Dimensions);
    void ResetMotion();

    /** How far the tail is out: 0 while the car goes where it points, 1 when it goes well across. Beta: that angle in radians, to the right. */
    float Sliding(float Along, float Aside, float& OutBeta) const;
    void Step(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
        bool ParkBrake, float FrontContact, float RearContact, float Grade);
    void StepPalmetto(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
        bool ParkBrake, float FrontContact, float RearContact, float Grade);
    /** Step for a car whose tyres have been told what they run on. On a dry road, and below what they can hold, the same as Step. */
    void StepTyres(float Dt, const FVector& Forward, const FVector& Right, float Pedal, float Steering,
        bool ParkBrake, float FrontContact, float RearContact, float Grade);
    /** What is left of the grip of each axle: a film of rain takes a good third of it, more the faster one goes, and in a pool the tyres climb up on the water. */
    void Grips(float (&OutHolds)[2]);
    void Turns(float Dt, float Along, float Drive);
    void ApplyChassisImpulse(const FVector& VelocityChange, const FVector& Forward, const FVector& Right);
    bool HasSettled() const;
    void ResolveImpact(const FVector& Normal, const FVector& ContactOffset);
    void ResolveVehicleImpact(FPalmRoadDynamics& Other, const FVector& Normal, const FVector& Here, const FVector& There);
};
