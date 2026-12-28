// Tries the geometry of UPalmFacadeTrim without the engine, on a wall made up here: are its openings found, and do the mouldings lie where they should?
// From the folder of the project: clang++ -std=c++20 -I Source/GulfPrototype Tools/Facade/try.cpp -o "$TMPDIR/facade" && "$TMPDIR/facade"
#include "PalmFacadeShape.h"

#include <cstdio>

using namespace PalmFacade;

static int Bad = 0;
static void Is(bool bTrue, const char* What) { std::printf("%s  %s\n", bTrue ? "ok " : "BAD", What); Bad += !bTrue; }

// A wall of 400 by 350, 20 thick, with an opening from 120 to 280 whose foot is at Low.
static void Wall(double Low, std::vector<FVec>& P, std::vector<int>& T)
{
    const auto Quad = [&](FVec A, FVec B, FVec C, FVec D) { const int N = int(P.size()); for (const FVec& E : {A, B, C, D}) P.push_back(E); for (const int I : {0, 1, 2, 0, 2, 3}) T.push_back(N + I); };
    for (const double X : {0., -20.})
    {
        Quad({X, 0, 0}, {X, 120, 0}, {X, 120, 350}, {X, 0, 350});
        Quad({X, 280, 0}, {X, 400, 0}, {X, 400, 350}, {X, 280, 350});
        Quad({X, 120, 290}, {X, 280, 290}, {X, 280, 350}, {X, 120, 350});
        if (Low > 0) Quad({X, 120, 0}, {X, 280, 0}, {X, 280, Low}, {X, 120, Low});
    }
}
// How far out it reaches, and whether every triangle looks the way its light says.
static void Look(const char* What, const FShape& S, double Least, double Most)
{
    double Low = 1.e9, High = -1.e9, Worst = 1.;
    for (size_t I = 0; I < S.Corners.size(); I += 3)
    {
        const FVec N = ((S.Corners[I + 2].P - S.Corners[I].P) ^ (S.Corners[I + 1].P - S.Corners[I].P)).Unit();
        for (int K = 0; K < 3; ++K) { Low = std::min(Low, S.Corners[I + K].P.X); High = std::max(High, S.Corners[I + K].P.X); Worst = std::min(Worst, N | S.Corners[I + K].N); }
    }
    std::printf("     %s: %zu triangles, %.1f to %.1f from the wall\n", What, S.Tris(), Low, High);
    Is(S.Tris() > 0 && Low >= Least && High <= Most && Worst > .7, What);
}

int main()
{
    for (const double Low : {90., 0.})
    {
        std::vector<FVec> P; std::vector<int> T; std::vector<FFoot> Feet;
        Wall(Low, P, T);
        const std::vector<FHole> All = Holes(P, T, &Feet);
        Is(All.size() == 1 && All[0].Side == 1 && std::abs(All[0].U0 - 120.) < .1 && std::abs(All[0].U1 - 280.) < .1 && std::abs(All[0].Z0 - Low) < .1 && std::abs(All[0].Z1 - 290.) < .1 && All[0].bFoot == (Low == 0.), Low > 0. ? "a window" : "a door");
        Is(Feet.size() == (Low > 0. ? 1u : 2u), "the foot of the wall ends at a door and at nothing else");
    }
    const FVec Out{1., 0., 0.}, Right = Out ^ Up;
    FShape Window, Round, Foot;
    FCasing How;
    How.W = 160.; How.H = 200.; How.bHood = true;
    Casing(Window, {{0., 0., 90.}, Right, Out}, How);
    Look("the moulding of a window", Window, -How.Deep - .1, 12.1);
    Porthole(Round, {{0., 0., 300.}, Right, Out}, 95., 115., 9.5, 0.);
    Look("the ring of a round window", Round, -1., 20.);
    Skirting(Foot, {Right * -100., Right * 100.}, {Out, Out}, 28., 2.8, 0.);
    Look("a skirting", Foot, -.7, 2.9);
    std::printf(Bad ? "%d BAD\n" : "all well\n", Bad);
    return Bad ? 1 : 0;
}
