#pragma once

#include "PalmBrush.h"
#include "PalmWallPlan.h"

// What grows behind a garden wall and hangs over it into the street: a mound of flowers on its top, and long sprays that stick out of that. It is made of cards, each with
// a handful of flowers or leaves on it; their corners look the way the whole mound does there, so that it is lit as one bush and not as a heap of paper. Plain
// arithmetic, for the background. Places are given as one sees them who stands before the wall: to the right from its left end, up from the ground, and out towards him.
struct FPalmVine
{
    static constexpr int32 Side = 2048;         // of the sheet: four by four cells
    static constexpr int32 Cells = 16;
    static constexpr float Clip = .4f;          // of the alpha that much is needed to be seen

    struct FCorner { FVector3f P, N; FVector2f Uv; float Free = 0.f, Light = 1.f, Own = 0.f; };      // Free: how far the wind moves it; Own: of its card, for the beat

    float R = 0.f, Wide = 400.f, Up = 40.f, Down = 80.f, Out = 34.f;
    int32 Kind = 0, Seed = 0;

    /** One of the cells, and which way its leaves lean: that picture is half as large. */
    static void Paint(FPalmPicture& Whole, FPalmPicture& Lean, int32 Cell);
    /** From afar a leaf is smaller than a point, and half of them would be gone: in the smaller copies as much has to be left as in the first. */
    static void Keep(TArray<TArray<FColor>>& Copies);
    /** Where they hang on this wall, the same whichever way its street is cut into walls; Top: how high it is with its cap; Clear: what should not disappear behind them. */
    static TArray<FPalmVine> Of(const FPalmWallStretch& On, float Top, int32 Line, float Much, TConstArrayView<FPalmWallBox> Clear);
    /** What it hides of the wall. */
    FPalmWallBox Box(float Top) const { return {R - Wide * .46f, Top - Down * .95f, R + Wide * .46f, Top}; }
    /** Four corners a card, clockwise for whoever looks at it. What has fallen from it lies on the ground before it, if that is known. */
    void Grow(TArray<FCorner>& To, const FPalmWallStretch& On, float Top) const;
};
