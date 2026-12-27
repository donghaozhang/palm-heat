#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// The optional coast challenge observes ordinary gameplay. No waypoint
// driver, fake gun input, time limits on boarding or scripted patrol cars.
struct FPalmCoastRun
{
    enum class EPhase : uint8_t { Start, Pursuit, Leave, Cover, Switch, Escape, Clear, Caught };
    static constexpr double Goal = 260.;     // metres
    static constexpr double CoverTime = 7.;  // staying out of the car also works without ammunition
    static constexpr double Roll = 38.;
    struct FSample
    {
        double Dt = 0., Metres = 0., Kmh = 0.;
        uint64_t Vehicle = 0;
        uint32_t Fired = 0;
        bool Entering = false, Foot = false, Wanted = false, Caught = false;
    };

    EPhase Phase = EPhase::Start;
    double Road = 0., Exposed = 0., Free = 0., Clock = 0., Age = 0.;
    uint64_t Left = 0, LastCar = 0;
    uint32_t Responses = 0;
    bool Finished() const { return Phase == EPhase::Caught || Phase == EPhase::Clear; }

    void Update(const FSample& S)
    {
        if (!std::isfinite(S.Dt) || S.Dt<=0.) return;
        const double Dt = std::min(S.Dt,.20);
        Age += Dt;
        if (Finished()) return;
        if (Phase != EPhase::Start) Clock += Dt;
        const bool Moving = S.Vehicle && !S.Entering && S.Kmh >= 8.;
        const double Step = !Moving || LastCar != S.Vehicle || !std::isfinite(S.Metres) ||
            S.Metres<0. || S.Metres > std::min(83.,S.Kmh*.36+4.)*Dt+1. ? 0. : S.Metres;
        LastCar = S.Vehicle;
        const auto Advance = [this](EPhase Next) { Age=0.; Phase=Next; };
        if (S.Caught) { Advance(EPhase::Caught); return; }
        if (S.Entering) return;
        switch (Phase)
        {
        case EPhase::Start:
            if (Moving && S.Kmh>=12. && S.Wanted) Advance(EPhase::Pursuit);
            break;
        case EPhase::Pursuit:
            Road += Step;
            if (Road>=Goal) { Left=S.Vehicle; Advance(EPhase::Leave); }
            break;
        case EPhase::Leave:
            if (S.Foot) Advance(EPhase::Cover);
            break;
        case EPhase::Cover:
            if (S.Foot)
            {
                Exposed += Dt;
                Responses += S.Fired;
                if (Exposed>=CoverTime || (Responses>=3 && Exposed>=1.5)) Advance(EPhase::Switch);
            }
            break;
        case EPhase::Switch:
            if (Moving && S.Vehicle!=Left) Advance(EPhase::Escape);
            break;
        case EPhase::Escape:
            if (S.Vehicle && S.Vehicle!=Left) Free += Step;
            if (!S.Wanted && Free>=Roll) Advance(EPhase::Clear);
            break;
        default: break;
        }
    }
};
