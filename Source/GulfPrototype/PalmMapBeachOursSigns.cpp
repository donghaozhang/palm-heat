#include "PalmMapBeachOursSigns.h"

#include "PalmMap.h"
#include "PalmWetGlow.h"

#include "Application/SlateApplicationBase.h"
#include "CanvasItem.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Fonts/CompositeFont.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetRenderingLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Rendering/SlateRenderer.h"
#include "TextureResource.h"

#if defined(__has_include)
#if __has_include("PalmMapBeachOursNames.h")
#include "PalmMapBeachOursNames.h"
#define PALM_OURS_SIGNS_WITH_NAMES 1
#endif
#endif
#ifndef PALM_OURS_SIGNS_WITH_NAMES
#define PALM_OURS_SIGNS_WITH_NAMES 0
#endif

namespace
{

typedef TMap<FString, FString> FKeys;
TMap<FString, FKeys> GSections;
TArray<FString> GSignIds;
bool GIniFound = false;
FString GPalette;
const int32 ScratchSize = 2048;

TMap<FString, FKeys> GPaint;
bool GPaintFound = false;

TAutoConsoleVariable<float> CVarOursSignsDay(TEXT("palm.Map.Ours.Signs.Day"), .5f,
    TEXT("While the map's day is shown raised into our units: the level of our names' faces as a share of a white wall in full sun (their tint = palm.Map.Raise times this). 0 = as before round 3: black by day."),
    ECVF_Default);
struct FSignTint
{
    TWeakObjectPtr<UMaterialInstanceDynamic> Material;
    FName Param;
    float Unit = 1.f;
};
TArray<FSignTint> GSignTints;
float GSignDay = 0.f;

float SignDayWanted(const UObject* WorldContext)
{
    if (!UPalmMapStage::DayRaised(WorldContext)) return 0.f;
    static IConsoleVariable* Raise = IConsoleManager::Get().FindConsoleVariable(TEXT("palm.Map.Raise"));
    return FMath::Max(0.f, (Raise ? Raise->GetFloat() : 9600.f) * CVarOursSignsDay.GetValueOnGameThread());
}

void SignTintPut(const FSignTint& Face)
{
    const float Tint = GSignDay > 0.f ? GSignDay : Face.Unit;
    if (UMaterialInstanceDynamic* Material = Face.Material.Get()) Material->SetVectorParameterValue(Face.Param, FLinearColor(Tint, Tint, Tint, 1.f));
}

bool ParseIni(const TCHAR* File, TMap<FString, FKeys>& Sections, TArray<FString>* SignIds);

void ReadIni()
{
    GSections.Reset();
    GSignIds.Reset();
    GPaint.Reset();
    GIniFound = ParseIni(TEXT("DefaultPalmBeachOursSigns.ini"), GSections, &GSignIds);
    GPaintFound = ParseIni(TEXT("DefaultPalmBeachOursPaint.ini"), GPaint, nullptr);
}

bool ParseIni(const TCHAR* File, TMap<FString, FKeys>& Sections, TArray<FString>* SignIds)
{
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), File);
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *Path)) return false;
    TArray<FString> Lines;
    Text.ParseIntoArrayLines(Lines, false);
    FString Section;
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#"))) continue;
        if (Line.StartsWith(TEXT("[")) && Line.EndsWith(TEXT("]")))
        {
            const FString Name = Line.Mid(1, Line.Len() - 2).TrimStartAndEnd();
            Section = Name.ToLower();
            Sections.FindOrAdd(Section);
            if (SignIds && Section.StartsWith(TEXT("sign."))) SignIds->Add(Name.Mid(5));
            continue;
        }
        FString Key, Value;
        if (!Line.Split(TEXT("="), &Key, &Value)) continue;
        Key.TrimStartAndEndInline();
        int32 Semi = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Semi)) Value.LeftInline(Semi);
        Value.TrimStartAndEndInline();
        if (!Section.IsEmpty() && !Key.IsEmpty()) Sections.FindOrAdd(Section).Add(Key.ToLower(), Value);
    }
    return true;
}

const FString* IniLine(const FKeys& Row, int32 Style, const TCHAR* Key)
{
    const FString K(Key);
    if (const FString* V = Row.Find(K)) return V;
    if (const FKeys* S = GSections.Find(FString::Printf(TEXT("style.%d"), Style)))
        if (const FString* V = S->Find(K)) return V;
    if (const FKeys* S = GSections.Find(FString(TEXT("signs"))))
        if (const FString* V = S->Find(K)) return V;
    return nullptr;
}

FString IniText(const FKeys& Row, int32 Style, const TCHAR* Key, const TCHAR* Default)
{
    const FString* V = IniLine(Row, Style, Key);
    return V ? *V : FString(Default);
}

float IniNum(const FKeys& Row, int32 Style, const TCHAR* Key, float Default)
{
    const FString* V = IniLine(Row, Style, Key);
    return V && !V->IsEmpty() ? FCString::Atof(**V) : Default;
}

bool Numbers(const FString& In, TArray<float>& Out)
{
    Out.Reset();
    TArray<FString> Parts;
    In.ParseIntoArray(Parts, TEXT(","), true);
    for (const FString& Part : Parts) Out.Add(FCString::Atof(*Part.TrimStartAndEnd()));
    return Out.Num() > 0;
}

FLinearColor RoleColour(const FString& House, const FString& Role, float& Glow, FString& From)
{
    const FKeys* Roles = GSections.Find(FString(TEXT("roles")));
    const FString* V = nullptr;
    if (Roles && !GPalette.IsEmpty())
    {
        V = Roles->Find((GPalette + TEXT(".") + House + TEXT(".") + Role).ToLower());
        if (V) From = GPalette + TEXT(".") + House + TEXT(".") + Role;
    }
    if (!V && !GPalette.IsEmpty() && Role.Equals(TEXT("neon"), ESearchCase::IgnoreCase))
    {

        const FKeys* Set = GPaint.Find(GPalette.ToLower());
        const FString* Hex = Set ? Set->Find((FString(TEXT("h")) + House + TEXT(".neon")).ToLower()) : nullptr;
        if (Hex && Hex->Len() >= 6)
        {
            const FKeys* Head = GSections.Find(FString(TEXT("signs")));
            const FString* GlowText = Head ? Head->Find(FString(TEXT("paletteglow"))) : nullptr;
            Glow = GlowText ? FCString::Atof(**GlowText) : 6.f;
            From = FString(TEXT("paint:")) + GPalette + TEXT(".H") + House + TEXT(".Neon");
            return FLinearColor(FColor::FromHex(Hex->Left(6)));
        }
    }
    if (Roles && !V)
    {
        TArray<FString> Tries;
        Tries.Add(House + TEXT(".") + Role);
        if (!GPalette.IsEmpty()) Tries.Add(GPalette + TEXT(".") + Role);
        Tries.Add(Role);
        for (const FString& Try : Tries)
        {
            V = Roles->Find(Try.ToLower());
            if (V) { From = Try; break; }
        }
    }
    TArray<float> N;
    if (V && Numbers(*V, N) && N.Num() >= 3)
    {
        Glow = N.Num() >= 4 ? N[3] : 5.f;
        return FLinearColor(N[0], N[1], N[2], 1.f);
    }
    From = TEXT("built-in");
    Glow = 5.f;
    return FLinearColor(.94f, .95f, 1.f, 1.f);
}

TSharedPtr<const FCompositeFont> FontOf(const FString& Name)
{
    static TMap<FString, TSharedPtr<const FCompositeFont>> Fonts;
    if (const TSharedPtr<const FCompositeFont>* Have = Fonts.Find(Name)) return *Have;
    FString Path = Name.StartsWith(TEXT("Project/")) ? FPaths::ProjectContentDir() / Name.Mid(8) : FPaths::EngineContentDir() / Name;
    if (!FPaths::FileExists(Path))
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_SIGNS no typeface file %s: the engine's Roboto-Bold is taken"), *Path);
        Path = FPaths::EngineContentDir() / TEXT("Slate/Fonts/Roboto-Bold.ttf");
    }
    TSharedPtr<const FCompositeFont> Font = MakeShared<FCompositeFont>(NAME_None, Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    Fonts.Add(Name, Font);
    return Font;
}

float Advance(TCHAR Ch, const FSlateFontInfo& Font, float EmPx)
{
    if (Ch == TEXT(' ')) return EmPx * .30f;
    FVector2D Size(0., 0.);
    const TSharedRef<FSlateFontMeasure> Measure = FSlateApplicationBase::Get().GetRenderer()->GetFontMeasureService();
    Size = Measure->Measure(FString::Chr(Ch), Font);
    return float(Size.X);
}

struct FGlyph
{
    TCHAR Ch = 0;
    float X = 0.f, Y = 0.f;
};

struct FArt
{
    int32 W = 0, H = 0;
    float Points = 0.f, EmPx = 0.f, CapCm = 0.f, SpacingEm = 0.f, Ppcm = 0.f;
    TArray<FGlyph> Glyphs;
    TArray<FColor> Pixels;
    int32 LetterPixels = 0;
};

void HalfOf(const TArray<FColor>& In, int32 W, int32 H, TArray<FColor>& Out, int32& OW, int32& OH)
{
    OW = FMath::Max(1, W / 2);
    OH = FMath::Max(1, H / 2);
    Out.SetNumUninitialized(OW * OH);
    for (int32 Y = 0; Y < OH; ++Y)
        for (int32 X = 0; X < OW; ++X)
        {
            float R = 0.f, G = 0.f, B = 0.f, A = 0.f, R0 = 0.f, G0 = 0.f, B0 = 0.f;
            int32 N = 0;
            for (int32 DY = 0; DY < 2; ++DY)
                for (int32 DX = 0; DX < 2; ++DX)
                {
                    const FColor& C = In[FMath::Min(Y * 2 + DY, H - 1) * W + FMath::Min(X * 2 + DX, W - 1)];
                    const float Wt = C.A / 255.f;
                    R += C.R * Wt; G += C.G * Wt; B += C.B * Wt; A += Wt;
                    R0 += C.R; G0 += C.G; B0 += C.B;
                    ++N;
                }
            FColor& O = Out[Y * OW + X];
            if (A > .001f) { O.R = uint8(FMath::Clamp(R / A, 0.f, 255.f)); O.G = uint8(FMath::Clamp(G / A, 0.f, 255.f)); O.B = uint8(FMath::Clamp(B / A, 0.f, 255.f)); }
            else { O.R = uint8(R0 / N); O.G = uint8(G0 / N); O.B = uint8(B0 / N); }
            O.A = uint8(FMath::Clamp(A / N * 255.f * 1.18f, 0.f, 255.f));
        }
}

UTexture2D* MakeTexture(UObject* Outer, const TArray<FColor>& Pixels, int32 W, int32 H, bool bMips, int64& Bytes)
{
    UTexture2D* Texture = UTexture2D::CreateTransient(W, H, PF_B8G8R8A8);
    if (!Texture || !Texture->GetPlatformData() || Texture->GetPlatformData()->Mips.Num() < 1) return nullptr;
    Texture->SRGB = true;
    Texture->NeverStream = true;
    Texture->Filter = TextureFilter::TF_Trilinear;
    Texture->AddressX = TextureAddress::TA_Clamp;
    Texture->AddressY = TextureAddress::TA_Clamp;
    {
        FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
        void* Data = Mip.BulkData.Lock(LOCK_READ_WRITE);
        FMemory::Memcpy(Data, Pixels.GetData(), SIZE_T(W) * H * 4);
        Mip.BulkData.Unlock();
        Bytes += int64(W) * H * 4;
    }
    if (bMips)
    {
        TArray<FColor> Prev = Pixels, Next;
        int32 PW = W, PH = H, NW = 0, NH = 0;
        while (PW > 1 || PH > 1)
        {
            HalfOf(Prev, PW, PH, Next, NW, NH);
            FTexture2DMipMap* Mip = new FTexture2DMipMap(NW, NH, 1);
            Texture->GetPlatformData()->Mips.Add(Mip);
            Mip->BulkData.Lock(LOCK_READ_WRITE);
            void* Data = Mip->BulkData.Realloc(int64(NW) * NH * 4);
            FMemory::Memcpy(Data, Next.GetData(), SIZE_T(NW) * NH * 4);
            Mip->BulkData.Unlock();
            Bytes += int64(NW) * NH * 4;
            Prev = Next;
            PW = NW;
            PH = NH;
        }
    }
    Texture->UpdateResource();
    return Texture;
}

uint8 ToByte(float Linear, float Gamma)
{

    static uint8 Table[4097];
    static bool bMade = false;
    if (!bMade)
    {
        bMade = true;
        for (int32 I = 0; I <= 4096; ++I)
        {
            const float T = I / 4096.f;
            Table[I] = FLinearColor(T, T, T, 1.f).ToFColorSRGB().R;
        }
    }
    float V = FMath::Clamp(Linear, 0.f, 1.f);
    if (Gamma != 1.f) V = FMath::Pow(V, Gamma);
    return Table[FMath::Clamp(FMath::RoundToInt(V * 4096.f), 0, 4096)];
}

FColor Encode(const FLinearColor& C, float Alpha, float Gamma)
{
    return FColor(ToByte(C.R, Gamma), ToByte(C.G, Gamma), ToByte(C.B, Gamma), uint8(FMath::Clamp(Alpha, 0.f, 1.f) * 255.f + .5f));
}

UPalmMapBeachOursSigns* SignsOf(const UWorld* World)
{
    UPalmMapBeachOursSigns* Signs = World ? World->GetSubsystem<UPalmMapBeachOursSigns>() : nullptr;
    return Signs && Signs->Begun() ? Signs : nullptr;
}

int32 StyleCount()
{
    int32 Count = 0;
    while (GSections.Contains(FString::Printf(TEXT("style.%d"), Count + 1))) ++Count;
    return FMath::Max(Count, 1);
}

FString StyleNameOf(int32 Style)
{
    const FKeys* S = GSections.Find(FString::Printf(TEXT("style.%d"), Style));
    const FString* Name = S ? S->Find(FString(TEXT("name"))) : nullptr;
    return Name ? *Name : FString::Printf(TEXT("style %d"), Style);
}

bool SignsWorld(UWorld* World, const TCHAR* What)
{
    if (SignsOf(World)) return true;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS %s: this map has no names of ours: nothing done"), What);
    return false;
}

FAutoConsoleCommandWithWorldAndArgs CmdOursSigns(TEXT("palm.Map.Ours.Signs"),
    TEXT("palm.Map.Ours.Signs <0|1|2..>: 0 = the pack's own names; 1.. = our names in that style of Config/DefaultPalmBeachOursSigns.ini, at once in the running game. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!SignsWorld(World, TEXT("console"))) return;
        UPalmMapBeachOursSigns* Signs = SignsOf(World);
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS status %s"), *Signs->StatusLine()); return; }
        const int32 Want = FMath::Clamp(FCString::Atoi(*Args[0]), 0, StyleCount());
        if (Want > 0 && Want != Signs->StyleNow()) Signs->AskStyle(Want, TEXT("console: another style"));
        Signs->Put(Want > 0, true, TEXT("console: palm.Map.Ours.Signs"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursSignsReload(TEXT("palm.Map.Ours.Signs.Reload"),
    TEXT("palm.Map.Ours.Signs.Reload: reads Config/DefaultPalmBeachOursSigns.ini again and letters every sign anew."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!SignsWorld(World, TEXT("reload"))) return;
        SignsOf(World)->AskRebuild(true, TEXT("console: palm.Map.Ours.Signs.Reload"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursSignsPalette(TEXT("palm.Map.Ours.Signs.Palette"),
    TEXT("palm.Map.Ours.Signs.Palette <name|->: the colour roles of another palette of [Roles] (<name>.<house>.<role>), at once; - = none."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!SignsWorld(World, TEXT("palette"))) return;
        FPalmBeachOursSigns::SetPalette(World, Args.Num() > 0 && Args[0] != TEXT("-") ? Args[0] : FString());
    }));

FAutoConsoleCommandWithWorldAndArgs CmdOursSignsCensus(TEXT("palm.Map.Ours.Signs.Census"),
    TEXT("palm.Map.Ours.Signs.Census [word]: one line for every placed model whose mesh name holds the word (default Sign): what a row of the ini needs."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!SignsWorld(World, TEXT("census"))) return;
        SignsOf(World)->Census(Args.Num() > 0 ? Args[0] : FString(TEXT("Sign")));
    }));
}

void FPalmBeachOursSigns::Show(UWorld* World, bool bOn)
{
    if (UPalmMapBeachOursSigns* Signs = SignsOf(World)) Signs->Put(bOn, false, TEXT("FPalmBeachOursSigns::Show"));
}

bool FPalmBeachOursSigns::IsShown(const UWorld* World)
{
    const UPalmMapBeachOursSigns* Signs = SignsOf(World);
    return Signs && Signs->ShownNow();
}

int32 FPalmBeachOursSigns::Styles(const UWorld* World)
{
    return SignsOf(World) ? StyleCount() : 0;
}

FString FPalmBeachOursSigns::StyleName(const UWorld* World, int32 Style)
{
    return SignsOf(World) ? StyleNameOf(Style) : FString();
}

void FPalmBeachOursSigns::SetStyle(UWorld* World, int32 Style)
{
    if (UPalmMapBeachOursSigns* Signs = SignsOf(World)) Signs->AskStyle(FMath::Clamp(Style, 1, StyleCount()), TEXT("FPalmBeachOursSigns::SetStyle"));
}

void FPalmBeachOursSigns::SetPalette(UWorld* World, const FString& Name)
{
    UPalmMapBeachOursSigns* Signs = SignsOf(World);
    if (!Signs) return;
    GPalette = Name;
    Signs->AskRebuild(false, TEXT("another palette"));
}

FString FPalmBeachOursSigns::Status(const UWorld* World)
{
    const UPalmMapBeachOursSigns* Signs = SignsOf(World);
    return Signs ? Signs->StatusLine() : FString(TEXT("no names of ours on this map"));
}

bool UPalmMapBeachOursSigns::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachOursSigns::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachOursSigns, STATGROUP_Tickables);
}

void UPalmMapBeachOursSigns::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bOursSigns) return;
    bBegun = true;
    Began = FPlatformTime::Seconds();
    ReadIni();
    ReadRows();
    const FKeys None;
    int32 Want = FMath::RoundToInt(IniNum(None, 0, TEXT("default"), 1.f));
    int32 Given = -1;
    const bool bGiven = FParse::Value(FCommandLine::Get(), TEXT("-PalmOursSigns="), Given);
    if (bGiven) Want = Given;
    Want = FMath::Clamp(Want, 0, StyleCount());
    Style = FMath::Max(Want, 1);
    bShown = Want > 0;
    bPackWanted = IniNum(None, Style, TEXT("hidepack"), 1.f) > .5f;
    bSwitchGiven = bGiven;
#if PALM_OURS_SIGNS_WITH_NAMES
    bNamesTrack = true;
    bPackWanted = false;
#endif
    {

        FString Palette = IniText(None, 0, TEXT("palette"), TEXT("paint"));
        if (Palette.Equals(TEXT("paint"), ESearchCase::IgnoreCase))
        {
            const FKeys* Head = GPaint.Find(FString(TEXT("palmbeachourspaint")));
            const FString* Default = Head ? Head->Find(FString(TEXT("default"))) : nullptr;
            Palette = Default ? *Default : FString();
        }
        GPalette = (Palette == TEXT("-") || Palette == TEXT("0")) ? FString() : Palette;
    }
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachOursSigns::LevelAdded);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS start map=%s ini=%s rows=%d styles=%d default=%d switch=%s shown=%d style=%d(%s) hide_pack=%d names_track=%d palette=%s paint_ini=%d render=%d (our own names where the pack's stood, made in memory from the engine's own typeface, plane and unlit material: no file is changed, no light is made)"),
        *InWorld.GetMapName(), GIniFound ? TEXT("file") : TEXT("MISSING"), Rows.Num(), StyleCount(), Want, bGiven ? TEXT("given") : TEXT("none"), bShown ? 1 : 0, Style,
        *StyleNameOf(Style), bPackWanted ? 1 : 0, bNamesTrack ? 1 : 0, GPalette.IsEmpty() ? TEXT("-") : *GPalette, GPaintFound ? 1 : 0, FApp::CanEverRender() ? 1 : 0);

    BuildAtTick = 2;
    BuildsLeft = 1;
    RetryLeft = 3;
    WhyNext = TEXT("the start");
}

void UPalmMapBeachOursSigns::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    AddedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachOursSigns::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !Level || World != GetWorld()) return;
    ++LevelsSeen;
    if (Found < Rows.Num()) bLookAgain = true;
}

void UPalmMapBeachOursSigns::ReadRows()
{
    Rows.Reset();
    for (const FString& Id : GSignIds)
    {
        const FKeys* Keys = GSections.Find((FString(TEXT("sign.")) + Id).ToLower());
        if (!Keys) continue;
        FSignRow& Row = Rows.AddDefaulted_GetRef();
        Row.Id = Id;
        Row.Keys = *Keys;
        Row.House = IniText(Row.Keys, 0, TEXT("house"), TEXT(""));
        Row.ActorName = IniText(Row.Keys, 0, TEXT("actor"), TEXT(""));
        Row.MeshName = IniText(Row.Keys, 0, TEXT("mesh"), TEXT(""));
        Row.Words = IniText(Row.Keys, 0, TEXT("words"), TEXT(""));
        Row.Pick = FMath::RoundToInt(IniNum(Row.Keys, 0, TEXT("pick"), 0.f));
    }
}

int32 UPalmMapBeachOursSigns::FindAnchors()
{
    UWorld* World = GetWorld();
    if (!World) return 0;
    TMap<FName, TArray<UStaticMeshComponent*>> ByMesh;
    TMap<FString, TArray<UStaticMeshComponent*>> ByActor;
    TSet<FName> MeshNames;
    TSet<FString> ActorNames;
    for (const FSignRow& Row : Rows)
    {
        if (!Row.MeshName.IsEmpty()) MeshNames.Add(FName(*Row.MeshName));
        if (!Row.ActorName.IsEmpty()) ActorNames.Add(Row.ActorName);
    }
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor || Actor == Holder) continue;
            const bool bNamed = ActorNames.Contains(Actor->GetName());
            Parts.Reset();
            Actor->GetComponents(Parts);
            for (UStaticMeshComponent* Part : Parts)
            {
                const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
                if (!Mesh) continue;
                if (MeshNames.Contains(Mesh->GetFName())) ByMesh.FindOrAdd(Mesh->GetFName()).Add(Part);
                if (bNamed) ByActor.FindOrAdd(Actor->GetName()).AddUnique(Part);
            }
        }
    }

    auto Before = [](const UStaticMeshComponent& A, const UStaticMeshComponent& B)
    {
        const FString NA = A.GetOwner()->GetName(), NB = B.GetOwner()->GetName();
        if (NA != NB) return NA < NB;
        return A.GetOwner()->GetOutermost()->GetName() < B.GetOwner()->GetOutermost()->GetName();
    };
    Kept.Reset();
    {
        const FKeys None;
        TArray<FString> Names;
        IniText(None, 0, TEXT("keeppack"), TEXT("")).ParseIntoArray(Names, TEXT(","), true);
        if (Names.Num() > 0)
            for (ULevel* Level : World->GetLevels())
            {
                if (!Level) continue;
                for (AActor* Actor : Level->Actors)
                {
                    if (!Actor || !Names.Contains(Actor->GetName())) continue;
                    Parts.Reset();
                    Actor->GetComponents(Parts);
                    for (UStaticMeshComponent* Part : Parts) Kept.Add(Part);
                }
            }
    }
    for (TPair<FName, TArray<UStaticMeshComponent*>>& Pair : ByMesh) Pair.Value.Sort(Before);
    for (TPair<FString, TArray<UStaticMeshComponent*>>& Pair : ByActor) Pair.Value.Sort(Before);
    int32 Count = 0;
    for (FSignRow& Row : Rows)
    {
        UStaticMeshComponent* Part = Row.AnchorPart.Get();
        if (!Part)
        {
            if (const TArray<UStaticMeshComponent*>* Named = Row.ActorName.IsEmpty() ? nullptr : ByActor.Find(Row.ActorName))
            {

                TArray<UStaticMeshComponent*> OfMesh;
                if (!Row.MeshName.IsEmpty())
                {
                    const FName Wanted(*Row.MeshName);
                    for (UStaticMeshComponent* Piece : *Named)
                        if (Piece && Piece->GetStaticMesh() && Piece->GetStaticMesh()->GetFName() == Wanted) OfMesh.Add(Piece);
                }
                const TArray<UStaticMeshComponent*>& From = OfMesh.Num() > 0 ? OfMesh : *Named;
                if (From.IsValidIndex(Row.Pick)) Part = From[Row.Pick];

            }
            if (!Part && !Row.MeshName.IsEmpty())
                if (const TArray<UStaticMeshComponent*>* List = ByMesh.Find(FName(*Row.MeshName)))
                    if (List->IsValidIndex(Row.Pick)) Part = (*List)[Row.Pick];
            if (Part)
            {
                Row.AnchorPart = Part;
                Row.Anchor = Part->GetOwner();
                Row.CollisionWas = uint8(Part->GetCollisionEnabled());
            }
        }
        Row.bFound = Part != nullptr;
        if (Row.bFound) ++Count;
    }
    Found = Count;
    return Count;
}

void UPalmMapBeachOursSigns::Clear()
{
    for (UStaticMeshComponent* Plane : Planes)
        if (Plane) Plane->DestroyComponent();
    Planes.Reset();
    Laid.Reset();
    Covered.Reset();
    Materials.Reset();
    GSignTints.Reset();
    Textures.Reset();
    TextureBytes = 0;
    for (FSignRow& Row : Rows)
    {
        Row.FirstPlane = -1;
        Row.PlaneCount = 0;
    }
}

void UPalmMapBeachOursSigns::PutPack(bool bHide)
{
    for (FSignRow& Row : Rows)
    {
        UStaticMeshComponent* Part = Row.AnchorPart.Get();
        if (!Part || !Row.bHidePack) continue;
        const bool bWant = bHide && Row.PlaneCount > 0;
        if (bWant == Row.bPackHidden) continue;
        Part->SetVisibility(!bWant, false);
        Part->SetCollisionEnabled(bWant ? ECollisionEnabled::NoCollision : ECollisionEnabled::Type(Row.CollisionWas));
        Row.bPackHidden = bWant;
    }
}

void UPalmMapBeachOursSigns::Put(bool bOn, bool bPackToo, const TCHAR* Why)
{
    bShown = bOn;
    for (UStaticMeshComponent* Plane : Planes)
        if (Plane) Plane->SetVisibility(Seen(Plane), false);
    if (bPackToo)
    {
        const FKeys None;
        bPackWanted = !bNamesTrack && IniNum(None, Style, TEXT("hidepack"), 1.f) > .5f;
        PutPack(bOn && bPackWanted);
    }
    if (bOn) KeepSeen();
    int32 Hidden = 0;
    for (const FSignRow& Row : Rows) Hidden += Row.bPackHidden ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS show on=%d style=%d(%s) planes=%d pack_models_hidden=%d why=%s"), bOn ? 1 : 0, Style, *StyleNameOf(Style), Planes.Num(), Hidden, Why);
}

void UPalmMapBeachOursSigns::Cover(UStaticMeshComponent* Plane, bool bCovered)
{
    if (!Plane) return;
    if (bCovered) Covered.AddUnique(Plane); else Covered.Remove(Plane);
    Plane->SetVisibility(Seen(Plane), false);
}

void UPalmMapBeachOursSigns::AskStyle(int32 NewStyle, const TCHAR* Why)
{
    if (NewStyle == Style) return;
    Style = NewStyle;
    AskRebuild(false, Why);
}

void UPalmMapBeachOursSigns::AskRebuild(bool bReadIni, const TCHAR* Why)
{
    if (bReadIni)
    {

        PutPack(false);
        ReadIni();
        ReadRows();
        Style = FMath::Clamp(Style, 1, StyleCount());
    }
    WhyNext = Why;
    BuildAll(Why);
    RetryLeft = 3;
    if (Blank > 0) { BuildAtTick = Ticks + 10; BuildsLeft = 1; WhyNext = TEXT("a row came out blank: once more"); }
}

void UPalmMapBeachOursSigns::BuildAll(const TCHAR* Why)
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double From = FPlatformTime::Seconds();
    PutPack(false);

    const bool bOnlyMoved = bBuilt && FCString::Strstr(Why, TEXT("the shapes")) == Why && Textures.Num() < 3 * FMath::Max(Rows.Num(), 1);
    TArray<TWeakObjectPtr<UStaticMeshComponent>> PartWas;
    for (const FSignRow& Row : Rows) PartWas.Add(Row.AnchorPart);
    int32 Anew = 0;
    if (!bOnlyMoved) Clear();

    FindAnchors();
    const bool bRender = FApp::CanEverRender() && FSlateApplicationBase::IsInitialized() && FSlateApplicationBase::Get().GetRenderer() != nullptr;
    if (bRender && !Holder)
    {
        FActorSpawnParameters Params;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
        if (Holder)
        {
            USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("OursSignsRoot"));
            Root->SetMobility(EComponentMobility::Movable);
            Holder->SetRootComponent(Root);
            Root->RegisterComponent();
        }
    }
    if (bRender && !Scratch)
    {
        Scratch = NewObject<UTextureRenderTarget2D>(this);
        Scratch->RenderTargetFormat = RTF_RGBA8;
        Scratch->ClearColor = FLinearColor::Black;
        Scratch->bAutoGenerateMips = false;
        Scratch->InitAutoFormat(ScratchSize, ScratchSize);
        Scratch->UpdateResourceImmediate(true);
    }
    Blank = 0;
    int32 Lettered = 0;
    for (int32 I = 0; I < Rows.Num(); ++I)
    {
        FSignRow& Row = Rows[I];

        if (bOnlyMoved)
        {
            const UStaticMeshComponent* Part = Row.AnchorPart.Get();
            if (Row.bFound && Part && Row.PlaneCount > 0 && PartWas[I] == Row.AnchorPart && Part->GetComponentTransform().Equals(Row.AnchorAt, .05)) { ++Lettered; continue; }
            int32 End = Planes.Num();
            for (const FSignRow& Other : Rows)
                if (Other.FirstPlane > Row.FirstPlane) End = FMath::Min(End, Other.FirstPlane);
            for (int32 P = Row.FirstPlane; P >= 0 && P < End; ++P)
                if (Planes[P]) { Planes[P]->DestroyComponent(); Planes[P] = nullptr; }
            Row.FirstPlane = -1;
            Row.PlaneCount = 0;
            Laid.RemoveAll([I](const FFace& Face) { return Face.Row == I; });
            Covered.RemoveAll([](const TWeakObjectPtr<UStaticMeshComponent>& Each) { return !Each.IsValid(); });
            ++Anew;
        }

        Row.bBlank = false;
        Row.bHidePack = IniNum(Row.Keys, Style, TEXT("hide"), 0.f) > .5f;
        if (!Row.bFound) continue;
        if (BuildRow(Row, I)) ++Lettered;
        if (Row.bBlank) ++Blank;
    }

    int32 Standing = 0;
    for (const UStaticMeshComponent* Plane : Planes) Standing += Plane ? 1 : 0;
    if (bOnlyMoved) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS asked by the shapes: only the rows whose carrier came, went or moved are lettered anew: %d of %d (the others keep their faces)"), Anew, Rows.Num());

    for (UStaticMeshComponent* Plane : Planes)
        if (Plane) Plane->SetVisibility(Seen(Plane), false);
    PutPack(bShown && bPackWanted);
    bBuilt = true;
    ++Builds;
    LastBuildMs = (FPlatformTime::Seconds() - From) * 1000.;
    BuildSeconds += LastBuildMs / 1000.;
    FString Missing;
    for (const FSignRow& Row : Rows)
        if (!Row.bFound && Missing.Len() < 200) Missing += (Missing.IsEmpty() ? TEXT("") : TEXT(",")) + Row.Id;
    int32 Hidden = 0;
    for (const FSignRow& Row : Rows) Hidden += Row.bPackHidden ? 1 : 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS built build=%d why=%s rows=%d found=%d lettered=%d planes=%d blank=%d shown=%d style=%d(%s) palette=%s pack_models_hidden=%d texture_kb=%lld ms=%.1f seconds=%.1f levels=%d%s%s"),
        Builds, Why, Rows.Num(), Found, Lettered, Standing, Blank, bShown ? 1 : 0, Style, *StyleNameOf(Style), GPalette.IsEmpty() ? TEXT("-") : *GPalette, Hidden,
        TextureBytes / 1024, LastBuildMs, FPlatformTime::Seconds() - Began, LevelsSeen, Missing.IsEmpty() ? TEXT("") : TEXT(" not_found="), *Missing);
}

bool UPalmMapBeachOursSigns::BuildRow(FSignRow& Row, int32 RowIndex)
{
    UWorld* World = GetWorld();
    UStaticMeshComponent* Part = Row.AnchorPart.Get();
    const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
    if (!World || !Part || !Mesh || Row.Words.IsEmpty()) return false;
    const FKeys& K = Row.Keys;
    const FTransform At = Part->GetComponentTransform();
    Row.AnchorAt = At;

    FBox Box = Mesh->GetBoundingBox();
    TArray<float> N;
    if (const FString* Custom = K.Find(FString(TEXT("box"))))
        if (Numbers(*Custom, N) && N.Num() == 6) Box = FBox(FVector(N[0], N[1], N[2]), FVector(N[3], N[4], N[5]));
    const FString Face = IniText(K, Style, TEXT("face"), TEXT("Y+")).ToUpper();
    FVector LocalN = FVector(0., 1., 0.);
    if (Face == TEXT("Y-")) LocalN = FVector(0., -1., 0.);
    else if (Face == TEXT("X+")) LocalN = FVector(1., 0., 0.);
    else if (Face == TEXT("X-")) LocalN = FVector(-1., 0., 0.);
    const int32 Faces = FMath::Clamp(FMath::RoundToInt(IniNum(K, Style, TEXT("faces"), 1.f)), 1, 2);

    const bool bBoard = IniText(K, Style, TEXT("form"), TEXT("Neon")).Equals(TEXT("Board"), ESearchCase::IgnoreCase);
    const bool bTube = !bBoard && IniText(K, Style, TEXT("neon"), TEXT("Flat")).Equals(TEXT("Tube"), ESearchCase::IgnoreCase);
    const bool bVertical = IniNum(K, Style, TEXT("vertical"), 0.f) > .5f;
    const FString FontName = IniText(K, Style, bBoard ? TEXT("fontboard") : (bTube ? TEXT("fonttube") : TEXT("fontflat")),
        bBoard ? TEXT("Slate/Fonts/Roboto-Black.ttf") : (bTube ? TEXT("Slate/Fonts/Roboto-Light.ttf") : TEXT("Slate/Fonts/Roboto-Bold.ttf")));
    const FString FontLine = IniText(K, Style, TEXT("font"), TEXT(""));
    const TSharedPtr<const FCompositeFont> Font = FontOf(FontLine.IsEmpty() ? FontName : FontLine);
    const float CapShare = IniNum(K, Style, bBoard ? TEXT("boardcapshare") : TEXT("neoncapshare"), bBoard ? .46f : .86f);
    const float CapShareRow = IniNum(K, Style, TEXT("capshare"), CapShare);
    const float WidthShare = IniNum(K, Style, bBoard ? TEXT("boardwidthshare") : TEXT("neonwidthshare"), bBoard ? .84f : .97f);
    const float MaxSpacing = IniNum(K, Style, TEXT("spacing"), IniNum(K, Style, bBoard ? TEXT("boardspacing") : TEXT("neonspacing"), bBoard ? .16f : .45f));
    const float HeightCm = IniNum(K, Style, TEXT("height"), 0.f);
    const float CapTopEm = IniNum(K, Style, TEXT("captop"), .216f);
    const float CapHeightEm = IniNum(K, Style, TEXT("capheight"), .711f);
    const float TargetCapPx = IniNum(K, Style, TEXT("cappixels"), 96.f);
    const float Out = IniNum(K, Style, TEXT("out"), bBoard ? 1.5f : -1.f);
    const float Pad = IniNum(K, Style, TEXT("pad"), bBoard ? 2.f : 8.f);
    const float BodyEm = IniNum(K, Style, TEXT("body"), .085f);
    const float Gamma = IniNum(K, Style, TEXT("gamma"), 1.f);
    const int32 UvMode = FMath::RoundToInt(IniNum(K, Style, TEXT("uvmode"), 0.f));
    const bool bMips = IniNum(K, Style, TEXT("mips"), 1.f) > .5f;

    float Glow = 5.f, BodyGlow = 1.f, PaintGlow = 1.f;
    FString From, FromBody, FromPaint;
    const FLinearColor Main = RoleColour(Row.House, IniText(K, Style, TEXT("role"), bBoard ? TEXT("board") : TEXT("neon")), Glow, From);
    const FLinearColor Body = RoleColour(Row.House, IniText(K, Style, TEXT("bodyrole"), TEXT("body")), BodyGlow, FromBody);
    const FLinearColor Paint = RoleColour(Row.House, IniText(K, Style, TEXT("paint"), TEXT("paint")), PaintGlow, FromPaint);
    Glow *= IniNum(K, Style, bBoard ? TEXT("boardglow") : TEXT("neonglow"), 1.f);

    const float NeonLevel = bBoard ? 0.f : IniNum(K, Style, TEXT("neonlevel"), 0.f);
    if (NeonLevel > 0.f) Glow = NeonLevel / FMath::Max(Main.GetLuminance(), .08f);

    const bool bRender = Holder && Scratch && FApp::CanEverRender();
    UStaticMesh* PlaneMesh = bRender ? LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")) : nullptr;
    const FString MaterialPath = IniText(K, Style, TEXT("material"), TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked"));
    UMaterialInterface* Parent = bRender ? LoadObject<UMaterialInterface>(nullptr, *MaterialPath) : nullptr;
    static bool bParamsSaid = false;
    if (Parent && !bParamsSaid)
    {
        bParamsSaid = true;
        TArray<FMaterialParameterInfo> Infos;
        TArray<FGuid> Ids;
        FString Names;
        Parent->GetAllTextureParameterInfo(Infos, Ids);
        for (const FMaterialParameterInfo& Info : Infos) Names += TEXT(" tex:") + Info.Name.ToString();
        Parent->GetAllVectorParameterInfo(Infos, Ids);
        for (const FMaterialParameterInfo& Info : Infos) Names += TEXT(" vec:") + Info.Name.ToString();
        Parent->GetAllScalarParameterInfo(Infos, Ids);
        for (const FMaterialParameterInfo& Info : Infos) Names += TEXT(" num:") + Info.Name.ToString();
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS material %s parameters:%s plane=%s"), *MaterialPath, *Names, PlaneMesh ? TEXT("found") : TEXT("MISSING"));
    }

    Row.FirstPlane = Planes.Num();
    Row.PlaneCount = 0;
    if (bRender && bBoard && IniNum(K, Style, TEXT("housing"), 1.f) > .5f)
    {

        UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UMaterialInterface* CubeParent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
        float HousingGlow = 1.f;
        FString FromHousing;
        const FLinearColor Housing = RoleColour(Row.House, IniText(K, Style, TEXT("housingrole"), TEXT("housing")), HousingGlow, FromHousing);
        UMaterialInstanceDynamic* CubeMaterial = CubeParent ? UMaterialInstanceDynamic::Create(CubeParent, this) : nullptr;
        if (CubeMesh && CubeMaterial)
        {
            CubeMaterial->SetVectorParameterValue(FName(TEXT("Color")), Housing);
            UStaticMeshComponent* Cube = NewObject<UStaticMeshComponent>(Holder);
            Cube->SetMobility(EComponentMobility::Movable);
            Cube->SetStaticMesh(CubeMesh);
            Cube->SetMaterial(0, CubeMaterial);
            Cube->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Cube->SetGenerateOverlapEvents(false);
            Cube->SetCastShadow(IniNum(K, Style, TEXT("housingshadow"), 1.f) > .5f);
            Cube->SetCanEverAffectNavigation(false);
            Cube->SetReceivesDecals(false);
            Cube->bAffectDistanceFieldLighting = false;
            Cube->AttachToComponent(Holder->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
            Cube->RegisterComponent();
            Cube->SetWorldTransform(FTransform(At.GetRotation(), At.TransformPosition(Box.GetCenter()), At.GetScale3D() * Box.GetSize() / 100.));
            Materials.Add(CubeMaterial);
            Planes.Add(Cube);
        }
    }
    for (int32 FaceIndex = 0; FaceIndex < Faces; ++FaceIndex)
    {

        const FVector Nw = At.TransformVector(FaceIndex == 0 ? LocalN : -LocalN).GetSafeNormal();
        FVector Upw = At.TransformVector(FVector::UpVector).GetSafeNormal();
        const FVector Rw = FVector::CrossProduct(Nw, Upw).GetSafeNormal();
        Upw = FVector::CrossProduct(Rw, Nw).GetSafeNormal();
        double R0 = 1e30, R1 = -1e30, U0 = 1e30, U1 = -1e30, D0 = 1e30, D1 = -1e30;
        for (int32 C = 0; C < 8; ++C)
        {
            const FVector Corner = At.TransformPosition(FVector(C & 1 ? Box.Max.X : Box.Min.X, C & 2 ? Box.Max.Y : Box.Min.Y, C & 4 ? Box.Max.Z : Box.Min.Z));
            const double R = FVector::DotProduct(Corner, Rw), U = FVector::DotProduct(Corner, Upw), D = FVector::DotProduct(Corner, Nw);
            R0 = FMath::Min(R0, R); R1 = FMath::Max(R1, R); U0 = FMath::Min(U0, U); U1 = FMath::Max(U1, U); D0 = FMath::Min(D0, D); D1 = FMath::Max(D1, D);
        }
        const float BoxW = float(R1 - R0), BoxH = float(U1 - U0);
        const float PlaneW = BoxW + 2.f * Pad, PlaneH = BoxH + 2.f * Pad;
        const FVector Centre = Rw * ((R0 + R1) * .5) + Upw * ((U0 + U1) * .5) + Nw * (D1 + Out);
        if (PlaneW < 4.f || PlaneH < 4.f) continue;

        FArt Art;
        const FString Words = Row.Words;
        const int32 Count = Words.Len();
        float CapCm = 0.f, PitchCm = 0.f;
        if (bVertical)
        {
            PitchCm = BoxH * .96f / FMath::Max(Count, 1);
            CapCm = FMath::Min(PitchCm * .70f, BoxW * IniNum(K, Style, TEXT("verticalwidthshare"), .58f));
        }
        else CapCm = BoxH * CapShareRow;
        if (HeightCm > 0.f) CapCm = bVertical ? FMath::Min(HeightCm, CapCm) : HeightCm;
        CapCm = FMath::Max(CapCm, 2.f);
        float Ppcm = FMath::Clamp(TargetCapPx / CapCm, .5f, 8.f);
        Ppcm = FMath::Min(Ppcm, float(ScratchSize - 8) / FMath::Max(PlaneW, PlaneH));
        Art.W = FMath::Max(8, FMath::RoundToInt(PlaneW * Ppcm));
        Art.H = FMath::Max(8, FMath::RoundToInt(PlaneH * Ppcm));
        Art.Ppcm = Ppcm;
        float CapPx = CapCm * Ppcm;
        float EmPx = CapPx / CapHeightEm;
        float Points = EmPx * .75f;
        if (bRender)
        {
            FSlateFontInfo Info(Font, Points);
            TArray<float> Adv;
            float Natural = 0.f;
            auto Measure = [&]()
            {
                Adv.Reset();
                Natural = 0.f;
                for (int32 I = 0; I < Count; ++I)
                {
                    Adv.Add(Advance(Words[I], Info, EmPx));
                    Natural += Adv.Last();
                }
            };
            Measure();
            if (bVertical)
            {

                float Widest = 1.f;
                for (float A : Adv) Widest = FMath::Max(Widest, A);
                const float Room = BoxW * Ppcm * .92f;
                if (Widest > Room)
                {
                    const float Scale = Room / Widest;
                    CapPx *= Scale; EmPx *= Scale; Points *= Scale; CapCm *= Scale;
                    Info = FSlateFontInfo(Font, Points);
                    Measure();
                }
                const float PitchPx = PitchCm * Ppcm;
                const float Top0 = (Art.H - PitchPx * Count) * .5f;
                for (int32 I = 0; I < Count; ++I)
                {
                    if (Words[I] == TEXT(' ')) continue;
                    FGlyph& G = Art.Glyphs.AddDefaulted_GetRef();
                    G.Ch = Words[I];
                    G.X = (Art.W - Adv[I]) * .5f;
                    G.Y = Top0 + I * PitchPx + (PitchPx - CapPx) * .5f - CapTopEm * EmPx;
                }
            }
            else
            {
                const float Target = BoxW * Ppcm * WidthShare;
                if (Natural > Target && Natural > 1.f)
                {

                    const float Scale = Target / Natural;
                    CapPx *= Scale; EmPx *= Scale; Points *= Scale; CapCm *= Scale;
                    Info = FSlateFontInfo(Font, Points);
                    Measure();
                }
                const float Spacing = Count > 1 ? FMath::Clamp((Target - Natural) / (Count - 1), 0.f, MaxSpacing * EmPx) : 0.f;
                Art.SpacingEm = EmPx > 0.f ? Spacing / EmPx : 0.f;
                float X = (Art.W - (Natural + Spacing * (Count - 1))) * .5f;
                const float Y = (Art.H - CapPx) * .5f - CapTopEm * EmPx;
                for (int32 I = 0; I < Count; ++I)
                {
                    if (Words[I] != TEXT(' '))
                    {
                        FGlyph& G = Art.Glyphs.AddDefaulted_GetRef();
                        G.Ch = Words[I];
                        G.X = X;
                        G.Y = Y;
                    }
                    X += Adv[I] + Spacing;
                }
            }
            Art.Points = Points; Art.EmPx = EmPx; Art.CapCm = CapCm;

            UKismetRenderingLibrary::ClearRenderTarget2D(World, Scratch, FLinearColor::Black);
            UCanvas* Canvas = nullptr;
            FVector2D CanvasSize(0., 0.);
            FDrawToRenderTargetContext Context;
            UKismetRenderingLibrary::BeginDrawCanvasToRenderTarget(World, Scratch, Canvas, CanvasSize, Context);
            if (Canvas)
            {
                auto Draw = [&](const FGlyph& G, float DX, float DY, const FLinearColor& Colour)
                {
                    FCanvasTextItem Item(FVector2D(G.X + DX, G.Y + DY), FText::FromString(FString::Chr(G.Ch)), Info, Colour);
                    Item.Font = GEngine->GetMediumFont();
                    Canvas->DrawItem(Item);
                };
                if (bTube)
                {
                    const float Radius = BodyEm * EmPx;
                    for (const FGlyph& G : Art.Glyphs)
                        for (int32 Ring = 0; Ring < 2; ++Ring)
                            for (int32 Step = 0, Steps = Ring == 0 ? 12 : 6; Step < Steps; ++Step)
                            {
                                const float Angle = (Step + Ring * .5f) * (2.f * PI / Steps);
                                const float Far = Radius * (Ring == 0 ? 1.f : .5f);
                                Draw(G, FMath::Cos(Angle) * Far, FMath::Sin(Angle) * Far, FLinearColor(0.f, 1.f, 0.f, 1.f));
                            }
                }
                for (const FGlyph& G : Art.Glyphs) Draw(G, 0.f, 0.f, FLinearColor(1.f, 0.f, 0.f, 1.f));
            }
            UKismetRenderingLibrary::EndDrawCanvasToRenderTarget(World, Context);

            TArray<FColor> Raw;
            FTextureRenderTargetResource* Resource = Scratch->GameThread_GetRenderTargetResource();
            FReadSurfaceDataFlags ReadFlags(RCM_UNorm);
            ReadFlags.SetLinearToGamma(false);
            if (!Resource || !Resource->ReadPixels(Raw, ReadFlags, FIntRect(0, 0, Art.W, Art.H)) || Raw.Num() != Art.W * Art.H) continue;

            const float Unit = FMath::Max(bBoard ? FMath::Max(Glow, PaintGlow) : Glow, .01f);
            const FLinearColor MainShare(Main.R * Glow / Unit, Main.G * Glow / Unit, Main.B * Glow / Unit, 1.f);
            const FLinearColor BodyShare(Body.R * BodyGlow / Unit, Body.G * BodyGlow / Unit, Body.B * BodyGlow / Unit, 1.f);
            const FLinearColor PaintShare(Paint.R * PaintGlow / Unit, Paint.G * PaintGlow / Unit, Paint.B * PaintGlow / Unit, 1.f);
            const int32 Border = bBoard ? FMath::Max(1, FMath::RoundToInt(FMath::Min(Art.W, Art.H) * IniNum(K, Style, TEXT("border"), .03f))) : 0;
            const int32 Inset = bBoard ? FMath::RoundToInt(FMath::Min(Art.W, Art.H) * IniNum(K, Style, TEXT("borderinset"), .07f)) : 0;
            Art.Pixels.SetNumUninitialized(Art.W * Art.H);
            const FColor FlatColour = Encode(MainShare, 1.f, Gamma);
            FColor BoardColour[256];
            if (bBoard)
                for (int32 I = 0; I < 256; ++I)
                {
                    const float P = I / 255.f;
                    BoardColour[I] = Encode(FLinearColor(FMath::Lerp(MainShare.R, PaintShare.R, P), FMath::Lerp(MainShare.G, PaintShare.G, P), FMath::Lerp(MainShare.B, PaintShare.B, P), 1.f), 1.f, Gamma);
                }
            for (int32 Y = 0; Y < Art.H; ++Y)
                for (int32 X = 0; X < Art.W; ++X)
                {
                    const FColor& In = Raw[Y * Art.W + X];
                    const float L = In.R / 255.f, B = In.G / 255.f;
                    if (L > .5f) ++Art.LetterPixels;
                    FColor& O = Art.Pixels[Y * Art.W + X];
                    if (bBoard)
                    {
                        const int32 Edge = FMath::Min(FMath::Min(X, Art.W - 1 - X), FMath::Min(Y, Art.H - 1 - Y));
                        const bool bLine = Border > 0 && Edge >= Inset && Edge < Inset + Border;
                        O = BoardColour[bLine ? 255 : In.R];
                    }
                    else if (bTube)
                    {
                        const float Sum = L + B;
                        if (Sum > .004f) O = Encode(FLinearColor((MainShare.R * L + BodyShare.R * B) / Sum, (MainShare.G * L + BodyShare.G * B) / Sum, (MainShare.B * L + BodyShare.B * B) / Sum, 1.f), FMath::Min(Sum, 1.f), Gamma);
                        else O = Encode(BodyShare, 0.f, Gamma);
                    }
                    else
                    {
                        O = FlatColour;
                        O.A = In.R;
                    }
                }
            if (Art.LetterPixels < 8) Row.bBlank = true;

            TArray<FColor> Final;
            int32 FW = Art.W, FH = Art.H;
            if (UvMode != 0)
            {
                const bool bSwap = (UvMode & 4) != 0;
                FW = bSwap ? Art.H : Art.W;
                FH = bSwap ? Art.W : Art.H;
                Final.SetNumUninitialized(FW * FH);
                for (int32 Y = 0; Y < FH; ++Y)
                    for (int32 X = 0; X < FW; ++X)
                    {
                        int32 SX = bSwap ? Y : X, SY = bSwap ? X : Y;
                        if (UvMode & 1) SX = Art.W - 1 - SX;
                        if (UvMode & 2) SY = Art.H - 1 - SY;
                        Final[Y * FW + X] = Art.Pixels[SY * Art.W + SX];
                    }
            }
            UTexture2D* Texture = MakeTexture(this, UvMode != 0 ? Final : Art.Pixels, FW, FH, bMips, TextureBytes);
            UMaterialInstanceDynamic* Material = Parent && Texture ? UMaterialInstanceDynamic::Create(Parent, this) : nullptr;
            if (!Material || !PlaneMesh) continue;
            Material->SetTextureParameterValue(FName(*IniText(K, Style, TEXT("textureparam"), TEXT("SlateUI"))), Texture);
            Material->SetVectorParameterValue(FName(*IniText(K, Style, TEXT("tintparam"), TEXT("TintColorAndOpacity"))), FLinearColor(Unit, Unit, Unit, 1.f));

            GSignTints.Add(FSignTint{Material, FName(*IniText(K, Style, TEXT("tintparam"), TEXT("TintColorAndOpacity"))), Unit});
            if (GSignDay > 0.f) SignTintPut(GSignTints.Last());

            Material->SetScalarParameterValue(FName(*IniText(K, Style, TEXT("opacityparam"), TEXT("OpacityFromTexture"))), 1.f);
            Material->SetVectorParameterValue(FName(TEXT("BackColor")), FLinearColor(0.f, 0.f, 0.f, 0.f));

            UStaticMeshComponent* Plane = NewObject<UStaticMeshComponent>(Holder);
            Plane->SetMobility(EComponentMobility::Movable);
            Plane->SetStaticMesh(PlaneMesh);
            Plane->SetMaterial(0, Material);
            Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Plane->SetGenerateOverlapEvents(false);
            Plane->SetCastShadow(false);
            Plane->SetCanEverAffectNavigation(false);
            Plane->SetReceivesDecals(false);
            Plane->bAffectDynamicIndirectLighting = IniNum(K, Style, TEXT("lumenscene"), 1.f) > .5f;
            Plane->bAffectDistanceFieldLighting = false;
            Plane->AttachToComponent(Holder->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
            Plane->RegisterComponent();

            Plane->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Rw, -Upw).ToQuat(), Centre, FVector(PlaneW / 100., PlaneH / 100., 1.)));
            Textures.Add(Texture);
            Materials.Add(Material);
            Planes.Add(Plane);
            if (bTube && !Row.bBlank) UPalmWetGlow::Sign(Plane, Centre, Nw, bVertical ? Upw : Rw, (bVertical ? BoxH : BoxW) * .5, Main);       // the wet road draws its colour
            ++Row.PlaneCount;
            if (!Row.bBlank)
            {
                FFace& Is = Laid.AddDefaulted_GetRef();
                Is.Id = Row.Id; Is.Words = Words;
                Is.Middle = Centre - Nw * Out; Is.Right = Rw; Is.Up = Upw; Is.Out = Nw;
                Is.Wide = BoxW; Is.High = BoxH; Is.Cap = Art.CapCm; Is.Share = WidthShare; Is.Back = D1 - D0;
                Is.Colour = Main; Is.Ground = bBoard ? Main : Body; Is.Paint = Paint; Is.Glow = Glow; Is.PaintGlow = PaintGlow;
                Is.bBoard = bBoard; Is.bUpright = bVertical; Is.Row = RowIndex; Is.Face = FaceIndex;
                Is.Plane = Plane;
            }
        }
        FString Folder, Label;
#if WITH_EDITOR
        if (const AActor* Owner = Part->GetOwner())
        {
            Folder = Owner->GetFolderPath().ToString();
            Label = Owner->GetActorLabel();
        }
#endif
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS row id=%s face=%d house=%s actor=%s pick=%d level=%s label=%s folder=%s mesh=%s words=\"%s\" form=%s vertical=%d at=(%.0f,%.0f,%.0f) normal=(%.2f,%.2f,%.2f) box_cm=(%.0fx%.0f) plane_cm=(%.0fx%.0f) tex=%dx%d cap_cm=%.1f spacing_em=%.2f letter_px=%d blank=%d role=%s colour=(%.3f,%.3f,%.3f) glow=%.2f hide_pack=%d font=%s"),
            *Row.Id, FaceIndex, *Row.House, Part->GetOwner() ? *Part->GetOwner()->GetName() : TEXT("?"), Row.Pick,
            Part->GetOwner() ? *FPaths::GetBaseFilename(Part->GetOwner()->GetOutermost()->GetName()) : TEXT("?"), *Label, *Folder, *Mesh->GetName(), *Row.Words,
            bBoard ? TEXT("Board") : (bTube ? TEXT("Tube") : TEXT("Flat")), bVertical ? 1 : 0, Centre.X, Centre.Y, Centre.Z, Nw.X, Nw.Y, Nw.Z, BoxW, BoxH, PlaneW, PlaneH,
            Art.W, Art.H, bRender ? Art.CapCm : CapCm, Art.SpacingEm, Art.LetterPixels, Row.bBlank ? 1 : 0, *From, Main.R, Main.G, Main.B, Glow, Row.bHidePack ? 1 : 0,
            FontLine.IsEmpty() ? *FontName : *FontLine);
    }
    return Row.PlaneCount > 0;
}

void UPalmMapBeachOursSigns::Follow()
{
    for (const FSignRow& Row : Rows)
    {
        const UStaticMeshComponent* Part = Row.AnchorPart.Get();
        if (!Part || Row.PlaneCount < 1) continue;
        if (!Part->GetComponentTransform().Equals(Row.AnchorAt, .05))
        {
            AskRebuild(false, TEXT("a model of the pack stands somewhere else"));
            return;
        }
    }
}

void UPalmMapBeachOursSigns::Tick(float DeltaTime)
{
    ++Ticks;

    if (const float DayNow = SignDayWanted(this); DayNow != GSignDay)
    {
        GSignDay = DayNow;
        for (const FSignTint& Face : GSignTints) SignTintPut(Face);
    }

    if (BuildAtTick >= 0 && Ticks >= BuildAtTick)
    {
        BuildAll(*WhyNext);
        --BuildsLeft;
        if (BuildsLeft > 0) BuildAtTick = Ticks + 3;
        else if (Blank > 0 && RetryLeft > 0) { --RetryLeft; BuildAtTick = Ticks + 10; WhyNext = TEXT("a row came out blank: once more"); }
        else BuildAtTick = -1;
        return;
    }
    if (Ticks % 30 != 0) return;
    if (bLookAgain && bBuilt && BuildAtTick < 0)
    {
        bLookAgain = false;
        const int32 Had = Found;
        if (FindAnchors() > Had) { WhyNext = TEXT("more of the map has arrived"); BuildAtTick = Ticks + 1; BuildsLeft = 1; RetryLeft = 3; }
    }
    if (bBuilt && BuildAtTick < 0) Follow();
    if (bShown) KeepSeen();
#if PALM_OURS_SIGNS_WITH_NAMES
    if (!bNamesSynced)
    {
        const int32 Set = UPalmMapBeachOursNames::SetNow(GetWorld());
        if (Set >= 0)
        {
            bNamesSynced = true;
            if (!bSwitchGiven && (Set == 1) != bShown) Put(Set == 1, false, TEXT("the names' set at the start"));
        }
    }
#endif
}

void UPalmMapBeachOursSigns::KeepSeen()
{
    for (const TWeakObjectPtr<UStaticMeshComponent>& Weak : Kept)
        if (UStaticMeshComponent* Part = Weak.Get())
            if (!Part->IsVisible()) Part->SetVisibility(true, false);
}

void UPalmMapBeachOursSigns::Census(const FString& Word)
{
    UWorld* World = GetWorld();
    if (!World) return;
    int32 Count = 0;
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor || Actor == Holder) continue;
            Parts.Reset();
            Actor->GetComponents(Parts);
            for (UStaticMeshComponent* Part : Parts)
            {
                const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
                if (!Mesh || !Mesh->GetName().Contains(Word)) continue;
                if (++Count > 400) continue;
                FString Folder, Label, Mats;
#if WITH_EDITOR
                Folder = Actor->GetFolderPath().ToString();
                Label = Actor->GetActorLabel();
#endif
                for (int32 I = 0; I < Part->GetNumMaterials() && I < 6; ++I)
                    Mats += (I ? TEXT(",") : TEXT("")) + (Part->GetMaterial(I) ? Part->GetMaterial(I)->GetName() : FString(TEXT("none")));
                const FBox Box = Mesh->GetBoundingBox();
                const FTransform At = Part->GetComponentTransform();
                const FRotator Rot = At.Rotator();
                UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS piece mesh=%s actor=%s label=%s folder=%s at=(%.0f,%.0f,%.0f) yaw=%.1f pitch=%.1f roll=%.1f scale=(%.2f,%.2f,%.2f) box=(%.0f,%.0f,%.0f)(%.0f,%.0f,%.0f) visible=%d materials=%s"),
                    *Mesh->GetName(), *Actor->GetName(), *Label, *Folder, At.GetLocation().X, At.GetLocation().Y, At.GetLocation().Z, Rot.Yaw, Rot.Pitch, Rot.Roll,
                    At.GetScale3D().X, At.GetScale3D().Y, At.GetScale3D().Z, Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z, Part->IsVisible() ? 1 : 0, *Mats);
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SIGNS census word=%s pieces=%d (the first 400 are written)"), *Word, Count);
}

FString UPalmMapBeachOursSigns::StatusLine() const
{
    int32 Hidden = 0;
    for (const FSignRow& Row : Rows) Hidden += Row.bPackHidden ? 1 : 0;
    return FString::Printf(TEXT("shown=%d style=%d(%s) styles=%d palette=%s rows=%d found=%d planes=%d blank=%d pack_models_hidden=%d builds=%d last_build_ms=%.1f texture_kb=%lld ini=%s ticks=%d"),
        bShown ? 1 : 0, Style, *StyleNameOf(Style), StyleCount(), GPalette.IsEmpty() ? TEXT("-") : *GPalette, Rows.Num(), Found, Planes.Num(), Blank, Hidden, Builds,
        LastBuildMs, TextureBytes / 1024, GIniFound ? TEXT("file") : TEXT("MISSING"), Ticks);
}
