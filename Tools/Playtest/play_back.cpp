// The "drive" step of a playtest behind a car that will not move: it has to come round it in the time it always had.
//   clang++ -std=c++17 -Wall -Wextra -Werror -I Source/GulfPrototype Tools/Playtest/play_back.cpp -o /tmp/play_back && /tmp/play_back
// A flat model of the car (length of the wheelbase, grip, boxes that stop it), not the game's own: it tests the decision, not the tyres.
#include "PalmPlaytestBack.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double Pi = 3.14159265358979;
struct FBox { double X, Y, HalfAcross, HalfAlong; };            // the street goes along Y, the middle of the road is towards +X
struct FEnd { bool There; double After, Y; int Backs; };

double Turn(double A) { while (A > 180.) A -= 360.; while (A < -180.) A += 360.; return A; }

bool Hits(double X, double Y, double Yaw, const FBox& B)
{
    const double C = std::cos(Yaw * Pi / 180.), S = std::sin(Yaw * Pi / 180.);
    for (double A : {-230., -115., 0., 115., 230.})
        for (double R : {-92., 0., 92.})
            if (std::abs(X + C * A - S * R - B.X) < B.HalfAcross && std::abs(Y + S * A + C * R - B.Y) < B.HalfAlong) return true;
    return false;
}

FEnd Drive(double X, double Y, double ToX, double ToY, double Pace, const std::vector<FBox>& Cars, bool bBacks, double Limit = 12.)
{
    double Yaw = 90., V = 0., Now = 0.;                         // V: km/h, backwards below nought
    const double FromX = X, FromY = Y, Dt = 1. / 30.;
    FPalmPlaytestBack Jam;
    for (; Now < Limit; Now += Dt)
    {
        const double LX = ToX - X, LY = ToY - Y;
        if (std::hypot(LX, LY) < 450. || LX * (ToX - FromX) + LY * (ToY - FromY) <= 0.) return {true, Now, Y, Jam.Times};
        bool bNew = false;
        const auto Do = bBacks ? Jam.Next(Now, std::abs(V), Now > .5, bNew) : FPalmPlaytestBack::EDo::Drive;
        double Wheel, Gas;
        if (Do == FPalmPlaytestBack::EDo::Back) { Wheel = -.6 * Jam.Side; Gas = -1.; }
        else
        {
            const bool bRound = Do == FPalmPlaytestBack::EDo::Round;
            const double Long = std::hypot(ToX - FromX, ToY - FromY);
            const double PX = LX - (ToY - FromY) / Long * Jam.Shift(), PY = LY + (ToX - FromX) / Long * Jam.Shift();
            const double Off = Turn(std::atan2(PY, PX) * 180. / Pi + (bRound ? Jam.Side * FPalmPlaytestBack::Aside : 0.) - Yaw);
            const double Most = bRound ? std::min(Pace, FPalmPlaytestBack::RoundPace) : Pace;
            const double Want = Most * (1. - .5 * std::clamp((std::abs(Off) - 12.) / 48., 0., 1.));
            Wheel = std::clamp(Off / 20., -1., 1.);
            Gas = V < Want ? std::clamp((Want - V) / 10., .15, 1.) : V > Want + 8. ? -std::clamp((V - Want) / 25., .2, 1.) : 0.;
        }
        V += Gas * (V * Gas < 0. ? 28. : 20.) * Dt;                // 100 km/h in five seconds, as the sports car has it; the brake is stronger
        V = std::max(V, -25.);
        const double Cms = V / .036, Steer = Wheel * 32. / (1. + std::abs(V) / 45.);
        const double NewYaw = Turn(Yaw + Cms / 265. * std::tan(Steer * Pi / 180.) * 180. / Pi * Dt);
        const double NX = X + Cms * std::cos(NewYaw * Pi / 180.) * Dt, NY = Y + Cms * std::sin(NewYaw * Pi / 180.) * Dt;
        if (std::any_of(Cars.begin(), Cars.end(), [&](const FBox& B) { return Hits(NX, NY, NewYaw, B); })) V = 0.;
        else { X = NX; Y = NY; Yaw = NewYaw; }
    }
    return {false, Now, Y, Jam.Times};
}
}

int main()
{
    // A free road: nothing changes, to the last frame.
    const FEnd Old = Drive(-79., 7750., -70., 13200., 96., {}, false), New = Drive(-79., 7750., -70., 13200., 96., {}, true);
    assert(Old.There && New.There && Old.After == New.After && Old.Y == New.Y && New.Backs == 0);

    // A row of cars that stand in his lane, his nose against the last of them.
    std::vector<FBox> Row;
    for (int I = 0; I < 5; ++I) Row.push_back({-70., 8245. + 490. * I, 98., 240.});
    const FEnd Stuck = Drive(-79., 7750., -70., 13200., 96., Row, false), Round = Drive(-79., 7750., -70., 13200., 96., Row, true);
    std::printf("row of five: before %s at y=%.0f, now %s after %.2f s, backs %d\n", Stuck.There ? "there" : "late", Stuck.Y, Round.There ? "there" : "late", Round.After, Round.Backs);
    assert(!Stuck.There && Round.There && Round.Backs >= 1);

    // The whole street shut: it stays late. Backing off must not turn a road without a way into a pass.
    const std::vector<FBox> Wall = {{0., 8245., 2000., 240.}};
    const FEnd Shut = Drive(-79., 7750., -70., 13200., 96., Wall, true);
    std::printf("street shut: %s, backs %d\n", Shut.There ? "there" : "late", Shut.Backs);
    assert(!Shut.There && Shut.Backs >= 2);

    // Slow for a moment only, or not on the gas: no backing.
    FPalmPlaytestBack Jam;
    bool bNew = false;
    for (double T = 0.; T < 1.; T += .03) assert(Jam.Next(T, 3., true, bNew) == FPalmPlaytestBack::EDo::Drive);
    assert(Jam.Next(1.02, 9., true, bNew) == FPalmPlaytestBack::EDo::Drive && Jam.Since < 0.);
    for (double T = 2.; T < 9.; T += .03) assert(Jam.Next(T, 0., false, bNew) == FPalmPlaytestBack::EDo::Drive);
    std::puts("Playtest driver goes round what will not move, in the same time; a shut street stays late");
}
