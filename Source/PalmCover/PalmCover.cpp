#include "PalmCover.h"

#include "Brushes/SlateDynamicImageBrush.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreMisc.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "MoviePlayer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogPalmCover, Display, All);

namespace
{

// Kept between the two widgets, so that the file is read once.
TSharedPtr<FSlateDynamicImageBrush> GPicture;

// The size everything below is laid out in: the picture's own shape. The whole of it is then scaled to fill the window.
constexpr double PictureWide = 1360., PictureHigh = 768.;
constexpr double WordsLeft = 126., WordsTop = 622., BarsTop = 662.;     // under the title, and clear of the edge a wide window cuts off

const FSlateBrush* Picture()
{
    if (!GPicture)
    {
        const double Began = FPlatformTime::Seconds();
        const FString Path = FPaths::ProjectDir() / TEXT("docs/palm-heat.png");
        FImage Read;
        if (FImageUtils::LoadImage(*Path, Read))
        {
            Read.ChangeFormat(ERawImageFormat::BGRA8, EGammaSpace::sRGB);
            GPicture = FSlateDynamicImageBrush::CreateWithImageData(TEXT("PalmHeatCover"), FVector2D(Read.SizeX, Read.SizeY), TArray<uint8>(Read.RawData));
        }
        UE_LOG(LogPalmCover, Display, TEXT("PALM_COVER picture=%d size=%dx%d ms=%.0f"), GPicture ? 1 : 0, Read.SizeX, Read.SizeY, 1000. * (FPlatformTime::Seconds() - Began));
    }
    return GPicture.Get();
}

bool Chinese()
{
    // The same place PalmText keeps it in: this module is up long before that one.
    FString Language(TEXT("zh"));
    if (GConfig) GConfig->GetString(TEXT("PalmHeat.Interface"), TEXT("Language"), Language, GGameUserSettingsIni);
    FParse::Value(FCommandLine::Get(), TEXT("-PalmLang="), Language);
    return !Language.StartsWith(TEXT("en"));
}

FSlateFontInfo Letters(int32 Size)
{
    const TSharedRef<FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("PalmHeat/Fonts/BarlowCondensed-SemiBold.ttf"),
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    FTypeface& Han = Font->FallbackTypeface.Typeface;
    const FString Bold(TEXT("/System/Library/Fonts/Hiragino Sans GB.ttc"));      // face 2 of the file is W6
    if (PLATFORM_MAC && IFileManager::Get().FileExists(*Bold)) Han.Fonts.Emplace_GetRef(FName(NAME_None)).Font = FFontData(Bold, EFontHinting::Default, EFontLoadingPolicy::LazyLoad, 2);
    else Han.AppendFont(NAME_None, FPaths::EngineContentDir() / TEXT("Slate/Fonts/DroidSansFallback.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    return FSlateFontInfo(Font, Size);
}

class FPalmCoverModule : public IModuleInterface
{
public:
    virtual void StartupModule() override
    {
        // Only a game being played: the editor and commandlets have no window of ours to cover.
        if (!IsRunningGame() || IsRunningCommandlet() || !IsMoviePlayerEnabled() || !PalmCover::Wanted()) return;
        Asked = GetMoviePlayer()->OnPrepareLoadingScreen().AddStatic(&FPalmCoverModule::Prepare);
    }

    virtual void ShutdownModule() override { GPicture.Reset(); }

private:
    static void Prepare()
    {
        FLoadingScreenAttributes Screen;
        Screen.WidgetLoadingScreen = PalmCover::Make();
        Screen.bAutoCompleteWhenLoadingCompletes = true;
        Screen.bMoviesAreSkippable = false;
        GetMoviePlayer()->SetupLoadingScreen(Screen);
    }

    FDelegateHandle Asked;
};

}

bool PalmCover::Wanted()
{
    int32 Asked = FCString::Strifind(FCommandLine::Get(), TEXT("-PalmPlaytest=")) ? 0 : 1;
    FParse::Value(FCommandLine::Get(), TEXT("-PalmCover="), Asked);
    return Asked != 0;
}

void PalmCover::Done()
{
    GPicture.Reset();
}

TSharedRef<SWidget> PalmCover::Make()
{
    const FLinearColor Cream(.99f, .92f, .72f), Coral(.99f, .39f, .24f);        // the interface's own
    const TSharedRef<SConstraintCanvas> Page = SNew(SConstraintCanvas)
        + SConstraintCanvas::Slot().Anchors(FAnchors(0.f, 0.f, 1.f, 1.f)).Offset(FMargin(0.f))
        [
            SNew(SImage).Image(Picture())
        ]
        + SConstraintCanvas::Slot().Anchors(FAnchors(0.f, 0.f)).Alignment(FVector2D::ZeroVector).AutoSize(true).Offset(FMargin(WordsLeft, WordsTop, 0.f, 0.f))
        [
            SNew(STextBlock).Font(Letters(17)).ColorAndOpacity(Cream).Text(FText::FromString(Chinese() ? TEXT("正在载入城市") : TEXT("Loading the city")))
        ];
    for (int32 Bar = 0; Bar < 5; ++Bar)
    {
        Page->AddSlot().Anchors(FAnchors(0.f, 0.f)).Alignment(FVector2D::ZeroVector).Offset(FMargin(WordsLeft + Bar * 24., BarsTop, 16.f, 5.f))
        [
            SNew(SImage).Image(FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"))).ColorAndOpacity_Lambda([Bar, Cream, Coral]
            {
                return FSlateColor(int32(FPlatformTime::Seconds() * 3.) % 5 == Bar ? Coral : FLinearColor(Cream.R, Cream.G, Cream.B, .26f));
            })
        ];
    }

    return SNew(SOverlay)
        + SOverlay::Slot()
        [
            SNew(SImage).Image(FCoreStyle::Get().GetBrush(TEXT("BlackBrush")))
        ]
        + SOverlay::Slot()
        [
            // A window of another shape loses some of the right or a little of the top and the bottom: never the title.
            SNew(SScaleBox).Stretch(EStretch::ScaleToFill).HAlign(HAlign_Left).VAlign(VAlign_Center)
            [
                SNew(SBox).WidthOverride(PictureWide).HeightOverride(PictureHigh)
                [
                    Page
                ]
            ]
        ];
}

IMPLEMENT_MODULE(FPalmCoverModule, PalmCover)
