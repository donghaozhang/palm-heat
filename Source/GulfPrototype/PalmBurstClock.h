#pragma once

#include "PalmArmoryStock.h"

// Only a continuous automatic burst can carry fractional frame time. Keep
// the ordinary cooldown anchored to the last real shot for every other use
// (a new click, a different weapon, or an action such as a melee swing).
struct FPalmBurstClock
{
    static constexpr bool Automatic(int Slot) { return Slot == 2 || Slot == 3 || Slot == PalmArmory::Support; }
    void Reset() { Weapon = -1; }

    bool Ready(double Now, int Slot, double CooldownEnd) const
    {
        // This also avoids an extra frame at exact 150 ms / 60 Hz boundaries.
        return Now + 0.00001 >= (Weapon == Slot && Weapon >= 0 ? Due : CooldownEnd);
    }

    // Called once for a round that actually left the magazine. Never loop to
    // make up missed shots. Losing half a period starts a fresh cadence, so
    // even on resuming from a stall there is a clear gap before the next shot.
    void Fired(double Now, int Slot, double Period)
    {
        if (!Automatic(Slot)) { Reset(); return; }
        const double Late = Now - Due;
        const bool Continue = Slot == Weapon && Late >= -0.00001 && Late < Period * .5;
        Due = (Continue ? Due : Now) + Period;
        Weapon = Slot;
    }

private:
    int Weapon = -1;
    double Due = 0.;
};
