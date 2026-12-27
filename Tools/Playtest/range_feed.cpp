#include "PalmRangeFeed.h"
#include <cassert>
#include <initializer_list>

int main()
{
    using F=FPalmRangeFeed;
    using P=F::EPhase;
    static_assert(F::Travel>0. && F::Dwell>0.);
    for (int Hz : {15,30,60,120})
    {
        F Deck;
        assert(Deck.Live() && Deck.Position(1.)==0. && Deck.Press(2.));
        assert(!Deck.Press(2.1) && Deck.Position(0.)==0.);
        double Previous=0.;
        for (int I=0; I<=Hz*4; ++I)
        {
            double T=2.+double(I)/Hz;
            assert(!Deck.Update(T,true));
            const double X=Deck.Position(T);
            assert(!Deck.Live() && X>=Previous && X<=1.);
            Previous=X;
        }
        assert(Deck.Phase==P::AtBench && Deck.Press(6.));
        assert(!Deck.Press(6.));
        for (int I=0; I<=Hz*4; ++I)
        {
            double T=6.+double(I)/Hz;
            assert(!Deck.Update(T,true));
            const double X=Deck.Position(T);
            assert(X<=Previous && X>=0.);
            if (T<6.+F::Travel) assert(!Deck.Live());
            Previous=X;
        }
        assert(Deck.Live() && Deck.Position(10.)==0.);
        assert(Deck.Press(10.) && !Deck.Update(10.25,false));
        assert(Deck.Update(12.,false) && Deck.Phase==P::Return);
        assert(!Deck.Update(20.,true) && Deck.Live());
        assert(Deck.Press(20.) && !Deck.Update(36.,true));
        assert(Deck.Update(37.,true) && !Deck.Update(39.,false) && Deck.Live());
        assert(Deck.Press(45.) && Deck.Update(90.,true) && Deck.Phase==P::Return);
        assert(!Deck.Update(100.,false) && Deck.Live());
    }
    int Points=10;
    for (double Ring : {8.,15.,22.,29.,36.})
    {
        assert(F::Points(Ring-.0001)==Points && F::Points(Ring)==Points);
        Points-=2;
        assert(F::Points(Ring+.0001)==Points);
    }
    assert(F::Points(0.)==10 && F::Points(38.)==0);
}
