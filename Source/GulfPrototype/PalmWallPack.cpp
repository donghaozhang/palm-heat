#include "PalmWallPack.h"

namespace
{
struct FBlock { FColor Px[16]; };

FBlock Read(TConstArrayView<FColor> Px, int32 Wide, int32 High, int32 X, int32 Y)
{
    FBlock Is;
    for (int32 K = 0; K < 16; ++K) Is.Px[K] = Px[FMath::Min(Y + (K >> 2), High - 1) * Wide + FMath::Min(X + (K & 3), Wide - 1)];
    return Is;
}

/** Sixteen values between their largest and their smallest: two bytes for those, three bits for each. */
void Values(const uint8 (&Is)[16], uint8* Out)
{
    int32 Top = Is[0], Low = Is[0];
    for (const uint8 V : Is) { Top = FMath::Max<int32>(Top, V); Low = FMath::Min<int32>(Low, V); }
    Out[0] = uint8(Top);
    Out[1] = uint8(Low);
    uint64 Bits = 0;
    if (Top > Low)
        for (int32 K = 0; K < 16; ++K)
        {
            const int32 Step = ((Top - Is[K]) * 14 + (Top - Low)) / (2 * (Top - Low));       // 0 the largest, 7 the smallest
            Bits |= uint64(Step == 0 ? 0 : Step == 7 ? 1 : Step + 1) << (K * 3);
        }
    for (int32 K = 0; K < 6; ++K) Out[2 + K] = uint8(Bits >> (K * 8));
}

uint16 Short(const float (&C)[3])
{
    const auto Of = [](float V, int32 Most) { return FMath::Clamp(FMath::FloorToInt32(V / 255.f * Most + .5f), 0, Most); };
    return uint16(Of(C[0], 31) << 11 | Of(C[1], 63) << 5 | Of(C[2], 31));
}
void Long(uint16 S, float (&C)[3])
{
    const int32 R = S >> 11, G = S >> 5 & 63, B = S & 31;
    C[0] = float(R << 3 | R >> 2); C[1] = float(G << 2 | G >> 4); C[2] = float(B << 3 | B >> 2);
}

/** Two colours and for each point one of four steps between them. */
void Colour(const FBlock& Is, uint8* Out)
{
    float Mid[3] = {}, All = 0.f, P[16][3], How[16];
    for (int32 K = 0; K < 16; ++K)
    {
        // Points that are not seen hardly count.
        const FColor& C = Is.Px[K];
        P[K][0] = C.R; P[K][1] = C.G; P[K][2] = C.B;
        How[K] = .02f + C.A / 255.f;
        for (int32 A = 0; A < 3; ++A) Mid[A] += P[K][A] * How[K];
        All += How[K];
    }
    for (float& M : Mid) M /= All;
    float Co[6] = {};
    for (int32 K = 0; K < 16; ++K)
    {
        const float R = P[K][0] - Mid[0], G = P[K][1] - Mid[1], B = P[K][2] - Mid[2], W = How[K];
        Co[0] += R * R * W; Co[1] += R * G * W; Co[2] += R * B * W; Co[3] += G * G * W; Co[4] += G * B * W; Co[5] += B * B * W;
    }
    // The way in which the colours differ most.
    float Way[3] = {Co[0] + Co[1] * .5f + 1.e-3f, Co[3] + Co[1] * .5f + 1.e-3f, Co[5] + Co[4] * .5f + 1.e-3f};
    for (int32 Turn = 0; Turn < 4; ++Turn)
    {
        const float X = Co[0] * Way[0] + Co[1] * Way[1] + Co[2] * Way[2], Y = Co[1] * Way[0] + Co[3] * Way[1] + Co[4] * Way[2], Z = Co[2] * Way[0] + Co[4] * Way[1] + Co[5] * Way[2];
        const float Most = FMath::Max(FMath::Max(FMath::Abs(X), FMath::Abs(Y)), FMath::Abs(Z));
        if (Most < 1.e-6f) break;
        Way[0] = X / Most; Way[1] = Y / Most; Way[2] = Z / Most;
    }
    const float Size = FMath::Sqrt(Way[0] * Way[0] + Way[1] * Way[1] + Way[2] * Way[2]);
    for (float& W : Way) W /= FMath::Max(Size, 1.e-6f);
    float T0 = 1.e9f, T1 = -1.e9f;
    for (int32 K = 0; K < 16; ++K)
    {
        if (How[K] < .05f && All > .5f) continue;
        const float T = (P[K][0] - Mid[0]) * Way[0] + (P[K][1] - Mid[1]) * Way[1] + (P[K][2] - Mid[2]) * Way[2];
        T0 = FMath::Min(T0, T); T1 = FMath::Max(T1, T);
    }
    if (T1 < T0) T0 = T1 = 0.f;
    float A[3], B[3];
    for (int32 K = 0; K < 3; ++K) { A[K] = Mid[K] + Way[K] * T1; B[K] = Mid[K] + Way[K] * T0; }
    uint16 Best[2] = {};
    uint32 Steps = 0;
    float Least = 1.e12f;
    for (int32 Try = 0; Try < 2; ++Try)
    {
        const uint16 Sa = Short(A), Sb = Short(B);
        float Ca[3], Cb[3], Off = 0.f;
        Long(Sa, Ca); Long(Sb, Cb);
        const float Dr = Cb[0] - Ca[0], Dg = Cb[1] - Ca[1], Db = Cb[2] - Ca[2], Far = Dr * Dr + Dg * Dg + Db * Db;
        uint32 Bits = 0;
        float Aa = 0.f, Ab = 0.f, Bb = 0.f, Ax[3] = {}, Bx[3] = {};
        for (int32 K = 0; K < 16; ++K)
        {
            const float T = Far > 0.f ? FMath::Clamp(((P[K][0] - Ca[0]) * Dr + (P[K][1] - Ca[1]) * Dg + (P[K][2] - Ca[2]) * Db) / Far, 0.f, 1.f) : 0.f;
            const int32 Step = FMath::FloorToInt32(T * 3.f + .5f);
            Bits |= uint32(Step == 0 ? 0 : Step == 3 ? 1 : Step + 1) << (K * 2);
            const float Kb = Step / 3.f, Ka = 1.f - Kb, W = How[K];
            for (int32 C = 0; C < 3; ++C)
            {
                const float Miss = Ca[C] * Ka + Cb[C] * Kb - P[K][C];
                Off += Miss * Miss * W;
                Ax[C] += Ka * P[K][C] * W; Bx[C] += Kb * P[K][C] * W;
            }
            Aa += Ka * Ka * W; Ab += Ka * Kb * W; Bb += Kb * Kb * W;
        }
        if (Off < Least) { Least = Off; Best[0] = Sa; Best[1] = Sb; Steps = Bits; }
        // The two ends that would have been best for these steps.
        const float Det = Aa * Bb - Ab * Ab;
        if (FMath::Abs(Det) < 1.e-4f) break;
        for (int32 C = 0; C < 3; ++C) { A[C] = FMath::Clamp((Ax[C] * Bb - Bx[C] * Ab) / Det, 0.f, 255.f); B[C] = FMath::Clamp((Bx[C] * Aa - Ax[C] * Ab) / Det, 0.f, 255.f); }
    }
    FMemory::Memcpy(Out, Best, 4);
    FMemory::Memcpy(Out + 4, &Steps, 4);
}
}

namespace PalmWallPack
{
void Bleed(TArray<TArray<FColor>>& Copies, int32 Wide, int32 High)
{
    // From the smallest up: the larger one asks the smaller one, which has been filled already.
    for (int32 M = Copies.Num() - 2; M >= 0; --M)
    {
        const int32 W = FMath::Max(1, Wide >> M), H = FMath::Max(1, High >> M), Sw = FMath::Max(1, W / 2), Sh = FMath::Max(1, H / 2);
        const TArray<FColor>& Small = Copies[M + 1];
        for (int32 Y = 0; Y < H; ++Y) for (int32 X = 0; X < W; ++X)
        {
            FColor& C = Copies[M][Y * W + X];
            if (C.A >= 250) continue;
            const FColor& S = Small[FMath::Min(Y / 2, Sh - 1) * Sw + FMath::Min(X / 2, Sw - 1)];
            const int32 A = FMath::Min(255, C.A * 4);
            C = FColor(uint8((C.R * A + S.R * (255 - A)) / 255), uint8((C.G * A + S.G * (255 - A)) / 255), uint8((C.B * A + S.B * (255 - A)) / 255), C.A);
        }
    }
}

TArray<uint8> Colours(TConstArrayView<FColor> Px, int32 Wide, int32 High)
{
    const int32 Bw = FMath::Max(1, (Wide + 3) / 4), Bh = FMath::Max(1, (High + 3) / 4);
    TArray<uint8> Out;
    Out.SetNumUninitialized(Bw * Bh * 16);
    for (int32 Y = 0; Y < Bh; ++Y) for (int32 X = 0; X < Bw; ++X)
    {
        const FBlock Is = Read(Px, Wide, High, X * 4, Y * 4);
        uint8* const To = &Out[(Y * Bw + X) * 16];
        uint8 A[16];
        for (int32 K = 0; K < 16; ++K) A[K] = Is.Px[K].A;
        Values(A, To);
        Colour(Is, To + 8);
    }
    return Out;
}

TArray<uint8> Ways(TConstArrayView<FColor> Px, int32 Wide, int32 High)
{
    const int32 Bw = FMath::Max(1, (Wide + 3) / 4), Bh = FMath::Max(1, (High + 3) / 4);
    TArray<uint8> Out;
    Out.SetNumUninitialized(Bw * Bh * 16);
    for (int32 Y = 0; Y < Bh; ++Y) for (int32 X = 0; X < Bw; ++X)
    {
        const FBlock Is = Read(Px, Wide, High, X * 4, Y * 4);
        uint8* const To = &Out[(Y * Bw + X) * 16];
        uint8 R[16], G[16];
        for (int32 K = 0; K < 16; ++K) { R[K] = Is.Px[K].R; G[K] = Is.Px[K].G; }
        Values(R, To);
        Values(G, To + 8);
    }
    return Out;
}
}
