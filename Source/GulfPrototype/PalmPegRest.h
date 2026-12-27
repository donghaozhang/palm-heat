#pragma once

#include <algorithm>
#include <cmath>

// The silhouette is in tool coordinates (positive right and down). On the
// cabinet the rear receiver is at the right of the viewer, so X is mirrored.
// Fit a round, padded peg tangent to the bottom of an actual triangle edge.
namespace PalmPegRest
{
    inline constexpr double Width[]={116.,76.,91.,119.,52.,59.};
    inline constexpr double Pad=1.08;

    struct FSeat
    {
        double Depth=-1.e6;
        bool Valid() const { return Depth>-1.e5; }

        void Edge(double X0,double Y0,double X1,double Y1)
        {
            if (X1<X0) { std::swap(X0,X1); std::swap(Y0,Y1); }
            const double Left=std::max(-Pad,X0), Right=std::min(Pad,X1);
            if (Left>Right) return;
            const double Dx=X1-X0;
            const double Slope=Dx<1.e-7 ? 0. : (Y1-Y0)/Dx;
            // Peak of the sum of the linear edge and the circular pad.
            const double X=std::clamp(Pad*Slope/std::sqrt(1.+Slope*Slope),Left,Right);
            const double Y=Dx<1.e-7 ? std::max(Y0,Y1) : Y0+Slope*(X-X0);
            Depth=std::max(Depth,Y+std::sqrt(std::max(0.,Pad*Pad-X*X)));
        }
    };

    template<class TPoint>
    FSeat Measure(const TPoint* P,int Count,double Size,double Offset)
    {
        FSeat Seat;
        if (!P || Count<3 || Count%3!=0 || Size<=0.) return Seat;
        double L=P[0].X,R=L,T=P[0].Y,B=T;
        for (int K=1; K<Count; ++K)
        {
            L=std::min(L,double(P[K].X)); R=std::max(R,double(P[K].X));
            T=std::min(T,double(P[K].Y)); B=std::max(B,double(P[K].Y));
        }
        const double Longest=std::max(R-L,B-T);
        if (Longest<.01) return Seat;
        const double Scale=Size/Longest;
        for (int K=0; K<Count; K+=3)
        {
            for (int I=0; I<3; ++I)
            {
                const TPoint& A=P[K+I];
                const TPoint& Z=P[K+(I+1)%3];
                Seat.Edge(((L+R)*.5-A.X)*Scale-Offset,(A.Y-(T+B)*.5)*Scale,
                    ((L+R)*.5-Z.X)*Scale-Offset,(Z.Y-(T+B)*.5)*Scale);
            }
        }
        return Seat;
    }
}
