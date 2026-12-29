#include "PalmWheelsShape.h"

namespace PalmWheelsShape
{
namespace
{
constexpr float Tau = 6.28318531f;
constexpr float Rounds = 2.f;           // the picture of the tyre goes round twice
// Rows of the picture: the side of the tyre from the rim outwards, the tread across, the face of the rim and the brake disc from the middle outwards, and a bare one for all the rest.
constexpr float SideFrom = 3.f, SideTo = 205.f, TreadFrom = 211.f, TreadTo = 349.f, FaceFrom = 355.f, FaceTo = 445.f, DiscFrom = 451.f, DiscTo = 501.f, Bare = 508.f;
constexpr float Dome = .93f;            // where on its half width the side of a tyre goes over into the tread

const FSize Sizes[] =
{
    { 33.12f, 11.87f, 23.0f, 1.f / 10.f, 1.25f, 15.2f },      // each spoke of a pair is one: the openings on its two sides are 45 and 27 degrees
    { 31.70f, 10.15f, 21.5f, 1.f / 10.f, 1.2f, 14.6f },
    { 30.26f, 8.75f, 20.6f, 1.f / 16.f, 1.1f, 13.4f },
    { 41.50f, 12.95f, 24.8f, 1.f / 8.f, 1.7f, 16.2f },
    // A staggered road set uses its own effective diameter, not the saloon's rolling radius.
    { 36.00f, 12.20f, 26.15f, 1.f / 12.f, 1.10f, 18.9f },
    { 36.375f, 12.20f, 25.90f, 1.f / 5.f, 1.22f, 18.3f },
    { 33.225f, 12.20f, 22.65f, 1.f / 5.f, 1.32f, 15.3f },
    { 36.375f, 12.20f, 25.90f, 1.f / 10.f, 1.22f, 18.3f },
    { 36.00f, 12.20f, 26.15f, 1.f / 6.f, 1.10f, 18.9f },
    { 33.225f, 12.20f, 22.65f, 1.f / 18.f, 1.32f, 15.3f }
};

struct FCoat { FVector3f Colour; float Metal, Rough; };
const FCoat Rubber = { { .0070f, .0073f, .0078f }, 0.f, .74f };      // this dark and a little blue: a low sun behind the camera makes brown leather of anything else
const FCoat Iron = { { .36f, .35f, .34f }, .95f, .34f };
const FCoat Shade = { { .012f, .012f, .012f }, 0.f, .9f };
struct FPaint { FCoat Face, Pocket, Lip, Barrel, Cap, Nut, Caliper; };
// The faces of the light metal wheels are satin: smoother, the sun burnt a white patch into one of the spokes.
const FPaint Paints[] =
{
    { { { .50f, .51f, .53f }, .82f, .50f }, { { .050f, .052f, .056f }, .25f, .48f }, { { .56f, .57f, .58f }, .9f, .40f }, { { .16f, .16f, .165f }, .7f, .42f }, { { .045f, .046f, .05f }, .2f, .32f }, { { .55f, .55f, .55f }, 1.f, .22f }, { { .25f, .011f, .010f }, .05f, .36f } },
    { { { .40f, .40f, .39f }, .45f, .36f }, { { .22f, .22f, .215f }, .4f, .5f }, { { .44f, .44f, .43f }, .5f, .32f }, { { .13f, .13f, .125f }, .4f, .5f }, { { .66f, .66f, .67f }, 1.f, .10f }, { { .5f, .5f, .5f }, 1.f, .25f }, { { .17f, .16f, .15f }, .6f, .56f } },
    { { { .40f, .41f, .42f }, .35f, .40f }, { { .10f, .10f, .105f }, .2f, .55f }, { { .42f, .43f, .44f }, .4f, .36f }, { { .10f, .10f, .10f }, .4f, .5f }, { { .30f, .31f, .32f }, .4f, .35f }, { { .4f, .4f, .4f }, .9f, .3f }, { { .17f, .16f, .15f }, .6f, .56f } },
    { { { .52f, .52f, .51f }, .85f, .48f }, { { .30f, .30f, .30f }, .8f, .40f }, { { .56f, .56f, .55f }, .9f, .40f }, { { .15f, .15f, .15f }, .7f, .4f }, { { .055f, .055f, .055f }, .3f, .4f }, { { .6f, .6f, .6f }, 1.f, .18f }, { { .17f, .16f, .15f }, .6f, .56f } },
    // Graphite with a diamond cut shoulder, light mag wheels and two-piece champagne wheels.
    { { { .125f, .144f, .173f }, .88f, .30f }, { { .024f, .029f, .037f }, .65f, .41f }, { { .44f, .48f, .52f }, .95f, .24f }, { { .064f, .071f, .083f }, .70f, .37f }, { { .024f, .026f, .038f }, .81f, .26f }, { { .65f, .41f, .13f }, .89f, .25f }, { { .49f, .69f, .025f }, .12f, .27f } },
    { { { .55f, .54f, .50f }, .91f, .32f }, { { .12f, .112f, .10f }, .76f, .44f }, { { .63f, .63f, .61f }, .91f, .24f }, { { .084f, .075f, .066f }, .65f, .42f }, { { .078f, .054f, .03f }, .62f, .28f }, { { .53f, .50f, .47f }, .94f, .26f }, { { .65f, .018f, .012f }, .14f, .28f } },
    { { { .46f, .28f, .122f }, .83f, .37f }, { { .11f, .062f, .033f }, .67f, .47f }, { { .70f, .68f, .61f }, .94f, .24f }, { { .132f, .112f, .081f }, .70f, .44f }, { { .028f, .025f, .02f }, .40f, .31f }, { { .50f, .47f, .43f }, .94f, .25f }, { { .157f, .133f, .119f }, .42f, .34f } },
    // Pearl white magnesium, deep blue centre nut and orange brake.
    { { { 0.746f, 0.71f, 0.626f }, 0.7f, 0.32f }, { { 0.12f, 0.115f, 0.113f }, 0.74f, 0.43f }, { { 0.65f, 0.67f, 0.69f }, 0.92f, 0.225f }, { { 0.084f, 0.082f, 0.078f }, 0.7f, 0.35f }, { { 0.044f, 0.071f, 0.137f }, 0.82f, 0.26f }, { { 0.021f, 0.134f, 0.565f }, 0.75f, 0.23f }, { { 0.842f, 0.107f, 0.006f }, 0.16f, 0.27f } },
    // Satin bronze six-spoke face around a dark centre and yellow caliper.
    { { { 0.484f, 0.267f, 0.106f }, 0.89f, 0.34f }, { { 0.079f, 0.039f, 0.022f }, 0.74f, 0.4f }, { { 0.568f, 0.363f, 0.194f }, 0.91f, 0.224f }, { { 0.075f, 0.058f, 0.046f }, 0.74f, 0.38f }, { { 0.018f, 0.017f, 0.024f }, 0.84f, 0.26f }, { { 0.674f, 0.63f, 0.561f }, 0.9f, 0.229f }, { { 0.858f, 0.462f, 0.018f }, 0.12f, 0.26f } },
    // Turned aluminium turbine face, recessed dark pockets, violet hub.
    { { { 0.46f, 0.466f, 0.5f }, 0.89f, 0.334f }, { { 0.042f, 0.035f, 0.051f }, 0.63f, 0.39f }, { { 0.715f, 0.718f, 0.733f }, 0.966f, 0.24f }, { { 0.09f, 0.084f, 0.102f }, 0.76f, 0.45f }, { { 0.178f, 0.02f, 0.327f }, 0.65f, 0.25f }, { { 0.618f, 0.532f, 0.393f }, 0.91f, 0.23f }, { { 0.276f, 0.024f, 0.113f }, 0.16f, 0.298f } }
};

/** An opening in the face of the rim and its share of the round. Bar: half of the spoke beside it, near the middle and near the rim. Power: 2 is an ellipse, more a box with round corners. */
struct FCell { float Degrees, In, Out, Power, BarIn, BarOut; };
struct FFace
{
    int32 Times;                        // so often round
    int32 Num;
    FCell Cells[2];
    float From, To;                     // the ring they are cut into
    float Deep, Bevel;                  // how thick it is, and how round its edges
    int32 Knots;
    float Line[14];                     // radius and how far out, from the middle to the rim
    int32 Nuts;
    float NutAt, NutWide, NutTall, Cap, CapTall;
};
const FFace Faces[] =
{
    { 5, 2, { { 45.f, 8.6f, 19.7f, 3.4f, 1.35f, 1.45f }, { 27.f, 10.6f, 19.3f, 4.5f, 1.05f, 1.30f } }, 7.6f, 21.2f, 3.3f, .42f, 6, { 0.f, 4.7f, 7.6f, 5.0f, 11.f, 6.1f, 16.f, 7.9f, 19.5f, 9.0f, 21.2f, 9.5f }, 5, 5.7f, .98f, 1.5f, 3.5f, 1.5f },
    { 10, 1, { { 36.f, 14.7f, 18.1f, 3.2f, 2.0f, 2.2f } }, 13.2f, 19.6f, 1.3f, .30f, 7, { 0.f, 2.6f, 8.f, 2.9f, 11.0f, 5.0f, 13.f, 6.3f, 15.f, 6.1f, 17.6f, 4.1f, 19.6f, 2.4f }, 0, 0.f, 0.f, 0.f, 9.3f, 3.6f },
    { 16, 1, { { 22.5f, 14.9f, 18.6f, 3.6f, 1.05f, 1.15f } }, 13.8f, 19.7f, 1.5f, .22f, 6, { 0.f, 8.3f, 6.f, 8.2f, 12.f, 7.7f, 16.f, 7.3f, 18.8f, 7.6f, 19.7f, 7.9f }, 0, 0.f, 0.f, 0.f, 5.0f, .5f },
    { 8, 1, { { 45.f, 11.4f, 19.6f, 2.9f, 1.9f, 2.1f } }, 9.6f, 22.4f, 1.5f, .34f, 6, { 0.f, 4.0f, 8.4f, 4.0f, 10.5f, 3.4f, 14.f, 2.45f, 19.f, 1.55f, 22.4f, 1.1f }, 6, 7.0f, 1.0f, 1.9f, 4.6f, 5.4f },
    // Six pairs fork well past the centre lock. The two cells together span one sixth of a turn.
    { 6, 2, { { 40.f, 6.45f, 22.90f, 3.3f, 1.04f, .97f }, { 20.f, 13.2f, 22.5f, 3.15f, 1.62f, .85f } }, 5.6f, 24.15f, 2.60f, .32f, 7, { 0.f, 5.f, 5.6f, 5.5f, 9.f, 6.2f, 13.5f, 8.3f, 18.f, 9.7f, 22.f, 10.2f, 24.15f, 10.1f }, 0, 0.f, 0.f, 0.f, 4.35f, 1.3f },
    // Five outward-swept blades with room behind the face for the red calliper.
    { 5, 1, { { 72.f, 8.1f, 22.3f, 2.82f, 2.5f, 1.76f } }, 7.2f, 23.83f, 3.1f, .55f, 6, { 0.f, 4.8f, 7.2f, 5.25f, 11.f, 6.6f, 16.5f, 9.2f, 21.f, 10.3f, 23.83f, 10.1f }, 5, 5.2f, .96f, 1.4f, 3.5f, 1.6f },
    // Recessed phone dial with a separately machined lip.
    { 5, 1, { { 72.f, 8.1f, 17.9f, 2.f, 3.66f, 4.32f } }, 7.05f, 20.65f, 2.8f, .65f, 7, { 0.f, 4.2f, 7.05f, 4.7f, 10.5f, 6.1f, 14.f, 6.55f, 17.f, 6.30f, 19.4f, 6.0f, 20.65f, 6.65f }, 5, 5.15f, .93f, 1.35f, 3.25f, 1.15f },
    // The locknut and caliper still have room behind the straight race spokes.
    { 10, 1, { { 36.f, 6.7f, 22.5f, 3.1f, 1.04f, .99f } }, 5.7f, 23.83f, 2.8f, .33f, 7,
        { 0.f, 4.82f, 5.7f, 5.4f, 9.f, 6.3f, 13.5f, 8.15f, 18.f, 9.6f, 22.f, 10.25f, 23.83f, 10.1f },
        0, 0.f, 0.f, 0.f, 4.35f, 1.3f },
    // Six flared roots transition into narrow shoulders.
    { 6, 1, { { 60.f, 8.32f, 22.87f, 3.55f, 2.34f, 1.7f } }, 7.35f, 24.15f, 3.05f, .48f, 6,
        { 0.f, 4.88f, 7.35f, 5.46f, 11.f, 6.89f, 16.5f, 9.1f, 21.f, 10.1f, 24.15f, 10.1f },
        6, 5.35f, .9f, 1.38f, 3.15f, 1.4f },
    // Short turbine slots sit outside the raised centre of the eighties disc.
    { 18, 1, { { 20.f, 12.55f, 17.96f, 3.47f, .92f, .94f } }, 10.8f, 20.65f, 2.52f, .32f, 7,
        { 0.f, 4.4f, 6.f, 5.4f, 10.8f, 7.42f, 13.1f, 7.68f, 17.f, 7.75f, 19.4f, 7.2f, 20.65f, 7.69f },
        5, 5.39f, .94f, 1.32f, 3.55f, 1.36f }
};

/** Through all the knots, without corners. */
float Along(const float* Line, int32 Knots, float X)
{
    int32 I = 0;
    while (I < Knots - 2 && X > Line[I * 2 + 2]) ++I;
    const auto Kx = [Line](int32 K) { return Line[K * 2]; };
    const auto Ky = [Line](int32 K) { return Line[K * 2 + 1]; };
    const auto Slope = [&](int32 K) { const int32 A = FMath::Max(K - 1, 0), B = FMath::Min(K + 1, Knots - 1); return (Ky(B) - Ky(A)) / FMath::Max(Kx(B) - Kx(A), .01f); };
    const float Long = FMath::Max(Kx(I + 1) - Kx(I), .01f), T = FMath::Clamp((X - Kx(I)) / Long, 0.f, 1.f), T2 = T * T, T3 = T2 * T;
    return (2.f * T3 - 3.f * T2 + 1.f) * Ky(I) + (T3 - 2.f * T2 + T) * Long * Slope(I) + (3.f * T2 - 2.f * T3) * Ky(I + 1) + (T3 - T2) * Long * Slope(I + 1);
}
float Front(const FFace& Face, float R) { return Along(Face.Line, Face.Knots, R); }

uint8 Byte(float Is) { return uint8(FMath::Clamp(Is * 255.f + .5f, 0.f, 255.f)); }
FColor Root(const FCoat& Coat) { return FColor(Byte(FMath::Sqrt(Coat.Colour.X)), Byte(FMath::Sqrt(Coat.Colour.Y)), Byte(FMath::Sqrt(Coat.Colour.Z)), Byte(Coat.Metal)); }

FPoint Dressed(const FCoat& Coat, ERole Role, float Gives = 0.f, float Round = 0.f)
{
    FPoint Is;
    Is.Colour = Root(Coat); Is.More = FVector2f(Gives, Coat.Rough); Is.How = FVector2f(float(Role), Round); Is.Uv = FVector2f(.5f, Bare / High);
    return Is;
}
FVector3f Turned(float R, float Angle, float Y) { return FVector3f(R * FMath::Cos(Angle), Y, R * FMath::Sin(Angle)); }

/**
 * A sheet of points, Cols + 1 along and those from First to Last of so many Rows across. It leans as its own neighbours say, those outside of its share as well, unless Place has set
 * that itself. Flip: 1 or -1, which side of it is seen.
 */
template <typename FPlace> void Sheet(FShape& Into, int32 Cols, int32 First, int32 Last, int32 Rows, float Flip, FPlace&& Place)
{
    const int32 Base = Into.Points.Num(), Long = Cols + 1;
    const auto At = [&Place](int32 C, int32 R) { FPoint Is; Place(C, R, Is); return Is; };
    for (int32 R = First; R <= Last; ++R)
        for (int32 C = 0; C <= Cols; ++C)
        {
            FPoint Is = At(C, R);
            const FPoint A = At(C - 1, R), B = At(C + 1, R), L = At(C, FMath::Max(R - 1, 0)), M = At(C, FMath::Min(R + 1, Rows - 1));
            FVector3f Way = B.P - A.P, Across = M.P - L.P;
            if (Is.N.SizeSquared() < .5f) Is.N = (FVector3f::CrossProduct(Way, Across) * Flip).GetSafeNormal();
            if (B.Uv.X < A.Uv.X) Way = -Way;
            if (M.Uv.Y < L.Uv.Y) Across = -Across;
            Is.T = (Way - Is.N * FVector3f::DotProduct(Way, Is.N)).GetSafeNormal();
            if (Is.T.SizeSquared() < .5f) Is.T = FVector3f::CrossProduct(Is.N, FMath::Abs(Is.N.Y) < .9f ? FVector3f(0.f, 1.f, 0.f) : FVector3f(1.f, 0.f, 0.f)).GetSafeNormal();
            Is.Hand = FVector3f::DotProduct(FVector3f::CrossProduct(Is.N, Is.T), Across) < 0.f ? -1.f : 1.f;
            Into.Points.Add(Is);
        }
    const auto Tri = [&Into](int32 A, int32 B, int32 C)
    {
        const FPoint& Pa = Into.Points[A]; const FPoint& Pb = Into.Points[B]; const FPoint& Pc = Into.Points[C];
        const FVector3f N = FVector3f::CrossProduct(Pc.P - Pa.P, Pb.P - Pa.P);
        if (N.SizeSquared() < 1.e-7f) return;
        const bool bRight = FVector3f::DotProduct(N, Pa.N + Pb.N + Pc.N) > 0.f;
        Into.Corners.Add(A); Into.Corners.Add(bRight ? B : C); Into.Corners.Add(bRight ? C : B);
    };
    for (int32 R = 0; R < Last - First; ++R)
        for (int32 C = 0; C < Cols; ++C)
        {
            const int32 A = Base + R * Long + C;
            Tri(A, A + 1, A + Long + 1);
            Tri(A, A + Long + 1, A + Long);
        }
}

/** Where on the picture a place on the face of the rim is. To: how far out that goes. */
FVector2f OnFace(float R, float Turn, float To) { return FVector2f(Turn / Tau, FMath::Lerp(FaceFrom, FaceTo, FMath::Clamp(R / To, 0.f, 1.f)) / High); }

/** Turned on a lathe. Line: radius and height, a corner where the same point comes twice. Seen: a place from where one looks at it, radius and height as well. To: it wears the picture of the face, which goes so far out. */
void Lathe(FShape& Into, const TArray<FVector2f>& Line, int32 Sides, const FVector2f& Seen, const FPoint& Like, float To = 0.f)
{
    for (int32 First = 0; First < Line.Num() - 1; )
    {
        int32 Last = First + 1;
        while (Last < Line.Num() - 1 && !(Line[Last].X == Line[Last + 1].X && Line[Last].Y == Line[Last + 1].Y)) ++Last;
        const FVector2f& A = Line[(First + Last) / 2]; const FVector2f& B = Line[(First + Last) / 2 + ((First + Last) / 2 < Last ? 1 : 0)];
        const float Flip = (A.Y - B.Y) * (Seen.X - A.X) + (B.X - A.X) * (Seen.Y - A.Y) < 0.f ? -1.f : 1.f;
        Sheet(Into, Sides, 0, Last - First, Last - First + 1, Flip, [&](int32 C, int32 R, FPoint& Is)
        {
            Is = Like;
            Is.P = Turned(FMath::Max(Line[First + R].X, .001f), Tau * C / Sides, Line[First + R].Y);
            if (To > 0.f) { Is.Uv = OnFace(Line[First + R].X, Tau * C / Sides, To); Is.How.Y = 1.f; }
        });
        First = Last + 1;
    }
}

/** The line of a tyre across, from the outer bead over the tread to the inner one: radius, side, and how much it gives. */
struct FLine { TArray<FVector2f> At; TArray<float> Gives; int32 Shoulder = 0; };
FLine Section(const FSize& S, bool bFine)
{
    const float A = S.Tall - S.Rim;
    const float Side[][3] = { { -.3f / A, .85f, 0.f }, { .06f, .905f, .03f }, { .2f, .965f, .17f }, { .42f, 1.f, .42f }, { .64f, .992f, .67f }, { .82f, .955f, .88f }, { .925f, Dome - .015f, 1.f } };
    const float Top[][2] = { { .976f, .865f }, { .993f, .76f }, { 1.f, .42f }, { 1.f, 0.f } };
    FLine Is;
    TArray<FVector2f> Half; TArray<float> Gives;
    for (int32 I = 0; I < 7; ++I) if (bFine || (I != 1 && I != 4)) { Half.Add(FVector2f(S.Rim + A * Side[I][0], S.Half * Side[I][1])); Gives.Add(Side[I][2]); }
    Is.Shoulder = Half.Num() - 1;
    for (int32 I = 0; I < 4; ++I) if (bFine || I != 1) { Half.Add(FVector2f(S.Rim + A * Top[I][0], S.Half * Top[I][1])); Gives.Add(1.f); }
    Is.At = Half; Is.Gives = Gives;
    for (int32 I = Half.Num() - 2; I >= 0; --I) { Is.At.Add(FVector2f(Half[I].X, -Half[I].Y)); Is.Gives.Add(Gives[I]); }
    return Is;
}

constexpr int32 Lugs = 28;              // of the coarse tread, round it
/** How much of a lug of the coarse tread stands here, 0 to 1. Turn: round the wheel; the two shoulders do not stand side by side. */
float Lug(float Turn, float Y)
{
    const float X = Turn * Lugs + (Y < 0.f ? .5f : 0.f), F = X - FMath::FloorToFloat(X);
    return FMath::SmoothStep(0.f, .1f, F) * (1.f - FMath::SmoothStep(.56f, .66f, F));
}

void Rubbers(EStyle Style, bool bFine, bool bStand, FShape& Into)
{
    const FSize& S = Sizes[Style];
    const FLine Line = Section(S, bFine);
    const bool bCoarse = Style == Rough && bFine, bLugs = bCoarse && bStand;
    const int32 Rows = Line.At.Num(), Cols = bLugs ? Lugs * 5 : bFine ? 88 : 44, Edge = Line.Shoulder, Other = Rows - 1 - Edge;
    const auto Place = [&](int32 C, int32 R, FPoint& Is)
    {
        // Five columns to a lug, close together where it rises and falls.
        static const float Steps[5] = { 0.f, .1f, .33f, .56f, .66f };
        const float Turn = bLugs ? (FMath::FloorToFloat(C / 5.f) + Steps[(C + 500) % 5]) / Lugs + 0.f : float(C) / Cols;
        FVector2f P = Line.At[R];
        Is = Dressed(Rubber, Tyre, Line.Gives[R], Rounds);
        if (bCoarse)
        {
            const float Out = FMath::SmoothStep(.55f, .9f, FMath::Abs(P.Y) / S.Half) * FMath::SmoothStep(.6f, .9f, (P.X - S.Rim) / (S.Tall - S.Rim));
            P.X -= 1.5f * Out * (bLugs ? 1.f - Lug(Turn, P.Y > 0.f ? 1.f : -1.f) : .44f);          // or what they come to on the way round
        }
        Is.P = Turned(P.X, Turn * Tau, P.Y);
        Is.Uv.X = Turn * Rounds;
    };
    // How far along the line each row lies, so that the picture is not stretched.
    TArray<float> Way;
    Way.Add(0.f);
    for (int32 R = 1; R < Rows; ++R) Way.Add(Way[R - 1] + FMath::Sqrt(FMath::Square(Line.At[R].X - Line.At[R - 1].X) + FMath::Square(Line.At[R].Y - Line.At[R - 1].Y)));
    const auto Row = [&Way](int32 R, int32 A, int32 B, float From, float To) { return FMath::Lerp(From, To, (Way[R] - Way[A]) / (Way[B] - Way[A])) / High; };
    Sheet(Into, Cols, 0, Edge, Rows, 1.f, [&](int32 C, int32 R, FPoint& Is) { Place(C, R, Is); Is.Uv.Y = Row(R, 0, Edge, SideFrom, SideTo); });
    Sheet(Into, Cols, Edge, Other, Rows, 1.f, [&](int32 C, int32 R, FPoint& Is) { Place(C, R, Is); Is.Uv.Y = Row(R, Edge, Other, TreadFrom, TreadTo); });
    // White letters and a white wall are for those who pass by. The side towards the car, which one sees from behind, has the shoulder,
    // and from there on the plain strip between the letters and the shoulder, drawn out to the rim.
    const auto Blank = [&](int32 R)
    {
        const float Bald = Style == Steel ? .738f : .665f, Rim = Style == Steel ? .733f : .62f;       // that one has its small print there
        const float T = (Way[R] - Way[Other]) / (Way[Rows - 1] - Way[Other]);
        return FMath::Lerp(SideFrom, SideTo, T < 1.f - Bald ? 1.f - T : FMath::Lerp(Bald, Rim, (T - 1.f + Bald) / Bald)) / High;
    };
    Sheet(Into, Cols, Other, Rows - 1, Rows, 1.f, [&](int32 C, int32 R, FPoint& Is) { Place(C, R, Is); Is.Uv = FVector2f(-Is.Uv.X, Blank(R)); });
}

/** Half of the angle an opening takes at this radius. */
float Gap(const FCell& Cell, float R)
{
    const float Bar = FMath::Lerp(Cell.BarIn, Cell.BarOut, FMath::Clamp((R - Cell.In) / (Cell.Out - Cell.In), 0.f, 1.f));
    return FMath::Max(FMath::DegreesToRadians(Cell.Degrees * .5f) - Bar / FMath::Max(R, 1.f), .004f);
}
/** How far below its middle the face lies near an edge: a quarter of a circle. T: 0 far from the edge, 1 at it. */
constexpr float EdgeWide = .8f;         // cm
float Falls(float Bevel, float T) { return Bevel * (1.f - FMath::Sqrt(FMath::Max(0.f, 1.f - T * T))); }
/** How far out the brake disc stands: behind the spokes, with room for what holds it. */
float DiscAt(EStyle Style) { const FFace& Face = Faces[Style]; return FMath::Min(-.6f, Front(Face, Sizes[Style].Brake * .8f) - Face.Deep - 5.2f); }
/** And how far from the axle that goes. */
float Reach(EStyle Style) { return FMath::Min(Sizes[Style].Brake + 2.6f, Faces[Style].To - 3.f); }

// Match the openings, bevels and the texture used when the spokes blur. Zero slope at the hub and lip.
float Sweep(EStyle Style, float R)
{
    const FFace& Face = Faces[Style];
    const float Twist = Style == SweptFive ? .27f : Style == SprintSix ? -.147f : Style == SlottedDisc ? .119f : 0.f;
    return Twist * FMath::SmoothStep(Face.From, Face.To, R);
}

void Openings(EStyle Style, bool bFine, FShape& Into)
{
    const FFace& Face = Faces[Style];
    const FPaint& Paint = Paints[Style];
    const int32 Na = !bFine ? 3 : Style == Cover ? 6 : 10, Nr = !bFine ? 3 : Style == Cover ? 6 : 9, Round = 2 * (Na + Nr);
    TArray<float> Rings;                // -1 lies on the border to the next one; the edge begins to fall away at 0, and 1 is in the opening
    if (bFine) Rings = { -1.f, -.5f, 0.f, .45f, .72f, .91f, 1.f }; else Rings = { -1.f, 0.f, 1.f };
    float Middle = 0.f;
    for (int32 Time = 0; Time < Face.Times; ++Time)
        for (int32 K = 0; K < Face.Num; ++K)
        {
            const FCell& Cell = Face.Cells[K];
            const float Half = FMath::DegreesToRadians(Cell.Degrees * .5f), At = Middle + Half;
            Middle += 2.f * Half;
            // Once round the share of this opening, and what lies towards its middle on the edge of the opening itself.
            const auto Border = [&](int32 C)
            {
                const auto Close = [](int32 I, int32 Of) { const float X = -1.f + 2.f * I / Of; return X * (1.5f - .5f * X * X); };       // more of them where it turns a corner
                C = (C % Round + Round) % Round;
                if (C < Na) return FVector2f(Close(C, Na), -1.f);
                if ((C -= Na) < Nr) return FVector2f(1.f, Close(C, Nr));
                if ((C -= Nr) < Na) return FVector2f(-Close(C, Na), 1.f);
                return FVector2f(-1.f, -Close(C - Na, Nr));
            };
            const auto Edge = [&](const FVector2f& B, float Shrink)
            {
                const float Much = Shrink / FMath::Pow(FMath::Pow(FMath::Abs(B.X), Cell.Power) + FMath::Pow(FMath::Abs(B.Y), Cell.Power), 1.f / Cell.Power);
                const float R = FMath::Lerp(Cell.In, Cell.Out, .5f + .5f * B.Y * Much);
                return FVector2f(R, At + B.X * Much * Gap(Cell, R));
            };
            Sheet(Into, Round, 0, Rings.Num() - 1, Rings.Num(), 1.f, [&](int32 C, int32 R, FPoint& Is)
            {
                const FVector2f B = Border(C), In = Edge(B, 1.f), Out(FMath::Lerp(Face.From, Face.To, .5f + .5f * B.Y), At + B.X * Half);
                // Its edge is as broad here as in the picture of it, wherever the next one begins, and it leans as the whole face does there. From the points beside it the polish would crease where two meet.
                const FVector3f Way = Turned(In.X, In.Y, 0.f) - Turned(Out.X, Out.Y, 0.f);
                const float Length = FMath::Max(Way.Size(), .01f), Broad = FMath::Min(EdgeWide, .6f * Length), Ring = Rings[R], Part = Broad / Length, T = Ring < 0.f ? (1.f + Ring) * (1.f - Part) : 1.f - Part * (1.f - Ring);
                const float Far = FMath::Lerp(Out.X, In.X, T), Turn = FMath::Lerp(Out.Y, In.Y, T) + Sweep(Style, Far), Lean = (Front(Face, Far + .1f) - Front(Face, Far - .1f)) / .2f, X = FMath::Clamp(Ring, 0.f, .985f);
                Is = Dressed(Paint.Face, Spoke);
                Is.Uv = OnFace(Far, Turn, Face.To);             // for its dust and its rings; the material leaves out how it leans there, that is in the shape already
                Is.P = Turned(Far, Turn, Front(Face, Far) - Falls(Face.Bevel, FMath::Max(Ring, 0.f)));
                Is.N = (Turned(-Lean, Turn, 1.f) + Way * (Face.Bevel * X / FMath::Sqrt(1.f - X * X) / (Broad * Length))).GetSafeNormal();
            });
            Sheet(Into, Round, 0, 2, 3, 1.f, [&](int32 C, int32 R, FPoint& Is)
            {
                const FVector2f B = Border(C), Top = Edge(B, 1.f), In = Edge(B, 1.f - .035f * R);
                Is = Dressed(Paint.Pocket, Spoke);
                Is.P = Turned(In.X, In.Y + Sweep(Style, In.X), Front(Face, Top.X) - Face.Bevel - (Face.Deep - Face.Bevel) * R * .5f);
            });
        }
}

/** A nut, a bolt: some sides, and a low dome on top. */
void Stud(FShape& Into, float R, float Angle, float Foot, float Wide, float Tall, int32 Sides, const FPoint& Like)
{
    const FVector3f Middle = Turned(R, Angle, 0.f);
    const float Line[][2] = { { 1.f, 0.f }, { 1.f, .72f }, { .8f, .93f }, { .3f, 1.f }, { 0.f, 1.f } };
    for (int32 First = 0; First < 2; ++First)       // the side, and then the top with an edge between them
        Sheet(Into, Sides, 0, First ? 3 : 1, First ? 4 : 2, -1.f, [&](int32 C, int32 I, FPoint& Is)
        {
            Is = Like;
            Is.P = Middle + Turned(FMath::Max(.001f, Wide * Line[First + I][0]), Tau * C / Sides, Foot + Tall * Line[First + I][1]);
        });
}

// Block letters drawn with one pen: a letter, how wide it is, and the way of the pen. The second stroke of a letter follows under its small one, that of a figure under its number.
struct FLetter { char Is; float Wide; int32 Num; float Way[24]; };
constexpr float Pen = .092f;
#include "PalmSolanoWheel.inl"
const FLetter Letters[] =
{
    { 'A', .74f, 3, { .06f,.05f, .37f,.95f, .68f,.05f } }, { 'a', .74f, 2, { .18f,.32f, .56f,.32f } },
    { 'B', .66f, 9, { .08f,.5f, .38f,.5f, .56f,.38f, .56f,.20f, .42f,.08f, .08f,.08f, .08f,.92f, .38f,.92f, .52f,.78f } }, { 'b', .66f, 3, { .52f,.78f, .52f,.62f, .38f,.5f } },
    { 'C', .66f, 8, { .58f,.76f, .42f,.92f, .24f,.92f, .08f,.74f, .08f,.26f, .24f,.08f, .42f,.08f, .58f,.24f } },
    { 'D', .68f, 7, { .08f,.08f, .08f,.92f, .38f,.92f, .60f,.72f, .60f,.28f, .38f,.08f, .08f,.08f } },
    { 'E', .58f, 4, { .54f,.92f, .08f,.92f, .08f,.08f, .54f,.08f } }, { 'e', .58f, 2, { .08f,.5f, .46f,.5f } },
    { 'G', .70f, 9, { .60f,.76f, .44f,.92f, .26f,.92f, .08f,.74f, .08f,.26f, .26f,.08f, .62f,.08f, .62f,.46f, .38f,.46f } },
    { 'H', .66f, 2, { .08f,.05f, .08f,.95f } }, { 'h', .66f, 4, { .08f,.5f, .58f,.5f, .58f,.95f, .58f,.05f } },
    { 'I', .18f, 2, { .09f,.05f, .09f,.95f } },
    { 'K', .66f, 2, { .08f,.05f, .08f,.95f } }, { 'k', .66f, 3, { .58f,.95f, .14f,.46f, .60f,.05f } },
    { 'L', .54f, 3, { .08f,.95f, .08f,.08f, .52f,.08f } },
    { 'M', .82f, 5, { .08f,.05f, .08f,.92f, .41f,.34f, .74f,.92f, .74f,.05f } },
    { 'N', .68f, 4, { .08f,.05f, .08f,.92f, .60f,.08f, .60f,.95f } },
    { 'O', .70f, 9, { .26f,.08f, .44f,.08f, .62f,.26f, .62f,.74f, .44f,.92f, .26f,.92f, .08f,.74f, .08f,.26f, .26f,.08f } },
    { 'P', .64f, 6, { .08f,.05f, .08f,.92f, .40f,.92f, .56f,.76f, .56f,.60f, .40f,.44f } }, { 'p', .64f, 2, { .40f,.44f, .08f,.44f } },
    { 'R', .66f, 7, { .08f,.05f, .08f,.92f, .40f,.92f, .56f,.76f, .56f,.60f, .40f,.44f, .08f,.44f } }, { 'r', .66f, 2, { .32f,.44f, .60f,.05f } },
    { 'S', .64f, 10, { .54f,.78f, .40f,.92f, .24f,.92f, .08f,.77f, .08f,.62f, .54f,.40f, .54f,.24f, .40f,.08f, .22f,.08f, .06f,.22f } },
    { 'T', .62f, 2, { .02f,.92f, .60f,.92f } }, { 't', .62f, 2, { .31f,.92f, .31f,.05f } },
    { 'U', .66f, 6, { .08f,.95f, .08f,.26f, .24f,.08f, .42f,.08f, .58f,.26f, .58f,.95f } },
    { 'V', .70f, 3, { .05f,.95f, .35f,.07f, .65f,.95f } },
    { 'X', .68f, 2, { .06f,.95f, .62f,.05f } }, { 'x', .68f, 2, { .62f,.95f, .06f,.05f } },
    { 'W', .92f, 5, { .06f,.95f, .24f,.08f, .46f,.66f, .68f,.08f, .86f,.95f } },
    { '0', .62f, 9, { .24f,.08f, .38f,.08f, .54f,.26f, .54f,.74f, .38f,.92f, .24f,.92f, .08f,.74f, .08f,.26f, .24f,.08f } },
    { '1', .34f, 3, { .04f,.74f, .22f,.92f, .22f,.05f } },
    { '2', .60f, 6, { .08f,.76f, .24f,.92f, .40f,.92f, .54f,.76f, .08f,.08f, .56f,.08f } },
    { '3', .60f, 7, { .08f,.92f, .52f,.92f, .28f,.56f, .54f,.38f, .54f,.24f, .38f,.08f, .08f,.08f } },
    { '4', .62f, 4, { .44f,.05f, .44f,.92f, .06f,.32f, .58f,.32f } },
    { '5', .60f, 8, { .52f,.92f, .10f,.92f, .10f,.56f, .38f,.56f, .54f,.40f, .54f,.24f, .38f,.08f, .08f,.08f } },
    { '6', .62f, 9, { .48f,.92f, .24f,.92f, .08f,.74f, .08f,.24f, .24f,.08f, .38f,.08f, .54f,.24f, .54f,.38f, .38f,.54f } }, { 6, .62f, 2, { .38f,.54f, .10f,.54f } },
    { '7', .58f, 3, { .06f,.92f, .54f,.92f, .20f,.05f } },
    { '8', .62f, 9, { .20f,.52f, .08f,.68f, .22f,.92f, .40f,.92f, .54f,.68f, .42f,.52f, .54f,.30f, .40f,.08f, .22f,.08f } }, { 8, .62f, 3, { .22f,.08f, .08f,.30f, .20f,.52f } }
};
bool Writes(char Is, char Word) { return Is == Word || Is == (Word <= '9' ? Word - '0' : Word + 32); }
/** Where the strokes of a sign begin in the list; behind the end for one it does not have. A sign has one or two. */
int32 Strokes(char Word)
{
    struct FBegins
    {
        uint8 At[128];
        FBegins() { for (int32 I = 0; I < 128; ++I) { At[I] = uint8(UE_ARRAY_COUNT(Letters)); for (int32 K = 0; K < int32(UE_ARRAY_COUNT(Letters)); ++K) if (I > 32 && Letters[K].Is == I) { At[I] = uint8(K); break; } } }
    };
    static const FBegins Begins;
    return Begins.At[uint8(Word) & 127];
}

/** From the ink of a word, in heights of a letter; X, Y from its lower left. */
float FromInk(const char* Word, float X, float Y)
{
    float Best = 9.f;
    for (; *Word; ++Word)
    {
        float Wide = .36f;
        for (int32 K = Strokes(*Word); K < int32(UE_ARRAY_COUNT(Letters)) && Writes(Letters[K].Is, *Word); ++K)
        {
            const FLetter& L = Letters[K];
            Wide = L.Wide;
            if (X < -.3f || X > Wide + .3f) continue;
            for (int32 I = 0; I + 1 < L.Num; ++I)
            {
                const float* A = &L.Way[I * 2];
                const float Dx = A[2] - A[0], Dy = A[3] - A[1], T = FMath::Clamp(((X - A[0]) * Dx + (Y - A[1]) * Dy) / FMath::Max(Dx * Dx + Dy * Dy, 1.e-6f), 0.f, 1.f);
                Best = FMath::Min(Best, FMath::Sqrt(FMath::Square(X - A[0] - Dx * T) + FMath::Square(Y - A[1] - Dy * T)));
            }
        }
        X -= Wide + .16f;
    }
    return Best - Pen;
}
float Long(const char* Word)
{
    float Sum = -.16f;
    for (; *Word; ++Word)
    {
        const int32 K = Strokes(*Word);
        Sum += (K < int32(UE_ARRAY_COUNT(Letters)) ? Letters[K].Wide : .36f) + .16f;
    }
    return Sum;
}

/** From the bars that a tyre has between its words. X: along it from the middle of that place, Up: from the rim, Side: how high that is in all, Half: half of the room there is. All cm. */
float FromBars(EStyle Style, float X, float Up, float Side, float Half)
{
    const auto Box = [](float Dx, float Dy) { return FMath::Max(Dx, Dy); };
    if (Style == Rough)
    {
        // Claws: short, broad and slanted.
        const float Y = Up - .47f * Side, Lean = X - .35f * Y, Pitch = 1.9f, K = FMath::FloorToFloat(Lean / Pitch + .5f);
        return FMath::Abs(K) > FMath::Min(3.f, FMath::FloorToFloat(Half / Pitch - 1.5f)) ? 9.f : Box(FMath::Abs(Lean - K * Pitch) - .52f, FMath::Abs(Y) - 2.1f + .22f * FMath::Abs(K));
    }
    float Best = 9.f;
    for (int32 I = -1; I <= 1; ++I)         // three long ones, cut off aslant
    {
        const float Y = Up - (.47f + .115f * I) * Side;
        Best = FMath::Min(Best, Box(FMath::Abs(X - .9f * Y) - (Half - 2.6f - 1.5f * (I + 1)), FMath::Abs(Y) - .22f));
    }
    return Best;
}

float Grain(int32 X, int32 Y)
{
    uint32 H = uint32(X) * 374761393u + uint32(Y) * 668265263u;
    H = (H ^ (H >> 13)) * 1274126177u;
    return float((H ^ (H >> 16)) & 1023u) / 1023.f;
}
/** Cloudy, 0 to 1. After so many cells of X it comes again. */
float Blot(float X, float Y, int32 Again)
{
    const int32 IX = FMath::FloorToInt32(X), IY = FMath::FloorToInt32(Y), A = (IX % Again + Again) % Again, B = (A + 1) % Again;
    const float FX = FMath::SmoothStep(0.f, 1.f, X - IX), FY = FMath::SmoothStep(0.f, 1.f, Y - IY);
    return FMath::Lerp(FMath::Lerp(Grain(A, IY), Grain(B, IY), FX), FMath::Lerp(Grain(A, IY + 1), Grain(B, IY + 1), FX), FY);
}
}

const FSize& SizeOf(EStyle Style) { return Sizes[FMath::Clamp(int32(Style), 0, int32(Styles) - 1)]; }

void Behind(EStyle Style, FLinearColor& Where, FLinearColor& Pads)
{
    const FCoat& Coat = Paints[Style].Caliper;
    Where = FLinearColor(DiscAt(Style), Sizes[Style].Brake, Reach(Style), 0.f);
    Pads = FLinearColor(Coat.Colour.X, Coat.Colour.Y, Coat.Colour.Z, Coat.Metal);
}

void Ring(const TArray<FColor>& Dots, TArray<FColor>& Into)
{
    constexpr int32 Rows = 4;
    Into.SetNumUninitialized(High * Rows);
    for (int32 Y = 0; Y < High; ++Y)
    {
        uint32 R = 0, G = 0, B = 0, A = 0, Most = 1;
        for (int32 X = 0; X < Wide; ++X) { const FColor& Dot = Dots[Y * Wide + X]; R += Dot.R; G += Dot.G; B += Dot.B; A += Dot.A; Most = FMath::Max<uint32>(Most, Dot.B); }
        // Letters run together to a grey ring, and in a low sun it makes the whole tyre look brown: half of it is enough. A white wall goes all the way round and stays as white as it is.
        const float Ink = float(B) / Wide * (Y < 208 ? FMath::Sqrt(FMath::Min(1.f, float(B) / Wide / Most)) : 1.f);
        const FColor Is(uint8((R + Wide / 2) / Wide), uint8((G + Wide / 2) / Wide), uint8(Ink + .5f), uint8((A + Wide / 2) / Wide));
        for (int32 K = 0; K < Rows; ++K) Into[K * High + Y] = Is;
    }
}

void Wheel(EStyle Style, bool bFine, FShape& Into, bool bLugs)
{
    const FSize& S = Sizes[Style];
    const FFace& Face = Faces[Style];
    const FPaint& Paint = Paints[Style];
    const int32 Sides = bFine ? 64 : 36;
    Rubbers(Style, bFine, bLugs, Into);
    Openings(Style, bFine, Into);

    // The rim from the edge of the face over its lip, and back under the tyre; and behind the face the well one looks into.
    const float Lip = S.Half * .905f, End = Front(Face, Face.To);
    Lathe(Into, { FVector2f(Face.To - .5f, End - .4f), FVector2f(Face.To, End), FVector2f(FMath::Lerp(Face.To, S.Rim, .28f), FMath::Lerp(End, Lip, .22f)), FVector2f(S.Rim - 1.25f, Lip - .9f), FVector2f(S.Rim - 1.05f, Lip - .15f), FVector2f(S.Rim - .6f, Lip + .12f),
        FVector2f(S.Rim - .1f, Lip), FVector2f(S.Rim + .1f, Lip - .5f), FVector2f(S.Rim - .05f, Lip - 1.4f) }, Sides, FVector2f(S.Rim * .7f, 60.f), Dressed(Paint.Lip, Plain));
    const float Well = Face.To - .5f;
    Lathe(Into, { FVector2f(Well, End - .3f), FVector2f(Well - .7f, End - 5.f), FVector2f(Well - 1.6f, -2.f), FVector2f(Well - 1.7f, -S.Half * .62f), FVector2f(Well, -S.Half * .84f), FVector2f(S.Rim, -S.Half * .88f) }, Sides, FVector2f(0.f, 0.f), Dressed(Paint.Barrel, Plain));
    const float Shut = DiscAt(Style) - 5.8f;
    Lathe(Into, { FVector2f(0.f, Shut), FVector2f(Well, Shut) }, Sides / 2, FVector2f(0.f, 60.f), Dressed(Shade, Plain));
    Lathe(Into, { FVector2f(0.f, Shut - .3f), FVector2f(Well, Shut - .3f), FVector2f(Well, Shut - .3f), FVector2f(S.Rim - .4f, -S.Half * .86f) }, Sides / 2, FVector2f(0.f, -60.f), Dressed(Shade, Plain));       // and shut from behind

    // The middle, with its nuts and its cap.
    TArray<FVector2f> Line;
    const int32 Steps = bFine ? 5 : 3;
    for (int32 I = 0; I <= Steps; ++I) { const float R = Face.Cap * .9f + (Face.From - Face.Cap * .9f) * I / Steps; Line.Add(FVector2f(R, Front(Face, R))); }
    Line.Add(FVector2f(Face.From + .5f, Front(Face, Face.From + .5f) - .3f));               // a little way under the spokes, or light shines through the seam
    Lathe(Into, Line, bFine ? 40 : 24, FVector2f(0.f, 60.f), Dressed(Paint.Face, Plain), Face.To);
    for (int32 I = 0; I < Face.Nuts; ++I) Stud(Into, Face.NutAt, Tau * (I + .5f) / Face.Nuts, Front(Face, Face.NutAt) - .1f, Face.NutWide, Face.NutTall, bFine ? 8 : 6, Dressed(Paint.Nut, Spoke));
    // The valve stands between an opening and the lip: rubber, with a cap of metal.
    if (bFine)
    {
        const float At = Style == Alloy ? Tau * (58.5f / 360.f) : Style == CentreLock ? Tau * (50.f / 360.f) : Style == PhoneDial ? Tau * (2.35f / 24.f) : Tau * .5f / Face.Times, R = .5f * (Face.Cells[Face.Num - 1].Out + Face.To) + (Style == Rough ? .1f : 0.f), On = Front(Face, R) - .2f;
        Stud(Into, R, At, On, .42f, 1.1f, 8, Dressed(Rubber, Spoke));
        FCoat Brass = Paint.Nut; Brass.Colour = Brass.Colour * .7f;
        Stud(Into, R, At, On + 1.0f, .30f, 1.2f, 8, Dressed(Brass, Spoke));
    }
    const float Foot = Front(Face, Face.Cap) - .1f, C = Face.Cap, T = Face.CapTall;
    if (Style == Steel)
        Lathe(Into, { FVector2f(C, Foot), FVector2f(C - .1f, Foot + .5f), FVector2f(C - .55f, Foot + .95f), FVector2f(C * .80f, Foot + 1.1f), FVector2f(C * .74f, Foot + 1.35f), FVector2f(C * .68f, Foot + T * .82f), FVector2f(C * .60f, Foot + T * .93f),
            FVector2f(C * .35f, Foot + T * .99f), FVector2f(0.f, Foot + T) }, bFine ? 48 : 28, FVector2f(40.f, 60.f), Dressed(Paint.Cap, Plain));
    else
        Lathe(Into, { FVector2f(C, Foot), FVector2f(C, Foot + T * .78f), FVector2f(C, Foot + T * .78f), FVector2f(C * .93f, Foot + T * .93f), FVector2f(C * .8f, Foot + T), FVector2f(C * .74f, Foot + T), FVector2f(C * .74f, Foot + T), FVector2f(C * .7f, Foot + T * .92f),
            FVector2f(0.f, Foot + T * .95f) }, bFine ? 32 : 20, FVector2f(40.f, 60.f), Dressed(Paint.Cap, Plain), Face.To);

    if (Style == CentreLock || Style == EnduranceTen)
    {
        // A retaining ring and six flats around a dark open bore, concentric with the spindle.
        Lathe(Into, { { C + .38f, Foot - .25f }, { C + .38f, Foot + .55f }, { C, Foot + .64f } },
            bFine ? 36 : 18, FVector2f(8.f, 40.f), Dressed(Paint.Lip, Plain));
        Lathe(Into, { { 3.65f, Foot + .4f }, { 3.65f, Foot + 2.23f }, { 3.40f, Foot + 2.45f },
            { 2.45f, Foot + 2.45f }, { 2.23f, Foot + 2.26f }, { 2.23f, Foot + 1.12f } },
            6, FVector2f(3.f, 50.f), Dressed(Paint.Nut, Plain));
    }
    if (bFine && (Style == SweptFive || Style == PhoneDial || Style == SprintSix || Style == SlottedDisc))
    {
        // Raised crest: polished bezel, dark enamel and a small setting sun.
        Lathe(Into, { { C * .89f, Foot + T * .90f }, { C * .86f, Foot + T + .13f },
            { C * .74f, Foot + T + .15f }, { C * .71f, Foot + T * .90f } },
            32, FVector2f(1.f, 24.f), Dressed(Paint.Lip, Plain));
        Stud(Into, 0.f, 0.f, Foot + T * .91f, C * .33f, .19f, 16, Dressed(Paint.Nut, Plain));
        for (int32 I = 0; I < 8; ++I)
            Stud(Into, C * .52f, Tau * I / 8.f, Foot + T * .9f, C * .079f, .18f, 5, Dressed(Paint.Lip, Plain));
    }
    if (bFine && Style == PhoneDial)
    {
        // Twenty-four fasteners bedded in the step. Leave the valve clear.
        for (int32 I = 0; I < 24; ++I)
            Stud(Into, 19.24f, Tau * (I + .85f) / 24.f, Front(Face, 19.24f) - .13f, .41f, .52f, 6, Dressed(Paint.Nut, Spoke));
    }

    // The same face once more as a picture, a hair before it, for when it turns too fast for the eye.
    const float In = Face.Nuts ? Face.NutAt - Face.NutWide - .5f : Face.From;
    const int32 Bands = bFine ? 8 : 5;
    Sheet(Into, Sides, 0, Bands, Bands + 1, 1.f, [&](int32 C2, int32 R, FPoint& Is)
    {
        const float Far = FMath::Lerp(In, Face.To, float(R) / Bands);
        Is = Dressed(Paint.Face, Smear, 0.f, 1.f);
        Is.P = Turned(Far, Tau * C2 / Sides, Front(Face, Far) + .06f);
        Is.Uv = FVector2f(float(C2) / Sides, FMath::Lerp(FaceFrom, FaceTo, Far / Face.To) / High);
    });

    // The brake disc: where the pads run, its edge, and the hat in the middle.
    if (Style == EnduranceTen && bFine) { SolanoWheel(Into); return; }
    const float Hat = S.Brake * .47f, Out = DiscAt(Style);
    Sheet(Into, Sides, 0, 3, 4, 1.f, [&](int32 C2, int32 R, FPoint& Is)
    {
        static const float At[4] = { 0.f, .16f, .9f, 1.f };
        const float Far = FMath::Lerp(Hat, S.Brake, At[R]);
        Is = Dressed(Iron, Disc, R == 0 ? .1f : R == 3 ? .8f : 1.f, 1.f);
        Is.P = Turned(Far, Tau * C2 / Sides, Out);
        Is.Uv = FVector2f(float(C2) / Sides, FMath::Lerp(DiscFrom, DiscTo, At[R]) / High);
    });
    FPoint Edge = Dressed(Iron, Disc, .7f); Edge.Colour = Root({ { .16f, .13f, .11f }, .6f, .7f });
    Lathe(Into, { FVector2f(S.Brake, Out), FVector2f(S.Brake, Out - 2.2f) }, Sides, FVector2f(90.f, 0.f), Edge);
    FPoint Hub = Dressed(Iron, Plain); Hub.Colour = Root({ { .12f, .10f, .09f }, .5f, .7f });
    Lathe(Into, { FVector2f(Hat, Out), FVector2f(Hat - .3f, Out + 2.6f), FVector2f(Hat - .3f, Out + 2.6f), FVector2f(0.f, Out + 2.8f) }, bFine ? 32 : 18, FVector2f(40.f, 60.f), Hub);
}

void Caliper(EStyle Style, FShape& Into)
{
    const FSize& S = Sizes[Style];
    const FPoint Like = Dressed(Paints[Style].Caliper, Plain);
    if (Style == EnduranceTen) { SolanoCaliper(Into); return; }
    const float Out = DiscAt(Style), Top = Reach(Style), Low = S.Brake - 5.6f, Near = Out + 3.5f, Far = Out - 5.4f;
    // Over the edge of the disc like a hand: its outer cheek, its back, its inner cheek. The cheeks get lower towards the ends.
    const float Line[][2] = { { Low, Near - .5f }, { Low + .5f, Near }, { Top - 1.5f, Near }, { Top - .4f, Near - .5f }, { Top, Near - 1.5f }, { Top, Far + 1.4f }, { Top - 1.f, Far }, { Low, Far } };
    constexpr int32 Cols = 14;
    constexpr float Half = .56f;
    Sheet(Into, Cols, 0, 7, 8, 1.f, [&](int32 C, int32 R, FPoint& Is)
    {
        const float X = FMath::Clamp(-1.f + 2.f * C / Cols, -1.001f, 1.001f), Ends = FMath::SmoothStep(.55f, 1.f, FMath::Abs(X));
        Is = Like;
        Is.P = Turned(R < 2 ? Line[R][0] + 1.9f * Ends : Line[R][0], .5f * Tau + X * Half, Line[R][1] - (R < 5 ? .9f * Ends : 0.f));
    });
    for (const float End : { -1.f, 1.f })                                    // the two ends of it
    {
        const float Angle = .5f * Tau + End * Half;
        const FVector3f N = Turned(1.f, Angle + End * .25f * Tau, 0.f);
        Sheet(Into, 3, 0, 1, 2, 1.f, [&](int32 C, int32 R, FPoint& Is)
        {
            const float Y = FMath::Lerp(Near - .9f, Far, FMath::Clamp(C / 3.f, 0.f, 1.f));
            Is = Like; Is.N = N;
            Is.P = Turned(R ? Top - .5f : Low + 1.9f, Angle, Y);
        });
    }
    if (Style == CentreLock || Style == SweptFive || Style == SprintSix || Style == EnduranceTen)
    {
        // Stepped pressure housings on the fixed cheek. Keep the top of the
        // caps below the inside face of the spokes even at the smallest radius.
        const FPoint Dark = Dressed(Paints[Style].Pocket, Plain);
        const FPoint Bright = Dressed(Paints[Style].Nut, Plain);
        const float Middle = .5f * (Low + Top) - .64f;
        for (int32 I = -1; I <= 1; ++I)
        {
            const float A = .5f * Tau + .303f * I;
            Stud(Into, Middle, A, Near - .38f, 2.27f, .76f, 16, Dark);
            Stud(Into, Middle, A, Near + .08f, 1.92f, .42f, 16, Like);
            Stud(Into, Middle, A, Near + .36f, .50f, .21f, 6, Bright);
        }
        for (const float Side : { -1.f, 1.f })
            Stud(Into, Top - 1.89f, .5f * Tau + .167f * Side, Near - .12f, .51f, .52f, 6, Bright);
        return;
    }
    // The pistons show as two round bosses, and a bolt sits between them.
    for (const float Side : { -1.f, 1.f }) Stud(Into, .5f * (Low + Top) - .2f, .5f * Tau + Side * .26f, Near - .1f, 2.0f, .75f, 16, Like);
    FPoint Bolt = Like; Bolt.Colour = Root({ { .4f, .4f, .4f }, 1.f, .3f });
    Stud(Into, Top - 1.7f, .5f * Tau, Near - .1f, .55f, .7f, 6, Bolt);
}

void Picture(EStyle Style, TArray<FColor>& Dots)
{
    const FSize& S = Sizes[Style];
    const FFace& Face = Faces[Style];
    TArray<float> Tall, Tone, Ink;                      // how high it stands, cm; how bright, 1 as it is; letters, holes, spokes
    Tall.Init(0.f, Wide * High); Tone.Init(1.f, Wide * High); Ink.Init(0.f, Wide * High);
    TArray<float> Along, Down;                          // cm from dot to dot, for each row
    Along.Init(1.f, High); Down.Init(1.f, High);

    // The side of the tyre. What is written on it stands out of it, and reads from the outside with its feet towards the rim.
    static const char* const Names[] = { "TIDEGRIP GT", "MARLOWE", "SALTWIND", "MUDHOOK", "APEX R", "STRADA", "VELOCE", "TIDELINE", "FLARE R", "NEON GT" };
    static const char* const Marks[] = { "P225 60 R15", "P205 75 R15", "155 80 R13", "31 10 R15", "SPORT  R20", "RADIAL  R20", "GT  R17", "LM  R20", "SPORT  R20", "GT  R17" };
    static const float Tallest[] = { 3.1f, 1.7f, 1.6f, 4.2f, 2.25f, 2.05f, 2.22f, 2.08f, 2.13f, 2.06f };                                            // of a letter
    static_assert(UE_ARRAY_COUNT(Names) == UE_ARRAY_COUNT(Sizes) && UE_ARRAY_COUNT(Marks) == UE_ARRAY_COUNT(Sizes)
        && UE_ARRAY_COUNT(Tallest) == UE_ARRAY_COUNT(Sizes) && UE_ARRAY_COUNT(Faces) == UE_ARRAY_COUNT(Sizes)
        && UE_ARRAY_COUNT(Paints) == UE_ARRAY_COUNT(Sizes) && UE_ARRAY_COUNT(Sizes) == int32(Styles));
    // The small print every tyre has: too small to read from a car away, but without it the rubber looks poured.
    static const char* const Small[3] = { "TUBELESS RADIAL  STEEL BELTED", "MAX LOAD 1477 LBS AT 35 PSI", "TREADWEAR 220  TRACTION A" };
    static const float SmallAt[3] = { .16f, .5f, .84f };
    const float SideLong = (S.Tall - S.Rim) * 1.1f, Mid = .5f * (S.Rim + S.Tall), Name = Tallest[Style], Mark = Style == Rough ? 1.7f : 1.15f;
    const float NameLong = Long(Names[Style]) * Name, MarkLong = Long(Marks[Style]) * Mark, Print = Style == Rough ? .78f : .56f, PrintFrom = SideLong * (Style == Steel ? .665f : .205f);
    float PrintLong[3];
    for (int32 K = 0; K < 3; ++K) PrintLong[K] = Long(Small[K]) * Print;
    for (int32 Y = 0; Y < 208; ++Y)
    {
        const float V = FMath::Clamp((Y + .5f - SideFrom) / (SideTo - SideFrom), 0.f, 1.f), Up = V * SideLong, R = FMath::Lerp(S.Rim, S.Tall, V);
        Along[Y] = Tau / Rounds * R / Wide; Down[Y] = SideLong / (SideTo - SideFrom);
        const float Step = Tau / Rounds * Mid / Wide;                                                           // letters keep their width whatever the radius
        const float Ribs = FMath::SmoothStep(.79f, .82f, V) * (1.f - FMath::SmoothStep(.93f, .95f, V));
        const auto Line = [V](float At, float Half) { return 1.f - FMath::SmoothStep(Half * .5f, Half, FMath::Abs(V - At)); };
        const float Rings = .11f * Line(.055f, .03f) + .05f * Line(.135f, .010f) + .05f * Line(.165f, .010f) + .07f * Line(.755f, .014f);
        const float NameFrom = (SideLong * .47f) - .5f * Name, MarkFrom = SideLong * .40f - .5f * Mark;
        const float Shift = .25f * (NameLong - MarkLong) / (Wide * Step), Room = .25f * (Wide * Step - NameLong - MarkLong);
        const float Band = Style == Steel ? FMath::SmoothStep(.235f, .25f, V) * (1.f - FMath::SmoothStep(.345f, .36f, V)) : 0.f;     // a narrow white wall
        // The mould leaves fine rings where nothing is written, and longer bars between the words.
        const auto Zone = [V](float From, float To) { return FMath::SmoothStep(From, From + .012f, V) * (1.f - FMath::SmoothStep(To - .012f, To, V)); };
        const float Fields = FMath::Max(Zone(.082f, .130f), Style == Steel ? Zone(.40f, .60f) : Zone(.675f, .745f)), Groove = Fields * (.5f - .5f * FMath::Cos(Tau * Up / .34f));
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 I = Y * Wide + X;
            const float U = float(X) / Wide;
            float Away = 9.f;
            if (Up > NameFrom - .3f && Up < NameFrom + Name + .3f) Away = FromInk(Names[Style], ((.27f - U) * Wide * Step + .5f * NameLong) / Name, (Up - NameFrom) / Name) * Name;
            if (Up > MarkFrom - .3f && Up < MarkFrom + Mark + .3f) Away = FMath::Min(Away, FromInk(Marks[Style], ((.77f - U) * Wide * Step + .5f * MarkLong) / Mark, (Up - MarkFrom) / Mark) * Mark);
            float Fine = 9.f;
            if (Up > PrintFrom - .1f && Up < PrintFrom + Print + .1f)
                for (int32 K = 0; K < 3; ++K)
                {
                    const float At = ((SmallAt[K] - U) * Wide * Step + .5f * PrintLong[K]) / Print;
                    if (At > -.2f && At < PrintLong[K] / Print + .2f) Fine = FMath::Min(Fine, FromInk(Small[K], At, (Up - PrintFrom) / Print) * Print);
                }
            float Space = 9.f;
            if (Style != Steel)
            {
                const float A = U - .52f - Shift, B0 = U - .02f + Shift, B = B0 - FMath::FloorToFloat(B0 + .5f);           // from the middles of the two places between the words
                Space = FromBars(Style, (FMath::Abs(A) < FMath::Abs(B) ? A : -B) * Wide * Step, Up, SideLong, Room);
            }
            const float Letter = 1.f - FMath::SmoothStep(-.05f, .05f, Away), Teeth = X % 16 < 8 ? 1.f : 0.f, Script = 1.f - FMath::SmoothStep(-.03f, .035f, Fine), Bar = 1.f - FMath::SmoothStep(-.03f, .03f, Space);
            const float Near = FMath::Min(FMath::Min(Away, Fine), Space), Foot = FMath::SmoothStep(0.f, .03f, Near) * (1.f - FMath::SmoothStep(.05f, .17f, Near));      // dirt lies along what stands out
            const float Cloud = Blot(U * 24.f, V * 3.f, 24) * .5f + Blot(U * 160.f, V * 3.f, 160) * .5f;                       // and runs down in streaks
            Tall[I] = Rings + .11f * Letter + .06f * Script + .07f * Bar - .03f * Groove + .05f * Ribs * Teeth + .05f * Band + .010f * Grain(X, Y);
            Tone[I] = (.84f + .30f * Cloud) * (1.f + .35f * Letter + .5f * Script + .28f * Bar - .62f * Foot - .42f * Groove + Ribs * (.4f * Teeth - .2f)) * (1.f + .35f * FMath::SmoothStep(.7f, 1.f, V) * Cloud) * (.6f + .4f * FMath::SmoothStep(0.f, .07f, V)) * (1.f + 2.2f * Rings);
            // A rubbed stripe at the shoulder. A kerb flattens the ribs
            // in a short arc and leaves pale grit only on the high spots.
            const float Scrape = FMath::SmoothStep(.54f, .88f, Blot(U * 7.f, 2.f + float(Style), 7))
                * Zone(.76f, .94f) * (.2f + .8f * Grain(X / 4, Y));
            Tall[I] -= .041f * Scrape * Teeth;
            Tone[I] += .62f * Scrape;
            const bool bName = U < .54f;
            // On the low-profile tyres just the raised casting catches wax.
            // The old white race lettering stays on the rest of the fleet.
            const float NameStrength = Style == PhoneDial ? .132f : Style == CentreLock ? .16f : Style == SweptFive ? .097f
                : Style == EnduranceTen ? .35f : Style == SprintSix ? .17f : Style == SlottedDisc ? .113f : 1.f;
            const float Raised = bName ? Letter * FMath::SmoothStep(-.02f, .1f, -Away + .06f) : 0.f;
            Ink[I] = Style == Steel || Style == Cover ? Band * (.8f + .2f * Cloud) : Raised * (.78f + .22f * Cloud) * NameStrength;
        }
    }

    // The tread: ribs cut by fine slots, or staggered lugs.
    const float Broad = 2.f * S.Half * Dome * 1.04f;
    for (int32 Y = 208; Y < 352; ++Y)
    {
        const float V = FMath::Clamp((Y + .5f - TreadFrom) / (TreadTo - TreadFrom), 0.f, 1.f), At = (V - .5f) * Broad, Off = FMath::Abs(At) / (.5f * Broad);
        Along[Y] = Tau / Rounds * S.Tall / Wide; Down[Y] = Broad / (TreadTo - TreadFrom);
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 I = Y * Wide + X;
            const float U = float(X) / Wide;
            float Stands;
            if (Style == Rough)
            {
                const float Side = Lug(U / Rounds, At > 0.f ? -1.f : 1.f), Zig = U * Lugs / Rounds * 2.f + .35f * FMath::Sin(At * .55f), F = Zig - FMath::FloorToFloat(Zig);
                const float Middle = FMath::SmoothStep(.08f, .16f, F) * (1.f - FMath::SmoothStep(.84f, .92f, F)) * FMath::SmoothStep(.02f, .07f, FMath::Abs(Off - .24f));
                Stands = Off > .52f ? Side * FMath::SmoothStep(.52f, .56f, Off) : Middle * (1.f - FMath::SmoothStep(.48f, .52f, Off));
            }
            else
            {
                Stands = FMath::SmoothStep(.026f, .05f, FMath::Abs(Off - .27f)) * FMath::SmoothStep(.026f, .05f, FMath::Abs(Off - .62f));
                const float Slant = Off < .27f ? .9f : Off < .62f ? -.7f : .25f, Slots = Off < .62f ? 40.f : 32.f, F0 = U * Slots + At * Slant * .22f + (At > 0.f ? .37f : 0.f), F = F0 - FMath::FloorToFloat(F0);
                const float Cut = Off < .62f ? .055f : .10f;
                Stands *= FMath::Lerp(1.f, FMath::SmoothStep(Cut, Cut + .05f, FMath::Min(F, 1.f - F)), Off < .27f && FMath::Abs(At) < .35f ? 0.f : 1.f);
            }
            const float Cloud = Blot(U * 40.f, V * 6.f, 40);
            Tall[I] = .16f * Stands + .02f * Grain(X / 2, Y);
            Tone[I] = FMath::Lerp(.35f, 1.35f + .45f * Cloud, Stands);              // the road has worn it grey, and dirt lies in the grooves
        }
    }

    // The face of the rim: where there is a spoke, and how its edges and its nuts stand out.
    for (int32 Y = 352; Y < 448; ++Y)
    {
        const float R = FMath::Max(.3f, FMath::Clamp((Y + .5f - FaceFrom) / (FaceTo - FaceFrom), 0.f, 1.f) * Face.To);
        Along[Y] = Tau * R / Wide; Down[Y] = Face.To / (FaceTo - FaceFrom);
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 I = Y * Wide + X;
            float Angle = 360.f * X / Wide - FMath::RadiansToDegrees(Sweep(Style, R)), Drop = 0.f, Is = 1.f, Nut = 0.f, Shut = 9.f, NutFar = 9.f;         // nearer to the middle than the openings it is all metal
            if (Angle < 0.f) Angle += 360.f;
            Angle = FMath::Fmod(Angle, 360.f / Face.Times);
            for (int32 K = 0; K < Face.Num; ++K)
            {
                const FCell& Cell = Face.Cells[K];
                if (Angle > Cell.Degrees && K + 1 < Face.Num) { Angle -= Cell.Degrees; continue; }
                const float Du = FMath::DegreesToRadians(Angle - .5f * Cell.Degrees) / Gap(Cell, R), Dv = (R - .5f * (Cell.In + Cell.Out)) / (.5f * (Cell.Out - Cell.In));
                const float Far = FMath::Pow(FMath::Pow(FMath::Abs(Du), Cell.Power) + FMath::Pow(FMath::Abs(Dv), Cell.Power), 1.f / Cell.Power);
                const float Edge = (Far - 1.f) * FMath::Min(Gap(Cell, R) * R, .5f * (Cell.Out - Cell.In));          // cm from the opening, near enough
                Is *= FMath::SmoothStep(-.06f, .06f, Edge);
                if (R > Face.From - 2.f) Shut = Edge;
                if (R > Face.From - .4f) Drop = Falls(Face.Bevel, FMath::Clamp(1.f - Edge / EdgeWide, 0.f, .97f));
                break;
            }
            if (Face.Nuts)
            {
                const float Step = Tau / Face.Nuts, Turn = Tau * X / Wide, A = Turn - (FMath::FloorToFloat(Turn / Step) + .5f) * Step;
                const float Far = FMath::Sqrt(FMath::Square(R - Face.NutAt) + FMath::Square(A * R)) / Face.NutWide;
                Nut = 1.f - FMath::SmoothStep(.94f, 1.02f, Far); NutFar = Far;
                Drop -= .5f * FMath::Max(0.f, 1.f - Far * Far * 1.6f);           // a little smaller than the real one, or it shows round its foot
            }
            // Turned on a lathe, so there are rings in it. The dust of the brakes lies round the nuts, in the corners and on the edges of the openings.
            const float Cloud = Blot(X * 18.f / Wide, R * .55f, 18) * .6f + Blot(X * 90.f / Wide, R * 1.7f, 90) * .4f, Cuts = .94f + .12f * Grain(5, Y);
            float Clean = 1.f - .30f * FMath::Exp(-FMath::Max(Shut, 0.f) / .55f) - .30f * Cloud * (1.f - FMath::SmoothStep(Face.To * .3f, Face.To * .95f, R));
            if (Face.Nuts) Clean *= .62f + .38f * FMath::SmoothStep(1.f, 1.8f, NutFar);
            Tall[I] = -Drop; Tone[I] = FMath::Lerp(Cuts * Clean, .8f, Nut); Ink[I] = FMath::Max(Is, Nut);
            // Interrupted scores on the outer turned edge, polished metal
            // on the light side of the cut, dark inside. Leave hub and nuts alone.
            if (R > Face.To - .83f && Style != Steel)
            {
                const float Nick = FMath::SmoothStep(.61f, .83f, Blot(11.f * X / Wide, 3.f + float(Style), 11))
                    * Grain(X / 6, Y / 2) * FMath::SmoothStep(Face.To - .83f, Face.To - .2f, R);
                Tall[I] -= .035f * Nick;
                Tone[I] *= 1.f + .48f * Nick;
            }
            if (Style != Steel && R < Face.Cap * .72f)
            {
                // A sun with twelve rays stands on the cap.
                const float Ray = FMath::Abs(FMath::Fmod(float(X) * 12.f / Wide, 1.f) - .5f) * 2.f, Q = R / (Face.Cap * .72f);
                const float Rays = FMath::SmoothStep(.35f, .55f, Ray) * FMath::SmoothStep(.40f, .46f, Q) * (1.f - FMath::SmoothStep(.70f, .76f, Q)), Sun = FMath::Max(1.f - FMath::SmoothStep(.30f, .36f, Q), FMath::Max(Rays, FMath::SmoothStep(.84f, .9f, Q)));
                Tall[I] = .06f * Sun; Tone[I] = FMath::Lerp(.62f, 1.75f, Sun);
            }
        }
    }

    // The brake disc: fine rings where the pads run, and rows of small holes.
    for (int32 Y = 448; Y < 504; ++Y)
    {
        const float V = FMath::Clamp((Y + .5f - DiscFrom) / (DiscTo - DiscFrom), 0.f, 1.f), R = FMath::Lerp(S.Brake * .47f, S.Brake, V);
        Along[Y] = Tau * R / Wide; Down[Y] = S.Brake * .53f / (DiscTo - DiscFrom);
        const float Track = FMath::SmoothStep(.12f, .18f, V) * (1.f - FMath::SmoothStep(.95f, .99f, V)), Ring = Grain(7, Y);
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 I = Y * Wide + X;
            float Hole = 0.f;
            constexpr int32 Rows = 18;
            for (int32 K = 0; K < 3; ++K)
            {
                const float At = FMath::Lerp(.3f, .84f, K / 2.f), Step = Tau / Rows, Turn = Tau * X / Wide + .11f * K + .5f * Step * (K & 1), A = Turn - (FMath::FloorToFloat(Turn / Step) + .5f) * Step;
                Hole = FMath::Max(Hole, 1.f - FMath::SmoothStep(.34f, .44f, FMath::Sqrt(FMath::Square((V - At) * S.Brake * .53f) + FMath::Square(A * R))));
            }
            Tall[I] = .012f * Ring * Track - .08f * Hole;
            Tone[I] = FMath::Lerp(.38f + .15f * Blot(X * 32.f / Wide, V * 6.f, 32), .92f + .2f * Ring, Track);
            Ink[I] = Hole;
        }
    }

    Dots.SetNumUninitialized(Wide * High);
    const auto Band = [](int32 Y) { return Y < 208 ? 0 : Y < 352 ? 1 : Y < 448 ? 2 : Y < 504 ? 3 : 4; };
    for (int32 Y = 0; Y < High; ++Y)
        for (int32 X = 0; X < Wide; ++X)
        {
            const int32 I = Y * Wide + X, A = Y > 0 && Band(Y - 1) == Band(Y) ? I - Wide : I, B = Y + 1 < High && Band(Y + 1) == Band(Y) ? I + Wide : I;
            const float Dx = (Tall[Y * Wide + (X + 1) % Wide] - Tall[Y * Wide + (X + Wide - 1) % Wide]) / (2.f * Along[Y]), Dy = A == B ? 0.f : (Tall[B] - Tall[A]) / ((B - A) / Wide * Down[Y]);
            const float Much = 1.f / FMath::Sqrt(1.f + Dx * Dx + Dy * Dy);
            Dots[I] = FColor(uint8(FMath::Clamp(128.f - 127.f * Dx * Much + .5f, 0.f, 255.f)), uint8(FMath::Clamp(128.f - 127.f * Dy * Much + .5f, 0.f, 255.f)), Byte(Ink[I]), Byte(.5f * Tone[I]));
        }
}
}
