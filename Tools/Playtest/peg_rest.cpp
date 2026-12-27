#include "PalmPegRest.h"
#include <cassert>
#include <cstdio>

int main()
{
    using namespace PalmPegRest;
    struct FPoint { double X,Y; };
    FPoint Plate[]={{-2,-.5},{2,-.5},{-2,.5},{-2,.5},{2,-.5},{2,.5}};
    assert(std::abs(Measure(Plate,6,32.,6.).Depth-4.-Pad)<1.e-8);
    assert(!Measure(Plate,6,32.,20.).Valid());
    assert(!Measure(Plate,5,32.,4.).Valid());
    FPoint Taper[]={{-10.,2.},{10.,-2.},{-10.,-2.}};
    const auto Left=Measure(Taper,3,20.,-4.);
    const auto Right=Measure(Taper,3,20.,4.);
    assert(Left.Valid() && Right.Valid() && std::abs(Right.Depth-Left.Depth-1.6)<1.e-8);
    FSeat Upright;
    Upright.Edge(.54,3.,.54,1.);
    assert(std::abs(Upright.Depth-3.-std::sqrt(Pad*Pad-.54*.54))<1.e-8);
    for (int I=-100; I<=100; ++I)
    {
        const double Slope=I/10.;
        FSeat Seat;
        Seat.Edge(2.,2.*Slope,-2.,-2.*Slope);
        assert(std::abs(Seat.Depth-Pad*std::hypot(1.,Slope))<1.e-9);
        for (int K=-100; K<=100; ++K)
        {
            const double X=K*Pad/100.;
            assert(Seat.Depth+1.e-7>=Slope*X+std::sqrt(std::max(0.,Pad*Pad-X*X)));
        }
    }
    std::puts("Peg rests: mirrored profiles, steep and vertical edges, 40401 overlap checks passed.");
}
