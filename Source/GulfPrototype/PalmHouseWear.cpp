#include "PalmHouseWear.h"

#include "PalmHousePlan.h"

namespace
{
using namespace PalmHouseWear;

float Dice(int32 I, int32 J, uint32 Seed)
{
    uint32 H = uint32(I) * 374761393u + uint32(J) * 668265263u + Seed * 2246822519u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 0xffff) / 65535.f;
}
// Smooth noise, 0 to 1, that changes about once in a unit.
float Cloud(float X, float Y, uint32 Seed)
{
    const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y);
    const float A = FMath::SmoothStep(0.f, 1.f, X - I), B = FMath::SmoothStep(0.f, 1.f, Y - J);
    return FMath::Lerp(FMath::Lerp(Dice(I, J, Seed), Dice(I + 1, J, Seed), A), FMath::Lerp(Dice(I, J + 1, Seed), Dice(I + 1, J + 1, Seed), A), B);
}

// One of the four ways its walls look, in cm: along the wall and up.
struct FSide
{
    TArray<float> Is;
    float From = 0.f, Long = 1.f, Tall = 1.f;       // where its left edge is, and how much it shows
    uint32 Seed = 0;

    float X(int32 I) const { return From + (I + .5f) * Long / Wide; }
    float Z(int32 J) const { return Tall - (J + .5f) * Tall / High; }
    int32 Column(float At) const { return FMath::Clamp(FMath::FloorToInt32((At - From) * Wide / Long), 0, Wide - 1); }
    int32 Row(float Up) const { return FMath::Clamp(FMath::FloorToInt32((Tall - Up) * High / Tall), 0, High - 1); }
    template <typename T> void Each(float X0, float X1, float Z0, float Z1, T&& Do)
    {
        if (X1 < From || X0 > From + Long || Z1 < 0.f || Z0 > Tall) return;
        const int32 I0 = Column(X0), I1 = Column(X1), J0 = Row(Z1), J1 = Row(Z0);
        for (int32 J = J0; J <= J1; ++J) for (int32 I = I0; I <= I1; ++I) Do(Is[J * Wide + I], X(I), Z(J));
    }

    // Large pale and dark clouds, long rather than high. They are so soft that a sixteenth of the points will do.
    void Clouds()
    {
        constexpr int32 Step = 4, W = Wide / Step + 1, H = High / Step + 1;
        TArray<float> Few;
        Few.SetNumUninitialized(W * H);
        for (int32 J = 0; J < H; ++J)
            for (int32 I = 0; I < W; ++I)
            {
                const float A = I * Step * Long / Wide, B = J * Step * Tall / High;
                Few[J * W + I] = (Cloud(A / 620.f, B / 430.f, Seed + 1) * .5f + Cloud(A / 240.f, B / 270.f, Seed + 2) * .3f + Cloud(A / 95.f, B / 330.f, Seed + 3) * .2f - .5f) * 1.05f;
            }
        Is.SetNumUninitialized(Wide * High);
        for (int32 J = 0; J < High; ++J)
            for (int32 I = 0; I < Wide; ++I)
            {
                const int32 P = I / Step, Q = J / Step;
                const float A = float(I % Step) / Step, B = float(J % Step) / Step;
                Is[J * Wide + I] = FMath::Lerp(FMath::Lerp(Few[Q * W + P], Few[Q * W + P + 1], A), FMath::Lerp(Few[(Q + 1) * W + P], Few[(Q + 1) * W + P + 1], A), B);
            }
    }
    // A dark line that runs down from there and thins out.
    void Run(float At, float Top, float Broad, float Down, float Much)
    {
        Each(At - Broad * 1.6f, At + Broad * 1.6f, Top - Down, Top, [&](float& V, float Px, float Pz)
        {
            const float Off = (Px - At + (Cloud(Pz / 45.f, At * .01f, Seed + 5) - .5f) * Broad) / Broad, Gone = (Top - Pz) / Down;
            V -= Much * FMath::Max(0.f, 1.f - Off * Off * .6f) * FMath::Square(1.f - Gone) * (.6f + .8f * Cloud(Pz / 22.f, At * .013f, Seed + 7));
        });
    }
    void Wall(const FPalmHouseWall& On, float At0, float Way, int32 Number)
    {
        const uint32 Own = Seed + 97u * uint32(Number + 1);
        const auto Along = [&](double R) { return At0 + Way * float(R); };
        const auto Span = [&](double R0, double R1) { return FVector2f(FMath::Min(Along(R0), Along(R1)), FMath::Max(Along(R0), Along(R1))); };
        const float Top = float(On.High), First = On.Rows.Num() ? float(FMath::Max(385., On.Rows[0].Floor)) : 385.f;
        for (const FVector2D& Part : On.Runs)
        {
            const FVector2f A = Span(Part.X, Part.Y);
            // Somebody has painted over a word or a crack, with what was left in the tin.
            for (int32 K = 0, Many = 1 + int32((A.Y - A.X) / 900.f); K < Many; ++K)
            {
                const float W = 110.f + 260.f * Dice(K, 1, Own), H = 80.f + 170.f * Dice(K, 2, Own), Px0 = A.X + (A.Y - A.X - W) * Dice(K, 3, Own), Z0 = 60.f + (Top - 300.f) * FMath::Square(Dice(K, 4, Own)), Much = Dice(K, 5, Own) < .5f ? -.17f : .20f;
                Each(FMath::Max(A.X, Px0), FMath::Min(A.Y, Px0 + W), Z0, Z0 + H, [&](float& V, float, float) { V = V * .55f + Much; });
            }
            // The ground floor is deeper, and what splashes up from the pavement stays on it.
            Each(A.X, A.Y, 0.f, First - 20.f, [&](float& V, float Px, float Pz) { V -= .26f + .55f * FMath::Square(FMath::Max(0.f, 1.f - Pz / 120.f)) * (.4f + .9f * Cloud(Px / 42.f, Pz / 60.f, Own + 6)); });
            // From under the edge of the roof, a curtain of all lengths.
            Each(A.X, A.Y, Top - 330.f, Top - 10.f, [&](float& V, float Px, float Pz)
            {
                const float Down = 45.f + 290.f * FMath::Cube(Cloud(Px / 47.f, .5f, Own + 8)) + 60.f * Cloud(Px / 330.f, .5f, Own + 9), Gone = (Top - Pz) / Down;
                if (Gone < 1.f) V -= .75f * (.35f + .65f * Cloud(Px / 24.f, Pz / 260.f, Own + 10)) * (1.f - Gone);
            });
        }
        for (int32 I = 0; I < On.Panes.Num(); ++I)
        {
            const FPalmHouseWall::FPane& P = On.Panes[I];
            if (P.Kind > 1) continue;
            const float M = Along(P.R), Half = float(P.Wide) * .5f + 9.f, Sill = float(P.U - P.High * .5) - 6.f;
            // Dust below it, and a line from each end of the sill, one longer than the other.
            Each(M - Half, M + Half, Sill - 62.f, Sill, [&](float& V, float Px, float Pz) { V -= .30f * (1.f - (Sill - Pz) / 62.f) * (.5f + .8f * Cloud(Px / 26.f, Pz / 70.f, Own + 11)); });
            for (const int32 End : {-1, 1}) if (Dice(I, End, Own + 12) < .8f) Run(M + End * (Half + 1.f), Sill, 7.f + 7.f * Dice(I, End, Own + 13), 55.f + 190.f * FMath::Square(Dice(I, End, Own + 14)), .45f + .45f * Dice(I, End, Own + 15));
        }
        // Under a slab it stays wet for longest.
        for (const FPalmHouseWall::FLedge& E : On.Ledges)
        {
            const FVector2f A = Span(FMath::Max(0., E.R0), FMath::Min(On.Wide, E.R1));
            Each(A.X, A.Y, float(E.U) - 130.f, float(E.U) - 14.f, [&](float& V, float Px, float Pz)
            {
                const float Down = 25.f + 95.f * FMath::Square(Cloud(Px / 38.f, .5f, Own + 16)), Gone = (float(E.U) - 14.f - Pz) / Down;
                if (Gone < 1.f) V -= .45f * (1.f - Gone);
            });
        }
    }
};
}

TArray<TArray<FColor>> PalmHouseWear::Paint(const TArray<FPalmHouseShape>& Shapes, int32& Rows)
{
    Rows = int32(FMath::RoundUpToPowerOfTwo(uint32(FMath::Max(1, Shapes.Num()))));
    TArray<TArray<FColor>> Copies;
    TArray<FColor>& Whole = Copies.AddDefaulted_GetRef();
    Whole.Init(FColor(128, 128, 128, 128), Wide * High * Rows);
    for (int32 K = 0; K < Shapes.Num(); ++K)
    {
        const FPalmHouseShape& Shape = Shapes[K];
        if (Shape.Walls.Num() == 0) continue;
        const FVector Size = Shape.Bounds.Max - Shape.Bounds.Min;
        for (int32 S = 0; S < 4; ++S)
        {
            const bool bAlongY = S < 2;
            FSide Side;
            Side.Seed = 1000u * uint32(S + 1) + uint32(FMath::RoundToInt32(Size.X + Size.Y * 3. + Size.Z * 7.));
            Side.From = float(bAlongY ? Shape.Bounds.Min.Y : Shape.Bounds.Min.X);
            Side.Long = float(FMath::Max(1., bAlongY ? Size.Y : Size.X));
            Side.Tall = float(FMath::Max(1., Shape.Bounds.Max.Z));
            Side.Clouds();
            for (int32 W = 0; W < Shape.Walls.Num(); ++W)
            {
                const FPalmHouseModel::FSpot& On = Shape.Walls[W].Spot;
                if ((bAlongY ? On.Out.X : On.Out.Y) * (S % 2 ? -1. : 1.) < .9) continue;
                Side.Wall(Shape.Walls[W], float(bAlongY ? On.Foot.Y : On.Foot.X), float(bAlongY ? On.Right.Y : On.Right.X), W);
            }
            for (int32 I = 0; I < Wide * High; ++I)
            {
                const uint8 Its = uint8(FMath::Clamp(FMath::RoundToInt32(127.5f + 127.5f * Side.Is[I]), 0, 255));
                FColor& To = Whole[K * Wide * High + I];
                (S == 0 ? To.R : S == 1 ? To.G : S == 2 ? To.B : To.A) = Its;
            }
        }
    }
    for (int32 W = Wide, H = High * Rows; W > 1 || H > 1;)
    {
        const TArray<FColor> From = Copies.Last();
        const int32 W0 = W, H0 = H;
        W = FMath::Max(1, W / 2);
        H = FMath::Max(1, H / 2);
        TArray<FColor>& To = Copies.AddDefaulted_GetRef();
        To.SetNumUninitialized(W * H);
        for (int32 Y = 0; Y < H; ++Y)
            for (int32 X = 0; X < W; ++X)
            {
                const int32 X0 = FMath::Min(X * 2, W0 - 1), X1 = FMath::Min(X * 2 + 1, W0 - 1), Y0 = FMath::Min(Y * 2, H0 - 1), Y1 = FMath::Min(Y * 2 + 1, H0 - 1);
                const FColor &A = From[Y0 * W0 + X0], &B = From[Y0 * W0 + X1], &C = From[Y1 * W0 + X0], &D = From[Y1 * W0 + X1];
                To[Y * W + X] = FColor(uint8((A.R + B.R + C.R + D.R + 2) / 4), uint8((A.G + B.G + C.G + D.G + 2) / 4), uint8((A.B + B.B + C.B + D.B + 2) / 4), uint8((A.A + B.A + C.A + D.A + 2) / 4));
            }
    }
    return Copies;
}
