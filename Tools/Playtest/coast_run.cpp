// clang++ -std=c++20 -O2 Tools/Playtest/coast_run.cpp -o coast-run && ./coast-run
#include "../../Source/GulfPrototype/PalmCoastRun.h"
#include <cassert>
#include <cstdio>
using F = FPalmCoastRun;
using E = F::EPhase;

static void Test(int Rate, bool ReturnFire, E Arrest)
{
    F Run;
    F::FSample S;
    S.Dt=1./Rate;
    const auto Tick = [&]() { Run.Update(S); };
    const auto StopHere = [&]()
    {
        if (Run.Phase!=Arrest) return false;
        S.Caught=true;
        Tick();
        S.Caught=false;
        Tick();
        assert(Run.Phase==E::Caught);
        return true;
    };
    S.Vehicle=1;
    S.Entering=true;
    S.Wanted=true;
    S.Kmh=72.;
    Tick();
    assert(Run.Phase==E::Start);
    S.Entering=false;
    S.Wanted=false;
    Tick();
    assert(Run.Phase==E::Start);
    S.Wanted=true;
    Tick();
    assert(Run.Phase==E::Pursuit);
    if (StopHere()) return;
    S.Metres=310.;
    Tick();
    assert(Run.Road==0.);
    S.Metres=20.*S.Dt;
    for (int i=0;i<Rate*14;++i) Tick();
    assert(Run.Phase==E::Leave);
    if (StopHere()) return;
    S.Foot=true;
    S.Vehicle=0;
    S.Kmh=S.Metres=0.;
    Tick();
    assert(Run.Phase==E::Cover);
    if (StopHere()) return;
    S.Entering=true;
    S.Fired=8;
    for (int i=0;i<Rate;++i) Tick();
    assert(!Run.Responses&&Run.Exposed==0.);
    S.Entering=false;
    const int Many=ReturnFire?2:8;
    for (int i=0;i<Rate*Many;++i)
    {
        S.Fired=(ReturnFire&&i%8==0)?1:0;
        Tick();
    }
    assert(Run.Phase==E::Switch);
    assert(Run.Responses>=3||!ReturnFire);
    if (StopHere()) return;
    S.Foot=false;
    S.Fired=0;
    S.Vehicle=1;
    S.Kmh=72.;
    for (int i=0;i<Rate;++i) Tick();
    assert(Run.Phase==E::Switch);
    S.Vehicle=2;
    S.Kmh=0.;
    Tick();
    assert(Run.Phase==E::Switch);
    S.Kmh=72.;
    S.Metres=20.*S.Dt;
    Tick();
    assert(Run.Phase==E::Escape);
    if (StopHere()) return;
    for (int i=0;i<Rate*3;++i) Tick();
    assert(Run.Free>=F::Roll&&Run.Phase==E::Escape);
    S.Wanted=false;
    Tick();
    assert(Run.Phase==E::Clear);
    S.Caught=true;
    Tick();
    assert(Run.Phase==E::Clear);
}

int main()
{
    int Count=0;
    for(int Hz:{15,24,30,48,60,90,120,144,240})
        for(bool Fire:{false,true})
            for(E Stop:{E::Pursuit,E::Leave,E::Cover,E::Switch,E::Escape,E::Caught})
            { Test(Hz,Fire,Stop); ++Count; }
    std::printf("%d chase, boarding, cover, transfer, escape and arrest cases passed\n",Count);
}
