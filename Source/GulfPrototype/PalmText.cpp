#include "PalmText.h"

#include "Fonts/CompositeFont.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{
const TCHAR* const Section = TEXT("PalmHeat.Interface");
int32 GChinese = -1;

const TMap<FString, FString>& Words()
{
    // FString keys do not mind capitals, so a name is found after ToUpper() too.
    static const TMap<FString, FString> Table = {
#include "PalmTextZh.inl"
#if __has_include("PalmTextPlaces.inl")
#include "PalmTextPlaces.inl"       // names that only the measured map has
#endif
    };
    return Table;
}
}

bool PalmText::Chinese()
{
    if (GChinese < 0)
    {
        FString Language(TEXT("zh"));
        GConfig->GetString(Section, TEXT("Language"), Language, GGameUserSettingsIni);
        FParse::Value(FCommandLine::Get(), TEXT("-PalmLang="), Language);
        GChinese = Language.StartsWith(TEXT("en")) ? 0 : 1;
        UE_LOG(LogTemp, Display, TEXT("PALM_TEXT language=%s words=%d"), GChinese ? TEXT("zh") : TEXT("en"), Words().Num());
    }
    return GChinese == 1;
}

void PalmText::SetChinese(bool bOn)
{
    GChinese = bOn ? 1 : 0;
    GConfig->SetString(Section, TEXT("Language"), bOn ? TEXT("zh") : TEXT("en"), GGameUserSettingsIni);
    GConfig->Flush(false, GGameUserSettingsIni);
}

FString PalmText::T(const FString& English)
{
    if (English.IsEmpty() || !Chinese()) return English;
    if (const FString* Whole = Words().Find(English)) return *Whole;
    const int32 Cut = English.Find(TEXT(": "));
    if (Cut == INDEX_NONE) return English;
    const FString Who = English.Left(Cut), What = English.Mid(Cut + 2);
    const FString* A = Words().Find(Who);
    const FString* B = Words().Find(What);
    return A || B ? (A ? *A : Who) + TEXT("：") + (B ? *B : What) : English;
}

void PalmText::AddHan(FCompositeFont& Font)
{
    FTypeface& Faces = Font.FallbackTypeface.Typeface;
#if PLATFORM_MAC
    // The Mac's own bold Chinese face, read where it is and never packaged. Face 2 of the file is W6.
    const FString Bold(TEXT("/System/Library/Fonts/Hiragino Sans GB.ttc"));
    if (IFileManager::Get().FileExists(*Bold))
    {
        Faces.Fonts.Emplace_GetRef(FName(NAME_None)).Font = FFontData(Bold, EFontHinting::Default, EFontLoadingPolicy::LazyLoad, 2);
        return;
    }
#endif
    Faces.AppendFont(NAME_None, FPaths::EngineContentDir() / TEXT("Slate/Fonts/DroidSansFallback.ttf"),
        EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
}
