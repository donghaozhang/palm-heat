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

// A wall that turns through a quarter of a circle, round O. Outer and Inner: its radii, Steps: how many flat bits it is made of. bTurned: its triangles are the other way round.
static void Quarter(double Outer, double Inner, double High, int Steps, bool bTurned, std::vector<FVec>& P, std::vector<int>& T)
{
    const auto Quad = [&](FVec A, FVec B, FVec C, FVec D) { const int N = int(P.size()); for (const FVec& E : {A, B, C, D}) P.push_back(E); for (const int I : {0, 1, 2, 0, 2, 3}) T.push_back(N + I); if (bTurned) for (size_t K = T.size() - 6; K < T.size(); K += 3) std::swap(T[K], T[K + 1]); };
    const auto At = [](double R, double A, double Z) { return FVec{R * std::cos(A * Degree), R * std::sin(A * Degree), Z}; };
    for (int K = 0; K < Steps; ++K)
    {
        const double A = 90. * K / Steps, B = 90. * (K + 1) / Steps;
        Quad(At(Outer, A, 0), At(Outer, B, 0), At(Outer, B, High), At(Outer, A, High));
        Quad(At(Inner, B, 0), At(Inner, A, 0), At(Inner, A, High), At(Inner, B, High));
        Quad(At(Inner, A, High), At(Outer, A, High), At(Outer, B, High), At(Inner, B, High));
    }
}
// How far a way over the ground keeps from a circle, all along its sides.
static double Off(const std::vector<FVec>& Way, double Radius)
{
    double Worst = 0.;
    for (size_t K = 1; K < Way.size(); ++K) for (int S = 0; S <= 8; ++S) { const FVec A = Way[K - 1] + (Way[K] - Way[K - 1]) * (S / 8.); const double D = std::sqrt(A.X * A.X + A.Y * A.Y) - Radius; Worst = std::max(Worst, std::abs(D)); }
    return Worst;
}
// Every edge of a skirting that is open belongs to one of its two ends: no slit between two of its bits. Returns how many are not.
static int Slits(const FShape& S, const std::vector<FVec>& Way)
{
    const auto Same = [](const FVec& A, const FVec& B) { return (A - B).Size() < .001; };
    int Open = 0;
    for (size_t I = 0; I < S.Corners.size(); ++I)
    {
        const FVec A = S.Corners[I].P, B = S.Corners[I % 3 == 2 ? I - 2 : I + 1].P;
        // Its long edges lie in the wall and in the ground, and are open on purpose.
        if (std::abs(A.Z - B.Z) < .01 && (A.Z < -2.9 || A.Z > 14.)) continue;
        bool bShared = false;
        for (size_t K = 0; K < S.Corners.size() && !bShared; ++K)
        {
            if (K / 3 == I / 3) continue;
            const FVec C = S.Corners[K].P, D = S.Corners[K % 3 == 2 ? K - 2 : K + 1].P;
            bShared = (Same(A, C) && Same(B, D)) || (Same(A, D) && Same(B, C));
        }
        const auto Ends = [&](const FVec& P) { const FVec F = P - Way.front(), L = P - Way.back(); return std::min(std::sqrt(F.X * F.X + F.Y * F.Y), std::sqrt(L.X * L.X + L.Y * L.Y)) < 4.; };
        Open += !bShared && !(Ends(A) && Ends(B));
    }
    return Open;
}

// A terrace: a flat wall, then a quarter of a circle, then a flat wall again, each a piece of its own. The skirting has to run through as one.
static void Terrace(double Outer, double Inner, double High, int Steps, bool bTurned)
{
    std::printf("  -- a bend of %.0f cm in %d bits%s\n", Outer, Steps, bTurned ? ", its triangles turned" : "");
    std::vector<FVec> P; std::vector<int> T;
    Quarter(Outer, Inner, High, Steps, bTurned, P, T);
    const FRim *Out = nullptr, *In = nullptr;
    const std::vector<FRim> All = Rims(P, T);
    for (const FRim& Each : All) { if (Each.Bend > 60.) Out = &Each; if (Each.Bend < -60.) In = &Each; }
    Is(Out && In && int(Out->Sides()) == Steps && int(In->Sides()) == Steps, "its outer and its inner side are found, bit by bit");
    if (!Out || !In) return;
    const double Bulge = Outer * (1. - std::cos(45. / Steps * Degree));
    std::printf("     radius %.1f and %.1f; off the circle by %.3f cm at most, off the bits of the wall by 0\n", Out->Radius, In->Radius, Off(Out->At, Outer));
    Is(std::abs(Out->Radius - Outer) < .03 * Outer && Off(Out->At, Outer) < Bulge + .001 && Off(In->At, Inner) < Bulge + .001, "it keeps to the wall");
    Is((Out->Looks[0] | FVec{1., 0., 0.}) + (Out->Looks[0] | FVec{0., 1., 0.}) > .9, "it looks away from the middle");
    // From left to right: whoever stands before the outer side sees the flat wall along Y first, or last.
    std::vector<FVec> Way = Out->At, Sides = Out->Looks;
    const FVec First = Sides.front(), Last = Sides.back(), FlatL = {std::round(First.X), std::round(First.Y), 0.}, FlatR = {std::round(Last.X), std::round(Last.Y), 0.};
    Way.insert(Way.begin(), Way.front() - (FlatL ^ Up) * 150.); Sides.insert(Sides.begin(), FlatL);
    Way.push_back(Way.back() + (FlatR ^ Up) * 150.); Sides.push_back(FlatR);
    FShape Foot, Dirt;
    SkirtingRound(Foot, Way, Sides, 15., 2.4, 0.);
    Dust(Dirt, Way, Sides, 2.4, 0.);
    // How far its face stands before the wall, and that nothing of it hangs free: its back lies in the wall.
    double Low = 1.e9, Most = -1.e9, Worst = 1.;
    for (size_t I = 0; I < Foot.Corners.size(); ++I)
    {
        const FVec& C = Foot.Corners[I].P;
        double Best = 1.e9;
        for (size_t K = 1; K < Way.size(); ++K) { const FVec A = Way[K - 1], B = Way[K], D = (B - A).Unit(); const double Along = std::min(std::max((C - A) | D, 0.), (B - A).Size()); FVec Flat = C - (A + D * Along); Flat.Z = 0.; const double S = (Flat | Sides[K - 1]) < 0. ? -Flat.Size() : Flat.Size(); if (std::abs(S) < std::abs(Best)) Best = S; }
        Low = std::min(Low, Best); Most = std::max(Most, Best);
        const size_t F = I / 3 * 3;
        const FVec N = ((Foot.Corners[F + 2].P - Foot.Corners[F].P) ^ (Foot.Corners[F + 1].P - Foot.Corners[F].P)).Unit();
        Worst = std::min(Worst, N | Foot.Corners[I].N);
    }
    std::printf("     %zu triangles, %zu of dust; %.2f to %.2f cm from the wall\n", Foot.Tris(), Dirt.Tris(), Low, Most);
    Is(Low > -.7 && Low < -.5 && Most < 2.5 && Most > 2.3, "its back is in the wall and its face before it, all the way round");
    Is(Slits(Foot, Way) == 0, "no slit between its bits, nor where the flat walls begin");
    FShape Apart;
    for (size_t K = 0; K < Sides.size(); ++K) SkirtingRound(Apart, {Way[K], Way[K + 1]}, {Sides[K]}, 15., 2.4, 0.);
    Is(Slits(Apart, Way) > 0, "(and were its bits put up one by one, the slits would be seen here)");
    Is(Worst > .7, "every bit looks outwards");
    double Rise = 0.; for (const FShape::FCorner& C : Dirt.Corners) Rise = std::max(Rise, C.P.Z); Is(Dirt.Tris() > 0 && Rise < .8, "the dust lies flat on the ground");
}

// A thin wall between two others, with a front and a back and no ends.
static void Thin(bool bTurned)
{
    std::vector<FVec> P; std::vector<int> T;
    for (const double X : {15., -15.}) { const int N = int(P.size()); for (const FVec& E : {FVec{X, 0, 0}, FVec{X, 250, 0}, FVec{X, 250, 60}, FVec{X, 0, 60}}) P.push_back(E); for (const int I : {0, 1, 2, 0, 2, 3}) T.push_back(N + I); if ((X < 0.) != bTurned) for (size_t K = T.size() - 6; K < T.size(); K += 3) std::swap(T[K], T[K + 1]); }
    const std::vector<FRim> All = Rims(P, T);
    bool bAll = All.size() == 2;
    for (const FRim& Each : All) bAll &= Each.Sides() == 1 && (Each.Looks[0] | FVec{Each.At[0].X, 0., 0.}) > 0. && ((Each.At[1] - Each.At[0]) | (Each.Looks[0] ^ Up)) > 0.;
    Is(bAll, bTurned ? "a thin wall, its triangles turned: both sides look outwards" : "a thin wall without ends: both sides look outwards");
}

// A round front with one window in it, from A to B along it and from 80 to 260 high: it has to be found, and its moulding has to follow the bend.
static void Bay(double Outer, double Inner, int Steps, int From, int Till, bool bTurned)
{
    std::vector<FVec> P; std::vector<int> T;
    const auto Quad = [&](FVec A, FVec B, FVec C, FVec D) { const int N = int(P.size()); for (const FVec& E : {A, B, C, D}) P.push_back(E); for (const int I : {0, 1, 2, 0, 2, 3}) T.push_back(N + I); if (bTurned) for (size_t K = T.size() - 6; K < T.size(); K += 3) std::swap(T[K], T[K + 1]); };
    const auto At = [&](double R, int K, double Z) { const double A = (20. + 90. * K / Steps) * Degree; return FVec{500. + R * std::cos(A), -300. + R * std::sin(A), Z}; };
    for (int K = 0; K < Steps; ++K) for (const bool bOut : {true, false})
    {
        const double R = bOut ? Outer : Inner; const int A = bOut ? K : K + 1, B = bOut ? K + 1 : K;
        const bool bOpen = K >= From && K < Till;
        for (const auto& [Z0, Z1] : {std::pair{0., 80.}, std::pair{80., 260.}, std::pair{260., 340.}}) if (!bOpen || Z0 != 80.) Quad(At(R, A, Z0), At(R, B, Z0), At(R, B, Z1), At(R, A, Z1));
    }
    FBow Of; bool bIs = false;
    for (const FRim& Each : Rims(P, T)) if (Each.Bend > 40.) bIs = Bow(Each, Of);
    std::printf("  -- a round front of %.0f cm with a window%s\n", Outer, bTurned ? ", its triangles turned" : "");
    Is(bIs && std::abs(Of.Radius - Outer) < .01 && (Of.Middle - FVec{500., -300., 0.}).Size() < .01, "its circle is found");
    if (!bIs) return;
    const std::vector<FHole> All = Holes(Unroll(P, Of), T);
    const double Wide = Outer * 90. * (Till - From) / Steps * Degree;
    Is(All.size() == 1 && std::abs(All[0].U1 - All[0].U0 - Wide) < .1 && std::abs(All[0].Z0 - 80.) < .1 && std::abs(All[0].Z1 - 260.) < .1 && All[0].Side == 1, "its window is found, as wide as it is along the bend");
    if (All.size() != 1) return;
    FCasing How;
    How.W = Wide; How.H = 180.; How.bHood = true;
    const FVec Foot = Of.To(-(All[0].U0 + All[0].U1) * .5, 80., 0.);
    FVec Out = Foot - Of.Middle; Out.Z = 0.; Out = Out.Unit();
    for (const bool bShade : {false, true})
    {
        FShape Flat, Round;
        const FSpot Level{{0., 0., 0.}, {0., -1., 0.}, {1., 0., 0.}};
        if (bShade) Shade(Flat, Level, How, 16., true); else Casing(Flat, Level, How);
        Roll(Round, Flat, {Foot, Out ^ Up, Out}, Of.Radius);
        double Low = 1.e9, High = -1.e9, Worst = 1., Free = 0., Area = 0., Was = 0.;
        for (size_t I = 0; I < Round.Corners.size(); I += 3)
        {
            const FVec *A = &Round.Corners[I].P, *B = &Round.Corners[I + 1].P, *C = &Round.Corners[I + 2].P, N = (*C - *A) ^ (*B - *A);
            Area += N.Size() * .5;
            for (int K = 0; K < 3; ++K) { const FVec& E = Round.Corners[I + K].P; const double O = std::hypot(E.X - 500., E.Y + 300.) - Outer; Low = std::min(Low, O); High = std::max(High, O); if (N.Size() > .1) Worst = std::min(Worst, N.Unit() | Round.Corners[I + K].N); }
            // Its longest edge may not leave the bend by more than a hair.
            for (const auto& [E, F] : {std::pair{A, B}, std::pair{B, C}, std::pair{C, A}}) { const FVec M = (*E + *F) * .5; const double Ends = (std::hypot(E->X - 500., E->Y + 300.) + std::hypot(F->X - 500., F->Y + 300.)) * .5; Free = std::max(Free, Ends - std::hypot(M.X - 500., M.Y + 300.)); }
        }
        for (size_t I = 0; I < Flat.Corners.size(); I += 3) Was += ((Flat.Corners[I + 2].P - Flat.Corners[I].P) ^ (Flat.Corners[I + 1].P - Flat.Corners[I].P)).Size() * .5;
        std::printf("     %s: %zu triangles, %zu when flat; %.1f to %.1f from the wall, off the bend by %.2f cm at most, area %.3f of the flat one\n", bShade ? "its shade" : "its moulding", Round.Tris(), Flat.Tris(), Low, High, Free, Area / Was);
        Is(Low > (bShade ? -16.1 : -7.6) && High < 12.2 && Worst > .6 && Free < .4 && std::abs(Area / Was - 1.) < .05, bShade ? "its shade lies on the bend" : "its moulding lies on the bend, and nothing of it is lost by the cuts");
    }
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
    FShape Slim, Dim, Ringed;
    Porthole(Slim, {{0., 0., 300.}, Right, Out}, 95., 115., 9.5, 0., 2.2);
    Look("the same, slim: it still stands before its pane", Slim, -1., 13.4);
    PortholeShade(Ringed, {{0., 0., 300.}, Right, Out}, 95., 115., 9.5);
    Look("its shadow, on the pane and on the wall", Ringed, .6, 10.1);
    Shade(Dim, {{0., 0., 90.}, Right, Out}, How, 16., true);
    Look("the shade in a window", Dim, -15.9, .8);
    Skirting(Foot, {Right * -100., Right * 100.}, {Out, Out}, 28., 2.8, 0.);
    Look("a skirting", Foot, -.7, 2.9);
    Bay(450., 410., 32, 6, 26, false);
    Bay(450., 410., 32, 6, 26, true);
    Bay(300., 270., 24, 4, 12, false);
    Thin(false);
    Thin(true);
    Terrace(230., 200., 60., 24, false);
    Terrace(230., 200., 60., 24, true);
    Terrace(450., 410., 380., 32, false);
    Terrace(70., 40., 60., 8, false);
    std::printf(Bad ? "%d BAD\n" : "all well\n", Bad);
    return Bad ? 1 : 0;
}
