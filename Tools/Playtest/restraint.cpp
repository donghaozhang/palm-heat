#include "PalmRestraint.h"
#include <initializer_list>
#include <cassert>
#include <cstdio>

using Hand = FPalmRestraint;
using Outcome = Hand::EResult;

int main()
{
    for (const int Hz : { 10, 24, 30, 60, 90, 144 })
    {
        Hand H;
        auto Frame = [&](int I, double Speed = 0.) { return H.Sample(I / double(Hz), true, Speed); };
        const int Hold = int(Hand::Duration * Hz);
        for (int I = 0; I < Hold; ++I) assert(Frame(I) == Outcome::None);
        assert(H.Pressure((Hold-1) / double(Hz)) > .8f);
        assert(H.Sample(Hold / double(Hz), false, 0.) == Outcome::None);
        assert(H.Pressure(Hold / double(Hz)) == 0.f);
        for (int I = 0; I < Hold; ++I) assert(Frame(Hold+I) == Outcome::None);
        auto Result = Frame(2*Hold);
        if (Result == Outcome::None) Result = Frame(2*Hold+1);
        assert(Result == Outcome::Arrest);
        assert(H.Since < 0.);
        for (int I = 0; I < 2*Hz; ++I) assert(Frame(I, 300.) == Outcome::None);
        assert(H.Pressure(2.) == 0.f && Frame(2*Hz) == Outcome::None);
        assert(H.Since == 2.);
        assert(Frame(3*Hz) == Outcome::None && H.Since == 3.);
        assert(Frame(Hz) == Outcome::None && H.Since == 1.);
        H.Reset();
        for (int I = 0; I <= 2*Hz; ++I) assert(Frame(I,175.) == Outcome::None);
        bool Bumped = false;
        for (int I = 2*Hz+1; I < 3*Hz; ++I)
        {
            const auto Hit = Frame(I,175.);
            assert(Hit != Outcome::Arrest);
            Bumped |= Hit == Outcome::Bump;
        }
        assert(Bumped);
        H.Reset();
        bool Broke=false;
        for (int I=0; I<Hz; ++I)
        {
            const auto Response=H.Sample(I/double(Hz),true,0.,I>=Hz/2);
            if (Response==Outcome::Break)
            {
                assert(I/double(Hz)>=.5+Hand::BreakTime-1.e-7);
                assert(H.Since<0. && H.Effort<0.);
                Broke=true;
                break;
            }
        }
        assert(Broke);
        H.Reset();
        for (int I=0; I<Hold; ++I)
            assert(H.Sample(I/double(Hz),true,0.,I%2==0)==Outcome::None);
        assert(H.Sample((Hold+1)/double(Hz),true,0.,true)==Outcome::Arrest);
        H.Reset();
        H.Sample(1.,true,0.,true);
        assert(H.Sample(1.38,true,0.,true)==Outcome::None && H.Effort==1.38);
        assert(H.Sample(1.39,false,0.,true)==Outcome::None && H.Effort<0.);
        H.Sample(2.,true,0.);
        for (int I=1; I<Hold; ++I)
            assert(H.Sample(2.+I/double(Hz),true,0.,I/double(Hz)>1.75)==Outcome::None);
        assert(H.Sample(2.+(Hold+1)/double(Hz),true,0.,true)==Outcome::Arrest);
    }
    std::puts("Continuous reach, breakaway, blocked sprint, late effort, speed threshold, hitch and clock rewind passed");
}
