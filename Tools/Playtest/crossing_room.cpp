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
    std::puts("Cross traffic waits, already committed and parallel cars continue");
}
