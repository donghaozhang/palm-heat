// Tries the plan of the shops without the engine: clang++ -std=c++20 -I Source/GulfPrototype Tools/ShopDepth/plan.cpp -o plan && ./plan kind < boxes
// One thing a line: W and F with six numbers are walls and flat things (x0 x1 y0 y1 z0 z1), P is the pane (x y0 y1 z0 z1), G the doorway (half, height), S another window (y0 y1 low, from the middle).
#include "PalmShopPlan.h"
#include <cstdio>
#include <cstdlib>

int main(int Count, char** Words)
{
    using namespace PalmShopPlan;
    std::vector<FBlock> Walls, Flats;
    std::vector<FPut> Puts;
    FPane Pane{};
    FRoom Room;
    double A[6], Gap = 0., Head = 0., Floor = 0.;
    char Kind = 0;
    while (std::scanf(" %c", &Kind) == 1)
    {
        const int Many = Kind == 'W' || Kind == 'F' ? 6 : Kind == 'P' ? 5 : Kind == 'G' ? 2 : 3;
        for (int I = 0; I < Many; ++I) if (std::scanf("%lf", A + I) != 1) return 2;
        if (Kind == 'W') Walls.push_back({A[0], A[1], A[2], A[3], A[4], A[5]});
        if (Kind == 'F') Flats.push_back({A[0], A[1], A[2], A[3], A[4], A[5]});
        if (Kind == 'P') Pane = {A[0], A[1], A[2], A[3], A[4]};
        if (Kind == 'G') { Gap = A[0]; Head = A[1]; }
        if (Kind == 'S') Room.Wings.push_back({A[0], A[1], A[2]});
    }
    if (!Measure(Walls, Flats, Pane, Room, Floor)) { std::fprintf(stderr, "no room\n"); return 1; }
    Room.Gap = Gap; Room.Head = Head;
    Furnish(Room, Count > 1 ? std::atoi(Words[1]) : Cafe, Puts);
    std::fprintf(stderr, "deep %.0f left %.0f right %.0f tall %.0f door %d floor %.0f walls %zu puts %zu\n", Room.Deep, Room.Left, Room.Right, Room.Tall, int(Room.bDoor), Floor, Room.Walls.size(), Puts.size());
    for (const FPut& P : Puts) std::printf("%d %.2f %.2f %.2f %.1f %.4f %.4f %.4f\n", P.Shape, P.X + Pane.X, P.Y + (Pane.Y0 + Pane.Y1) * .5, P.Z + Floor, P.Yaw, P.Sx, P.Sy, P.Sz);
}
