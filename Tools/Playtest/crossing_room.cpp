#include "PalmCrossingRoom.h"
#include <cassert>
#include <cstdio>
int main()
{
    const auto Space=[](double Ahead,double Side,double Across,double Along=0.,double Speed=900.)
    {
        return FPalmCrossingRoom::Reserve(Ahead,Side,Along,Across,242.,93.,Speed);
    };
    assert(Space(2023.,1860.,-1080.)==1333.);
    assert(Space(2023.,-1860.,1080.)==1333.);
    assert(Space(2023.,-1860.,-1080.)<0.);
    assert(Space(2023.,1860.,0.)<0.);
    assert(Space(620.,120.,60.,0.,120.)==0.);
    assert(Space(450.,60.,-130.)<0.);
    assert(Space(2023.,60.,12.,-790.)<0.);
    assert(Space(955.,2330.,-910.,0.,1200.)<0.);
    assert(Space(2443.,80.,1.,1.,0.)>0.);
    // Nearly stopped a little past his line, he holds the brake to the end.
    assert(Space(540.,1500.,-1000.,0.,180.)==0.);
    // Too near and too fast to stop, he never touches it.
    assert(Space(700.,1500.,-1000.,0.,722.)<0.);
    assert(Space(900.,1500.,-1000.,0.,500.)>0.);
    // The whole approach, at every pace and moment: he brakes until he stands
    // or not at all.
    for (int Pace=300; Pace<=1100; Pace+=20)
        for (double Start=600.; Start<2600.; Start+=5.)
        {
            double Ahead=Start, Speed=Pace, Side=2600.;
            bool Braked=false;
            for (int Step=0; Step<120 && Side>433. && Speed>0.; ++Step)
            {
                const double Room=Space(Ahead,Side,-1000.,0.,Speed);
                const bool Brakes=Room>=0. && Speed*Speed>432.*(Room-40.);
                assert(!Braked || Brakes || Room>=0. || Speed<=150.);
                Braked=Braked || (Brakes && Room<300.);
                if (Brakes) Speed-=920./30.;
                Ahead-=Speed/30.; Side-=1000./30.;
            }
        }
    std::puts("Cross traffic stops for good or drives on, already committed and parallel cars continue");
}
