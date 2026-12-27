#include "PalmLoadPose.h"
#include <initializer_list>
#include <cassert>
#include <cmath>
#include <cstdio>

int main()
{
    using F=FPalmLoadPose;
    for (int slot=0;slot<PalmArmory::Guns;++slot)
    {
        const auto start=F::At(slot,0.);
        for (double t : {-1.,0.,1.,2.}) {
            const auto stopped=F::At(slot,t);
            assert(stopped.Present==0. && stopped.Reach==0. && stopped.Withdraw==0.);
            assert(start.Along==stopped.Along && start.Side==stopped.Side && start.Up==stopped.Up);
        }
        auto last=start;
        for (int k=0;k<=5000;++k) {
            const double t=k/5000.;
            const auto p=F::At(slot,t);
            for (double blend : {p.Present,p.Reach,p.Withdraw,p.Clear,p.Thump,p.Lock}) {
                assert(std::isfinite(blend) && blend>=0. && blend<=1.);
            }
            assert(p.Withdraw==0. || p.Reach==1.);
            assert(p.Withdraw==0. || p.Clear==0.);
            if (p.Withdraw==1.) assert(p.Up<-31.);
            assert(std::abs(last.Along-p.Along)<.1 && std::abs(last.Up-p.Up)<.1 && std::abs(last.Side-p.Side)<.1);
            last=p;
        }
        const auto seat=F::At(slot,.68);
        assert(seat.Withdraw==0. && seat.Reach==1. && seat.Thump>.96);
        const auto grab=F::At(slot,.249);
        assert(grab.Up==seat.Up && grab.Along==seat.Along && grab.Side==seat.Side);
        if (F::Split(slot))
            assert(slot==PalmArmory::Triple ? grab.Along<-12. : grab.Along>=11.);
    }
    std::puts("Reload reach, grip, withdrawal, seat and reset checked at 55,011 samples.");
}
