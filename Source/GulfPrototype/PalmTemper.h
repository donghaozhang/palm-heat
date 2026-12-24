#pragma once

#include "CoreMinimal.h"

// What kind of driver sits in a car of the traffic: by the number of the car alone, so it is the same one all the time. It shows in how he sets off, how near
// he stops behind others, how soon he sounds the horn and, a little, in his pace. palm.Traffic.Temper 0: they are all alike, as before.
struct FPalmTemper
{
    float Pace = 1.f;       // of the pace this car has
    float Gap = 120.f;      // cm to the car in front when both stand
    float Foot = 1.f;       // the most throttle he gives
    float Wakes = 0.f;      // seconds after the green before he drives off
    float Horn = 2.5f;      // seconds before he sounds the horn at whoever stands in his way
    float Nags = 1.e6f;     // and at one before him who sleeps while the light is green

    static FPalmTemper Of(uint32 Id, const FString& Model)
    {
        static const FPalmTemper Calm = {1.f, 120.f, .85f, .3f, 2.5f, 2.f}, Elderly = {.86f, 190.f, .55f, 1.1f, 7.f, 1.e6f}, Hasty = {1.12f, 95.f, 1.f, .1f, 1.4f, .6f},
            Cabbie = {1.06f, 100.f, .95f, .2f, 1.2f, .5f}, Stroller = {.94f, 150.f, .6f, .6f, 5.f, 1.e6f};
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
