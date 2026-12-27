#pragma once

// Places for the promenade additions, not a list of packages or assets.
// X is the *new* glazing plane, Y the centre. Each unit has to find a backing
// wall in the running world before it can contribute light, geometry or bodies.
namespace PalmBoardwalk
{
enum class EFit { Window, Returns, Arcade, Lobby, Band, Patio };
struct FLease
{
    int X, Y, Z, Width;
    int Name, Look;  // PalmFrontArt::Board / PalmFrontShapes scheme
    EFit Fit;
    bool DoorRight;
};

inline constexpr FLease Row[] = {
    // At the pavement cafes all the tables and seating belong to the original
    // street. Only dress the fascia. No new pavement obstacles at either end.
    {-1633, 2950, 50, 754, 24, 1, EFit::Patio, false},
    {-1282, 12150, 50, 686, 16, 2, EFit::Patio, true},
    {-1480, 25650, 50, 382, 27, 5, EFit::Window, false},
    {-1682, 27150, 50, 1100, 23, 4, EFit::Band, false},
    // The hotel on the approach to the changeover. Keep the original
    // garden and curved corners. Nothing new below the awnings opens here.
    {-1620, 30284, 50, 398, 13, 7, EFit::Window, true},
    {-1220, 30984, 50, 390, 13, 7, EFit::Window, false},
    {-1220, 31584, 50, 790, 22, 1, EFit::Returns, false},
    {-1220, 32283, 50, 604, 4, 6, EFit::Returns, true},
    // Leave the actual recess of each arcade empty. The next four bays
    // have independent signs, thresholds and deep shop windows.
    {-1166, 33670, 0, 384, 0, 8, EFit::Lobby, false},
    {-1177, 34242, 0, 720, 2, 0, EFit::Window, true},
    {-1177, 35020, 0, 828, 5, 1, EFit::Window, true},
    {-1177, 35724, 0, 556, 14, 7, EFit::Window, false},
    {-1177, 36204, 0, 380, 27, 5, EFit::Window, false},
    {-1180, 36798, 0, 704, 18, 8, EFit::Arcade, true},
    {-1180, 37548, 0, 704, 22, 8, EFit::Arcade, true},
    {-1166, 38170, 0, 382, 0, 8, EFit::Lobby, true}
};
inline constexpr int Count = int(sizeof(Row) / sizeof(Row[0]));

constexpr bool FramesFit()
{
    for (int I = 0; I < Count; ++I)
    {
        const FLease& Spot = Row[I];
        if (Spot.Width < 360 || Spot.Name < 0 || Spot.Name >= 28 || Spot.Look < 0 || Spot.Look >= 10) return false;
        for (int J = 0; J < I; ++J)
            if (Spot.X == Row[J].X && 2 * (Spot.Y - Row[J].Y) < Spot.Width + Row[J].Width) return false;
    }
    return true;
}
static_assert(FramesFit(), "Two businesses share the same piece of pavement");
}
