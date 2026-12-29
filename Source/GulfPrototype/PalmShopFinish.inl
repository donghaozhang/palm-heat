// Grain and mortar are modulated into the existing procedurally painted
// surfaces, preserving each neighbourhood's palette, trim and shop names.
// The image lives only on the atlas worker. No extra material per shop.
namespace PalmShopFinish
{
struct FFacing
{
    static constexpr int32 Span=128, Count=8;
    FImage Sheet;
    int32 Mean[Count]{};

    static int32 Light(FColor Pixel)
    {
        return (54*int32(Pixel.R)+183*int32(Pixel.G)+19*int32(Pixel.B)+128)>>8;
    }

    bool Read()
    {
        const FString File=FPaths::ProjectDir()/TEXT("Resources/PalmDetail/ShopDepth/Frontage.png");
        if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File,Sheet) ||
            Sheet.SizeX!=Span*Count || Sheet.SizeY!=Span || Sheet.NumSlices!=1) return false;
        if (Sheet.Format!=ERawImageFormat::BGRA8)
            Sheet.ChangeFormat(ERawImageFormat::BGRA8,EGammaSpace::sRGB);
        const auto Cells=Sheet.AsBGRA8();
        if (Cells.Num()!=Span*Span*Count) return false;
        for (int32 I=0; I<Count; ++I)
        {
            int32 Sum=0;
            for (int32 V=0; V<Span; ++V)
                for (int32 U=0; U<Span; ++U) Sum+=Light(Cells[(V*Count+I)*Span+U]);
            Mean[I]=Sum/(Span*Span);
        }
        return true;
    }

    bool Finish(FPalmPicture& Page, FIntRect To, EPalmPic Kind, int32 Which)
    {
        // In Worn order. Quarter-sawn stock follows the board direction.
        static constexpr int32 Sample[] = {7,7,1,2,7,5,7,7,7,6,3,4};
        static_assert(UE_ARRAY_COUNT(Sample)==PalmShopArt::Walls);
        const bool bBrick=Kind==EPalmPic::Pattern && Which==PalmShopArt::Bricks;
        if ((!bBrick && (Kind!=EPalmPic::Worn || Which<0 || Which>=PalmShopArt::Walls)) ||
            To.Width()!=Span || To.Height()!=Span || To.Min.X<0 || To.Min.Y<0 ||
            To.Max.X>Page.Wide || To.Max.Y>Page.High) return false;
        const int32 Id=bBrick ? 0 : Sample[Which];
        const bool bAcross=Id==7 && (Which==6 || Which==7);
        const auto Source=Sheet.AsBGRA8();
        const int32 Weight=Id==7 ? 179 : bBrick ? 160 : 232;
        for (int32 Y=0; Y<Span; ++Y)
            for (int32 X=0; X<Span; ++X)
            {
                const int32 U=bAcross ? Y : X, V=bAcross ? X : Y;
                const FColor Px=Source[(V*Count+Id)*Span+U];
                const int32 Lum=Light(Px);
                const int32 Gain=FMath::Clamp(256+Weight*(Lum-Mean[Id])/(12+Mean[Id]),108,368);
                FColor& Old=Page.Px[(To.Min.Y+Y)*Page.Wide+To.Min.X+X];
                const auto Coat=[&](uint8 C, uint8 Mineral)
                {
                    const int32 Tint=(int32(Mineral)-Lum)*(bBrick ? 24 : 9);
                    return uint8(FMath::Clamp((int32(C)*Gain+Tint+128)/256,0,255));
                };
                Old=FColor(Coat(Old.R,Px.R),Coat(Old.G,Px.G),Coat(Old.B,Px.B),Old.A);
            }
        return true;
    }
};
}
