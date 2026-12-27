#pragma once

#include "PalmRangeFeed.h"
#include <cmath>
#include <cstdint>

// A short, non-looping mechanical sound for the working return motor.
// Belt speed follows the derivative of the same smoothstep as the bogie.
// The three wheel knocks are fixed to rail positions in both directions.
namespace PalmRangeDrive
{
constexpr int Rate=24000;
constexpr int Samples=int(FPalmRangeFeed::Travel*Rate+.5);

inline void Render(std::int16_t* Pcm,bool Returning)
{
    constexpr double Circle=6.283185307179586;
    std::uint32_t Noise=Returning?8651u:12289u;
    double Pole=0., Roller=0., Last=0., Wind=0., Whirr=0.;
    double Ring[3]={0.,0.,0.};
    const double Joint[3]={.153,.482,.832};
    for (int I=0; I<Samples; ++I)
    {
        const double U=double(I)/(Samples-1);
        const double V=4.*U*(1.-U);
        const double W=U*U*(3.-2.*U);
        const double Location=Returning?1.-W:W;
        Pole+=(Returning?1.032:1.)*(32.+68.*V)/Rate;
        Roller+=V*11.8/Rate;
        Noise=Noise*1664525u+1013904223u;
        const double R=double(Noise>>8)/8388608.-1.;
        Wind+=.136*(R-Wind);
        Whirr+=.68*(R-Whirr);
        const double Teeth=Circle*Pole+.16*std::sin(Circle*Roller);
        const double Belt=std::sin(Teeth*2.)*.064+std::sin(Teeth*4.87)*.017+
            std::sin(Teeth*8.11)*.012;
        const double Bearing=(Whirr-Wind)*(.042+.014*std::sin(Roller*Circle*5.))+.092*Wind;
        double Clicks=0.;
        for (int J=0; J<3; ++J)
        {
            const double D=Joint[J];
            if ((Returning && Last>D && Location<=D) || (!Returning && Last<D && Location>=D))
                Ring[J]=1.;
            Clicks+=Ring[J]*(.068*std::sin(Circle*(862.+83.*J)*I/Rate)+.078*R);
            Ring[J]*=.996;
        }
        Last=Location;
        const double Gain=V*(1.74-.8*V);
        Pcm[I]=std::int16_t(32767.*Gain*(Belt+Bearing+Clicks));
    }
}
}
