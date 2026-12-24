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
    void ApplyChassisImpulse(const FVector& VelocityChange, const FVector& Forward, const FVector& Right);
    bool HasSettled() const;
    void ResolveImpact(const FVector& Normal, const FVector& ContactOffset);
    void ResolveVehicleImpact(FPalmRoadDynamics& Other, const FVector& Normal, const FVector& Here, const FVector& There);
};
