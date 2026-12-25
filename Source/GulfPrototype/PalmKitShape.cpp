#include "PalmKitShape.h"

namespace PalmKitShape
{
namespace
{
constexpr float KitPi = 3.14159265f, KitTurn = 6.2831853f;

// Where the clothes of each figure are, in millimetres, measured from outside. Head: half its width and length above the brows with the hair, and how far forward its middle is.
// Left, Right: two places on the chest, and which way they look in hundredths. Arm: the outside of the upper arm, and which way the arm goes.
// Back, Front: how deep the cloth lies in three rows across, from below. Waist: at which height, and how far out all the way round, from the left side over the front.
struct FKitRow
{
    const TCHAR* Who;
    int16 Head[3], Left[3], LeftOut[3], Right[3], RightOut[3], Arm[3], ArmDown[3];
    int16 Back[24], Front[24];
    int16 WaistAt, Waist[24];
};
const FKitRow KitRows[] =
{
    { TEXT("M23"), { 84, 99, 18 }, { 84, 144, 1330 }, { 28, 96, 0 }, { -84, 140, 1335 }, { -23, 97, 4 }, { 327, -21, 1335 }, { 45, 14, -88 },
      { 96, 112, 116, 115, 114, 113, 111, 96, 111, 120, 122, 121, 121, 121, 120, 110, 124, 129, 127, 125, 125, 126, 126, 121 },
      { 99, 133, 150, 152, 153, 146, 125, 89, 102, 135, 149, 150, 150, 148, 128, 92, 113, 136, 145, 146, 147, 146, 135, 105 },
      1000, { 199, 202, 203, 187, 175, 166, 164, 166, 175, 185, 198, 199, 194, 189, 181, 172, 164, 157, 154, 156, 162, 170, 179, 188 } },
    { TEXT("M05"), { 88, 103, 9 }, { 84, 144, 1330 }, { 28, 96, 0 }, { -84, 140, 1335 }, { -23, 97, 4 }, { 327, -21, 1335 }, { 45, 14, -88 },
      { 96, 112, 116, 115, 114, 113, 111, 96, 111, 120, 122, 121, 121, 121, 120, 110, 124, 129, 127, 125, 125, 126, 126, 121 },
      { 99, 133, 150, 152, 153, 146, 125, 89, 102, 135, 149, 150, 150, 148, 128, 92, 113, 136, 145, 146, 147, 146, 135, 105 },
      1000, { 199, 202, 203, 187, 175, 166, 164, 166, 175, 185, 198, 199, 194, 189, 181, 172, 164, 157, 154, 156, 162, 170, 179, 188 } },
    { TEXT("M17"), { 91, 104, 13 }, { 84, 135, 1330 }, { 26, 97, -4 }, { -84, 139, 1335 }, { -20, 98, -1 }, { 266, -43, 1449 }, { 41, 15, -90 },
      { 100, 116, 121, 121, 122, 123, 118, 104, 121, 130, 128, 128, 128, 130, 132, 128, 131, 137, 135, 134, 135, 136, 137, 134 },
      { 103, 132, 144, 148, 147, 144, 124, 91, 100, 130, 142, 144, 144, 140, 123, 95, 110, 133, 141, 143, 142, 139, 129, 105 },
      1000, { 192, 199, 195, 181, 169, 161, 159, 162, 171, 182, 193, 194, 194, 190, 184, 175, 163, 154, 152, 154, 162, 170, 179, 185 } },
    { TEXT("M18"), { 84, 99, 18 }, { 84, 135, 1330 }, { 26, 97, -4 }, { -84, 139, 1335 }, { -20, 98, -1 }, { 266, -43, 1449 }, { 41, 15, -90 },
      { 100, 116, 121, 121, 122, 123, 118, 104, 121, 130, 128, 128, 128, 130, 132, 128, 131, 137, 135, 134, 135, 136, 137, 134 },
      { 103, 132, 144, 148, 147, 144, 124, 91, 100, 130, 142, 144, 144, 140, 123, 95, 110, 133, 141, 143, 142, 139, 129, 105 },
      1000, { 192, 199, 195, 181, 169, 161, 159, 162, 171, 182, 193, 194, 194, 190, 184, 175, 163, 154, 152, 154, 162, 170, 179, 185 } },
    { TEXT("M03"), { 84, 99, 18 }, { 84, 133, 1330 }, { 11, 99, -1 }, { -84, 136, 1335 }, { -17, 99, -2 }, { 256, -42, 1449 }, { 43, 15, -89 },
      { 97, 108, 119, 124, 118, 111, 103, 93, 113, 118, 122, 124, 123, 122, 118, 114, 122, 125, 124, 124, 124, 124, 125, 124 },
      { 73, 114, 131, 136, 137, 139, 126, 84, 73, 117, 136, 135, 135, 135, 128, 92, 95, 128, 138, 136, 135, 134, 129, 101 },
      1000, { 167, 175, 170, 160, 150, 145, 142, 144, 149, 158, 170, 172, 165, 159, 153, 149, 144, 139, 137, 139, 144, 150, 155, 161 } },
    { TEXT("F09"), { 93, 128, -2 }, { 84, 140, 1330 }, { 41, 91, -8 }, { -84, 142, 1335 }, { -42, 90, 11 }, { 324, -18, 1298 }, { 58, 27, -77 },
      { 61, 88, 93, 91, 90, 89, 86, 61, 79, 98, 102, 101, 101, 100, 98, 77, 97, 109, 109, 109, 109, 109, 107, 93 },
      { 67, 123, 146, 148, 148, 141, 108, 50, 72, 127, 147, 151, 151, 145, 112, 50, 76, 129, 149, 153, 152, 150, 126, 64 },
      1050, { 187, 185, 181, 168, 156, 148, 146, 149, 158, 168, 178, 182, 181, 181, 181, 174, 164, 156, 155, 158, 168, 180, 188, 188 } },
    { TEXT("F02"), { 83, 98, 7 }, { 84, 147, 1330 }, { 41, 90, 15 }, { -84, 145, 1335 }, { -32, 94, 15 }, { 259, -39, 1363 }, { 54, 22, -81 },
      { 50, 86, 94, 97, 96, 95, 81, 22, 70, 97, 105, 106, 106, 106, 96, 61, 82, 103, 112, 112, 112, 112, 104, 84 },
      { 27, 124, 135, 145, 146, 146, 107, 32, 28, 124, 142, 149, 150, 152, 130, -8, 39, 136, 149, 151, 151, 151, 136, 20 },
      1050, { 162, 165, 162, 150, 139, 131, 130, 133, 142, 155, 164, 163, 161, 158, 155, 150, 146, 141, 137, 141, 146, 151, 154, 158 } },
    { TEXT("F07"), { 85, 98, 7 }, { 84, 147, 1330 }, { 41, 90, 15 }, { -84, 145, 1335 }, { -32, 94, 15 }, { 259, -39, 1363 }, { 54, 22, -81 },
      { 50, 86, 94, 97, 96, 95, 81, 22, 70, 97, 105, 106, 106, 106, 96, 61, 82, 103, 112, 112, 112, 112, 104, 84 },
      { 27, 124, 135, 145, 146, 146, 107, 32, 28, 124, 142, 149, 150, 152, 130, -8, 39, 136, 149, 151, 151, 151, 136, 20 },
      1050, { 161, 157, 150, 143, 133, 125, 122, 124, 131, 141, 153, 161, 163, 164, 156, 148, 141, 137, 132, 136, 140, 146, 153, 161 } },
    { TEXT("F01"), { 92, 107, 10 }, { 84, 147, 1330 }, { 41, 90, 15 }, { -84, 145, 1335 }, { -32, 94, 15 }, { 259, -39, 1363 }, { 54, 22, -81 },
      { 50, 86, 94, 97, 96, 95, 81, 22, 70, 97, 105, 106, 106, 106, 96, 61, 82, 103, 112, 112, 112, 112, 104, 84 },
      { 27, 124, 135, 145, 146, 146, 107, 32, 28, 124, 142, 149, 150, 152, 130, -8, 39, 136, 149, 151, 151, 151, 136, 20 },
      1050, { 172, 170, 157, 143, 132, 124, 122, 128, 137, 150, 162, 171, 168, 164, 161, 159, 154, 147, 144, 146, 152, 158, 162, 166 } },
    { TEXT("M24"), { 84, 99, 18 }, { 84, 166, 1330 }, { 22, 92, 32 }, { -84, 156, 1335 }, { -5, 97, 22 }, { 322, -27, 1325 }, { 49, 24, -84 },
      { 124, 138, 148, 152, 151, 150, 144, 132, 136, 144, 148, 149, 151, 152, 151, 146, 148, 149, 150, 150, 151, 151, 150, 149 },
      { 142, 163, 170, 173, 175, 175, 169, 154, 151, 161, 163, 165, 167, 167, 168, 159, 149, 165, 163, 162, 163, 167, 171, 158 },
      990, { 225, 221, 215, 203, 194, 186, 187, 189, 200, 212, 222, 223, 222, 218, 215, 206, 194, 183, 180, 181, 189, 199, 210, 217 } },
    { TEXT("M22"), { 97, 127, 34 }, { 84, 166, 1330 }, { 22, 92, 32 }, { -84, 156, 1335 }, { -5, 97, 22 }, { 327, -21, 1335 }, { 45, 14, -88 },
      { 124, 138, 148, 152, 151, 150, 144, 132, 136, 144, 148, 149, 151, 152, 151, 146, 148, 149, 150, 150, 151, 151, 150, 149 },
      { 142, 163, 170, 173, 175, 175, 169, 154, 151, 161, 163, 165, 167, 167, 168, 159, 149, 165, 163, 162, 163, 167, 171, 158 },
      990, { 225, 221, 215, 203, 194, 186, 187, 189, 200, 212, 222, 223, 222, 218, 215, 206, 194, 183, 180, 181, 189, 199, 210, 217 } },
    { TEXT("F08"), { 83, 104, 11 }, { 84, 160, 1330 }, { 17, 97, 16 }, { -84, 161, 1335 }, { -22, 97, 5 }, { 311, -18, 1286 }, { 54, 22, -81 },
      { 100, 115, 126, 131, 131, 128, 118, 97, 97, 116, 123, 127, 127, 126, 119, 98, 116, 131, 140, 142, 142, 142, 135, 124 },
      { 153, 169, 170, 171, 173, 175, 170, 153, 130, 159, 163, 165, 165, 166, 162, 132, 137, 159, 164, 164, 163, 163, 160, 137 },
      990, { 174, 176, 162, 148, 137, 129, 125, 129, 139, 153, 169, 186, 178, 173, 168, 161, 155, 152, 150, 152, 155, 159, 165, 173 } },
    { TEXT("F12"), { 90, 100, 4 }, { 84, 156, 1330 }, { 28, 95, 13 }, { -84, 151, 1335 }, { -33, 94, 8 }, { 311, -18, 1286 }, { 54, 22, -81 },
      { 73, 129, 126, 125, 125, 115, 100, 85, 84, 134, 131, 129, 128, 121, 110, 77, 104, 130, 129, 128, 128, 125, 123, 117 },
      { 104, 131, 152, 158, 159, 154, 142, 68, 110, 137, 152, 159, 160, 156, 145, 92, 109, 140, 155, 162, 163, 159, 148, 105 },
      990, { 181, 180, 165, 145, 128, 119, 115, 120, 130, 146, 165, 180, 177, 171, 167, 164, 160, 151, 148, 151, 158, 164, 168, 173 } },
};

FVector3f KitVector(const int16* From, float Unit) { return FVector3f(From[0], From[1], From[2]) * Unit; }

// The picture has a row for each word, a corner for the shields and one for plain colours.
struct FKitRect { float U0, V0, U1, V1; };
constexpr FKitRect KitPolice{ 0.f, 0.f, 1.f, .25f }, KitSwat{ 0.f, .25f, .625f, .5f }, KitName[2] = { { .625f, .25f, 1.f, .375f }, { .625f, .375f, 1.f, .5f } };
constexpr FKitRect KitShield{ 0.f, .5f, .3125f, .875f }, KitPatch{ .3125f, .5f, .625f, .875f };
enum EKitColour { KitNavy, KitPatent, KitLeather, KitPolymer, KitGold, KitSilver, KitGun, KitGlass, KitBlack, KitSwatNavy, KitRubber, KitWhite };
const uint8 KitColours[][3] = { { 22,29,50 }, { 13,13,15 }, { 24,22,21 }, { 34,35,38 }, { 226,184,92 }, { 205,207,212 }, { 86,88,94 }, { 52,60,72 }, { 20,20,22 }, { 23,28,42 }, { 28,28,30 }, { 226,226,222 } };
FVector2f KitPlain(EKitColour Colour) { return FVector2f((320.f + 48.f * (int32(Colour) % 4) + 24.f) / PictureSize, (256.f + 48.f * (int32(Colour) / 4) + 24.f) / PictureSize); }
FVector2f KitAt(const FKitRect& Rect, float U, float V) { return FVector2f(FMath::Lerp(Rect.U0, Rect.U1, U), FMath::Lerp(Rect.V0, Rect.V1, V)); }

/** A sheet of cloth or metal: Place says where each spot of it is. Heart is on its inner side. */
template <typename FPlace, typename FColour>
void KitSheet(FShape& Into, int32 Across, int32 Down, EPaint Paint, const FVector3f& Heart, FPlace Place, FColour Colour)
{
    const int32 First = Into.Points.Num();
    float Outward = 0.f;
    for (int32 J = 0; J <= Down; ++J)
        for (int32 I = 0; I <= Across; ++I)
        {
            const float U = float(I) / Across, V = float(J) / Down, Du = .2f / Across, Dv = .2f / Down;
            FPoint Point;
            Point.P = Place(U, V);
            Point.N = FVector3f::CrossProduct(Place(U + Du, V) - Place(U - Du, V), Place(U, FMath::Min(V + Dv, 1.f)) - Place(U, FMath::Max(V - Dv, 0.f))).GetSafeNormal();
            Point.Uv = Colour(U, V);
            Outward += FVector3f::DotProduct(Point.N, Point.P - Heart);
            Into.Points.Add(Point);
        }
    for (int32 I = First; I < Into.Points.Num(); ++I)
    {
        FPoint& Point = Into.Points[I];
        if (Outward < 0.f) Point.N = Point.N * -1.f;
        if (Point.N.SizeSquared() < .5f) Point.N = (Point.P - Heart).GetSafeNormal();       // the tip, where all comes together
    }
    for (int32 J = 0; J < Down; ++J)
        for (int32 I = 0; I < Across; ++I)
        {
            const int32 A = First + J * (Across + 1) + I, Four[4] = { A, A + 1, A + Across + 1, A + Across + 2 };
            const int32 Two[2][3] = { { Four[0], Four[1], Four[2] }, { Four[1], Four[3], Four[2] } };
            for (const int32 (&Tri)[3] : Two)
            {
                const FPoint &X = Into.Points[Tri[0]], &Y = Into.Points[Tri[1]], &Z = Into.Points[Tri[2]];
                const FVector3f Face = FVector3f::CrossProduct(Z.P - X.P, Y.P - X.P);
                if (Face.SizeSquared() < 1.e-8f) continue;
                const bool bTurn = FVector3f::DotProduct(Face, X.N + Y.N + Z.N) < 0.f;
                Into.Corners.Add(Tri[0]);
                Into.Corners.Add(bTurn ? Tri[2] : Tri[1]);
                Into.Corners.Add(bTurn ? Tri[1] : Tri[2]);
                Into.Paint.Add(uint8(Paint));
            }
        }
}

/** Which way things lie at a place: out of the body, up, and to the right of who looks at it. */
struct FKitFrame
{
    FVector3f At, Out, Up, Right;
    FKitFrame(const FVector3f& InAt, const FVector3f& InOut, const FVector3f& InUp) : At(InAt), Out(InOut.GetSafeNormal())
    {
        Up = (InUp - Out * FVector3f::DotProduct(InUp, Out)).GetSafeNormal();
        Right = FVector3f::CrossProduct(Out, Up);
    }
    FVector3f Point(float R, float O, float U) const { return At + Right * R + Out * O + Up * U; }
    /** Leant over to the right by so many degrees. */
    FKitFrame Lean(float Degrees) const { const float A = Degrees * KitPi / 180.f; return FKitFrame(At, Out, Up * FMath::Cos(A) + Right * FMath::Sin(A)); }
};

/** A box with round edges. Middle and Half go right, out and up. */
void KitBox(FShape& Into, const FKitFrame& F, const FVector3f& Middle, const FVector3f& Half, float Round, EPaint Paint, EKitColour Colour)
{
    // Round it goes through each corner twice: once for the side before and once for the one after.
    static const float Way[12] = { 0.f, 45.f, 90.f, 90.f, 135.f, 180.f, 180.f, 225.f, 270.f, 270.f, 315.f, 360.f }, Rise[6] = { -90.f, -45.f, 0.f, 0.f, 45.f, 90.f };
    const int32 First = Into.Points.Num();
    const FVector2f Uv = KitPlain(Colour);
    const FVector3f Core(FMath::Max(Half.X - Round, 0.f), FMath::Max(Half.Y - Round, 0.f), FMath::Max(Half.Z - Round, 0.f));
    for (int32 J = 0; J < 6; ++J)
        for (int32 I = 0; I <= 12; ++I)
        {
            const float A = Way[I % 12] * KitPi / 180.f, B = Rise[J] * KitPi / 180.f;
            const int32 Quarter = (I % 12) / 3;
            const FVector3f N(FMath::Cos(B) * FMath::Cos(A), FMath::Cos(B) * FMath::Sin(A), FMath::Sin(B));
            const FVector3f P(Middle.X + (Quarter == 0 || Quarter == 3 ? Core.X : -Core.X) + N.X * Round, Middle.Y + (Quarter < 2 ? Core.Y : -Core.Y) + N.Y * Round, Middle.Z + (J < 3 ? -Core.Z : Core.Z) + N.Z * Round);
            Into.Points.Add({ F.Point(P.X, P.Y, P.Z), F.Right * N.X + F.Out * N.Y + F.Up * N.Z, Uv });
        }
    for (int32 End = 0; End < 2; ++End)         // the lid and the bottom
    {
        const int32 Row = First + (End ? 5 * 13 : 0), C[4] = { Row, Row + 3, Row + 6, Row + 9 };
        const int32 Two[2][3] = { { C[0], C[1], C[2] }, { C[0], C[2], C[3] } };
        for (const int32 (&Tri)[3] : Two) { Into.Corners.Add(Tri[0]); Into.Corners.Add(Tri[End ? 2 : 1]); Into.Corners.Add(Tri[End ? 1 : 2]); Into.Paint.Add(uint8(Paint)); }
    }
    for (int32 J = 0; J < 5; ++J)
        for (int32 I = 0; I < 12; ++I)
        {
            const int32 A = First + J * 13 + I;
            const int32 Two[2][3] = { { A, A + 1, A + 13 }, { A + 1, A + 14, A + 13 } };
            for (const int32 (&Tri)[3] : Two)
            {
                const FPoint &X = Into.Points[Tri[0]], &Y = Into.Points[Tri[1]], &Z = Into.Points[Tri[2]];
                const FVector3f Face = FVector3f::CrossProduct(Z.P - X.P, Y.P - X.P);
                if (Face.SizeSquared() < 1.e-8f) continue;
                const bool bTurn = FVector3f::DotProduct(Face, X.N + Y.N + Z.N) < 0.f;
                Into.Corners.Add(Tri[0]); Into.Corners.Add(bTurn ? Tri[2] : Tri[1]); Into.Corners.Add(bTurn ? Tri[1] : Tri[2]);
                Into.Paint.Add(uint8(Paint));
            }
        }
}

/** Half the width of a shield at this height, 0 above and 1 at its tip. */
float KitShieldWide(float V)
{
    if (V < .10f) return .88f + 1.2f * V;
    if (V < .46f) return 1.f;
    const float T = FMath::Min((V - .46f) / .54f, 1.f);
    return FMath::Pow(1.f - FMath::Pow(T, 2.1f), .75f);
}

void KitBadge(FShape& Into, const FKitFrame& F, float Wide, float High, float Dome)
{
    KitSheet(Into, 8, 12, Metal, F.Point(0.f, -10.f, 0.f), [&](float U, float V)
    {
        const float X = 2.f * U - 1.f, Half = KitShieldWide(V);
        return F.Point(X * Half * Wide * .5f, Dome * (1.f - X * X * X * X) * FMath::Pow(FMath::Max(4.f * V * (1.f - V), 0.f), .35f), (.5f - V) * High);
    }, [&](float U, float V) { return KitAt(KitShield, .5f + (U - .5f) * KitShieldWide(V), V); });
    // Its edge, along the top, down the right and up the left: a plate and not a sticker.
    KitSheet(Into, 34, 1, Metal, F.Point(0.f, -.2f, 0.f), [&](float U, float V)
    {
        const float T = U - FMath::FloorToFloat(U), Low = T < .18f ? 0.f : T < .59f ? (T - .18f) / .41f : (1.f - T) / .41f;
        const float X = T < .18f ? FMath::Lerp(-.88f, .88f, T / .18f) : KitShieldWide(Low) * (T < .59f ? 1.f : -1.f);
        return F.Point(X * Wide * .5f, -(.35f + .45f * Low) * V, (.5f - Low) * High);
    }, [](float, float) { return KitPlain(KitGold); });
}

/** A row of numbers all round, read between them. */
float KitRound(const int16* Row, int32 Num, float Turn)
{
    const float X = (Turn - FMath::FloorToFloat(Turn)) * Num;
    const int32 I = int32(X);
    return FMath::Lerp(float(Row[I % Num]), float(Row[(I + 1) % Num]), X - I) * .1f;
}

/** How deep the cloth lies there: X from -14 to 14, V from the lower of the three rows to the upper. Between the places that were measured it is as round as the back is: a straight line would run under the cloth where that turns to the side. */
float KitDeep(const int16* Rows, float X, float V)
{
    const float A = FMath::Clamp((X + 14.f) / 4.f, 0.f, 6.999f), B = FMath::Clamp(V * 2.f, 0.f, 1.999f);
    const int32 I = int32(A), J = int32(B);
    const float T = A - I;
    const auto Along = [&](int32 Row)
    {
        const auto At = [&](int32 Column) { return Rows[Row * 8 + Column] * .1f; };
        const float P1 = At(I), P2 = At(I + 1), P0 = I > 0 ? At(I - 1) : 3.f * (P1 - P2) + At(I + 2), P3 = I < 6 ? At(I + 2) : 3.f * (P2 - P1) + At(I - 1);
        return P1 + .5f * T * (P2 - P0 + T * (2.f * P0 - 5.f * P1 + 4.f * P2 - P3 + T * (3.f * (P1 - P2) + P3 - P0)));
    };
    return FMath::Lerp(Along(J), Along(J + 1), B - J);
}

/** A word on the cloth of the back or the front. */
void KitWord(FShape& Into, EPaint Paint, const int16* Rows, bool bBack, const FKitRect& Rect, float Wide, float From, float To, float Low, float Lift)
{
    const float Side = bBack ? -1.f : 1.f;
    KitSheet(Into, 14, 4, Paint, FVector3f(0.f, 0.f, From), [&](float U, float V)
    {
        // Its ends stand off a little more: when he runs, the blades of his shoulders push the cloth out there.
        const float X = Side * (U - .5f) * Wide, Z = FMath::Lerp(To, From, V), End = FMath::Clamp((FMath::Abs(X) - 5.f) / 6.f, 0.f, 1.f);
        return FVector3f(X, Side * (KitDeep(Rows, X, (Z - Low) / 8.f) + Lift + .45f * End * End * (3.f - 2.f * End)), Z);
    }, [&](float U, float V) { return KitAt(Rect, U, V); });
}
}
}

int32 PalmKitShape::RowOf(const FString& Figure)
{
    for (int32 I = 0; I < int32(UE_ARRAY_COUNT(KitRows)); ++I) if (Figure == KitRows[I].Who) return I;
    return INDEX_NONE;
}

float PalmKitShape::CapEdge(int32 Row)
{
    return KitRows[Row].Who[0] == TEXT('F') ? 173.f : 173.7f;           // above the brows, and a little lower behind
}

void PalmKitShape::Cap(int32 Row, FShape& Into)
{
    const FKitRow& Who = KitRows[Row];
    const FVector3f Head = KitVector(Who.Head, .1f);
    const float Foot = CapEdge(Row);
    const FVector3f Heart(0.f, Head.Z, Foot + 3.f);
    const auto Ring = [&](float Turn, float Scale, float Grow, float High, float Lift)
    {
        const float A = Turn * KitTurn, Ahead = FMath::Sin(A);
        return FVector3f((Head.X * Scale + Grow) * FMath::Cos(A), Head.Z + (Head.Y * Scale + Grow) * Ahead, Foot + High + Lift * Ahead);
    };
    // The band is woven: as leather it was a ring of silver whenever a lamp stood behind him.
    KitSheet(Into, 32, 1, Cloth, Heart, [&](float U, float V) { return Ring(U, 1.f, .25f + .2f * V, 3.6f * V, 1.2f); }, [](float, float) { return KitPlain(KitBlack); });
    // The crown: out over the band, up to its edge, and in over the wire. Higher in front, where it stands nearly straight, for the badge to lie on.
    const auto Over = [](float Turn, float Grow) { return .5f + (Grow - .5f) * (Grow > .5f ? 1.f - .8f * FMath::Pow(FMath::Max(FMath::Sin(Turn * KitTurn), 0.f), 6.f) : 1.f); };
    static const float Crown[8][4] = { { 1.f, .5f, 3.5f, 1.2f }, { 1.f, 1.7f, 4.7f, 1.3f }, { 1.f, 2.8f, 6.0f, 1.5f }, { 1.f, 3.25f, 7.0f, 1.8f }, { 1.f, 2.95f, 7.7f, 2.f }, { .80f, 2.3f, 8.5f, 1.8f }, { .45f, 1.3f, 9.1f, 1.f }, { 0.f, 0.f, 9.3f, .2f } };
    KitSheet(Into, 40, 7, Cloth, Heart, [&](float U, float V)
    {
        const float X = FMath::Clamp(V * 7.f, 0.f, 6.9999f), F = X - int32(X);
        const float *A = Crown[int32(X)], *B = Crown[int32(X) + 1];
        const float Eight = 1.f + .014f * FMath::Cos(U * 8.f * KitTurn) * (V > .3f ? 1.f : V / .3f);        // eight stitched panels
        return Ring(U, FMath::Lerp(A[0], B[0], F) * Eight, Over(U, FMath::Lerp(A[1], B[1], F)), FMath::Lerp(A[2], B[2], F) + .16f * FMath::Cos(U * 3.f * KitTurn + 1.f) * V, FMath::Lerp(A[3], B[3], F));
    }, [](float, float) { return KitPlain(KitNavy); });
    KitSheet(Into, 40, 6, Cloth, Heart, [&](float U, float V) { const float A = V * KitTurn; return Ring(U, 1.f, Over(U, 3.25f) + .2f * FMath::Cos(A), 7.05f + .2f * FMath::Sin(A), 1.8f); }, [](float, float) { return KitPlain(KitBlack); });     // piping
    // The peak, from temple to temple, bending down. It leaves the band high and bends most at its rim: a fringe stands out under it, and came up through a flat one.
    for (int32 Under = 0; Under < 2; ++Under)
        KitSheet(Into, 18, 4, Leather, FVector3f(0.f, Head.Z + 6.f, Under ? Foot + 40.f : Foot - 40.f), [&](float U, float V)
        {
            const float Way = FMath::Pow(FMath::Max(FMath::Sin(FMath::Clamp(U, 0.f, 1.f) * KitPi), 0.f), .6f);
            FVector3f P = Ring((24.f + 132.f * U) / 360.f, 1.f, .3f + 5.6f * V * Way, 1.2f, 1.2f);
            P.Z -= V * (.35f + 1.1f * Way) + 2.f * V * V + (Under ? .25f : 0.f);
            return P;
        }, [](float, float) { return KitPlain(KitPatent); });
    KitSheet(Into, 20, 6, Metal, Heart, [&](float U, float V) { const float A = V * KitTurn; return Ring((22.f + 136.f * U) / 360.f, 1.f, .75f + .2f * FMath::Cos(A), 1.65f + .42f * FMath::Sin(A), 1.2f); }, [](float, float) { return KitPlain(KitGold); });
    for (int32 Side = -1; Side <= 1; Side += 2)
    {
        const FVector3f At = Ring((90.f + 69.f * Side) / 360.f, 1.f, .7f, 1.7f, 1.2f);
        KitBox(Into, FKitFrame(At, At - Heart, FVector3f(0.f, 0.f, 1.f)), FVector3f(0.f, .15f, 0.f), FVector3f(.55f, .35f, .55f), .3f, Metal, KitGold);
    }
    KitBadge(Into, FKitFrame(FVector3f(0.f, Head.Z + Head.Y + 1.45f, Foot + 7.f), FVector3f(0.f, 1.f, -.07f), FVector3f(0.f, 0.f, 1.f)), 4.3f, 5.f, .5f);      // before the piping, or that cuts through the word
}

void PalmKitShape::Helmet(int32 Row, FShape& Into)
{
    const FKitRow& Who = KitRows[Row];
    const FVector3f Head = KitVector(Who.Head, .1f);
    const float Wide = FMath::Max(Head.X + 2.f, 10.5f), Long = FMath::Max(Head.Y + 2.1f, 12.4f), High = 12.9f, Middle = Who.Who[0] == TEXT('F') ? 171.3f : 172.f;
    const FVector3f Heart(0.f, Head.Z, Middle);
    // Open above the brows, down over the ears and the neck.
    const auto Edge = [&](float Turn)
    {
        const float Ahead = FMath::Sin(Turn * KitTurn), T = FMath::Clamp((Ahead - .35f) / .5f, 0.f, 1.f);
        return Ahead > 0.f ? FMath::Lerp(-4.6f, 3.3f, T * T * (3.f - 2.f * T)) : FMath::Lerp(-4.6f, -6.f, -Ahead);
    };
    const auto Shell = [&](float Turn, float Up, float Grow)       // Up: over the middle
    {
        const float C = FMath::Clamp(Up / High, -1.f, 1.f), S = Up > 0.f ? FMath::Sqrt(1.f - C * C) : 1.f - .05f * C * C;
        return FVector3f((Wide + Grow) * FMath::Cos(Turn * KitTurn) * S, Head.Z + (Long + Grow) * FMath::Sin(Turn * KitTurn) * S, Middle + Up + Grow * C);
    };
    KitSheet(Into, 32, 9, Cloth, Heart, [&](float U, float V)
    {
        const float Last = FMath::Acos(FMath::Clamp(Edge(U) / High, -1.f, 1.f));
        return Shell(U, High * FMath::Cos(V * Last), 0.f);
    }, [](float, float) { return KitPlain(KitSwatNavy); });
    KitSheet(Into, 32, 6, Leather, Heart, [&](float U, float V) { const float A = V * KitTurn; return Shell(U, Edge(U) + .4f * FMath::Sin(A), -.35f + .55f * FMath::Cos(A)); }, [](float, float) { return KitPlain(KitRubber); });
    const FVector3f Up(0.f, 0.f, 1.f);
    for (int32 Side = -1; Side <= 1; Side += 2)
    {
        const FKitFrame Rail(FVector3f(Side * Wide, Head.Z - .5f, Middle + .8f), FVector3f(float(Side), 0.f, .06f), Up);
        KitBox(Into, Rail, FVector3f(0.f, .1f, 0.f), FVector3f(5.f, .55f, .9f), .3f, Leather, KitPolymer);
        KitBox(Into, Rail, FVector3f(0.f, .2f, -3.4f), FVector3f(3.4f, 1.2f, 3.6f), .9f, Leather, KitPolymer);        // the ear cups of the radio
    }
    // Goggles pushed up, and the band that holds them.
    KitSheet(Into, 32, 1, Cloth, Heart, [&](float U, float V) { return Shell(U, 7.1f - 2.4f * V, .22f); }, [](float, float) { return KitPlain(KitBlack); });
    KitSheet(Into, 18, 5, Leather, Heart, [&](float U, float V)
    {
        const float A = FMath::Clamp(U, 0.f, 1.f);
        return Shell((42.f + 96.f * U) / 360.f, 8.6f - 5.f * V, .3f + 1.35f * FMath::Pow(FMath::Max(16.f * A * (1.f - A) * V * (1.f - V), 0.f), .3f));
    }, [](float, float) { return KitPlain(KitBlack); });
    KitSheet(Into, 16, 3, Metal, Heart, [&](float U, float V)
    {
        const float A = FMath::Clamp(U, 0.f, 1.f);
        return Shell((49.f + 82.f * U) / 360.f, 7.9f - 3.6f * V, 1.45f + .42f * FMath::Pow(FMath::Max(16.f * A * (1.f - A) * V * (1.f - V), 0.f), .25f));
    }, [](float, float) { return KitPlain(KitGlass); });
}

void PalmKitShape::Torso(int32 Row, bool bSwat, FShape& Into)
{
    const FKitRow& Who = KitRows[Row];
    if (bSwat)
    {
        KitWord(Into, Print, Who.Back, true, KitSwat, 23.f, 127.2f, 136.2f, 128.f, .55f);
        KitWord(Into, Print, Who.Front, false, KitPolice, 21.f, 126.2f, 131.6f, 124.f, .55f);
        return;
    }
    KitWord(Into, Ink, Who.Back, true, KitPolice, Who.Who[0] == TEXT('F') ? 23.5f : 26.f, 128.4f, 135.4f, 128.f, .5f);        // her back is narrower
    const FVector3f Up(0.f, 0.f, 1.f);
    const auto Out = [](const int16* From) { return (KitVector(From, .01f) + FVector3f(0.f, .7f, 0.f)).GetSafeNormal(); };
    const FVector3f Left = Out(Who.LeftOut), Right = Out(Who.RightOut);
    KitBadge(Into, FKitFrame(KitVector(Who.Left, .1f) + Left * .35f, Left, Up), 5.4f, 6.7f, .75f);
    const FKitFrame Plate(KitVector(Who.Right, .1f) + Right * .4f, Right, Up);
    KitBox(Into, Plate, FVector3f(0.f, 0.f, 0.f), FVector3f(3.4f, .22f, .95f), .15f, Metal, KitSilver);
    KitSheet(Into, 1, 1, Metal, Plate.Point(0.f, -5.f, 0.f), [&](float U, float V) { return Plate.Point((U - .5f) * 6.4f, .24f, (.5f - V) * 1.6f); }, [&](float U, float V) { return KitAt(KitName[Row & 1], U, V); });
}

void PalmKitShape::Sleeve(int32 Row, bool bRight, FShape& Into)
{
    const FKitRow& Who = KitRows[Row];
    FVector3f At = KitVector(Who.Arm, .1f), Down = KitVector(Who.ArmDown, .01f).GetSafeNormal();
    FVector3f Out = FVector3f::CrossProduct(FVector3f(0.f, 1.f, 0.f), Down).GetSafeNormal();
    if (Out.X < 0.f) Out = Out * -1.f;
    if (bRight) { At.X = -At.X; Down.X = -Down.X; Out.X = -Out.X; }
    constexpr float Thick = 6.2f;
    const float High = FMath::Abs(At.X) < 27.f ? 6.8f : 8.9f;       // a short sleeve has less room
    const FKitFrame F(At - Out * Thick, Out, Down * -1.f);
    KitSheet(Into, 6, 1, Print, F.At, [&](float U, float V)
    {
        const float A = (U - .5f) * High * .83f / Thick;
        return F.Point(FMath::Sin(A) * (Thick + .5f), FMath::Cos(A) * (Thick + .5f), (.5f - V) * High);
    }, [](float U, float V) { return KitAt(KitPatch, U, V); });
}

void PalmKitShape::Belt(int32 Row, FShape& Into)
{
    const FKitRow& Who = KitRows[Row];
    const FVector3f Heart(0.f, 2.f, Who.WaistAt * .1f), Up(0.f, 0.f, 1.f);
    const auto Way = [](float Degrees) { return FVector3f(FMath::Cos(Degrees * KitPi / 180.f), FMath::Sin(Degrees * KitPi / 180.f), 0.f); };
    const auto On = [&](float Degrees, float Grow, float High) { return Heart + Way(Degrees) * (KitRound(Who.Waist, 24, Degrees / 360.f) + Grow) + Up * High; };
    const auto Place = [&](float Degrees)       // it looks out as the belt does there
    {
        const FVector3f Along = On(Degrees + 6.f, 0.f, 0.f) - On(Degrees - 6.f, 0.f, 0.f);
        return FKitFrame(On(Degrees, .9f, 0.f), FVector3f::CrossProduct(Along, Up), Up);
    };
    static const float Strap[6][2] = { { .1f, -2.5f }, { .8f, -2.5f }, { .95f, -2.2f }, { .95f, 2.2f }, { .8f, 2.5f }, { .1f, 2.5f } };
    KitSheet(Into, 48, 5, Leather, Heart, [&](float U, float V)
    {
        const float X = FMath::Clamp(V * 5.f, 0.f, 4.9999f), F = X - int32(X);
        const float *A = Strap[int32(X)], *B = Strap[int32(X) + 1];
        return On(U * 360.f, FMath::Lerp(A[0], B[0], F), FMath::Lerp(A[1], B[1], F));
    }, [](float, float) { return KitPlain(KitLeather); });
    KitBox(Into, Place(90.f), FVector3f(0.f, .15f, 0.f), FVector3f(2.9f, .4f, 2.8f), .3f, Metal, KitSilver);
    KitBox(Into, Place(90.f), FVector3f(0.f, .4f, 0.f), FVector3f(2.f, .32f, 1.9f), .25f, Metal, KitGun);
    // The pistol on his right, a little behind the seam, its grip leaning back. A woman's hip goes out at every step: below the belt her holster stands off from it, or the trousers would come through.
    const FKitFrame Hip = Place(184.f).Lean(-6.f), Low(Hip.At, Hip.Out + Hip.Up * (Who.Who[0] == TEXT('F') ? .14f : 0.f), Hip.Up);
    KitBox(Into, Low, FVector3f(0.f, 1.2f, -7.f), FVector3f(3.3f, 1.55f, 8.f), 1.f, Leather, KitLeather);
    KitBox(Into, Hip, FVector3f(.1f, 1.2f, .6f), FVector3f(3.7f, 1.7f, 1.7f), .8f, Leather, KitLeather);
    KitBox(Into, Hip, FVector3f(-.3f, 1.2f, 2.4f), FVector3f(3.3f, 1.05f, 1.2f), .35f, Leather, KitPolymer);
    KitBox(Into, Hip.Lean(-20.f), FVector3f(-1.2f, 1.2f, 5.2f), FVector3f(1.7f, 1.f, 3.8f), .6f, Leather, KitPolymer);
    KitBox(Into, Hip, FVector3f(1.4f, 1.3f, 2.6f), FVector3f(.7f, 1.6f, 1.9f), .4f, Leather, KitLeather);
    // The radio on his left, two pouches before it, the case with the handcuffs behind the pistol.
    const FKitFrame Radio = Place(-8.f);
    KitBox(Into, Radio, FVector3f(0.f, 1.5f, .8f), FVector3f(2.9f, 1.4f, 6.f), .6f, Leather, KitPolymer);
    KitBox(Into, Radio, FVector3f(-1.8f, 1.5f, 10.f), FVector3f(.5f, .5f, 4.6f), .4f, Leather, KitRubber);
    KitBox(Into, Radio, FVector3f(1.2f, 1.5f, 7.2f), FVector3f(.7f, .7f, .7f), .3f, Leather, KitGun);
    for (int32 Pouch = 0; Pouch < 2; ++Pouch)
    {
        const FKitFrame At = Place(40.f + 17.f * Pouch);
        KitBox(Into, At, FVector3f(0.f, .95f, -1.f), FVector3f(2.f, 1.25f, 4.2f), .6f, Leather, KitLeather);
        KitBox(Into, At, FVector3f(0.f, 1.15f, 1.9f), FVector3f(2.15f, 1.35f, 1.8f), .7f, Leather, KitLeather);
        KitBox(Into, At, FVector3f(0.f, 2.5f, .9f), FVector3f(.38f, .2f, .38f), .18f, Metal, KitSilver);
    }
    const FKitFrame Cuffs = Place(226.f);
    KitBox(Into, Cuffs, FVector3f(0.f, 1.1f, -.6f), FVector3f(3.4f, 1.3f, 3.5f), 1.f, Leather, KitLeather);
    KitBox(Into, Cuffs, FVector3f(0.f, 2.35f, -1.8f), FVector3f(.38f, .2f, .38f), .18f, Metal, KitSilver);
    for (float Loop : { 68.f, 112.f, 145.f, 205.f, 255.f, 290.f, 325.f }) KitBox(Into, Place(Loop), FVector3f(0.f, .08f, 0.f), FVector3f(.9f, .28f, 2.75f), .2f, Leather, KitLeather);
}

namespace PalmKitShape
{
namespace
{
// Block letters with cut corners, drawn with one broad pen. Width; then the way of the pen, a gap where it is lifted.
constexpr float KitPen = .105f, KitCut = .17f;
struct FKitLetter { char Is; float Wide; int32 Num; float Way[26]; };
const FKitLetter KitLetters[] =
{
    { 'P', .64f, 7, { .105f,0.f, .105f,.895f, .365f,.895f, .535f,.725f, .535f,.60f, .365f,.43f, .105f,.43f } },
    { 'O', .68f, 9, { .275f,.105f, .405f,.105f, .575f,.275f, .575f,.725f, .405f,.895f, .275f,.895f, .105f,.725f, .105f,.275f, .275f,.105f } },
    { 'L', .56f, 3, { .105f,1.f, .105f,.105f, .56f,.105f } },
    { 'I', .21f, 2, { .105f,0.f, .105f,1.f } },
    { 'C', .66f, 10, { .555f,.66f, .555f,.725f, .385f,.895f, .275f,.895f, .105f,.725f, .105f,.275f, .275f,.105f, .385f,.105f, .555f,.275f, .555f,.34f } },
    { 'E', .58f, 7, { .58f,.895f, .105f,.895f, .105f,.5f, .50f,.5f, .105f,.5f, .105f,.105f, .58f,.105f } },
    { 'S', .64f, 12, { .535f,.70f, .535f,.735f, .375f,.895f, .265f,.895f, .105f,.735f, .105f,.64f, .24f,.52f, .40f,.48f, .535f,.36f, .535f,.265f, .375f,.105f, .24f,.105f } },
    { 's', .64f, 3, { .24f,.105f, .105f,.265f, .105f,.30f } },
    { 'W', .94f, 5, { .095f,1.f, .27f,.06f, .47f,.66f, .67f,.06f, .845f,1.f } },
    { 'A', .74f, 3, { .09f,0.f, .37f,.95f, .65f,0.f } },
    { 'a', .74f, 2, { .20f,.28f, .54f,.28f } },
    { 'T', .62f, 2, { 0.f,.895f, .62f,.895f } },
    { 't', .62f, 2, { .31f,.895f, .31f,0.f } }
};

float KitSegment(float X, float Y, const float* A)
{
    const float Dx = A[2] - A[0], Dy = A[3] - A[1], T = FMath::Clamp(((X - A[0]) * Dx + (Y - A[1]) * Dy) / FMath::Max(Dx * Dx + Dy * Dy, 1.e-6f), 0.f, 1.f);
    const float Ex = X - A[0] - Dx * T, Ey = Y - A[1] - Dy * T;
    return FMath::Sqrt(Ex * Ex + Ey * Ey);
}

/** Is there ink of this word here? X and Y in heights of a letter, from its lower left. */
bool KitInk(const char* Word, float X, float Y)
{
    if (Y < 0.f || Y > 1.f || X < 0.f) return false;
    for (; *Word; ++Word)
    {
        float Wide = .4f;
        for (const FKitLetter& Letter : KitLetters)
        {
            if ((Letter.Is & ~32) != *Word) continue;           // the second stroke of a letter goes under its small one
            Wide = Letter.Wide;
            if (X <= Wide) for (int32 I = 0; I + 1 < Letter.Num; ++I) if (KitSegment(X, Y, &Letter.Way[I * 2]) <= KitPen) return true;
        }
        X -= Wide + .17f;
        if (X < 0.f) return false;
    }
    return false;
}
float KitLong(const char* Word)
{
    float Sum = -.17f;
    for (; *Word; ++Word) for (const FKitLetter& Letter : KitLetters) if (Letter.Is == *Word) Sum += Letter.Wide + .17f;
    return Sum;
}

/** In the middle of a field of so many dots, so high, and stretched to be so wide. */
bool KitWritten(const char* Word, float X, float Y, float Cx, float Cy, float High, float Wide)
{
    const float Stretch = Wide / (KitLong(Word) * High);
    return KitInk(Word, (X - Cx + Wide * .5f) / (High * Stretch), (Cy + High * .5f - Y) / High);
}

bool KitStar(float X, float Y, float Size)
{
    const float R = FMath::Sqrt(X * X + Y * Y);
    float A = FMath::Atan2(X, -Y) / KitTurn * 5.f;
    A = FMath::Abs(A - FMath::RoundToFloat(A)) * 2.f;           // 0 at a point, 1 between two
    return R < Size * (.40f + .60f * FMath::Pow(1.f - A, 1.35f));
}
}
}

void PalmKitShape::Picture(TArray<FColor>& Dots)
{
    constexpr int32 N = PictureSize, Fine = 3;
    Dots.SetNumUninitialized(N * N);
    struct FDot { float R, G, B, A; };
    const auto Dot = [](float X, float Y) -> FDot
    {
        const FDot White{ .80f, .80f, .77f, 1.f }, Nothing{ .80f, .80f, .77f, 0.f };
        if (Y < 128.f) return KitWritten("POLICE", X, Y, 256.f, 64.f, 96.f, 484.f) ? White : Nothing;
        if (Y < 256.f && X < 320.f) return KitWritten("SWAT", X, Y, 160.f, 192.f, 98.f, 300.f) ? White : Nothing;
        if (Y < 256.f)
        {
            const bool bSecond = Y >= 192.f;
            const float Cy = bSecond ? 224.f : 160.f, Shine = .62f + .06f * FMath::Sin(Y * 1.9f);
            return KitWritten(bSecond ? "LOPES" : "COSTA", X, Y, 416.f, Cy, 33.f, 138.f) ? FDot{ .03f, .03f, .035f, 1.f } : FDot{ Shine, Shine, Shine * 1.03f, 1.f };
        }
        if (Y < 448.f && X < 320.f)
        {
            const bool bPatch = X >= 160.f;
            const float Lx = (X - (bPatch ? 240.f : 80.f)) / 80.f, V = (Y - 256.f) / 192.f, Wide = KitShieldWide(V) * (bPatch ? .96f : 1.f), In = Wide - FMath::Abs(Lx), Ends = FMath::Min(V, 1.f - V) * 2.4f;
            const float Rim = FMath::Min(In, Ends);
            if (!bPatch)
            {
                // A shield of brass: a raised rim, a ring, the star, the word above.
                const float Rx = X - 80.f, Ry = Y - 362.f, R = FMath::Sqrt(Rx * Rx + Ry * Ry);
                float Light = 1.f;
                if (Rim > .07f && Rim < .11f) Light = .28f;
                if (FMath::Abs(R - 47.f) < 2.2f || FMath::Abs(R - 33.f) < 1.6f) Light = .30f;
                if (R < 33.f) Light = KitStar(Rx, Ry, 28.f) ? 1.15f : .42f;
                else if (R > 34.6f && R < 44.8f) Light = .78f;
                if (KitWritten("POLICE", X, Y, 80.f, 290.f, 21.f, 104.f)) Light = .10f;
                const float Ray = FMath::Atan2(Ry, Rx) * 14.f;
                if (Rim >= .11f && R > 49.f && Y > 306.f && FMath::Sin(Ray) > .8f) Light *= .7f;
                return { FMath::Min(.80f * Light, .95f), FMath::Min(.55f * Light, .85f), FMath::Min(.17f * Light, .5f), 1.f };
            }
            const float Mask = V > 0.f && In > .015f ? 1.f : 0.f;
            const FDot Gold{ .62f, .40f, .10f, Mask }, Navy{ .012f, .018f, .055f, Mask };
            if (Rim < .10f) return Gold;
            if (Rim < .135f) return Navy;
            if (KitWritten("POLICE", X, Y, 240.f, 291.f, 24.f, 108.f)) return Gold;
            // The sun going down into the sea.
            const float Sx = X - 240.f, Sy = Y - 366.f, R = FMath::Sqrt(Sx * Sx + Sy * Sy);
            if (Sy < 0.f && R < 31.f) return FMath::Fmod(FMath::Abs(Sy) + 3.f, 9.f) < 1.8f && Sy > -20.f ? Navy : FDot{ .80f, .34f, .06f, Mask };
            if (Sy < 0.f && R > 36.f && R < 50.f && FMath::Sin(FMath::Atan2(Sy, Sx) * 15.f) > .35f) return Gold;
            if (Sy >= 2.f && Sy < 34.f && FMath::Fmod(Sy + 2.2f * FMath::Sin(Sx * .16f), 11.f) < 5.f && FMath::Abs(Sx) < 52.f - Sy * .7f) return { .16f, .38f, .52f, Mask };
            return Navy;
        }
        const int32 Which = FMath::Clamp(int32((X - 320.f) / 48.f), 0, 3) + 4 * FMath::Clamp(int32((Y - 256.f) / 48.f), 0, 3);
        if (X < 320.f || Y >= 448.f || Which >= int32(UE_ARRAY_COUNT(KitColours))) return { .2f, .2f, .2f, 1.f };
        const auto Lin = [](uint8 Byte) { return FMath::Pow(Byte / 255.f, 2.2f); };
        return { Lin(KitColours[Which][0]), Lin(KitColours[Which][1]), Lin(KitColours[Which][2]), 1.f };
    };
    for (int32 Y = 0; Y < N; ++Y)
        for (int32 X = 0; X < N; ++X)
        {
            FDot Sum{ 0.f, 0.f, 0.f, 0.f };
            for (int32 K = 0; K < Fine * Fine; ++K)
            {
                const FDot One = Dot(X + (K % Fine + .5f) / Fine, Y + (K / Fine + .5f) / Fine);
                Sum.R += One.R; Sum.G += One.G; Sum.B += One.B; Sum.A += One.A;
            }
            const auto Byte = [](float Light) { return uint8(FMath::Clamp(FMath::Pow(FMath::Max(Light / (Fine * Fine), 0.f), 1.f / 2.2f) * 255.f + .5f, 0.f, 255.f)); };
            Dots[Y * N + X] = FColor(Byte(Sum.R), Byte(Sum.G), Byte(Sum.B), uint8(FMath::Clamp(Sum.A / (Fine * Fine) * 255.f + .5f, 0.f, 255.f)));
        }
}
