// Checks the marks of bullets in lacquer without the engine: the same code as the game's, PalmPaintScarShape.h.
//   c++ -std=c++17 -O2 -I Source/GulfPrototype Tools/Vehicles/paint_scar_check.cpp -lz -o /tmp/scar && /tmp/scar [Resources/PalmDetail/Arcade/Calima.phv]
// 1. A mark is laid on a door that stands open by any amount; then the door swings and the car drives, pitches and heaves. The mark has to stay on the same spot of the metal.
// 2. No two are alike, all look outwards, none is wider or narrower than it should be, none hangs over the edge of a panel.
// 3. With the file of the car: what a bullet meets there, seen from the right, and how the marks lie on the real metal.
#include "PalmPaintScarShape.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>
using namespace PalmScar;

static int Bad = 0;
static void Ask(bool bOk, const char* What) { printf("%s  %s\n", bOk ? "ok  " : "BAD ", What); if (!bOk) ++Bad; }

struct Pose          // a turn (as three axes) and a place
{
    V3 X{ 1, 0, 0 }, Y{ 0, 1, 0 }, Z{ 0, 0, 1 }, At;
    V3 Out(const V3& P) const { return At + X * P.X + Y * P.Y + Z * P.Z; }
    V3 Way(const V3& P) const { return X * P.X + Y * P.Y + Z * P.Z; }
    V3 In(const V3& P) const { const V3 D = P - At; return { Dot(D, X), Dot(D, Y), Dot(D, Z) }; }
    V3 InWay(const V3& P) const { return { Dot(P, X), Dot(P, Y), Dot(P, Z) }; }
    Pose On(const Pose& Parent) const { return { Parent.Way(X), Parent.Way(Y), Parent.Way(Z), Parent.Out(At) }; }
};
static Pose Turned(float Yaw, float Pitch, float Roll, const V3& At)
{
    const float a = Yaw * .0174533f, b = Pitch * .0174533f, c = Roll * .0174533f;
    const V3 X{ std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b) };
    const V3 S = Unit(Cross({ 0, 0, 1 }, X)), U = Cross(X, S);
    return { X, S * std::cos(c) + U * std::sin(c), U * std::cos(c) - S * std::sin(c), At };
}
static float Ease(float A, float B, float T) { T = (T - A) / (B - A); T = T < 0 ? 0 : T > 1 ? 1 : T; return T * T * (3 - 2 * T); }
/** The door of the car: off its seal, out on the pin, then up into the air. */
static Pose Door(float Open)
{
    const float Unseat = Ease(0, .102f, Open), Yaw = -4.1f * Ease(0, .043f, Open) * (1 - Ease(.103f, .259f, Open));
    return Turned(Yaw + 180.f, 77.f * Ease(.286f, 1.f, Open), 0.f, V3{ 92.f, 71.f + 2.6f * Unseat + 19.f * Ease(.083f, .335f, Open), 48.f + .8f * Ease(0, .076f, Open) });
}
static Pose Car(float T) { return Turned(90.f + 40.f * T, 2.5f * std::sin(5 * T), 3.f * std::sin(7 * T), V3{ -540.f + 900.f * T, 10309.f + 2400.f * T, 30.f + 4.f * std::sin(9 * T) }); }

struct Mesh
{
    std::vector<V3> P, N; std::vector<unsigned> I; std::vector<unsigned char> K; std::vector<int> Slot;
    FSoup Soup() const { return { P.data(), N.data(), I.data(), K.data(), int(K.size()) }; }
};
/** A panel that is round both ways: 120 by 60 cm, its outside at -Y of its own mesh. */
static Mesh Panel()
{
    Mesh M;
    constexpr int W = 31, H = 16;
    for (int J = 0; J < H; ++J) for (int I = 0; I < W; ++I)
    {
        const float X = -60.f + 4.f * I, Z = -30.f + 4.f * J;
        M.P.push_back({ X, X * X / 520.f + Z * Z / 170.f, Z }); M.N.push_back(Unit({ X / 260.f, -1.f, Z / 85.f }));
    }
    for (int J = 0; J + 1 < H; ++J) for (int I = 0; I + 1 < W; ++I)
    {
        const unsigned A = J * W + I;
        for (unsigned V : { A, A + 1, A + W + 1, A, A + W + 1, A + W }) M.I.push_back(V);
        M.K.push_back(Lacquer); M.K.push_back(Lacquer);
    }
    return M;
}
static bool Outwards(const FSheet& S)
{
    for (int F = 0; F < S.Faces; ++F)
    {
        const unsigned short* V = S.Face + 3 * F;
        if (Dot(Cross(S.At[V[2]] - S.At[V[0]], S.At[V[1]] - S.At[V[0]]), S.Out) <= 0.f) return false;     // the engine's front
    }
    return true;
}

static void OnPanel()
{
    const Mesh M = Panel();
    std::vector<int> Near(4096);
    FDice Dice(77);
    int Laid = 0, Alike = 0; float Drift = 0, Low = 9, High = -9, Narrow = 99, Broad = 0; bool bOut = true;
    std::vector<FSheet> All;
    for (int Shot = 0; Shot < 60; ++Shot)
    {
        const float Open = Shot % 3 ? Dice.Next() : 0.f, Time = Dice.Next();
        const Pose Then = Door(Open).On(Car(Time));
        // A bullet, in the world: from somewhere outside to a place on the panel.
        const V3 Aim{ Dice.In(-50, 50), 4.f, Dice.In(-24, 24) }, Eye{ Aim.X + Dice.In(-90, 90), -260.f, Aim.Z + Dice.In(-40, 90) };
        const V3 From = Then.Out(Eye), Way = Unit(Then.Out(Aim) - From);
        FMet Met; FSheet S;
        if (!Meet(M.Soup(), nullptr, 0, Then.In(From), Then.InWay(Way), 600.f, Met) || !Lay(M.Soup(), Met, 1000 + Shot, Near.data(), int(Near.size()), S)) continue;
        ++Laid; bOut &= Outwards(S);
        Low = std::fmin(Low, S.Least); High = std::fmax(High, S.Most); Narrow = std::fmin(Narrow, S.Wide); Broad = std::fmax(Broad, S.Wide);
        for (const FSheet& O : All) { float D = 0; for (int I = 0; I < FSheet::Sides; ++I) D += std::fabs(Long(S.At[1 + 5 * FSheet::Sides + I] - S.At[0]) - Long(O.At[1 + 5 * FSheet::Sides + I] - O.At[0])); Alike += D < .8f; }
        All.push_back(S);
        // Now the door goes on to any other place and the car drives off. Everything is measured in the world.
        const V3 Mark = Then.In(Then.Out(S.Middle));
        for (int K = 0; K <= 20; ++K)
        {
            const Pose Now = Door(K / 20.f).On(Car(Time + K * .13f));
            Mesh World = M;
            for (V3& P : World.P) P = Now.Out(P);
            for (V3& P : World.N) P = Now.Way(P);
            const V3 Out = Now.Way(S.Out), Over = Now.Out(S.At[0]) + Out * 1.f;
            FMet On;
            if (!Meet(World.Soup(), Near.data(), 0, Over, Out * -1.f, 2.f, On) && !Meet(World.Soup(), nullptr, 0, Over, Out * -1.f, 2.f, On)) { Drift = 9; continue; }
            Drift = std::fmax(Drift, Long(On.At - Now.Out(Mark)));          // under its middle there is still the metal that was hit
        }
    }
    printf("      %d marks, drift %.4f cm, %.3f to %.3f cm over the metal, %.1f to %.1f cm wide\n", Laid, Drift, Low, High, Narrow, Broad);
    Ask(Laid >= 55, "nearly every shot at the panel leaves a mark");
    Ask(Drift < .02f, "the door swings, the car drives: the mark stays where the metal was hit");
    Ask(Low > .05f && High < .2f, "it lies over the metal by one to two millimetres");
    Ask(Narrow >= 3.f && Broad <= 6.f, "between three and six centimetres wide");
    Ask(Alike == 0, "no two have the same outline");
    Ask(bOut, "all faces look outwards");
    // Many at one place, as somebody shoots who stands still: the last five lie apart by more than their own unevenness, and of the older ones little is left under them.
    for (const int Shots : { 5, 12, 24 })
    {
        FSheet Pile[25]; const FSheet* All[25]; FMet Met; bool bClear = Meet(M.Soup(), nullptr, 0, { 7, -100, 3 }, { 0, 1, 0 }, 300, Met);
        for (int K = 0; K < Shots && bClear; ++K)
        {
            bClear = Lay(M.Soup(), Met, 300 + K, Near.data(), int(Near.size()), Pile[K]);
            for (int I = 0; I < K; ++I) Cover(Pile[I], Pile[K]);
            All[K] = &Pile[K];
        }
        int Left = 0, Whole = 0;
        for (int K = 0; K < Shots && bClear; ++K)
        {
            const float Up = Rise(All, Shots, K);
            if (K > Shots - 5) bClear &= Up - Rise(All, Shots, K - 1) > .02f;
            bClear &= Up + Pile[K].Most < .3f;
            if (K < Shots - 5) { Left += Pile[K].Faces; Whole += Pile[K].Wanted; }
        }
        Pile[Shots] = Pile[0]; Pile[Shots].Middle.X += 9.f; All[Shots] = &Pile[Shots];
        printf("      %d at one place: %d of %d faces left of those before the last five\n", Shots, Left, Whole);
        Ask(bClear && Left * 4 <= Whole && Pile[Shots - 1].Faces == Pile[Shots - 1].Wanted && Rise(All, Shots + 1, Shots) == 0.f,
            "of marks at one place the later lies over the earlier, one beside them lies as low as ever");
    }
    // At the very edge: nothing may hang in the air.
    bool bOver = false; int Cut = 0;
    for (int Shot = 0; Shot < 40; ++Shot)
    {
        FMet Met; FSheet S;
        const float X = 60.f - Dice.In(.3f, 2.4f);
        if (!Meet(M.Soup(), nullptr, 0, { X, -100, Dice.In(-20, 20) }, { 0, 1, 0 }, 300, Met) || !Lay(M.Soup(), Met, 50 + Shot, Near.data(), int(Near.size()), S)) continue;
        ++Cut;
        for (int F = 0; F < 3 * S.Faces; ++F) bOver |= S.At[S.Face[F]].X > 60.05f;
    }
    Ask(Cut > 10 && !bOver, "at the edge of a panel it is cut off there");
    Ask(std::fabs(Drum({ 0, -100, 0 }, { 0, 1, 0 }, {}, 34, 13) - 87) < .01f && Drum({ 0, -100, 40 }, { 0, 1, 0 }, {}, 34, 13) < 0 && std::fabs(Drum({ -100, 0, 0 }, { 1, 0, 0 }, {}, 34, 13) - 66) < .01f, "a wheel stops a bullet, and only there");
}

static bool OfFile(const char* Path, Mesh* Out, V3* Pivot)
{
    FILE* F = fopen(Path, "rb");
    if (!F) return false;
    std::vector<unsigned char> Zip; unsigned char B[65536];
    for (size_t N; (N = fread(B, 1, sizeof(B), F)) > 0;) Zip.insert(Zip.end(), B, B + N);
    fclose(F);
    uint32_t Head[3]; memcpy(Head, Zip.data(), 12);
    std::vector<unsigned char> Raw(Head[1]); uLongf Size = Head[1];
    if (Head[0] != 0x31564850u || uncompress(Raw.data(), &Size, Zip.data() + 12, Zip.size() - 12) != Z_OK) return false;
    size_t At = 384;
    const auto U = [&] { uint32_t V; memcpy(&V, &Raw[At], 4); At += 4; return V; };
    const auto Fl = [&] { float V; memcpy(&V, &Raw[At], 4); At += 4; return V; };
    const uint32_t Pics = U(), Mats = U(), Parts = U();
    for (uint32_t I = 0; I < Pics; ++I) { U(); const uint32_t W = U(), H = U(); At += size_t(W) * H * 3; }
    At += Mats * 44;
    for (uint32_t K = 0; K < Parts && K < 3; ++K)
    {
        Pivot[K] = { Fl(), Fl(), Fl() }; Mesh& M = Out[K];
        for (uint32_t G = U(); G > 0; --G)
        {
            const uint32_t Slot = U(), Many = U(), Use[3] = { U(), U(), U() }, First = uint32_t(M.P.size());
            for (uint32_t I = 0; I < Many; ++I, At += 48) { float X[12]; memcpy(X, &Raw[At], 48); M.P.push_back({ X[0], X[1], X[2] }); M.N.push_back({ X[3], X[4], X[5] }); }
            for (uint32_t I = 0; I < Use[0]; ++I) { uint16_t V; memcpy(&V, &Raw[At + 2 * I], 2); M.I.push_back(First + V); }
            At += 2 * (Use[0] + Use[1] + Use[2]);
            for (uint32_t I = 0; I < Use[0] / 3; ++I) { M.K.push_back(Slot == 11 || Slot == 10 ? Lacquer : Slot == 1 ? Glass : Other); M.Slot.push_back(int(Slot)); }
        }
    }
    return true;
}
static void OnCar(const char* Path)
{
    Mesh M[3]; V3 Pivot[3];
    if (!OfFile(Path, M, Pivot)) { Ask(false, "the file of the car can be read"); return; }
    printf("      faces: body %d, doors %d %d\n", M[0].Soup().Faces, M[1].Soup().Faces, M[2].Soup().Faces);
    std::vector<int> Near(20000);
    int Hits = 0, Laid = 0; float Low = 9, High = -9; double Ms = 0; bool bOut = true;
    // From the right, a little downwards, as somebody who stands on the pavement shoots. Up the page is up, the nose is on the right.
    for (float Z = 104; Z >= 24; Z -= 5)
    {
        std::string Row;
        for (float X = -150; X <= 150; X += 6)
        {
            // The meshes look backwards: half a turn about the upright.
            const V3 From{ X, 330, Z + 40 }, Way = Unit(V3{ 0, -250, -40 + 0 });
            int Best = -1; FMet Met; Met.Far = 600;
            const auto Start = std::chrono::steady_clock::now();
            for (int K = 0; K < 3; ++K)
            {
                FMet One; const V3 L = From - Pivot[K];
                if (Meet(M[K].Soup(), nullptr, 0, { -L.X, -L.Y, L.Z }, { -Way.X, -Way.Y, Way.Z }, Met.Far, One)) { Met = One; Best = K; }
            }
            if (Best < 0) { Row += ' '; continue; }
            const int Kind = M[Best].K[Met.Face];
            Row += Kind == Glass ? 'o' : Kind == Other ? '.' : M[Best].Slot[Met.Face] == 10 ? '=' : Best == 2 ? '#' : '+';
            if (Kind != Lacquer) continue;
            FSheet S; ++Hits;
            const bool bDone = Lay(M[Best].Soup(), Met, unsigned(Hits * 97), Near.data(), int(Near.size()), S);
            Ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
            if (!bDone) { Row.back() = 'x'; continue; }
            ++Laid; bOut &= Outwards(S); Low = std::fmin(Low, S.Least); High = std::fmax(High, S.Most);
        }
        printf("  z=%3.0f |%s|\n", Z, Row.c_str());
    }
    printf("      # door  + body  = black sill  o glass  . something else  x too narrow a place\n      %d of %d marks laid, %.3f to %.3f cm over the metal, %.1f ms each, beside the game\n", Laid, Hits, Low, High, Ms / std::fmax(1, Hits));
    Ask(Hits > 100 && Laid >= .9 * Hits, "nine of ten shots at the lacquer of the real car leave a mark");
    Ask(Low > .015f && High < .31f, "none sinks into the real metal, none stands off it");
    Ask(bOut, "all faces look outwards on the real car");
}
int main(int Count, char** Words)
{
    OnPanel();
    if (Count > 1) OnCar(Words[1]);
    printf(Bad ? "%d BAD\n" : "all ok\n", Bad);
    return Bad ? 1 : 0;
}
