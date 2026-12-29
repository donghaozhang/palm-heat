#pragma once
#include "CoreMinimal.h"

class APalmVehicle;
class APalmPed;
class AGulfCharacter;
class AController;
class AActor;
class UInputComponent;
struct FDamageEvent;
struct FMinimalViewInfo;
struct FPalmMotionDriver;

struct FPalmHeliState; struct FPalmDriveCamState; struct FPalmTrafficCar; struct FPalmFightState; struct FPalmCrowdState;

struct FPalmHeliPort
{
    static bool Drive(APalmVehicle& V, float Dt);
    static bool Animate(APalmVehicle& V, float Dt);
    static bool OnEnter(APalmVehicle& V);
    /** Its engine is gone (shot, burnt, blown up, flooded): getting in would only be a seat in a wreck. */
    static bool IsDead(const APalmVehicle& V);
    static void ExitMode(APalmVehicle& V, bool& bAerial, FVector& ExitVelocity);
    static void OnExit(APalmVehicle& V, bool bAerial);
    static void BindInput(APalmVehicle& V, UInputComponent* In);
};
struct FPalmDriveCamPort
{
    static bool Look(APalmVehicle& V, float YawInput, float PitchInput);
    static bool Center(APalmVehicle& V);
    static void Tick(APalmVehicle& V, float Dt);
    static void OnExit(APalmVehicle& V);
    static void BindInput(APalmVehicle& V, UInputComponent* In);
};
struct FPalmTrafficPort
{
    static bool Drive(APalmVehicle& V, float Dt);
    /** The way it goes from here, a point every metre and a half: along its round, and round the corners as Drive takes them. False: not one of the traffic. */
    static bool Way(const APalmVehicle& V, double Long, TArray<FVector2D>& Out);
    /** What its driver signals: -1 he turns left, 1 right, 2 it stands where it should not, or backs up; 0 nothing. OutAway: cm to the corner, 0 when he is in it. */
    static int32 Turns(const APalmVehicle& V, double& OutAway);
    /** For the lamps at its back: its driver has his foot on the brake. From the first touch until he has been off the pedal for a moment, however softly he brakes. */
    static bool Brakes(const APalmVehicle& V);
    /** It pulls in at the kerb so far ahead and stands there until CurbUntil, which this sets. False: a crossing, a car or something else is in the way. */
    static bool Curb(APalmVehicle& V, double Ahead);
};
struct FPalmFightPort
{
    static bool TakeDamage(APalmPed& P, float Damage, const FDamageEvent& Event, AController* Source, AActor* Causer, float& OutApplied);
    static bool Tick(APalmPed& P, float Dt);
    static bool Decide(APalmPed& P, float Step);
    static bool Taunt(APalmPed& P, AGulfCharacter* Hero);
    /** He drops as a limp body. Thrown: the speed the blow gives him besides his own, Chest: still more for the upper half of him. False: he cannot, tilt him. */
    static bool Fall(APalmPed& P, const FVector& Thrown, const FVector& Chest, AActor* By);
};
struct FPalmCrowdPort
{
    static bool NextStop(APalmPed& P);
    static void Detail(APalmPed& P, float DistanceCm);
};
