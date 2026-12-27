#pragma once

// Centimetres in the crawler's signed direction of travel, including
// reverse. Test the walker's path while the whole belt passes them.
// A warning changes the walker's intent only. The hull still sweeps.
struct FPalmTrackYield
{
    static bool Risk(double Ahead, double Side, double Length, double Width, double Speed,
                     double Along, double Across)
    {
        const double Closing = Speed - Along > 120. ? Speed - Along : 120.;
        const double Horizon = Closing * 1.4;
        if (Ahead < -Length - 45. || Ahead > (Horizon > 310. ? Horizon : 310.)) return false;
        const double Margin = Width + 76.;
        if (Side >= -Margin && Side <= Margin) return true;
        const double Exit = (Ahead + Length + 45.) / Closing;
        const double Future = Side + Across * (Exit < 1.5 ? Exit : 1.5);
        // Stay on the present side even if the projected path crosses
        // the centreline. Turning back is shorter than racing the tank.
        return Side > 0. ? Future <= Margin : Future >= -Margin;
    }
};
