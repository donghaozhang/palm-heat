#pragma once

#include <algorithm>
#include <cmath>

// A car that touches the skirt overlaps it by a hair. Driving along that side
// never changes the overlap, so a plain overlap test holds the crawler there
// for good. This tells a step that goes along or away from one that goes in.
namespace PalmCrawlerSlip
{
// Centre, the three unit axes and the half sizes, cm. The same tilted box the
// sweep tests, so a grade or a kerb can not make the two disagree.
struct FPlate { double At[3] = {}, Axis[3][3] = {}, Half[3] = {}; };

inline constexpr double Skin = .5;       // up to here a step may keep the overlap as it is
inline constexpr double Deepest = 30.;   // past this it is no touch: held as before
inline constexpr double Gains = 1.e-5;

// Widest gap over the faces and the edge pairs. Below zero: how deep they overlap.
inline double Gap(const FPlate& A, const FPlate& B)
{
    const auto Dot = [](const double* P, const double* Q) { return P[0]*Q[0] + P[1]*Q[1] + P[2]*Q[2]; };
    const double Way[3] = {B.At[0] - A.At[0], B.At[1] - A.At[1], B.At[2] - A.At[2]};
    double Best = -1.e9;
    const auto Try = [&](const double* N)
    {
        double Reach = 0.;
        for (int I = 0; I < 3; ++I) Reach += A.Half[I]*std::abs(Dot(A.Axis[I], N)) + B.Half[I]*std::abs(Dot(B.Axis[I], N));
        Best = std::max(Best, std::abs(Dot(Way, N)) - Reach);
    };
    for (int I = 0; I < 3; ++I) { Try(A.Axis[I]); Try(B.Axis[I]); }
    for (const auto& P : A.Axis) for (const auto& Q : B.Axis)
    {
        double N[3] = {P[1]*Q[2] - P[2]*Q[1], P[2]*Q[0] - P[0]*Q[2], P[0]*Q[1] - P[1]*Q[0]};
        const double Size = std::sqrt(Dot(N, N));
        if (Size < 1.e-4) continue;
        for (double& V : N) V /= Size;
        Try(N);
    }
    return Best;
}

// Never lets a step in deeper, so it can not lead through the car.
inline bool Leaves(const FPlate& Now, const FPlate& Next, const FPlate& Car)
{
    const double Was = Gap(Now, Car), Is = Gap(Next, Car);
    if (!std::isfinite(Was) || !std::isfinite(Is) || Was > .02 || Was < -Deepest) return false;
    return Is >= Was + (Was < -Skin ? Gains : -1.e-7);
}
}
