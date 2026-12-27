#include "PalmLobClock.h"
#include <cassert>
#include <initializer_list>
int main()
{
    using F=FPalmLobClock;
    using Step=F::EStep;
    static_assert(F::Wind<F::LetGo && F::LetGo<F::Follow && F::Follow<F::Catch);
    for (int Hz : {5,15,30,60,120,240})
        for (bool Quick : {true,false})
        {
            F Rig;
            assert(Rig.Begin(2.,Quick) && Rig.Quick==Quick && !Rig.Begin(2.01,!Quick));
            int Releases=0;
            for (int I=0; I<=Hz; ++I)
            {
                const double T=2.+double(I)/Hz;
                const auto Cue=Rig.Advance(T,true);
                if (Cue==Step::Release)
                {
                    assert(T+1.e-6>=2.+F::LetGo && T<2.+F::LetGo+1./Hz+1.e-6);
                    ++Releases;
                }
                if (Cue==Step::Finish)
                {
                    assert(T+1.e-6>=2.+F::Catch);
                    Rig.Reset();
                }
            }
            assert(Releases==1 && !Rig.Active() && !Rig.Released);
            assert(Rig.Begin(5.,Quick) && Rig.Advance(5.2,false)==Step::Cancel && !Rig.Released);
            Rig.Reset();
            assert(Rig.Begin(10.,Quick) && Rig.Advance(9.,true)==Step::Cancel);
            Rig.Reset();
            assert(Rig.Begin(11.,Quick) && Rig.Advance(12.,true)==Step::Release);
            assert(Rig.Advance(12.,true)==Step::Finish);
        }
}
