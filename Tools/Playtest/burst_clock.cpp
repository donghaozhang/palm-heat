// Standalone regression test. Build as C++20 with Source/GulfPrototype on the include path.
#include "PalmBurstClock.h"
#include <cassert>
#include <cmath>
#include <cstdio>

static int Run(int Slot, double Period, int Hz, int Seconds, bool Jitter = false)
{
    FPalmBurstClock Clock;
    double Now = 0., Cooling = 0., Last = -1.;
    int Shots = 0;
    for (int I = 0; Now < Seconds - 1.e-5; ++I)
    {
        if (Clock.Ready(Now, Slot, Cooling))
        {
            const double Phase = Now - Shots * Period;
            assert(Phase >= -.000011 && Phase <= 1.36 / Hz + .000011);
            assert(Now - Last >= Period * .5 - .000011);
            Last = Now;
            Cooling = Now + Period;
            Clock.Fired(Now, Slot, Period);
            assert(!Clock.Ready(Now, Slot, Cooling));
            ++Shots;
        }
        Now += (Jitter ? 1. + .35 * std::sin(I * 1.81) : 1.) / Hz;
    }
    return Shots;
}

int main()
{
    constexpr int Rates[] = {24, 25, 30, 45, 50, 60, 75, 90, 120, 144, 165, 240};
    for (int Gun = 2; Gun <= 3; ++Gun)
    {
        const double Period = Gun == 2 ? .105f : .15f;
        for (const int Hz : Rates)
        {
            for (int Jitter = 0; Jitter <= 1; ++Jitter)
            {
                if (Jitter && Hz < 30) continue;
                const int Count = Run(Gun, Period, Hz, 60, Jitter);
                assert(std::abs(Count - 60. / Period) <= 1.);
            }
        }
        FPalmBurstClock Clock;
        Clock.Fired(0., Gun, Period);
        const double Late = .027;
        Clock.Fired(Period + Late, Gun, Period);
        const double Cool = 2. * Period + Late;
        assert(Clock.Ready(2. * Period, Gun, Cool));
        assert(!Clock.Ready(2. * Period, Gun == 2 ? 3 : 2, Cool));
        Clock.Reset();
        assert(!Clock.Ready(2. * Period, Gun, Cool));
        Clock.Fired(3., Gun, Period);
        Clock.Fired(4., Gun, Period);
        assert(!Clock.Ready(4. + Period * .9, Gun, 4. + Period));
        assert(Clock.Ready(4. + Period, Gun, 4. + Period));
        assert(Run(Gun, Period, 30, 60) == Run(Gun, Period, 60, 60));
        std::printf("slot %d: %d rounds per simulated minute at both 30 and 60 Hz\n", Gun, Run(Gun, Period, 60, 60));
    }
    for (int I = 0; I < 6; ++I) assert(FPalmBurstClock::Automatic(I) == (I == 2 || I == 3));
}
