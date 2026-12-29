#pragma once

#include <cmath>

// The mark that a bullet leaves in lacquer, as a small sheet that lies on the metal: where its corners are and which three make a face.
// Numbers only, no engine: Tools/Vehicles/paint_scar_check.cpp builds the same code by itself. All in the space of the mesh that was hit, in cm, so whatever that
// mesh does later, the sheet does too.
namespace PalmScar
{
struct V3
{
    float X = 0.f, Y = 0.f, Z = 0.f;
    V3 operator+(const V3& B) const { return { X + B.X, Y + B.Y, Z + B.Z }; }
    V3 operator-(const V3& B) const { return { X - B.X, Y - B.Y, Z - B.Z }; }
    V3 operator*(float S) const { return { X * S, Y * S, Z * S }; }
};
inline float Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
inline V3 Cross(const V3& A, const V3& B) { return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
inline float Long(const V3& A) { return std::sqrt(Dot(A, A)); }
inline V3 Unit(const V3& A) { const float L = Long(A); return L > 1.e-8f ? A * (1.f / L) : V3{ 0.f, 0.f, 1.f }; }

enum EKind : unsigned char { Other, Lacquer, Glass };

/** The faces of a mesh. Kind: one for each face. */
struct FSoup { const V3* At = nullptr; const V3* Facing = nullptr; const unsigned* Index = nullptr; const unsigned char* Kind = nullptr; int Faces = 0; };
struct FMet { int Face = -1; float Far = 0.f; V3 At, Facing; };

/** The first face on the way that looks towards whoever comes. Only: these faces and no others. */
inline bool Meet(const FSoup& S, const int* Only, int Many, const V3& From, const V3& Way, float Reach, FMet& Out)
{
    Out.Face = -1; Out.Far = Reach;
    for (int I = 0, N = Only ? Many : S.Faces; I < N; ++I)
    {
        const int F = Only ? Only[I] : I;
        const unsigned* const V = S.Index + 3 * F;
        const V3 &A = S.At[V[0]], E1 = S.At[V[1]] - A, E2 = S.At[V[2]] - A, P = Cross(Way, E2);
        const float Det = Dot(E1, P);
        if (std::fabs(Det) < 1.e-7f) continue;
        const V3 To = From - A;
        const float U = Dot(To, P) / Det;
        if (U < -1.e-5f || U > 1.00001f) continue;
        const V3 Q = Cross(To, E1);
        const float W = Dot(Way, Q) / Det, Far = Dot(E2, Q) / Det;
        if (W < -1.e-5f || U + W > 1.00001f || Far < 0.f || Far >= Out.Far) continue;
        const V3 N3 = Unit(S.Facing[V[0]] * (1.f - U - W) + S.Facing[V[1]] * U + S.Facing[V[2]] * W);
        if (Dot(N3, Way) > 0.f) continue;           // seen from behind
        Out.Face = F; Out.Far = Far; Out.At = From + Way * Far; Out.Facing = N3;
    }
    return Out.Face >= 0;
}

/** How far it is to a wheel: a drum that lies along Y. Below 0: the way goes past it. */
inline float Drum(const V3& From, const V3& Way, const V3& Middle, float Radius, float Half)
{
    const V3 O = From - Middle;
    float In = -1.e9f, Out = 1.e9f;
    if (std::fabs(Way.Y) < 1.e-6f) { if (std::fabs(O.Y) > Half) return -1.f; }
    else
    {
        const float A = (-Half - O.Y) / Way.Y, B = (Half - O.Y) / Way.Y;
        In = std::fmin(A, B); Out = std::fmax(A, B);
    }
    const float A = Way.X * Way.X + Way.Z * Way.Z, B = O.X * Way.X + O.Z * Way.Z, C = O.X * O.X + O.Z * O.Z - Radius * Radius;
    if (A < 1.e-9f) { if (C > 0.f) return -1.f; }
    else
    {
        const float D = B * B - A * C;
        if (D < 0.f) return -1.f;
        In = std::fmax(In, (-B - std::sqrt(D)) / A); Out = std::fmin(Out, (-B + std::sqrt(D)) / A);
    }
    return Out < In || Out < 0.f ? -1.f : std::fmax(In, 0.f);
}

struct FDice
{
    unsigned Is;
    explicit FDice(unsigned Seed) : Is(Seed * 2654435761u + 12345u) { if (!Is) Is = 1u; }
    float Next() { Is ^= Is << 13; Is ^= Is >> 17; Is ^= Is << 5; return float(Is & 0xffffffu) / 16777216.f; }
    float In(float A, float B) { return A + (B - A) * Next(); }
};

/** One mark. Uv: from -1 to 1 over its own field of the picture, whatever its outline. */
struct FSheet
{
    enum { Sides = 26, Rings = 6, Flakes = 5, FlakeSides = 6, MostCorners = 1 + Sides * Rings + Flakes * (1 + FlakeSides), MostFaces = Sides * (2 * Rings - 1) + Flakes * FlakeSides };
    V3 At[MostCorners], Facing[MostCorners], Along;
    float U[MostCorners], V[MostCorners];
    unsigned short Face[3 * MostFaces];
    int Corners = 0, Faces = 0, Wanted = 0;
    V3 Middle, Out;             // on the metal itself
    float Wide = 0.f;           // across, cm
    float Least = 0.f, Most = 0.f;          // how high it lies over the metal
    int Field = 0;              // which of the four pictures
};

constexpr float Lift = .12f;

/** Lays the sheet on whatever lacquer there is round that place. false: there is too little of it. Near: room for the faces round about, NearRoom of them. */
inline bool Lay(const FSoup& S, const FMet& Hit, unsigned Seed, int* Near, int NearRoom, FSheet& Out)
{
    constexpr float Pi = 3.14159265f;
    FDice Dice(Seed);
    for (int I = 0; I < 4; ++I) Dice.Next();
    const V3 N = Hit.Facing, C = Hit.At;
    int Many = 0;
    for (int F = 0; F < S.Faces && Many < NearRoom; ++F)
    {
        if (S.Kind[F] != Lacquer) continue;
        const V3 &A = S.At[S.Index[3 * F]], &B = S.At[S.Index[3 * F + 1]], &D = S.At[S.Index[3 * F + 2]];
        const auto Off = [](float P, float Q, float R, float At) { const float Lo = std::fmin(P, std::fmin(Q, R)), Hi = std::fmax(P, std::fmax(Q, R)); return At < Lo ? Lo - At : At > Hi ? At - Hi : 0.f; };
        if (Off(A.X, B.X, D.X, C.X) > 5.5f || Off(A.Y, B.Y, D.Y, C.Y) > 5.5f || Off(A.Z, B.Z, D.Z, C.Z) > 5.5f) continue;
        Near[Many++] = F;
    }
    // Its own frame: the picture's right, the picture's down, and out of the metal.
    const float Turn = Dice.In(0.f, 2.f * Pi);
    const V3 Side = Unit(Cross(std::fabs(N.Z) < .8f ? V3{ 0.f, 0.f, 1.f } : V3{ 1.f, 0.f, 0.f }, N)), Up = Cross(N, Side);
    const V3 T = Side * std::cos(Turn) + Up * std::sin(Turn), B = Cross(N, T);
    const float R = Dice.In(1.9f, 2.55f);
    const float A2 = Dice.In(0.f, 6.28f), A3 = Dice.In(0.f, 6.28f), A5 = Dice.In(0.f, 6.28f), S2 = Dice.In(.05f, .17f), S3 = Dice.In(.04f, .12f), S5 = Dice.In(.03f, .08f);
    float Edge[FSheet::Sides];
    for (int I = 0; I < FSheet::Sides; ++I)
    {
        const float W = 2.f * Pi * I / FSheet::Sides;
        Edge[I] = 1.f + S2 * std::sin(2.f * W + A2) + S3 * std::sin(3.f * W + A3) + S5 * std::sin(5.f * W + A5) + (I % 2 ? 1.f : -1.f) * Dice.In(0.f, .10f);
    }
    bool bThere[FSheet::MostCorners];
    float High[FSheet::MostCorners];
    Out.Corners = Out.Faces = Out.Wanted = 0;
    Out.Middle = C; Out.Out = N; Out.Along = T; Out.Field = int(Dice.Next() * 4.f) & 3;
    float Far = 0.f;
    const auto Corner = [&](float P, float Q, float U, float V)
    {
        const int I = Out.Corners++;
        FMet Met;
        const V3 Over = C + T * P + B * Q + N * 1.6f;
        bThere[I] = Meet(S, Near, Many, Over, N * -1.f, 3.2f, Met) && Dot(Met.Facing, N) > .35f;
        const V3 At = bThere[I] ? Met.At : C + T * P + B * Q;
        High[I] = Dot(At - C, N);
        Out.Facing[I] = bThere[I] ? Met.Facing : N;
        Out.At[I] = At + Out.Facing[I] * Lift;
        Out.U[I] = U; Out.V[I] = V;
        if (bThere[I]) Far = std::fmax(Far, std::sqrt(P * P + Q * Q));
        return I;
    };
    const auto Face = [&](int I, int J, int K)
    {
        ++Out.Wanted;
        if (!bThere[I] || !bThere[J] || !bThere[K]) return;
        const auto Step = [&](int P, int Q) { const float D = High[P] - High[Q]; const V3 W = Out.At[P] - Out.At[Q]; return std::fabs(D) > .05f + .8f * std::sqrt(std::fmax(0.f, Dot(W, W) - D * D)); };
        if (Step(I, J) || Step(J, K) || Step(K, I)) return;             // over the edge of a panel
        if (Dot(Unit(Cross(Out.At[K] - Out.At[I], Out.At[J] - Out.At[I])), N) < .25f) return;         // round a corner: it would look the other way
        unsigned short* const To = Out.Face + 3 * Out.Faces++;
        To[0] = (unsigned short)I; To[1] = (unsigned short)J; To[2] = (unsigned short)K;
    };
    static const float Ring[FSheet::Rings] = { .16f, .30f, .46f, .64f, .84f, 1.f };
    Corner(0.f, 0.f, 0.f, 0.f);
    if (!bThere[0]) return false;
    for (int K = 0; K < FSheet::Rings; ++K)
        for (int I = 0; I < FSheet::Sides; ++I)
        {
            const float W = 2.f * Pi * I / FSheet::Sides, Co = std::cos(W), Si = std::sin(W), Is = R * Ring[K] * (1.f + (Edge[I] - 1.f) * Ring[K]);
            Corner(Is * Co, Is * Si, .97f * Ring[K] * Co, .97f * Ring[K] * Si);
        }
    for (int I = 0; I < FSheet::Sides; ++I)
    {
        const int J = (I + 1) % FSheet::Sides;
        Face(0, 1 + J, 1 + I);
        for (int K = 0; K + 1 < FSheet::Rings; ++K)
        {
            const int P = 1 + K * FSheet::Sides + I, Q = 1 + K * FSheet::Sides + J, Pn = P + FSheet::Sides, Qn = Q + FSheet::Sides;
            Face(P, Q, Qn); Face(P, Qn, Pn);
        }
    }
    const int Main = Out.Faces, MainWanted = Out.Wanted;
    // Crumbs of lacquer that have come off beside it.
    for (int F = 0; F < FSheet::Flakes; ++F)
    {
        const float W = Dice.In(0.f, 2.f * Pi), Off = Dice.In(1.18f, 1.42f) * R, Size = Dice.In(.11f, .30f), Co = std::cos(W), Si = std::sin(W);
        const int First = Corner(Off * Co, Off * Si, .74f * Co, .74f * Si);
        for (int I = 0; I < FSheet::FlakeSides; ++I)
        {
            const float A = 2.f * Pi * I / FSheet::FlakeSides, Is = Size * Dice.In(.6f, 1.25f);
            Corner(Off * Co + Is * std::cos(A), Off * Si + Is * std::sin(A), .74f * Co + .06f * std::cos(A), .74f * Si + .06f * std::sin(A));
        }
        for (int I = 0; I < FSheet::FlakeSides; ++I) Face(First, First + 1 + (I + 1) % FSheet::FlakeSides, First + 1 + I);
    }
    Out.Wide = 2.f * R;
    if (Main * 5 < MainWanted * 2) return false;
    // Between its corners the metal may stand higher than the sheet does: there the corners go up, two and a half millimetres over the metal at most. What still sinks in
    // or bridges a gap is left out.
    float Raised[FSheet::MostCorners] = {};
    for (int Round = 0; Round < 4; ++Round)
    {
        const bool bLast = Round == 3;
        Out.Least = 1.e6f; Out.Most = -1.e6f;
        int Kept = 0;
        for (int F = 0; F < Out.Faces; ++F)
        {
            const unsigned short V[3] = { Out.Face[3 * F], Out.Face[3 * F + 1], Out.Face[3 * F + 2] };
            const V3 Up3 = Unit(Out.Facing[V[0]] + Out.Facing[V[1]] + Out.Facing[V[2]]);
            float Low = 1.e6f, Top = -1.e6f;
            for (int I = 0; I < 4; ++I)
            {
                const V3 M = I == 3 ? (Out.At[V[0]] + Out.At[V[1]] + Out.At[V[2]]) * (1.f / 3.f) : (Out.At[V[I]] + Out.At[V[(I + 1) % 3]]) * .5f;
                FMet Met;
                const float Gap = Meet(S, Near, Many, M + Up3 * 1.f, Up3 * -1.f, 2.f, Met) ? Met.Far - 1.f : 9.f;
                Low = std::fmin(Low, Gap); Top = std::fmax(Top, Gap);
            }
            if (bLast)
            {
                if (Low < .02f || Top > .30f || Dot(Unit(Cross(Out.At[V[2]] - Out.At[V[0]], Out.At[V[1]] - Out.At[V[0]])), N) < .15f) continue;
                for (int I = 0; I < 3; ++I) Out.Face[3 * Kept + I] = V[I];
                ++Kept;
            }
            else if (Low < .07f)
                for (const unsigned short I : V)
                    if (const float More = std::fmin(.13f, Raised[I] + .075f - Low) - Raised[I]; More > 0.f) { Out.At[I] = Out.At[I] + Out.Facing[I] * More; Raised[I] += More; }
            Out.Least = std::fmin(Out.Least, Low); Out.Most = std::fmax(Out.Most, Top);
        }
        if (bLast) Out.Faces = Kept;
    }
    if (Out.Most < Out.Least) Out.Least = Out.Most = 0.f;
    return Out.Faces * 5 >= Out.Wanted * 2;
}

/** How much higher a mark lies for those under it, cm: of two at one height, now this one shows and now that one, in crumbs. All: the marks on that piece, the oldest first.
    Six heights are all there are; in a higher pile it is the later ones that lie apart. */
inline float Rise(const FSheet* const* All, int Many, int Which)
{
    int Under = 0, Over = 0;
    for (int I = 0; I < Many; ++I)
    {
        const V3 Off = All[I]->Middle - All[Which]->Middle; const float Near = .8f * (All[I]->Wide + All[Which]->Wide);
        if (I != Which && Dot(Off, Off) < Near * Near) ++(I < Which ? Under : Over);
    }
    const int Level = (Under + Over < 5 ? Under + Over : 5) - Over;
    return Level > 0 ? .03f * Level : 0.f;
}

/** Takes away the faces of an older mark that lie wholly under a later one, for those that Rise cannot keep apart. */
inline void Cover(FSheet& Old, const FSheet& New)
{
    const V3 Gap = Old.Middle - New.Middle;
    if (New.Faces < New.Wanted || Dot(Old.Out, New.Out) < .8f || Dot(Gap, Gap) > Old.Wide * New.Wide) return;          // one with holes hides nothing
    const V3 Side = New.Along, Down = Cross(New.Out, Side);
    float X[FSheet::Sides], Y[FSheet::Sides];
    for (int I = 0; I < FSheet::Sides; ++I) { const V3 P = New.At[1 + (FSheet::Rings - 1) * FSheet::Sides + I] - New.Middle; X[I] = Dot(P, Side); Y[I] = Dot(P, Down); }
    bool bUnder[FSheet::MostCorners];
    for (int C = 0; C < Old.Corners; ++C)
    {
        const V3 P = Old.At[C] - New.Middle;
        const float U = Dot(P, Side), V = Dot(P, Down);
        bUnder[C] = false;
        for (int I = 0, J = FSheet::Sides - 1; I < FSheet::Sides; J = I++)
            if ((Y[I] > V) != (Y[J] > V) && U < (X[J] - X[I]) * (V - Y[I]) / (Y[J] - Y[I]) + X[I]) bUnder[C] = !bUnder[C];
    }
    int Kept = 0;
    for (int F = 0; F < Old.Faces; ++F)
    {
        const unsigned short* const V = Old.Face + 3 * F;
        if (bUnder[V[0]] && bUnder[V[1]] && bUnder[V[2]]) continue;
        for (int I = 0; I < 3; ++I) Old.Face[3 * Kept + I] = V[I];
        ++Kept;
    }
    Old.Faces = Kept;
}

// ---- What it looks like. Bare metal in the middle, pressed in by the bullet; the dark coat against rust; the grey primer; and the step up to the lacquer at the rim.

struct FLook { float R, G, B, High, Metal, Open, Smooth; };

inline float Speck(int X, int Y, unsigned Seed)
{
    unsigned H = unsigned(X) * 374761393u + unsigned(Y) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffffffu) / 16777216.f;
}
inline float Step(float A, float B, float X) { X = (X - A) / (B - A); X = X < 0.f ? 0.f : X > 1.f ? 1.f : X; return X * X * (3.f - 2.f * X); }
inline float Cloud(float X, float Y, unsigned Seed)
{
    const float A = std::floor(X), B = std::floor(Y), P = Step(0.f, 1.f, X - A), Q = Step(0.f, 1.f, Y - B);
    const int I = int(A), J = int(B);
    const float Top = Speck(I, J, Seed) * (1.f - P) + Speck(I + 1, J, Seed) * P, Low = Speck(I, J + 1, Seed) * (1.f - P) + Speck(I + 1, J + 1, Seed) * P;
    return (Top * (1.f - Q) + Low * Q) * 2.f - 1.f;
}
constexpr float Reach = 2.25f;          // cm from the middle of a picture to its rim, on a mark of middling size

/** U, V: from -1 to 1, the rim of the mark at a distance of one. High: cm. The colours are linear. */
inline FLook Look(int Field, float U, float V)
{
    const unsigned Seed = 100u + 37u * unsigned(Field);
    const float Off = std::sqrt(U * U + V * V), Co = Off > 1.e-4f ? U / Off : 1.f, Si = Off > 1.e-4f ? V / Off : 0.f;
    const auto Wave = [&](float Often, unsigned Which) { return Cloud(Co * Often + 40.f, Si * Often + 40.f, Seed + Which); };
    const float Fine = Cloud(U * 13.f + 60.f, V * 13.f + 60.f, Seed + 5u), Grain = Cloud(U * 34.f + 90.f, V * 34.f + 90.f, Seed + 6u);
    const float Turn = std::atan2(V, U), Streak = Cloud(Turn * 11.f + 70.f, Off * 5.f, Seed + 7u);
    const float Dish = .25f + .03f * Wave(1.6f, 1u), Bare = .50f + .09f * Wave(2.3f, 2u) + .045f * Wave(6.f, 3u) + .022f * Fine, Dark = Bare + .085f + .05f * Wave(3.1f, 4u) + .02f * Fine;
    const float bBare = 1.f - Step(Bare - .012f, Bare + .012f, Off), Primer = Step(Dark - .012f, Dark + .012f, Off), Wall = Step(.90f, .995f, Off + .02f * Fine);
    FLook L;
    const float In = Off < Dish ? 1.f - (Off / Dish) * (Off / Dish) : 0.f, Lip = (Off - Dish * 1.16f) / .055f;
    L.High = -.26f * In + .045f * std::exp(-Lip * Lip) + .014f * (1.f - bBare) + .018f * Primer + .045f * Wall + .0022f * Streak * bBare + .0012f * Grain;
    const float Steel = (.50f + .16f * Streak + .05f * Grain) * (1.f - .74f * In * In) * (Off < Dish * .5f ? .8f : 1.f);
    const float Grey = (.42f + .07f * Fine + .04f * Grain) * (1.f - .50f * Wall), Coat = .045f + .012f * Grain;
    const auto Mix = [&](float M, float C, float P) { const float A = C + (P - C) * Primer; return A + (M - A) * bBare; };
    L.R = Mix(Steel, Coat, Grey); L.G = Mix(Steel * 1.002f, Coat * 1.05f, Grey * .995f); L.B = Mix(Steel * 1.02f, Coat * 1.1f, Grey * .95f);
    L.Metal = bBare; L.Open = 1.f - .5f * In - .35f * Wall;
    L.Smooth = bBare * (.60f - .20f * In + .06f * Streak) + (1.f - bBare) * (.30f - .06f * Primer);
    return L;
}
}
