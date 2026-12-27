#include "PalmCrawler.h"

#include <cassert>
#include <cstdio>
#include <limits>

using namespace PalmCrawler;

static bool Close(double A, double B, double Epsilon = .00001)
{
    return std::abs(A-B) < Epsilon;
}

static FDrive Run(int Hz)
{
    FDrive D;
    for (int I = 0; I < 10*Hz; ++I)
    {
        const int Steps = (120+Hz-1)/Hz;
        FInput Keys{I < 6*Hz ? 1. : -1., 0., I >= 9*Hz};
        for (int J = 0; J < Steps; ++J) D.Accept(D.Advance(Keys, 1./(Steps*Hz)));
    }
    assert(Close(D.LeftRun,D.RightRun) && Close(D.Speed,0.) && Close(D.YawRate,0.));
    return D;
}

int main()
{
    const double Heading = (ExitHeading-180.)*Pi/180.;
    const auto CentreAt = [Heading](double X) { return 5160. - (3440. - X)*std::tan(Heading); };
    assert(CentreAt(1915.) + 166./std::cos(Heading) + 45. < 5295.);
    assert(CentreAt(726.) - 166./std::cos(Heading) > 4296.+300.);
    const auto Benchmark = Run(240);
    for (int Hz : {24, 30, 47, 60, 90, 120, 144, 240})
    {
        // Hold W from the first tick. The display alignment must finish
        // with no second input, even starting where the stick used to stall.
        for (double Start : {87.1,90.,92.9,ExitHeading-90.,.573,-.573, .01,0.})
        {
            bool Aligning = true;
            FDrive Tank;
            double Remaining = Start, T = 0.;
            const int Steps = (Hz+89)/Hz;
            const double Dt = 1./(Hz*Steps);
            while (T<3.8)
            {
                const auto Motion = Aligning ? Tank.LeaveStand(Remaining,Dt,Aligning)
                                             : Tank.Advance({1.,0.,false},Dt);
                Tank.Accept(Motion);
                Remaining -= Motion.Turn*180./Pi;
                T += Dt;
                if (!Aligning) assert(Close(Remaining,0.,1.e-7));
                if (T>2.65) assert(!Aligning && Tank.Speed>0.);
            }
            assert(!Aligning && Tank.Speed>400. && Close(Tank.YawRate,0.));
            assert(Close(Tank.LeftRun-Tank.RightRun,2.*HalfGauge*Start*Pi/180.,.001));
        }
        const auto Test = Run(Hz);
        assert(Close(Test.LeftRun, Benchmark.LeftRun, 5.));
    }
    FDrive Spin;
    for (int I = 0; I < 240; ++I) Spin.Accept(Spin.Advance({0., 1.}, 1./120.));
    assert(Close(Spin.Speed, 0.) && Close(Spin.LeftRun, -Spin.RightRun) && Spin.LeftRun > 100.);
    const double Early = Spin.LeftRun;
    Spin.Advance({1., 1.}, .01);
    Spin.Block(true,true);
    assert(Close(Spin.LeftRun,Early) && Close(Spin.Speed,0.) && Close(Spin.YawRate,0.));
    FDrive Full;
    for (int I = 0; I < 1200; ++I)
    {
        const auto Step = Full.Advance({1.0, 0.}, 1./120.);
        Full.Accept(Step);
        assert(Full.Speed <= Top && Full.Speed >= 0.);
        // Contact cannot skate. For a bottom link the vehicle's forward
        // travel and the shoe's local movement must cancel.
        assert(Close(At(100.-Step.Side(1)).X + Step.Travel, 100.));
    }
    assert(Close(Full.Speed, Top));
    int Braking = 0;
    while (Full.Speed > 0. && Braking++ < 240) Full.Accept(Full.Advance({1., 1., true}, 1./120.));
    assert(Braking >= 120 && Braking < 130);
    for (int I = 0; I < 12; ++I)
        Full.Accept(Full.Advance({std::numeric_limits<double>::quiet_NaN(), .02}, .01));
    assert(Close(Full.Speed,0.) && Close(Full.YawRate,0.));
    assert(Pitch() > 13. && Pitch() < 15.);
    for (int I = -10000; I <= 10000; ++I)
    {
        const double Along = I * Loop()/10000.;
        const auto P = At(Along), Next = At(Along+.01), Wrapped = At(Along + Loop()*16.);
        assert(Close(std::hypot(P.TX,P.TZ),1.));
        assert(std::hypot(P.X-Next.X, P.Z-Next.Z) <= .01001);
        assert(Close(P.X,Wrapped.X) && Close(P.Z,Wrapped.Z));
        assert(P.Z >= 3.99 && P.Z <= 89.01 && std::abs(P.X) <= 291.01);
    }
    std::printf("drive + reverse + brake, 64 stand departures, 8 rates, blocked motion, pivot and 20001 belt samples OK; pitch %.2f cm\n",Pitch());
}
