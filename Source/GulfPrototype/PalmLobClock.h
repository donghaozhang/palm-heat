#pragma once

// Fixed time cues in game seconds shared by the player and the animation
// proxy. Nothing is deducted on windup. Only the release event can commit.
struct FPalmLobClock
{
    static constexpr double Wind=.16;
    static constexpr double LetGo=.30;
    static constexpr double Follow=.46;
    static constexpr double Catch=.68;
    enum class EStep : unsigned char { None, Release, Finish, Cancel };
    double Start=-1.;
    bool Quick=false;
    bool Released=false;

    bool Active() const { return Start>=0.; }
    double Age(double Now) const { return Active()?Now-Start:-1.; }
    void Reset() { *this=FPalmLobClock{}; }
    bool Begin(double Now,bool bQuick)
    {
        if (Active() || Now<0.) return false;
        Start=Now;
        Quick=bQuick;
        return true;
    }

    EStep Advance(double Now,bool bValid)
    {
        if (!Active()) return EStep::None;
        const double T=Age(Now);
        if (!bValid || T<0.) return EStep::Cancel;
        if (T<LetGo) return EStep::None;
        if (!Released)
        {
            Released=true;
            return EStep::Release;
        }
        return T>=Catch ? EStep::Finish : EStep::None;
    }
};
