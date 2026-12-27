// PCM for the small motor above the three shooting booths.
#include "PalmRangeDrive.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>

int main()
{
    using namespace PalmRangeDrive;
    using FClip=std::array<std::int16_t,Samples>;
    FClip In{}, Out{}, Repeat{};
    Render(In.data(),false);
    Render(Out.data(),true);
    Render(Repeat.data(),false);
    assert(In==Repeat && In!=Out);
    static_assert(Samples==44400);
    for (const auto* Audio : {&In,&Out})
    {
        assert(Audio->front()==0 && Audio->back()==0);
        double Energy=0., Ends=0.;
        int Peak=0;
        for (int I=0; I<Samples; ++I)
        {
            const int Sample=(*Audio)[I];
            Peak=std::max(Peak,std::abs(Sample));
            Energy+=double(Sample*Sample);
            if (I<Rate/20 || I>=Samples-Rate/20) Ends+=double(Sample*Sample);
        }
        const double Rms=std::sqrt(Energy/Samples);
        assert(Peak<14000 && Rms>725. && Rms<2500.);
        assert(std::sqrt(Ends/(Rate/10))<Rms*.3);
        std::printf("%d samples, peak %d, RMS %.1f\n", Samples,Peak,Rms);
    }
}
