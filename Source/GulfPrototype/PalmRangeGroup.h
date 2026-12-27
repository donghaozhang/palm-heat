#pragma once

#include <cmath>

// Coordinates belong to the physical sheet in cm, including off-ring marks.
// The on-screen summary and the hole instances must roll over together.
struct FPalmRangeGroup
{
    static constexpr int Capacity=48;
    struct FPoint
    {
        double Across=0.;
        double Up=0.;
    };
    struct FSummary
    {
        double Across=0.;
        double Up=0.;
        double Span=0.;
        int Count=0;
    };
    FPoint Print[Capacity]{};
    int Count=0;
    int Cursor=0;

    void Clear()
    {
        Count=Cursor=0;
    }

    int Place(double Across,double Up)
    {
        const int At=Cursor;
        Print[At]={Across,Up};
        Cursor=(At+1)%Capacity;
        if (Count<Capacity) ++Count;
        return At;
    }

    // Called once when the trolley stops, not on the firing or drawing path.
    FSummary Read() const
    {
        FSummary Result;
        Result.Count=Count;
        if (Count==0) return Result;
        double Wide=0.;
        for (int I=0; I<Count; ++I)
        {
            Result.Across+=Print[I].Across;
            Result.Up+=Print[I].Up;
            for (int J=0; J<I; ++J)
            {
                const double D=Print[I].Across-Print[J].Across;
                const double H=Print[I].Up-Print[J].Up;
                const double Sq=D*D+H*H;
                if (Sq>Wide) Wide=Sq;
            }
        }
        Result.Across/=Count;
        Result.Up/=Count;
        Result.Span=std::sqrt(Wide);
        return Result;
    }
};
