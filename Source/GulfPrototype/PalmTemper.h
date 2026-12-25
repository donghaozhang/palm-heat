#pragma once

#include "CoreMinimal.h"

// What kind of driver sits in a car of the traffic: by the number of the car alone, so it is the same one all the time. It shows in how he sets off, how near
// he stops behind others, how soon he sounds the horn and, a little, in his pace. palm.Traffic.Temper 0: they are all alike, as before.
// The last five are for what palm.Traffic.Foresee, Overtake and Hazard let him do.
struct FPalmTemper
{
    float Pace = 1.f;       // of the pace this car has
    float Gap = 120.f;      // cm to the car in front when both stand
    float Foot = 1.f;       // the most throttle he gives
    float Wakes = 0.f;      // seconds after the green before he drives off
    float Horn = 2.5f;      // seconds before he sounds the horn at whoever stands in his way
    float Nags = 1.e6f;     // and at one before him who sleeps while the light is green
    float Brake = 190.f;    // cm/s2 he slows down with for what he sees from afar
    float Starts = .35f;     // seconds after the one before him moved before he does
    float Spare = .9f;      // seconds he wants to have over when he drives out before somebody at a crossing
    float Bears = 1.6f;     // seconds he stays behind one who dawdles before he signals and passes him; 1.e6: he never does
    float Gapes = 430.f;    // cm/s, and no more, past an accident

    static FPalmTemper Of(uint32 Id, const FString& Model)
    {
        static const FPalmTemper Calm = {1.f, 120.f, .85f, .3f, 2.5f, 2.f, 190.f, .35f, .9f, 1.8f, 430.f}, Elderly = {.86f, 190.f, .55f, 1.1f, 7.f, 1.e6f, 135.f, .75f, 1.8f, 1.e6f, 330.f},
            Hasty = {1.12f, 95.f, 1.f, .1f, 1.4f, .6f, 255.f, .1f, .3f, .6f, 560.f}, Cabbie = {1.06f, 100.f, .95f, .2f, 1.2f, .5f, 230.f, .2f, .5f, .9f, 500.f},
            Stroller = {.94f, 150.f, .6f, .6f, 5.f, 1.e6f, 155.f, .5f, 1.4f, 5.f, 370.f};
        uint32 H = Id * 2654435761u;
        H ^= H >> 15;
        const uint32 Dice = H % 100;
        FPalmTemper Out = Calm;
        if (Model == TEXT("PalmCab")) Out = Cabbie;
        else if (Model == TEXT("Cabana")) Out = Dice < 60 ? Stroller : Calm;
        else if (Model == TEXT("Meteora") || Model == TEXT("Scythe") || Model == TEXT("ThresherGT") || Model == TEXT("VantaGT")) Out = Dice < 55 ? Hasty : Dice < 75 ? Stroller : Calm;
        else if (Dice < 24) Out = Dice < 9 ? Elderly : Hasty;
        return Out;
    }
};
