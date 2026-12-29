#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
struct FCollisionQueryParams;
struct FHitResult;
struct FPalmRideState;

/** How one wheel of a car stands on the road, for whoever draws what it does there: the tyre itself, its brake, the water it throws up. */
struct FPalmRideStand
{
    FVector Hub = FVector::ZeroVector;          // the middle of the wheel as it is drawn
    FVector Where = FVector::ZeroVector;        // where it meets the road, or the edge of a kerb
    FVector Up = FVector::UpVector;             // the way up from there; from an edge towards the middle of the wheel
    float Load = 1.f;                           // what it carries: 1 while the car just stands, 0 in the air, up to 2.4
    float Rate = 0.f;                           // how fast it turns, degrees a second, forwards
    float Brake = 0.f;                          // how hard the car brakes, in g
    bool bDown = false;                         // it touches something: not while the car has lifted it off or a kerb has thrown it up, for then it leaves nothing on the road either
};

/**
 * The body of a car hangs on four springs. The nose dips on the brake and comes up past level when the car stands, the body leans out of a bend and swings back,
 * a kerb lifts one corner after the other. The wheels stay upright on the ground, roll up a kerb and turn as fast as each of them really rolls. How far and how
 * fast follows from the weight, the height and the build of the car (PalmRideSpring.h). The player's car nods as well when one hears it change up a gear.
 * The springs do not touch the box of the car, which is what hits things, nor where it is and how fast it goes. Boats, bikes and helicopters have none.
 * Near by the tyres that slide leave rubber and smoke, and those that roll over a beach throw up the sand (PalmSkid.h).
 *   palm.Ride 0          the body turns with the car at once and never swings, as before
 *   palm.Ride.Slide 0    the hand brake spins the player's car on the spot, and who brakes to a stop backs up at once, as before
 *   palm.Ride.Bumps 1    streets hardly uneven, as before; 0: as flat as a table
 *   palm.Ride.Thuds 0    a kerb and the landing after a jump make no sound, as before
 *   palm.Ride.Idle 0     a car that waits with its engine running stands like a picture, as before
 *   palm.Ride.Rebound 0  the nose comes to rest after a stop as soon as it does on the road, as before
 *   palm.Ride.Weight 0   who gets in or out weighs nothing, as before
 *   palm.Ride.Burn 0     a sports car that is held by the hand brake with the foot down just stands there, as before
 *   palm.Ride.Left 0     the front wheels of a car that nobody drives stand straight, as before
 *   palm.Ride.Heft 0     firm springs that answer at once, wheels without a weight of their own, and a car that runs into something is level again at once, as before
 *   palm.Ride.Broad 0    a tyre is as thin as a knife to the road: running along a kerb it falls off it at every other frame, as before
 */
struct FPalmRide
{
    static bool On(const APalmVehicle& Car);

    /** Whoever drives this car catches it when the tail comes round. */
    static bool Catches(const APalmVehicle& Car);

    /** What the pedal does. Who brakes to a stop and stays on the brake backs up, but only after the car has stood for a third of a second. */
    static float Foot(APalmVehicle& Car, float Pedal, float Along, float Dt);

    /** Before anybody has driven it: it was parked with its front wheels turned by so many degrees, to the right above 0, and they stay so until somebody drives it. */
    static void Leave(APalmVehicle& Car, float Turned);

    /** Far off and on a flat street the ground under the wheels is looked for at every fourth step only. True: what the wheels stood on still counts. */
    static bool KnowsGround(APalmVehicle& Car);

    /** The springs, after the car has moved by one step. */
    static void Step(APalmVehicle& Car, float Dt);

    /** What one sees of it, once a frame: first the body, then the wheels under it. */
    static void Body(APalmVehicle& Car, float Dt);
    static void Wheels(APalmVehicle& Car);

    /** The switch was turned off: the body goes back to where it was fixed. */
    static void Off(APalmVehicle& Car);

    /** While somebody gets in or out the car only comes to rest. True: it still moved. */
    static bool Calm(APalmVehicle& Car, float Dt);

    /** He wants to get out: it is to come to rest now. True: it has. */
    static bool Hushed(APalmVehicle& Car);

    static bool Settled(const APalmVehicle& Car);

    /** How hard the rear wheels of a car spin on the spot, 0 to 1: the hand brake holds it and the driver has his foot down. The car itself does not move. */
    static float Burns(const APalmVehicle& Car);

    /** How far the camera is from it, in cm, as a lens of eighty degrees would see it. */
    static float Away(const APalmVehicle& Car);

    /** Of the wheels of a car in their order: front left, front right, rear left, rear right. False: there is no such wheel. */
    static bool Stands(const APalmVehicle& Car, int32 Wheel, FPalmRideStand& Out);

    /** A tyre is a hand broad. If the road is higher under one of its sides than under its middle, that is what it stands on. Floor: what the ray under the middle has found. */
    static bool Broad(APalmVehicle& Car, int32 Wheel, const FVector& Hub, float Radius, const FCollisionQueryParams& Query, FHitResult& Floor, bool bHit);

    /** The engine shakes the car when it starts. */
    static void Started(APalmVehicle& Car);

    /** A door stands open so far, 0 to 1; Side: below 0 the left one. When it falls shut the car gives a little. */
    static void Door(APalmVehicle& Car, float Side, float Open);

    /** Somebody is getting in, sits already and has both doors shut. False: he is still on his way in, a door stands open, or the car has no doors or no roof. */
    static bool ShutIn(const APalmVehicle& Car);

private:
    static FPalmRideState& Of(APalmVehicle& Car);
    static void Fit(const APalmVehicle& Car, FPalmRideState& State);
    static float Sits(const APalmVehicle& Car);
    static void Shut(APalmVehicle& Car, FPalmRideState& State);
    static void Rub(const APalmVehicle& Car, FPalmRideState& State, float Dt);
    static void Tell(const APalmVehicle& Car, FPalmRideState& State, float Dt, float Along, float Across);
};
