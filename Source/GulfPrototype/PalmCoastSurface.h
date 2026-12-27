#pragma once

#include "CoreMinimal.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"

// CC0 scans, with source URLs and checksums in docs/coast-surfaces.zh.md.
// CPU samples only during construction of existing atlases. No new draw
// calls, extra mesh layers or texture fetches in the running game.
namespace PalmCoastSurface
{
constexpr int32 Input = 1024;
inline uint8 Byte(float F) { return uint8(FMath::Clamp(F + .5f, 0.f, 255.f)); }

// Raw byte values, including data maps. Avoid gamma conversions on ARM
// and normals. The colour atlas itself is sampled as sRGB by the renderer.
struct FMaps
{
    FImage Colour, Normal, Arm;

    bool Read(const TCHAR* Name, const TCHAR* Albedo = TEXT("diff"))
    {
        const FString Root = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/Coast");
        auto Fetch = [&](FImage& Out, const TCHAR* Map)
        {
            const FString File = Root / FString::Printf(TEXT("%s_%s_1k.jpg"), Name, Map);
            if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File, Out)) return false;
            if (Out.SizeX != Input || Out.SizeY != Input || Out.NumSlices != 1) return false;
            if (Out.Format != ERawImageFormat::BGRA8)
                Out.ChangeFormat(ERawImageFormat::BGRA8, Out.GammaSpace);
            return Out.Format == ERawImageFormat::BGRA8 && Out.AsBGRA8().Num() == Input*Input;
        };
        return Fetch(Colour, Albedo) && Fetch(Normal, TEXT("nor_dx")) && Fetch(Arm, TEXT("arm"));
    }

    // A box filter for the 2:1 reduction. The margin also permits a
    // shifted read through either edge of a seamless source.
    static FVector3f Mean(const FImage& Img, int32 X, int32 Y)
    {
        const int32 X0 = X & (Input - 1), X1 = (X + 1) & (Input - 1);
        const int32 A = (Y & (Input - 1))*Input, B = ((Y + 1) & (Input - 1))*Input;
        const auto Data = Img.AsBGRA8();
        const FColor& P = Data[A+X0];
        const FColor& Q = Data[A+X1];
        const FColor& R = Data[B+X0];
        const FColor& S = Data[B+X1];
        return FVector3f(P.R+Q.R+R.R+S.R, P.G+Q.G+R.G+S.G, P.B+Q.B+R.B+S.B) * .25f;
    }
};

inline FColor PackNormal(float X, float Y, float Z = 127.f)
{
    const FVector3f N = FVector3f(X, Y, FMath::Max(12.f, Z)).GetSafeNormal();
    return FColor(Byte(127.5f + N.X*127.f), Byte(127.5f + N.Y*127.f), Byte(127.5f + N.Z*127.f), 255);
}

// The cooked Palm material expects metal, occlusion, unused, gloss.
inline FColor Response(const FVector3f& Arm, float GlossBias, float Occlusion)
{
    return FColor(Byte(Arm.Z), Byte(255.f + (Arm.X-255.f)*Occlusion), 0, Byte(255.f-Arm.Y+GlossBias));
}
}
