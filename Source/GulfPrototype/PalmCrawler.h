#pragma once

#include <algorithm>
#include <cmath>

// Planar drive for the fictional Mantis. Units are centimetres and seconds.
// Positive steer yaws to the driver's right, including at a standstill.
// Feed only accepted motion to the two belts. The contact pads are motionless
// in world space beneath a straight-running vehicle.
namespace PalmCrawler
{
inline constexpr double Pi = 3.141592653589793;
inline constexpr double HalfGauge = 130.;
// From the shop pad, the curb cut is just south of straight across.
// At the planter end this gives the outside shoe about half a metre
// of clearance. Apply it to the initial swivel only, never while driving.
inline constexpr double ExitHeading = 183.28;
inline constexpr double Top = 1230.;
inline constexpr double Reverse = 515.;
inline constexpr int Shoes = 90;

struct FInput
{
    double Drive = 0., Steer = 0.;
    bool Brake = false;
};

struct FStep
{
    double Travel = 0., Turn = 0.; // signed centre travel, radians
    double Side(int Sign) const { return Travel - Sign * HalfGauge * Turn; }
};

struct FDrive
{
    double Speed = 0., YawRate = 0., Accel = 0.;
    double LeftRun = 0., RightRun = 0.;

    static double Towards(double V, double Target, double Change)
    {
        return V + std::clamp(Target - V, -Change, Change);
    }

    FStep Advance(FInput Request, double Dt)
    {
        if (!std::isfinite(Dt) || Dt <= 0.) return {};
        const auto Axis = [](double V)
        {
            if (!std::isfinite(V) || std::abs(V) < .042) return 0.;
            return std::clamp(V, -1., 1.);
        };
        const double Gas = Request.Brake ? 0. : Axis(Request.Drive);
        const double Hand = Request.Brake ? 0. : Axis(Request.Steer);
        const double Was = Speed, Spin = YawRate;
        const double Pace = std::min(1., std::abs(Speed) / Top);
        const double Desired = (Gas > 0. ? Top : Reverse) * Gas * (1. - .24 * std::abs(Hand));
        const bool Opposes = Gas * Speed < 0.;
        const double Force = Request.Brake ? 1210. : Opposes ? 819. : Gas == 0. ? 252. :
            (Gas > 0. ? 457. : 324.) * (1. - Pace * .47);
        Speed = Towards(Speed, Opposes ? 0. : Desired, Force * Dt);
        const double Limit = (.975 - .575 * Pace) * (1. + .04 * std::abs(Gas));
        YawRate = Towards(YawRate, Hand * Limit, Dt * (Hand == 0. ? 4.8 : 2.65));
        const double Change = (Speed - Was) / Dt;
        Accel += (Change - Accel) * (1. - std::exp(-Dt * 7.5));
        return {.5 * (Was + Speed) * Dt, .5 * (Spin + YawRate) * Dt};
    }

    // The automatic alignment must keep turning below the joystick dead
    // zone. Otherwise the last half degree can swallow a held forward key.
    FStep LeaveStand(double RemainingDegrees, double Dt, bool& Aligning)
    {
        if (!std::isfinite(RemainingDegrees) || !std::isfinite(Dt) || Dt<=0.) return {};
        const double Angle = RemainingDegrees*Pi/180.;
        const double Demand = std::copysign(std::clamp(std::abs(RemainingDegrees)/14.,.12,1.),
            RemainingDegrees);
        FStep Step = Advance({0.,Demand,false},Dt);
        if (std::abs(RemainingDegrees)<=.05 || std::abs(Step.Turn)>=std::abs(Angle))
        {
            Step.Turn = Angle;
            Block(false,true);
            Aligning = false;
        }
        return Step;
    }

    void Accept(FStep Motion)
    {
        LeftRun += Motion.Side(-1);
        RightRun += Motion.Side(1);
    }
    void Block(bool Translation, bool Rotation)
    {
        if (Translation) { Speed = 0.; Accel = 0.; }
        if (Rotation) YawRate = 0.;
    }
};

struct FShoe
{
    double X, Z, TX, TZ;
};

// Lower run, inclined lip, sprocket, upper return. Mirror around the
// centre of each run for the rear half. Both joins preserve the tangent.
inline constexpr double Radius = 40.;
inline constexpr double FirstAngle = -1.24;
inline constexpr double Toe = 216.;
inline constexpr double Upper = 251.;
inline constexpr double Arc = Radius * (Pi * .5 - FirstAngle);

inline double LipX() { return Upper + Radius * std::cos(FirstAngle); }
inline double LipZ() { return 49. + Radius * std::sin(FirstAngle); }
inline double Lip() { return std::hypot(LipX() - Toe, LipZ() - 4.); }
inline double HalfLoop() { return Toe + Lip() + Arc + Upper; }
inline double Loop() { return 2. * HalfLoop(); }
inline double Pitch() { return Loop() / Shoes; }

inline FShoe At(double S)
{
    const double Length = Loop();
    S = std::fmod(S, Length);
    if (S < 0.) S += Length;
    const bool Back = S > Length * .5;
    if (Back) S = Length - S;
    FShoe P{};
    if (S <= Toe) P = {S, 4., 1., 0.};
    else if (S < Toe + Lip())
    {
        const double X = (LipX() - Toe) / Lip(), Z = (LipZ() - 4.) / Lip();
        P = {Toe + (S - Toe)*X, 4. + (S - Toe)*Z, X, Z};
    }
    else if (S < Toe + Lip() + Arc)
    {
        const double Angle = FirstAngle + (S - Toe - Lip()) / Radius;
        const double X = std::cos(Angle), Z = std::sin(Angle);
        P = {Upper + Radius*X, 49. + Radius*Z, -Z, X};
    }
    else P = {Length * .5 - S, 89., -1., 0.};
    if (Back) { P.X = -P.X; P.TZ = -P.TZ; }
    return P;
}
}
