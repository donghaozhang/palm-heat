#include "PalmVolley.h"
#include <cassert>
#include <cstdio>

int main()
{
    for (int Loaded=1;Loaded<=21;++Loaded)
    {
        FPalmVolley Shots;
        int Count=0;
        do
        {
            ++Count;
            const double Delay=Shots.Fired(PalmArmory::Triple,Loaded-Count,Count*.1,.33);
            assert(Delay==(Shots.Tail?.088:.33));
        } while (Shots.Tail);
        assert(Count==(Loaded<3 ? Loaded : 3));
        Shots.Fired(PalmArmory::Triple,19,12.,.33);
        Shots.Cancel();
        assert(!Shots.Tail);
    }
    FPalmVolley Belt;
    for (int K=0;K<60;++K)
    {
        const double T=K*.117;
        const float Before=Belt.Heat(T);
        assert(Belt.Fired(PalmArmory::Support,59-K,T,.117)==.117);
        assert(Belt.Heat(T)>Before && Belt.Heat(T)<=1.f);
    }
    assert(Belt.Heat(59*.117)>.9f && Belt.Heat(9.)==0.f);
    assert(FPalmVolley::Reload(PalmArmory::Twin)<FPalmVolley::Reload(PalmArmory::Support));
    std::puts("One to three rounds, cancel, spread recovery and reload profiles passed");
}
