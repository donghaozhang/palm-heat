// How the light of a police bar is fitted to the street it stands in. Nothing but numbers, in metres, degrees and lux: Tools/PoliceLight/table.cpp runs through them without the engine.
#pragma once

#include <algorithm>
#include <cmath>

namespace PalmPoliceLocal
{
constexpr double Full = 7., NearMost = 3.6;                 // lux of a lamp: with no wall about, and with one right beside it
constexpr double WallFrom = 1., WallTo = 7.;                // metres from the lamp to the nearest wall, between which it goes from the one to the other
constexpr double Far = 18.;                                 // so far a lamp reaches at the most. It was 26, and beyond 17 there was a tenth of a lux
constexpr double Curve = 7. / (26. * 26.);                  // and yet the street near the car has the light it had
constexpr double NearFar = 7., NearFalls = .6;              // of the lamp for the side with the wall, where there are no shadows
constexpr double NearShare = .8, OpenShare = .5;            // what this one and the one for the open side have of the strength
constexpr double Paint = 1.6, PaintFar = 7.5, PaintFalls = 4., PaintBall = .14;     // of the lamp that only the paint of cars mirrors: lux, reach, fall-off and how big it is
constexpr int Ways = 12;                                    // round the car, thirty degrees from one to the next; the first is straight ahead

inline double Ease(double From, double To, double X)
{
    const double T = std::clamp((X - From) / (To - From), 0., 1.);
    return T * T * (3. - 2. * T);
}

/** What a lamp may have when the nearest wall is so far from it: the nearer, the less, or the red and the blue are both white there. */
inline double Strength(double Wall) { return NearMost + (Full - NearMost) * Ease(WallFrom, WallTo, Wall); }

/** How fast it falls off, for the engine's (1 - d²/R²)^n: a shorter reach, the same light near by. */
inline double Falls(double Reach) { return std::max(Curve * Reach * Reach, .6); }

/** What is left of it so far away. */
inline double Share(double Away, double Reach, double Falls) { return std::pow(std::max(1. - (Away / Reach) * (Away / Reach), 0.), Falls); }

/** Without shadows: it ends in the wall. With any less the wall itself would be dark, for a lamp has nothing left at the end of its reach. */
inline double Reach(double Free) { return std::min(Free * 1.03 + .2, Far); }

/** Lux on the nearest wall, straight across from a lamp that has shadows. */
inline double OnWall(double Wall) { return Strength(Wall) * Share(Wall, Far, Falls(Far)); }

/** How bright paint seen face on, which mirrors a twenty-fifth, shows the lamp that is there for it alone, in candelas per square metre. */
inline double OnPaint(double Away) { return .04 * Paint * Share(Away, PaintFar, PaintFalls) * Away * Away / (3.14159265358979 * PaintBall * PaintBall); }

/** Where a lamp without shadows may shine to: a cone with no wall in it nearer than its reach. */
struct FFan
{
    double Yaw = 0., Half = 0., Reach = 0., Worth = 0.;     // Half: from its middle to its edge
};

inline FFan Fan(const double (&Free)[Ways], int Way, double Half, double ToEye)
{
    constexpr double Step = 360. / Ways, Turn = 3.14159265358979 / 180.;
    FFan Out;
    Out.Yaw = Way * Step;
    Out.Half = Half;
    Out.Reach = Far;
    for (int I = 0; I < Ways; ++I)
    {
        const double Aside = std::abs(std::remainder(I * Step - Out.Yaw, 360.));
        if (Aside <= Half + Step * .55) Out.Reach = std::min(Out.Reach, Reach(Free[I]));
    }
    // The first way beyond its edge counts too, for the wall may begin between two of them. Wide and far, and rather to the side one sees.
    Out.Worth = (1. - std::cos(Half * Turn)) * std::pow(Out.Reach, 1.6) * (1. + .35 * std::cos((Out.Yaw - ToEye) * Turn));
    return Out;
}

/** The best of them. ToEye: the way to the camera, counted from straight ahead of the car as the ways are. */
inline FFan Open(const double (&Free)[Ways], double ToEye)
{
    FFan Best;
    for (int Way = 0; Way < Ways; ++Way)
        for (const double Half : { 40., 58., 76. })
            if (const FFan Each = Fan(Free, Way, Half, ToEye); Each.Worth > Best.Worth) Best = Each;
    return Best;
}
}
