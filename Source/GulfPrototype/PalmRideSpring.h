#pragma once

#include "CoreMinimal.h"

/** What the springs of a car are like. It follows from what the car weighs, how high and how wide it stands and what it was built for. */
struct FPalmRideTune
{
    float BounceHz = 1.45f, NodHz = 1.5f, LeanHz = 1.6f;        // how fast the body swings: up and down, nose and tail, left and right
    float Damping = .3f;                                        // 1 = it comes back once and stays, 0 = it never comes to rest
    float Dive = 3.f, Squat = 4.3f, Lean = 5.4f;                // degrees for one g: on the brake, pulling away, in a bend
    float Travel = 9.f;                                         // cm a wheel goes up into its arch before the rubber stops it
    float Middle = 0.f, HalfBase = 130.f, HalfTrack = 75.f;     // cm: the middle between the axles, and from there to the wheels

    enum class EBuild : uint8 { Plain, Sports, Police, Heavy };
    static FPalmRideTune Of(EBuild Build, float MassKg, float Height, float TyreRadius, float FrontX, float RearX, float TrackHalf);
};

/** What the tyres stand on, corner by corner: front left, front right, rear left, rear right. */
struct FPalmRideGround
{
    float Height[4] = { 0.f, 0.f, 0.f, 0.f };
    bool bUnder[4] = { true, true, true, true };
};

/** The body of a car on its four springs. In the world and not against the box of the car: a wheel on a kerb lifts its own corner and no other. */
struct FPalmRideBody
{
    float Z = 0.f, Nod = 0.f, Lean = 0.f;                       // cm at the middle between the axles; degrees, nose up and right side down
    float Rise = 0.f, NodRate = 0.f, LeanRate = 0.f;            // the same per second
    float GroundZ = 0.f, GroundNod = 0.f, GroundLean = 0.f;     // the plane the wheels stand on
    float AimNod = 0.f, AimLean = 0.f;                          // where it would hang if nothing changed any more

    void Rest(const FPalmRideTune& Tune, const FPalmRideGround& Ground);

    /** Along and Across: what the car is given to feel, cm/s2, forwards and to the right. Hush: 1 = it is to come to rest now. */
    void Step(float Dt, const FPalmRideTune& Tune, const FPalmRideGround& Ground, float Along, float Across, float Hush = 0.f);

    float CornerZ(const FPalmRideTune& Tune, int32 Corner) const;
    bool IsStill() const;

private:
    void Plane(const FPalmRideTune& Tune, const FPalmRideGround& Ground, float& OutZ, float& OutNod, float& OutLean) const;
};

/** One wheel: the ground it has come over and the ground it is about to meet. A tyre is round, so it climbs a kerb before its middle is there. */
struct FPalmRideWheel
{
    static constexpr int32 Most = 24;   // enough for the wheel of a bus, from where its tread touches a kerb ahead to where it lets go of it behind

    float Lift = 0.f;                   // the height it rests at: the ground under it, or the edge its tread leans on
    float Turn = 0.f, Rate = 0.f;       // degrees, and degrees a second

    void Forget() { Num = Last = 0; Edge = 0.f; bKnown = false; }

    /** The ground is this high there. */
    void See(const FVector2D& Place, float Z);

    /** Hub: where it is now, straight over ground as high as Under. Forward: the way it rolls. Returns how high the edge is that it meets in this moment, or 0. */
    float Rest(const FVector2D& Hub, const FVector2D& Forward, float Radius, float Under);

    /** How far ahead a tyre first touches an edge as high as a kerb. */
    static float Reach(float Radius) { return FMath::Sqrt(Kerb * (2.f * Radius - Kerb)); }
    static constexpr float Kerb = 19.f, Climbs = 26.f;

private:
    FVector2D At[Most];
    float Height[Most] = {};
    float Edge = 0.f, Was = 0.f;        // one step ago: the edge it leaned on, the ground straight under it
    int32 Num = 0, Last = 0;
    bool bKnown = false;
};
