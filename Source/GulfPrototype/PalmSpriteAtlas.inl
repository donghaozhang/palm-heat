namespace PalmSprites
{
enum class EInk { Original, Text, Star, Glass, Dial, Heading, RedRim };

struct FSprite
{
    const TCHAR* Name;
    int32 Width, Height;
    int32 Left, Top;
    int32 ImageWidth, ImageHeight;
    EInk Ink;
    bool bFilm = false;     // only the film's HUD draws it
};

static constexpr FSprite Layout[] = {
    {TEXT("dasharc"), 1200, 1200, 968, 515, 204, 367, EInk::Original},
    {TEXT("dashcar"), 72, 68, -2, -4, 76, 76, EInk::Original},
    {TEXT("dashface"), 1200, 1200, -30, -30, 1260, 1260, EInk::Dial},
    {TEXT("dashgun1"), 944, 284, 279, 7, 386, 289, EInk::Text},
    {TEXT("dashgun2"), 944, 284, 256, 7, 408, 272, EInk::Text},
    {TEXT("dashgun3"), 944, 284, 143, 20, 635, 270, EInk::Text},
    {TEXT("dashgun4"), 944, 284, 34, -47, 878, 375, EInk::Text},
    {TEXT("dashgun5"), 944, 284, 7, -54, 933, 397, EInk::Text},
    {TEXT("dashgun6"), 944, 284, -27, -68, 993, 422, EInk::Text},
    {TEXT("dashmotor"), 76, 72, -3, -8, 81, 81, EInk::Original},
    {TEXT("dashneedle"), 1200, 1200, 689, 518, 412, 165, EInk::Original},
    {TEXT("dashpill"), 392, 224, -17, -6, 426, 236, EInk::Glass},
    {TEXT("dashthrow"), 128, 144, -14, -4, 154, 152, EInk::Original},
    {TEXT("hud_actions"), 1104, 288, -17, -89, 1145, 458, EInk::Glass},
    {TEXT("hud_avenue"), 1288, 356, -37, -111, 1373, 583, EInk::Text, true},
    {TEXT("hud_bonus1"), 1166, 324, -22, -81, 1216, 498, EInk::Glass, true},
    {TEXT("hud_bonus2"), 1768, 324, -48, -218, 1875, 775, EInk::Glass, true},
    {TEXT("hud_bonus3"), 1812, 324, -50, -228, 1923, 794, EInk::Glass, true},
    {TEXT("hud_dim"), 232, 232, 6, 11, 221, 224, EInk::Star},
    {TEXT("hud_dot"), 24, 24, -1, -1, 26, 26, EInk::Original, true},
    {TEXT("hud_hotel"), 1288, 356, -19, -8, 903, 381, EInk::Text, true},
    {TEXT("hud_lane"), 1288, 356, -26, -64, 1146, 487, EInk::Text, true},
    {TEXT("hud_lit"), 232, 232, -10, -6, 252, 250, EInk::Original},
    {TEXT("hud_note0"), 1442, 352, -31, -131, 1513, 631, EInk::Glass, true},
    {TEXT("hud_note1"), 1740, 352, -43, -197, 1837, 762, EInk::Glass, true},
    {TEXT("hud_note2"), 1436, 352, -30, -128, 1505, 624, EInk::Glass, true},
    {TEXT("hud_note3"), 1654, 352, -39, -180, 1743, 730, EInk::Glass, true},
    {TEXT("hud_note4"), 1344, 352, -26, -108, 1404, 584, EInk::Glass, true},
    {TEXT("hud_points"), 600, 210, -24, -27, 653, 279, EInk::Text, true},
    {TEXT("hud_progress"), 1400, 144, -36, -195, 1473, 524, EInk::Original, true},
    {TEXT("hud_say0"), 1052, 88, -42, -185, 1099, 467, EInk::Original, true},
    {TEXT("hud_say1"), 1350, 88, -50, -248, 1419, 599, EInk::Original, true},
    {TEXT("hud_say2"), 1046, 88, -39, -176, 1086, 457, EInk::Original, true},
    {TEXT("hud_say3"), 1264, 88, -48, -229, 1327, 556, EInk::Original, true},
    {TEXT("hud_say4"), 954, 88, -37, -166, 990, 421, EInk::Original, true},
    {TEXT("hud_shield"), 52, 60, -1, 2, 56, 61, EInk::Original},
    {TEXT("hud_shield_light"), 52, 60, -2, 2, 56, 61, EInk::Original},
    {TEXT("hud_speaking"), 1104, 288, -34, -90, 1162, 470, EInk::Glass, true},
    {TEXT("hud_wallet"), 196, 210, 0, 15, 199, 203, EInk::Text},
    {TEXT("hud_weather"), 480, 210, -14, 5, 511, 219, EInk::Text},
    {TEXT("maparrow"), 404, 502, -18, -39, 439, 579, EInk::Heading},
    {TEXT("mapbar"), 96, 96, -4, -4, 104, 104, EInk::Original, true},
    {TEXT("mapbasket"), 96, 96, -4, -4, 104, 104, EInk::Original, true},
    {TEXT("mapblue"), 184, 184, -8, -8, 200, 200, EInk::Original},
    {TEXT("mapcafe"), 96, 96, -4, -4, 104, 104, EInk::Original, true},
    {TEXT("mapcar"), 96, 96, -4, -4, 104, 104, EInk::Original},
    {TEXT("mapgas"), 96, 96, -4, -4, 104, 104, EInk::Original, true},
    {TEXT("mapnorth"), 96, 96, -4, -4, 104, 104, EInk::Original},
    {TEXT("mappanel"), 1588, 956, -129, -41, 1846, 1037, EInk::Glass},
    {TEXT("mapred"), 184, 184, -8, -8, 200, 200, EInk::Original},
    {TEXT("maprim"), 1588, 956, -130, -41, 1847, 1038, EInk::Original},
    {TEXT("maprimblue"), 1588, 956, -130, -41, 1846, 1038, EInk::Original},
    {TEXT("maprimred"), 1588, 956, -129, -41, 1845, 1037, EInk::RedRim},
    {TEXT("mapshop"), 96, 96, -4, -4, 104, 104, EInk::Original, true},
    {TEXT("maptools"), 164, 956, -196, -37, 559, 1032, EInk::Original},
};

static FColor Composite(FColor Pixel, const FSprite& Sprite, int32 X, int32 Y)
{
    const float Brightness = FMath::Max3(Pixel.R, Pixel.G, Pixel.B);
    float Opacity = 1.f;
    switch (Sprite.Ink)
    {
    case EInk::RedRim:
        Opacity = FMath::SmoothStep(16.f, 96.f, float(Pixel.R) - Pixel.G);
        break;
    case EInk::Heading:
        Opacity = FMath::SmoothStep(.18f, .7f, float(Y) / Sprite.Height);
        break;
    case EInk::Dial:
    {
        const float Radius = FVector2f(X - Sprite.Width * .5f, Y - Sprite.Height * .5f).Size();
        const float Vignette = 1.f - FMath::SmoothStep(.37f, .48f, Radius / Sprite.Width);
        Opacity = FMath::Lerp(.83f * Vignette, 1.f, FMath::SmoothStep(65.f, 140.f, Brightness));
        break;
    }
    case EInk::Glass:
        Opacity = .83f + .17f * FMath::SmoothStep(65.f, 180.f, Brightness);
        break;
    case EInk::Text:
    case EInk::Star:
        if (Brightness < 98.f)
        {
            const bool Matte = Pixel.G > int32(Pixel.R) + 4;
            Opacity = Matte ? .08f : .60f;
            Pixel.R = 10;
            Pixel.G = 13;
            Pixel.B = 21;
        }
        if (Sprite.Ink == EInk::Star) Opacity *= .86f;
        break;
    case EInk::Original:
        break;
    }
    Pixel.A = uint8(FMath::RoundToInt(Pixel.A * Opacity));
    return Pixel;
}

/** Reads a picture, cuts it to its frame and sets its opacity. On any thread, once the ImageWrapper module is loaded. */
static bool Cook(const FString& Directory, const FSprite& Sprite, FImage& Canvas)
{
    const FString Path = Directory / (FString(Sprite.Name) + TEXT(".png"));
    FImage Input;
    if (!FImageUtils::LoadImage(*Path, Input)) return false;

    FImage Resized(Sprite.ImageWidth, Sprite.ImageHeight, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
    using FImageCore::EResizeImageFilter;
    FImageCore::ResizeImage(Input, Resized, EResizeImageFilter::AdaptiveSharp | EResizeImageFilter::Flag_AlphaWeighted);

    Canvas.Init(Sprite.Width, Sprite.Height, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
    FMemory::Memzero(Canvas.RawData.GetData(), Canvas.RawData.Num());
    const int32 Left = FMath::Max(0, Sprite.Left);
    const int32 Right = FMath::Min(Sprite.Width, Sprite.Left + Sprite.ImageWidth);
    const int32 Bottom = FMath::Min(Sprite.Height, Sprite.Top + Sprite.ImageHeight);
    for (int32 Y = FMath::Max(0, Sprite.Top); Y < Bottom; ++Y)
    {
        const auto* InputRow = static_cast<const FColor*>(Resized.GetPixelPointer(Left - Sprite.Left, Y - Sprite.Top));
        auto* OutputRow = static_cast<FColor*>(Canvas.GetPixelPointer(Left, Y));
        for (int32 X = Left; X < Right; ++X)
        {
            OutputRow[X - Left] = Composite(InputRow[X - Left], Sprite, X, Y);
        }
    }
    return true;
}

static UTexture2D* Load(const FString& Directory, const FSprite& Sprite)
{
    FImage Canvas;
    return Cook(Directory, Sprite, Canvas) ? FImageUtils::CreateTexture2DFromImage(Canvas) : nullptr;
}
}
