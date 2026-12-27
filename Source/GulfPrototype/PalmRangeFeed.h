#pragma once

// Shared carriage switch at the firing line. Positions come from game time
// so pausing or dropping a frame cannot lose a return or skip the interlock.
struct FPalmRangeFeed
{
    enum class EPhase : unsigned char { Ready, Collect, AtBench, Return };
    static constexpr double Travel = 1.85;
    static constexpr double Dwell = 15.;
    EPhase Phase = EPhase::Ready;
    double Since = 0.;

    bool Live() const { return Phase == EPhase::Ready; }

    bool Press(double Now)
    {
        if (Live()) Phase=EPhase::Collect;
        else if (Phase==EPhase::AtBench) Phase=EPhase::Return;
        else return false;
        Since=Now;
        return true;
    }

    // Only the transition away from the bench consumes a fresh sheet.
    bool Update(double Now, bool bPresent)
    {
        if (Phase==EPhase::Collect && Now-Since>=Travel)
        {
            Phase=EPhase::AtBench;
            Since+=Travel;
        }
        if (Phase==EPhase::AtBench && (!bPresent || Now-Since>=Dwell))
            return Press(Now);
        if (Phase==EPhase::Return && Now-Since>=Travel)
        {
            Phase=EPhase::Ready;
            Since=Now;
        }
        return false;
    }

    double Position(double Now) const
    {
        if (Live()) return 0.;
        if (Phase==EPhase::AtBench) return 1.;
        double U=(Now-Since)/Travel;
        U=U<0. ? 0. : U>1. ? 1. : U;
        const double Blend=U*U*(3.-2.*U);
        return Phase==EPhase::Collect ? Blend : 1.-Blend;
    }

    static int Points(double Radius)
    {
        if (Radius>36. || Radius<0.) return 0;
        return Radius<=8. ? 10 : Radius<=15. ? 8 : Radius<=22. ? 6 : Radius<=29. ? 4 : 2;
    }
};
