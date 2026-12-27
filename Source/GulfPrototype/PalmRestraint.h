#pragma once

// Per officer, per frame. An AI poll, a door attempt, or the end of a
// sprint cannot pay for any part of the next stationary hold.
struct FPalmRestraint
{
    enum class EResult { None, Arrest, Bump, Break };
    static constexpr double Duration = 1.90;
    static constexpr double MaxGap = .25;
    double Since = -1., Last = -1.;
    bool Running = false;
    double Effort = -1.;
    static constexpr double BreakTime=.20;

    void Reset() { Since = Last = Effort = -1.; Running = false; }

    float Pressure(double Now) const
    {
        if (Since < 0. || Running || Now < Last || Now - Last > MaxGap) return 0.f;
        const double Ratio = (Last - Since) / Duration;
        return Ratio < 1. ? float(Ratio) : 1.f;
    }

    EResult Sample(double Now, bool Reach, double Speed, bool ActiveSprint=false)
    {
        if (!Reach || !(Now >= 0.) || !(Speed >= 0.))
        {
            Reset();
            return EResult::None;
        }
        const bool Moving = Speed >= 175.;
        if (Since < 0. || Now < Last || Now - Last > MaxGap || Running != Moving)
        {
            Since = Now;
            Effort = -1.;
        }
        Last = Now;
        Running = Moving;
        // A player wedged between a cruiser and the arresting officer
        // cannot build up running speed. A deliberate push has its own
        // continuous input clock. A tap, inactive stick or hitch cancels it.
        if (!Moving && ActiveSprint)
        {
            if (Effort<0.) Effort=Now;
            if (Now-Effort>=BreakTime && Effort+BreakTime<Since+Duration)
            {
                Reset();
                return EResult::Break;
            }
        }
        else Effort=-1.;
        if (Now - Since < (Moving ? 2.10 : Duration)) return EResult::None;
        Reset();
        return Moving ? EResult::Bump : EResult::Arrest;
    }
};
