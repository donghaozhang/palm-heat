#pragma once

// Compare perpendicular traffic in the moving car's frame. Distances
// are cm. Negative means the ordinary lane controller keeps authority.
struct FPalmCrossingRoom
{
    static double Reserve(double Ahead, double Side, double Along, double Across,
                          double HalfLength, double HalfWidth, double Speed)
    {
        const double Lateral = Side < 0. ? -Side : Side;
        const double Span = Across < 0. ? -Across : Across;
        const double Longitudinal = Along < 0. ? -Along : Along;
        const double Clearance = Lateral - HalfWidth - 340.;
        if (Ahead > 4800. || Ahead < HalfLength+250. || Clearance > 3300.) return -1.;
        if (Clearance>0.)
        {
            if (Side*Across>=0. || Span<130. || Longitudinal>Span*.81 || Clearance>Span*2.15) return -1.;
            const double ETA = Clearance/Span;
            // A car that has already committed should clear the lane.
            if (Speed>50. && Ahead+HalfLength+275.<Speed*(ETA-.22)) return -1.;
            Ahead += Along*ETA;
        }
        else if (Span<90. && (Longitudinal>95. || Clearance>-95.)) return -1.;
        // Keep a pivot-sized gap, including the bumper of the waiting car.
        const double Room = Ahead-HalfLength-448.;
        // Past his line he stays on the brake while that still halts him short
        // of the hull. If it cannot, he drives on without lifting: half a stop
        // and off again leaves a slow car right under its nose.
        if (Speed>150. && (Clearance>0. || Room < -135.) &&
            Speed*Speed > 1500.*(Room+240.)) return -1.;
        return Room>0.?Room:0.;
    }
};
