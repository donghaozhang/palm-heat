#pragma once

// What a player does when a car in front of him will not move: he lets go, backs off a little and goes round it.
// Only for the "drive" step of a playtest. The time the step has for its place stays the same.
struct FPalmPlaytestBack
{
    static constexpr double Slow = 8.;          // km/h; pushing a car along the street goes at 3, a lighter one at up to 6.6
    static constexpr double Patience = 1.2;     // seconds
    static constexpr double Back = 1.0, Round = 2.2;
    static constexpr double Aside = 50.;        // degrees off the way to the place
    static constexpr double RoundPace = 32.;    // km/h
    static constexpr double Beside = 240.;      // cm: from then on he keeps so far beside the straight way, as one does past a row of cars

    double Since = -1., BackUntil = -1., RoundUntil = -1.;
    double Side = 1.;                           // -1: to his left first, where the middle of the road is
    int Times = 0;

    enum class EDo { Drive, Back, Round };

    double Shift() const { return Times ? Side * Beside : 0.; }      // to his right

    void Begin() { *this = FPalmPlaytestBack(); }

    /** Wants: he has his foot on the gas. True in bNew for the one frame in which he gives up pushing. */
    EDo Next(double Now, double Kmh, bool bWants, bool& bNew)
    {
        bNew = false;
        if (Now < BackUntil) return EDo::Back;
        if (Now < RoundUntil) return EDo::Round;
        if (!bWants || Kmh >= Slow) { Since = -1.; return EDo::Drive; }
        if (Since < 0.) Since = Now;
        if (Now - Since < Patience) return EDo::Drive;
        Since = -1.;
        Side = -Side;
        ++Times;
        BackUntil = Now + Back;
        RoundUntil = BackUntil + Round;
        bNew = true;
        return EDo::Back;
    }
};
