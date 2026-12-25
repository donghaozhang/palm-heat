#include "PalmPaint.h"

#include "Math/RandomStream.h"

namespace
{
constexpr float PalmTurn = 6.2831853f;

float PalmRoll(FRandomStream& Chance, float Middle, float Spread)
{
    const float A = FMath::Max(Chance.FRand(), 1.e-6f), B = Chance.FRand();
    return Middle + Spread * FMath::Sqrt(-2.f * FMath::Loge(A)) * FMath::Cos(PalmTurn * B);
}
float PalmStep(float From, float To, float X)
{
    const float T = FMath::Clamp((X - From) / (To - From), 0.f, 1.f);
    return T * T * (3.f - 2.f * T);
}
float PalmLinear(float Byte)
{
    const float S = Byte / 255.f;
    return S <= .04045f ? S / 12.92f : FMath::Pow((S + .055f) / 1.055f, 2.4f);
}
uint8 PalmByte(float Light)
{
    const float S = Light <= .0031308f ? Light * 12.92f : 1.055f * FMath::Pow(FMath::Min(Light, 1.f), 1.f / 2.4f) - .055f;
    return uint8(FMath::Clamp(S * 255.f + .5f, 0.f, 255.f));
}

// One strip: left, right, top, bottom of its place on the picture.
struct FPalmStrip { float Left, Right, Top, Bottom; };
const FPalmStrip PalmFull[] = { {0.f,.03f,0.f,1.f},{.03f,.10f,0.f,1.f},{.10f,.155f,0.f,1.f},{.155f,.204f,0.f,1.f},{.204f,.33f,0.f,1.f},{.33f,.395f,0.f,1.f},{.395f,.552f,0.f,1.f},{.552f,.655f,0.f,1.f},
    {.655f,.79f,0.f,1.f},{.79f,.855f,0.f,1.f},{.855f,.92f,0.f,1.f},{.92f,1.f,0.f,1.f} };
const FPalmStrip PalmTail[] = { {0.f,.128f,0.f,1.f},{.128f,.27f,0.f,1.f},{.27f,.505f,0.f,1.f},{.505f,.72f,0.f,1.f},{.72f,1.f,0.f,1.f} };
const FPalmStrip PalmLong[] = { {0.f,.135f,0.f,.885f},{.135f,.345f,0.f,.885f},{.345f,.62f,0.f,.885f},{.62f,.79f,0.f,.885f},{.79f,1.f,0.f,.89f} };
const FPalmStrip PalmBeard[] = { {.005f,.13f,.01f,.49f},{.13f,.28f,.02f,.475f},{.285f,.545f,.02f,.35f},{.56f,.73f,.03f,.385f},{.735f,.90f,.035f,.365f},{.30f,.465f,.39f,.63f},{.468f,.64f,.38f,.675f},
    {.64f,.84f,.37f,.695f},{.842f,.975f,.41f,.66f},{.02f,.205f,.595f,.955f},{.205f,.47f,.625f,.955f},{.50f,.632f,.69f,.965f},{.735f,.945f,.69f,.97f} };
const FPalmStrip PalmMen[] = { {0.f,.26f,.02f,.51f},{.265f,.37f,.02f,.485f},{.395f,.70f,.01f,.285f},{.44f,.68f,.285f,.50f},{.79f,.91f,.08f,.265f},{.735f,.80f,.275f,.50f},{.86f,.985f,.265f,.51f},
    {0.f,.348f,.505f,1.f},{.35f,.56f,.59f,1.f},{.56f,.84f,.50f,1.f},{.84f,1.f,.555f,1.f} };

// Curl: how far a hair strays; Thin: over which part of its length it runs out; Short: how short the shortest is; bRootAbove: where in the picture it grows from.
// Bare: over how much of the length, from the skin, the hairs begin; Dense: how closed it is behind them. Both for the fine ones only.
struct FPalmHairKind { const FPalmStrip* Strips; int32 Num; float Curl, Thin, Short; bool bRootAbove; float Bare, Dense; };
const FPalmHairKind PalmHairKinds[PalmPaint::HairKinds] =
{
    { PalmFull, UE_ARRAY_COUNT(PalmFull), 1.f, .22f, .90f, true, .03f, .62f },
    { PalmTail, UE_ARRAY_COUNT(PalmTail), 1.f, .40f, .62f, false, .03f, .62f },
    { PalmLong, UE_ARRAY_COUNT(PalmLong), 1.f, .40f, .62f, true, .03f, .62f },
    { PalmBeard, UE_ARRAY_COUNT(PalmBeard), 1.5f, .60f, .50f, true, .30f, .40f },
    { PalmMen, UE_ARRAY_COUNT(PalmMen), 1.2f, .50f, .55f, false, .20f, .52f }
};

/** A row of random numbers that closes on itself, read between them. */
struct FPalmRing
{
    TArray<float> Values;
    FPalmRing(FRandomStream& Chance, int32 Num) { Values.SetNumUninitialized(Num); for (float& Each : Values) Each = Chance.FRand(); }
    float At(float Turns) const
    {
        const float X = (Turns - FMath::FloorToFloat(Turns)) * Values.Num();
        const int32 I = int32(X);
        const float F = X - I;
        return FMath::Lerp(Values[I % Values.Num()], Values[(I + 1) % Values.Num()], F * F * (3.f - 2.f * F));
    }
};

/** Three layers of hairs, the dark ones below. Each strays a little, and neighbours come together towards their ends. */
void PalmFillStrip(const FPalmStrip& Strip, const FPalmHairKind& Kind, FRandomStream& Chance, TArray<float>& Cover, TArray<float>& Light, TArray<float>& Lean, bool bFine)
{
    constexpr int32 N = PalmPaint::HairSize;
    const float X0 = Strip.Left * N, X1 = Strip.Right * N;
    const int32 From = int32(X0), To = FMath::Min(N, FMath::CeilToInt(X1)), Y0 = int32(Strip.Top * N), Y1 = FMath::Min(N, FMath::CeilToInt(Strip.Bottom * N)), High = Y1 - Y0;
    const float Many[3] = { 1.f, 1.f, .8f }, Wide[3] = { 1.25f, 1.f, .8f }, Bright[3] = { .34f, .55f, .8f }, Differ[3] = { .07f, .12f, .15f };
    for (int32 Layer = 0; Layer < 3; ++Layer)
        for (int32 Hair = FMath::Max(3, int32((X1 - X0) / N * 230.f * Many[Layer])); Hair > 0; --Hair)
        {
            const float At = Chance.FRandRange(X0, X1), Width = Chance.FRandRange(1.5f, 2.9f) * Wide[Layer];
            const float Lock = FMath::RoundToFloat((At - X0) / 19.f) * 19.f + X0 + PalmRoll(Chance, 0.f, 3.f), Pull = Chance.FRandRange(.1f, .75f);
            float Length = FMath::Min(1.03f, Kind.Short + (1.06f - Kind.Short) * FMath::Pow(Chance.FRand(), .6f));
            // Those at the sides of the strip end first: a lock is pointed, a board is not.
            if (bFine) Length *= FMath::Lerp(Kind.Short < .8f ? .66f : .80f, 1.f, FMath::Pow(FMath::Min(1.f, FMath::Min(At - X0, X1 - At) / FMath::Max((X1 - X0) * .22f, 1.f)), .7f));
            const float Shade = FMath::Clamp(PalmRoll(Chance, Bright[Layer], Differ[Layer]), .12f, 1.f), Tilt = PalmRoll(Chance, 0.f, .35f);
            // On a cheek and at the brow one sees where the strips begin: there every hair comes out of the skin at a place of its own.
            const float Start = bFine ? Kind.Bare * (Chance.FRand() + 1.1f * FMath::Square(FMath::Clamp(1.f - FMath::Min(At - X0, X1 - At) / FMath::Max((X1 - X0) * .24f, 1.f), 0.f, 1.f))) : -1.f;
            const float Phase = Chance.FRandRange(0.f, PalmTurn), Phase2 = Chance.FRandRange(0.f, PalmTurn), Waves = Chance.FRandRange(.6f, 1.7f) * PalmTurn, Stray = Chance.FRandRange(.5f, 3.2f) * Kind.Curl;
            for (int32 Row = 0; Row < High; ++Row)
            {
                const float T = Kind.bRootAbove ? (Row + .5f) / High : 1.f - (Row + .5f) / High;       // 0 where it grows, 1 at the end
                const float Left = FMath::Clamp((Length - T) / (bFine ? FMath::Max(Kind.Thin, .34f) : Kind.Thin), 0.f, 1.f), Thick = Width * FMath::Pow(Left, bFine ? .75f : .6f);
                if (Thick <= .25f || T < Start) continue;
                const float X = At + Stray * (FMath::Sin(Waves * T + Phase) + .35f * FMath::Sin(Waves * 3.1f * T + Phase2)) + (Lock - At) * Pull * T * T;
                const float Down = Shade * (.62f + .46f * FMath::Pow(T, .8f)), Ends = FMath::Min(1.f, Left * (bFine ? 1.7f : 2.2f));
                const int32 Middle = FMath::FloorToInt(X);
                for (int32 Dot = FMath::Max(From, Middle - 4); Dot <= FMath::Min(To - 1, Middle + 4); ++Dot)
                {
                    const float Side = (Dot + .5f - X) / FMath::Max(Thick, .3f), Full = FMath::Min(1.f, 1.25f * (1.f - Side * Side));
                    if (Full <= 0.f) continue;
                    const int32 I = (Y0 + Row) * N + Dot;
                    Cover[I] = FMath::Max(Cover[I], Full * Ends);
                    if (Full <= .12f) continue;
                    Light[I] = FMath::Lerp(Light[I], Down * (.62f + .38f * Full), Full);
                    Lean[I] = FMath::Lerp(Lean[I], FMath::Clamp(Side, -1.f, 1.f) * .45f + Tilt, Full);
                }
            }
        }
    // Close to the skin it is dense, or the scalp would show between the first hairs.
    if (bFine)
    {
        const FPalmRing Tufts(Chance, FMath::Max(5, int32((X1 - X0) / 11.f))), Hairs(Chance, FMath::Max(9, int32((X1 - X0) / 3.f)));
        for (int32 X = From; X < To; ++X)
        {
            const float Across = (X + .5f - X0) / (X1 - X0), Side = FMath::Min(1.f, FMath::Min(Across, 1.f - Across) / .16f);
            const float Tuft = Tufts.At(Across * .97f), Strand = Hairs.At(Across * .97f), Reach = (.22f + .20f * Tuft + .12f * Strand) * (.45f + .55f * Side) + .5f * Kind.Bare;
            const float Begins = Kind.Bare * (.25f + .45f * Strand + .45f * (1.f - Tuft)) * (2.4f - 1.4f * Side);
            for (int32 Row = 0; Row < High; ++Row)
            {
                const float T = Kind.bRootAbove ? (Row + .5f) / High : 1.f - (Row + .5f) / High, Dense = FMath::Clamp((Reach - T) / .13f, 0.f, 1.f) * FMath::Clamp((T - Begins) / .08f + 1.f, 0.f, 1.f) * Kind.Dense;
                float& Has = Cover[(Y0 + Row) * N + X];
                Has = FMath::Max(Has, Dense);
            }
        }
        return;
    }
    for (int32 Row = 0; Row < High; ++Row)
    {
        const float T = Kind.bRootAbove ? (Row + .5f) / High : 1.f - (Row + .5f) / High, Dense = FMath::Clamp((.60f - T) / .22f, 0.f, 1.f) * .62f;
        if (Dense > 0.f) for (int32 X = From; X < To; ++X) Cover[(Y0 + Row) * N + X] = FMath::Max(Cover[(Y0 + Row) * N + X], Dense);
    }
}

/** A strip of a beard. Some two thousand of them lie over one another along a jaw, so none has to be closed; and at the edge, where there are one or two, the skin comes through between the hairs. Closed
    strips with straight sides looked like felt that was cut out and glued on. Each is a row of tufts that come to a point, with short dark hairs under them and a few that go their own way. */
void PalmFillBeard(const FPalmStrip& Strip, FRandomStream& Chance, TArray<float>& Cover, TArray<float>& Light, TArray<float>& Lean)
{
    constexpr int32 N = PalmPaint::HairSize;
    const float X0 = Strip.Left * N, X1 = Strip.Right * N, Wide = X1 - X0;
    const int32 From = int32(X0), To = FMath::Min(N, FMath::CeilToInt(X1)), Y0 = int32(Strip.Top * N), Y1 = FMath::Min(N, FMath::CeilToInt(Strip.Bottom * N)), High = Y1 - Y0;
    const auto Hair = [&](float Root, float Tip, float Bow, float Start, float End, float Width, float Shade, float Tilt)
    {
        for (int32 Row = FMath::Max(0, int32(Start * High)); Row < FMath::Min(High, int32(End * High)); ++Row)
        {
            const float T = ((Row + .5f) / High - Start) / (End - Start), Left = 1.f - T;
            const float X = FMath::Lerp(Root, Tip, T * T * (1.6f - .6f * T)) + Bow * FMath::Sin(PalmTurn * .5f * T), Thick = Width * FMath::Pow(Left, .55f);
            if (Thick <= .3f) break;
            const float Ends = FMath::Min(1.f, Left * 2.6f), Down = Shade * (.60f + .50f * FMath::Pow((Row + .5f) / High, .8f));
            const int32 Middle = FMath::FloorToInt(X);
            for (int32 Dot = FMath::Max(From, Middle - 4); Dot <= FMath::Min(To - 1, Middle + 4); ++Dot)
            {
                const float Side = (Dot + .5f - X) / Thick, Full = FMath::Min(1.f, 1.25f * (1.f - Side * Side));
                if (Full <= 0.f) continue;
                const int32 I = (Y0 + Row) * N + Dot;
                Cover[I] = FMath::Max(Cover[I], Full * Ends);
                if (Full <= .12f) continue;
                Light[I] = FMath::Lerp(Light[I], Down * (.62f + .38f * Full), Full);
                Lean[I] = FMath::Lerp(Lean[I], FMath::Clamp(Side, -1.f, 1.f) * .40f + Tilt, Full);
            }
        }
    };
    const auto Within = [X0, X1](float X) { return FMath::Clamp(X, X0 + 5.f, X1 - 5.f); };
    for (int32 I = FMath::Max(4, int32(Wide / 6.5f)); I > 0; --I)
    {
        const float Across = Chance.FRand(), Edge = FMath::Min(1.f, FMath::Min(Across, 1.f - Across) / .2f), Root = Within(X0 + Across * Wide), Start = Chance.FRandRange(0.f, .26f) + .18f * (1.f - Edge);
        const float End = Start + Chance.FRandRange(.22f, .52f) * (.6f + .4f * Edge), Lay = PalmRoll(Chance, 0.f, 6.f);
        Hair(Root, Within(Root + Lay), PalmRoll(Chance, 0.f, 2.f), Start, FMath::Min(End, .98f), Chance.FRandRange(1.2f, 2.1f), FMath::Clamp(PalmRoll(Chance, .40f, .06f), .2f, .6f), PalmRoll(Chance, 0.f, .3f));
    }
    int32 Order[24] = {};
    const int32 Tufts = FMath::Clamp(FMath::RoundToInt(Wide / 17.f), 2, 24);
    for (int32 K = 0; K < Tufts; ++K)
    {
        const int32 Before = FMath::Min(K, int32(Chance.FRand() * (K + 1)));
        Order[K] = Order[Before];
        Order[Before] = K;
    }
    for (int32 Turn = 0; Turn < Tufts; ++Turn)
    {
        const int32 K = Order[Turn];
        const float Across = (K + .5f + Chance.FRandRange(-.4f, .4f)) / Tufts, Edge = FMath::Min(1.f, FMath::Min(Across, 1.f - Across) / .22f);
        const float Root = X0 + Across * Wide, Tip = Within(Root + PalmRoll(Chance, 0.f, 9.f)), Bow = PalmRoll(Chance, 0.f, 4.f), Start = Chance.FRandRange(0.f, .22f) + .20f * (1.f - Edge);
        const float End = FMath::Min(1.f, FMath::Lerp(.62f, 1.f, Edge) * Chance.FRandRange(.74f, 1.04f)), Shade = FMath::Clamp(PalmRoll(Chance, .64f, .08f), .4f, .95f), Half = Chance.FRandRange(6.f, 10.f);
        for (int32 I = int32(Chance.FRandRange(8.f, 13.f) * (.45f + .55f * Edge)); I > 0; --I)
        {
            const float Off = PalmRoll(Chance, 0.f, .5f), Early = Start + .16f * Chance.FRand() + .06f * FMath::Abs(Off), Late = FMath::Min(1.f, End * Chance.FRandRange(.78f, 1.f) - .08f * FMath::Abs(Off));
            Hair(Within(Root + Off * Half * 1.7f), Within(Tip + Off * 3.4f), Bow + PalmRoll(Chance, 0.f, 1.6f), Early, FMath::Max(Late, Early + .15f), Chance.FRandRange(1.4f, 2.6f),
                Shade * (1.f - .22f * FMath::Min(1.f, FMath::Abs(Off))) + PalmRoll(Chance, 0.f, .06f), FMath::Clamp(Off, -1.f, 1.f) * .5f + PalmRoll(Chance, 0.f, .15f));
        }
    }
    for (int32 I = FMath::Max(2, int32(Wide / 26.f)); I > 0; --I)
    {
        const float Root = Within(X0 + Chance.FRandRange(.06f, .94f) * Wide), Start = Chance.FRandRange(.02f, .35f);
        Hair(Root, Within(Root + PalmRoll(Chance, 0.f, 17.f)), PalmRoll(Chance, 0.f, 6.f), Start, FMath::Min(1.f, Start + Chance.FRandRange(.4f, .8f)), Chance.FRandRange(1.f, 1.7f), FMath::Clamp(PalmRoll(Chance, .72f, .12f), .4f, 1.f), PalmRoll(Chance, 0.f, .4f));
    }
}

}

void PalmPaint::Hair(EHair Kind, TArray<FColor>& Dots, bool bFine)
{
    constexpr int32 N = HairSize;
    TArray<float> Cover, Light, Lean;
    Cover.Init(0.f, N * N);
    Light.Init(.2f, N * N);
    Lean.Init(0.f, N * N);
    const FPalmHairKind& How = PalmHairKinds[Kind];
    for (int32 I = 0; I < How.Num; ++I)
    {
        FRandomStream Chance(1000 + I * 17 + int32(Kind) * 101);
        if (bFine && Kind == HairBeard) PalmFillBeard(How.Strips[I], Chance, Cover, Light, Lean);
        else PalmFillStrip(How.Strips[I], How, Chance, Cover, Light, Lean, bFine);
    }
    // The shade runs on under the edge of what is empty. Else a dark line would come in from the smaller pictures.
    TArray<uint8> Has;
    Has.SetNumUninitialized(N * N);
    for (int32 I = 0; I < N * N; ++I) Has[I] = Cover[I] > .1f ? 1 : 0;
    for (int32 Ring = 2; Ring < 12; ++Ring)
        for (int32 Y = 0; Y < N; ++Y)
            for (int32 X = 0; X < N; ++X)
            {
                const int32 I = Y * N + X;
                if (Has[I]) continue;
                float Sum = 0.f;
                int32 Num = 0;
                const auto Ask = [&](int32 J) { if (Has[J] && Has[J] < Ring) { Sum += Light[J]; ++Num; } };
                if (X > 0) Ask(I - 1);
                if (X < N - 1) Ask(I + 1);
                if (Y > 0) Ask(I - N);
                if (Y < N - 1) Ask(I + N);
                if (Num) { Light[I] = Sum / Num; Has[I] = uint8(Ring); }
            }
    Dots.SetNumUninitialized(N * N);
    const auto Byte = [](float Value) { return uint8(FMath::Clamp(Value * 255.f + .5f, 0.f, 255.f)); };
    for (int32 I = 0; I < N * N; ++I) Dots[I] = FColor(Byte(Cover[I]), Byte(Light[I]), Byte(.5f + .4f * Lean[I]), 255);
}

void PalmPaint::Eye(EEye Kind, TArray<FColor>& Dots)
{
    // The outer and the inner colour of the iris.
    static const uint8 Iris[EyeKinds][6] = { { 46,29,20, 82,52,33 }, { 72,45,26, 122,80,45 }, { 68,60,36, 120,92,50 }, { 50,66,52, 98,106,72 }, { 46,62,78, 84,104,118 } };
    constexpr int32 Fine = 3, M = EyeSize * Fine;
    FRandomStream Chance(40 + int32(Kind));
    float Outer[3], Inner[3];
    for (int32 C = 0; C < 3; ++C) { Outer[C] = PalmLinear(Iris[Kind][C]); Inner[C] = PalmLinear(Iris[Kind][C + 3]); }
    const float White[3] = { PalmLinear(196.f), PalmLinear(184.f), PalmLinear(174.f) }, Pink[3] = { .10f, .34f, .36f }, Red[3] = { .05f, .35f, .35f }, Hole[3] = { .004f, .0035f, .003f }, Sky[3] = { .62f, .66f, .70f };
    const FPalmRing Threads(Chance, 170), Folds(Chance, 61);

    // Fine veins come in from the corners.
    TArray<uint8> Veins;
    Veins.Init(0, M * M);
    for (int32 Vein = 0; Vein < 26; ++Vein)
    {
        const float Side = Chance.FRand() < .5f ? -1.f : 1.f;
        float X = .5f + Side * Chance.FRandRange(.30f, .36f), Y = .5f + Chance.FRandRange(-.09f, .13f), Way = (Side > 0.f ? PalmTurn * .5f : 0.f) + PalmRoll(Chance, 0.f, .35f);
        for (int32 Step = int32(Chance.FRandRange(60.f, 150.f)); Step > 0; --Step)
        {
            Way += PalmRoll(Chance, 0.f, .13f);
            X += FMath::Cos(Way) * .0014f;
            Y += FMath::Sin(Way) * .0014f;
            const int32 I = int32(Y * M), J = int32(X * M);
            if (I < 2 || J < 2 || I > M - 3 || J > M - 3) continue;
            Veins[I * M + J] = Veins[I * M + J + 1] = Veins[(I + 1) * M + J] = 1;
        }
    }

    TArray<float> Sum;
    Sum.Init(0.f, EyeSize * EyeSize * 3);
    for (int32 Y = 0; Y < M; ++Y)
        for (int32 X = 0; X < M; ++X)
        {
            const float U = (X + .5f) / M, V = (Y + .5f) / M, Dx = U - .5f, Dy = V - .5f, R = FMath::Sqrt(Dx * Dx + Dy * Dy) / .142f;
            const float Corner = PalmStep(.17f, .36f, FMath::Abs(Dx)) * .8f, Vein = Veins[Y * M + X] ? .5f : 0.f;
            const float Turn = FMath::Atan2(Dy, Dx) / PalmTurn + .5f, Fibre = .55f * Threads.At(Turn) + .45f * Folds.At(Turn);
            const float In = 1.f - PalmStep(.34f, .92f, R + .16f * (Fibre - .5f));
            const float Lit = (.58f + .8f * Fibre) * (1.f - .78f * PalmStep(.80f, 1.f, R)) * (.72f + .75f * PalmStep(-.75f, .95f, Dy / .142f) * (1.f - PalmStep(.75f, 1.f, R)));
            const float Pupil = 1.f - PalmStep(.345f, .39f, R), Edge = 1.f - PalmStep(.965f, 1.045f, R);
            const float Lids = FMath::Clamp(1.f - .74f * (1.f - PalmStep(.385f, .50f, V)) - .22f * PalmStep(.60f, .66f, V), .12f, 1.f) * (1.f - .45f * PalmStep(.24f, .33f, FMath::Abs(Dx)));
            // What a wet eye shows of the bright sky, small and soft. It is only paint, and so it gets dark with the face.
            const float Hx = (U - .45f) / .020f, Hy = (V - .474f) / .016f, Glint = .85f * FMath::Exp(-FMath::Pow(Hx * Hx + Hy * Hy, 1.3f));
            float* const Into = &Sum[((Y / Fine) * EyeSize + X / Fine) * 3];
            for (int32 C = 0; C < 3; ++C)
            {
                const float Ball = White[C] * (1.f - Corner * Pink[C]) * (1.f - Vein * Red[C]);
                const float Ring = FMath::Lerp(FMath::Lerp(Outer[C], Inner[C], In) * Lit, Hole[C], Pupil);
                Into[C] += FMath::Lerp(FMath::Lerp(Ball, Ring, Edge) * Lids, Sky[C], Glint);
            }
        }
    Dots.SetNumUninitialized(EyeSize * EyeSize);
    for (int32 I = 0; I < EyeSize * EyeSize; ++I)
    {
        constexpr float Each = 1.f / (Fine * Fine);
        Dots[I] = FColor(PalmByte(Sum[I * 3] * Each), PalmByte(Sum[I * 3 + 1] * Each), PalmByte(Sum[I * 3 + 2] * Each), 255);
    }
}

void PalmPaint::Iris(EEye Kind, TArray<FColor>& Dots)
{
    // Light the iris gives back; the threads in it go from under a half to one and a half times that.
    static const float Own[EyeKinds][3] = { { .045f, .024f, .012f }, { .095f, .050f, .021f }, { .130f, .085f, .032f }, { .085f, .105f, .055f }, { .085f, .135f, .185f } };
    static const float White[3] = { .47f, .42f, .385f }, Pink[3] = { .10f, .30f, .32f }, Red[3] = { .12f, .45f, .45f }, Warm[3] = { .60f, .45f, .20f };
    constexpr int32 N = IrisSize;
    constexpr float Rim = .375f;        // the sine of twenty-two degrees
    FRandomStream Chance(70 + int32(Kind));
    const FPalmRing Fine(Chance, 211), Middle(Chance, 97), Broad(Chance, 37);

    // Veins come in from the back and end before the iris.
    TArray<float> Veins;
    Veins.Init(0.f, N * N);
    for (int32 Vein = 0; Vein < 38; ++Vein)
    {
        float Turn = Chance.FRandRange(0.f, PalmTurn), Far = Chance.FRandRange(.80f, .98f);
        const float Much = Chance.FRandRange(.3f, 1.f), Phase = Chance.FRandRange(0.f, PalmTurn);
        while (Far > .46f)
        {
            const int32 X = int32((FMath::Cos(Turn) * Far * .5f + .5f) * N), Y = int32((FMath::Sin(Turn) * Far * .5f + .5f) * N);
            const float Here = Much * FMath::Clamp((Far - .42f) / .4f, 0.f, 1.f);
            if (X > 0 && Y > 0 && X < N - 1 && Y < N - 1)
            {
                float* const At = &Veins[Y * N + X];
                At[0] = FMath::Max(At[0], Here);
                At[1] = FMath::Max(At[1], Here * .5f);
                At[N] = FMath::Max(At[N], Here * .5f);
            }
            Far -= .0045f;
            Turn += FMath::Sin(Far * 40.f + Phase) * .012f + Chance.FRandRange(-.01f, .01f);
        }
    }

    Dots.SetNumUninitialized(N * N);
    for (int32 Y = 0; Y < N; ++Y)
        for (int32 X = 0; X < N; ++X)
        {
            const float Dx = (X + .5f) / N * 2.f - 1.f, Dy = (Y + .5f) / N * 2.f - 1.f, D = FMath::Sqrt(Dx * Dx + Dy * Dy), Q = D / Rim;
            const float Corner = FMath::Pow(FMath::Clamp((D - .42f) / .55f, 0.f, 1.f), 1.3f), Vein = Veins[Y * N + X];
            const float Ball = FMath::Clamp((1.f - Q) / .11f + .5f, 0.f, 1.f), In = Ball * Ball * (3.f - 2.f * Ball);
            float Threads = 0.f, Collar = 0.f, Dark = 1.f, Pupil = 0.f;
            if (In > 0.f)
            {
                const float Turn = FMath::Atan2(Dy, Dx) / PalmTurn + .5f;
                Threads = .45f * Fine.At(Turn + .012f * Q) + .33f * Middle.At(Turn - .02f * Q) + .22f * Broad.At(Turn);
                Threads = PalmStep(.22f, .80f, Threads);
                Collar = FMath::Exp(-FMath::Square((Q - .46f - .05f * (Broad.At(Turn + .3f) - .5f)) / .10f));
                Dark = 1.f - .72f * FMath::Pow(FMath::Clamp((Q - .70f) / .30f, 0.f, 1.f), 1.6f);
                Pupil = 1.f - FMath::Clamp((Q - .36f) / .05f + .5f, 0.f, 1.f);
            }
            float Out[3];
            for (int32 C = 0; C < 3; ++C)
            {
                const float Skin = White[C] * (1.f - Corner * Pink[C]) * (1.f - Vein * Red[C]);
                float Ring = Own[Kind][C] * (.45f + 1.15f * Threads);
                Ring = (Ring * (1.f + .9f * Collar) + Collar * Own[Kind][C] * Warm[C]) * Dark;
                Out[C] = FMath::Lerp(Skin, FMath::Lerp(Ring, .004f, Pupil), In);
            }
            Dots[Y * N + X] = FColor(PalmByte(Out[0]), PalmByte(Out[1]), PalmByte(Out[2]), 255);
        }
}

namespace
{
/** What lies on the picture of lashes and brows: from left to right, from top to foot, where the hairs have their roots. Hairs: so many side by side. Half: half as thick as one is at its root, in dots.
    Short: how short the shortest is, against the strip. Rise: over how much of the strip the roots lie one above the other. Lean: how far a tip may lie beside its root. */
struct FPalmLashes { float Left, Right, Top, Foot; int32 Hairs; float Half, Short, Rise, Lean; };
const FPalmLashes PalmLashStrips[] =
{
    { .050f, .072f, .548f, .764f,  1, 5.2f, .92f, 0.f,  2.f },      // a lash, by itself: some three hundred lie round the two eyes
    { .770f, .845f, .768f, .972f,  5, 4.0f, .60f, .02f, 7.f },      // a tuft of lashes
    { .048f, .083f, .768f, .964f,  1, 1.5f, .42f, 0.f,  3.f },      // a loose hair of the brow. More than a hundred of these stand over the nose
    { .205f, .345f, .528f, .764f,  8, 2.1f, .50f, .26f, 9.f },      // and the brows themselves
    { .435f, .565f, .522f, .745f,  6, 1.9f, .45f, .22f, 9.f },
    { .566f, .675f, .522f, .764f,  6, 2.0f, .45f, .26f, 9.f },
    { .808f, .885f, .538f, .752f,  4, 1.8f, .45f, .22f, 7.f },
    { .238f, .296f, .770f, .964f,  4, 1.9f, .50f, .22f, 6.f },
    { .298f, .425f, .768f, .980f,  8, 2.2f, .50f, .28f, 10.f },     // a hundred and eighteen of this one, the greater part of both brows
    { .445f, .535f, .750f, .980f,  5, 1.9f, .45f, .24f, 7.f },
    { .538f, .655f, .778f, .964f,  7, 2.0f, .45f, .26f, 9.f },
    { .665f, .755f, .748f, .964f,  4, 1.8f, .45f, .22f, 7.f }
};
}

void PalmPaint::Lash(TArray<FColor>& Dots, bool bFine)
{
    constexpr int32 N = LashSize;
    Dots.Init(FColor(0, 0, 0, 255), N * N);
    if (bFine)
    {
        FRandomStream Chance(11);
        for (const FPalmLashes& Strip : PalmLashStrips)
        {
            const float X0 = Strip.Left * N, Wide = (Strip.Right - Strip.Left) * N, High = (Strip.Foot - Strip.Top) * N, Step = Wide / Strip.Hairs;
            for (int32 Hair = 0; Hair < Strip.Hairs; ++Hair)
            {
                const float Root = X0 + (Hair + .5f + (Strip.Hairs > 1 ? Chance.FRandRange(-.42f, .42f) : 0.f)) * Step, Start = Strip.Rise * Chance.FRand();
                const float End = Start + (1.f - Start) * Chance.FRandRange(Strip.Short, 1.f), Lean = Chance.FRandRange(-Strip.Lean, Strip.Lean), Bow = Chance.FRandRange(-.6f, .6f) * Strip.Lean, Half = Strip.Half * Chance.FRandRange(.75f, 1.15f);
                const int32 Foot = int32(Strip.Foot * N - Start * High), Tip = int32(Strip.Foot * N - End * High);
                for (int32 Y = FMath::Max(0, Tip); Y < FMath::Min(N, Foot); ++Y)
                {
                    const float T = FMath::Clamp(float(Foot - Y) / FMath::Max(1, Foot - Tip), 0.f, 1.f), Thick = Half * FMath::Pow(1.f - T, .6f) * (.55f + .45f * FMath::Min(1.f, T * 9.f));     // thin where it leaves the skin, and at its tip
                    const float Middle = FMath::Clamp(Root + Lean * T * T + Bow * FMath::Sin(PalmTurn * .5f * T), X0 + 1.5f, X0 + Wide - 1.5f), Full = FMath::Min(1.f, Thick * 1.6f);
                    for (int32 I = FMath::Max(0, int32(Middle - Thick - 1.f)); I <= FMath::Min(N - 1, int32(Middle + Thick + 1.f)); ++I)
                    {
                        uint8& Has = Dots[Y * N + I].R;
                        Has = FMath::Max(Has, uint8(255.f * Full * FMath::Clamp(Thick - FMath::Abs(I + .5f - Middle) + .5f, 0.f, 1.f)));
                    }
                }
            }
        }
        return;
    }
    static const float Rows[2][2] = { { .540f, .764f }, { .768f, .978f } };
    FRandomStream Chance(7);
    for (const float (&Row)[2] : Rows)
    {
        const int32 Top = int32(Row[0] * N), Foot = int32(Row[1] * N), High = Foot - Top;
        // The narrow strips at the sides are the lashes, those in the middle the brows; there the hairs stand further apart, for many strips lie over one another.
        for (float X = 2.f; X < N;)
        {
            const bool bLash = X < .2f * N || (X > .76f * N && X < .86f * N);
            X += bLash ? Chance.FRandRange(9.f, 15.f) : Chance.FRandRange(15.f, 24.f);
            const float Length = High * (Chance.FRand() < .8f ? Chance.FRandRange(.62f, 1.f) : Chance.FRandRange(.35f, .60f));
            const float Lean = Chance.FRandRange(-7.f, 7.f), Bow = Chance.FRandRange(-6.f, 6.f), Fat = Chance.FRandRange(3.f, 4.6f);
            for (int32 Y = FMath::Max(Top, int32(Foot - Length)); Y < Foot; ++Y)
            {
                const float T = FMath::Min(1.f, (Foot - Y) / Length), Middle = X + Lean * T + Bow * T * T, Thick = Fat * FMath::Pow(1.f - T, .7f) + .9f;
                for (int32 I = FMath::Max(0, int32(Middle - Thick - 1.f)); I <= FMath::Min(N - 1, int32(Middle + Thick + 1.f)); ++I)
                {
                    uint8& Has = Dots[Y * N + I].R;
                    Has = FMath::Max(Has, uint8(255.f * FMath::Clamp(Thick - FMath::Abs(I + .5f - Middle) + .5f, 0.f, 1.f)));
                }
            }
        }
    }
}

namespace
{
// The light of a picture in squares, smoothed. Read between them.
struct FPalmBroad
{
    TArray<float> Light;
    int32 Cell = 1, W = 0, H = 0;
    void Take(const TArray<FColor>& Dots, int32 Wide, int32 High, int32 InCell, int32 Passes)
    {
        Cell = InCell; W = Wide / Cell; H = High / Cell;
        Light.Init(0.f, W * H);
        for (int32 Y = 0; Y < H * Cell; ++Y)
            for (int32 X = 0; X < W * Cell; ++X)
            {
                const FColor& Dot = Dots[Y * Wide + X];
                Light[(Y / Cell) * W + X / Cell] += (int32(Dot.R) + int32(Dot.G) + int32(Dot.B)) / (3.f * 255.f * Cell * Cell);
            }
        for (int32 Pass = 0; Pass < Passes; ++Pass)
        {
            const TArray<float> Was = Light;
            for (int32 Y = 0; Y < H; ++Y)
                for (int32 X = 0; X < W; ++X)
                {
                    float Sum = 0.f;
                    for (int32 J = -1; J <= 1; ++J)
                        for (int32 I = -1; I <= 1; ++I) Sum += Was[FMath::Clamp(Y + J, 0, H - 1) * W + FMath::Clamp(X + I, 0, W - 1)] * (I ? 1.f : 2.f) * (J ? 1.f : 2.f);
                    Light[Y * W + X] = Sum / 16.f;
                }
        }
    }
    float At(int32 X, int32 Y) const
    {
        const float U = FMath::Clamp((X + .5f) / Cell - .5f, 0.f, W - 1.001f), V = FMath::Clamp((Y + .5f) / Cell - .5f, 0.f, H - 1.001f);
        const int32 I = int32(U), J = int32(V);
        const float* const Row = &Light[J * W + I];
        return FMath::Lerp(FMath::Lerp(Row[0], Row[1], U - I), FMath::Lerp(Row[W], Row[W + 1], U - I), V - J);
    }
};
}

void PalmPaint::Wash(TArray<FColor>& Dots, int32 W, int32 H, float Keep)
{
    if (W < 256 || H < 256 || Dots.Num() != W * H) return;
    FPalmBroad Broad, Small;
    Broad.Take(Dots, W, H, 16, 2);
    Small.Take(Dots, W, H, 4, 1);
    // The cloth itself is as light as the lighter half of the picture.
    float Mean = 0.f, Light = 0.f;
    int32 Lighter = 0;
    for (const float Each : Broad.Light) Mean += Each / Broad.Light.Num();
    for (const float Each : Broad.Light) if (Each >= Mean) { Light += Each; ++Lighter; }
    Light /= FMath::Max(Lighter, 1);
    // Both gains change slowly, so they are worked out for the small squares and read between.
    FPalmBroad Gain = Small;
    for (int32 Y = 0; Y < Small.H; ++Y)
        for (int32 X = 0; X < Small.W; ++X)
        {
            const float Around = FMath::Max(Broad.At(X * 4 + 2, Y * 4 + 2), .15f), Here = FMath::Max(Small.Light[Y * Small.W + X], .05f) / Around, Off = Here - 1.f;
            const float Left = 1.f + (Off > 0.f ? FMath::Max(Off - .10f, 0.f) : FMath::Min(Off + .10f, 0.f));        // a tenth of a difference is a spot, more is a seam or a deep fold
            Gain.Light[Y * Small.W + X] = FMath::Pow(Light / Around, 1.f - Keep) * Left / Here;
        }
    for (int32 Y = 0; Y < H; ++Y)
        for (int32 X = 0; X < W; ++X)
        {
            const float More = Gain.At(X, Y);
            FColor& Dot = Dots[Y * W + X];
            Dot = FColor(uint8(FMath::Min(Dot.R * More, 250.f)), uint8(FMath::Min(Dot.G * More, 250.f)), uint8(FMath::Min(Dot.B * More, 250.f)), Dot.A);
        }
}

void PalmPaint::Clean(TArray<FColor>& Dots, int32 W, int32 H, float Left, float Right, float Top)
{
    if (W < 256 || H < 256 || Dots.Num() != W * H) return;
    FPalmBroad Small;
    Small.Take(Dots, W, H, 4, 1);
    // As light as the lighter half of the picture, like the washed cloth around it.
    float Mean = 0.f, Light = 0.f;
    int32 Lighter = 0;
    for (const float Each : Small.Light) Mean += Each / Small.Light.Num();
    for (const float Each : Small.Light) if (Each >= Mean) { Light += Each; ++Lighter; }
    Light /= FMath::Max(Lighter, 1);
    for (int32 Y = FMath::Clamp(int32(Top * H), 0, H); Y < H; ++Y)
        for (int32 X = FMath::Clamp(int32(Left * W), 0, W); X < FMath::Clamp(int32(Right * W), 0, W); ++X)
        {
            const float U = (X + .5f) / W, V = (Y + .5f) / H, Here = FMath::Max(Small.At(X, Y), .05f);
            if (Here >= Light) continue;
            const float Much = FMath::SmoothStep(0.f, .03f, FMath::Min3(U - Left, Right - U, V - Top));
            const float More = FMath::Lerp(1.f, FMath::Lerp(Light, Here, .2f) / Here, Much);
            FColor& Dot = Dots[Y * W + X];
            Dot = FColor(uint8(FMath::Min(Dot.R * More, 250.f)), uint8(FMath::Min(Dot.G * More, 250.f)), uint8(FMath::Min(Dot.B * More, 250.f)), Dot.A);
        }
}
