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
        if (Room < -135. && Speed>150.) return -1.;
        return Room>0.?Room:0.;
    }
};
