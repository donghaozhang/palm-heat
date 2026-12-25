#pragma once

#include "CoreMinimal.h"

class ACharacter;

// Somebody of the street on his way: he looks a pace or so ahead, stops short of a wall, a car or a person who stands there, and goes round it on the side that is free.
// Where neither side is, he stands a moment and turns back. palm.Gait.Peds 0: on against it until he has not come on for a third of a second, as before.
struct FPalmGaitPed
{
    /** The way to go in this frame, from the one he would like: that one, one beside it, or none while he stands. Far: cm to where he goes. Once a frame. */
    FVector Past(const ACharacter& Ped, const FVector& Way, double Far, float Dt);
    /** Once after neither side was free, twice in a row, or when he does not come any nearer: he had better go somewhere else. */
    bool GivesUp();

private:
    void Look(const ACharacter& Ped, const FVector& Way, double Far);
    float Next = 0.f, Left = 0.f, Waits = 0.f;      // seconds: until he looks again, beside his way, standing
    float Turned = 0.f, Side = 0.f;                 // degrees beside his way, and which side it was
    double Best = 1.e9, Was = 1.e9;                 // cm to where he goes: the least so far, and a moment ago
    float Since = 0.f;                              // seconds since it was the least
    int32 Closed = 0;
    bool bGivesUp = false;
};
