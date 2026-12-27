#pragma once

// How a driver of the traffic gets out of the way of a crawler that comes at
// him over the centre line. Distances are cm to the left of his own line,
// speeds cm/s. A car that has begun to move over still stands askew, with its
// tail out: what counts is that corner, not the middle of the car, and only
// rolling on brings it in.
struct FPalmTrackBerth
{
    static constexpr double Spare = 30.;        // between the belt and his flank
    static constexpr double PastSlope = 2.4;    // cm on for each cm to the side
    static constexpr double Least = 12.;        // with less than that at the kerb he does not try

    static double Clamp(double V, double A, double B) { return V < A ? A : V > B ? B : V; }

    // The left edge of his body. Cos and Sin of the angle between his nose and the street, either way round.
    static double Flank(double Beside, double Cos, double Sin, double HalfLength, double HalfWidth)
    {
        return Beside + HalfWidth * (Cos < 0. ? -Cos : Cos) + HalfLength * (Sin < 0. ? -Sin : Sin);
    }
    // Edge: the near side of the crawler. Shy: so far to the right there is street.
    static bool Fits(double Edge, double Shy, double HalfWidth) { return Edge + Shy - HalfWidth >= Least; }
    // He stands in its way, or his tail does, and there is street left to his right. In his own lane he waits for one that still comes slantwise.
    static bool GoesIn(double Clear, double Beside, double Shy, bool Stays) { return Clear < Least && Beside + Shy > 15. && (Stays || Beside > 40.); }
    // What reaches from Right to Left is in his way only if it stands in the strip between where he is and where he goes. Askew on his way over he
    // points past who is parked at the kerb: one that stopped for that stood across the street, with his tail out.
    static bool Crosses(double Right, double Left, double Beside, double Shy, double HalfWidth)
    {
        const double Low = Beside < -Shy ? Beside : -Shy, High = Beside > -Shy ? Beside : -Shy;
        return Left > Low - HalfWidth - 10. && Right < High + HalfWidth + 10.;
    }
    // Going over briskly he swings out a hand's breadth too far: that much less, if there is room to spare.
    static double Berth(double Edge, double Shy, double HalfWidth) { return Shy > 8. && Fits(Edge, Shy - 8., HalfWidth) ? Shy - 8. : Shy; }

    // Ahead: from his bumper to its bow. Off: how far he still has to go to the side. Fast enough to have the tail in before it is there.
    static double Pace(double Ahead, double Closes, double Off, double Clear)
    {
        if (Clear > Spare) return 560.;
        if (Ahead < 0.) return 300.;            // beside it already: on, and out of there
        const double Road = (Off > 0. ? Off : 0.) * 5. + 450., Left = Ahead - 150. - Road;
        return Left > 1. ? Clamp(Road * Closes / Left, 520., 1000.) : 1000.;
    }
    // How fast the line he aims for goes over, and how far on he aims: he never points his nose at the parked cars.
    static double Rate(double Speed) { return Clamp((Speed > 300. ? Speed : 300.) * .26, 78., 300.); }
    static double Aim(double Speed) { return Clamp(Speed * .45 + 170., 520., 700.); }
    // The same with a red light Room cm before him: he must be over by then, for one that stands brings nothing in any more.
    static double Rate(double Speed, double Off, double Room)
    {
        const double Calm = Rate(Speed), Needs = 3. * (Speed > 150. ? Speed : 150.) * (Off < 0. ? -Off : Off) / (Room > 120. ? Room : 120.);
        return Needs > Calm ? Needs : Calm;
    }
    static double Aim(double Speed, double Room)
    {
        const double Calm = Aim(Speed), Near = Room * .3 + 60.;
        return Clamp(Near < Calm ? Near : Calm, 400., 700.);
    }
    // Where even that is too short he rolls on over the line, as far as it takes and at the most so far, and waits there for his green.
    // Clear: from his flank to its near side. Room: cm to the line, less than nothing behind it.
    static double Past(double Clear, double Room) { return Clear < 20. ? Clamp((20. - Clear) * PastSlope - Room, 0., 600.) : 0.; }
};
