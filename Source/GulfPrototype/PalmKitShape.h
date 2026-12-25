#pragma once

#include "CoreMinimal.h"

// What the police wear over their clothes: the shapes, made of numbers, and the one picture all of it is painted with. Everything lies in the space of the figure as it
// stands when it was made, arms held off, looking along Y with its left hand to X, in centimetres.
namespace PalmKitShape
{
    enum EPaint { Cloth, Leather, Metal, Print, Ink, Paints };        // Ink: what is printed white in the picture, but dark, for a light shirt

    struct FPoint { FVector3f P, N; FVector2f Uv; };
    struct FShape
    {
        TArray<FPoint> Points;
        TArray<int32> Corners;      // three for each triangle
        TArray<uint8> Paint;        // one for each triangle
    };

    /** Which of the measured figures this is, "M23" or "F09". INDEX_NONE: nobody measured him, he gets nothing. */
    int32 RowOf(const FString& Figure);

    void Cap(int32 Row, FShape& Into);                              // on the head
    /** Under this height, in the middle, the cap ends. */
    float CapEdge(int32 Row);
    void Helmet(int32 Row, FShape& Into);
    void Torso(int32 Row, bool bSwat, FShape& Into);                // badge and name, or the front of the vest; the word on the back
    void Sleeve(int32 Row, bool bRight, FShape& Into);
    void Belt(int32 Row, FShape& Into);                             // with all that hangs on it

    constexpr int32 PictureSize = 512;
    /** Alpha is where something is printed. */
    void Picture(TArray<FColor>& Dots);
}
