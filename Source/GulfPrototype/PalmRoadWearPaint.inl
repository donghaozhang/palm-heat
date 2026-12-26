#include "PalmPicture.h"
// The picture of one straight piece of road: what years of wheels, rain and repairs leave on it. Included by PalmRoadWear.cpp only. Everything is in centimetres
// along the piece and across it, from its middle; the picture runs along from left to right.
namespace PalmWearPaint
{
// A lane: where it lies and from where to where, the way the cars go on it, and whether they wait at the end of it.
struct FRun { float Wide = 0.f, From = 0.f, To = 0.f, Way = 1.f; bool bStops = false; float End() const { return Way > 0.f ? To : From; } };
struct FJob
{
    TArray<FRun> Runs;
    float HalfLong = 0.f, HalfWide = 0.f;
    int32 Road = 0, Seed = 0;       // the seed comes with the lane: a street of several pieces goes on over the joints
    bool bLines = false;            // the map has painted no lines here
    FIntPoint Size = FIntPoint(4, 4);
    TArray<TArray<uint8>> Mips;
    TArray<FVector3f> IronAt;
    bool bNeedIron = false;
    PalmPicture::FSizes IronSizes[4];
    float Took = 0.f;
    TAtomic<bool> bDone{false};
};

const FVector3f Oil(.016f, .0155f, .015f), Worn(.055f, .055f, .058f), Soot(.022f, .019f, .016f), Tar(.009f, .009f, .010f), Fresh(.024f, .024f, .026f), Rubber(.012f, .012f, .012f),
    Yellow(.50f, .29f, .03f), White(.52f, .52f, .49f);

// Colour times cover, and cover.
struct FCanvas
{
    const FJob& Job;
    TArray<FVector4f> At;
    float StepL, StepW;

    explicit FCanvas(const FJob& InJob) : Job(InJob), StepL(2.f * InJob.HalfLong / InJob.Size.X), StepW(2.f * InJob.HalfWide / InJob.Size.Y) { At.SetNumZeroed(Job.Size.X * Job.Size.Y); }
    void Dab(int32 I, const FVector3f& C, float A)
    {
        FVector4f& P = At[I];
        P = FVector4f(P.X + (C.X - P.X) * A, P.Y + (C.Y - P.Y) * A, P.Z + (C.Z - P.Z) * A, P.W + (1.f - P.W) * A);
        // Colour times cover: what was there keeps its share of both.
    }
    template <typename FCover> void Each(float L0, float L1, float W0, float W1, const FVector3f& C, FCover&& Cover)
    {
        const int32 U0 = FMath::Max(FMath::FloorToInt32((L0 + Job.HalfLong) / StepL) - 1, 0), U1 = FMath::Min(FMath::FloorToInt32((L1 + Job.HalfLong) / StepL) + 1, Job.Size.X - 1);
        const int32 V0 = FMath::Max(FMath::FloorToInt32((W0 + Job.HalfWide) / StepW) - 1, 0), V1 = FMath::Min(FMath::FloorToInt32((W1 + Job.HalfWide) / StepW) + 1, Job.Size.Y - 1);
        for (int32 V = V0; V <= V1; ++V)
            for (int32 U = U0; U <= U1; ++U)
                if (const float A = Cover((U + .5f) * StepL - Job.HalfLong, (V + .5f) * StepW - Job.HalfWide); A > .004f) Dab(V * Job.Size.X + U, C, FMath::Min(A, 1.f));
    }
    // A stroke; a line thinner than a point of the picture gets fainter instead of ragged. It ends square, so that pieces of a bent one do not lie on each other.
    template <typename FShade> void Stroke(float La, float Wa, float Lb, float Wb, float Half, const FVector3f& C, FShade&& Shade)
    {
        const float Dl = Lb - La, Dw = Wb - Wa, Long = FMath::Max(FMath::Sqrt(Dl * Dl + Dw * Dw), .01f), Soft = (FMath::Abs(Dw) * StepL + FMath::Abs(Dl) * StepW) / Long;
        const float Wide = FMath::Max(Half, Soft * .5f), Thin = Half / Wide, Pad = Wide + Soft;
        Each(FMath::Min(La, Lb) - Pad, FMath::Max(La, Lb) + Pad, FMath::Min(Wa, Wb) - Pad, FMath::Max(Wa, Wb) + Pad, C, [&](float L, float W)
        {
            const float T = ((L - La) * Dl + (W - Wa) * Dw) / (Long * Long), Off = FMath::Abs((L - La) * Dw - (W - Wa) * Dl) / Long;
            const float In = T >= 0.f && T < 1.f ? FMath::Clamp(.5f + (Wide - Off) / Soft, 0.f, 1.f) : 0.f;
            return In > 0.f ? In * Thin * Shade(L, W) : 0.f;
        });
    }
};

float Hill(float X, float Y, uint32 Seed) { return PalmWaterPaint::Noise(X, Y, Seed); }
float Hills(float X, float Y, uint32 Seed, int32 Count) { return PalmWaterPaint::Layers(X, Y, Seed, Count); }
float Rise(float From, float To, float X) { return FMath::SmoothStep(From, To, X); }

// The tracks the wheels have polished, the dark strip between them where engines drip, soot along the kerb.
void Years(FCanvas& Canvas)
{
    const FJob& Job = Canvas.Job;
    // On is for each lane, one column after the other. Tracks go on over a crossing, fainter, to its middle, where those of the next piece begin. Street is the most of the
    // lanes without the crossings, for the kerb goes round the corner there.
    const float Start = Job.Runs[0].From, Cross = Job.HalfLong - Job.HalfWide;
    TArray<float> On, Street;
    On.SetNumZeroed(Job.Runs.Num() * Job.Size.X);
    Street.SetNumZeroed(Job.Size.X);
    for (int32 K = 0; K < Job.Runs.Num(); ++K)
        for (int32 U = 0; U < Job.Size.X; ++U)
        {
            const FRun& R = Job.Runs[K];
            const float L = (U + .5f) * Canvas.StepL - Job.HalfLong, Is = Rise(R.From - 200.f, R.From + 300.f, L) * (1.f - Rise(R.To - 300.f, R.To + 200.f, L));
            const float Over = (R.From > -Cross ? Rise(-Cross - 300.f, -Cross + 300.f, L) : 1.f) * (R.To < Cross ? 1.f - Rise(Cross - 300.f, Cross + 300.f, L) : 1.f);
            On[K * Job.Size.X + U] = FMath::Max(Is, .6f * Over);
            Street[U] = FMath::Max(Street[U], Is);
        }
    for (int32 V = 0; V < Job.Size.Y; ++V)
        for (int32 U = 0; U < Job.Size.X; ++U)
        {
            const float L = (U + .5f) * Canvas.StepL - Job.HalfLong, W = (V + .5f) * Canvas.StepW - Job.HalfWide, S = L - Start;
            const int32 I = V * Job.Size.X + U;
            const float Fine = Hills(S / 40.f, W / 24.f, 5 + Job.Seed, 2), Broad = Hills(S / 420.f, W / 260.f, 9 + Job.Seed, 2);
            Canvas.Dab(I, Soot, .16f * Street[U] * Rise(.05f, .7f, Broad + .3f * Fine));
            for (int32 K = 0; K < Job.Runs.Num(); ++K)
            {
                const FRun& R = Job.Runs[K];
                const float Here = On[K * Job.Size.X + U], Own = K * 3.7f + Job.Seed * 1.9f, Off = W - R.Wide - 13.f * Hill(S / 1100.f, Own, 13);
                if (FMath::Abs(Off) > 170.f || Here <= .01f) continue;
                const float Track = FMath::Exp(-FMath::Square((FMath::Abs(Off) - 74.f) / 25.f)) * (.34f + .15f * Hill(S / 760.f, Own, 17)) * (1.f + .5f * Fine);
                const float Wait = R.bStops ? FMath::Exp(-FMath::Abs(L - R.End()) / 1000.f) : 0.f;
                const float Drip = FMath::Exp(-FMath::Square(Off / 33.f)) * (.47f + .24f * Hills(S / 560.f, Own, 19, 2) + .24f * Wait) * (1.f + .8f * Fine);
                if (Track > .01f) Canvas.Dab(I, Worn, FMath::Clamp(Track, 0.f, .58f) * Here);
                if (Drip > .01f) Canvas.Dab(I, Oil, FMath::Clamp(Drip, 0.f, .8f) * Here);
            }
            const float Side = Job.HalfWide - FMath::Abs(W);
            Canvas.Dab(I, Soot, Street[U] * FMath::Clamp(.42f * FMath::Exp(-Side / 34.f) * (1.f + .9f * Broad + .5f * Fine), 0.f, .6f));
        }
}

// Close-up cast iron. Derive tangent slopes from the very same relief as
// the colour so the slot rims catch moving headlights. Units are centimetres.
void CastIron(bool bRound, PalmPicture::FSizes* Out)
{
    constexpr int32 W = 512;
    const int32 H = bRound ? W : W / 2;
    const float Step = (bRound ? 96.f : 120.f) / W;
    TArray<FColor> Ink, Normals;
    TArray<float> Height;
    Ink.SetNumUninitialized(W * H);
    Normals.SetNumUninitialized(W * H);
    Height.SetNumUninitialized(W * H);
    auto Repeat = [](float A, float Gap) { return FMath::Abs(A - Gap * FMath::RoundToFloat(A / Gap)); };
    FRandomStream Noise(3343);
    for (int32 Y = 0; Y < H; ++Y)
    for (int32 X = 0; X < W; ++X)
    {
        const float U = (X + .5f - W / 2) * Step, V = (Y + .5f - H / 2) * Step;
        const float A = FMath::Abs(U), B = FMath::Abs(V), D = FMath::Sqrt(U * U + V * V);
        const float Edge = bRound ? 39.f - D : FMath::Min(53.f - A, 27.f - B);
        const float Gap = FMath::Abs(Edge - 4.f);
        const float Rust = Rise(.12f,.77f,Hill(U / 4.f, V / 5.f, 14) + .27f * Hill(U, V, 9) + .43f * (1.f - Rise(0.f,4.f,Gap)));
        float Z = -.33f * (1.f - Rise(.36f,1.04f,Gap));
        float Shade = 56.f + 6.f * Hill(U / 3.f,V / 3.f, 13);
        if (bRound)
        {
            // Raised double diamond tread, a turned ring and two lifting sockets.
            const float Bars = FMath::Min(Repeat(U+V,5.f),Repeat(U-V,5.f));
            const float Rib = (1.f - Rise(.22f,.88f,Bars)) * (1.f - Rise(29.f,30.f,D));
            Z += .18f * Rib + .18f * (1.f - Rise(.18f,.65f,FMath::Abs(D-31.f)));
            Shade += 15.f * Rib;
            const float Key = FMath::Max(FMath::Abs(A - 24.f) - 1.6f, B - 3.f);
            if (Key < .7f) Z = -.66f * (1.f - Rise(0.f,.7f,Key));
        }
        else
        {
            const float Hole = FMath::Max(Repeat(U,7.f) - 2.28f, FMath::Max(B-20.f,1.2f-B));
            if (A < 45.f) Z -= .68f * (1.f - Rise(-.4f,.53f,Hole));
            const float Bolt = FMath::Sqrt(FMath::Square(A - 46.5f) + FMath::Square(B - 18.f));
            if (Bolt < 1.7f) Z = .28f * (1.f - Rise(1.f,1.7f,Bolt));
        }
        Z -= .34f * (1.f - Rise(-.9f,.5f,Edge));
        const float Pits = Noise.FRand() - .5f;
        Shade = FMath::Clamp(Shade + 92.f * Z + 18.f * Pits,6.f,130.f);
        const int32 I = Y * W + X;
        Height[I] = Z + Pits * .037f;
        Ink[I] = FColor(uint8(Shade * (1.f+.45f*Rust)),uint8(Shade*.97f),uint8(Shade*(.98f-.34f*Rust)),uint8(250.f*Rise(-2.f,-.45f,Edge)));
    }
    for (int32 I = 0; I < W*H; ++I)
    {
        const FVector3f N = (I < W || I >= W*(H-1) || I%W == 0 || I%W == W-1) ? FVector3f(0.f,0.f,1.f) :
            FVector3f(Height[I-1]-Height[I+1],Height[I-W]-Height[I+W],Step*2.f).GetSafeNormal();
        Normals[I] = FColor(uint8(128.f + 127.f*N.X),uint8(128.f + 127.f*N.Y),uint8(128.f + 127.f*N.Z));
    }
    PalmPicture::Shrink(MoveTemp(Ink),W,H,PalmPicture::EUse::Colour,Out[0]);
    PalmPicture::Shrink(MoveTemp(Normals),W,H,PalmPicture::EUse::Data,Out[1]);
}

void Paint(FJob& Job)
{
    const double Began = FPlatformTime::Seconds();
    FCanvas Canvas(Job);
    Years(Canvas);
    FRandomStream Rng(7321 + Job.Seed * 977);
    const auto Any = [&Rng](float From, float To) { return Rng.FRandRange(From, To); };
    const auto Even = [](float, float) { return .86f; };
    // How far along anything but wheels may leave something: not on the crossings.
    float From = Job.HalfLong, To = -Job.HalfLong, Middle = 0.f;
    int32 Ways[2] = {};
    float Sides[2] = {};
    for (const FRun& R : Job.Runs)
    {
        From = FMath::Min(From, R.From);
        To = FMath::Max(To, R.To);
        const int32 K = R.Wide < 0.f ? 0 : 1;
        ++Ways[K];
        Sides[K] += R.Wide;
    }
    if (Ways[0] && Ways[1]) Middle = .5f * (Sides[0] / Ways[0] + Sides[1] / Ways[1]);
    const auto Free = [&](float L) { for (const FRun& R : Job.Runs) if (L > R.From + 60.f && L < R.To - 60.f) return true; return false; };

    // Where a pipe was mended: newer and darker, with a rim of tar.
    for (float L = From + Any(300.f, 2600.f); L < To; L += Any(1500.f, 5200.f))
    {
        const float Long = Any(60.f, 330.f), Half = Any(42.f, 115.f), W = Middle + (Rng.FRand() < .5f ? -1.f : 1.f) * Any(60.f + Half, 610.f - Half);
        if (!Free(L - Long - 100.f) || !Free(L + Long + 100.f)) continue;
        const uint32 Its = uint32(Rng.RandHelper(9999));
        Canvas.Each(L - Long, L + Long, W - Half, W + Half, Fresh, [&](float X, float Y)
        {
            const float In = FMath::Min(FMath::Clamp(.5f + (Long - FMath::Abs(X - L)) / Canvas.StepL, 0.f, 1.f), FMath::Clamp(.5f + (Half - FMath::Abs(Y - W)) / Canvas.StepW, 0.f, 1.f));
            return In * (.66f + .16f * Hills(X / 55.f, Y / 55.f, Its, 2));
        });
        const float Rim[5][2] = {{-1.f, -1.f}, {1.f, -1.f}, {1.f, 1.f}, {-1.f, 1.f}, {-1.f, -1.f}};
        for (int32 K = 0; K < 4; ++K) Canvas.Stroke(L + Rim[K][0] * Long, W + Rim[K][1] * Half, L + Rim[K + 1][0] * Long, W + Rim[K + 1][1] * Half, 2.8f, Tar, Even);
    }

    // Cracks that were filled with tar: across the road where it shrinks in the winter, and along the seams between the lanes.
    const auto Seam = [&](float L, float W, float Dl, float Dw, float Length, float Half)
    {
        const float Step = 26.f, Own = Any(0.f, 900.f);
        float Pl = L, Pw = W;
        for (float S = Step; S <= Length; S += Step)
        {
            const float Sway = 26.f * Hill(S / 210.f, Own, 31) + 9.f * Hill(S / 62.f, Own, 33), Nl = L + Dl * S - Dw * Sway, Nw = W + Dw * S + Dl * Sway;
            if (Free(Nl) && FMath::Abs(Nw) < Job.HalfWide - 12.f) Canvas.Stroke(Pl, Pw, Nl, Nw, Half * (1.f + .35f * Hill(S / 48.f, Own, 35)), Tar, Even);
            Pl = Nl;
            Pw = Nw;
        }
    };
    for (float L = From + Any(200.f, 900.f); L < To; L += Any(620.f, 2100.f))
    {
        const float Slant = Any(-.16f, .16f), Start = Rng.FRand() < .6f ? -Job.HalfWide + 10.f : Any(-520.f, 100.f), Length = Rng.FRand() < .6f ? 2.f * Job.HalfWide : Any(260.f, 800.f);
        Seam(L, Start, Slant, 1.f, Length, Any(3.f, 5.4f));
        if (Rng.FRand() < .4f) Seam(L, Any(-450.f, 450.f), Rng.FRand() < .5f ? -1.f : 1.f, Any(-.5f, .5f), Any(150.f, 480.f), Any(1.8f, 3.f));
    }
    for (const float W : {Middle - 44.f, Middle + 41.f, Middle - 492.f, Middle + 497.f})
        for (float L = From + Any(100.f, 2600.f); L < To;)
        {
            const float Length = Any(500.f, 2600.f);
            Seam(L, W, 1.f, 0.f, Length, Any(2.6f, 4.8f));
            L += Length + Any(500.f, 3600.f);
        }

    if (Job.bLines)
    {
        // Two yellow lines in the middle and the white corners of the places where cars park, as old as the road.
        const auto Old = [&](float Much) { return [&Job, Much](float L, float W)
        {
            const float S = L - Job.Runs[0].From, Gone = Hills(S / 62.f, W / 15.f, 41 + Job.Seed, 3) + .35f * Hill(S / 1300.f, W / 400.f, 43);
            return Much * FMath::Clamp(1.f - .97f * Rise(-.12f, .46f, Gone), .06f, 1.f);
        }; };
        for (const FRun& R : Job.Runs)
        {
            const float Out = R.Wide < Middle ? -1.f : 1.f, L0 = R.From + 150.f, L1 = R.To - 150.f, Edge = Job.HalfWide - 240.f;
            Canvas.Stroke(L0, Middle + Out * 11.f, L1, Middle + Out * 11.f, 5.2f, Yellow, Old(.86f));
            for (float L = L0 + 700.f; Edge > 450.f && L < L1 - 900.f; L += 660.f)
            {
                Canvas.Stroke(L - 32.f, Out * Edge, L + 32.f, Out * Edge, 4.8f, White, Old(.6f));
                Canvas.Stroke(L, Out * (Edge + 5.f), L, Out * (Edge + 60.f), 5.f, White, Old(.6f));
            }
        }
    }

    // Rubber: where somebody braked late before a crossing, and here and there a swerve.
    const auto Skid = [&](float L, float W, float Way, float Length, float Bend, float Much)
    {
        for (const float Side : {-73.f, 73.f})
            for (float S = 0.f; S < Length; S += 60.f)
            {
                const auto Off = [&](float X) { return W + Side + Bend * FMath::Square(X / Length); };
                Canvas.Stroke(L + Way * S, Off(S), L + Way * FMath::Min(S + 60.f, Length), Off(FMath::Min(S + 60.f, Length)), 8.5f, Rubber,
                    [&](float X, float Y) { const float T = FMath::Clamp((X - L) * Way / Length, 0.f, 1.f); return Much * Rise(0.f, .45f, T) * (1.f - .6f * Rise(.9f, 1.f, T)) * (.8f + .35f * Hill(X / 26.f, Y / 5.f, 51)); });
            }
    };
    for (const FRun& R : Job.Runs)
    {
        if (R.bStops && Rng.FRand() < .85f) { const float Length = Any(700.f, 1700.f); Skid(R.End() - R.Way * (Any(250.f, 600.f) + Length), R.Wide + Any(-18.f, 18.f), R.Way, Length, Any(-25.f, 25.f), .46f); }
        for (float L = R.From + Any(1500.f, 6000.f); L < R.To - 2500.f; L += Any(5000.f, 11000.f)) Skid(L, R.Wide + Any(-30.f, 30.f), R.Way, Any(700.f, 1500.f), Any(-170.f, 170.f), Any(.22f, .4f));
        for (float L = R.From + Any(20.f, 300.f); L < R.To; L += Any(25.f, 330.f))
        {
            const float W = R.Wide + Any(-1.f, 1.f) * Any(4.f, 44.f), Half = Any(2.f, 8.f), Much = Any(.25f, .62f);
            Canvas.Stroke(L, W, L + Any(1.f, 9.f), W + Any(-3.f, 3.f), Half, Oil, [Much](float, float) { return Much; });
        }
    }

    // Work in the street's coordinates, not a repeating tile. Keep the old
    // stream intact so the repairs and skid marks stay where they were.
    FRandomStream Service(18437 + Job.Seed * 307 + Job.Road * 19);
    const FVector3f Iron(.037f, .036f, .034f), Lip(.108f, .098f, .082f), Rust(.063f, .033f, .019f);
    const auto Solid = [](float, float) { return .94f; };
    for (const float Bank : {-1.f, 1.f})
    {
        const float W = (Job.HalfWide - 39.f) * Bank;
        for (float L = From + Service.FRandRange(320.f, 1450.f); L < To - 180.f; L += Service.FRandRange(1850.f, 3150.f))
        {
            if (!Free(L - 110.f) || !Free(L + 110.f)) continue;
            Job.IronAt.Emplace(L, W, 0.f);
            // Silt collects just uphill of a storm drain. The rust is in the
            // recess, with a brighter edge where traffic clips the iron.
            Canvas.Each(L - 164.f, L + 164.f, W - 46.f, W + 46.f, Soot, [&](float X, float Y)
            {
                const float Along = 1.f - Rise(30.f, 164.f, FMath::Abs(X - L));
                return Along * Rise(-45.f, 23.f, (Y - W) * Bank) * (.56f + .31f * Hill(X / 23.f, Y / 9.f, 31));
            });
            Canvas.Stroke(L - 53.f, W, L + 53.f, W, 28.f, Tar, Solid);
            Canvas.Stroke(L - 47.f, W, L + 47.f, W, 23.f, Rust, Solid);
            Canvas.Stroke(L - 44.f, W, L + 44.f, W, 20.f, Iron, Solid);
            for (int32 K = -2; K <= 2; ++K)
            {
                const float X = L + K * 17.f;
                Canvas.Stroke(X, W - 16.f, X, W + 16.f, 4.8f, FVector3f(.003f), Solid);
            }
            Canvas.Stroke(L - 44.f, W - 20.f * Bank, L + 44.f, W - 20.f * Bank, 1.7f, Lip, Even);
        }
    }
    for (float L = From + Service.FRandRange(560.f, 2430.f); L < To - 280.f; L += Service.FRandRange(3650.f, 6880.f))
    {
        const FRun& Lane = Job.Runs[Service.RandRange(0, Job.Runs.Num() - 1)];
        if (L < Lane.From + 190.f || L > Lane.To - 190.f) continue;
        const float W = Lane.Wide + Service.FRandRange(-36.f, 36.f);
        Job.IronAt.Emplace(L, W, 1.f);
        // Saw-cut and re-sealed asphalt, recessed ring, cast channels and two keyways.
        const auto Ring = [&](float Radius, float Width, const FVector3f& Colour, float Cover)
        {
            Canvas.Each(L - 62.f, L + 62.f, W - 62.f, W + 62.f, Colour, [&](float X, float Y)
            {
                const float D = FMath::Sqrt(FMath::Square(X - L) + FMath::Square(Y - W));
                return Cover * (1.f - Rise(Width - 2.f, Width + 2.f, FMath::Abs(D - Radius)));
            });
        };
        Ring(26.f, 26.f, Fresh, .78f);
        Ring(46.f, 2.8f, Tar, .86f);
        Ring(19.f, 19.f, Iron, .93f);
        Ring(34.f, 3.6f, Tar, .95f);
        Ring(29.f, 1.9f, Lip, .61f);
        for (int32 K = -1; K <= 1; ++K)
            Canvas.Stroke(L - 18.f, W + K * 12.f - 4.f, L + 18.f, W + K * 12.f + 4.f, 2.2f, Tar, Even);
        for (float Off : {-22.f, 22.f}) Canvas.Stroke(L + Off, W - 5.f, L + Off, W + 5.f, 3.f, Tar, Solid);
    }

    // Four by four points in sixteen bytes. The cover first, eight steps between the most and the least; then two colours and two between them.
    // The material shows a cover of a as a * (2 - a), so what is written here is the a that comes out right.
    FIntPoint Size = Job.Size;
    TArray<FVector4f> Now = MoveTemp(Canvas.At);
    const auto Root = [](float X) { return X <= .0031308f ? 12.92f * X : 1.055f * FMath::Pow(X, 1.f / 2.4f) - .055f; };
    for (;;)
    {
        TArray<uint8>& Out = Job.Mips.AddDefaulted_GetRef();
        Out.SetNumUninitialized(Size.X * Size.Y);
        uint8* Block = Out.GetData();
        for (int32 Y = 0; Y < Size.Y; Y += 4)
            for (int32 X = 0; X < Size.X; X += 4, Block += 16)
            {
                int32 A[16], Most = 0, Least = 255;
                FVector3f C[16], Sum(.03f, .03f, .03f);
                float Weight = 1.f;
                for (int32 K = 0; K < 16; ++K)
                {
                    const FVector4f& P = Now[(Y + (K >> 2)) * Size.X + X + (K & 3)];
                    A[K] = FMath::Clamp(FMath::RoundToInt32(255.f * (1.f - FMath::Sqrt(FMath::Max(1.f - P.W, 0.f)))), 0, 255);
                    Most = FMath::Max(Most, A[K]);
                    Least = FMath::Min(Least, A[K]);
                    C[K] = P.W > .01f ? FVector3f(P.X, P.Y, P.Z) / P.W : FVector3f(-1.f, 0.f, 0.f);
                    Sum = Sum + FVector3f(P.X, P.Y, P.Z) * 30.f;
                    Weight += P.W * 30.f;
                }
                const FVector3f Mean = Sum / Weight;
                int32 Bright = 0, Dark = 0;
                float High = -1.f, Low = 9.f;
                const auto Luma = [](const FVector3f& V) { return .3f * V.X + .6f * V.Y + .1f * V.Z; };
                for (int32 K = 0; K < 16; ++K)
                {
                    if (C[K].X < 0.f) C[K] = Mean;
                    C[K] = FVector3f(Root(C[K].X), Root(C[K].Y), Root(C[K].Z));
                    if (const float Is = Luma(C[K]); Is > High) { High = Is; Bright = K; }
                    if (const float Is = Luma(C[K]); Is < Low) { Low = Is; Dark = K; }
                }
                const auto Short = [](const FVector3f& V) { return uint16(FMath::RoundToInt32(FMath::Clamp(V.X, 0.f, 1.f) * 31.f) << 11 | FMath::RoundToInt32(FMath::Clamp(V.Y, 0.f, 1.f) * 63.f) << 5 | FMath::RoundToInt32(FMath::Clamp(V.Z, 0.f, 1.f) * 31.f)); };
                const uint16 One = Short(C[Bright]), Two = Short(C[Dark]);
                const FVector3f Span = C[Dark] - C[Bright];
                const float Squared = FMath::Max(Span.X * Span.X + Span.Y * Span.Y + Span.Z * Span.Z, 1.e-9f);
                uint64 Bits = 0;
                uint32 Picks = 0;
                for (int32 K = 0; K < 16; ++K)
                {
                    const int32 Down = Most > Least ? ((Most - A[K]) * 14 + Most - Least) / (2 * (Most - Least)) : 0;
                    Bits |= uint64(Down == 0 ? 0 : Down == 7 ? 1 : Down + 1) << (3 * K);
                    const FVector3f D = C[K] - C[Bright];
                    const int32 Third = FMath::Clamp(FMath::RoundToInt32(3.f * (D.X * Span.X + D.Y * Span.Y + D.Z * Span.Z) / Squared), 0, 3);
                    Picks |= uint32(Third == 0 ? 0 : Third == 3 ? 1 : Third + 1) << (2 * K);
                }
                Block[0] = uint8(Most);
                Block[1] = uint8(Least);
                for (int32 K = 0; K < 6; ++K) Block[2 + K] = uint8(Bits >> (8 * K));
                Block[8] = uint8(One); Block[9] = uint8(One >> 8); Block[10] = uint8(Two); Block[11] = uint8(Two >> 8);
                for (int32 K = 0; K < 4; ++K) Block[12 + K] = uint8(Picks >> (8 * K));
            }
        if (FMath::Min(Size.X, Size.Y) <= 4) break;
        const FIntPoint Half(Size.X / 2, Size.Y / 2);
        TArray<FVector4f> Small;
        Small.SetNumUninitialized(Half.X * Half.Y);
        for (int32 Y = 0; Y < Half.Y; ++Y)
            for (int32 X = 0; X < Half.X; ++X)
            {
                const FVector4f* const P = &Now[Y * 2 * Size.X + X * 2];
                Small[Y * Half.X + X] = (P[0] + P[1] + P[Size.X] + P[Size.X + 1]) * .25f;
            }
        Now = MoveTemp(Small);
        Size = Half;
    }
    if (Job.bNeedIron) { CastIron(false, Job.IronSizes); CastIron(true, Job.IronSizes + 2); }
    Job.Took = float(FPlatformTime::Seconds() - Began);
}
}
