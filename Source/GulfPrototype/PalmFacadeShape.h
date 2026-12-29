#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

// The plain geometry of UPalmFacadeTrim, without the engine, so that it can be tried on a table of triangles: Tools/Facade/try.cpp. All in cm, Z is up.
namespace PalmFacade
{
struct FVec
{
    double X = 0., Y = 0., Z = 0.;
    FVec operator+(const FVec& B) const { return {X + B.X, Y + B.Y, Z + B.Z}; }
    FVec operator-(const FVec& B) const { return {X - B.X, Y - B.Y, Z - B.Z}; }
    FVec operator*(double F) const { return {X * F, Y * F, Z * F}; }
    double operator|(const FVec& B) const { return X * B.X + Y * B.Y + Z * B.Z; }
    FVec operator^(const FVec& B) const { return {Y * B.Z - Z * B.Y, Z * B.X - X * B.Z, X * B.Y - Y * B.X}; }
    double Size() const { return std::sqrt(*this | *this); }
    FVec Unit() const { const double S = Size(); return S > 1.e-9 ? *this * (1. / S) : FVec{0., 0., 1.}; }
    double On(int Axis) const { return Axis == 0 ? X : Axis == 1 ? Y : Z; }
};
constexpr FVec Up{0., 0., 1.};

/** An opening in the face of an upright wall, as the piece has it that it is cut into. Axis: 0 when that face looks along X, 1 along Y; Side: which way, 1 or -1. */
struct FHole
{
    int Axis = 0, Side = 1;
    double D = 0., U0 = 0., U1 = 0., Z0 = 0., Z1 = 0.;
    bool bFoot = false;                     // it goes down to the foot of the piece: a door
    bool bLow = false, bHigh = false;       // it goes on beyond the piece at U0, at U1
};

/** A stretch along the foot of that face that is whole for the first hand's breadths, so that something can lean on it there: no door, no gap. */
struct FFoot { int Axis = 0, Side = 1; double D = 0., U0 = 0., U1 = 0., Z = 0.; };
constexpr double FootHigh = 30.;

/** Reads the openings out of the triangles of a piece of wall. What is no clean rectangle is left out. */
inline std::vector<FHole> Holes(const std::vector<FVec>& P, const std::vector<int>& Tris, std::vector<FFoot>* Feet = nullptr)
{
    constexpr double Cell = 2., Least = 34., Widest = 760., Highest = 440.;
    std::vector<FHole> Is;
    if (P.empty() || Tris.size() < 12) return Is;
    FVec Min = P[Tris[0]], Max = Min;
    for (const int I : Tris) { const FVec& A = P[I]; Min = {std::min(Min.X, A.X), std::min(Min.Y, A.Y), std::min(Min.Z, A.Z)}; Max = {std::max(Max.X, A.X), std::max(Max.Y, A.Y), std::max(Max.Z, A.Z)}; }
    for (int Axis = 0; Axis < 2; ++Axis)
    {
        const int Along = 1 - Axis;
        struct FTri { double D, U[3], Z[3], Area; };
        std::vector<FTri> Flat;
        for (size_t T = 0; T + 2 < Tris.size(); T += 3)
        {
            const FVec A = P[Tris[T]], B = P[Tris[T + 1]], C = P[Tris[T + 2]], N = (B - A) ^ (C - A);
            const double Twice = N.Size();
            if (Twice < 1. || std::abs(N.On(Axis)) < .999 * Twice) continue;
            Flat.push_back({(A.On(Axis) + B.On(Axis) + C.On(Axis)) / 3., {A.On(Along), B.On(Along), C.On(Along)}, {A.Z, B.Z, C.Z}, Twice * .5});
        }
        std::sort(Flat.begin(), Flat.end(), [](const FTri& A, const FTri& B) { return A.D < B.D; });
        // A wall has a back, too. The pieces are made so that they are put where their front is: the face next to the origin is the one that is seen.
        double Nearest = 1.e9;
        const size_t HolesWere = Is.size(), FeetWere = Feet ? Feet->size() : 0;
        for (size_t First = 0, Last = 0; First < Flat.size(); First = Last)
        {
            double Area = 0., U0 = 1.e9, U1 = -1.e9, Z0 = 1.e9, Z1 = -1.e9;
            for (Last = First; Last < Flat.size() && Flat[Last].D - Flat[First].D < .7; ++Last)
            {
                Area += Flat[Last].Area;
                for (int K = 0; K < 3; ++K) { U0 = std::min(U0, Flat[Last].U[K]); U1 = std::max(U1, Flat[Last].U[K]); Z0 = std::min(Z0, Flat[Last].Z[K]); Z1 = std::max(Z1, Flat[Last].Z[K]); }
            }
            // The face of the wall is as large as the piece. A frame that lies in an opening is not.
            const double Wide = U1 - U0, High = Z1 - Z0;
            if (Area < 5000. || Wide < 80. || High < 150. || Wide > 1400. || High > 1000. || Wide < .84 * (Max.On(Along) - Min.On(Along)) || High < .84 * (Max.Z - Min.Z)) continue;
            if (std::abs(Flat[First].D) > Nearest + 1.) continue;
            if (std::abs(Flat[First].D) < Nearest - 1.) { Is.resize(HolesWere); if (Feet) Feet->resize(FeetWere); }
            Nearest = std::min(Nearest, std::abs(Flat[First].D));
            const int W = int(std::ceil(Wide / Cell)), H = int(std::ceil(High / Cell));
            std::vector<uint8_t> Full(size_t(W) * H, 0);
            for (size_t T = First; T < Last; ++T)
            {
                const FTri& Is_ = Flat[T];
                const double A0 = std::min({Is_.U[0], Is_.U[1], Is_.U[2]}), A1 = std::max({Is_.U[0], Is_.U[1], Is_.U[2]}), B0 = std::min({Is_.Z[0], Is_.Z[1], Is_.Z[2]}), B1 = std::max({Is_.Z[0], Is_.Z[1], Is_.Z[2]});
                for (int J = std::max(0, int((B0 - Z0) / Cell) - 1); J < H && Z0 + (J + .5) * Cell <= B1 + .01; ++J)
                    for (int I = std::max(0, int((A0 - U0) / Cell) - 1); I < W && U0 + (I + .5) * Cell <= A1 + .01; ++I)
                    {
                        const double X = U0 + (I + .5) * Cell, Y = Z0 + (J + .5) * Cell;
                        const auto E = [&](int A, int B) { return (Is_.U[B] - Is_.U[A]) * (Y - Is_.Z[A]) - (Is_.Z[B] - Is_.Z[A]) * (X - Is_.U[A]); };
                        const double Ea = E(0, 1), Eb = E(1, 2), Ec = E(2, 0);
                        if ((Ea >= -.01 && Eb >= -.01 && Ec >= -.01) || (Ea <= .01 && Eb <= .01 && Ec <= .01)) Full[size_t(J) * W + I] = 1;
                    }
            }
            // Edges are where the corners of its triangles are.
            const auto Snap = [&](double V, bool bUp)
            {
                double Best = V, Off = 2.6;
                for (size_t T = First; T < Last; ++T) for (int K = 0; K < 3; ++K) { const double Is_ = bUp ? Flat[T].Z[K] : Flat[T].U[K]; if (std::abs(Is_ - V) < Off) { Off = std::abs(Is_ - V); Best = Is_; } }
                return Best;
            };
            const int Side = FVec{Max}.On(Axis) - Flat[First].D <= Flat[First].D - Min.On(Axis) ? 1 : -1;
            if (Feet)
            {
                const int Rows = std::min(H, int(FootHigh / Cell));
                const auto Whole = [&](int I) { for (int J = 0; J < Rows; ++J) if (!Full[size_t(J) * W + I]) return false; return true; };
                for (int I = 0; I < W;)
                {
                    if (!Whole(I)) { ++I; continue; }
                    int K = I;
                    while (K < W && Whole(K)) ++K;
                    if ((K - I) * Cell >= 20.) Feet->push_back({Axis, Side, Flat[First].D, I == 0 ? U0 : Snap(U0 + I * Cell, false), K == W ? U1 : Snap(U0 + K * Cell, false), Z0});
                    I = K;
                }
            }
            // Rows of the same run make a rectangle.
            struct FRun { int A, B, J0, J1; };
            std::vector<FRun> Open, Shut;
            for (int J = 0; J <= H; ++J)
            {
                std::vector<FRun> Now;
                for (int I = 0; J < H && I < W;)
                {
                    if (Full[size_t(J) * W + I]) { ++I; continue; }
                    int K = I;
                    while (K < W && !Full[size_t(J) * W + K]) ++K;
                    Now.push_back({I, K, J, J + 1});
                    I = K;
                }
                for (FRun& Was : Open)
                {
                    bool bOn = false;
                    for (FRun& Each : Now) if (std::abs(Each.A - Was.A) <= 1 && std::abs(Each.B - Was.B) <= 1) { Each.J0 = Was.J0; bOn = true; break; }
                    if (!bOn) Shut.push_back(Was);
                }
                Open = Now;
            }
            for (const FRun& Each : Shut)
            {
                const double Rw = (Each.B - Each.A) * Cell, Rh = (Each.J1 - Each.J0) * Cell;
                if (Rw < Least || Rh < Least || Rw > Widest || Rh > Highest || Each.J1 >= H - 1) continue;
                FHole Hole;
                Hole.Axis = Axis; Hole.Side = Side; Hole.D = Flat[First].D;
                Hole.bLow = Each.A == 0; Hole.bHigh = Each.B == W; Hole.bFoot = Each.J0 <= 1;
                Hole.U0 = Hole.bLow ? U0 : Snap(U0 + Each.A * Cell, false); Hole.U1 = Hole.bHigh ? U1 : Snap(U0 + Each.B * Cell, false);
                Hole.Z0 = Hole.bFoot ? Z0 : Snap(Z0 + Each.J0 * Cell, true); Hole.Z1 = Snap(Z0 + Each.J1 * Cell, true);
                // A band all along the piece and no higher than a hand is long is where another trim lies.
                if (Hole.bLow && Hole.bHigh && Hole.Z1 - Hole.Z0 < 60.) continue;
                Is.push_back(Hole);
            }
        }
    }
    return Is;
}

/** A stretch of the foot of a wall seen from above: its corners from left to right as whoever stands before it sees them, and which way each side between two of them looks. */
struct FRim
{
    std::vector<FVec> At, Looks;            // one look fewer than corners, or as many when it goes all round
    bool bRing = false;
    double Bend = 0.;                       // how far it turns in small steps, in degrees; above 0 round what stands out, below 0 round a hollow
    double Radius = 0.;                     // of that bend
    size_t Sides() const { return Looks.size(); }
    const FVec& End(size_t K) const { return At[(K + 1) % At.size()]; }
    /** Whether that place on a wall that looks that way is on one of its sides. */
    bool Has(const FVec& P, const FVec& Out) const
    {
        for (size_t K = 0; K < Sides(); ++K)
        {
            const FVec To = End(K) - At[K], Off = P - At[K], Way = To.Unit();
            const double Along = Off | Way;
            if ((Looks[K] | Out) > .999 && std::abs(Off | Looks[K]) < .6 && Along > -.5 && Along < To.Size() + .5) return true;
        }
        return false;
    }
};
constexpr double Degree = 3.14159265358979 / 180.;

/** Cuts the upright faces of a piece High above its lowest point, and strings the cuts together. For whatever is not flat, and for low walls that are seen from both sides. */
inline std::vector<FRim> Rims(const std::vector<FVec>& P, const std::vector<int>& Tris, double High = 8.)
{
    constexpr double Near = .2;
    std::vector<FRim> Is;
    if (P.empty() || Tris.size() < 12) return Is;
    double Low = 1.e9;
    for (const int I : Tris) Low = std::min(Low, P[I].Z);
    const double Mid = Low + High + .37;
    struct FCut { FVec A, B; bool bDone = false; };
    std::vector<FCut> All;
    for (size_t T = 0; T + 2 < Tris.size(); T += 3)
    {
        const FVec C[] = {P[Tris[T]], P[Tris[T + 1]], P[Tris[T + 2]]}, N = (C[1] - C[0]) ^ (C[2] - C[0]);
        const double Size = N.Size();
        if (Size < .01 || std::abs(N.Z) > .05 * Size) continue;
        FVec Two[2];
        int Many = 0;
        for (int K = 0; K < 3 && Many < 2; ++K)
        {
            const FVec &A = C[K], &B = C[(K + 1) % 3];
            if ((A.Z < Mid) != (B.Z < Mid)) Two[Many++] = A + (B - A) * ((Mid - A.Z) / (B.Z - A.Z));
        }
        if (Many < 2 || (Two[1] - Two[0]).Size() < .02) continue;
        Two[0].Z = Two[1].Z = Low;
        if (((Two[1] - Two[0]) | (N ^ Up)) < 0.) std::swap(Two[0], Two[1]);
        All.push_back({Two[0], Two[1]});
    }
    if (All.size() < 2 || All.size() > 6000) return Is;
    // Its faces look away from its middle, all in all, or the triangles are the other way round. That holds without its ends, too: where the next piece stands it has none.
    FVec Middle;
    double Whole = 0., Away = 0.;
    for (const FCut& Each : All) { const double L = (Each.B - Each.A).Size(); Middle = Middle + (Each.A + Each.B) * (.5 * L); Whole += L; }
    Middle = Middle * (1. / Whole);
    for (const FCut& Each : All) Away += ((Each.A + Each.B) * .5 - Middle) | (Up ^ (Each.B - Each.A));
    if (Away < 0.) for (FCut& Each : All) std::swap(Each.A, Each.B);
    std::sort(All.begin(), All.end(), [](const FCut& A, const FCut& B) { return A.A.X < B.A.X; });
    // The cut that goes on where one ends, straight on if there are two.
    const auto After = [&](const FVec& End, const FVec& Way)
    {
        int Best = -1;
        double Most = -2.;
        for (auto It = std::lower_bound(All.begin(), All.end(), End.X - Near, [](const FCut& A, double X) { return A.A.X < X; }); It != All.end() && It->A.X <= End.X + Near; ++It)
            if (const double Same = Way | (It->B - It->A).Unit(); !It->bDone && (It->A - End).Size() < Near && Same > Most) { Most = Same; Best = int(It - All.begin()); }
        return Best;
    };
    std::vector<uint8_t> Led(All.size(), 0);
    for (const FCut& Each : All) if (const int K = After(Each.B, (Each.B - Each.A).Unit()); K >= 0) Led[size_t(K)] = 1;
    std::vector<std::vector<FVec>> Ways;
    std::vector<bool> Rings;
    for (const bool bLed : {false, true})
        for (size_t First = 0; First < All.size(); ++First)
        {
            if (All[First].bDone || (!bLed && Led[First])) continue;
            std::vector<FVec> Way = {All[First].A};
            for (int K = int(First); K >= 0;)
            {
                All[size_t(K)].bDone = true;
                const FVec Dir = (All[size_t(K)].B - All[size_t(K)].A).Unit();
                Way.push_back(All[size_t(K)].B);
                K = After(Way.back(), Dir);
            }
            const bool bRing = Way.size() > 3 && (Way.front() - Way.back()).Size() < Near;
            if (bRing) Way.pop_back();
            Ways.push_back(Way); Rings.push_back(bRing);
        }
    for (size_t W = 0; W < Ways.size(); ++W)
    {
        std::vector<FVec>& Way = Ways[W];
        const bool bRing = Rings[W];
        const auto Dir = [&](size_t K) { return (Way[(K + 1) % Way.size()] - Way[K]).Unit(); };
        if (bRing)
        {
            // It begins at its sharpest corner.
            size_t Best = 0;
            double Least = 2.;
            for (size_t K = 0; K < Way.size(); ++K) if (const double Same = Dir((K + Way.size() - 1) % Way.size()) | Dir(K); Same < Least) { Least = Same; Best = K; }
            std::rotate(Way.begin(), Way.begin() + long(Best), Way.end());
        }
        // What lies on the line between its neighbours is no corner.
        FRim Rim;
        Rim.bRing = bRing;
        std::vector<FVec> Kept = {Way[0]};
        for (size_t K = 1; K < Way.size(); ++K)
        {
            const FVec Next = K + 1 < Way.size() ? Way[K + 1] : bRing ? Way[0] : Way[K];
            if (K + 1 == Way.size() && !bRing) { Kept.push_back(Way[K]); break; }
            const FVec In = (Way[K] - Kept.back()).Unit(), On = (Next - Way[K]).Unit();
            if ((In | On) < .99996 && (Way[K] - Kept.back()).Size() > .3) Kept.push_back(Way[K]);
        }
        if (Kept.size() < 2) continue;
        Rim.At = Kept;
        const size_t Sides = bRing ? Kept.size() : Kept.size() - 1;
        for (size_t K = 0; K < Sides; ++K) Rim.Looks.push_back(Up ^ (Kept[(K + 1) % Kept.size()] - Kept[K]).Unit());
        double Long = 0.;
        for (size_t K = 1; K < Sides; ++K)
        {
            const double Same = std::min(1., Rim.Looks[K - 1] | Rim.Looks[K]);
            if (Same < .9) continue;        // a corner
            const double Side = (Rim.Looks[K - 1] ^ Rim.Looks[K]).Z < 0. ? 1. : -1.;
            Rim.Bend += Side * std::acos(Same) / Degree;
            Long += (Kept[(K + 1) % Kept.size()] - Kept[K]).Size();
        }
        Rim.Radius = std::abs(Rim.Bend) > 1. ? Long / (std::abs(Rim.Bend) * Degree) : 0.;
        Is.push_back(Rim);
    }
    return Is;
}

/** The circle that a bend is a part of. Out: from its middle to the middle of the bend. */
struct FBow
{
    FVec Middle, Out;
    double Radius = 0.;
    /** A place on it: so far to the right along the circle, so high, so far out from it. */
    FVec To(double R, double Z, double O) const { const double A = R / Radius; const FVec Way = Out * std::cos(A) + (Out ^ Up) * std::sin(A); return {Middle.X + Way.X * (Radius + O), Middle.Y + Way.Y * (Radius + O), Z}; }
};

/** Finds it. False when what bends is no part of a circle. */
inline bool Bow(const FRim& Rim, FBow& Is)
{
    std::vector<FVec> On;
    for (size_t K = 1; K < Rim.Sides(); ++K) if ((Rim.Looks[K - 1] | Rim.Looks[K]) > .9) On.push_back(Rim.At[K]);
    if (On.size() < 6 || Rim.Bend < 40.) return false;
    // The least squares of X * X + Y * Y = A * X + B * Y + C, from the first of them.
    const FVec O = On[0];
    double M[3][4] = {};
    for (const FVec& Each : On)
    {
        const double V[3] = {Each.X - O.X, Each.Y - O.Y, 1.}, Q = V[0] * V[0] + V[1] * V[1];
        for (int I = 0; I < 3; ++I) { for (int K = 0; K < 3; ++K) M[I][K] += V[I] * V[K]; M[I][3] += V[I] * Q; }
    }
    for (int I = 0; I < 3; ++I)
    {
        int Best = I;
        for (int K = I + 1; K < 3; ++K) if (std::abs(M[K][I]) > std::abs(M[Best][I])) Best = K;
        if (std::abs(M[Best][I]) < 1.e-6) return false;
        for (int K = 0; K < 4; ++K) std::swap(M[I][K], M[Best][K]);
        for (int J = 0; J < 3; ++J) if (J != I) { const double F = M[J][I] / M[I][I]; for (int K = I; K < 4; ++K) M[J][K] -= F * M[I][K]; }
    }
    const double A = M[0][3] / M[0][0] * .5, B = M[1][3] / M[1][1] * .5, C = M[2][3] / M[2][2];
    Is.Middle = {O.X + A, O.Y + B, O.Z};
    Is.Radius = std::sqrt(std::max(0., C + A * A + B * B));
    FVec Way;
    for (const FVec& Each : On) { const FVec To = Each - Is.Middle; if (std::abs(To.Size() - Is.Radius) > .5) return false; Way = Way + To; }
    Is.Out = Way.Unit();
    return Is.Radius > 60. && Is.Radius < 2000. && Way.Size() > 1.;
}

/** The same wall laid flat, so that Holes reads its openings: how far it stands out from the circle along X, and how far to the left it is along Y. */
inline std::vector<FVec> Unroll(const std::vector<FVec>& P, const FBow& Is)
{
    std::vector<FVec> Flat;
    Flat.reserve(P.size());
    for (const FVec& Each : P)
    {
        const FVec To = Each - Is.Middle;
        Flat.push_back({std::sqrt(To.X * To.X + To.Y * To.Y) - Is.Radius, -std::atan2(To | (Is.Out ^ Up), To | Is.Out) * Is.Radius, Each.Z});
    }
    return Flat;
}

/** The outline of an upright post, seen from above, counter-clockwise. Share: how far up it is cut, half way unless said. Empty when it is no post. */
inline std::vector<FVec> Section(const std::vector<FVec>& P, const std::vector<int>& Tris, double Share = .53)
{
    std::vector<FVec> Cut, Hull;
    if (P.empty() || Tris.size() < 12) return Hull;
    double Low = 1.e9, High = -1.e9;
    for (const int I : Tris) { Low = std::min(Low, P[I].Z); High = std::max(High, P[I].Z); }
    const double Mid = Low + (High - Low) * Share + .37;
    for (size_t T = 0; T + 2 < Tris.size(); T += 3)
        for (int K = 0; K < 3; ++K)
        {
            const FVec A = P[Tris[T + K]], B = P[Tris[T + (K + 1) % 3]];
            if ((A.Z < Mid) == (B.Z < Mid)) continue;
            Cut.push_back(A + (B - A) * ((Mid - A.Z) / (B.Z - A.Z)));
        }
    if (Cut.size() < 6) return Hull;
    std::sort(Cut.begin(), Cut.end(), [](const FVec& A, const FVec& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
    const auto Turn = [](const FVec& O, const FVec& A, const FVec& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
    std::vector<FVec> H(Cut.size() * 2);
    size_t K = 0;
    for (size_t I = 0; I < Cut.size(); ++I) { while (K >= 2 && Turn(H[K - 2], H[K - 1], Cut[I]) <= .2) --K; H[K++] = Cut[I]; }
    for (size_t I = Cut.size() - 1, L = K + 1; I-- > 0;) { while (K >= L && Turn(H[K - 2], H[K - 1], Cut[I]) <= .2) --K; H[K++] = Cut[I]; }
    H.resize(K > 1 ? K - 1 : 0);
    // Corners closer than a finger are one.
    for (const FVec& Each : H) if (Hull.empty() || (Each - Hull.back()).Size() > 1.4) Hull.push_back(Each);
    while (Hull.size() > 1 && (Hull.front() - Hull.back()).Size() <= 1.4) Hull.pop_back();
    if (Hull.size() < 3) Hull.clear();
    return Hull;
}

/** Whether it is wider than its shaft there: then the map has made a foot or a head for it already. */
inline bool Wider(const std::vector<FVec>& P, const std::vector<int>& Tris, const std::vector<FVec>& Shaft, double Share)
{
    const auto Reach = [](const std::vector<FVec>& Of) { double X0 = 1.e9, X1 = -1.e9, Y0 = 1.e9, Y1 = -1.e9; for (const FVec& A : Of) { X0 = std::min(X0, A.X); X1 = std::max(X1, A.X); Y0 = std::min(Y0, A.Y); Y1 = std::max(Y1, A.Y); } return Of.empty() ? 0. : (X1 - X0) + (Y1 - Y0); };
    return Reach(Section(P, Tris, Share)) > Reach(Shaft) + 4.;
}

/** Triangles with their own corners. */
struct FShape
{
    struct FCorner { FVec P, N, T; double U = 0., V = 0.; };
    std::vector<FCorner> Corners;           // three a triangle
    double Hand = 1.;

    size_t Tris() const { return Corners.size() / 3; }
    void Tri(FCorner A, FCorner B, FCorner C)
    {
        const FVec N = (C.P - A.P) ^ (B.P - A.P);
        if (N.Size() < .002) return;
        if ((N | (A.N + B.N + C.N)) < 0.) std::swap(B, C);      // the engine's way round
        Corners.push_back(A); Corners.push_back(B); Corners.push_back(C);
    }
    void Quad(const FCorner& A, const FCorner& B, const FCorner& C, const FCorner& D) { Tri(A, B, C); Tri(A, C, D); }
};

/** A corner of an outline that is drawn along a way: how far across the wall, and how far out from it. bSoft: round there, no edge. */
struct FKnot { double A = 0., O = 0.; bool bSoft = false; };
/** A place on that way. Across and Out are how the outline lies there, longer than one where two ways meet at a slant; the other two are what the light sees. */
struct FStation { FVec At, Across, Out, LitAcross, LitOut; double Along = 0.; };

constexpr double Sheet = 256.;              // so many cm of a wall lie on the picture, both ways

/** V0: where on the picture, in cm, the outline begins. V1: where it ends; below 0: as long as it is. */
inline void Sweep(FShape& On, const std::vector<FStation>& Way, const std::vector<FKnot>& Line, double V0, double V1 = -1.)
{
    if (Way.size() < 2 || Line.size() < 2) return;
    std::vector<double> Down(Line.size(), 0.), Na(Line.size() - 1), No(Line.size() - 1);
    for (size_t K = 1; K < Line.size(); ++K)
    {
        const double Da = Line[K].A - Line[K - 1].A, Do = Line[K].O - Line[K - 1].O, L = std::max(std::sqrt(Da * Da + Do * Do), 1.e-6);
        Down[K] = Down[K - 1] + L;
        Na[K - 1] = -Do / L; No[K - 1] = Da / L;
    }
    const double Stretch = V1 >= 0. && Down.back() > 0. ? (V1 - V0) / Down.back() : 1.;
    for (size_t S = 1; S < Way.size(); ++S)
        for (size_t K = 1; K < Line.size(); ++K)
        {
            const auto Corner = [&](const FStation& At, size_t I)
            {
                double A = Na[K - 1], O = No[K - 1];
                if (Line[I].bSoft && I > 0 && I + 1 < Line.size()) { A = Na[I - 1] + Na[I]; O = No[I - 1] + No[I]; }
                FShape::FCorner C;
                C.P = At.At + At.Across * Line[I].A + At.Out * Line[I].O;
                C.N = (At.LitAcross * A + At.LitOut * O).Unit();
                C.T = (Way[S].At - Way[S - 1].At).Unit();
                C.U = At.Along / Sheet; C.V = (V0 + Down[I] * Stretch) / Sheet;
                return C;
            };
            On.Quad(Corner(Way[S - 1], K - 1), Corner(Way[S], K - 1), Corner(Way[S], K), Corner(Way[S - 1], K));
        }
}
/** Shuts the end of such a thing. Looks: where the end faces. */
inline void Cap(FShape& On, const FStation& At, const std::vector<FKnot>& Line, const FVec& Looks, double V0)
{
    std::vector<FShape::FCorner> C;
    for (const FKnot& K : Line) C.push_back({At.At + At.Across * K.A + At.Out * K.O, Looks, At.LitOut, (At.Along + K.O) / Sheet, (V0 + K.A) / Sheet});
    for (size_t I = 1; I + 1 < C.size(); ++I)
    {
        // A fan from its last corner, which lies on the wall.
        On.Tri(C.back(), C[I - 1], C[I]);
    }
}

/** Where a thing is put on a wall: At on its face, Right as whoever looks at it sees it. */
struct FSpot
{
    FVec At, Right, Out;
    FVec To(double R, double U, double O) const { return At + Right * R + Up * U + Out * O; }
};

/** Lays what was drawn on a flat wall round a bend. On that wall X is out, Y to the left and Z up, from At, which stands on the circle. It is cut into short bits along the wall, or it would go straight through the bend. */
inline void Roll(FShape& On, const FShape& Flat, const FSpot& At, double Radius)
{
    const double Step = std::sqrt(Radius);              // no bit of it is off the circle by more than an eighth of a cm
    const auto Between = [](const FShape::FCorner& A, const FShape::FCorner& B, double T)
    {
        FShape::FCorner C;
        C.P = A.P + (B.P - A.P) * T; C.N = A.N + (B.N - A.N) * T; C.T = A.T + (B.T - A.T) * T;
        C.U = A.U + (B.U - A.U) * T; C.V = A.V + (B.V - A.V) * T;
        return C;
    };
    const auto Round = [&](FShape::FCorner C)
    {
        const double A = -C.P.Y / Radius;
        const FVec Out = At.Out * std::cos(A) + At.Right * std::sin(A), Right = At.Right * std::cos(A) - At.Out * std::sin(A);
        const auto Turn = [&](const FVec& V) { return Out * V.X - Right * V.Y + Up * V.Z; };
        C.P = At.At - At.Out * Radius + Out * (Radius + C.P.X) + Up * C.P.Z;
        C.N = Turn(C.N).Unit(); C.T = Turn(C.T).Unit();
        return C;
    };
    std::vector<FShape::FCorner> Is, Cut;
    for (size_t I = 0; I + 2 < Flat.Corners.size(); I += 3)
    {
        const double Y[] = {Flat.Corners[I].P.Y, Flat.Corners[I + 1].P.Y, Flat.Corners[I + 2].P.Y};
        const int First = int(std::floor(std::min({Y[0], Y[1], Y[2]}) / Step + 1.e-6)), Last = std::max(First, int(std::ceil(std::max({Y[0], Y[1], Y[2]}) / Step - 1.e-6)) - 1);
        for (int S = First; S <= Last; ++S)
        {
            Is.assign(Flat.Corners.begin() + long(I), Flat.Corners.begin() + long(I) + 3);
            for (const double Hand : {1., -1.})
            {
                // What lies on this side of the cut stays.
                const double Edge = (Hand > 0. ? S : S + 1) * Step;
                if ((Hand > 0. && S == First) || (Hand < 0. && S == Last)) continue;
                Cut.clear();
                for (size_t K = 0; K < Is.size(); ++K)
                {
                    const FShape::FCorner &A = Is[K], &B = Is[(K + 1) % Is.size()];
                    const double Da = (A.P.Y - Edge) * Hand, Db = (B.P.Y - Edge) * Hand;
                    if (Da >= 0.) Cut.push_back(A);
                    if ((Da > 0. && Db < 0.) || (Da < 0. && Db > 0.)) Cut.push_back(Between(A, B, Da / (Da - Db)));
                }
                Is.swap(Cut);
            }
            for (size_t K = 2; K < Is.size(); ++K) On.Tri(Round(Is[0]), Round(Is[K - 1]), Round(Is[K]));
        }
    }
}

struct FCasing
{
    double W = 100., H = 100.;              // of the opening. At is the middle of its foot
    bool bLeft = true, bRight = true, bTop = true, bSill = true, bHood = false;
    double Size = 1.;                       // of the outline
    double Deep = 7.;                       // how far it goes into the opening
    double Past = 0.;                       // where on the picture it begins, in cm
};

/** What goes round a window: a moulded band with a groove towards its frame, a sill that sheds the water, a ledge over it. */
inline void Casing(FShape& On, const FSpot& Is, const FCasing& How)
{
    const double S = How.Size, Hw = How.W * .5, V = 6. + std::fmod(How.Past * .37, 70.);
    const std::vector<FKnot> Band = {{-1., -How.Deep}, {-1., 3.2}, {.4, 4.9, true}, {1.6, 5.3}, {7.4 * S, 5.3}, {8.3 * S, 4.6}, {8.3 * S, 3.1}, {11.4 * S, 3.1}, {12.3 * S, 2.3}, {12.3 * S, -.8}};
    const auto Leg = [&](double Hand)       // -1 left, 1 right
    {
        FStation A, B;
        A.At = Is.To(Hand * Hw, How.bSill ? -1.5 : 0., 0.); B.At = Is.To(Hand * Hw, How.H, 0.);
        A.Across = A.LitAcross = B.LitAcross = Is.Right * Hand;
        B.Across = How.bTop ? Is.Right * Hand + Up : Is.Right * Hand;
        A.Out = A.LitOut = B.Out = B.LitOut = Is.Out;
        A.Along = How.Past; B.Along = How.Past + How.H;
        Sweep(On, {A, B}, Band, V);
        if (!How.bTop) Cap(On, B, Band, Up, V);
        if (!How.bSill) Cap(On, A, Band, Up * -1., V);
    };
    if (How.bLeft) Leg(-1.);
    if (How.bRight) Leg(1.);
    if (How.bTop)
    {
        FStation A, B;
        A.At = Is.To(-Hw, How.H, 0.); B.At = Is.To(Hw, How.H, 0.);
        A.Across = How.bLeft ? Up - Is.Right : Up; B.Across = How.bRight ? Up + Is.Right : Up;
        A.LitAcross = B.LitAcross = Up;
        A.Out = A.LitOut = B.Out = B.LitOut = Is.Out;
        A.Along = How.Past + 40.; B.Along = A.Along + How.W;
        Sweep(On, {A, B}, Band, V);
        if (!How.bLeft) Cap(On, A, Band, Is.Right * -1., V);
        if (!How.bRight) Cap(On, B, Band, Is.Right, V);
        if (How.bHood)
        {
            const std::vector<FKnot> Ledge = {{0., -.8}, {0., 4.}, {1.4, 5.2, true}, {2.4, 7.6, true}, {2.8, 9.8}, {5.8, 9.8}, {6.6, 9.}, {8.2, -.8}};
            const double Base = How.H + 11.6 * S, Reach = Hw + 12.3 * S + 3.5;
            FStation L, R;
            L.At = Is.To(-(How.bLeft ? Reach : Hw), Base, 0.); R.At = Is.To(How.bRight ? Reach : Hw, Base, 0.);
            L.Across = L.LitAcross = R.Across = R.LitAcross = Up;
            L.Out = L.LitOut = R.Out = R.LitOut = Is.Out;
            L.Along = How.Past + 90.; R.Along = L.Along + (R.At - L.At).Size();
            Sweep(On, {L, R}, Ledge, V + 20.);
            Cap(On, L, Ledge, Is.Right * -1., V + 20.);
            Cap(On, R, Ledge, Is.Right, V + 20.);
        }
    }
    if (How.bSill)
    {
        // From under it at the wall, out over the groove the drops fall from, up its front and back into the opening, a little higher there.
        const std::vector<FKnot> Line = {{-8., -.8}, {-8., 2.6}, {-7.2, 4., true}, {-6., 5.}, {-6., 8.4}, {-5.1, 8.4}, {-5.1, 9.8}, {-6., 9.8}, {-6., 11.2}, {-5.2, 12.}, {-1.7, 12.}, {-.7, 11.2}, {1.1, -How.Deep}};
        const std::vector<FKnot> End = {{-8., -.8}, {-8., 2.6}, {-7.2, 4.}, {-6., 5.}, {-6., 11.2}, {-5.2, 12.}, {-1.7, 12.}, {-.7, 11.2}, {.4, 0.}, {-3., -.8}};
        const double Reach = Hw + 12.3 * S + 3.;
        FStation L, R;
        L.At = Is.To(-(How.bLeft ? Reach : Hw), 0., 0.); R.At = Is.To(How.bRight ? Reach : Hw, 0., 0.);
        L.Across = L.LitAcross = R.Across = R.LitAcross = Up;
        L.Out = L.LitOut = R.Out = R.LitOut = Is.Out;
        L.Along = How.Past + 150.; R.Along = L.Along + (R.At - L.At).Size();
        Sweep(On, {L, R}, Line, Sheet * .78, Sheet * .99);
        Cap(On, L, End, Is.Right * -1., Sheet * .84);
        Cap(On, R, End, Is.Right, Sheet * .84);
    }
}

/** What makes an opening look as deep as it is, where no sun casts a shadow: its sides behind the moulding get darker inwards, its frame is dark along its edges, most of all under its head, and so is the wall under its sill.
    It lies on the lower half of the dust's picture, from .53, the darkest, to .97, where there is nothing. Deep: how far behind the wall the frame stands. */
inline void Shade(FShape& On, const FSpot& Is, const FCasing& How, double Deep, bool bUnder)
{
    constexpr double Least = .97;
    const double Hw = How.W * .5, S = How.Size;
    // Align the wash with the sill above it. The casing uses this distance from its left edge along the strip.
    const double SillStart = How.Past + 150. + Hw + (How.bLeft ? 12.3 * S + 3. : 0.);
    const auto Panel = [&](const FVec& Looks, const FVec& A, double Va, const FVec& B, double Vb, const FVec& C, double Vc, const FVec& D, double Vd, bool bWash = false)
    {
        const auto Corner = [&](const FVec& P, double V)
        {
            FShape::FCorner K;
            K.P = Is.To(P.X, P.Y, P.Z);
            K.N = Is.Right * Looks.X + Up * Looks.Y + Is.Out * Looks.Z;
            K.T = Is.Right;
            K.U = (P.X + (bWash ? SillStart : P.Y + How.Past)) / Sheet;
            K.V = V;
            return K;
        };
        On.Quad(Corner(A, Va), Corner(B, Vb), Corner(C, Vc), Corner(D, Vd));
    };
    // To the right, up, out.
    if (Deep > How.Deep + 2.5)
    {
        const double A = -How.Deep + .3, B = -Deep + .6;
        Panel({1., 0., 0.}, {-Hw + .4, 0., A}, .82, {-Hw + .4, How.H, A}, .78, {-Hw + .4, How.H, B}, .57, {-Hw + .4, 0., B}, .62);
        Panel({-1., 0., 0.}, {Hw - .4, 0., A}, .82, {Hw - .4, How.H, A}, .78, {Hw - .4, How.H, B}, .57, {Hw - .4, 0., B}, .62);
        Panel({0., -1., 0.}, {-Hw, How.H - .4, A}, .74, {Hw, How.H - .4, A}, .74, {Hw, How.H - .4, B}, .54, {-Hw, How.H - .4, B}, .54);
    }
    if (Deep > 3.)
    {
        const double Much = std::min(1.2, .45 + Deep / 28.), Top = std::min(std::max(How.H * .13, 7.), 20.) * Much, Side = std::min(std::max(How.W * .08, 4.), 12.) * Much, O = -Deep + .7, H = How.H;
        Panel({0., 0., 1.}, {-Hw, H, O}, .55, {Hw, H, O}, .55, {Hw - Side, H - Top, O}, Least, {-Hw + Side, H - Top, O}, Least);
        Panel({0., 0., 1.}, {-Hw, 0., O}, .7, {-Hw, H, O}, .58, {-Hw + Side, H - Top, O}, Least, {-Hw + Side, 0., O}, Least);
        Panel({0., 0., 1.}, {Hw, 0., O}, .7, {Hw, H, O}, .58, {Hw - Side, H - Top, O}, Least, {Hw - Side, 0., O}, Least);
    }
    // Beside the moulding, a hand's breadth that lifts it off the wall.
    const double Band = 12.2 * S;
    for (const double Hand : {-1., 1.}) if (Hand < 0. ? How.bLeft : How.bRight)
        Panel({0., 0., 1.}, {Hand * (Hw + Band), 0., .7}, .74, {Hand * (Hw + Band), How.H + Band, .7}, .74, {Hand * (Hw + Band + 5.), How.H + Band, .7}, Least, {Hand * (Hw + Band + 5.), 0., .7}, Least);
    if (How.bSill && bUnder)
    {
        const double L = -(How.bLeft ? Hw + Band + 3. : Hw), R = How.bRight ? Hw + Band + 3. : Hw, A = -7.8, B = -25.;
        const double Vl = How.bLeft ? Least : .56, Vr = How.bRight ? Least : .56;
        Panel({0., 0., 1.}, {L + 9., A, .7}, .56, {R - 9., A, .7}, .56, {R - 13., B, .7}, Least, {L + 13., B, .7}, Least, true);
        Panel({0., 0., 1.}, {L, A, .7}, Vl, {L + 9., A, .7}, .56, {L + 13., B, .7}, Least, {L, B, .7}, Least, true);
        Panel({0., 0., 1.}, {R, A, .7}, Vr, {R - 9., A, .7}, .56, {R - 13., B, .7}, Least, {R, B, .7}, Least, true);
    }
}

/** Round a round pane. At: its middle on the wall. Pane: how large it is, Ring: how large the flat ring is that the map has round it. Glass: how far out it lies. Stand: how far the ring stands out before it. */
inline void Porthole(FShape& On, const FSpot& Is, double Pane, double Ring, double Glass, double Past, double Stand = 8.5)
{
    const int Sides = Ring > 90. ? 72 : Ring > 70. ? 60 : 48;
    const double S = std::min(1., (Ring - Pane) / 20. + .1), R = Ring - Pane, F = std::max(Glass + Stand * (.6 + .4 * S), 8.3);
    const std::vector<FKnot> Line = {{-1.6, Glass - 1.}, {-1.6, F - 1.6}, {-1., F, true}, {.8, F + 1.2, true}, {2.6, F + 1.5}, {R * .52, F + 1.5}, {R * .52 + 1.2, F + .3, true}, {R * .52 + 1.6, F - 2.4}, {R * .52 + 3.2, F - 3.6}, {R * .86, F - 3.6}, {R * .86 + 1.4, F - 4.8, true},
        {R + 1.6, 3.4, true}, {R + 2.2, 1.8}, {R + 2.2, -.8}};
    std::vector<FStation> Way;
    for (int I = 0; I <= Sides; ++I)
    {
        const double A = 2. * 3.14159265358979 * I / Sides;
        FStation At;
        At.Across = At.LitAcross = Is.Right * std::sin(A) + Up * std::cos(A);
        At.At = Is.At + At.Across * Pane;
        At.Out = At.LitOut = Is.Out;
        // The picture goes round it a whole number of times.
        At.Along = Past + Sheet * std::max(1., std::round(2. * 3.14159265358979 * Ring / Sheet)) * I / Sides;
        Way.push_back(At);
    }
    Sweep(On, Way, Line, 8. + std::fmod(Past * .31, 60.));
}

/** The shadow of that ring: on the pane inside it, widest under its head, and on the wall round it, widest below. */
inline void PortholeShade(FShape& On, const FSpot& Is, double Pane, double Ring, double Glass)
{
    constexpr int Sides = 40;
    const auto Corner = [&](int I, double R, double O, double V)
    {
        const double A = 2. * 3.14159265358979 * I / Sides;
        const FVec Way = Is.Right * std::sin(A) + Up * std::cos(A);
        FShape::FCorner C;
        C.P = Is.At + Way * R + Is.Out * O; C.N = Is.Out; C.T = Is.Right; C.U = double(I) / Sides; C.V = V;
        return C;
    };
    const auto Top = [](int I) { return std::cos(2. * 3.14159265358979 * I / Sides); };
    const double Wide = std::min(Pane * .2, 13.);
    for (int I = 0; I < Sides; ++I)
    {
        const int K = I + 1;
        const auto In = [&](int J) { return Pane - Wide * (.62 + .38 * Top(J)); };
        On.Quad(Corner(I, Pane - .5, Glass + .5, .63 - .08 * Top(I)), Corner(K, Pane - .5, Glass + .5, .63 - .08 * Top(K)), Corner(K, In(K), Glass + .5, .97), Corner(I, In(I), Glass + .5, .97));
        const auto Off = [&](int J) { return Ring + 1.8 + 6.5 - 3.5 * Top(J); };
        On.Quad(Corner(I, Ring + 1.8, .7, .68 + .08 * Top(I)), Corner(K, Ring + 1.8, .7, .68 + .08 * Top(K)), Corner(K, Off(K), .7, .97), Corner(I, Off(I), .7, .97));
    }
}

/** Along the foot of a wall. Way: where it stands on the ground, from its left end to the right, each with the way the wall looks there. High and Proud in cm. */
inline void Skirting(FShape& On, const std::vector<FVec>& Way, const std::vector<FVec>& Looks, double High, double Proud, double Past, bool bCapLeft = true, bool bCapRight = true)
{
    if (Way.size() < 2 || Way.size() != Looks.size()) return;
    const std::vector<FKnot> Line = {{-3., Proud}, {High - 2.2, Proud}, {High - 1.2, Proud - .35, true}, {High - .4, Proud - 1.1, true}, {High + .5, -.6}};
    std::vector<FStation> S;
    double Along = Past;
    for (size_t I = 0; I < Way.size(); ++I)
    {
        FStation At;
        if (I > 0) Along += (Way[I] - Way[I - 1]).Size();
        At.At = Way[I];
        At.Across = At.LitAcross = Up;
        At.Out = At.LitOut = Looks[I];
        At.Along = Along;
        S.push_back(At);
    }
    // The picture has the top of it at .52 and the ground at .74.
    Sweep(On, S, Line, Sheet * .742, Sheet * .515);
    const std::vector<FKnot> End = {{-3., -.6}, {-3., Proud}, {High - 2.2, Proud}, {High - .4, Proud - 1.1}, {High + .5, -.6}};
    if (bCapLeft) Cap(On, S.front(), End, Up ^ Looks.front(), Sheet * .7);
    if (bCapRight) Cap(On, S.back(), End, Looks.back() ^ Up, Sheet * .7);
}

/** Draws an outline along the foot of a wall that turns: its corners are cut to fit, and where it only bends the light goes round it. Sides: which way the wall looks between a place and the next. */
inline void Follow(FShape& On, const std::vector<FVec>& Way, const std::vector<FVec>& Sides, const std::vector<FKnot>& Line, double Past, double V0, double V1, bool bRing = false)
{
    const size_t Many = Sides.size();
    if (Way.size() < 2 || Many != (bRing ? Way.size() : Way.size() - 1)) return;
    const auto Slant = [](const FVec& A, const FVec& B) { return (A + B) * (1. / std::max(.3, 1. + (A | B))); };
    double Along = Past;
    for (size_t I = 0; I < Many; ++I)
    {
        const bool bBefore = bRing || I > 0, bAfter = bRing || I + 1 < Many;
        const FVec &Is = Sides[I], &Before = Sides[(I + Many - 1) % Many], &After = Sides[(I + 1) % Many];
        FStation A, B;
        A.At = Way[I]; B.At = Way[(I + 1) % Way.size()];
        A.Across = A.LitAcross = B.Across = B.LitAcross = Up;
        A.Out = bBefore ? Slant(Before, Is) : Is; B.Out = bAfter ? Slant(Is, After) : Is;
        A.LitOut = bBefore && (Before | Is) > .9 ? (Before + Is).Unit() : Is;
        B.LitOut = bAfter && (After | Is) > .9 ? (After + Is).Unit() : Is;
        A.Along = Along; Along += (B.At - A.At).Size(); B.Along = Along;
        Sweep(On, {A, B}, Line, V0, V1);
    }
}

/** The same skirting round bends and corners. */
inline void SkirtingRound(FShape& On, const std::vector<FVec>& Way, const std::vector<FVec>& Sides, double High, double Proud, double Past, bool bRing = false)
{
    if (Way.size() < 2 || Sides.empty()) return;
    const std::vector<FKnot> Line = {{-3., Proud}, {High - 2.2, Proud}, {High - 1.2, Proud - .35, true}, {High - .4, Proud - 1.1, true}, {High + .5, -.6}};
    Follow(On, Way, Sides, Line, Past, Sheet * .742, Sheet * .515, bRing);
    if (bRing) return;
    double Long = 0.;
    for (size_t I = 1; I < Way.size(); ++I) Long += (Way[I] - Way[I - 1]).Size();
    const std::vector<FKnot> End = {{-3., -.6}, {-3., Proud}, {High - 2.2, Proud}, {High - .4, Proud - 1.1}, {High + .5, -.6}};
    FStation L, R;
    L.At = Way.front(); R.At = Way.back();
    L.Across = L.LitAcross = R.Across = R.LitAcross = Up;
    L.Out = L.LitOut = Sides.front(); R.Out = R.LitOut = Sides.back();
    L.Along = Past; R.Along = Past + Long;
    Cap(On, L, End, Up ^ Sides.front(), Sheet * .7);
    Cap(On, R, End, Sides.back() ^ Up, Sheet * .7);
}

constexpr double DustWide = 21.;            // how far the dirt reaches from the wall, in cm
/** What lies in the corner between a wall and the ground: a flat strip on the ground with a picture of its own, V from 0 where there is nothing to .5 at the wall. It fades towards an end that is one. */
inline void Dust(FShape& On, const std::vector<FVec>& Way, const std::vector<FVec>& Sides, double Proud, double Past, bool bRing = false, bool bFadeLeft = true, bool bFadeRight = true)
{
    const size_t Many = Sides.size();
    if (Way.size() < 2 || Many != (bRing ? Way.size() : Way.size() - 1)) return;
    const auto Slant = [](const FVec& A, const FVec& B) { return (A + B) * (1. / std::max(.3, 1. + (A | B))); };
    double Long = 0.;
    for (size_t I = 0; I < Many; ++I) Long += (Way[(I + 1) % Way.size()] - Way[I]).Size();
    if (Long < 30.) return;
    const double Fade = std::min(40., Long * .4);
    double Along = 0.;
    for (size_t I = 0; I < Many; ++I)
    {
        const FVec A = Way[I], B = Way[(I + 1) % Way.size()], &Is = Sides[I];
        const FVec Oa = bRing || I > 0 ? Slant(Sides[(I + Many - 1) % Many], Is) : Is, Ob = bRing || I + 1 < Many ? Slant(Is, Sides[(I + 1) % Many]) : Is;
        const double Step = (B - A).Size();
        // It is cut where its fading begins and ends, so that the picture is not pulled askew.
        std::vector<double> Cuts = {0., Step};
        for (const double Each : {Fade - Along, Fade * .5 - Along, Long - Fade - Along, Long - Fade * .5 - Along}) if (Each > .5 && Each < Step - .5) Cuts.push_back(Each);
        std::sort(Cuts.begin(), Cuts.end());
        for (size_t K = 1; K < Cuts.size(); ++K)
        {
            const auto Corner = [&](double At, bool bWall)
            {
                const double T = Step > 0. ? At / Step : 0., Is_ = Along + At;
                double Left = bRing || !bFadeLeft ? 1. : std::min(1., Is_ / Fade), Right = bRing || !bFadeRight ? 1. : std::min(1., (Long - Is_) / Fade);
                FShape::FCorner C;
                C.P = A + (B - A) * T + (Oa + (Ob - Oa) * T) * (bWall ? Proud - .3 : Proud + DustWide) + Up * (bWall ? .7 : .4);
                C.N = Up; C.T = (B - A).Unit();
                C.U = (Past + Is_) / Sheet; C.V = bWall ? .49 * std::max(0., std::min(Left, Right)) : 0.;
                return C;
            };
            On.Quad(Corner(Cuts[K - 1], false), Corner(Cuts[K], false), Corner(Cuts[K], true), Corner(Cuts[K - 1], true));
        }
        Along += Step;
    }
}

/** Round a post: the same outline along every side of it, with its corners cut to fit. Base: the height its outline is counted from. */
inline void Collar(FShape& On, const std::vector<FVec>& Outline, double Base, const std::vector<FKnot>& Line, double Past, double V0, double V1 = -1.)
{
    const size_t Many = Outline.size();
    if (Many < 3) return;
    std::vector<FVec> Side(Many);           // counter-clockwise from above: outside is to the right of the way round
    for (size_t I = 0; I < Many; ++I) { const FVec D = Outline[(I + 1) % Many] - Outline[I]; Side[I] = FVec{D.Y, -D.X, 0.}.Unit(); }
    const auto Slant = [&](size_t I) { const FVec &A = Side[(I + Many - 1) % Many], &B = Side[I]; return (A + B) * (1. / std::max(.3, 1. + (A | B))); };
    double Along = Past;
    for (size_t I = 0; I < Many; ++I)
    {
        const size_t J = (I + 1) % Many;
        FStation A, B;
        A.At = {Outline[I].X, Outline[I].Y, Base}; B.At = {Outline[J].X, Outline[J].Y, Base};
        A.Across = A.LitAcross = B.Across = B.LitAcross = Up;
        A.Out = Slant(I); B.Out = Slant(J);
        // A round one is lit as if it were round.
        const FVec &Before = Side[(I + Many - 1) % Many], &After = Side[J];
        A.LitOut = (Before | Side[I]) > .93 ? (Before + Side[I]).Unit() : Side[I];
        B.LitOut = (After | Side[I]) > .93 ? (After + Side[I]).Unit() : Side[I];
        A.Along = Along; Along += (B.At - A.At).Size(); B.Along = Along;
        Sweep(On, {A, B}, Line, V0, V1);
    }
}
}
