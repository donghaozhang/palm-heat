#include "PalmPaper.h"

#include "Application/SlateApplicationBase.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "TextureResource.h"

namespace
{
// The game's own canvas draws them, and the picture is read back.
bool WhiteOnBlack(UWorld& World, TConstArrayView<const TCHAR*> Words, FIntPoint LineSize, TArray<FColor>& Raw)
{
    if (!FApp::CanEverRender() || !FSlateApplicationBase::IsInitialized() || !GEngine || Words.Num() == 0) return false;
    const FIntPoint Size(LineSize.X, LineSize.Y * Words.Num());
    UTextureRenderTarget2D* const Board = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
    Board->RenderTargetFormat = RTF_RGBA8;
    Board->ClearColor = FLinearColor::Black;
    Board->bAutoGenerateMips = false;
    Board->InitAutoFormat(Size.X, Size.Y);
    Board->UpdateResourceImmediate(true);

    static const TSharedPtr<const FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None, FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-BoldCondensed.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    UCanvas* Canvas = nullptr;
    FVector2D CanvasSize(0., 0.);
    FDrawToRenderTargetContext Context;
    UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(&World, Board, Canvas, CanvasSize, Context);
    if (Canvas)
    {
        const TSharedRef<FSlateFontMeasure> Measure = FSlateApplicationBase::Get().GetRenderer()->GetFontMeasureService();
        for (int32 I = 0; I < Words.Num(); ++I)
        {
            // Capitals are .711 of the letter size high and begin .216 below its top.
            const FString Text(Words[I]);
            float Em = LineSize.Y * .56f / .711f;
            const double Wide = Measure->Measure(Text, FSlateFontInfo(Font, Em * .75f)).X;
            if (Wide > LineSize.X * .9) Em *= float(LineSize.X * .9 / Wide);
            const FSlateFontInfo Info(Font, Em * .75f);
            const FVector2D At((LineSize.X - Measure->Measure(Text, Info).X) * .5, LineSize.Y * (I + .5) - Em * (.711 * .5 + .216));
            FCanvasTextItem Item(At, FText::FromString(Text), Info, FLinearColor::White);
            Item.Font = GEngine->GetMediumFont();
            Canvas->DrawItem(Item);
        }
    }
    UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(&World, Context);

    FTextureRenderTargetResource* const Resource = Board->GameThread_GetRenderTargetResource();
    FReadSurfaceDataFlags Flags(RCM_UNorm);
    Flags.SetLinearToGamma(false);
    const bool bRead = Resource && Resource->ReadPixels(Raw, Flags, FIntRect(0, 0, Size.X, Size.Y)) && Raw.Num() == Size.X * Size.Y;
    Board->ReleaseResource();
    return bRead;
}
}

bool FPalmPaper::Letters(UWorld& World, TConstArrayView<const TCHAR*> Words, FIntPoint LineSize, TArray<uint8>& Out)
{
    TArray<FColor> Raw;
    if (!WhiteOnBlack(World, Words, LineSize, Raw)) return false;
    Out.SetNumUninitialized(Raw.Num());
    for (int32 I = 0; I < Raw.Num(); ++I) Out[I] = Raw[I].R;
    return true;
}

bool FPalmPaper::Draw(UWorld& World, TConstArrayView<FPalmPaperLine> Lines, FIntPoint LineSize)
{
    TArray<const TCHAR*> Words;
    for (const FPalmPaperLine& Line : Lines) Words.Add(*Line.Text);
    TArray<FColor> Raw;
    if (!WhiteOnBlack(World, Words, LineSize, Raw)) return false;
    const FIntPoint Size(LineSize.X, LineSize.Y * Lines.Num());

    Picture = MakeShared<FPicture, ESPMode::ThreadSafe>();
    Picture->Size = Size;
    TArray<TPair<FLinearColor, FLinearColor>> Colours;
    for (const FPalmPaperLine& Line : Lines) Colours.Emplace(Line.Paper, Line.Ink);
    Work = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Into = Picture, Raw = MoveTemp(Raw), Colours = MoveTemp(Colours), Size, High = LineSize.Y]()
    {
        TArray<FColor>& First = Into->Mips.AddDefaulted_GetRef();
        First.SetNumUninitialized(Raw.Num());
        const int32 Inset = FMath::Max(2, High / 14), Border = FMath::Max(2, High / 32);
        for (int32 Line = 0; Line < Colours.Num(); ++Line)
        {
            FColor Shades[256];
            for (int32 I = 0; I < 256; ++I)
            {
                FLinearColor Mixed = FMath::Lerp(Colours[Line].Key, Colours[Line].Value, I / 255.f);
                Mixed.A = 1.f;
                Shades[I] = Mixed.GetClamped().ToFColorSRGB();
            }
            for (int32 Y = 0; Y < High; ++Y)
                for (int32 X = 0; X < Size.X; ++X)
                {
                    const int32 Edge = FMath::Min(FMath::Min(X, Size.X - 1 - X), FMath::Min(Y, High - 1 - Y)), At = (Line * High + Y) * Size.X + X;
                    First[At] = Shades[Edge >= Inset && Edge < Inset + Border ? 255 : Raw[At].R];
                }
        }
        for (FIntPoint Now = Size; Now.X > 1 || Now.Y > 1; )
        {
            const FIntPoint Next(FMath::Max(1, Now.X / 2), FMath::Max(1, Now.Y / 2));
            TArray<FColor> Small;
            Small.SetNumUninitialized(Next.X * Next.Y);
            const TArray<FColor>& Big = Into->Mips.Last();
            for (int32 Y = 0; Y < Next.Y; ++Y)
                for (int32 X = 0; X < Next.X; ++X)
                {
                    int32 R = 2, G = 2, B = 2;
                    for (int32 K = 0; K < 4; ++K)
                    {
                        const FColor& C = Big[FMath::Min(Y * 2 + (K >> 1), Now.Y - 1) * Now.X + FMath::Min(X * 2 + (K & 1), Now.X - 1)];
                        R += C.R; G += C.G; B += C.B;
                    }
                    Small[Y * Next.X + X] = FColor(uint8(R / 4), uint8(G / 4), uint8(B / 4), 255);
                }
            Into->Mips.Add(MoveTemp(Small));
            Now = Next;
        }
    });
    return true;
}

UTexture2D* FPalmPaper::Finish()
{
    if (!Picture || !IsReady()) return nullptr;
    UTexture2D* const Made = Texture(Picture->Size, Picture->Mips);
    if (Made) Picture.Reset();
    return Made;
}

UTexture2D* FPalmPaper::Texture(FIntPoint Size, TConstArrayView<TArray<FColor>> Mips, bool bSlanting)
{
    UTexture2D* const Texture = Mips.Num() ? UTexture2D::CreateTransient(Size.X, Size.Y, PF_B8G8R8A8) : nullptr;
    if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Texture->SRGB = true;
    Texture->NeverStream = true;
    Texture->Filter = bSlanting ? TextureFilter::TF_Default : TextureFilter::TF_Trilinear;
    Texture->AddressX = TextureAddress::TA_Clamp;
    Texture->AddressY = TextureAddress::TA_Clamp;
    for (int32 M = 0; M < Mips.Num(); ++M)
    {
        const TArray<FColor>& From = Mips[M];
        if (M > 0) Texture->GetPlatformData()->Mips.Add(new FTexture2DMipMap(FMath::Max(1, Size.X >> M), FMath::Max(1, Size.Y >> M), 1));
        FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[M];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        if (M > 0) Data = Mip.BulkData.Realloc(From.Num() * sizeof(FColor));
        FMemory::Memcpy(Data, From.GetData(), From.Num() * sizeof(FColor));
        Mip.BulkData.Unlock();
    }
    Texture->UpdateResource();
    return Texture;
}

UMaterialInstanceDynamic* FPalmPaper::Skin(UObject* Outer, UTexture2D* Picture, float Glow)
{
    UMaterialInterface* const Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked"));
    UMaterialInstanceDynamic* const Paint = Base && Picture ? UMaterialInstanceDynamic::Create(Base, Outer) : nullptr;
    if (!Paint) return nullptr;
    Paint->SetTextureParameterValue(TEXT("SlateUI"), Picture);
    Paint->SetVectorParameterValue(TEXT("TintColorAndOpacity"), FLinearColor(Glow, Glow, Glow, 1.f));
    Paint->SetScalarParameterValue(TEXT("OpacityFromTexture"), 1.f);
    Paint->SetVectorParameterValue(TEXT("BackColor"), FLinearColor(0.f, 0.f, 0.f, 0.f));
    return Paint;
}
