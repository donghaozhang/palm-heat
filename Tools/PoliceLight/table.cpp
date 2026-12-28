// The numbers of the police light by themselves: a table from the distance of the nearest wall to strength, lux and reach, and what must hold for all of them.
//   clang++ -std=c++20 -O1 Tools/PoliceLight/table.cpp -o table && ./table
#include "../../Source/GulfPrototype/PalmPoliceLocal.h"

#include <cstdio>

using namespace PalmPoliceLocal;

int main()
{
    int Wrong = 0;
    const auto Must = [&Wrong](bool bHolds, const char* What, double At) { if (!bHolds) { ++Wrong; std::printf("WRONG %s at %.2f\n", What, At); } };
    const auto Before = [](double Away) { return 7. * Share(Away, 26., 7.); };

    std::printf("wall_m  strength  lux_before  lux_now  blue_now  | no shadows: reach_m  lux_on_wall  40cm_behind\n");
    for (const double Wall : { .5, 1., 1.5, 2., 3., 4., 5., 6., 8., 10., 12., 15., 18. })
    {
        const double R = std::min(Reach(Wall), NearFar), S = Strength(Wall) * NearShare;
        std::printf("%6.1f  %8.2f  %10.2f  %7.2f  %8.2f  | %19.2f  %11.2f  %11.2f\n", Wall, Strength(Wall), Before(Wall), OnWall(Wall), OnWall(Wall) * 1.15, R, S * Share(Wall, R, NearFalls), S * Share(Wall + .4, R, NearFalls));
    }
    double Most = 0., MostAt = 0., S0 = 0., R0 = 0.;
    for (double Wall = 0.; Wall <= 40.; Wall += .01)
    {
        const double S = Strength(Wall), R = Reach(Wall), On = OnWall(Wall);
        Must(S >= S0 - 1e-12 && S <= Full, "strength grows with the distance and has a limit", Wall);
        Must(R >= R0 - 1e-12 && R <= Far && (R > Wall || R == Far), "reach grows with the distance, gets to the wall and has a limit", Wall);
        Must(On <= Before(Wall) + 1e-9, "nowhere brighter than before", Wall);
        Must(Share(Wall + .4, std::min(R, NearFar), NearFalls) <= 0. || R == Far, "nothing forty centimetres behind the wall", Wall);
        S0 = S;
        R0 = R;
        if (On > Most) { Most = On; MostAt = Wall; }
        double Last = 1e9;
        for (double Away = 0.; Away <= R; Away += R / 50.)
        {
            const double L = S * Share(Away, R, Falls(R));
            Must(L <= Last + 1e-12 && L <= Full, "falls off", Wall);
            Last = L;
        }
    }
    std::printf("most on any wall: %.2f lux (blue %.2f) at %.2f m; before 7.00 (blue 8.05) at 0 m\n", Most, Most * 1.15, MostAt);

    // Free ways round the car, in metres, from straight ahead and to the right.
    const struct { const char* Name; double Free[Ways]; } Streets[] = {
        { "wall 1.5 m on the right", { 40, 40, 1.7, 1.5, 1.7, 40, 40, 40, 14, 12, 14, 40 } },
        { "alley, 5 and 2.5 m", { 40, 10, 5.8, 5., 5.8, 10, 40, 5., 2.9, 2.5, 2.9, 5. } },
        { "open on all sides", { 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40, 40 } },
        { "yard, 3 m all round", { 3, 3.4, 3.4, 3, 3.4, 3.4, 3, 3.4, 3.4, 3, 3.4, 3.4 } } };
    for (const auto& Street : Streets)
    {
        const FFan F = Open(Street.Free, 0.);
        std::printf("%-24s open side: yaw %3.0f half %2.0f reach %.1f m\n", Street.Name, F.Yaw, F.Half, F.Reach);
        for (int I = 0; I < Ways; ++I)
            if (std::abs(std::remainder(I * 360. / Ways - F.Yaw, 360.)) <= F.Half) Must(F.Reach <= Reach(Street.Free[I]) + 1e-9, "no wall nearer than the reach inside the cone", I * 360. / Ways);
    }

    // What paint seen face on mirrors of the lamp that is there for it alone; a white wall in seven lux has 1.8 of them.
    double Glint = 0., GlintAt = 0.;
    for (double Away = .5; Away <= PaintFar; Away += .05) if (const double G = OnPaint(Away); G > Glint) { Glint = G; GlintAt = Away; }
    std::printf("glint on paint: at the most %.1f cd/m2, at %.1f m\n", Glint, GlintAt);
    Must(Glint < 6., "the glint is no white spark", GlintAt);

    if (Wrong) std::printf("%d WRONG\n", Wrong);
    else std::printf("all hold\n");
    return Wrong != 0;
}
