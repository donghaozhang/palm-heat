// clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/track_berth.cpp -o "$TMPDIR/ph-berth"
// A taxi on the avenue: it had just overtaken, was still over the centre line and came at the crawler on its way back into the lane.
// X is counted from the middle of its lane, Y along the street.
// A plain copy of the road model for the streets' drivers and of the wheel and the foot they get from PalmTraffic.cpp, with FPalmTrackBerth deciding.
#include "PalmTrackBerth.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace
{
constexpr double Pi = 3.141592653589793, Line = 0., Parked = 101.5, L = 227.4, W = 89.45;       // the lane, the room beside it, half the taxi
constexpr double TankL = 307., TankW = 166., TankYaw = 91.05 * Pi / 180.;
double Towards(double V, double To, double By) { return V + std::clamp(To - V, -By, By); }

struct FTaxi
{
    double X = 0., Y = 0., H = -Pi / 2., Vx = 0., Vy = 0., Yaw = 0., Wheel = 0., Power = 0.;
    double Speed() const { return Vx * std::cos(H) + Vy * std::sin(H); }
    void Step(double Dt, double Pedal, double Steer)
    {
        const double Fa = 132.77, Ra = 125.45, Base = Fa + Ra, Fw = Ra / Base, Rw = 1. - Fw, Grip = 900.;
        const double Fx = std::cos(H), Fy = std::sin(H), U = Vx * Fx + Vy * Fy, V = -Vx * Fy + Vy * Fx, S = std::abs(U);
        Wheel = Towards(Wheel, Steer * (34. - 26. * std::min(1., S / 2800.)) * Pi / 180., 95. * Pi / 180. * Dt);
        const bool Against = Pedal * U < -5.;
        const double Wants = Against ? 0. : Pedal;
        Power = Towards(Power, Wants, Dt * (std::abs(Wants) > std::abs(Power) ? 4.2 : 9.));
        const double Top = Power >= 0. ? 2650. : 580., Drive = Power * std::clamp(1. - S * S / (Top * Top), 0., 1.) * 435.;
        const double Drag = std::copysign(std::min(S / Dt, 30. + .000042 * S * S + (Against ? 920. * std::abs(Pedal) : 0.)), -U);
        const double Sn = std::sin(Wheel), Cs = std::cos(Wheel);
        const double Front = std::clamp(-((V + Yaw * Fa) * Cs - U * Sn) * 11. * Fw, -Grip * Fw, Grip * Fw), Rear = std::clamp(-(V - Yaw * Ra) * 12. * Rw, -Grip * Rw, Grip * Rw);
        const double Along = Drive + Drag - Front * Sn, Across = Front * Cs + Rear;
        Vx += (Fx * Along - Fy * Across) * Dt; Vy += (Fy * Along + Fx * Across) * Dt;
        Yaw += ((Fa * Front * Cs - Ra * Rear) / (.27 * Base * Base) - .55 * Yaw) * Dt;
        X += Vx * Dt; Y += Vy * Dt; H += Yaw * Dt;
    }
};

// The crawler: as it was logged, up to where it was stopped.
void Tank(double T, double& X, double& Y, double& V)
{
    static const double P[][3] = {{28.17, -188.2, -2524.4}, {28.57, -188.6, -2499.5}, {28.97, -190.3, -2406.5}, {29.37, -193.2, -2249.2}, {29.77, -197.2, -2031.8}, {30.17, -202.2, -1758.5},
        {30.57, -208.2, -1432.9}, {30.97, -215.1, -1058.6}, {31.37, -222.8, -639.}, {31.77, -231.2, -177.}, {32., -235.93, 78.}};
    X = P[0][1]; Y = P[0][2]; V = 0.;
    if (T <= P[0][0]) return;
    for (int I = 0; I < 10; ++I)
        if (T <= P[I + 1][0])
        {
            const double K = (T - P[I][0]) / (P[I + 1][0] - P[I][0]);
            X = P[I][1] + (P[I + 1][1] - P[I][1]) * K; Y = P[I][2] + (P[I + 1][2] - P[I][2]) * K; V = (P[I + 1][2] - P[I][2]) / (P[I + 1][0] - P[I][0]);
            return;
        }
    V = 1230.; Y = P[10][2] + V * (T - 32.); X = P[10][1] - .0183 * V * (T - 32.);
}

// Room between the two bodies; negative: they are in each other.
double Apart(const FTaxi& C, double X, double Y)
{
    double Most = -1.e9;
    for (const double A : {C.H, C.H + Pi / 2., TankYaw, TankYaw + Pi / 2.})
    {
        const auto Half = [A](double H, double Long, double Wide) { return Long * std::abs(std::cos(H - A)) + Wide * std::abs(std::sin(H - A)); };
        Most = std::max(Most, std::abs((C.X - X) * std::cos(A) + (C.Y - Y) * std::sin(A)) - Half(C.H, L, W) - Half(TankYaw, TankL, TankW));
    }
    return Most;
}

struct FEnd { double Least = 1.e9, When = 0., Right = 0., X = 0., Y = 0., Askew = 0., Speed = 0.; };     // the last four: at 32.00
// A red light: where the middle of the taxi is with its nose at the line. Knows: it reckons with that, and rolls on over the line as far as it takes.
double Stop = -1.e9, Over = 0.;
bool Knows = true;
FEnd Run(bool Berths, double Y0, double Back)
{
    FTaxi C;
    C.X = Line - 229.; C.Y = Y0; C.Vy = -1300.;
    FEnd Out;
    double Aside = 229., Throttle = 0., Shy = 0., Pace = 1.e6, Till = -1., Look = 27.5;
    for (double T = 27.5; T < 33.5; T += 1. / 30.)
    {
        double X, Y, V;
        Tank(T, X, Y, V);
        const double Speed = C.Speed(), Beside = Line - C.X, Edge = Line - X - TankW - 314. * .0183, Ahead = C.Y - Y - 314. - L;
        const double Comes = Berths && T >= 28.4 ? std::min(1230., V + 225.) : V, Meets = Ahead / std::max(1., Speed + Comes);
        if (T >= Look)
        {
            Look = T + .1;
            if (Comes > (Berths ? 150. : 250.) && Meets <= 5. && (Ahead > 0. || T < Till) && C.Y - Y + 314. > -L && Edge < W + 20.)
            {
                Shy = std::min(Parked, std::clamp(W + 80. - Edge, 60., 260.)); Till = T + .5;
                if (Berths)
                {
                    Shy = FPalmTrackBerth::Berth(Edge, Shy, W);
                    assert(FPalmTrackBerth::Fits(Edge, Shy, W));
                    Pace = FPalmTrackBerth::Pace(Ahead, Comes, Beside + Shy, Edge - FPalmTrackBerth::Flank(Beside, -std::sin(C.H), std::cos(C.H), L, W));
                }
                else Pace = Edge - Beside - W > 20. ? 560. : Meets < 1. ? 0. : 500.;       // as it was
            }
        }
        const bool Goes = T < Till;
        const double ToLine = C.Y - Stop, Clear = Edge - FPalmTrackBerth::Flank(Beside, -std::sin(C.H), std::cos(C.H), L, W);
        const double Room = ToLine + (Goes && Berths && Knows ? FPalmTrackBerth::Past(Clear, ToLine) : 0.), Seen = Knows ? Room : 1.e9;
        Aside = Towards(Aside, T < Back ? 229. : Goes ? -Shy : 0., (!Goes ? 120. : Berths ? FPalmTrackBerth::Rate(Speed, -Shy - Aside, Seen) : std::clamp(Shy * 2., 160., 420.)) / 30.);
        const double Aim = !Goes ? 700. : Berths ? FPalmTrackBerth::Aim(Speed, Seen) : std::clamp(Speed * .5 + 200., 380., 700.);
        const double Turn = std::remainder(std::atan2(-Aim, Line - Aside - C.X) - C.H, 2. * Pi) * 180. / Pi, Light = Room < 30. ? 0. : Room < 160. ? std::min(std::sqrt(500. * (Room - 20.)), 45. + (Room - 20.) * 1.35) : std::sqrt(500. * (Room - 20.));
        const double Target = std::min({Goes ? Pace : 1.e6, 1295., Light});
        const double Wants = std::clamp((Target - Speed) / 180., -1., .95);
        Throttle = Target <= 0. && Speed < 8. ? 0. : Wants > -.6 ? Towards(Throttle, Wants, 3.4 / 30.) : Wants;
        for (int I = 0; I < 4; ++I) C.Step(1. / 120., Throttle, std::clamp(Turn / 35., -1., 1.));
        if (T < 32.001) { Out.X = C.X; Out.Y = C.Y; Out.Askew = C.H * 180. / Pi + 90.; Out.Speed = C.Speed(); }
        const double Gap = Apart(C, X, Y);
        if (Gap > 0.) Over = std::max(Over, Stop - C.Y);
        if (Out.Least > 0. && Gap <= 0.) Out.When = T;
        Out.Least = std::min(Out.Least, Gap);
        Out.Right = std::max(Out.Right, C.X + W * -std::sin(C.H) + L * std::abs(std::cos(C.H)));
    }
    return Out;
}
}

int main()
{
    using F = FPalmTrackBerth;
    assert(F::Flank(0., 1., 0., 227., 89.) == 89.);
    assert(F::Flank(-10., std::cos(.3), std::sin(.3), 227., 89.) > 140.);        // the middle is over the line, the tail is not
    assert(F::Flank(0., 1., .2, 227., 89.) == F::Flank(0., 1., -.2, 227., 89.));
    assert(F::Fits(65., 90., 89.) && !F::Fits(-60., 90., 89.));
    assert(F::Pace(700., 1230., 40., 60.) == 560.);                              // by: at a town's pace
    for (double Ahead = 0.; Ahead < 8000.; Ahead += 50.) assert(F::Pace(Ahead, 1230., 200., -40.) >= 520.);     // no stop with the tail still out
    // Logged: the taxi stands at (46,262), 12.6 degrees askew, when the crawler's bow is at its tail.
    const FEnd Was = Run(false, 3350., 27.95);
    std::printf("as it was: stands at (%.0f,%.0f), %.1f degrees askew, %.0f cm/s, %.0f cm when the crawler is by\n", Was.X, Was.Y, Was.Askew, Was.Speed, Was.Least);
    assert(std::abs(Was.X - 46.) < 8. && std::abs(Was.Y - 262.) < 25. && std::abs(Was.Askew - 12.6) < 1.5 && Was.Speed < 5. && Was.Least < 12.);
    double Worst = 1.e9, Out = 0.;
    int Before = 0, All = 0;
    for (double Y0 = 3000.; Y0 <= 3901.; Y0 += 100.)
        for (double Back = 27.7; Back < 28.65; Back += .1)
        {
            const FEnd Now = Run(true, Y0, Back);
            Worst = std::min(Worst, Now.Least); Out = std::max(Out, Now.Right);
            Before += Run(false, Y0, Back).Least < 0.; ++All;
        }
    std::printf("%d like it: %d touched as it was; now %.0f cm to the crawler at the least, right side at %.0f of 214\n", All, Before, Worst, Out);
    assert(Before > All / 2 && Worst > 30. && Out < 214.);
    // The same at a red light, as it was logged another day: 1094 cm to the line were not enough to come over from the other side of the street.
    Stop = 1163.; Knows = false;
    const FEnd Stood = Run(true, 3207., 28.2);
    std::printf("at a red light, as it was: stands %.0f cm to the left, %.1f degrees askew, %.0f cm\n", Line - Stood.X, Stood.Askew, Stood.Least);
    assert(Line - Stood.X > 25. && Stood.Askew > 8. && Stood.Speed < 5. && Stood.Least < 0.);
    Knows = true; Worst = 1.e9; Out = 0.;
    for (double Longer = -250.; Longer <= 900.; Longer += 50.)
        for (double Back = 28.; Back < 28.9; Back += .15)
        {
            Stop = 1163. - Longer;
            const FEnd Now = Run(true, 3207., Back);
            Worst = std::min(Worst, Now.Least); Out = std::max(Out, Now.Right);
        }
    std::printf("now %.0f cm to the crawler at the least, right side at %.0f of 214, at the most %.0f cm over the line\n", Worst, Out, Over);
    assert(Worst > 30. && Out < 214. && Over < 600.);
    std::puts("The taxi has its tail in before the crawler is there");
}
