#pragma once

#include "CoreMinimal.h"

/** palm.Mantis.Boom: how the lens behind the Mantis keeps clear of the walls around it.
 *  The turret takes the lens round with it, eleven metres out and sixteen metres a second at the end of the boom. Before, a corner
 *  was noticed in the frame in which the boom ran into it: the lens leapt up to seven metres in one frame and set out again as soon as there was room.
 *
 *  Now the boom is tried ahead of time, where hull and turret will have taken it. What it meets there is spread over the frames
 *  until then. Whatever stands in the way at this very moment still counts at once, so the lens is never in a wall.
 *  It only ever moves along its own boom and a little upwards. Direction and gun are not its business.
 *
 *  The world comes in as a function, so Tools/TankCam/boomtest.cpp runs this very code:
 *  double Sweep(From, To, bCars, FVector* Moves)    how much of the way is free, 0 to 1; below 0: it starts inside something. */
struct FPalmMantisBoom
{
    static constexpr double Roof = 210.;            // inside the box that the turret itself keeps free
    static constexpr double Eye = 288.;             // where the boom begins, above the tracks
    static constexpr double Skin = 10.;             // left between the ball and what it touches
    static constexpr double Near = 270.;            // a guess alone brings the lens no nearer: behind the tail and not into it
    static constexpr double Hold = .3;              // seconds before it sets out again
    static constexpr double Inward = 1900.;         // cm/s at most, for what is still more than a tenth of a second away
    static constexpr double Outward = 560.;         // cm/s at most, on the way out
    static constexpr int32 Looks = 4;
    static constexpr double Soon[Looks] = { .16, .34, .54, .76 };

    struct FAsk
    {
        FVector Foot = FVector::ZeroVector;         // where the tracks stand
        FVector Drift = FVector::ZeroVector;        // cm/s over the ground
        double Yaw = 0., Spin = 0.;                 // of the lens, degrees; the hull's part of it, degrees a second
        double Slew = 0., Traverse = 84.;           // degrees that the turret still has to go, and how fast it can
        double Want = 1120., Lift = 285.;           // the whole boom: back and up from the eye
        double Rise = 80.;                          // how much higher it may be where it has to be short
        bool bScope = false;
    };

    double Reach = -1.;                             // the boom now, cm over the ground; below 0: begin anew
    double Hard = 0., Least = 0.;                   // what is free now; what will be, as far as it can tell
    double Lifted = 0.;                             // how much higher than on the straight boom the lens is
    int32 Late = 0, Swept = 0;                      // times it came too late and had to leap; sweeps in this frame

    void Cut() { Reach = -1.; }

    template <class TSweep> FVector Move(const FAsk& A, double Dt, TSweep&& Sweep)
    {
        Dt = FMath::Clamp(Dt, 0., .1);
        Swept = 0;
        const bool bNew = Reach < 0. || FVector::DistSquared(A.Foot, Last) > 420. * 420.;
        Last = A.Foot;

        // The eye rides over the kerbs on a soft spring. The hull may jump a hand's breadth in one frame there.
        const double Level = A.Foot.Z + Eye;
        if (bNew) { EyeZ = Level; EyeV = Pull = Raise = RaiseV = Rate = Row = 0.; Idle = 9.; bQuick = false; Yaw0 = A.Yaw - A.Spin * Dt; }
        else
        {
            Spring(EyeZ, EyeV, Level, 8., Dt);
            const double Slack = 24. + 26. * FMath::Clamp(Reach / A.Want, 0., 1.);
            EyeZ = FMath::Clamp(EyeZ, Level - Slack, Level + Slack);
        }
        if (Dt > 0.)
        {
            const double Turned = FMath::FindDeltaAngleDegrees(Yaw0, A.Yaw) / Dt - A.Spin;
            Rate += (FMath::Clamp(Turned, -A.Traverse, A.Traverse) - Rate) * (1. - FMath::Exp(-Dt * 34.));
        }
        Yaw0 = A.Yaw;

        if (A.bScope) Raise = RaiseV = 0.;

        // Up from the turret first, then back. Under something low the boom begins lower instead of inside it.
        const FVector Base = A.Foot + FVector(0., 0., Roof);
        const double Top = EyeZ + Raise;
        ++Swept;
        const double Way = Sweep(Base, FVector(Base.X, Base.Y, Top), false, nullptr);
        const FVector From(Base.X, Base.Y, Way < 0. ? EyeZ : Way < 1. ? FMath::Min(EyeZ, Base.Z + FMath::Max(0., Way * (Top - Base.Z) - 2.)) : Top);

        bool bInside = false;
        const auto Free = [&](const FVector& At, double Yaw, double Begin, bool bCars, double More, FVector* Moves)
        {
            const FVector Arm = Behind(Yaw) * A.Want + FVector(0., 0., EyeZ + A.Lift - Begin);
            const double Whole = A.Want + More;
            const FVector Start(At.X, At.Y, Begin);
            ++Swept;
            const double F = Sweep(Start, Start + Arm * (Whole / A.Want), bCars, Moves);
            bInside = F < 0.;
            return F < 0. ? (bCars ? Whole : 0.) : F >= 1. ? Whole : FMath::Max(0., F * Whole - Skin);
        };
        FVector Moves = FVector::ZeroVector;
        const double Wall = Free(From, A.Yaw, From.Z, false, 0., nullptr);
        const double Car = Free(From, A.Yaw, From.Z, true, 0., nullptr);
        Hard = Least = FMath::Min(A.Want, FMath::Min(Wall, Car));

        if (bNew || A.bScope)
        {
            // A cut, or the sight: there the player wants to be at once, and is glad to come back quickly.
            Reach = bNew || Hard < Reach ? Hard : Hard + (Reach - Hard) * FMath::Exp(-Dt * 12.);
            Pull = 0.; bQuick = A.bScope; Idle = 9.;
            return Lens(A, From);
        }

        const double Was = Reach;
        double Best = Reach, BestV = Pull;
        bool bAsked = false, bStay = false;
        // Something leaves only At of the boom, In seconds from now.
        const auto Ask = [&](double At, double In)
        {
            Least = FMath::Min(Least, At);
            bStay |= At < Was + 40.;
            if (At > Was - 1.) return;
            double X = Was, V = Pull;
            Spring(X, V, At, FMath::Clamp(4.6 / (In + .06), 5.5, 26.), Dt);
            // No faster than it takes to be there a little early. A spring alone would hurry at first and dawdle at the end.
            const double Most = FMath::Min(1.12 * (Was - At) / FMath::Max(In, .02), In > .1 ? Inward : 1.e5);
            if (X < Was - Most * Dt) { X = Was - Most * Dt; V = -Most; }
            if (!bAsked || X < Best) { Best = X; BestV = V; }
            bAsked = true;
        };

        const double Pace = A.Drift.Size2D();
        if (FMath::Abs(A.Slew) > .3 || FMath::Abs(A.Spin) > .8 || FMath::Abs(Rate) > 1.5 || Pace > 25.)
        {
            // The hull will not drive through what is in front of it.
            double Go = 9.;
            if (Pace > 25.)
            {
                const double Far = Pace * Soon[Looks - 1] + 330.;
                ++Swept;
                const FVector Keel(From.X, From.Y, A.Foot.Z + 150.);
                const double F = Sweep(Keel, Keel + A.Drift * (Far / Pace), false, nullptr);
                if (F < 1.) Go = FMath::Max(0., F * Far - 330.) / Pace;
            }
            const auto Then = [&](double T)
            {
                // The turret goes where the sight already points. A slow hand is never ahead of it: then the pace of the last frames counts.
                const double Known = FMath::Clamp(A.Slew, -A.Traverse * T, A.Traverse * T), Likely = Rate * .7 * (1. - FMath::Exp(-T / .7));
                const double Turn = Known * Likely >= 0. && FMath::Abs(Likely) > FMath::Abs(Known) ? Likely : Known;
                const FVector At = From + A.Drift * FMath::Min(T, Go);
                double Room = Free(At, A.Yaw + A.Spin * T + Turn, From.Z, false, 0., nullptr);
                if (bInside) Room = Free(At, A.Yaw + A.Spin * T + Turn, Base.Z, false, 0., nullptr);
                return Room;
            };
            double Before = 0.;
            bool bFound = false;
            for (const double T : Soon)
            {
                double Room = Then(T), By = Before;
                const double Was0 = Before;
                Before = T;
                if (Room > A.Want - 1.) continue;
                if (!bFound && Room < Was - 30.)
                {
                    // When does it begin? Half the way, twice: what comes later has more time.
                    double Till = T;
                    for (int32 I = 0; I < 2; ++I)
                    {
                        const double Mid = .5 * (By + Till), R = Then(Mid);
                        if (R < Was - 30.) { Till = Mid; Room = FMath::Min(Room, R); } else By = Mid;
                    }
                }
                Ask(FMath::Max(Room, FMath::Min(Near, Hard)), bFound && By == Was0 ? .5 * (By + T) : .7 * By + .3 * T);
                bFound = true;
            }
        }
        // A van closing in from behind: the boom looks over it until it is near. So look low for it, and try the boom against where it will be.
        if (Low(A, From, Moves, Sweep))
        {
            const FVector Comes = (Moves - A.Drift) * -1.;
            double Before = 0.;
            if (FVector::DotProduct(Comes, Behind(A.Yaw)) > 60.) for (const double T : { .2, .42, .66 })
            {
                const double Room = Free(From + FVector(Comes.X, Comes.Y, 0.) * T, A.Yaw, From.Z, true, 0., nullptr);
                if (Room < A.Want - 1.) Ask(FMath::Max(Room, FMath::Min(Near, Hard)), .5 * (Before + T));
                Before = T;
            }
        }

        if (bAsked)
        {
            if (Idle > .05 && Least < Was - 25.) Row = FMath::Min(Row + 1., 3.);
            Reach = Best; Pull = BestV; Idle = 0.; bQuick = false;
        }
        else
        {
            // Out again without haste, and later where one thing comes after the other: a row of posts is one squeeze and not ten.
            Idle = bStay && Least < A.Want - 1. ? 0. : Idle + Dt;
            const double Goal = FMath::Min(Hard, Least);
            if (bQuick || Idle > Hold + .3 * FMath::Max(0., Row - 1.) || Reach > Goal)
            {
                Spring(Reach, Pull, Goal, bQuick ? 4.8 : 2.7, Dt);
                if (!bQuick && Reach > Was + Outward * Dt) { Reach = Was + Outward * Dt; Pull = Outward; }
                if (Reach > Goal - 12.) bQuick = false;
            }
            else { Reach += Pull * Dt; Pull *= FMath::Exp(-Dt * 18.); }
        }
        Row *= FMath::Exp(-Dt / 3.5);
        if (Reach > Hard)
        {
            if (Hard < Was - 60.) ++Late;
            Reach = Hard; Pull = FMath::Min(0., Pull);
        }
        Reach = FMath::Clamp(Reach, 0., A.Want);

        // Short means close behind the turret: look over it. Down again only where the straight boom is free as well.
        double Up = A.Rise * (1. - FMath::SmoothStep(.45, .85, Reach / A.Want));
        if (Up < Raise - 1. && Reach > Hard - 40. && Free(From, A.Yaw, FMath::Min(EyeZ, From.Z), false, 0., nullptr) < Reach) Up = Raise;
        if (Up > 1. && Pace > 25.)
        {
            const FVector Ahead = Base + A.Drift * .5;
            ++Swept;
            if (Sweep(Ahead, FVector(Ahead.X, Ahead.Y, EyeZ + Up + 20.), false, nullptr) < 1.) Up = 0.;     // a canopy comes
        }
        Spring(Raise, RaiseV, Up, 3.6, Dt);
        return Lens(A, From);
    }

    /** Degrees to look further down, for the lens that is higher than it would be on the straight boom. */
    double Bow() const { return FMath::Clamp(Lifted * .05, 0., 4.5); }

private:
    FVector Last = FVector::ZeroVector;
    double Pull = 0., EyeZ = 0., EyeV = 0., Raise = 0., RaiseV = 0., Rate = 0., Yaw0 = 0.;
    double Idle = 9., Row = 0.;                     // seconds since nothing asks any more; how many things came one after the other, fading
    bool bQuick = false;

    static FVector Behind(double Yaw)
    {
        const double R = FMath::DegreesToRadians(Yaw);
        return FVector(-FMath::Cos(R), -FMath::Sin(R), 0.);
    }

    template <class TSweep> bool Low(const FAsk& A, const FVector& From, FVector& Moves, TSweep&& Sweep)
    {
        const FVector Start(From.X, From.Y, A.Foot.Z + 130.);
        ++Swept;
        const double F = Sweep(Start, Start + Behind(A.Yaw) * (A.Want + 300.), true, &Moves);
        return F >= 0. && F < 1.;
    }

    FVector Lens(const FAsk& A, const FVector& From)
    {
        const double Part = Reach / A.Want;
        Lifted = FMath::Max(0., From.Z - EyeZ) * (1. - Part);
        return From + (Behind(A.Yaw) * A.Want + FVector(0., 0., EyeZ + A.Lift - From.Z)) * Part;
    }

    // Critically damped, exact for any length of frame.
    static void Spring(double& X, double& V, double To, double Rate, double Dt)
    {
        const double D = X - To, K = (V + Rate * D) * Dt, E = FMath::Exp(-Rate * Dt);
        X = To + (D + K) * E;
        V = (V - Rate * K) * E;
        if (FMath::Abs(X - To) < .002 && FMath::Abs(V) < .02) { X = To; V = 0.; }       // at rest is at rest
    }
};
