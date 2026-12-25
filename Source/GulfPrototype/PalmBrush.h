#pragma once

#include "CoreMinimal.h"

// Pictures painted by the program: plain arithmetic on a field of colours, so that it can be done in the background while the game goes on.
// Colours are given as a screen shows them, from 0 to 1; the alpha is what is left when the rest is cut away.
struct FPalmPicture
{
    int32 Wide = 0, High = 0;
    TArray<FColor> Px;

    void Start(int32 InWide, int32 InHigh, const FColor& Ground = FColor(0, 0, 0, 0));
    /** Itself first, and then each half as large as the one before. What is cut away does not colour what is left. */
    TArray<TArray<FColor>> Copies() const;
};

// Words, each white on black in a row of its own, as FPalmPaper::Ink draws them.
struct FPalmLetters
{
    int32 Wide = 0, High = 0;       // of one row
    TArray<FString> Words;
    TArray<uint8> Ink;
    TArray<FIntRect> Where;         // each word in it, with nothing round it

    void Measure();
    int32 Find(const TCHAR* Word) const;
};

FLinearColor PalmRgb(uint32 Hex, float Alpha = 1.f);

// It paints one cell of a picture. A place in the cell runs from 0 to 1 across and from 0 to 1 down; sizes, round corners and the width of a pen are parts of its height.
class FPalmBrush
{
public:
    FPalmBrush(FPalmPicture& InOn, const FIntRect& InCell) : On(InOn), Cell(InCell), W(float(InCell.Width())), H(float(InCell.Height())) {}

    void Fill(const FLinearColor& Top, const FLinearColor& Low);
    void Box(float X0, float Y0, float X1, float Y1, const FLinearColor& Top, const FLinearColor& Low, float Round = 0.f);
    void Box(float X0, float Y0, float X1, float Y1, const FLinearColor& Ink, float Round = 0.f) { Box(X0, Y0, X1, Y1, Ink, Ink, Round); }
    void Frame(float X0, float Y0, float X1, float Y1, float Pen, const FLinearColor& Ink, float Round = 0.f);
    /** Soft: over how much of the height its edge fades. */
    void Disc(float X, float Y, float Rx, float Ry, const FLinearColor& Ink, float Soft = 0.f);
    void Ring(float X, float Y, float R, float Pen, const FLinearColor& Ink);
    void Line(float X0, float Y0, float X1, float Y1, float Pen, const FLinearColor& Ink);
    /** Points round (0,0), Size tall for one unit, put down at X, Y. Smooth: a curve through them. */
    void Path(TConstArrayView<FVector2f> Points, float X, float Y, float Size, float Pen, const FLinearColor& Ink, bool bSmooth = true, bool bClosed = false);
    void Shape(TConstArrayView<FVector2f> Points, float X, float Y, float Size, const FLinearColor& Ink, bool bSmooth = true, float Turn = 0.f);
    /** A bent glass tube that shines: its colour, and nearly white along the middle. */
    void Tube(TConstArrayView<FVector2f> Points, float X, float Y, float Size, float Pen, const FLinearColor& Ink, bool bSmooth = true, bool bClosed = false);
    void Word(const FPalmLetters& From, const TCHAR* Text, float X0, float Y0, float X1, float Y1, const FLinearColor& Ink, bool bStretch = false, float Turn = 0.f);
    /** Cuts a round hole. */
    void Hole(float X, float Y, float Rx, float Ry);
    /** Brighter and darker in spots of that size. */
    void Grain(float Much, float Size, uint32 Seed);
    /** Times this at the top and that at the bottom. */
    void Shade(float Top, float Low);
    /** Darker towards the edges. */
    void Corners(float Much);
    /** Eats at the edges, as of an old bill on a wall. */
    void Tear(float Much, uint32 Seed);
    /** Any shape there is: Sd says how far a point of the cell is outside it, Ink what colour it has there, both in pixels from the corner of the cell. */
    template <typename FSd, typename FInk> void Put(float X0, float Y0, float X1, float Y1, float Soft, FSd&& Sd, FInk&& Ink);

    static float Noise(float X, float Y, uint32 Seed);
    static float Clouds(float X, float Y, uint32 Seed);

    const float& Across() const { return W; }
    const float& Down() const { return H; }

    /** Above 0: words drawn larger than they were cut keep a hard edge instead of a soft one. */
    float Crisp = 0.f;

private:
    void Blend(int32 X, int32 Y, const FLinearColor& Ink, float Cover);
    static TArray<FVector2f> Bend(TConstArrayView<FVector2f> Points, bool bSmooth, bool bClosed);

    FPalmPicture& On;
    FIntRect Cell;
    float W, H;
};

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
