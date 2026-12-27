#pragma once

#include "PalmArmoryStock.h"

// Gameplay cadence. The tail counts shots registered as fired, never
// ticks or inputs. A short magazine cannot borrow from its next reload.
struct FPalmVolley
{
    int Tail = 0;
    double Last = -1.;
    float Bloom = 0.f;

    void Cancel() { Tail = 0; }
    float Heat(double Now) const
    {
        if (Last < 0. || Now < Last) return 0.f;
        const float Remaining = Bloom - float(Now-Last)*.65f;
        return Remaining > 0.f ? Remaining : 0.f;
    }
    double Fired(int Slot, int Left, double Now, double Delay)
    {
        if (Slot == PalmArmory::Support)
        {
            Bloom = Heat(Now) + .138f;
            if (Bloom > 1.f) Bloom = 1.f;
            Last = Now;
        }
        if (Slot != PalmArmory::Triple) { Cancel(); return Delay; }
        Tail = Tail > 0 ? Tail - 1 : 2;
        if (Tail > Left) Tail = Left;
        return Tail > 0 ? .088 : Delay;
    }
    static float Reload(int Slot)
    {
        return Slot == PalmArmory::Twin ? 1.05f : Slot == PalmArmory::Support ? 2.38f :
            Slot == PalmArmory::Marksman ? 1.54f : Slot == PalmArmory::Hush ? .98f : 1.25f;
    }
};
