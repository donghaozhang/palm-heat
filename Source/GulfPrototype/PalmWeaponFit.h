#pragma once

#include "CoreMinimal.h"

class AGulfCharacter;

struct FPalmWeaponFit
{
    static int32 Value();

    static bool Refit(AGulfCharacter& Hero, const TCHAR* SlotId);

    static void Fired(AGulfCharacter& Hero);

    static void LaunchPoint(const AGulfCharacter& Hero, FVector& InOutMuzzle);

    /** The end of the barrel of the gun he holds now, seen from outside. False: no gun of the table in his hand, or first person. */
    static bool MuzzlePoint(const AGulfCharacter& Hero, FVector& Out);

    static void RefitAll();
};
