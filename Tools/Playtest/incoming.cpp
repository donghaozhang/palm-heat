#include "PalmIncoming.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>
#include <initializer_list>

// The same three fixed slots are reused on every frame. No UE world needed.
int main()
{
    FPalmIncoming Cue;
    auto Count = [&](double Now, bool ContactsOnly = false)
    {
        int N = 0;
        for (const auto& A : Cue.Arcs)
            N += A.Opacity(Now) > 0.f && (A.Contact || !ContactsOnly);
        return N;
    };
    const double Bad = std::numeric_limits<double>::quiet_NaN();
    Cue.Mark(0., 0., 0., true);
    Cue.Mark(0., -1., Bad, false);
    Cue.Mark(Bad, 100., 0., true);
    assert(Count(0.) == 0);
    Cue.Mark(1., -400., 8., false);
    Cue.Mark(1.1, -400., -7., false);
    assert(Count(1.1) == 1 && Cue.Arcs[0].At == 1.1 && Cue.Arcs[0].Bearing < -3.);
    Cue.Mark(1.2, -400., 7., true);
    Cue.Mark(1.3, -400., -7., false);
    assert(Count(1.3, true) == 1 && Cue.Arcs[0].At == 1.2);
    Cue.Mark(1.51, 0., 400., false);
    Cue.Mark(1.52, 0., -400., false);
    assert(Count(1.53) == 3);
    Cue.Mark(1.54, 400., 0., true);
    assert(Count(1.54) == 3 && Count(1.54, true) == 2);
    Cue.Mark(1.57, -400., 15., false);
    assert(Count(1.57) == 3 && Count(1.57, true) == 1);
    assert(Count(2.18) == 1 && Count(2.38) == 0);
    assert(Count(.3) == 0 && Count(Bad) == 0);
    for (bool Contact : {false, true})
    {
        FPalmIncoming::FArc Fade{0., 0., Contact};
        float Last = 1.f;
        for (int I = 0; I <= 1000; ++I)
        {
            const float Alpha = Fade.Opacity(I / 1000.);
            assert(Alpha >= 0.f && Alpha <= Last);
            Last = Alpha;
        }
        assert(Last == 0.f);
    }
    Cue = {};
    for (int I = 0; I < 3; ++I)
        Cue.Mark(4., 100. * std::cos(I*1.5), 100. * std::sin(I*1.5), true);
    Cue.Mark(4.05, 0., -100., false);
    assert(Count(4.05, true) == 3);
    Cue.Mark(4.08, 0., -100., true);
    assert(Count(4.08, true) == 3);
    assert(Count(5.) == 0);
    std::puts("Incoming rounds: seam, burst, contact priority, expiry, invalid input and monotone fade OK");
}
