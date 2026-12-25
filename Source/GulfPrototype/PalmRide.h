#pragma once

#include "CoreMinimal.h"

class APalmVehicle;
struct FPalmRideState;

/**
 * The body of a car hangs on four springs. The nose dips on the brake and comes up past level when the car stands, the body leans out of a bend and swings back,
 * a kerb lifts one corner after the other. The wheels stay upright on the ground, roll up a kerb and turn as fast as each of them really rolls. How far and how
 * fast follows from the weight, the height and the build of the car (PalmRideSpring.h). The player's car nods as well when one hears it change up a gear.
 * The box of the car, which is what hits things, and where the car is and how fast it goes are not touched by any of it. Boats, bikes and helicopters neither.
 * Near by the tyres that slide leave rubber and smoke (PalmSkid.h).
 *   palm.Ride 0          the body turns with the car at once and never swings, as before
 *   palm.Ride.Slide 0    the hand brake spins the player's car on the spot, as before
 *   palm.Ride.Bumps 0    streets as flat as a table
 *   palm.Ride.Thuds 0    a kerb and the landing after a jump make no sound, as before
 *   palm.Ride.Idle 0     a car that waits with its engine running stands like a picture, as before
 */
struct FPalmRide
{
    static bool On(const APalmVehicle& Car);

    /** Whoever drives this car catches it when the tail comes round. */
    static bool Catches(const APalmVehicle& Car);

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

    /** The engine shakes the car when it starts. */
    static void Started(APalmVehicle& Car);

private:
    static FPalmRideState& Of(APalmVehicle& Car);
    static void Rub(const APalmVehicle& Car, FPalmRideState& State, float Dt);
    static void Tell(const APalmVehicle& Car, FPalmRideState& State, float Dt, float Along, float Across);
};
