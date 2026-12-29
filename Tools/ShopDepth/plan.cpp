// Tries the shops without the engine, with the same code as the game: who sells what, where things stand, and whether anybody can get in.
//   clang++ -std=c++20 -O2 -I Source/GulfPrototype Tools/ShopDepth/plan.cpp -o plan && ./plan Resources/PalmDetail/ShopDepth [3] [puts.txt] < boxes
// 3: the three kinds of before. One thing a line, centimetres: W and F with six numbers are walls and flat things (x0 x1 y0 y1 z0 z1), N glass of any kind, B what else stands there, P a pane that looks at
// the avenue (x y0 y1 z0 z1), L the leaf of a door (where it turns x y, then its box), C a chair on the pavement (x y). A line of the answer for each shop, then what is wrong with it.
#include "PalmShopPlan.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <string>

using namespace PalmShopPlan;
namespace
{
const char* const Names[] = {"FloorChecker", "FloorOak", "WallSlats", "WallTiles", "WallBeads", "Counter", "BackBarA", "BackBarB", "BackGlow", "Menu0", "Menu1", "Menu2", "Espresso", "Case", "CaseGlow", "Till", "Stool", "Table",
    "Chair", "Pendant", "PendantGlow", "Cord", "Planter", "Bench", "Frame0", "Frame1", "Frame2", "Frame3", "SignCafe", "SignSurf", "SignGift", "DeckCafe", "DeckSurf", "DeckGift", "Neon", "NeonBack", "Hours", "OpenCard", "Bronze",
    "Plate", "Pull", "Boards", "Rail", "TeeWall", "Shelves", "FloorDark", "FloorClay", "FloorCream", "FloorChess", "WallPlum", "WallSage", "WallWhite", "WallWine", "CoverWall", "RecordBin", "FlowerStand", "FlowerShelf", "HangPlant",
    "BreadRack", "BarberStation", "BarberGlow", "BarberChair", "PoleGlow", "Strip", "Groove", "SignRecords", "SignFlowers", "SignBakery", "SignBarber", "DeckRecords", "DeckFlowers", "DeckBakery", "DeckBarber"};
static_assert(sizeof(Names) / sizeof(*Names) == Shapes);
// Restock.phs: two other arrangements of each of these. They stand where the first one stands, so all that is found out here holds for them if none reaches out of its box.
constexpr int Restocked[] = {TeeWall, TeeWall, Shelves, Shelves, CoverWall, CoverWall, RecordBin, RecordBin, BreadRack, BreadRack};
const char* const Sells[] = {"cafe", "surf", "gift", "records", "flowers", "bakery", "barber"};

struct FShape { FBlock Is; int Tris; };

bool Read(const std::string& File, std::vector<FShape>& Into)
{
    std::FILE* const In = std::fopen(File.c_str(), "rb");
    if (!In) return false;
    uint32_t Head[3];
    bool bGood = std::fread(Head, 4, 3, In) == 3;
    for (uint32_t K = 0; bGood && K < Head[2]; ++K)
    {
        uint32_t Two[2];
        bGood = std::fread(Two, 4, 2, In) == 2;
        FShape S{{1e9, -1e9, 1e9, -1e9, 1e9, -1e9}, int(Two[1] / 3)};
        for (uint32_t I = 0; bGood && I < Two[0]; ++I)
        {
            float V[3];
            bGood = std::fread(V, 4, 3, In) == 3;
            S.Is = {std::min(S.Is.X0, double(V[0])), std::max(S.Is.X1, double(V[0])), std::min(S.Is.Y0, double(V[1])), std::max(S.Is.Y1, double(V[1])), std::min(S.Is.Z0, double(V[2])), std::max(S.Is.Z1, double(V[2]))};
        }
        std::fseek(In, long(Two[0] * 18 + Two[1] * 2), SEEK_CUR);
        Into.push_back(S);
    }
    std::fclose(In);
    return bGood;
}

// A thing as it stands: its foot as a turned rectangle, and from where to where it is high.
struct FThing { int Shape, Shop; double X[4], Y[4], Z0, Z1; FBlock Box; };

FThing Stand(const FPut& P, const FShape& S, double X, double Y, double Z)
{
    FThing T{P.Shape, 0, {}, {}, Z + P.Z + S.Is.Z0 * P.Sz, Z + P.Z + S.Is.Z1 * P.Sz, {}};
    const double A = P.Yaw * 3.14159265358979 / 180., C = std::cos(A), N = std::sin(A), Xs[] = {S.Is.X0, S.Is.X1, S.Is.X1, S.Is.X0}, Ys[] = {S.Is.Y0, S.Is.Y0, S.Is.Y1, S.Is.Y1};
    T.Box = {1e9, -1e9, 1e9, -1e9, T.Z0, T.Z1};
    for (int I = 0; I < 4; ++I)
    {
        T.X[I] = X + P.X + Xs[I] * P.Sx * C - Ys[I] * P.Sy * N;
        T.Y[I] = Y + P.Y + Xs[I] * P.Sx * N + Ys[I] * P.Sy * C;
        T.Box.X0 = std::min(T.Box.X0, T.X[I]); T.Box.X1 = std::max(T.Box.X1, T.X[I]); T.Box.Y0 = std::min(T.Box.Y0, T.Y[I]); T.Box.Y1 = std::max(T.Box.Y1, T.Y[I]);
    }
    return T;
}

/** How deep two things are in one another; below 0: how far apart. */
double Into(const FThing& A, const FThing& B)
{
    double Least = std::min(A.Z1, B.Z1) - std::max(A.Z0, B.Z0);
    for (const FThing* T : {&A, &B}) for (int I = 0; I < 2; ++I)
    {
        double Nx = T->X[I + 1] - T->X[I], Ny = T->Y[I + 1] - T->Y[I];
        const double L = std::hypot(Nx, Ny);
        if (L < 1e-6) continue;
        Nx /= L; Ny /= L;
        double A0 = 1e9, A1 = -1e9, B0 = 1e9, B1 = -1e9;
        for (int K = 0; K < 4; ++K) { const double P = A.X[K] * Nx + A.Y[K] * Ny, Q = B.X[K] * Nx + B.Y[K] * Ny; A0 = std::min(A0, P); A1 = std::max(A1, P); B0 = std::min(B0, Q); B1 = std::max(B1, Q); }
        Least = std::min(Least, std::min(A1, B1) - std::max(A0, B0));
    }
    return Least;
}
FThing Block(const FBlock& B) { return {-1, -1, {B.X0, B.X1, B.X1, B.X0}, {B.Y0, B.Y0, B.Y1, B.Y1}, B.Z0, B.Z1, B}; }

bool Skin(int S) { return S <= WallBeads || (S >= FloorDark && S <= WallWine); }
bool OfDoor(int S) { return S >= Neon && S <= Pull; }
bool Hung(int S) { return (S >= Pendant && S <= Cord) || (S >= Menu0 && S <= Menu2) || (S >= Frame0 && S <= SignGift) || S == HangPlant || S == Strip || S == Groove || (S >= SignRecords && S <= SignBarber) || S == CoverWall || S == BarberGlow || S == BackGlow || S == CaseGlow || S == PoleGlow; }
}

int main(int Count, char** Words)
{
    if (Count < 2) return 2;
    std::vector<FShape> Kit;
    if (!Read(std::string(Words[1]) + "/Shop.phs", Kit) || !Read(std::string(Words[1]) + "/Kinds.phs", Kit) || Kit.size() != Shapes) { std::fprintf(stderr, "no shapes\n"); return 2; }
    std::vector<FShape> Again;
    if (!Read(std::string(Words[1]) + "/Restock.phs", Again) || Again.size() != std::size(Restocked)) { std::fprintf(stderr, "no other arrangements\n"); return 2; }
    int Reaching = 0;
    for (size_t I = 0; I < Again.size(); ++I)
    {
        const FBlock &New = Again[I].Is, &Old = Kit[Restocked[I]].Is;
        const double Out = std::max({Old.X0 - New.X0, New.X1 - Old.X1, Old.Y0 - New.Y0, New.Y1 - Old.Y1, Old.Z0 - New.Z0, New.Z1 - Old.Z1});
        if (Out > .01) { ++Reaching; std::printf("%s, arrangement %zu: %.2f cm out of the box of the first\n", Names[Restocked[I]], I % 2 + 2, Out); }
    }
    const bool bSeven = Count < 3 || std::strcmp(Words[2], "3") != 0;
    std::FILE* const Out = Count > 3 ? std::fopen(Words[3], "w") : nullptr;
    std::vector<FBlock> Walls, Flats, Glasses, Others;
    std::vector<FPane> Panes;
    std::vector<FLeaf> Leaves;
    std::vector<FSeat> Chairs;
    char Is = 0;
    double A[8];
    while (std::scanf(" %c", &Is) == 1)
    {
        const int Many = Is == 'P' ? 5 : Is == 'L' ? 8 : Is == 'C' ? 2 : 6;
        for (int I = 0; I < Many; ++I) if (std::scanf("%lf", A + I) != 1) return 2;
        const FBlock B{A[0], A[1], A[2], A[3], A[4], A[5]};
        if (Is == 'W') Walls.push_back(B); else if (Is == 'F') Flats.push_back(B); else if (Is == 'N') Glasses.push_back(B); else if (Is == 'B') Others.push_back(B);
        else if (Is == 'P') Panes.push_back({A[0], A[1], A[2], A[3], A[4]}); else if (Is == 'C') Chairs.push_back({A[0], A[1]}); else if (Is == 'L') Leaves.push_back({A[0], A[1], {A[2], A[3], A[4], A[5], A[6], A[7]}});
    }
    int Seen = 0, Bare = 0, Faults = 0, All = 0, Tris = 0;
    std::vector<FFront> Shops = Find(Panes, Leaves, Chairs, Walls, Flats, Seen, Bare);
    if (bSeven) { ShareSeven(Shops); Divide(Shops, Walls, Flats, Glasses, Leaves); } else ShareThree(Shops);
    std::vector<FThing> Every;
    std::vector<int> Used(Shapes);
    for (size_t N = 0; N < Shops.size(); ++N)
    {
        const FFront& F = Shops[N];
        std::vector<FPut> Puts;
        Furnish(F.Room, F.Kind, bSeven, Puts);
        std::map<std::string, int> Bad;
        std::vector<FThing> Here;
        int Pieces = 0, Mine = 0, Gone = 0, Standing = 0;
        double Door = 1e9, Glass = 1e9;
        const char* Nearest = "-";
        for (const FPut& P : Puts)
        {
            FThing T = Stand(P, Kit[P.Shape], F.Is.X, F.Mid(), F.Floor);
            T.Shop = int(N);
            const std::string Name = Names[P.Shape];
            const bool bSkin = Skin(P.Shape), bDoor = OfDoor(P.Shape), bHung = Hung(P.Shape), bFloor = P.Shape == FloorChecker || P.Shape == FloorOak || (P.Shape >= FloorDark && P.Shape <= FloorChess);
            double Ground = 0.;
            // The game leaves out what has no floor under it.
            if ((bFloor || (!bHung && !bDoor && !bSkin && P.Z < 1.)) && !Level(Flats, (T.Box.X0 + T.Box.X1) * .5, (T.Box.Y0 + T.Box.Y1) * .5, F.Floor + 4., false, 8., Ground)) { ++Gone; continue; }
            ++Pieces; Mine += Kit[P.Shape].Tris; ++Used[P.Shape];
            if (Out) std::fprintf(Out, "%d %.2f %.2f %.2f %.1f %.4f %.4f %.4f %zu %d\n", P.Shape, P.X + F.Is.X, P.Y + F.Mid(), P.Z + F.Floor, P.Yaw, P.Sx, P.Sy, P.Sz, N, F.Kind);
            if (bDoor) continue;
            if (!bSkin && T.Box.X1 > F.Is.X - 2.) ++Bad[Name + " through the glass"];
            if (bFloor && T.Box.X1 > F.Is.X - 2.) ++Bad[Name + " outside"];
            if (T.Z1 > F.Floor + F.Room.Tall + 1.) ++Bad[Name + " through the ceiling"];
            // A skin has the ceiling of the hall over the side that one sees; else it stands outside the house.
            if (const double Turn = P.Yaw * 3.14159265358979 / 180., Up = F.Floor + 140.; bSkin && !bFloor && !Level(Flats, P.X + F.Is.X + std::cos(Turn) * 12., P.Y + F.Mid() + std::sin(Turn) * 12., Up, true, 420., Ground)) ++Bad[Name + " under the open sky"];
            if (bSkin) continue;
            Glass = std::min(Glass, F.Is.X - T.Box.X1);
            for (const FBlock& W : Walls) if (Into(T, Block(W)) > 3.) { ++Bad[Name + " in a wall"]; break; }
            for (const FBlock& G : Glasses) if (std::fabs(G.X0 - F.Is.X) > 9. && Into(T, Block(G)) > 0.) { ++Bad[Name + " in a side window"]; break; }
            for (const FLeaf& L : Leaves) if (Into(T, Block(L.Is)) > 0.) { ++Bad[Name + " in a door"]; break; }
            if (T.Box.Y1 > F.Mid() + F.Room.Left + 45. || T.Box.Y0 < F.Mid() - F.Room.Right - 45.) ++Bad[Name + " beyond the shop"];
            if (F.Room.Gap > 0. && T.Z0 < F.Floor + 205.)
            {
                // From the opening, as wide as the doorway, to the nearest edge.
                double Off = 1e9;
                for (int I = 0; I < 4; ++I) for (int K = 0; K <= 20; ++K)
                {
                    const double X = T.X[I] + (T.X[(I + 1) % 4] - T.X[I]) * K / 20., Y = T.Y[I] + (T.Y[(I + 1) % 4] - T.Y[I]) * K / 20.;
                    Off = std::min(Off, std::hypot(X - F.Is.X, std::max(0., std::fabs(Y - F.Mid()) - F.Room.Gap)));
                }
                if (Off < Door) { Door = Off; Nearest = Names[P.Shape]; }
            }
            if (!bHung && P.Z < 1.)
            {
                ++Standing;
                for (const FBlock& B : Others) { FBlock Q{B.X0 + 6., B.X1 - 6., B.Y0 + 6., B.Y1 - 6., B.Z0 + 9., B.Z1 - 4.}; if (Q.X0 < Q.X1 && Q.Y0 < Q.Y1 && Into(T, Block(Q)) > 0.) { ++Bad[Name + " in a thing of the map"]; break; } }
            }
            if (P.Shape != Cord) Here.push_back(T);
        }
        // Two things in one place. A chair belongs under its table, lamps in their shades and before their shelves.
        const auto Pair = [](int A_, int B_, int P, int Q) { return (A_ == P && B_ == Q) || (A_ == Q && B_ == P); };
        for (size_t I = 0; I < Here.size(); ++I) for (size_t K = 0; K < I; ++K)
        {
            const int P = Here[I].Shape, Q = Here[K].Shape;
            if (Pair(P, Q, Table, Chair) || Pair(P, Q, Pendant, PendantGlow) || Pair(P, Q, Case, CaseGlow) || Pair(P, Q, BarberStation, BarberGlow) || Pair(P, Q, DeckBarber, PoleGlow) || (P == BackGlow && (Q == BackBarA || Q == BackBarB || Q == BreadRack || Q == BackGlow))
                || (Q == BackGlow && (P == BackBarA || P == BackBarB || P == BreadRack))) continue;
            if (Into(Here[I], Here[K]) > 3.) ++Bad[std::string(Names[Q]) + " and " + Names[P] + " in one place"];
        }
        for (const FThing& T : Here) for (const FThing& O : Every) if (Into(T, O) > 1.) ++Bad[std::string(Names[T.Shape]) + " in the shop next door"];
        Every.insert(Every.end(), Here.begin(), Here.end());
        // How wide somebody may be who walks from the door to a metre and a half before the far end of the shop.
        int Wide = 0;
        double End = 0.;
        for (const FPut& P : Puts) if (Skin(P.Shape)) End = std::min(End, P.X);
        if (F.Room.Gap > 0.)
            for (int Body = 200; Body >= 40 && !Wide; Body -= 10)
            {
                constexpr int Side = 10, Half = 60;
                const int Deep = int(-End / Side);
                std::vector<char> Shut(size_t(Deep * (Half * 2 + 1)), 0), Was = Shut;
                for (int I = 0; I < Deep; ++I) for (int J = -Half; J <= Half; ++J)
                {
                    const double X = F.Is.X - 30. - I * Side, Y = F.Mid() + J * Side, R = Body * .5;
                    const FThing Me = Block({X - R, X + R, Y - R, Y + R, F.Floor + 12., F.Floor + 195.});
                    bool bShut = Y - R < F.Mid() - F.Room.Right || Y + R > F.Mid() + F.Room.Left || (I * Side < R + 10. && std::fabs(double(J * Side)) + R > F.Room.Gap);
                    for (const FThing& T : Here) if (!bShut && T.Box.X0 < X + R && T.Box.X1 > X - R && T.Box.Y0 < Y + R && T.Box.Y1 > Y - R) bShut = Into(Me, T) > 0.;
                    Shut[size_t(I * (Half * 2 + 1) + J + Half)] = bShut;
                }
                std::vector<int> Go;
                for (int J = -Half; J <= Half; ++J) if (std::fabs(double(J * Side)) + Body * .5 <= F.Room.Gap && !Shut[size_t(J + Half)]) { Go.push_back(J + Half); Was[size_t(J + Half)] = 1; }
                for (size_t G = 0; G < Go.size() && !Wide; ++G)
                {
                    const int I = Go[G] / (Half * 2 + 1), J = Go[G] % (Half * 2 + 1);
                    if (I * Side > std::min(-End - 330., 420.)) Wide = Body;
                    const int Next[][2] = {{I + 1, J}, {I - 1, J}, {I, J + 1}, {I, J - 1}};
                    for (const auto& T : Next)
                        if (T[0] >= 0 && T[0] < Deep && T[1] >= 0 && T[1] <= Half * 2) if (const size_t At = size_t(T[0] * (Half * 2 + 1) + T[1]); !Shut[At] && !Was[At]) { Was[At] = 1; Go.push_back(int(At)); }
                }
            }
        if (N && Shops[N - 1].Kind == F.Kind) ++Bad["the same as next door"];
        std::printf("%zu %s y=%.0f glass=%.0f door=%s seats=%d room=%.0fx%.0f end=%.0f ours=%d%d sides=%zu pieces=%d standing=%d tris=%d nothing_under=%d near_glass=%.0f ", N + 1, Sells[F.Kind], F.Mid(), F.Room.Half * 2., F.Room.Gap > 0. ? "yes" : "window", F.Seats, F.Room.Left + F.Room.Right, F.Room.Deep, -End,
            F.Room.bOwnRight, F.Room.bOwnLeft, F.Room.Sides.size(), Pieces, Standing, Mine, Gone, Glass);
        if (F.Room.Gap > 0.) std::printf("near_door=%.0f(%s) way_in=%d ", Door, Nearest, Wide);
        std::printf("%s\n", Bad.empty() ? "clean" : "FAULTS");
        for (const auto& [What, Times] : Bad) { std::printf("    %s: %d\n", What.c_str(), Times); ++Faults; }
        All += Pieces; Tris += Mine;
    }
    int Draws = 0;
    for (const int Each : Used) Draws += Each > 0;
    std::printf("shops=%zu fronts=%d bare=%d pieces=%d tris=%d shapes=%d again=%zu reaching=%d faults=%d\n", Shops.size(), Seen, Bare, All, Tris, Draws, Again.size(), Reaching, Faults + Reaching);
    if (Out) std::fclose(Out);
    return Faults + Reaching ? 1 : 0;
}
