#include "PalmBrush.h"

namespace
{
// How far a point is from a stretch between two others.
float FromStretch(const FVector2f& P, const FVector2f& A, const FVector2f& B)
{
    const FVector2f Along = B - A, Off = P - A;
    const float Long = Along.X * Along.X + Along.Y * Along.Y;
    const float T = Long > 0.f ? FMath::Clamp((Off.X * Along.X + Off.Y * Along.Y) / Long, 0.f, 1.f) : 0.f;
    const FVector2f D(Off.X - Along.X * T, Off.Y - Along.Y * T);
    return FMath::Sqrt(D.X * D.X + D.Y * D.Y);
}
float FromBox(float X, float Y, float X0, float Y0, float X1, float Y1, float Round)
{
    const float Dx = FMath::Abs(X - (X0 + X1) * .5f) - (X1 - X0) * .5f + Round, Dy = FMath::Abs(Y - (Y0 + Y1) * .5f) - (Y1 - Y0) * .5f + Round;
    const float Ox = FMath::Max(Dx, 0.f), Oy = FMath::Max(Dy, 0.f);
    return FMath::Sqrt(Ox * Ox + Oy * Oy) + FMath::Min(FMath::Max(Dx, Dy), 0.f) - Round;
}
uint8 Byte(float Is) { return uint8(FMath::Clamp(Is * 255.f + .5f, 0.f, 255.f)); }
}

void FPalmPicture::Start(int32 InWide, int32 InHigh, const FColor& Ground)
{
    Wide = InWide;
    High = InHigh;
    Px.Init(Ground, Wide * High);
}

TArray<TArray<FColor>> FPalmPicture::Copies() const
{
    TArray<TArray<FColor>> All;
    All.Add(Px);
    for (FIntPoint Now(Wide, High); Now.X > 1 || Now.Y > 1; )
    {
        const FIntPoint Next(FMath::Max(1, Now.X / 2), FMath::Max(1, Now.Y / 2));
        TArray<FColor> Small;
        Small.SetNumUninitialized(Next.X * Next.Y);
        const TArray<FColor>& Big = All.Last();
        for (int32 Y = 0; Y < Next.Y; ++Y)
            for (int32 X = 0; X < Next.X; ++X)
            {
                int32 R = 0, G = 0, B = 0, A = 0;
                for (int32 K = 0; K < 4; ++K)
                {
                    const FColor& C = Big[FMath::Min(Y * 2 + (K >> 1), Now.Y - 1) * Now.X + FMath::Min(X * 2 + (K & 1), Now.X - 1)];
                    R += C.R * C.A; G += C.G * C.A; B += C.B * C.A; A += C.A;
                }
                const int32 Of = FMath::Max(A, 1), Half = Of / 2;
                Small[Y * Next.X + X] = FColor(uint8((R + Half) / Of), uint8((G + Half) / Of), uint8((B + Half) / Of), uint8((A + 2) / 4));
            }
        All.Add(MoveTemp(Small));
        Now = Next;
    }
    return All;
}

void FPalmLetters::Measure()
{
    Where.Reset();
    for (int32 I = 0; I < Words.Num(); ++I)
    {
        FIntRect Is(Wide, High, 0, 0);
        for (int32 Y = 0; Y < High; ++Y)
            for (int32 X = 0; X < Wide; ++X)
                if (Ink[(I * High + Y) * Wide + X] > 40)
                {
                    Is.Min.X = FMath::Min(Is.Min.X, X); Is.Min.Y = FMath::Min(Is.Min.Y, Y);
                    Is.Max.X = FMath::Max(Is.Max.X, X + 1); Is.Max.Y = FMath::Max(Is.Max.Y, Y + 1);
                }
        Where.Add(Is.Max.X > Is.Min.X ? Is : FIntRect(0, 0, 0, 0));
    }
}

int32 FPalmLetters::Find(const TCHAR* Word) const
{
    for (int32 I = 0; I < Words.Num(); ++I) if (Words[I] == Word) return I;
    return INDEX_NONE;
}

FLinearColor PalmRgb(uint32 Hex, float Alpha)
{
    return FLinearColor(float(Hex >> 16 & 255u) / 255.f, float(Hex >> 8 & 255u) / 255.f, float(Hex & 255u) / 255.f, Alpha);
}

float FPalmBrush::Noise(float X, float Y, uint32 Seed)
{
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    const auto At = [Seed](int32 Px, int32 Py)
    {
        uint32 N = uint32(Px) * 374761393u + uint32(Py) * 668265263u + Seed * 2246822519u;
        N = (N ^ (N >> 13)) * 1274126177u;
        return float((N ^ (N >> 16)) & 0xffffu) / 65535.f;
    };
    const float Fx = X - Ix, Fy = Y - Iy, Sx = Fx * Fx * (3.f - 2.f * Fx), Sy = Fy * Fy * (3.f - 2.f * Fy);
    return FMath::Lerp(FMath::Lerp(At(Ix, Iy), At(Ix + 1, Iy), Sx), FMath::Lerp(At(Ix, Iy + 1), At(Ix + 1, Iy + 1), Sx), Sy);
}

float FPalmBrush::Clouds(float X, float Y, uint32 Seed)
{
    return Noise(X, Y, Seed) * .55f + Noise(X * 2.1f, Y * 2.1f, Seed + 7u) * .3f + Noise(X * 4.3f, Y * 4.3f, Seed + 13u) * .15f;
}

void FPalmBrush::Blend(int32 X, int32 Y, const FLinearColor& Ink, float Cover)
{
    const float A = FMath::Clamp(Ink.A * Cover, 0.f, 1.f);
    if (A <= 0.f) return;
    FColor& Is = On.Px[Y * On.Wide + X];
    const float Below = Is.A / 255.f * (1.f - A), All = A + Below;
    const auto Mix = [&](float New, uint8 Old) { return Byte((New * A + Old / 255.f * Below) / All); };
    Is = FColor(Mix(Ink.R, Is.R), Mix(Ink.G, Is.G), Mix(Ink.B, Is.B), Byte(All));
}

template <typename FSd, typename FInk> void FPalmBrush::Put(float X0, float Y0, float X1, float Y1, float Soft, FSd&& Sd, FInk&& Ink)
{
    Soft = FMath::Max(Soft, 1.f);
    const int32 Ax = FMath::Max(0, FMath::FloorToInt32(X0 - Soft)), Ay = FMath::Max(0, FMath::FloorToInt32(Y0 - Soft));
    const int32 Bx = FMath::Min(Cell.Width(), FMath::CeilToInt32(X1 + Soft)), By = FMath::Min(Cell.Height(), FMath::CeilToInt32(Y1 + Soft));
    for (int32 Y = Ay; Y < By; ++Y)
        for (int32 X = Ax; X < Bx; ++X)
        {
            const float Px = X + .5f, Py = Y + .5f, Cover = FMath::Clamp(.5f - Sd(Px, Py) / Soft, 0.f, 1.f);
            if (Cover > 0.f) Blend(Cell.Min.X + X, Cell.Min.Y + Y, Ink(Px, Py), Cover);
        }
}

void FPalmBrush::Fill(const FLinearColor& Top, const FLinearColor& Low)
{
    Put(0.f, 0.f, W, H, 1.f, [](float, float) { return -9.f; }, [&](float, float Y) { return FMath::Lerp(Top, Low, Y / H); });
}

void FPalmBrush::Box(float X0, float Y0, float X1, float Y1, const FLinearColor& Top, const FLinearColor& Low, float Round)
{
    X0 *= W; X1 *= W; Y0 *= H; Y1 *= H; Round = FMath::Min(Round * H, FMath::Min(X1 - X0, Y1 - Y0) * .5f);
    Put(X0, Y0, X1, Y1, 1.f, [=](float X, float Y) { return FromBox(X, Y, X0, Y0, X1, Y1, Round); }, [&](float, float Y) { return FMath::Lerp(Top, Low, FMath::Clamp((Y - Y0) / FMath::Max(Y1 - Y0, 1.f), 0.f, 1.f)); });
}

void FPalmBrush::Frame(float X0, float Y0, float X1, float Y1, float Pen, const FLinearColor& Ink, float Round)
{
    X0 *= W; X1 *= W; Y0 *= H; Y1 *= H; Round *= H; Pen *= H * .5f;
    Put(X0 - Pen, Y0 - Pen, X1 + Pen, Y1 + Pen, 1.f, [=](float X, float Y) { return FMath::Abs(FromBox(X, Y, X0, Y0, X1, Y1, Round)) - Pen; }, [&](float, float) { return Ink; });
}

void FPalmBrush::Disc(float X, float Y, float Rx, float Ry, const FLinearColor& Ink, float Soft)
{
    X *= W; Y *= H; Rx *= H; Ry *= H; Soft *= H;
    const float Least = FMath::Max(FMath::Min(Rx, Ry), .5f);
    Put(X - Rx - Soft, Y - Ry - Soft, X + Rx + Soft, Y + Ry + Soft, Soft, [=](float Px, float Py)
        {
            const float Dx = (Px - X) / FMath::Max(Rx, .5f), Dy = (Py - Y) / FMath::Max(Ry, .5f);
            return (FMath::Sqrt(Dx * Dx + Dy * Dy) - 1.f) * Least;
        }, [&](float, float) { return Ink; });
}

void FPalmBrush::Ring(float X, float Y, float R, float Pen, const FLinearColor& Ink)
{
    X *= W; Y *= H; R *= H; Pen *= H * .5f;
    Put(X - R - Pen, Y - R - Pen, X + R + Pen, Y + R + Pen, 1.f, [=](float Px, float Py) { return FMath::Abs(FMath::Sqrt((Px - X) * (Px - X) + (Py - Y) * (Py - Y)) - R) - Pen; }, [&](float, float) { return Ink; });
}

void FPalmBrush::Line(float X0, float Y0, float X1, float Y1, float Pen, const FLinearColor& Ink)
{
    const FVector2f A(X0 * W, Y0 * H), B(X1 * W, Y1 * H);
    const float Half = Pen * H * .5f;
    Put(FMath::Min(A.X, B.X) - Half, FMath::Min(A.Y, B.Y) - Half, FMath::Max(A.X, B.X) + Half, FMath::Max(A.Y, B.Y) + Half, 1.f,
        [=](float X, float Y) { return FromStretch(FVector2f(X, Y), A, B) - Half; }, [&](float, float) { return Ink; });
}

TArray<FVector2f> FPalmBrush::Bend(TConstArrayView<FVector2f> Points, bool bSmooth, bool bClosed)
{
    TArray<FVector2f> Out;
    const int32 Many = Points.Num();
    if (!bSmooth || Many < 3)
    {
        for (const FVector2f& P : Points) Out.Add(P);
        return Out;
    }
    const auto At = [&](int32 I) { return bClosed ? Points[(I % Many + Many) % Many] : Points[FMath::Clamp(I, 0, Many - 1)]; };
    constexpr int32 Steps = 6;
    for (int32 I = 0; I < (bClosed ? Many : Many - 1); ++I)
    {
        const FVector2f A = At(I - 1), B = At(I), C = At(I + 1), D = At(I + 2);
        for (int32 S = 0; S < Steps; ++S)
        {
            const float T = float(S) / Steps, T2 = T * T, T3 = T2 * T;
            const auto Mix = [&](float a, float b, float c, float d) { return .5f * (2.f * b + (c - a) * T + (2.f * a - 5.f * b + 4.f * c - d) * T2 + (3.f * b - a - 3.f * c + d) * T3); };
            Out.Add(FVector2f(Mix(A.X, B.X, C.X, D.X), Mix(A.Y, B.Y, C.Y, D.Y)));
        }
    }
    if (!bClosed) Out.Add(Points[Many - 1]);
    return Out;
}

void FPalmBrush::Path(TConstArrayView<FVector2f> Points, float X, float Y, float Size, float Pen, const FLinearColor& Ink, bool bSmooth, bool bClosed)
{
    TArray<FVector2f> At = Bend(Points, bSmooth, bClosed);
    if (At.Num() < 2) return;
    FVector2f Low(1.e6f, 1.e6f), Top(-1.e6f, -1.e6f);
    for (FVector2f& P : At)
    {
        P = FVector2f(X * W + P.X * Size * H, Y * H + P.Y * Size * H);
        Low = FVector2f(FMath::Min(Low.X, P.X), FMath::Min(Low.Y, P.Y));
        Top = FVector2f(FMath::Max(Top.X, P.X), FMath::Max(Top.Y, P.Y));
    }
    const float Half = Pen * H * .5f;
    Put(Low.X - Half, Low.Y - Half, Top.X + Half, Top.Y + Half, 1.f, [&](float Px, float Py)
        {
            float Near = 1.e6f;
            for (int32 I = 0; I < (bClosed ? At.Num() : At.Num() - 1); ++I) Near = FMath::Min(Near, FromStretch(FVector2f(Px, Py), At[I], At[(I + 1) % At.Num()]));
            return Near - Half;
        }, [&](float, float) { return Ink; });
}

void FPalmBrush::Shape(TConstArrayView<FVector2f> Points, float X, float Y, float Size, const FLinearColor& Ink, bool bSmooth, float Turn)
{
    TArray<FVector2f> At = Bend(Points, bSmooth, true);
    if (At.Num() < 3) return;
    const float C = FMath::Cos(Turn), S = FMath::Sin(Turn);
    FVector2f Low(1.e6f, 1.e6f), Top(-1.e6f, -1.e6f);
    for (FVector2f& P : At)
    {
        P = FVector2f(X * W + (P.X * C - P.Y * S) * Size * H, Y * H + (P.X * S + P.Y * C) * Size * H);
        Low = FVector2f(FMath::Min(Low.X, P.X), FMath::Min(Low.Y, P.Y));
        Top = FVector2f(FMath::Max(Top.X, P.X), FMath::Max(Top.Y, P.Y));
    }
    Put(Low.X, Low.Y, Top.X, Top.Y, 1.f, [&](float Px, float Py)
        {
            float Near = 1.e6f;
            bool bIn = false;
            for (int32 I = 0, J = At.Num() - 1; I < At.Num(); J = I++)
            {
                Near = FMath::Min(Near, FromStretch(FVector2f(Px, Py), At[I], At[J]));
                if ((At[I].Y > Py) != (At[J].Y > Py) && Px < (At[J].X - At[I].X) * (Py - At[I].Y) / (At[J].Y - At[I].Y) + At[I].X) bIn = !bIn;
            }
            return bIn ? -Near : Near;
        }, [&](float, float) { return Ink; });
}

void FPalmBrush::Tube(TConstArrayView<FVector2f> Points, float X, float Y, float Size, float Pen, const FLinearColor& Ink, bool bSmooth, bool bClosed)
{
    Path(Points, X, Y, Size, Pen, Ink, bSmooth, bClosed);
    Path(Points, X, Y, Size, Pen * .38f, FMath::Lerp(Ink, FLinearColor::White, .72f), bSmooth, bClosed);
}

void FPalmBrush::Word(const FPalmLetters& From, const TCHAR* Text, float X0, float Y0, float X1, float Y1, const FLinearColor& Ink, bool bStretch, float Turn)
{
    const int32 I = From.Find(Text);
    if (!From.Where.IsValidIndex(I) || From.Where[I].Width() <= 0) return;
    const FIntRect& Is = From.Where[I];
    float Sx = (X1 - X0) * W / Is.Width(), Sy = (Y1 - Y0) * H / Is.Height();
    if (!bStretch) Sx = Sy = FMath::Min(Sx, Sy);
    const float Cx = (X0 + X1) * .5f * W, Cy = (Y0 + Y1) * .5f * H, C = FMath::Cos(Turn), S = FMath::Sin(Turn);
    const float Hx = Is.Width() * Sx * .5f, Hy = Is.Height() * Sy * .5f, Rx = FMath::Abs(Hx * C) + FMath::Abs(Hy * S), Ry = FMath::Abs(Hx * S) + FMath::Abs(Hy * C);
    const int32 Nx = FMath::Clamp(FMath::CeilToInt32(1.f / Sx), 1, 8), Ny = FMath::Clamp(FMath::CeilToInt32(1.f / Sy), 1, 8);
    const auto At = [&](float Px, float Py)
    {
        const int32 Ix = FMath::FloorToInt32(Px), Iy = FMath::FloorToInt32(Py);
        const auto Raw = [&](int32 Qx, int32 Qy) { return Qx < 0 || Qy < 0 || Qx >= Is.Width() || Qy >= Is.Height() ? 0.f : From.Ink[(I * From.High + Is.Min.Y + Qy) * From.Wide + Is.Min.X + Qx] / 255.f; };
        const float Fx = Px - Ix, Fy = Py - Iy;
        return FMath::Lerp(FMath::Lerp(Raw(Ix, Iy), Raw(Ix + 1, Iy), Fx), FMath::Lerp(Raw(Ix, Iy + 1), Raw(Ix + 1, Iy + 1), Fx), Fy);
    };
    Put(Cx - Rx, Cy - Ry, Cx + Rx, Cy + Ry, 1.f, [](float, float) { return -9.f; }, [&](float Px, float Py)
        {
            float Sum = 0.f;
            for (int32 Ky = 0; Ky < Ny; ++Ky)
                for (int32 Kx = 0; Kx < Nx; ++Kx)
                {
                    const float Ox = Px - Cx + (Kx + .5f) / Nx - .5f, Oy = Py - Cy + (Ky + .5f) / Ny - .5f;
                    Sum += At((Ox * C + Oy * S) / Sx + Is.Width() * .5f - .5f, (Oy * C - Ox * S) / Sy + Is.Height() * .5f - .5f);
                }
            FLinearColor Out = Ink;
            Out.A *= Sum / (Nx * Ny);
            return Out;
        });
}

void FPalmBrush::Hole(float X, float Y, float Rx, float Ry)
{
    X *= W; Y *= H; Rx *= H; Ry *= H;
    for (int32 Py = FMath::Max(0, FMath::FloorToInt32(Y - Ry)); Py < FMath::Min(Cell.Height(), FMath::CeilToInt32(Y + Ry)); ++Py)
        for (int32 Px = FMath::Max(0, FMath::FloorToInt32(X - Rx)); Px < FMath::Min(Cell.Width(), FMath::CeilToInt32(X + Rx)); ++Px)
            if (FMath::Square((Px + .5f - X) / Rx) + FMath::Square((Py + .5f - Y) / Ry) < 1.f) On.Px[(Cell.Min.Y + Py) * On.Wide + Cell.Min.X + Px].A = 0;
}

void FPalmBrush::Grain(float Much, float Size, uint32 Seed)
{
    for (int32 Y = 0; Y < Cell.Height(); ++Y)
        for (int32 X = 0; X < Cell.Width(); ++X)
        {
            FColor& Is = On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X];
            const float K = 1.f + (Clouds(X / (Size * H), Y / (Size * H), Seed) - .5f) * 2.f * Much;
            Is = FColor(Byte(Is.R / 255.f * K), Byte(Is.G / 255.f * K), Byte(Is.B / 255.f * K), Is.A);
        }
}

void FPalmBrush::Shade(float Top, float Low)
{
    for (int32 Y = 0; Y < Cell.Height(); ++Y)
        for (int32 X = 0; X < Cell.Width(); ++X)
        {
            FColor& Is = On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X];
            const float K = FMath::Lerp(Top, Low, Y / H);
            Is = FColor(Byte(Is.R / 255.f * K), Byte(Is.G / 255.f * K), Byte(Is.B / 255.f * K), Is.A);
        }
}

void FPalmBrush::Corners(float Much)
{
    for (int32 Y = 0; Y < Cell.Height(); ++Y)
        for (int32 X = 0; X < Cell.Width(); ++X)
        {
            FColor& Is = On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X];
            const float U = (X + .5f) / W * 2.f - 1.f, V = (Y + .5f) / H * 2.f - 1.f;
            const float K = 1.f - Much * FMath::Clamp(U * U * U * U * .6f + V * V * V * V * .6f, 0.f, 1.f);
            Is = FColor(Byte(Is.R / 255.f * K), Byte(Is.G / 255.f * K), Byte(Is.B / 255.f * K), Is.A);
        }
}

void FPalmBrush::Tear(float Much, uint32 Seed)
{
    for (int32 Y = 0; Y < Cell.Height(); ++Y)
        for (int32 X = 0; X < Cell.Width(); ++X)
        {
            const float Edge = FMath::Min(FMath::Min(X + .5f, W - X - .5f), FMath::Min(Y + .5f, H - Y - .5f)) / H;
            if (Clouds(X / H * 9.f, Y / H * 9.f, Seed) * .14f * Much > Edge + .012f) On.Px[(Cell.Min.Y + Y) * On.Wide + Cell.Min.X + X].A = 0;
        }
}
