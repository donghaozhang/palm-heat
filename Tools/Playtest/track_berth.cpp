// clang++ -std=c++20 -I Source/GulfPrototype Tools/Playtest/track_berth.cpp -o "$TMPDIR/ph-berth"
// A taxi on the avenue: it had just overtaken, was still over the centre line and came at the crawler on its way back into the lane.
// X is counted from the middle of its lane, Y along the street.
// A plain copy of the road model for the streets' drivers and of the wheel and the foot they get from PalmTraffic.cpp, with FPalmTrackBerth deciding.
#include "PalmTrackBerth.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstdlib>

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
double Apart(const FTaxi& C, double X, double Y, double Yaw = TankYaw, double Long = TankL, double Wide = TankW)
{
    double Most = -1.e9;
    for (const double A : {C.H, C.H + Pi / 2., Yaw, Yaw + Pi / 2.})
    {
        const auto Half = [A](double H, double Along, double Across) { return Along * std::abs(std::cos(H - A)) + Across * std::abs(std::sin(H - A)); };
        Most = std::max(Most, std::abs((C.X - X) * std::cos(A) + (C.Y - Y) * std::sin(A)) - Half(C.H, L, W) - Half(Yaw, Long, Wide));
    }
    return Most;
}

struct FEnd { double Least = 1.e9, When = 0., Right = 0., X = 0., Y = 0., Askew = 0., Speed = 0., Hits = 0., Corner = -1.e9; };     // X to Speed: at 32.00. Hits: his speed when they touch. Corner: so far beyond the kerb of the street after the crossing
// A red light: where the middle of the taxi is with its nose at the line. Knows: it reckons with that, and rolls on over the line as far as it takes.
double Stop = -1.e9, Over = 0.;
bool Knows = true;
// Somebody parked at the kerb: where his near end is. Strip: who goes over looks at the strip he goes over, and not only at the one before his nose.
double Kerb = -1.e9;
bool Strip = true;
// The crawler so many cm farther over to his side than it was logged, up to where it fills his lane; where he starts beside his line, how fast, and till when all this is watched.
// First: it is before him from so near on, for it has only just come over, or he round the corner. Stands: he knows when there is no room for both.
// Halts: its driver stops it there.
double In = 0., From = 229., Drives = 1300., Ends = 33.5, First = 1.e9, Halts = 1.e9;
bool Stands = true;
// A crossing, where nobody knows the kerb: where it begins for him, and the kerbs of the street before and after it. Both: he goes by the two of them.
double Mouth = -1.e9, KerbNear = 0., KerbFar = 0.;
bool Both = true;
constexpr double Depth = 3000.;
constexpr double ParkedL = 226., ParkedW = 100., ParkedX = Line + Parked + W + 25. + ParkedW;

// How far before the taxi's nose P is in the strip its body covers with the wheel as it stands, a copy of what the drivers of the streets look at.
double Strikes(const FTaxi& C, double Px, double Py)
{
    const double Tx = Px - C.X, Ty = Py - C.Y, Fx = std::cos(C.H), Fy = std::sin(C.H), X = Tx * Fx + Ty * Fy + 125.45, Y = -Tx * Fy + Ty * Fx;
    const double Curve = std::tan(C.Wheel) / 258.22, NoseAt = 125.45 + L, Half = W + 8.;
    if (std::abs(Curve) < 2.e-5) return std::abs(Y) <= Half ? X - NoseAt : -1.e9;
    const double Radius = 1. / std::abs(Curve), Dy = Radius - (Curve > 0. ? Y : -Y), Rho2 = X * X + Dy * Dy, Inner = std::max(1., Radius - Half);
    if (Rho2 < Inner * Inner || Rho2 > (Radius + Half) * (Radius + Half) + NoseAt * NoseAt) return -1.e9;
    const double Edge = Rho2 <= Inner * Inner + NoseAt * NoseAt ? std::atan2(std::sqrt(std::max(0., Rho2 - Inner * Inner)), Inner) : std::atan2(NoseAt, std::sqrt(std::max(0., Rho2 - NoseAt * NoseAt)));
    return (std::atan2(X, Dy) - Edge) * std::sqrt(Rho2);
}
// What he drives for the one at the kerb.
double Behind(const FTaxi& C, bool Goes, double Shy)
{
    if (Kerb < -1.e8) return 1.e9;
    const double Tx = ParkedX - C.X, Ty = Kerb - ParkedL - C.Y, Fx = std::cos(C.H), Fy = std::sin(C.H), On = Tx * Fx + Ty * Fy, Side = std::abs(-Tx * Fy + Ty * Fx);
    const double Same = std::abs(Fy), Askew = std::abs(Fx), Wide = ParkedW * Same + ParkedL * Askew, Deep = ParkedL * Same + ParkedW * Askew;
    double Pace = 1.e9;
    if (On > 0. && Side <= W + Wide + 15. && !(Goes && Strip && !FPalmTrackBerth::Crosses(Line - ParkedX - ParkedW, Line - ParkedX + ParkedW, Line - C.X, Shy, W)))
        Pace = std::sqrt(528. * std::max(0., On - L - Deep - 250.));
    for (int I = 0; I <= 10; ++I)
        for (const double Gap : {Strikes(C, ParkedX - ParkedW, Kerb - ParkedL * I * .2), Strikes(C, ParkedX - ParkedW + ParkedW * I * .2, Kerb)})
            if (Gap >= -60. && Gap <= 352.) Pace = 0.;
    return Pace;
}
// And what he drives for the crawler itself, if it is before his nose and not beside where he goes: as for anything that stands there.
double Behind(const FTaxi& C, double X, double Y, bool Goes, double Shy)
{
    const double Tx = X - C.X, Ty = Y - C.Y, Fx = std::cos(C.H), Fy = std::sin(C.H), On = Tx * Fx + Ty * Fy, Side = std::abs(-Tx * Fy + Ty * Fx);
    const double Same = std::abs(Fy), Askew = std::abs(Fx), Wide = TankW * Same + TankL * Askew, Deep = TankL * Same + TankW * Askew;
    double Pace = 1.e9;
    if (On > 0. && On < 5000. && Side <= W + Wide + 15. && !(Goes && Strip && !FPalmTrackBerth::Crosses(Line - X - TankW, Line - X + TankW, Line - C.X, Shy, W)))
        Pace = std::max(150., std::sqrt(528. * std::max(0., On - L - Deep - 195.)));
    for (int I = -10; I <= 10; ++I)
    {
        const double Gap = Strikes(C, X + TankW * I * .1, Y + TankL);
        if (Gap >= -60. && Gap <= 352.) Pace = 0.;
    }
    return Pace;
}
// How far to the right there is street where he is. Had: what he kept to a moment ago.
double Free(double Y, double Had)
{
    if (Mouth < -1.e8) return Parked;
    if (Y > Mouth) return FPalmTrackBerth::Room(KerbNear, W);
    if (Y < Mouth - Depth) return FPalmTrackBerth::Room(KerbFar, W);
    return Both ? FPalmTrackBerth::Room(KerbNear, KerbFar, W, Had) : Had;
}
FEnd Run(bool Berths, double Y0, double Back)
{
    FTaxi C;
    C.X = Line - From; C.Y = Y0; C.Vy = -Drives;
    FEnd Out;
    double Aside = From, Throttle = 0., Shy = 0., Pace = 1.e6, Till = -1., Look = 27.5;
    bool Was = false;           // there was no room for both a moment ago
    bool Goes2 = false;         // he is going over, and there is room: then he goes through with it, also if the crawler stops
    for (double T = 27.5; T < Ends; T += 1. / 30.)
    {
        double X, Y, V;
        Tank(T, X, Y, V);
        X += In;
        const bool Halted = Y >= Halts;
        if (Halted) { X += .0183 * (Y - Halts); Y = Halts; V = 0.; }
        const double Speed = C.Speed(), Beside = Line - C.X, Edge = Line - X - TankW - 314. * .0183, Ahead = C.Y - Y - 314. - L;
        const double Comes = Halted ? 0. : Berths && T >= 28.4 ? std::min(1230., V + 225.) : V, Meets = Ahead / std::max(1., Speed + Comes);
        if (T >= Look)
        {
            Look = T + .1;
            const bool Keeps = Halted && Goes2 && T < Till;
            Goes2 = false;
            if ((Keeps || (Comes > (Berths ? 150. : 250.) && Meets <= 5.)) && Ahead < First && (Ahead > 0. || T < Till) && C.Y - Y + 314. > -L && Edge < W + 20.)
            {
                Shy = std::min(Free(C.Y, T < Till ? std::max(60., Shy) : 60.), std::clamp(W + 80. - Edge, 60., 260.)); Till = T + .5;
                if (Berths)
                {
                    Shy = FPalmTrackBerth::Berth(Edge, Shy, W);
                    const double Has = Edge - FPalmTrackBerth::Flank(Beside, -std::sin(C.H), std::cos(C.H), L, W);
                    assert(In > 0. || FPalmTrackBerth::Fits(Edge, Shy, W));
                    Pace = FPalmTrackBerth::Fits(Edge, Shy, W) || FPalmTrackBerth::GoesIn(Has, Beside, Shy, true) ? FPalmTrackBerth::Pace(Ahead, Comes, Beside + Shy, Has)
                        : Edge - Beside - W > 20. ? 560. : Meets < 1. ? 0. : 500.;
                    Goes2 = Pace > 0. && (FPalmTrackBerth::Fits(Edge, Shy, W) || FPalmTrackBerth::GoesIn(Has, Beside, Shy, true));
                    if (Comes < 150.) Pace = std::min(Pace, 560.);
                    if (Stands && (Was = FPalmTrackBerth::Full(Edge, Shy, W, -.0183 * V, std::max(0., Meets), Was))) { Pace = std::min(Pace, FPalmTrackBerth::Stands(Ahead, Comes)); Goes2 = false; }
                }
                else Pace = Edge - Beside - W > 20. ? 560. : Meets < 1. ? 0. : 500.;       // as it was
            }
        }
        const bool Goes = T < Till;
        const double ToLine = C.Y - Stop, Clear = Edge - FPalmTrackBerth::Flank(Beside, -std::sin(C.H), std::cos(C.H), L, W);
        const double Room = ToLine + (Goes && Berths && Knows ? FPalmTrackBerth::Past(Clear, ToLine) : 0.), Seen = Knows ? Room : 1.e9;
        Aside = Towards(Aside, T < Back ? From : Goes ? -Shy : 0., (!Goes ? 120. : Berths ? FPalmTrackBerth::Rate(Speed, -Shy - Aside, Seen) : std::clamp(Shy * 2., 160., 420.)) / 30.);
        const double Aim = !Goes ? 700. : Berths ? FPalmTrackBerth::Aim(Speed, Seen) : std::clamp(Speed * .5 + 200., 380., 700.);
        const double Turn = std::remainder(std::atan2(-Aim, Line - Aside - C.X) - C.H, 2. * Pi) * 180. / Pi, Light = Room < 30. ? 0. : Room < 160. ? std::min(std::sqrt(500. * (Room - 20.)), 45. + (Room - 20.) * 1.35) : std::sqrt(500. * (Room - 20.));
        const double Target = std::min({Goes ? Pace : 1.e6, Drives - 5., Light, Behind(C, Goes && Berths, Shy), In > 0. && Ahead < First ? Behind(C, X, Y, Goes && Berths, Shy) : 1.e9});
        const double Wants = std::clamp((Target - Speed) / 180., -1., .95);
        Throttle = Target <= 0. && Speed < 8. ? 0. : Wants > -.6 ? Towards(Throttle, Wants, 3.4 / 30.) : Wants;
        for (int I = 0; I < 4; ++I) C.Step(1. / 120., Throttle, std::clamp(Turn / 35., -1., 1.));
        if (T < 32.001) { Out.X = C.X; Out.Y = C.Y; Out.Askew = C.H * 180. / Pi + 90.; Out.Speed = C.Speed(); }
        const double Gap = Apart(C, X, Y);
        if (Gap > 0.) Over = std::max(Over, Stop - C.Y);
        if (Out.Least > 0. && Gap <= 0.) { Out.When = T; Out.Hits = C.Speed(); }
        for (const double End : {L, -L})
            if (Gap > 0. && Mouth > -1.e8 && C.Y + End * std::sin(C.H) - W * std::cos(C.H) < Mouth - Depth) Out.Corner = std::max(Out.Corner, C.X + End * std::cos(C.H) - W * std::sin(C.H) - Line - KerbFar);
        Out.Least = std::min(Out.Least, Gap);
        Out.Right = std::max(Out.Right, C.X + W * -std::sin(C.H) + L * std::abs(std::cos(C.H)));
    }
    return Out;
}

// Out beside somebody he passes, who rolls or stands there, when the crawler sets off. Through: he gets by him and in, and does not slow down for it.
// At: where he is after so many seconds, for the log. Rub: the room he had to the one he passed.
struct FBy { double Least = 1.e9, Rub = 1.e9, When = 0., Hits = 0., X = 0., Y = 0., Speed = 0.; };
FBy Passing(bool Through, double Y0, double Speed0, double Fast, double MateY, double MateGoes, double At = 31.7)
{
    using F = FPalmTrackBerth;
    constexpr double MateX = 78., MateL = 240., MateW = 95.;
    FTaxi C;
    C.X = Line - 229.; C.Y = Y0; C.Vy = -Speed0;
    FBy Out;
    double Aside = 229., Throttle = 0., Shy = 0., Pace = 1.e6, Till = -1., Look = 0., Back = 1.e9;
    bool Is = false;            // nobody is beside him any more
    for (double T = 28.28; T < 34.; T += 1. / 30.)
    {
        double X, Y, V;
        Tank(T, X, Y, V);
        MateY -= MateGoes / 30.;
        const double Speed = C.Speed(), Beside = Line - C.X, Edge = Line - X - TankW - 314. * .0183, Ahead = C.Y - Y - 314. - L;
        const double Comes = std::min(1230., V + 225.), Meets = Ahead / std::max(1., Speed + Comes), To = C.Y - MateY + MateL;
        if (T >= Look)
        {
            Look = T + .1;
            const double Has = Edge - F::Flank(Beside, -std::sin(C.H), std::cos(C.H), L, W);
            const bool Sees = Meets <= 5. && (Ahead > 0. || T < Till) && C.Y - Y + 314. > -L && Edge < W + 20.;
            if (Back < 1.e8 && To < -L - 160.) Is = true;
            if (Back > 1.e8 && To < -L - (Through && Sees && Has < F::Least ? F::Tail(MateGoes) : 380.)) Back = T;
            if (Sees)
            {
                Till = T + .5; Shy = F::Berth(Edge, std::min(Parked, std::clamp(W + 80. - Edge, 60., 260.)), W);
                Pace = Is ? F::Fits(Edge, Shy, W) || F::GoesIn(Has, Beside, Shy, true) ? F::Pace(Ahead, Comes, Beside + Shy, Has) : 500.
                    : Through && F::GetsBy(To + L + F::Tail(MateGoes), MateGoes, .5 * (Speed + Fast), Ahead, Comes) ? Fast : Edge - Beside - W > 20. ? 560. : Meets < 1. ? 0. : 500.;
            }
        }
        const bool Goes = Is && T < Till;
        Aside = Towards(Aside, !Is ? 229. : Goes ? -Shy : 0., (Goes ? F::Rate(Speed) : 120.) / 30.);
        const double Aim = Goes ? F::Aim(Speed) : Is ? 700. : std::clamp(Speed * .7 + 200., 420., 700.);
        const double Turn = std::remainder(std::atan2(-Aim, Line - Aside - C.X) - C.H, 2. * Pi) * 180. / Pi;
        const double Target = std::min({T < Till ? Pace : 1.e6, Is ? 1000. : Fast, Behind(C, X, Y, Goes, Shy)}), Wants = std::clamp((Target - Speed) / 180., -1., .95);
        Throttle = Target <= 0. && Speed < 8. ? 0. : Wants > -.6 ? Towards(Throttle, Wants, 3.4 / 30.) : Wants;
        for (int I = 0; I < 4; ++I) C.Step(1. / 120., Throttle, std::clamp(Turn / 35., -1., 1.));
        if (T < At) { Out.X = C.X; Out.Y = C.Y; Out.Speed = C.Speed(); }
        const double Gap = Apart(C, X, Y);
        if (Out.Least > 0. && Gap <= 0.) { Out.When = T; Out.Hits = C.Speed(); }
        Out.Least = std::min(Out.Least, Gap);
        if (Out.Least > 0.) Out.Rub = std::min(Out.Rub, Apart(C, Line + MateX, MateY, -Pi / 2., MateL, MateW));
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
    // The same with somebody parked at the kerb and a green light, as it was logged a third time: with his nose turned to the kerb he took that one for the car
    // before him, and stood behind it with his tail out.
    Stop = -1.e9; Kerb = 722.; Strip = false;
    const FEnd Late = Run(true, 3220., 28.13), Soon = Run(true, 3242., 27.9);
    std::printf("behind the parked car, as it was: stands %.0f cm to the left at %.0f, and %.0f cm at %.0f; %.0f and %.0f cm to the crawler\n", Line - Late.X, Late.Y, Line - Soon.X, Soon.Y, Late.Least, Soon.Least);
    assert(Late.Speed < 5. && Soon.Speed < 5. && Late.Least < 0. && Soon.Least < 0.);
    Strip = true; Worst = 1.e9; Out = 0.; All = 0;
    for (Kerb = -600.; Kerb <= 2900.; Kerb += 50.)
        for (double Back = 27.7; Back < 28.65; Back += .1)
        {
            const FEnd Now = Run(true, 3220., Back);
            Worst = std::min(Worst, Now.Least); Out = std::max(Out, Now.Right); ++All;
        }
    std::printf("%d like it: now %.0f cm to the crawler at the least, right side at %.0f of 214\n", All, Worst, Out);
    assert(Worst > 30. && Out < 214.);
    // One that stands in the lane is still before him, and one that he is just coming round to is, too.
    assert(F::Crosses(-90., 90., 220., 91., W) && F::Crosses(-90., 90., 0., 91., W) && F::Crosses(-190., 10., 100., 91., W));
    assert(!F::Crosses(-405., -205., 220., 91., W) && !F::Crosses(-405., -205., -91., 91., W) && F::Crosses(-380., -180., -91., 91., W));
    // A crossing, and the street beyond it is narrower. The crawler is far over on his side and its driver stops it before the crossing: he kept as far to the right as he was
    // in the street before it, and took the corner with him.
    Kerb = -1.e9; From = 0.; Drives = 760.; Ends = 40.; KerbNear = 600.; KerbFar = 250.;
    double Corner[3] = {-1.e9, -1.e9, -1.e9};
    int Took[3] = {};
    All = 0;
    for (In = 150.; In <= 240.; In += 10.)
        for (Mouth = 5000.; Mouth <= 6250.; Mouth += 125., ++All)
            for (const int Now : {0, 1, 2})       // as it was; with both kerbs; and he stands as well where there is no room beyond
            {
                Halts = Mouth - Depth - 1300.;
                Both = Now > 0; Stands = Now > 1;
                const FEnd End = Run(true, 9000., 0.);
                Corner[Now] = std::max(Corner[Now], End.Corner); Took[Now] += End.Corner > 0.;
            }
    std::printf("%d crossings into a narrower street: %d took the corner with them, by up to %.0f cm; with both kerbs %d, and the nearest is %.0f cm from it\n", All, Took[0], Corner[0], Took[1], -Corner[1]);
    assert(Took[0] > All / 2 && Corner[0] > 50. && Took[1] == 0 && Took[2] == 0);
    Mouth = -1.e9; Halts = 1.e9;
    // It fills his lane, and there is no room for both however far he goes over. Seen from afar he always stood when it was there; one that had it before him from forty
    // metres or less on drove into it.
    // Where it is a matter of two hands' breadths (150) he goes on as he did, and nobody who got by is touched now.
    double Most[2] = {}, Sum[2] = {};
    int Drove[2] = {}, Fresh = 0;
    All = 0;
    for (In = 150.; In <= 300.; In += 30.)
        for (First = 1500.; First <= 8500.; First += 250.)
            for (double Y0 = 9000.; Y0 <= 9600.; Y0 += 200.)
            {
                double Least[2];
                for (const int Now : {0, 1})
                {
                    Stands = Now != 0;
                    const FEnd End = Run(true, Y0, 0.);
                    const double Hits = End.Least > 0. ? 0. : std::max(0., End.Hits);
                    Least[Now] = End.Least;
                    if (std::getenv("PH_BERTH_ALL")) std::printf("  in %.0f first %.0f from %.0f now %d: %.0f cm/s\n", In, First, Y0, Now, Hits);
                    if (In > 150.) { Most[Now] = std::max(Most[Now], Hits); Sum[Now] += Hits; Drove[Now] += Hits > 100.; }
                }
                All += In > 150.; Fresh += Least[0] > 0. && Least[1] <= 0.;
            }
    std::printf("%d with no room for both: %d drove into it, at up to %.0f cm/s and %.0f on the average; now %d, at the most %.0f and %.0f on the average; %d touched that got by before\n", All, Drove[0], Most[0], Sum[0] / All, Drove[1], Most[1], Sum[1] / All, Fresh);
    assert(Drove[0] > All / 4 && Drove[1] == 0 && Sum[1] < .2 * Sum[0] && Fresh == 0);
    // Where there is room for both, or will be when they meet, that rule holds nobody up.
    assert(!F::Full(16., 91., W, -5., 3., false) && !F::Full(-28., 100., W, 0., 1., false) && F::Full(-28., 100., W, 0., 1., true) && !F::Full(-28., 100., W, -23., 1., true) && F::Full(-160., 100., W, 0., 5., false));
    assert(F::Room(500., 500., W, 60.) > 260. && F::Room(600., 250., W, 260.) < 125. && F::Room(0., 250., W, 260.) < 125. && F::Room(600., 0., W, 91.) == 91. && F::Room(0., 0., W, 91.) == 91.);
    // Logged: abreast of one that stood at the kerb, 44 m before the crawler as that set off, he slowed down to 18 km/h, came in a second and a half later and met it with half of
    // him still out: (-229,1503) and 487 cm/s at 29.8 s, (-202,950) at 30.8 s, and they touched at 31.73 s.
    const FBy Slows = Passing(false, 2451., 1082., 1300., 2354., 0., 29.8), Comes = Passing(false, 2451., 1082., 1300., 2354., 0., 30.8), By = Passing(true, 2451., 1082., 1300., 2354., 0.);
    std::printf("beside one that stands, as it was: (%.0f,%.0f) %.0f cm/s, (%.0f,%.0f), touches at %.2f s; now %.0f cm to the crawler and %.0f to the one he passed\n", Slows.X, Slows.Y, Slows.Speed, Comes.X, Comes.Y, Slows.When, By.Least, By.Rub);
    assert(std::abs(Slows.Y - 1503.) < 40. && std::abs(Slows.Speed - 487.) < 30. && std::abs(Comes.X + 202.) < 15. && std::abs(Comes.Y - 950.) < 40. && std::abs(Slows.When - 31.73) < .15 && Slows.Least <= 0.);
    assert(By.Least > 30. && By.Rub > 60.);
    // And wherever the two of them are, whatever they do then: the one he passes stands or rolls, he has hardly begun or is nearly by, near the crawler or far from it.
    int Hit[2] = {}, New = 0, Rubs = 0, Rub = 0;
    double Hard[2] = {};
    All = 0;
    for (double Goes = 0.; Goes <= 700.; Goes += 100.)
        for (double On = -500.; On <= 700.; On += 100.)
            for (double Speed = 700.; Speed <= 1300.; Speed += 200.)
                for (double Y0 = 1200.; Y0 <= 4800.; Y0 += 300.)
                {
                    FBy End[2];
                    for (const int Is : {0, 1}) { End[Is] = Passing(Is != 0, Y0, Speed, 1300., Y0 + On, Goes); Hit[Is] += End[Is].Least <= 0.; Hard[Is] += End[Is].Least <= 0. ? std::max(0., End[Is].Hits) : 0.; }
                    ++All; New += End[0].Least > 0. && End[1].Least <= 0.;
                    Rub += End[1].Rub <= 0.; Rubs += End[1].Rub <= 0. && End[0].Rub > 0. && End[0].Least > 0.;
                }
    std::printf("%d ways to be out there: %d met it, now %d; the speed they had then adds up to %.2f of what it was; %d got by before and do not now; %d touch the one they pass instead, %d of them had touched nobody\n", All, Hit[0], Hit[1], Hard[1] / Hard[0], New, Rub, Rubs);
    assert(Hit[1] < .55 * Hit[0] && Hard[1] < .5 * Hard[0] && New == 0 && Rubs == 0 && Rub < 10);
    std::puts("The taxi has its tail in before the crawler is there");
}
