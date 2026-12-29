#pragma once

#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"

// Original flat artwork. Copy it into each existing shop atlas on its
// worker, before downsampling. No extra material, draw or resident map.
// Decode locally: either shop may start first, or both may run together.
namespace PalmShopPrints
{
struct FSheet
{
    static constexpr int32 Wide = 1024, High = 944;
    FImage Page;

    bool Open()
    {
        const FString Name = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/ShopDepth/Prints.jpg");
        if (!FPaths::FileExists(Name) || !FImageUtils::LoadImage(*Name, Page) ||
            Page.SizeX != Wide || Page.SizeY != High || Page.NumSlices != 1) return false;
        if (Page.Format != ERawImageFormat::BGRA8) Page.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
        return Page.AsBGRA8().Num() == Wide * High;
    }

    bool Put(TArray<FColor>& Into, int32 Pitch, const FIntRect& To, int32 X, int32 Y)
    {
        const int32 W = To.Width(), H = To.Height();
        if (W < 1 || H < 1 || X < 0 || Y < 0 || X + W > Wide || Y + H > High ||
            To.Min.X < 0 || To.Min.Y < 0 || To.Max.X > Pitch || To.Max.Y * Pitch > Into.Num()) return false;
        const FColor* Pixels = Page.AsBGRA8().GetData();
        for (int32 Row = 0; Row < H; ++Row)
            FMemory::Memcpy(Into.GetData() + (To.Min.Y + Row) * Pitch + To.Min.X,
                Pixels + (Y + Row) * Wide + X, W * sizeof(FColor));
        return true;
    }

    bool Label(TArray<FColor>& Into, int32 Pitch, const FIntRect& To, int32 I)
    {
        return I >= 0 && I < 16 && To.Width() == 64 && To.Height() == 64 &&
            Put(Into, Pitch, To, 512 + 64 * (I % 8), 576 + 64 * (I / 8));
    }
};
}
