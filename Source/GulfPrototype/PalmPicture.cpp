#include "PalmPicture.h"

#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/Paths.h"
#include "TextureResource.h"

bool PalmPicture::Read(const FString& Name, TArray<FColor>& Dots, int32& W, int32& H)
{
    const FString Path = FPaths::ProjectDir() / TEXT("Resources/PalmDetail") / Name + TEXT(".png");
    FImage Image;
    if (!FPaths::FileExists(Path) || !FImageUtils::LoadImage(*Path, Image)) return false;
    if (Image.Format != ERawImageFormat::BGRA8) Image.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
    W = Image.SizeX;
    H = Image.SizeY;
    const TArrayView64<FColor> All = Image.AsBGRA8();
    if (W < 1 || H < 1 || All.Num() < int64(W) * H) return false;
    Dots.SetNumUninitialized(W * H);
    FMemory::Memcpy(Dots.GetData(), All.GetData(), SIZE_T(W) * H * sizeof(FColor));
    return true;
}

void PalmPicture::Shrink(TArray<FColor> Dots, int32 W, int32 H, EUse Use, FSizes& Out, float Cut)
{
    Out = FSizes();
    if (W < 1 || H < 1 || Dots.Num() < W * H) return;
    Out.W = W;
    Out.H = H;
    Out.Use = Use;
    const int32 Edge = FMath::Clamp(FMath::RoundToInt(Cut * 255.f), 1, 254);
    double Share = 0.;          // how much of the full size is there
    if (Use == EUse::Cover)
    {
        int64 There = 0;
        for (const FColor& Dot : Dots) There += Dot.R > Edge;
        Share = double(There) / Dots.Num();
    }
    for (int32 Level = 0; ; ++Level)
    {
        TArray<uint8>& Mip = Out.Mips.AddDefaulted_GetRef();
        if (Use != EUse::Cover)
        {
            Mip.SetNumUninitialized(W * H * 4);
            FMemory::Memcpy(Mip.GetData(), Dots.GetData(), Mip.Num());
        }
        else
        {
            // The average of thin things is grey, and a cut through grey takes all or nothing. So it is made as much brighter or darker as leaves the share as it was.
            int32 Count[256] = {};
            for (int32 I = 0; I < W * H; ++I) ++Count[Dots[I].R];
            int32 At = 255;
            for (int64 Above = 0; At > 1; --At) if ((Above += Count[At]) >= Share * W * H) break;
            const float Times = Level > 0 ? FMath::Clamp((Edge + 1.f) / At, .6f, 4.f) : 1.f;
            Mip.SetNumUninitialized(W * H);
            for (int32 I = 0; I < W * H; ++I) Mip[I] = uint8(FMath::Min(255, FMath::RoundToInt(Dots[I].R * Times)));
        }
        if (W == 1 && H == 1) break;

        const int32 X2 = FMath::Max(1, W / 2), Y2 = FMath::Max(1, H / 2);
        TArray<FColor> Small;
        Small.SetNumUninitialized(X2 * Y2);
        for (int32 Y = 0; Y < Y2; ++Y)
            for (int32 X = 0; X < X2; ++X)
            {
                int32 R = 0, G = 0, B = 0, A = 0;
                for (int32 K = 0; K < 4; ++K)
                {
                    const FColor& C = Dots[FMath::Min(Y * 2 + (K >> 1), H - 1) * W + FMath::Min(X * 2 + (K & 1), W - 1)];
                    A += C.A;
                    if (Use == EUse::Colour) { R += C.R * C.R; G += C.G * C.G; B += C.B * C.B; }       // near enough to adding light
                    else { R += C.R; G += C.G; B += C.B; }
                }
                Small[Y * X2 + X] = Use == EUse::Colour
                    ? FColor(uint8(FMath::Sqrt(R * .25f) + .5f), uint8(FMath::Sqrt(G * .25f) + .5f), uint8(FMath::Sqrt(B * .25f) + .5f), uint8(A / 4))
                    : FColor(uint8((R + 2) / 4), uint8((G + 2) / 4), uint8((B + 2) / 4), uint8(A / 4));
            }
        Dots = MoveTemp(Small);
        W = X2;
        H = Y2;
    }
}

UTexture2D* PalmPicture::Make(const FSizes& From, bool bRepeat)
{
    if (From.Mips.IsEmpty()) return nullptr;
    UTexture2D* const Texture = UTexture2D::CreateTransient(From.W, From.H, From.Use == EUse::Cover ? PF_G8 : PF_B8G8R8A8);
    if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.IsEmpty()) return nullptr;
    Texture->SRGB = From.Use == EUse::Colour;
    Texture->NeverStream = true;
    Texture->AddressX = Texture->AddressY = bRepeat ? TextureAddress::TA_Wrap : TextureAddress::TA_Clamp;
    for (int32 M = 0; M < From.Mips.Num(); ++M)
    {
        if (M > 0) Texture->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, From.W >> M), FMath::Max(1, From.H >> M), 1));
        FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(From.Mips[M].Num());
        FMemory::Memcpy(Data, From.Mips[M].GetData(), From.Mips[M].Num());
        Mip.BulkData.Unlock();
    }
    Texture->UpdateResource();
    return Texture;
}
