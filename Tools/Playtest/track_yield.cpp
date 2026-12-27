#include "PalmTrackYield.h"
#include <cassert>
#include <cstdio>

int main()
{
    auto Risk = [](double Ahead, double Side, double Across, double Along = 0., double Speed = 900.)
    {
        return FPalmTrackYield::Risk(Ahead,Side,610.,173.,Speed,Along,Across);
    };
    assert(Risk(530.,-410.,180.));      // A walker on a collision course.
    assert(Risk(530.,410.,-180.));
    assert(!Risk(530.,-410.,-180.));    // Already clearing the roadway.
    assert(!Risk(530.,410.,0.));
    assert(Risk(-340.,290.,-300.));    // Alongside the rear bogie.
    assert(!Risk(-680.,120.,0.));       // Entirely behind.
    assert(!Risk(2450.,0.,0.));         // No distant reaction.
    assert(Risk(230.,30.,0.,0.,160.)); // Starting in reverse.
    assert(Risk(1530.,120.,0.,-300.));
    assert(!Risk(1530.,120.,0.,300.));
    std::puts("Crossing walkers, full belt length and reverse departure passed");
}
