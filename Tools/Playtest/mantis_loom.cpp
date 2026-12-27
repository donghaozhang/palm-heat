// clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/mantis_loom.cpp -o "$TMPDIR/ph-loom"
#include "PalmRiftLoom.h"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace PalmRiftLoom;

static void Test(double Aft)
{
    const double Travel[]{Aft,43.-Aft};
    FLoom Fine{};
    Fine.Reset();
    int Seen = 0;
    double When[Pairs] = {};
    for (int Tick=1; Tick<=330; ++Tick)
    {
        const int Mask = Fine.Advance(Tick*Dt,Travel);
        assert(!(Seen&Mask));
        Seen |= Mask;
        for (int I=0; I<Pairs; ++I)
        {
            const auto& Loop = Fine.Loops[I];
            if (Mask&(1<<I)) When[I] = Tick*Dt;
            if (!Loop.Snapped)
                assert((Loop.Line[0].Now[Links]-Loop.Line[1].Now[Links]).Length()<1.e-7);
            for (int Half : {0,1})
            {
                const auto& Wire = Loop.Line[Half];
                const auto Port = Hinge(Half,Tick*Dt,Travel[Half]).Carry(Half,9.,Runs[I].Height);
                assert((Port-Wire.Now[0]).Length()<1.e-6);
                if (Travel[Half]==0.) assert(std::abs(Port.Y)==9. && Port.Z==Runs[I].Height);
                for (int J=1; J<=Links; ++J)
                {
                    const auto P = Wire.Now[J];
                    assert(std::isfinite(P.Y) && P.Z>55. && P.Z<210.);
                    assert((P.Y-Port.Y)*(Half ? -1. : 1.)>.59);
                    assert(std::abs(1.-(P-Wire.Now[J-1]).Length()/Wire.Span)<.10);
                    if (Tick>318) assert((P-Wire.Old[J]).Length()<.02);
                }
            }
        }
    }
    assert(Seen==7 && When[0]>.12 && When[2]<.42);
    assert(When[1]-When[0]>.05 && When[2]-When[1]>.05);
    for (int Rate : {10,15,24,30,60,120,144})
    {
        FLoom Coarse{};
        for (int Replay=0; Replay<2; ++Replay)
        {
            Coarse.Reset();
            int Cues = 0;
            for (int K=0; double(K)/Rate<330*Dt; ++K)
            {
                if (K>2 && K<Rate/2) continue;  // skip several tear frames
                const int Bits = Coarse.Advance(double(K)/Rate,Travel);
                assert(!(Bits&Cues));
                Cues |= Bits;
            }
            Cues |= Coarse.Advance(330*Dt,Travel);
            assert(Coarse.Frame==Fine.Frame && Cues==Seen && !Coarse.Advance(330*Dt,Travel));
            for (int I=0; I<Pairs; ++I)
            {
                const auto& A = Fine.Loops[I];
                const auto& B = Coarse.Loops[I];
                assert(B.Snapped && (A.BreakAt-B.BreakAt).Length()<1.e-6);
                for (int Half : {0,1})
                    for (int J=0; J<=Links; ++J)
                        assert((A.Line[Half].Now[J]-B.Line[Half].Now[J]).Length()<1.e-6);
            }
        }
    }
    std::printf("Aft/fore %.0f/%.0f cm   break times %.3f %.3f %.3f   replay OK\n",
                Travel[0],Travel[1],When[0],When[1],When[2]);
}

int main()
{
    Test(19.);
    Test(43.);
    Test(0.);
}
