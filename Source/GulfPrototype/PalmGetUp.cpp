#include "PalmGetUp.h"

// Centimetres and degrees, +X his left, +Y before him. Hips; tilt and bend (to the left, forward); turn about his own length; nod (down), look (to the right);
// left hand, right hand, palms on the ground; left ankle, right ankle, their tilt forward (toes down) and sideways; where the capsule is.
struct FPalmStation
{
    float T, Hard, Hip[3], Tip[2], Bend[2], Spin, Nod, Look, HandL[3], HandR[3], Flat[2], FootL[3], FootR[3], ToeL[2], ToeR[2], Root[2];
};

namespace
{
const FPalmStation TumbleBack[] = {
    {0.f, 0, {0, -2, 92}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 92}, {-26, 0, 92}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {.18f, 0, {0, -20, 85}, {0, -14}, {0, 6}, 0, 8, 0, {44, 22, 128}, {-46, 14, 124}, {0, 0}, {20, 11, 9}, {-11, -16, 9}, {0, -14}, {0, -8}, {0, -14}},
    {.36f, 0, {0, -42, 52}, {0, -26}, {0, 22}, 0, 16, 0, {40, -58, 46}, {-42, -62, 42}, {.6f, .6f}, {19, 13, 9}, {-13, -2, 9}, {0, -10}, {0, -6}, {0, -34}},
    {.48f, 1, {0, -55, 16}, {0, -42}, {0, 26}, 0, 24, 0, {36, -86, 5}, {-38, -90, 5}, {1, 1}, {19, 14, 11}, {-14, 4, 11}, {0, -12}, {0, -10}, {0, -46}},
    {.63f, 1, {0, -61, 14}, {0, -72}, {0, 20}, 0, 34, 0, {47, -98, 4}, {-49, -102, 4}, {1, 1}, {20, 8, 36}, {-16, 2, 32}, {0, 10}, {0, 14}, {0, -54}},
    {.73f, 0, {0, -62, 17}, {0, -75}, {0, 13}, 0, 30, 0, {51, -96, 6}, {-53, -100, 6}, {.8f, .8f}, {20, 9, 31}, {-16, 6, 25}, {0, 4}, {0, -14}, {0, -57}},
    {.86f, 0, {0, -63, 13}, {0, -87}, {0, 6}, 0, 10, 2, {54, -90, 4}, {-56, -94, 4}, {1, 1}, {20, 7, 14}, {-16, 13, 11}, {0, -6}, {0, -46}, {0, -59}},
    {1.f, 0, {0, -63, 13}, {0, -86}, {0, 2}, 0, 2, 8, {50, -80, 4}, {-52, -84, 4}, {1, 1}, {19, 2, 9}, {-15, 19, 7}, {0, 0}, {-6, -68}, {0, -60}}};
// A knee gives, he sits down behind his heels with a hand there first, and his back goes on a little and comes up again. The last three only if he stays down.
const FPalmStation TumbleSeat[] = {
    {0.f, 0, {0, -2, 92}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 92}, {-26, 0, 92}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {.16f, 0, {-5, -9, 83}, {-5, -2}, {3, 10}, 0, 10, 0, {42, 30, 108}, {-46, 4, 100}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 10}, {0, -2}, {0, 20}, {0, -8}},
    {.33f, 0, {-8, -29, 60}, {-9, -14}, {5, 26}, 0, 14, 0, {44, 4, 80}, {-48, -52, 48}, {0, .4f}, {20, 12, 9}, {-11, -17, 12}, {0, -10}, {0, 34}, {0, -26}},
    {.46f, 0, {-8, -44, 36}, {-9, -26}, {5, 32}, 0, 20, 0, {42, -46, 40}, {-46, -86, 12}, {.4f, .9f}, {20, 13, 9}, {-13, -8, 11}, {0, -14}, {0, 18}, {0, -40}},
    {.53f, 0, {-6, -52, 24}, {-6, -33}, {4, 32}, 0, 24, 0, {39, -74, 16}, {-45, -93, 4}, {.8f, 1}, {19, 14, 10}, {-14, -3, 10}, {0, -16}, {0, 6}, {0, -45}},
    {.61f, 1, {-4, -57, 14}, {-4, -42}, {2, 28}, 0, 28, 0, {38, -89, 4}, {-46, -96, 4}, {1, 1}, {19, 14, 12}, {-14, 1, 10}, {0, -16}, {0, -4}, {0, -49}},
    {.73f, 0, {-2, -60, 14}, {-2, -61}, {0, 22}, 0, 32, 0, {44, -96, 4}, {-48, -100, 4}, {1, 1}, {20, 12, 24}, {-15, 3, 13}, {0, -8}, {0, -10}, {0, -53}},
    {.85f, 0, {-2, -61, 13}, {-1, -52}, {0, 28}, 0, 24, 0, {44, -95, 4}, {-48, -99, 4}, {1, 1}, {20, 9, 12}, {-15, 5, 9}, {0, -8}, {0, -10}, {0, -55}},
    {1.12f, 0, {0, -62, 13}, {0, -72}, {0, 20}, 0, 26, 0, {50, -96, 4}, {-52, -99, 4}, {1, 1}, {20, 7, 10}, {-16, 9, 9}, {0, -4}, {0, -20}, {0, -58}},
    {1.32f, 0, {0, -63, 13}, {0, -87}, {0, 5}, 0, 8, 2, {54, -90, 4}, {-56, -94, 4}, {1, 1}, {20, 5, 9}, {-16, 14, 9}, {0, -2}, {0, -46}, {0, -59}},
    {1.5f, 0, {0, -63, 13}, {0, -86}, {0, 2}, 0, 2, 8, {50, -80, 4}, {-52, -84, 4}, {1, 1}, {19, 2, 9}, {-15, 19, 7}, {0, 0}, {-6, -68}, {0, -60}}};
// Off the ground, on his back, over the right shoulder on to his face. Here the turn about his own length counts, and shoes and palms look where it takes them.
const FPalmStation TumbleOver[] = {
    {0.f, 0, {0, -2, 92}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 92}, {-26, 0, 92}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {.10f, 0, {0, -8, 95}, {0, -13}, {0, 4}, 0, 14, 0, {44, 30, 118}, {-46, 20, 112}, {0, 0}, {20, 16, 12}, {-11, -10, 14}, {0, -14}, {0, 12}, {0, -7}},
    {.25f, 0, {0, -30, 80}, {0, -40}, {0, 14}, 0, 24, 0, {52, 22, 108}, {-54, 14, 102}, {0, 0}, {20, 38, 40}, {-14, 26, 32}, {0, -34}, {0, -26}, {0, -26}},
    {.42f, 1, {0, -58, 16}, {0, -62}, {0, 24}, 6, 34, 0, {52, -74, 9}, {-56, -80, 7}, {.6f, .8f}, {20, 12, 50}, {-15, 4, 44}, {0, -42}, {0, -36}, {0, -50}},
    {.54f, 0, {-5, -64, 16}, {0, -84}, {0, 16}, 22, 26, 0, {34, -84, 38}, {-58, -104, 5}, {0, .6f}, {8, -4, 46}, {-18, -8, 36}, {0, -30}, {0, -30}, {-4, -58}},
    {.67f, 0, {-26, -66, 20}, {0, -85}, {0, 20}, 88, 10, 0, {-70, -96, 12}, {-46, -156, 6}, {.4f, .3f}, {-50, 0, 18}, {-40, 8, 9}, {0, 0}, {0, 0}, {-26, -62}},
    {.75f, 0, {-41, -67, 18}, {0, -85}, {0, 6}, 140, -4, 4, {-88, -104, 6}, {-20, -160, 5}, {.8f, .6f}, {-62, 18, 13}, {-41, 21.5f, 8}, {0, 60}, {0, 60}, {-41, -64}},
    {.84f, 0, {-52, -66, 15}, {0, -84}, {0, -3}, 180, -14, 18, {-92, -111, 4}, {-4, -144, 4}, {1, 1}, {-69, 20, 9}, {-37, 23, 8}, {0, 80}, {0, 80}, {-52, -65}}};
// On the way up the legs are first and the back after them.
const FPalmStation RiseBack[] = {
    {.34f, 0, {0, -62, 13}, {0, -56}, {0, 30}, 0, 26, 0, {30, -28, 48}, {-38, -94, 4}, {0, 1}, {19, -2, 9}, {-15, 6, 9}, {0, 0}, {0, -4}, {0, -56}},
    {.68f, 0, {-2, -50, 18}, {-6, -14}, {0, 36}, 0, 8, 0, {26, -4, 47}, {-40, -80, 4}, {0, 1}, {19, -2, 9}, {-14, -4, 9}, {0, 0}, {0, 0}, {0, -40}},
    {.98f, 0, {-3, -31, 37}, {-8, 22}, {0, 30}, 0, -14, 0, {26, 6, 50}, {-38, -48, 8}, {0, .7f}, {19, 4, 9}, {-13, -14, 9}, {0, 0}, {0, 14}, {0, -24}},
    {1.28f, 0, {0, -14, 64}, {0, 38}, {0, 26}, 0, -20, 0, {26, 18, 56}, {-26, 12, 56}, {0, 0}, {20, 10, 8.5f}, {-11, -19, 9}, {0, 0}, {0, 10}, {0, -8}},
    {1.56f, 0, {0, -8, 86}, {0, 25}, {0, 21}, 0, -6, 0, {25, 28, 71}, {-25, 18, 70}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {1.88f, 0, {0, -4, 92}, {0, 7}, {0, 12}, 0, 6, 0, {27, 20, 87}, {-26, 6, 87}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {2.9f, 0, {0, -2, 93}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 91}, {-26, 0, 91}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}}};
const FPalmStation TumbleFace[] = {
    {0.f, 0, {0, -2, 92}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 92}, {-26, 0, 92}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {.17f, 0, {0, 16, 86}, {0, 18}, {0, 8}, 0, -6, 0, {36, 60, 114}, {-38, 50, 106}, {0, 0}, {20, 11, 9}, {-11, -18, 12}, {0, 8}, {0, 32}, {0, 12}},
    {.34f, 0, {0, 33, 63}, {0, 40}, {0, 10}, 0, -18, 0, {28, 90, 60}, {-30, 88, 56}, {.7f, .7f}, {18, 8, 13}, {-13, -14, 14}, {0, 38}, {0, 50}, {0, 26}},
    {.46f, 1, {0, 39, 47}, {0, 56}, {0, 8}, 0, -30, 0, {27, 101, 5}, {-29, 99, 5}, {1, 1}, {17, 10, 11}, {-14, 0, 11}, {0, 72}, {0, 74}, {0, 34}},
    {.61f, 1, {0, 52, 24}, {0, 77}, {0, -6}, 0, -36, 0, {30, 101, 4}, {-32, 99, 4}, {1, 1}, {16, -18, 12}, {-14, -24, 12}, {0, 76}, {0, 78}, {0, 46}},
    {.72f, 1, {0, 56, 15}, {0, 85}, {0, -4}, 0, -28, 0, {35, 98, 4}, {-37, 96, 4}, {1, 1}, {16, -25, 10}, {-14, -27, 10}, {0, 80}, {0, 80}, {0, 52}},
    {.82f, 0, {0, 57, 18}, {0, 80}, {0, -10}, 0, -20, 10, {36, 98, 4}, {-38, 96, 4}, {1, 1}, {16, -26, 13}, {-14, -27, 12}, {0, 80}, {0, 80}, {0, 54}},
    {1.f, 0, {0, 57, 15}, {0, 84}, {0, -3}, 0, -10, 34, {41, 104, 4}, {-43, 90, 4}, {1, 1}, {17, -27, 9}, {-15, -27, 9}, {0, 82}, {0, 82}, {0, 56}}};
const FPalmStation RiseFace[] = {
    {.30f, 0, {0, 54, 17}, {0, 70}, {0, -12}, 0, -24, 0, {30, 94, 4}, {-32, 92, 4}, {1, 1}, {16, -22, 10}, {-14, -23, 10}, {0, 78}, {0, 78}, {0, 54}},
    {.62f, 0, {0, 34, 45}, {0, 66}, {0, 4}, 0, -20, 0, {28, 90, 4}, {-30, 88, 4}, {1, 1}, {15, 6, 10}, {-13, -2, 10}, {0, 72}, {0, 76}, {0, 46}},
    {.96f, 0, {0, 34, 51}, {0, 44}, {0, 14}, 0, -14, 0, {26, 74, 52}, {-28, 84, 5}, {0, .9f}, {18, 58, 9}, {-13, 2, 10}, {0, 0}, {0, 70}, {0, 42}},
    {1.26f, 0, {0, 41, 69}, {0, 37}, {0, 24}, 0, -16, 0, {26, 68, 60}, {-26, 66, 58}, {0, 0}, {20, 57, 8.5f}, {-12, 14, 11}, {0, 0}, {0, 36}, {0, 44}},
    {1.56f, 0, {0, 38, 87}, {0, 24}, {0, 21}, 0, -6, 0, {25, 73, 72}, {-25, 63, 71}, {0, 0}, {20, 56, 8.5f}, {-10, 25, 8.5f}, {0, 0}, {0, 4}, {0, 45}},
    {1.88f, 0, {0, 41, 92}, {0, 7}, {0, 12}, 0, 6, 0, {27, 65, 87}, {-26, 51, 87}, {0, 0}, {20, 56, 8.5f}, {-10, 25, 8.1f}, {0, 0}, {0, 0}, {0, 45}},
    {2.9f, 0, {0, 43, 93}, {0, 0}, {0, 0}, 0, 0, 0, {27, 62, 91}, {-26, 45, 91}, {0, 0}, {20, 56, 8.5f}, {-10, 25, 8.1f}, {0, 0}, {0, 0}, {0, 45}}};
// To the right; to the left it is the mirror of this.
const FPalmStation TumbleSide[] = {
    {0.f, 0, {0, -2, 92}, {0, 0}, {0, 0}, 0, 0, 0, {27, 17, 92}, {-26, 0, 92}, {0, 0}, {20, 11, 8.5f}, {-10, -20, 8.1f}, {0, 0}, {0, 0}, {0, 0}},
    {.18f, 0, {-17, 0, 86}, {-14, 0}, {-4, 4}, 0, 0, 0, {42, 14, 140}, {-62, 16, 100}, {0, 0}, {20, 11, 9}, {-13, -17, 9}, {-8, 0}, {0, 0}, {-12, 0}},
    {.36f, 0, {-36, 4, 54}, {-32, 10}, {4, 8}, 0, 2, 0, {14, 34, 108}, {-76, 18, 40}, {0, .7f}, {17, 10, 9}, {-15, -10, 9}, {-20, 0}, {-12, 0}, {-28, 2}},
    {.48f, 1, {-48, 4, 22}, {-52, 12}, {14, 8}, 0, 0, 0, {-14, 46, 72}, {-90, 20, 5}, {0, 1}, {12, 8, 12}, {-9, -4, 9}, {-34, 0}, {-34, 0}, {-40, 3}},
    {.64f, 1, {-52, 4, 20}, {-75, 10}, {12, 4}, 0, 0, 0, {-74, 46, 14}, {-102, 32, 4}, {.7f, 1}, {22, 8, 24}, {17, 0, 10}, {-60, 0}, {-72, 0}, {-48, 4}},
    {.76f, 0, {-53, 4, 23}, {-74, 10}, {4, 4}, 0, 6, 0, {-86, 48, 4}, {-106, 38, 4}, {1, 1}, {25, 8, 18}, {24, -4, 8}, {-68, 10}, {-80, 0}, {-50, 4}},
    {1.f, 0, {-53, 4, 19}, {-80, 14}, {2, 6}, 0, 8, 0, {-88, 48, 4}, {-108, 40, 4}, {1, 1}, {24, 6, 15}, {26, -8, 8}, {-70, 14}, {-80, 0}, {-50, 4}}};
const FPalmStation RiseSide[] = {
    {.32f, 0, {-48, 3, 29}, {-50, 26}, {-4, 14}, 0, -6, 0, {-78, 48, 4}, {-94, 30, 4}, {1, 1}, {8, 2, 11}, {-2, -24, 9}, {-40, 30}, {-50, 30}, {-46, 2}},
    {.64f, 0, {-37, 1, 50}, {-22, 46}, {0, 12}, 0, -16, 0, {-46, 56, 4}, {-74, 44, 4}, {1, 1}, {-5, 26, 11}, {-28, -21, 10}, {-6, 8}, {-10, 70}, {-34, 0}},
    {.96f, 0, {-29, 2, 58}, {-8, 38}, {0, 14}, 0, -16, 0, {-6, 34, 56}, {-58, 34, 16}, {0, .6f}, {-4, 16, 9}, {-33, -29, 10}, {0, 0}, {0, 52}, {-27, 0}},
    {1.26f, 0, {-25, -5, 74}, {0, 34}, {0, 24}, 0, -16, 0, {2, 22, 60}, {-50, 14, 60}, {0, 0}, {-4, 11, 8.5f}, {-34, -21, 9}, {0, 0}, {0, 16}, {-24, 0}},
    {1.54f, 0, {-24, -7, 87}, {0, 23}, {0, 20}, 0, -6, 0, {1, 28, 72}, {-49, 18, 71}, {0, 0}, {-4, 11, 8.5f}, {-34, -20, 8.1f}, {0, 0}, {0, 0}, {-24, 0}},
    {1.86f, 0, {-24, -4, 92}, {0, 7}, {0, 12}, 0, 6, 0, {3, 20, 87}, {-50, 6, 87}, {0, 0}, {-4, 11, 8.5f}, {-34, -20, 8.1f}, {0, 0}, {0, 0}, {-24, 0}},
    {2.9f, 0, {-24, -2, 93}, {0, 0}, {0, 0}, 0, 0, 0, {3, 17, 91}, {-50, 0, 91}, {0, 0}, {-4, 11, 8.5f}, {-34, -20, 8.1f}, {0, 0}, {0, 0}, {-24, 0}}};

// Breath in with the chest up, and out.
const struct { float T, Side, Bend, Nod; } Sways[] = {{2.2f, 3.6f, -4.f, -5.f}, {2.56f, -2.8f, 4.f, 4.f}};

FQuat TumbleTip(const FVector2D& Way)
{
    const double Size = Way.Size();
    return Size < 1.e-4 ? FQuat::Identity : FQuat(FVector(-Way.Y / Size, Way.X / Size, 0.), FMath::DegreesToRadians(Size));
}

FPalmTumble::FStop TumbleStop(const FPalmStation& S, bool bMirror)
{
    const double M = bMirror ? -1. : 1.;
    const auto At = [M](const float* V) { return FVector(V[0] * M, V[1], V[2]); };
    const auto Way = [M](const float* V) { return FVector2D(V[0] * M, V[1]); };
    FPalmTumble::FStop O;
    O.T = S.T; O.bHard = S.Hard != 0.f;
    O.Hip = At(S.Hip); O.Tip = Way(S.Tip); O.Bend = Way(S.Bend);
    O.Spin = float(S.Spin * M); O.Nod = S.Nod; O.Look = float(S.Look * M);
    O.Hand[0] = At(bMirror ? S.HandR : S.HandL); O.Hand[1] = At(bMirror ? S.HandL : S.HandR);
    O.Flat[0] = S.Flat[bMirror ? 1 : 0]; O.Flat[1] = S.Flat[bMirror ? 0 : 1];
    O.Foot[0] = At(bMirror ? S.FootR : S.FootL); O.Foot[1] = At(bMirror ? S.FootL : S.FootR);
    O.Toe[0] = Way(bMirror ? S.ToeR : S.ToeL); O.Toe[1] = Way(bMirror ? S.ToeL : S.ToeR);
    O.Root = FVector(S.Root[0] * M, S.Root[1], 0.);
    return O;
}

// The same with his head at the other end, over this place.
void TumbleRound(FPalmTumble::FStop& S, const FVector& From, const FVector& To)
{
    const auto Round = [&](FVector& P) { P = FVector(To.X + From.X - P.X, To.Y + From.Y - P.Y, P.Z); };
    Round(S.Hip); Round(S.Root);
    for (int32 I = 0; I < 2; ++I) { Round(S.Hand[I]); Round(S.Foot[I]); }
    S.Tip = -S.Tip;
    S.Spin += 180.f;
}
}

void FPalmTumble::Add(EPalmLies Way, const FPalmStation* From, int32 Count, float Start, float Rate)
{
    for (int32 I = 0; I < Count; ++I)
    {
        FStop S = TumbleStop(From[I], Way == EPalmLies::Left);
        S.T = Start + S.T / Rate;
        Stops.Add(S);
    }
}

void FPalmTumble::Up(EPalmLies Way, bool bQuick, int32 First, float Hurry, const FStop* About)
{
    const auto Rise = Way == EPalmLies::Back ? MakeArrayView(RiseBack) : Way == EPalmLies::Face ? MakeArrayView(RiseFace) : MakeArrayView(RiseSide);
    const bool bMirror = Way == EPalmLies::Left;
    // The player gets his legs back as soon as his hands leave the ground, everybody else when he is nearly up. The rest is only a picture and takes the time a man takes.
    const int32 Legs = bQuick ? 2 : 3;
    const float Skips = First > 0 ? Rise[First - 1].T : 0.f, Calm = FMath::Min(Hurry, 1.15f);
    OnFeet = Rises + (Rise[Legs].T - Skips) / Hurry;
    const auto When = [&](int32 I, float T) { return I <= Legs ? Rises + (T - Skips) / Hurry : OnFeet + (T - Rise[Legs].T) / Calm; };
    const int32 Last = Rise.Num() - 1;
    const FVector Lay = TumbleStop(TumbleFace[UE_ARRAY_COUNT(TumbleFace) - 1], false).Hip;
    const auto Put = [&](FStop& S) { if (About) TumbleRound(S, Lay, About->Hip); Stops.Add(S); };
    Faces = About ? 180.f : 0.f;
    for (int32 I = First; I <= Last; ++I)
    {
        // Before he is at rest his weight goes over one shoe and the other, and he gets his breath.
        for (int32 K = 0; I == Last && K < 2; ++K)
        {
            FStop Sway = TumbleStop(Rise[I], bMirror);
            Sway.T = When(I, Sways[K].T);
            Sway.Hip += FVector(Sways[K].Side, 0., -.6);
            Sway.Tip.X += Sways[K].Side * .7;
            Sway.Bend += FVector2D(-Sways[K].Side * .5, Sways[K].Bend);
            Sway.Nod += Sways[K].Nod;
            for (FVector& Hand : Sway.Hand) Hand += FVector(Sways[K].Side * 1.2, 0., -Sways[K].Bend * .4);
            Put(Sway);
        }
        FStop S = TumbleStop(Rise[I], bMirror);
        S.T = When(I, S.T);
        Put(S);
    }
}

void FPalmTumble::Rise(EPalmLies Way, float Hurry)
{
    Stops.Reset();
    const auto Down = Way == EPalmLies::Back ? MakeArrayView(TumbleBack) : Way == EPalmLies::Face ? MakeArrayView(TumbleFace) : MakeArrayView(TumbleSide);
    FStop Lying = TumbleStop(Down.Last(), Way == EPalmLies::Left);
    Lying.T = 0.f;
    Stops.Add(Lying);
    Landed = Rises = 0.f;
    Up(Way, false, 0, Hurry);
}

void FPalmTumble::Fall(EPalmLies Way, float Lies, float Hurry, bool bFolds, bool bThrown)
{
    Stops.Reset();
    const bool bOver = bThrown && Way == EPalmLies::Back, bSeat = !bOver && bFolds && Way == EPalmLies::Back, bQuick = Lies <= 0.f;
    const auto Down = bOver ? MakeArrayView(TumbleOver) : bSeat ? MakeArrayView(TumbleSeat) : Way == EPalmLies::Back ? MakeArrayView(TumbleBack) : Way == EPalmLies::Face ? MakeArrayView(TumbleFace) : MakeArrayView(TumbleSide);
    // Who has no time to lie does not even come to rest: the back is down, and he goes on from there.
    const float Rate = bQuick && !bSeat && !bOver ? 1.2f : 1.f;
    int32 Count = Down.Num();
    while (bQuick && Count > 2 && Down[Count - 1].T > (bSeat || bOver ? .9f : .83f)) --Count;
    Add(Way, Down.GetData(), Count, 0.f, Rate);
    Landed = 0.f;
    for (const FPalmStation& S : Down) if (S.Hard != 0.f) Landed = S.T / Rate;
    if (!bQuick)
    {
        FStop Same = Stops.Last();
        Same.T += Lies;
        Stops.Add(Same);
    }
    Rises = Stops.Last().T;
    // From his seat he need not sit up first, and out of the roll his hands are under him.
    const FStop Lying = Stops.Last();
    Up(bOver ? EPalmLies::Face : Way, bQuick, bQuick && (bSeat || bOver) ? 1 : 0, Hurry, bOver ? &Lying : nullptr);
}

FPalmTumble::FStop FPalmTumble::Now(float At) const
{
    const int32 Last = Stops.Num() - 1;
    if (Last < 0) return FStop();
    if (At <= Stops[0].T) return Stops[0];
    if (At >= Stops[Last].T) return Stops[Last];
    int32 I = 0;
    while (I < Last - 1 && Stops[I + 1].T <= At) ++I;
    const FStop &A = Stops[I], &B = Stops[I + 1], &Before = Stops[FMath::Max(0, I - 1)], &After = Stops[FMath::Min(Last, I + 2)];
    const double Span = FMath::Max(B.T - A.T, 1.e-3f), U = (At - A.T) / Span;
    const double H1 = U * U * U - 2. * U * U + U, H2 = -2. * U * U * U + 3. * U * U, H3 = U * U * U - U * U;
    // Smooth through the soft stops. Into a hard one with all the speed the way down gives, and slow away from it.
    const double In = A.bHard ? .35 : Before.T < A.T ? 1. : 0., Out = B.bHard ? 1.5 : After.T > B.T ? 1. : 0.;
    const double SpanA = FMath::Max(double(B.T - Before.T), 1.e-3), SpanB = FMath::Max(double(After.T - A.T), 1.e-3);
    const auto Mix = [&](const auto& P0, const auto& P1, const auto& P2, const auto& P3)
    {
        const auto M1 = A.bHard ? (P2 - P1) * In : (P2 - P0) * (Span / SpanA * In), M2 = B.bHard ? (P2 - P1) * Out : (P3 - P1) * (Span / SpanB * Out);
        return P1 + M1 * H1 + (P2 - P1) * H2 + M2 * H3;
    };
    const auto Num = [&Mix](float P0, float P1, float P2, float P3) { return float(Mix(double(P0), double(P1), double(P2), double(P3))); };
    FStop O;
    O.T = At;
    O.Hip = Mix(Before.Hip, A.Hip, B.Hip, After.Hip);
    O.Root = FMath::Lerp(A.Root, B.Root, U);
    O.Tip = Mix(Before.Tip, A.Tip, B.Tip, After.Tip);
    O.Bend = Mix(Before.Bend, A.Bend, B.Bend, After.Bend);
    O.Spin = Num(Before.Spin, A.Spin, B.Spin, After.Spin);
    O.Nod = Num(Before.Nod, A.Nod, B.Nod, After.Nod);
    O.Look = Num(Before.Look, A.Look, B.Look, After.Look);
    for (int32 S = 0; S < 2; ++S)
    {
        O.Hand[S] = Mix(Before.Hand[S], A.Hand[S], B.Hand[S], After.Hand[S]);
        O.Foot[S] = Mix(Before.Foot[S], A.Foot[S], B.Foot[S], After.Foot[S]);
        O.Toe[S] = Mix(Before.Toe[S], A.Toe[S], B.Toe[S], After.Toe[S]);
        O.Flat[S] = FMath::Lerp(A.Flat[S], B.Flat[S], float(U));
        O.Hand[S].Z = FMath::Max(O.Hand[S].Z, 3.5);
        O.Foot[S].Z = FMath::Max(O.Foot[S].Z, 6.5);
    }
    return O;
}

FVector FPalmTumble::Root(float At) const { return Now(At).Root; }

float FPalmTumble::Pose(const FPalmLimbs& L, const FTransform& Stage, float At, TArray<FTransform>& Space) const
{
    if (!Stops.Num() || Space.Num() < L.Parent.Num()) return 0.f;
    const FStop S = Now(At);
    const FQuat Floor = Stage.GetRotation(), Turned(FVector::UpVector, FMath::DegreesToRadians(S.Spin)), Heads = Floor * Turned, Body = Floor * TumbleTip(S.Tip) * Turned, Bare = Body.Inverse();
    FPalmPoseChange C;
    const auto OnBody = [&Body, &Bare](const FQuat& Q) { return Body * Q * Bare; };
    const auto About = [](double Degrees) { return FQuat(FVector::UpVector, FMath::DegreesToRadians(Degrees)); };
    C.Turn[FPalmLimbs::Hip] = Body;
    C.Shift = Stage.TransformPosition(S.Hip) - Space[L.At[FPalmLimbs::Hip]].GetLocation();
    const double Share[5] = {.24, .26, .22, .16, .12};
    for (int32 I = 0; I < 5; ++I) C.Turn[FPalmLimbs::Spine1 + I] = OnBody(TumbleTip(S.Bend * Share[I]));
    C.Turn[FPalmLimbs::Neck1] = OnBody(TumbleTip(FVector2D(0., S.Nod * .36)) * About(S.Look * .35));
    C.Turn[FPalmLimbs::Neck2] = OnBody(TumbleTip(FVector2D(0., S.Nod * .30)) * About(S.Look * .3));
    C.Turn[FPalmLimbs::Head] = OnBody(TumbleTip(FVector2D(0., S.Nod * .34)) * About(S.Look * .35));
    for (int32 I = 0; I < 2; ++I)
    {
        const double Sign = I ? -1. : 1.;
        FPalmPoseChange::FEnd &Foot = C.Leg[I], &Hand = C.Arm[I];
        Foot.To = Stage.TransformPosition(S.Foot[I]);
        Foot.Spin = Heads * TumbleTip(S.Toe[I]) * Space[L.At[FPalmLimbs::FootL + I]].GetRotation();
        Foot.Much = 1.f;
        Foot.SpinMuch = float(FMath::Square(FMath::Cos(FMath::DegreesToRadians(S.Spin))));       // while he rolls they hang on the legs
        Foot.Above = Stage.GetLocation().Z + 6.5;
        Hand.Above = Stage.GetLocation().Z + 5.5;
        // Out over the shoe; on his face the knees are under him.
        Foot.Pole = Body.RotateVector(FVector(Sign * .22, 1., 0.));
        Hand.To = Stage.TransformPosition(S.Hand[I]);
        // The elbow of the arm he lies on goes up along the head: there is no room for it under him. In a roll that arm is up there already, and its elbow keeps off the ground.
        const double Under = S.Spin == 0.f ? FMath::SmoothStep(.34, .82, -Body.RotateVector(FVector(Sign, 0., 0.)).Z) : 0.;
        const double Over = I ? FMath::SmoothStep(1., 10., double(S.Spin)) * (1. - FMath::SmoothStep(150., 180., double(S.Spin))) : 0.;
        Hand.Pole = FMath::Lerp(Body.RotateVector(FMath::Lerp(FVector(Sign * .8, -.62, -.12), FVector(0., .3, 1.), Under)), FVector::UpVector, Over);
        Hand.Much = 1.f;
        Hand.SpinMuch = S.Flat[I];
        // The fingers away from him, the palm down.
        const FVector Along = (Floor.RotateVector((S.Hand[I] - S.Hip).GetSafeNormal2D() * .55) + Heads.RotateVector(FVector(Sign * .35, .65, 0.))).GetSafeNormal(), Down = -FVector::UpVector;
        const FMatrix Wants = FRotationMatrix::MakeFromXZ(Along, Down), Has = FRotationMatrix::MakeFromXZ(L.Fingers[I], L.Palm[I]);
        Hand.Spin = Wants.ToQuat() * Has.ToQuat().Inverse();
    }
    C.Apply(L, Space);
    // Nothing of him goes into the ground.
    static const TPair<uint8, float> Thick[] = {{FPalmLimbs::Hip, 11.f}, {FPalmLimbs::Spine3, 11.f}, {FPalmLimbs::Spine5, 10.f}, {FPalmLimbs::Head, 8.f}, {FPalmLimbs::LowerL, 5.f}, {FPalmLimbs::LowerR, 5.f},
        {FPalmLimbs::CalfL, 6.f}, {FPalmLimbs::CalfR, 6.f}, {FPalmLimbs::UpperL, 7.f}, {FPalmLimbs::UpperR, 7.f}, {FPalmLimbs::HandL, 2.5f}, {FPalmLimbs::HandR, 2.5f}, {FPalmLimbs::FootL, 5.f}, {FPalmLimbs::FootR, 5.f}};
    const double Ground = Stage.GetLocation().Z;
    double Deep = 0.;
    for (const auto& T : Thick) if (L.At[T.Key] != INDEX_NONE) Deep = FMath::Max(Deep, Ground + T.Value - Space[L.At[T.Key]].GetLocation().Z);
    if (Deep > 0.)
        for (int32 I = 0; I < L.Parent.Num(); ++I) if (L.Parent[I] >= 0) Space[I].AddToTranslation(FVector(0., 0., Deep));
    return float(Deep);
}
