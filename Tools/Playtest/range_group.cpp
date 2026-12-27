// Compile with a C++20 compiler and -ISource/GulfPrototype.
#include "PalmRangeGroup.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <deque>

int main()
{
    FPalmRangeGroup Sheet;
    auto Blank=Sheet.Read();
    assert(!Blank.Count && !Blank.Span);
    assert(Sheet.Place(-1.,2.)==0);
    assert(Sheet.Read().Count==1 && !Sheet.Read().Span);
    assert(Sheet.Place(2.,6.)==1);
    const auto Two=Sheet.Read();
    assert(Two.Span==5. && Two.Across==.5 && Two.Up==4.);
    Sheet.Clear();
    std::deque<FPalmRangeGroup::FPoint> Actual;
    for (int I=0; I<512; ++I)
    {
        const double X=(I*53)%81-40;
        const double Y=(I*67)%93-46;
        assert(Sheet.Place(X,Y)==I%48);
        Actual.push_back({X,Y});
        if (Actual.size()>48) Actual.pop_front();
        const auto Read=Sheet.Read();
        double Across=0., Up=0., Span=0.;
        for (const auto P : Actual)
        {
            Across+=P.Across;
            Up+=P.Up;
            for (const auto Other : Actual)
                Span=std::fmax(Span,std::hypot(P.Across-Other.Across,P.Up-Other.Up));
        }
        assert(Read.Count==int(Actual.size()));
        assert(std::abs(Read.Span-Span)<1.e-9);
        assert(Read.Across==Across/Actual.size() && Read.Up==Up/Actual.size());
    }
    Sheet.Clear();
    assert(Sheet.Read().Count==0 && Sheet.Place(0.,0.)==0 && !Sheet.Read().Span);
    std::puts("Sheet groups verified: clear, single, pair and 512 successive impacts.");
}
