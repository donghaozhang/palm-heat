#pragma once

#include <cmath>

// An audible pass or contact leaves a brief world bearing. There is no
// reference back to an officer: turning the camera cannot track a target.
struct FPalmIncoming
{
    struct FArc
    {
        double Bearing = 0., At = -100.;
        bool Contact = false;

        float Opacity(double Now) const
        {
            const double Age = Now - At;
            if (!(Age >= 0.) || Age >= (Contact ? .82 : .53)) return 0.f;
            if (Age <= .12) return 1.f;
            const double T = (Age - .12) / (Contact ? .70 : .41);
            return float((1. - T) * (1. - T) * (1. + 2. * T));
        }
    };

    FArc Arcs[3];

    void Mark(double Now, double X, double Y, bool Contact)
    {
        if (!std::isfinite(Now) || !std::isfinite(X) || !std::isfinite(Y) || X*X + Y*Y < 1.) return;
        const double Angle = std::atan2(Y, X);
        FArc* Slot = nullptr;
        double Least = 10.;
        for (FArc& Arc : Arcs)
        {
            const double Visibility = Arc.Opacity(Now);
            // Collapse bursts, including across the rear +/-pi seam. A near
            // miss cannot repaint a fresh hit, or prolong a red indication.
            if (Visibility > 0. && std::cos(Arc.Bearing - Angle) > .899)
            {
                if (!Contact && Arc.Contact && Now - Arc.At < .32) return;
                Arc = {Angle, Now, Contact};
                return;
            }
            const double Weight = Visibility * (Arc.Contact ? 2. : 1.);
            if (Weight < Least) { Least = Weight; Slot = &Arc; }
        }
        if (Slot && (Contact || Least <= 1. || Now - Slot->At >= .32))
            *Slot = {Angle, Now, Contact};
    }
};
