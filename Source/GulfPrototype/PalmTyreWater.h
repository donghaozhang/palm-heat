#pragma once

#include "CoreMinimal.h"

/**
 * The water that tyres throw. Every bit of it is a small picture that flies on its own arc and falls back on the road: what a front wheel presses out to both sides, what the
 * tread lifts behind the car, the wave a locked wheel pushes along, the wings of water where one runs through a pool, and the haze that hangs behind it all. On the road itself
 * lies the foam of the tracks, until the water has closed over them.
 * Here is only how it flies and what it looks like; who throws it, and where it is hung up, is in PalmTyre.cpp.
 */
struct FPalmTyreWater
{
    enum ELook : uint8 { Sheet, Torn, Ring, Haze, Foam };       // the four rows of the picture, eight steps of each from young to old; Foam: a torn sheet that lies on the road, along V, and stays there

    struct FBit
    {
        FVector At = FVector::ZeroVector, V = FVector::ZeroVector;
        float Age = 1.f, Life = 0.f;            // Age 0 to 1; Life in seconds, 0: nobody
        float Size = 0.f, Grows = 0.f;          // cm across, when it leaves the tyre; how much of that it gains
        float Thick = 0.f, Seed = 0.f, Floor = 0.f;
        float Lamp = 0.f;                       // what falls on it from the lamps of the car, when it leaves the tyre: below 0 it is the red of the tail
        ELook Look = Torn;
        bool bLands = false;                    // leaves a ring where it falls
    };

    /** One tyre as it meets the water, for one frame. */
    struct FTyre
    {
        FVector At = FVector::ZeroVector;       // where it touches the road
        FVector Moves = FVector::ZeroVector;    // how the car moves there, cm/s
        FVector Ahead = FVector::ForwardVector; // the way it rolls
        float Side = 1.f;                       // 1: the right of the car
        bool bFront = true;
        float Rolls = 0.f;                      // cm/s, its tread
        float Wet = 0.f, Pool = 0.f;            // how wet the road is, how much of a pool there is under it
        float Loose = 0.f;                      // it is locked or it spins
        float Much = 1.f;                       // less for a car far away
        float Wide = 22.f;                      // of the tyre, cm
        bool bHit = false;                      // it has just run into that pool
        float Lamp = 0.f;                       // see FBit
    };

    static constexpr int32 Most = 768;
    TArray<FBit> Bits;
    FRandomStream Rng{ 505 };
    int32 Next = 0, Alive = 0, Thrown = 0;

    void Throw(const FTyre& Tyre, float Dt);
    void Fly(float Dt, float Wind);

    /** The picture: eight across, and four rows of them; more rows are left empty. Colour in rgb, how thick it is in a. */
    static void Paint(int32 Cell, int32 Rows, TArray<FColor>& Out);

private:
    float Lit = 0.f;                            // the lamps by the tyre that throws just now
    FBit* Free();
    /** How many of something that comes Rate times a second come in this frame. */
    int32 Count(float Rate, float Dt);
};
