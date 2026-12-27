#include "PalmMapBeachLook.h"
#include "PalmCityState.h"
#include "PalmMap.h"
#include "PalmHotelLobby.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/DecalComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/DecalActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UObject/StrongObjectPtr.h"
#if WITH_EDITOR
#include "TextureCompiler.h"
#endif
#include "PalmReferenceSurfaces.inl"

bool PalmClipLook();

namespace
{

#define PALM_LOOK_SET_A \
    TEXT("WetDecals=Puddle,WetTires\nWetDecalOpacity=1.0\nWetDecalRoughness=0.3\nReflectionsMaxRoughness=0.8\n") \
    TEXT("SunShaftBloom=1\nSunShaftBloomScale=0.35\nSunShaftBloomThreshold=0.1\nSunShaftBloomMaxBrightness=100\n") \
    TEXT("SunShaftOcclusion=1\nSunShaftOcclusionDarkness=0.35\nSunShaftOcclusionDepthRange=100000\n") \
    TEXT("ExposureMin=0\nExposureMax=0\n")
#define PALM_LOOK_SOFT TEXT("GlowLobe4Tint=0.5\nGlowLobe5Tint=0.5\nFilmToe=0.50\nFilmSlope=0.84\nFlareIntensity=0\n")
const TCHAR* const GLookBuiltIn =
    TEXT("[PalmBeachLook]\nLevel=Lighting_Sunset_02\nPreset=M2\n")
    TEXT("[M1]\n") PALM_LOOK_SET_A PALM_LOOK_SOFT TEXT("GradeContrast=1.05\nGradeShadowsGain=0.9\n")
    TEXT("[M2]\n") PALM_LOOK_SET_A PALM_LOOK_SOFT TEXT("ShadowContrast=0.85\n")
    TEXT("[M3]\n") PALM_LOOK_SET_A PALM_LOOK_SOFT TEXT("ShadowContrast=0.70\n");
#undef PALM_LOOK_SET_A
#undef PALM_LOOK_SOFT

const TCHAR* const GLookHead = TEXT("PalmBeachLook");

TAutoConsoleVariable<int32> CVarCineLight(TEXT("palm.CineLight"), 1,
    TEXT("1 = the lines of Config/DefaultPalmBeachLook.ini that begin with Cine count: less dust of light before a low sun, and a night whose corners keep a shape; 0 = the numbers without them, as before. At once, while the clock runs."), ECVF_Default);

TAutoConsoleVariable<int32> CVarEveningLight(TEXT("palm.EveningLight"), 1,
    TEXT("1 = the lines of Config/DefaultPalmBeachLook.ini that begin with Eve count, from about half past four until eight in the evening: a lit side and a shaded side on everybody, a sky of several colours, another evening before the sun is down than after; 0 = the numbers without them, as before. At once, while the clock runs."), ECVF_Default);

bool ForEvening(const FString& Key) { return Key.StartsWith(TEXT("Eve"), ESearchCase::IgnoreCase); }

struct FLookPreset
{
    FString Name;
    TArray<TPair<FString, FString>> Lines;
};

TMap<FString, FLookPreset> GLookSections;
bool GLookRead = false, GLookFromFile = false;

void ParseLook(const FString& Text, TMap<FString, FLookPreset>& Out)
{
    TArray<FString> Lines;
    Text.ParseIntoArrayLines(Lines, false);
    FString Section;
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line.StartsWith(TEXT(";")) || Line.StartsWith(TEXT("#"))) continue;
        if (Line.StartsWith(TEXT("[")) && Line.EndsWith(TEXT("]")))
        {
            Section = Line.Mid(1, Line.Len() - 2).TrimStartAndEnd();
            if (!Section.IsEmpty()) Out.FindOrAdd(Section).Name = Section;
            continue;
        }
        FString Key, Value;
        if (Section.IsEmpty() || !Line.Split(TEXT("="), &Key, &Value)) continue;
        int32 Note = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Note)) Value.LeftInline(Note);
        Key.TrimStartAndEndInline();
        Value.TrimStartAndEndInline();
        if (Key.Equals(TEXT("Base"), ESearchCase::IgnoreCase))
        {
            // The lines of a preset further up come first, its own after them: the last of two equal keys counts.
            if (const FLookPreset* Base = Out.Find(Value))
            {
                // Those for the evening light stay behind: the mornings are built on the evenings.
                const TArray<TPair<FString, FString>> Theirs = Base->Lines.FilterByPredicate([](const TPair<FString, FString>& Line) { return !ForEvening(Line.Key); });
                Out.FindOrAdd(Section).Lines.Append(Theirs);
            }
            continue;
        }
        if (!Key.IsEmpty()) Out.FindOrAdd(Section).Lines.Emplace(Key, Value);
    }
}

void ReadLook()
{
    GLookSections.Reset();
    GLookFromFile = false;
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultPalmBeachLook.ini"));
    FString Text;
    if (FFileHelper::LoadFileToString(Text, *Path))
    {
        ParseLook(Text, GLookSections);
        GLookFromFile = GLookSections.Num() > 1;
    }
    if (!GLookFromFile)
    {
        GLookSections.Reset();
        ParseLook(FString(GLookBuiltIn), GLookSections);
    }
    GLookRead = true;
}

const FString* LookText(const FLookPreset& Preset, const TCHAR* Key)
{
    const bool bCine = CVarCineLight.GetValueOnGameThread() != 0, bEvening = CVarEveningLight.GetValueOnGameThread() != 0;
    for (int32 I = Preset.Lines.Num() - 1; I >= 0; --I)
    {
        const TPair<FString, FString>& Line = Preset.Lines[I];
        const bool bSecond = Line.Key.StartsWith(TEXT("Cine"), ESearchCase::IgnoreCase), bThird = ForEvening(Line.Key);
        if ((bCine || !bSecond) && (bEvening || !bThird) && FCString::Stricmp(*Line.Key + (bSecond ? 4 : bThird ? 3 : 0), Key) == 0) return Line.Value.IsEmpty() ? nullptr : &Line.Value;
    }
    return nullptr;
}

// RefDay and what is built on it bring a sun, a sky and a fog of their own; the others keep the level's.
bool BringsSun(const FString& Name)
{
    const FLookPreset* Preset = GLookSections.Find(Name);
    return Preset && LookText(*Preset, TEXT("SunPitch"));
}

bool LookNum(const FLookPreset& Preset, const TCHAR* Key, float& Out)
{
    const FString* Text = LookText(Preset, Key);
    if (!Text) return false;
    Out = FCString::Atof(**Text);
    return true;
}

bool LookParts(const FLookPreset& Preset, const TCHAR* Key, TArray<float>& Out)
{
    Out.Reset();
    const FString* Text = LookText(Preset, Key);
    if (!Text) return false;
    TArray<FString> Parts;
    Text->ParseIntoArray(Parts, TEXT(","), true);
    for (const FString& Part : Parts) Out.Add(FCString::Atof(*Part.TrimStartAndEnd()));
    return Out.Num() == 1 || Out.Num() == 3 || Out.Num() == 4;
}

FString HeadText(const TCHAR* Key, const TCHAR* Default)
{
    if (!GLookRead) ReadLook();
    const FLookPreset* Head = GLookSections.Find(GLookHead);
    const FString* Text = Head ? LookText(*Head, Key) : nullptr;
    return Text ? *Text : FString(Default);
}

FString PresetNames()
{
    FString Names;
    for (const TPair<FString, FLookPreset>& Section : GLookSections)
        if (!Section.Key.Equals(GLookHead, ESearchCase::IgnoreCase)) Names += (Names.IsEmpty() ? TEXT("") : TEXT(",")) + Section.Value.Name;
    return Names;
}

struct FVolNum
{
    const TCHAR* Key;
    float& (*Ref)(FPostProcessSettings&);
    bool (*Has)(const FPostProcessSettings&);
    void (*Put)(FPostProcessSettings&, bool);
};
struct FVolColour
{
    const TCHAR* Key;
    FLinearColor& (*Ref)(FPostProcessSettings&);
    bool (*Has)(const FPostProcessSettings&);
    void (*Put)(FPostProcessSettings&, bool);
};
struct FVolVector
{
    const TCHAR* Key;
    FVector4& (*Ref)(FPostProcessSettings&);
    bool (*Has)(const FPostProcessSettings&);
    void (*Put)(FPostProcessSettings&, bool);
};
#define PALM_LOOK_NUM(KeyText, Member) { TEXT(KeyText), [](FPostProcessSettings& S) -> float& { return S.Member; }, \
    [](const FPostProcessSettings& S) -> bool { return S.bOverride_##Member != 0; }, [](FPostProcessSettings& S, bool bOn) { S.bOverride_##Member = bOn; } }
#define PALM_LOOK_COLOUR(KeyText, Member) { TEXT(KeyText), [](FPostProcessSettings& S) -> FLinearColor& { return S.Member; }, \
    [](const FPostProcessSettings& S) -> bool { return S.bOverride_##Member != 0; }, [](FPostProcessSettings& S, bool bOn) { S.bOverride_##Member = bOn; } }
#define PALM_LOOK_VECTOR(KeyText, Member) { TEXT(KeyText), [](FPostProcessSettings& S) -> FVector4& { return S.Member; }, \
    [](const FPostProcessSettings& S) -> bool { return S.bOverride_##Member != 0; }, [](FPostProcessSettings& S, bool bOn) { S.bOverride_##Member = bOn; } }
const FVolNum GVolNums[] = {
    PALM_LOOK_NUM("FilmToe", FilmToe),
    PALM_LOOK_NUM("FilmSlope", FilmSlope),
    PALM_LOOK_NUM("ShadowContrast", LocalExposureShadowContrastScale),
    PALM_LOOK_NUM("HighlightContrast", LocalExposureHighlightContrastScale),
    PALM_LOOK_NUM("GlowIntensity", BloomIntensity),
    PALM_LOOK_NUM("GlowThreshold", BloomThreshold),
    PALM_LOOK_NUM("GlowSize", BloomSizeScale),
    PALM_LOOK_NUM("ExposureBias", AutoExposureBias),
    PALM_LOOK_NUM("ExposureBiasDelta", AutoExposureBias),
    PALM_LOOK_NUM("WhiteTemp", WhiteTemp),
    PALM_LOOK_NUM("WhiteTint", WhiteTint),
    PALM_LOOK_NUM("GradeIntensity", ColorGradingIntensity),
    PALM_LOOK_NUM("FilmGrain", FilmGrainIntensity),
    PALM_LOOK_NUM("MotionBlur", MotionBlurAmount),
    PALM_LOOK_NUM("SkylightLeaking", LumenSkylightLeaking),
    PALM_LOOK_NUM("Vignette", VignetteIntensity),
    PALM_LOOK_NUM("FlareIntensity", LensFlareIntensity),
    PALM_LOOK_NUM("FlareThreshold", LensFlareThreshold),
    PALM_LOOK_NUM("FlareBokehSize", LensFlareBokehSize),
};
const FVolColour GVolColours[] = {
    PALM_LOOK_COLOUR("GlowLobe4Tint", Bloom4Tint),
    PALM_LOOK_COLOUR("GlowLobe5Tint", Bloom5Tint),
    PALM_LOOK_COLOUR("SceneTint", SceneColorTint),
};
const FVolVector GVolVectors[] = {
    PALM_LOOK_VECTOR("GradeContrast", ColorContrast),
    PALM_LOOK_VECTOR("GradeShadowsGain", ColorGainShadows),
    PALM_LOOK_VECTOR("GradeMidtonesGain", ColorGainMidtones),
    PALM_LOOK_VECTOR("GradeHighlightsGain", ColorGainHighlights),
    PALM_LOOK_VECTOR("GradeHighlightsContrast", ColorContrastHighlights),
    PALM_LOOK_VECTOR("GradeShadowsOffset", ColorOffsetShadows),
    PALM_LOOK_VECTOR("GradeSaturation", ColorSaturation),
};
#undef PALM_LOOK_NUM
#undef PALM_LOOK_COLOUR
#undef PALM_LOOK_VECTOR

struct FKeptConsole { FString Name, Was; };
struct FKeptSun
{
    TWeakObjectPtr<UDirectionalLightComponent> Sun;
    bool bBloom = false, bOcclusion = false;
    float Scale = 0.f, Threshold = 0.f, MaxBrightness = 0.f, Darkness = 0.f, Depth = 0.f;
};
struct FKeptNum { int32 Index = 0; float Was = 0.f; bool bWas = false; };
struct FKeptColour { int32 Index = 0; FLinearColor Was = FLinearColor::Black; bool bWas = false; };
struct FKeptVector { int32 Index = 0; FVector4 Was = FVector4(0., 0., 0., 0.); bool bWas = false; };
struct FKeptVolume
{
    TWeakObjectPtr<APostProcessVolume> Volume;
    TArray<FKeptNum> Nums;
    TArray<FKeptColour> Colours;
    TArray<FKeptVector> Vectors;
};
struct FKeptDecal
{
    TWeakObjectPtr<UDecalComponent> Decal;
    TWeakObjectPtr<UMaterialInterface> Was;
    TWeakObjectPtr<UMaterialInstanceDynamic> Ours;
    TStrongObjectPtr<UMaterialInstanceDynamic> PreviousInstance;
};

#include "PalmReferenceDay.inl"
#include "PalmWeatherLook.inl"

struct FLook
{
    TWeakObjectPtr<UWorld> World;
    TWeakObjectPtr<ULevel> Level;
    FString LevelName;
    FString Preset;
    FString BeforeDark;
    TSharedPtr<FStreamableHandle> DarkSky;
    bool bWanted = true;
    bool bNight = false;
    bool bApplied = false;
    int32 Applies = 0, Set = 0, Missed = 0, SetDecals = 0, SetSun = 0, SetVolume = 0, SetConsole = 0;
    TArray<FKeptConsole> Console;
    TArray<FKeptSun> Suns;
    TArray<FKeptVolume> Volumes;
    TArray<FKeptDecal> Decals;
    TArray<FString> DecalNames;
    float DecalOpacity = -1.f, DecalRoughness = -1.f;
    TUniquePtr<FReferenceDay> Reference;
    TUniquePtr<FLookLive> Live;         // what the weather's clock has changed on the look that is on; gone with it
    bool bByName = false;               // somebody asked for a preset by name: the clock keeps its hands off
    float WetWalk = -1.f, WetDecal = -1.f;
    // The film of water on the roads and walks: one plain picture for every step of it, and the pictures it stands in for.
    struct FDryMap { TWeakObjectPtr<UMaterialInstanceDynamic> Of; FName Key; TWeakObjectPtr<UTexture> Was; };
    TArray<FDryMap> DryMaps;
    TArray<TStrongObjectPtr<UTexture2D>> Films;
    int32 Film = 0;
    bool bAllowReference = false;
};
FLook GLook;
bool GLookHooked = false;

void PutBack(FLook& L, const TCHAR* Why, bool bSay);
void LevelCameIn(ULevel* Level, UWorld* World);

void UpdateReferenceDay(UWorld* World, ELevelTick, float)
{
    if (GLook.Reference && GLook.World.Get() == World)
        GLook.Reference->Update(*World);
}

void WorldEnds(UWorld* World, bool, bool)
{

    if (World && GLook.World.Get() == World)
    {
        if (GLook.bApplied) PutBack(GLook, TEXT("the world ends"), true);
        GLook = FLook();
    }
}

FLook& LookOf(UWorld& World)
{
    if (!GLookRead) ReadLook();
    if (GLook.World.Get() != &World)
    {
        GLook = FLook();
        GLook.World = &World;
        GLook.Preset = HeadText(TEXT("Preset"), TEXT("M2"));
        int32 Wanted = 1;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmLook="), Wanted)) GLook.bWanted = Wanted != 0;
        FString Name;
        if (FParse::Value(FCommandLine::Get(), TEXT("-PalmLookPreset="), Name, false) && !Name.IsEmpty())
        {
            if (GLookSections.Contains(Name) && !Name.Equals(GLookHead, ESearchCase::IgnoreCase)) GLook.Preset = GLookSections[Name].Name;
            else UE_LOG(LogTemp, Warning, TEXT("PALM_LOOK -PalmLookPreset=%s is no preset of the ini (%s): %s stays"), *Name, *PresetNames(), *GLook.Preset);
        }
        GLook.bAllowReference = BringsSun(Name);
        if (!GLook.bAllowReference && BringsSun(GLook.Preset)) GLook.Preset = TEXT("M2");
        if (!GLookHooked)
        {
            GLookHooked = true;
            FWorldDelegates::OnWorldCleanup.AddStatic(&WorldEnds);
            FWorldDelegates::LevelAddedToWorld.AddStatic(&LevelCameIn);
            FWorldDelegates::OnWorldPostActorTick.AddStatic(&UpdateReferenceDay);
        }
    }
    return GLook;
}

bool SetConsole(FLook& L, const FString& Name, const FString& Value)
{
    IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Name);
    if (!Var) return false;
    bool bKnown = false;
    for (const FKeptConsole& Kept : L.Console) bKnown |= Kept.Name.Equals(Name, ESearchCase::IgnoreCase);
    if (!bKnown)
    {
        FKeptConsole Kept;
        Kept.Name = Name;
        Kept.Was = Var->GetString();
        L.Console.Add(Kept);
    }
    Var->Set(*Value, ECVF_SetByConsole);
    return true;
}

int32 WetDecal(FLook& L, ADecalActor* Actor)
{
    UDecalComponent* Decal = Actor ? Actor->GetDecal() : nullptr;
    UMaterialInterface* Now = Decal ? Decal->GetDecalMaterial() : nullptr;
    if (!Now) return 0;
    UMaterialInstanceDynamic* Ours = Cast<UMaterialInstanceDynamic>(Now);
    UMaterialInterface* Base = Ours && Ours->Parent ? Ours->Parent.Get() : Now;
    const FString BaseName = Base->GetName();
    bool bWet = false;
    for (const FString& Name : L.DecalNames) bWet |= BaseName.Contains(Name, ESearchCase::CaseSensitive);
    if (!bWet) return 0;
    bool bKnown = false;
    for (const FKeptDecal& Kept : L.Decals) bKnown |= Kept.Decal.Get() == Decal;
    if (!Ours)
    {
        Ours = Decal->CreateDynamicMaterialInstance();
        if (!Ours) return -1;
    }
    if (!bKnown)
    {
        FKeptDecal Kept;
        Kept.Decal = Decal;
        Kept.Was = Base;
        if (L.Reference && Now == Ours)
        {
            Kept.Was = Now;
            Kept.PreviousInstance.Reset(Ours);
            Ours = UMaterialInstanceDynamic::Create(Base, Decal);
            if (!Ours) return -1;
            Ours->CopyInterpParameters(Kept.PreviousInstance.Get());
            Decal->SetDecalMaterial(Ours);
        }
        Kept.Ours = Ours;
        L.Decals.Add(Kept);
    }
    if (L.DecalOpacity >= 0.f) Ours->SetScalarParameterValue(TEXT("Opacity"), L.DecalOpacity);
    if (L.DecalRoughness >= 0.f) Ours->SetScalarParameterValue(TEXT("Roughness"), L.DecalRoughness);
    if (L.Reference && BaseName.Contains(TEXT("Puddle")))
        Ours->SetScalarParameterValue(TEXT("Normal Intensity"), L.Reference->PuddleNormal);
    return 1;
}

void LevelCameIn(ULevel* Level, UWorld* World)
{
    FLook& L = GLook;
    if (!Level || !World || L.World.Get() != World || !L.bApplied) return;
    if (L.Reference) L.Reference->ApplyLevel(*Level);
    if (!L.DecalNames.Num()) return;
    int32 Count = 0;
    for (AActor* Actor : Level->Actors)
        if (ADecalActor* Decal = Cast<ADecalActor>(Actor))
            if (WetDecal(L, Decal) > 0) ++Count;
    if (!Count) return;
    L.SetDecals += Count;
    L.Set += Count;
    UE_LOG(LogTemp, Display, TEXT("PALM_LOOK later decals=%d of a level that came in (%s): %d in all"), Count, *FPackageName::GetShortName(Level->GetOutermost()->GetName()), L.SetDecals);
}

void Apply(FLook& L, const TCHAR* Why)
{
    UWorld* World = L.World.Get();
    ULevel* Level = L.Level.Get();
    if (!World || !Level) return;
    if (L.bApplied) PutBack(L, TEXT("laid on anew"), false);
    L.Set = L.Missed = L.SetDecals = L.SetSun = L.SetVolume = L.SetConsole = 0;
    const FLookPreset* Preset = GLookSections.Find(L.Preset);
    if (!Preset || L.Preset.Equals(GLookHead, ESearchCase::IgnoreCase))
    {
        L.Missed = 1;
        UE_LOG(LogTemp, Warning, TEXT("PALM_LOOK %s preset=%s level=%s set=0 missed=1 (the ini has no such preset: %s; the level's own values stay)"),
            L.Applies ? TEXT("on") : TEXT("start"), *L.Preset, *L.LevelName, *PresetNames());
        return;
    }
    L.bApplied = true;
    if (L.bAllowReference && BringsSun(L.Preset))
        L.Reference = MakeUnique<FReferenceDay>(*Preset);

    const TCHAR* const Named[3][2] = {
        {TEXT("ReflectionsMaxRoughness"), TEXT("r.Lumen.Reflections.MaxRoughnessToTrace")},
        {TEXT("ExposureMin"), TEXT("palm.Map.ExposureMin")},
        {TEXT("ExposureMax"), TEXT("palm.Map.ExposureMax")}};
    for (int32 I = 0; I < 3; ++I)
        if (const FString* Text = LookText(*Preset, Named[I][0]))
        {
            if (SetConsole(L, FString(Named[I][1]), *Text)) ++L.SetConsole; else ++L.Missed;
        }
    for (const TPair<FString, FString>& Line : Preset->Lines)
    {
        FString Name, Value;
        if (!Line.Key.StartsWith(TEXT("Console"), ESearchCase::IgnoreCase) || !Line.Value.Split(TEXT(" "), &Name, &Value)) continue;
        if (SetConsole(L, Name.TrimStartAndEnd(), Value.TrimStartAndEnd())) ++L.SetConsole; else ++L.Missed;
    }

    L.DecalNames.Reset();
    L.DecalOpacity = L.DecalRoughness = -1.f;
    if (const FString* Names = LookText(*Preset, TEXT("WetDecals"))) Names->ParseIntoArray(L.DecalNames, TEXT(","), true);
    for (FString& Name : L.DecalNames) Name.TrimStartAndEndInline();
    const bool bOpacity = LookNum(*Preset, TEXT("WetDecalOpacity"), L.DecalOpacity), bRoughness = LookNum(*Preset, TEXT("WetDecalRoughness"), L.DecalRoughness);
    if (!bOpacity) L.DecalOpacity = -1.f;
    if (!bRoughness) L.DecalRoughness = -1.f;
    if (L.DecalNames.Num() && (bOpacity || bRoughness))
    {
        for (TActorIterator<ADecalActor> It(World); It; ++It)
        {
            const int32 Done = WetDecal(L, *It);
            if (Done > 0) ++L.SetDecals; else if (Done < 0) ++L.Missed;
        }
        if (!L.SetDecals) ++L.Missed;
    }
    else L.DecalNames.Reset();

    TArray<UDirectionalLightComponent*> Suns;
    TArray<APostProcessVolume*> Volumes;
    for (AActor* Actor : Level->Actors)
    {
        if (ADirectionalLight* Light = Cast<ADirectionalLight>(Actor))
        {
            UDirectionalLightComponent* Sun = Cast<UDirectionalLightComponent>(Light->GetLightComponent());
            if (Sun && Sun->IsVisible()) Suns.Add(Sun);
        }
        else if (APostProcessVolume* Volume = Cast<APostProcessVolume>(Actor))
        {
            if (Volume->bEnabled) Volumes.Add(Volume);
        }
    }

    float Bloom = 0.f, Scale = 0.f, Threshold = 0.f, MaxBrightness = 0.f, Occlusion = 0.f, Darkness = 0.f, Depth = 0.f;
    const bool bBloom = LookNum(*Preset, TEXT("SunShaftBloom"), Bloom), bScale = LookNum(*Preset, TEXT("SunShaftBloomScale"), Scale),
        bThreshold = LookNum(*Preset, TEXT("SunShaftBloomThreshold"), Threshold), bMaxBrightness = LookNum(*Preset, TEXT("SunShaftBloomMaxBrightness"), MaxBrightness),
        bOcclusion = LookNum(*Preset, TEXT("SunShaftOcclusion"), Occlusion), bDarkness = LookNum(*Preset, TEXT("SunShaftOcclusionDarkness"), Darkness),
        bDepth = LookNum(*Preset, TEXT("SunShaftOcclusionDepthRange"), Depth);
    const int32 SunAsked = (bBloom ? 1 : 0) + (bScale ? 1 : 0) + (bThreshold ? 1 : 0) + (bMaxBrightness ? 1 : 0) + (bOcclusion ? 1 : 0) + (bDarkness ? 1 : 0) + (bDepth ? 1 : 0);
    if (SunAsked && !Suns.Num()) L.Missed += SunAsked;
    if (SunAsked)
        for (UDirectionalLightComponent* Sun : Suns)
        {
            FKeptSun Kept;
            Kept.Sun = Sun;
            Kept.bBloom = Sun->bEnableLightShaftBloom;
            Kept.Scale = Sun->BloomScale;
            Kept.Threshold = Sun->BloomThreshold;
            Kept.MaxBrightness = Sun->BloomMaxBrightness;
            Kept.bOcclusion = Sun->bEnableLightShaftOcclusion;
            Kept.Darkness = Sun->OcclusionMaskDarkness;
            Kept.Depth = Sun->OcclusionDepthRange;
            L.Suns.Add(Kept);
            if (bBloom) Sun->bEnableLightShaftBloom = Bloom != 0.f;
            if (bScale) Sun->BloomScale = Scale;
            if (bThreshold) Sun->BloomThreshold = Threshold;
            if (bMaxBrightness) Sun->BloomMaxBrightness = MaxBrightness;
            if (bOcclusion) Sun->bEnableLightShaftOcclusion = Occlusion != 0.f;
            if (bDarkness) Sun->OcclusionMaskDarkness = Darkness;
            if (bDepth) Sun->OcclusionDepthRange = Depth;
            Sun->MarkRenderStateDirty();
            L.SetSun += SunAsked;
        }

#if WITH_EDITOR
    // Until the editor has built a texture it shows a stand-in, and the one for a colour table is plain white. Mixed into every
    // pixel at GradeIntensity it looks like thick haze, for as long as the table waits behind the other textures of the map.
    TArray<UTexture*> Tables;
    for (APostProcessVolume* Volume : Volumes)
        if (UTexture* Table = Volume->Settings.ColorGradingLUT) Tables.AddUnique(Table);
    FTextureCompilingManager::Get().FinishCompilation(Tables);
#endif
    for (APostProcessVolume* Volume : Volumes)
    {
        FKeptVolume Kept;
        Kept.Volume = Volume;
        L.Volumes.Add(Kept);
    }
    int32 VolumeAsked = 0;
    TArray<float> Parts;
    for (int32 I = 0; I < UE_ARRAY_COUNT(GVolNums); ++I)
    {
        float Wanted = 0.f;
        if (!LookNum(*Preset, GVolNums[I].Key, Wanted)) continue;
        if (FString(GVolNums[I].Key) == TEXT("FlareIntensity") && PalmClipLook()) continue;
        ++VolumeAsked;
        for (FKeptVolume& Kept : L.Volumes)
        {
            FPostProcessSettings& S = Kept.Volume->Settings;
            FKeptNum Was;
            Was.Index = I;
            Was.Was = GVolNums[I].Ref(S);
            Was.bWas = GVolNums[I].Has(S);
            Kept.Nums.Add(Was);
            GVolNums[I].Ref(S) = FCString::Strcmp(GVolNums[I].Key, TEXT("ExposureBiasDelta")) == 0 ? Was.Was + Wanted : Wanted;
            GVolNums[I].Put(S, true);
            ++L.SetVolume;
        }
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(GVolColours); ++I)
    {
        if (!LookParts(*Preset, GVolColours[I].Key, Parts)) continue;
        ++VolumeAsked;
        for (FKeptVolume& Kept : L.Volumes)
        {
            FPostProcessSettings& S = Kept.Volume->Settings;
            FKeptColour Was;
            Was.Index = I;
            Was.Was = GVolColours[I].Ref(S);
            Was.bWas = GVolColours[I].Has(S);
            Kept.Colours.Add(Was);
            FLinearColor Wanted = Was.Was;
            Wanted.R = Parts[0];
            Wanted.G = Parts.Num() > 1 ? Parts[1] : Parts[0];
            Wanted.B = Parts.Num() > 1 ? Parts[2] : Parts[0];
            if (Parts.Num() == 4) Wanted.A = Parts[3];
            GVolColours[I].Ref(S) = Wanted;
            GVolColours[I].Put(S, true);
            ++L.SetVolume;
        }
    }
    for (int32 I = 0; I < UE_ARRAY_COUNT(GVolVectors); ++I)
    {
        if (!LookParts(*Preset, GVolVectors[I].Key, Parts)) continue;
        ++VolumeAsked;
        for (FKeptVolume& Kept : L.Volumes)
        {
            FPostProcessSettings& S = Kept.Volume->Settings;
            FKeptVector Was;
            Was.Index = I;
            Was.Was = GVolVectors[I].Ref(S);
            Was.bWas = GVolVectors[I].Has(S);
            Kept.Vectors.Add(Was);
            FVector4 Wanted = Was.Was;
            Wanted.X = Parts[0];
            Wanted.Y = Parts.Num() > 1 ? Parts[1] : Parts[0];
            Wanted.Z = Parts.Num() > 1 ? Parts[2] : Parts[0];
            if (Parts.Num() == 4) Wanted.W = Parts[3];
            GVolVectors[I].Ref(S) = Wanted;
            GVolVectors[I].Put(S, true);
            ++L.SetVolume;
        }
    }
    if (VolumeAsked && !Volumes.Num()) L.Missed += VolumeAsked;
    if (L.Reference) L.Missed += L.Reference->Apply(*World, *Level, *Preset, Volumes);

    L.Set = L.SetDecals + L.SetSun + L.SetVolume + L.SetConsole;
    UE_LOG(LogTemp, Display, TEXT("PALM_LOOK %s preset=%s level=%s set=%d missed=%d (decals=%d sun_values=%d volume_values=%d console=%d; suns=%d volumes=%d) ini=%s why=%s (set on what the pack's level holds, in memory: no light made, nothing saved; palm.Map.Look 0 puts the level's own values back)"),
        L.Applies ? TEXT("on") : TEXT("start"), *Preset->Name, *L.LevelName, L.Set, L.Missed, L.SetDecals, L.SetSun, L.SetVolume, L.SetConsole, Suns.Num(), Volumes.Num(),
        GLookFromFile ? TEXT("file") : TEXT("built-in"), Why);
    ++L.Applies;
}

void PutBack(FLook& L, const TCHAR* Why, bool bSay)
{
    int32 Count = 0, Gone = 0;
    L.Live.Reset();
    L.WetWalk = L.WetDecal = -1.f;
    L.DryMaps.Reset();
    L.Films.Reset();
    L.Film = 0;
    if (L.Reference)
    {
        L.Reference->Restore();
        L.Reference.Reset();
    }
    for (FKeptDecal& Kept : L.Decals)
    {
        UDecalComponent* Decal = Kept.Decal.Get();
        UMaterialInterface* Was = Kept.Was.Get();
        if (!Decal || !Was) { ++Gone; continue; }
        Decal->SetDecalMaterial(Was);
        ++Count;
    }
    for (FKeptSun& Kept : L.Suns)
    {
        UDirectionalLightComponent* Sun = Kept.Sun.Get();
        if (!Sun) { ++Gone; continue; }
        Sun->bEnableLightShaftBloom = Kept.bBloom;
        Sun->BloomScale = Kept.Scale;
        Sun->BloomThreshold = Kept.Threshold;
        Sun->BloomMaxBrightness = Kept.MaxBrightness;
        Sun->bEnableLightShaftOcclusion = Kept.bOcclusion;
        Sun->OcclusionMaskDarkness = Kept.Darkness;
        Sun->OcclusionDepthRange = Kept.Depth;
        Sun->MarkRenderStateDirty();
        Count += 7;
    }
    for (FKeptVolume& Kept : L.Volumes)
    {
        APostProcessVolume* Volume = Kept.Volume.Get();
        if (!Volume) { ++Gone; continue; }
        FPostProcessSettings& S = Volume->Settings;
        for (int32 I = Kept.Nums.Num() - 1; I >= 0; --I)
        {
            GVolNums[Kept.Nums[I].Index].Ref(S) = Kept.Nums[I].Was;
            GVolNums[Kept.Nums[I].Index].Put(S, Kept.Nums[I].bWas);
            ++Count;
        }
        for (int32 I = Kept.Colours.Num() - 1; I >= 0; --I)
        {
            GVolColours[Kept.Colours[I].Index].Ref(S) = Kept.Colours[I].Was;
            GVolColours[Kept.Colours[I].Index].Put(S, Kept.Colours[I].bWas);
            ++Count;
        }
        for (int32 I = Kept.Vectors.Num() - 1; I >= 0; --I)
        {
            GVolVectors[Kept.Vectors[I].Index].Ref(S) = Kept.Vectors[I].Was;
            GVolVectors[Kept.Vectors[I].Index].Put(S, Kept.Vectors[I].bWas);
            ++Count;
        }
    }
    for (int32 I = L.Console.Num() - 1; I >= 0; --I)
        if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*L.Console[I].Name))
        {
            Var->Set(*L.Console[I].Was, ECVF_SetByConsole);
            ++Count;
        }
    L.Decals.Reset();
    L.Suns.Reset();
    L.Volumes.Reset();
    L.Console.Reset();
    L.DecalNames.Reset();
    L.bApplied = false;
    if (bSay)
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK off preset=%s level=%s put_back=%d gone=%d why=%s (the level's own values, as read before the look was laid on)"),
            *L.Preset, L.LevelName.IsEmpty() ? TEXT("none") : *L.LevelName, Count, Gone, Why);
}

// Has the sky of the dark look read beside the game, so that the key does not wait for the disk.
void FetchDark(FLook& L)
{
    const FLookPreset* Dark = GLookSections.Find(HeadText(TEXT("Dark"), TEXT("")));
    if (!Dark || !L.Reference || L.DarkSky) return;
    TArray<FSoftObjectPath> Skies;
    for (const TCHAR* Key : { TEXT("SkyHDRI"), TEXT("DomeHDRI") })
        if (const FSoftObjectPath Path = FReferenceDay::CubePath(*Dark, Key); Path.IsValid()) Skies.AddUnique(Path);
    if (Skies.Num()) L.DarkSky = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Skies));
}

FString StatusOf(const FLook& L)
{
    return FString::Printf(TEXT("preset=%s wanted=%d night_level=%s looks_level=%s applied=%d set=%d missed=%d decals=%d sun_values=%d volume_values=%d console=%d applies=%d ini=%s presets=%s"),
        *L.Preset, L.bWanted ? 1 : 0, L.LevelName.IsEmpty() ? TEXT("none") : *L.LevelName, *HeadText(TEXT("Level"), TEXT("Lighting_Sunset_02")), L.bApplied ? 1 : 0,
        L.bApplied ? L.Set : 0, L.bApplied ? L.Missed : 0, L.bApplied ? L.SetDecals : 0, L.bApplied ? L.SetSun : 0, L.bApplied ? L.SetVolume : 0, L.bApplied ? L.SetConsole : 0,
        L.Applies, GLookFromFile ? TEXT("file") : TEXT("built-in"), *PresetNames());
}

void Follow(FLook& L, const TCHAR* Why)
{
    const bool bShould = L.bWanted && L.bNight && L.Level.IsValid();
    if (bShould) Apply(L, Why);
    else if (L.bApplied) PutBack(L, Why, true);
    else UE_LOG(LogTemp, Display, TEXT("PALM_LOOK not laid on now (%s): %s"), Why, *StatusOf(L));
}

bool LookWorld(UWorld* World, const TCHAR* What)
{
    if (World && PalmMap::Of(World).bBeachLook) return true;
    UE_LOG(LogTemp, Display, TEXT("PALM_LOOK %s: this map has no look of its own: nothing done"), What);
    return false;
}

FAutoConsoleCommandWithWorldAndArgs CmdLook(TEXT("palm.Map.Look"),
    TEXT("palm.Map.Look 0|1: the night level's own values (0) or the look of Config/DefaultPalmBeachLook.ini (1) on a map whose record has one, in the running game. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!LookWorld(World, TEXT("console"))) return;
        FLook& L = LookOf(*World);
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_LOOK status %s"), *StatusOf(L)); return; }
        L.bWanted = FCString::Atoi(*Args[0]) != 0;
        if (L.bWanted && L.bApplied) { UE_LOG(LogTemp, Display, TEXT("PALM_LOOK console: want=1: it is on already: nothing done (%s)"), *StatusOf(L)); return; }
        Follow(L, L.bWanted ? TEXT("console: palm.Map.Look 1") : TEXT("console: palm.Map.Look 0"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdLookPreset(TEXT("palm.Map.Look.Preset"),
    TEXT("palm.Map.Look.Preset <name>: another preset of Config/DefaultPalmBeachLook.ini (M1, M2, M3, RefDay, BlueDay, CloudDay), at once in the running game."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!LookWorld(World, TEXT("preset"))) return;
        FLook& L = LookOf(*World);
        const FLookPreset* Found = Args.Num() > 0 && !Args[0].Equals(GLookHead, ESearchCase::IgnoreCase) ? GLookSections.Find(Args[0]) : nullptr;
        if (!Found)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_LOOK preset: palm.Map.Look.Preset <one of %s> (now: %s)"), *PresetNames(), *StatusOf(L));
            return;
        }
        if (!L.bAllowReference && BringsSun(Found->Name))
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_LOOK %s requires -PalmLookPreset=RefDay (or another with a sun of its own)"), *Found->Name);
            return;
        }
        if (L.bApplied) PutBack(L, TEXT("another preset"), false);
        L.Preset = Found->Name;
        L.bByName = true;
        Follow(L, TEXT("console: palm.Map.Look.Preset"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdLookReload(TEXT("palm.Map.Look.Reload"),
    TEXT("palm.Map.Look.Reload: reads Config/DefaultPalmBeachLook.ini again and lays the preset in use on anew."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!LookWorld(World, TEXT("reload"))) return;
        FLook& L = LookOf(*World);
        if (L.bApplied) PutBack(L, TEXT("the ini is read again"), false);
        ReadLook();
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK reload ini=%s presets=%s"), GLookFromFile ? TEXT("file") : TEXT("built-in"), *PresetNames());
        Follow(L, TEXT("console: palm.Map.Look.Reload"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdLookSet(TEXT("palm.Map.Look.Set"),
    TEXT("palm.Map.Look.Set <Key> <value>: one number of the preset in use, at once in the running game (kept until palm.Map.Look.Reload or the game's end; no file is written)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!LookWorld(World, TEXT("set"))) return;
        FLook& L = LookOf(*World);
        FLookPreset* Preset = GLookSections.Find(L.Preset);
        if (Args.Num() < 2 || !Preset) { UE_LOG(LogTemp, Display, TEXT("PALM_LOOK set: palm.Map.Look.Set <Key> <value> (now: %s)"), *StatusOf(L)); return; }
        FString Value = Args[1];
        for (int32 I = 2; I < Args.Num(); ++I) Value += TEXT(" ") + Args[I];
        if (L.bApplied) PutBack(L, TEXT("one number changed"), false);
        Preset->Lines.Emplace(Args[0], Value);
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK set preset=%s key=%s value=%s"), *Preset->Name, *Args[0], *Value);
        Follow(L, TEXT("console: palm.Map.Look.Set"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdLookStatus(TEXT("palm.Map.Look.Status"), TEXT("palm.Map.Look.Status: one line of the look's state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!LookWorld(World, TEXT("status"))) return;
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK status %s"), *StatusOf(LookOf(*World)));
    }));
}

void FPalmBeachLook::NightShown(UWorld& World, ULevel* NightLevel, const FString& NightPath)
{
    if (!PalmMap::Of(&World).bBeachLook) return;
    FLook& L = LookOf(World);
    if (L.bApplied) PutBack(L, TEXT("a night level is shown anew"), true);
    const FString Short = FPackageName::GetShortName(NightPath);
    const FString Ours = HeadText(TEXT("Level"), TEXT("Lighting_Sunset_02"));
    L.LevelName = Short;
    L.bNight = NightLevel && Short.Equals(Ours, ESearchCase::IgnoreCase);
    L.Level = L.bNight ? NightLevel : nullptr;
    if (!L.bNight)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK not laid on: the night that is shown is %s and the look is made for %s (the level's own values stay)"), *Short, *Ours);
        return;
    }
    if (!L.bWanted)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_LOOK not laid on: switched off (-PalmLook=0 or palm.Map.Look 0): %s"), *StatusOf(L));
        return;
    }
    Apply(L, TEXT("the night's level is shown"));
    FetchDark(L);
}

void FPalmBeachLook::NightGone(UWorld& World)
{
    if (!PalmMap::Of(&World).bBeachLook || GLook.World.Get() != &World) return;
    FLook& L = GLook;
    if (L.bApplied) PutBack(L, TEXT("the day is given back"), true);
    if (!L.BeforeDark.IsEmpty()) L.Preset = L.BeforeDark;
    L.BeforeDark.Reset();
    L.bNight = false;
    L.Level = nullptr;
    L.LevelName.Reset();
}

bool FPalmBeachLook::GoDark(UWorld& World)
{
    FLook& L = GLook;
    const FString Dark = HeadText(TEXT("Dark"), TEXT(""));
    if (L.World.Get() != &World || !L.bApplied || !IsReferenceDay(&World) || !BringsSun(Dark)) return false;
    PutBack(L, TEXT("night falls"), false);
    L.BeforeDark = L.Preset;
    L.Preset = Dark;
    Apply(L, TEXT("night falls"));
    return true;
}

FString FPalmBeachLook::Status(const UWorld* World)
{
    if (!World || !PalmMap::Of(World).bBeachLook) return TEXT("no look on this map");
    if (GLook.World.Get() != World) return TEXT("not asked yet");
    return StatusOf(GLook);
}

bool FPalmBeachLook::IsReferenceDay(const UWorld* World)
{
    return GLook.Reference && GLook.Reference->Daylight > .5f && World && GLook.World.Get() == World;
}

bool FPalmBeachLook::IsReferenceNight(const UWorld* World)
{
    return GLook.Reference && GLook.Reference->Daylight <= .5f && World && GLook.World.Get() == World;
}

bool FPalmBeachLook::Follows(const UWorld* World)
{
    const FLook& L = GLook;
    return World && L.World.Get() == World && L.bApplied && L.Reference && !L.bByName && L.Preset.Equals(HeadText(TEXT("Clock"), TEXT("")), ESearchCase::IgnoreCase);
}

bool FPalmBeachLook::Blend(UWorld& World, const TCHAR* From, const TCHAR* To, float Share, const FPalmLookMods& Mods, float DeltaSeconds)
{
    if (!Follows(&World)) return false;
    FLook& L = GLook;
    if (!L.Live) L.Live = MakeUnique<FLookLive>();
    if (!L.Live->Step(World, *L.Reference, L.Volumes, From, To, Share, Mods, DeltaSeconds)) return false;
    const int32 Dark = L.Reference->Daylight <= .5f ? 1 : 0;
    if (Dark != L.Live->Dark)
    {
        // How small a lamp is left out: by day more of them than at night. The numbers are those of the two presets; the clock's night has one of its own.
        const bool bFirst = L.Live->Dark < 0;
        L.Live->Dark = Dark;
        const FLookPreset* Preset = GLookSections.Find(Dark ? HeadText(TEXT("Dark"), TEXT("")) : L.Preset);
        const FString* Line = Preset ? LookText(*Preset, TEXT("ClockConsoleLamps")) : nullptr;
        if (Preset && !Line) Line = LookText(*Preset, TEXT("ConsoleLamps"));
        FString Name, Value;
        if ((Dark || !bFirst) && Line && Line->Split(TEXT(" "), &Name, &Value)) SetConsole(L, Name.TrimStartAndEnd(), Value.TrimStartAndEnd());
    }
    return true;
}

bool FPalmBeachLook::Settle(UWorld& World)
{
    FLook& L = GLook;
    const FLookPreset* Clock = GLookSections.Find(HeadText(TEXT("Clock"), TEXT("")));
    if (L.World.Get() != &World || !L.bNight || !L.Level.IsValid() || !L.bWanted || !L.bAllowReference || !Clock) return false;
    if (L.bApplied) PutBack(L, TEXT("the weather begins with the evening"), false);
    L.Preset = Clock->Name;
    L.BeforeDark.Reset();
    L.bByName = false;
    Apply(L, TEXT("the weather begins with the evening"));
    return L.bApplied;
}

float FPalmBeachLook::Daylight(const UWorld* World)
{
    return World && GLook.World.Get() == World && GLook.Reference ? GLook.Reference->Daylight : 1.f;
}

float FPalmBeachLook::EyeHome(const UWorld* World)
{
    return World && GLook.World.Get() == World && GLook.Live ? GLook.Live->Home : FLookNumbers::UsualHome(Daylight(World));
}

float FPalmBeachLook::InLobby(const UWorld* World)
{
    return World && GLook.World.Get() == World && GLook.Reference ? GLook.Reference->LobbySeen : 0.f;
}

bool FPalmBeachLook::Knows(const TCHAR* Preset)
{
    if (!GLookRead) ReadLook();
    return BringsSun(Preset);
}

bool FPalmBeachLook::SkyPaint(const UWorld* World, FPalmSkyPaint& Out)
{
    if (!World || GLook.World.Get() != World || !GLook.Live || !GLook.Reference) return false;
    Out = GLook.Live->Paint;
    return true;
}

UStaticMeshComponent* FPalmBeachLook::SkyDome(const UWorld* World)
{
    if (!World || GLook.World.Get() != World || !GLook.Reference) return nullptr;
    for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Weak : GLook.Reference->LiveDomes)
        if (const UMaterialInstanceDynamic* Dome = Weak.Get()) return Cast<UStaticMeshComponent>(Dome->GetOuter());
    return nullptr;
}

void FPalmBeachLook::Console(UWorld& World, const TCHAR* Name, const FString& Value)
{
    if (GLook.World.Get() == &World && GLook.bApplied) SetConsole(GLook, Name, Value);
}

FString FPalmBeachLook::BlendStatus(const UWorld* World)
{
    const FLook& L = GLook;
    if (!World || L.World.Get() != World || !L.Live || !L.Reference) return TEXT("look=untouched");
    const FLookLive& V = *L.Live;
    float Pitch = 0.f, Sun = 0.f;
    if (L.Reference->LiveSuns.Num())
        if (const UDirectionalLightComponent* Light = L.Reference->LiveSuns[0].Get()) { Pitch = float(Light->GetComponentRotation().Pitch); Sun = Light->Intensity; }
    return FString::Printf(TEXT("look=%s>%s share=%.2f daylight=%.2f sun_pitch=%.1f sun=%.2f sky_picture=%d turns=%d swaps=%d lamp_rounds=%d lamps=%d lamp_share=%.2f"),
        *V.From, *V.To, V.Share, V.Daylight, Pitch, Sun, V.DomeShown, V.Turns, V.Swaps, V.Rounds, L.Reference->LampOrder.Num(), V.LampRound);
}

int32 FPalmBeachLook::SunTurns(const UWorld* World)
{
    return World && GLook.World.Get() == World && GLook.Live ? GLook.Live->Turns : 0;
}

bool FPalmBeachLook::SetNumber(UWorld& World, const FString& Preset, const FString& Key, const FString& Value)
{
    FLookPreset* Found = GLook.World.Get() == &World ? GLookSections.Find(Preset) : nullptr;
    if (!Found) return false;
    Found->Lines.Emplace(Key, Value);
    if (GLook.Live) GLook.Live->Forget();
    return true;
}

int32 FPalmBeachLook::LampCount(const UWorld* World)
{
    return World && GLook.World.Get() == World && GLook.Reference ? GLook.Reference->LampOrder.Num() : 0;
}

bool FPalmBeachLook::LampAt(const UWorld* World, int32 Index, FLampSeen& Out)
{
    if (Index < 0 || Index >= LampCount(World)) return false;
    Out.Light = GLook.Reference->LampOrder[Index];
    const FReferenceDay::FLamp* Lamp = GLook.Reference->Lamps.Find(Out.Light);
    Out.Own = Lamp ? Lamp->Own : 0.f;
    return Lamp && Out.Light.IsValid();
}

void FPalmBeachLook::Wet(UWorld& World, float Share, bool bGround)
{
    FLook& L = GLook;
    if (L.World.Get() != &World || !L.bApplied || !L.Reference) return;
    if (const float Goal = Share > .01f ? Share : 0.f; FMath::Abs(L.WetDecal - Goal) > .02f || (Goal == 0.f && L.WetDecal > 0.f))
    {
        L.WetDecal = Goal;
        if (L.DecalOpacity >= 0.f)
            for (const FKeptDecal& Kept : L.Decals)
                if (UMaterialInstanceDynamic* Ours = Kept.Ours.Get()) Ours->SetScalarParameterValue(TEXT("Opacity"), FMath::Lerp(L.DecalOpacity, 1.f, Goal));
    }
    const float Walk = bGround && Share > .01f ? Share : 0.f;
    if (FMath::Abs(L.WetWalk - Walk) <= .02f && !(Walk == 0.f && L.WetWalk > 0.f)) return;
    if (L.WetWalk < 0.f && Walk == 0.f) return;
    L.WetWalk = Walk;
    // The few materials all roads and walks of the map share, made when the look was laid on.
    const FDetailGround& G = L.Reference->Ground;
    for (const auto& Pair : G.Ground)
    {
        UMaterialInstanceDynamic* Ours = Pair.Value.Get();
        const UMaterialInterface* Parent = Pair.Key.Get();
        if (!Ours || !Parent) continue;
        const FString Name = Parent->GetName();
        if (Name == TEXT("MI_Ocean")) continue;
        const bool bRoad = Name.Contains(TEXT("RoadAsphalt"));
        if (!bRoad || Name.Contains(TEXT("MI_RoadAsphalt_Light_WT")))
        {
            const float K = (bRoad ? G.RoadAlbedo : G.WalkAlbedo) * FMath::Lerp(1.f, .62f, Walk);
            Ours->SetVectorParameterValue(TEXT("Albedo Color"), FLinearColor(K, K, K, 1.f));
        }
        if (bRoad) Ours->SetScalarParameterValue(TEXT("Vertex Roughness Multiply"), G.RoadRoughness * FMath::Lerp(1.f, .3f, Walk));
        else
        {
            Ours->SetScalarParameterValue(TEXT("Normal Intensity"), G.WalkNormal * UPalmRoadDetail::Joints() * FMath::Lerp(1.f, .5f, Walk));
            Ours->SetScalarParameterValue(TEXT("Detail Normal Intensity"), G.WalkNormal * FMath::Lerp(1.f, .5f, Walk));
        }
    }
}

// The materials of the ground have no number for how rough all of it is, but they read it from a picture (red rough, green metal, blue shade).
// Eight plain ones, each smoother than the last, so that it does not jump from dry to wet.
void FPalmBeachLook::Smooth(UWorld& World, float Share)
{
    constexpr int32 Steps = 8, Side = 4;
    FLook& L = GLook;
    if (L.World.Get() != &World || !L.bApplied || !L.Reference) return;
    const int32 Film = FMath::RoundToInt32(FMath::Clamp(Share, 0.f, 1.f) * Steps);
    if (Film == L.Film) return;
    if (L.Films.Num() == 0)
        for (int32 I = 0; I < Steps; ++I)
        {
            UTexture2D* Plain = UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8);
            if (!Plain || !Plain->GetPlatformData() || Plain->GetPlatformData()->Mips.Num() == 0) { L.Films.Reset(); return; }
            Plain->SRGB = false;
            Plain->NeverStream = true;
            const FColor Rough(uint8(255.f * FMath::Lerp(.6f, .12f, float(I) / (Steps - 1))), 0, 255, 255);
            FTexture2DMipMap& Mip = Plain->GetPlatformData()->Mips[0];
            if (FColor* Data = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE)))
                for (int32 K = 0; K < Side * Side; ++K) Data[K] = Rough;
            Mip.BulkData.Unlock();
            Plain->UpdateResource();
            L.Films.Emplace(Plain);
        }
    if (L.DryMaps.Num() == 0)
        for (const auto& Pair : L.Reference->Ground.Ground)
        {
            UMaterialInstanceDynamic* Ours = Pair.Value.Get();
            if (!Ours || !Pair.Key.IsValid() || Pair.Key->GetName() == TEXT("MI_Ocean")) continue;
            for (const TCHAR* Key : {TEXT("RMAM"), TEXT("RMAM2"), TEXT("RMAM3")})
            {
                UTexture* Was = nullptr;
                if (Ours->GetTextureParameterValue(FHashedMaterialParameterInfo(FName(Key)), Was) && Was) L.DryMaps.Add({Ours, FName(Key), Was});
            }
        }
    L.Film = Film;
    for (const FLook::FDryMap& Each : L.DryMaps)
        if (UMaterialInstanceDynamic* Ours = Each.Of.Get())
            if (UTexture* Map = Film > 0 ? L.Films[Film - 1].Get() : Each.Was.Get()) Ours->SetTextureParameterValue(Each.Key, Map);
    PalmCity::Did(TEXT("wet roads"), L.DryMaps.Num());
}

void FPalmBeachLook::Puddles(const UWorld* World, const FVector& Near, float Within, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Out)
{
    Out.Reset();
    if (!World || GLook.World.Get() != World || !GLook.Reference) return;
    for (const FKeptDecal& Kept : GLook.Decals)
        if (const UDecalComponent* Decal = Kept.Decal.Get(); Decal && Kept.Ours.IsValid() && Kept.Ours->Parent && Kept.Ours->Parent->GetName().Contains(TEXT("Puddle")) && FVector::DistSquared(Decal->GetComponentLocation(), Near) < double(Within) * Within)
            Out.Add(Kept.Ours);
}
