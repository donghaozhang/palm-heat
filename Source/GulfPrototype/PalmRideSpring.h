#pragma once

#include "CoreMinimal.h"

/** What the springs of a car are like. It follows from what the car weighs, how high and how wide it stands and what it was built for. */
struct FPalmRideTune
{
    float BounceHz = 1.4f, NodHz = 1.45f, LeanHz = 1.6f;        // how fast the body swings: up and down, nose and tail, left and right
    float Damping = .26f;                                       // 1 = it comes back once and stays, 0 = it never comes to rest
    float Rebound = .26f;                                       // the same for the nose alone, from the moment the car stands after braking
    float Dive = 3.6f, Squat = 5.2f, Lean = 5.8f;               // degrees for one g: on the brake, pulling away, in a bend
    float Travel = 11.f;                                        // cm a wheel goes up into its arch before the rubber stops it
    float Middle = 0.f, HalfBase = 130.f, HalfTrack = 75.f;     // cm: the middle between the axles, and from there to the wheels
    // What follows counts for the body that sways (FPalmRideBody::Sway).
    float Settles = .5f;                                        // damping of the last degree: a big swing goes on, a small one is over at once
    float Props = 0.f;                                          // the light side comes up by so much more than the heavy side goes down, 0 = as far
    float Kick = 0.f;                                           // cm/s that a corner is thrown up with by a kerb taken at forty
    float Droop = 18.f;                                         // so far a wheel hangs down out of its arch, cm: any further and it would look as if it had come off, so it leaves the road with the car
    float Nose = 0.f, Tail = 0.f;                               // cm from the middle between the axles to either end of the car
    float Clears = 0.f;                                         // how high both ends are over the road while it stands, cm; 0 = nobody knows, and nothing keeps them out of it

    enum class EBuild : uint8 { Plain, Sports, Police, Heavy };
    static FPalmRideTune Of(EBuild Build, float MassKg, float Height, float TyreRadius, float FrontX, float RearX, float TrackHalf);

    /** The same car, only so that one sees from across the street what it weighs: it swings slower and further, and each build in a way of its own. */
    static FPalmRideTune Hefty(EBuild Build, float MassKg, float Height, float TyreRadius, float FrontX, float RearX, float TrackHalf);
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
    float AimZ = 0.f, AimNod = 0.f, AimLean = 0.f;              // where it would hang if nothing changed any more
    bool bStands = false;                                       // the wheels are held, and nothing but its own springs moves the nose
    float Shock = 0.f;                                          // 1 = it has just run into something. For two seconds after that it rings

    void Rest(const FPalmRideTune& Tune, const FPalmRideGround& Ground);

    /** Along and Across: what the car is given to feel, cm/s2, forwards and to the right. Hush: 1 = it is to come to rest now. */
    void Step(float Dt, const FPalmRideTune& Tune, const FPalmRideGround& Ground, float Along, float Across, float Hush = 0.f);

    /** The same for a heavy body on soft springs. The ground is what the wheels do by now (FPalmRideWheel::Hop), not the road itself. */
    void Sway(float Dt, const FPalmRideTune& Tune, const FPalmRideGround& Ground, float Along, float Across, float Hush = 0.f);

    /** One corner is thrown up, cm/s. */
    void Throw(const FPalmRideTune& Tune, int32 Corner, float Up);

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
    float Level = 0.f;                  // how high the ground is it came from; this goes along with a slope, but not with a kerb
    float Turn = 0.f, Rate = 0.f;       // degrees, and degrees a second
    float Leans = 0.f;                  // how far ahead of its middle the edge is that its tread leans on, cm; 0 = it stands on the ground under it
    float Rides = 0.f, Rush = 0.f;      // how high it is by now: it has a weight of its own, and a kerb taken fast throws it into the air. cm, cm/s

    void Forget() { Num = Last = 0; Leans = 0.f; bMet = bKnown = bHops = false; }

    /** Road: what it would stand on. Top: as high as there is room for it in its arch. Returns Rides. */
    float Hop(float Dt, float Road, float Top);
    bool Flies() const { return bHops && Rides > Floor + 1.f; }

    /** The ground is this high there. */
    void See(const FVector2D& Place, float Z);

    /** Hub: where it is now, straight over ground as high as Under and as steep as Steep (.1 = one in ten). Forward: the way it rolls.
        Once for every kerb, in the moment it has climbed or dropped 5 cm of it, it returns how far it is off the level; otherwise 0. */
    float Rest(const FVector2D& Hub, const FVector2D& Forward, float Radius, float Under, float Steep = 0.f);

    /** How far ahead a tyre first touches an edge as high as a kerb. */
    static float Reach(float Radius) { return FMath::Sqrt(Kerb * (2.f * Radius - Kerb)); }
    static constexpr float Kerb = 19.f, Climbs = 26.f;

private:
    FVector2D At[Most], Was = FVector2D::ZeroVector;        // Was: the hub one step ago
    float Height[Most] = {};
    float Slope = 0.f;                  // one step ago
    float Floor = 0.f;                  // the road one step ago
    int32 Num = 0, Last = 0;
    bool bMet = false, bKnown = false, bHops = false;
};
