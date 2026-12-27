#pragma once

// Per officer, per frame. An AI poll, a door attempt, or the end of a
// sprint cannot pay for any part of the next stationary hold.
struct FPalmRestraint
{
    enum class EResult { None, Arrest, Bump };
    static constexpr double Duration = 1.90;
    static constexpr double MaxGap = .25;
    double Since = -1., Last = -1.;
    bool Running = false;

    void Reset() { Since = Last = -1.; Running = false; }

    float Pressure(double Now) const
    {
        if (Since < 0. || Running || Now < Last || Now - Last > MaxGap) return 0.f;
        const double Ratio = (Last - Since) / Duration;
        return Ratio < 1. ? float(Ratio) : 1.f;
    }

    EResult Sample(double Now, bool Reach, double Speed)
    {
        if (!Reach || !(Now >= 0.) || !(Speed >= 0.))
        {
            Reset();
            return EResult::None;
        }
        const bool Moving = Speed >= 175.;
        if (Since < 0. || Now < Last || Now - Last > MaxGap || Running != Moving)
            Since = Now;
        Last = Now;
        Running = Moving;
        if (Now - Since < (Moving ? 2.10 : Duration)) return EResult::None;
        Reset();
        return Moving ? EResult::Bump : EResult::Arrest;
    }
};
