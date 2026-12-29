#pragma once
// Near-shelf artwork for the street shops. Loaded only while painting
// their 2048-square sheet. Keep the original page for the coast shops.
namespace PalmShopClose
{
struct FCrop
{
    FIntRect Page{0,0,0,0};
    FIntRect Atlas{0,0,0,0};
    FIntRect Small{0,0,0,0};
};

static bool Crop(EPalmPic Kind, int32 I, FCrop& Out)
{
    if (Kind == EPalmPic::Paper && (I == 1 || I == 2))
    {
        const int32 X = 1536 + 256 * (I - 1);
        Out = {FIntRect((I-1)*192,0,I*192,256), FIntRect(X,192,X+192,448),
               FIntRect(576+I*96,800,672+I*96,928)};
        return true;
    }
    if (Kind == EPalmPic::Label && I >= 0 && I < 16)
    {
        const int32 U = I%8, V = I/8;
        const int32 X = I < 2 ? 288+112*I : 512+(I-2)%7*96;
        const int32 Y = I < 2 ? 336 : 256+(I-2)/7*96;
        Out = {FIntRect(U*96,256+V*96,96+U*96,352+V*96), FIntRect(X,Y,X+96,Y+96),
               FIntRect(512+64*U,576+64*V,576+64*U,640+64*V)};
        return true;
    }
    if (Kind == EPalmPic::Pack && I >= 0 && I < 8)
    {
        // The old 64-pixel label row and the clear band below it.
        const int32 X = 352+I*120, U = 384+96*(I%4), V = 128*(I/4);
        Out = {FIntRect(U,V,U+96,V+128), FIntRect(X,1920,X+96,2048),
               FIntRect(512+I*64,704,576+I*64,800)};
        return true;
    }
    return false;
}

// The shared arrangement is independent of file availability. Reject
// the entire change if a later layout moves into any reserved area.
static bool Arrange(TArray<FIntRect>& At, const int32* First, const FIntRect& Foil)
{
    const auto Overlap = [](const FIntRect& A, const FIntRect& B)
    {
        return A.Min.X < B.Max.X && A.Max.X > B.Min.X && A.Min.Y < B.Max.Y && A.Max.Y > B.Min.Y;
    };
    TArray<FIntRect> Proposed = At;
    TArray<int32, TInlineAllocator<26>> Changed;
    for (const EPalmPic Kind : {EPalmPic::Label, EPalmPic::Pack, EPalmPic::Paper})
    {
        const int32 Start = First[int32(Kind)];
        for (int32 N=Start; N<First[int32(Kind)+1]; ++N)
        {
            FCrop Place;
            if (!Crop(Kind,N-Start,Place)) continue;
            if (Place.Atlas.Max.X > PalmShopArt::Side || Place.Atlas.Max.Y > PalmShopArt::Side ||
                Place.Atlas.Width() != Place.Page.Width() || Place.Atlas.Height() != Place.Page.Height() ||
                Overlap(Place.Atlas,Foil)) return false;
            Proposed[N] = Place.Atlas;
            Changed.Add(N);
        }
    }
    if (Changed.Num() != 26) return false;
    for (const int32 A : Changed)
        for (int32 B=0; B<Proposed.Num(); ++B)
            if (A != B && Overlap(Proposed[A],Proposed[B])) return false;
    At = MoveTemp(Proposed);
    return true;
}

struct FPage
{
    FImage Pixels;
    bool bLoaded = false;

    void Open()
    {
        const FString File = FPaths::ProjectDir() / TEXT("Resources/PalmDetail/ShopDepth/Close.jpg");
        if (!FPaths::FileExists(File) || !FImageUtils::LoadImage(*File,Pixels) ||
            Pixels.SizeX != 768 || Pixels.SizeY != 448 || Pixels.NumSlices != 1) return;
        if (Pixels.Format != ERawImageFormat::BGRA8) Pixels.ChangeFormat(ERawImageFormat::BGRA8,EGammaSpace::sRGB);
        bLoaded = Pixels.AsBGRA8().Num() == 768*448;
    }

    void Copy(FPalmPicture& Out, PalmShopPrints::FSheet& Standard, const FCrop& Place)
    {
        const FIntRect& D = Place.Atlas;
        const FIntRect& S = bLoaded ? Place.Page : Place.Small;
        const FColor* Source = bLoaded ? Pixels.AsBGRA8().GetData() : Standard.Page.AsBGRA8().GetData();
        const int32 Pitch = bLoaded ? Pixels.SizeX : Standard.Page.SizeX;
        for (int32 Y=0; Y<D.Height(); ++Y)
        {
            const int32 From = (S.Min.Y + Y*S.Height()/D.Height())*Pitch + S.Min.X;
            FColor* To = Out.Px.GetData() + (D.Min.Y+Y)*Out.Wide + D.Min.X;
            if (bLoaded) FMemory::Memcpy(To,Source+From,D.Width()*sizeof(FColor));
            else for (int32 X=0; X<D.Width(); ++X) To[X]=Source[From+X*S.Width()/D.Width()];
        }
    }
};
}
