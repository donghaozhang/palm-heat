#include "PalmMapBeachOursPaint.h"

#include "PalmActorMap.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmPortHud.h"

#if __has_include("PalmMapBeachOursSigns.h")
#include "PalmMapBeachOursSigns.h"
#define PALM_OURS_PAINT_TELLS_SIGNS 1
#else
#define PALM_OURS_PAINT_TELLS_SIGNS 0
#endif

#include "Components/LightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

namespace
{

const TCHAR* const GPaintHead = TEXT("PalmBeachOursPaint");
const TCHAR* const GPaintFile = TEXT("DefaultPalmBeachOursPaint.ini");

struct FPaintSection
{
    FString Name;
    TMap<FString, FString> Lines;
};

TMap<FString, FPaintSection> GPaintSections;
bool GPaintFromFile = false;

FString Unescape(const FString& In)
{
    FString Out;
    Out.Reserve(In.Len());
    for (int32 I = 0; I < In.Len(); ++I)
    {
        if (In[I] == TEXT('\\') && I + 5 < In.Len() && (In[I + 1] == TEXT('u') || In[I + 1] == TEXT('U')))
        {
            const FString Hex = In.Mid(I + 2, 4);
            bool bHex = true;
            for (const TCHAR C : Hex) bHex = bHex && FChar::IsHexDigit(C);
            if (bHex)
            {
                Out.AppendChar(TCHAR(FParse::HexNumber(*Hex)));
                I += 5;
                continue;
            }
        }
        Out.AppendChar(In[I]);
    }
    return Out;
}

void ParsePaint(const FString& Text, TMap<FString, FPaintSection>& Out)
{
    TArray<FString> Lines;
    Text.ParseIntoArrayLines(Lines, false);
    FString Section;
    for (FString Line : Lines)
    {
        Line.TrimStartAndEndInline();
        if (Line.IsEmpty() || Line.StartsWith(TEXT(";"))) continue;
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
        if (!Key.IsEmpty()) Out.FindOrAdd(Section).Lines.Add(Key, Unescape(Value));
    }
}

void ReadPaintFile()
{
    GPaintSections.Reset();
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), GPaintFile);
    FString Text;
    GPaintFromFile = FFileHelper::LoadFileToString(Text, *Path);
    if (GPaintFromFile) ParsePaint(Text, GPaintSections);
    GPaintFromFile = GPaintFromFile && GPaintSections.Contains(GPaintHead);
}

FString HeadText(const TCHAR* Key, const TCHAR* Default)
{
    const FPaintSection* Head = GPaintSections.Find(GPaintHead);
    const FString* Text = Head ? Head->Lines.Find(Key) : nullptr;
    return Text && !Text->IsEmpty() ? *Text : FString(Default);
}

TArray<FString> HeadList(const TCHAR* Key, const TCHAR* Default)
{
    TArray<FString> Parts;
    HeadText(Key, Default).ParseIntoArray(Parts, TEXT(","), true);
    for (FString& Part : Parts) Part.TrimStartAndEndInline();
    Parts.RemoveAll([](const FString& Part) { return Part.IsEmpty(); });
    return Parts;
}

bool AnyWord(const FString& Name, const TArray<FString>& Words)
{
    for (const FString& Word : Words)
        if (Name.Contains(Word, ESearchCase::CaseSensitive)) return true;
    return false;
}

bool AnyHead(const TArray<FString>& Names, const TArray<FString>& Heads)
{
    for (const FString& Name : Names)
        for (const FString& Head : Heads)
            if (Name.StartsWith(Head, ESearchCase::IgnoreCase)) return true;
    return false;
}

bool HexColour(const FString& Text, FColor& Out)
{
    FString Hex = Text;
    Hex.RemoveFromStart(TEXT("#"));
    Hex.TrimStartAndEndInline();
    if (Hex.Len() != 6) return false;
    for (const TCHAR C : Hex)
        if (!FChar::IsHexDigit(C)) return false;
    Out = FColor::FromHex(Hex);
    Out.A = 255;
    return true;
}

float Saturation(const FLinearColor& C)
{
    const float Max = FMath::Max3(C.R, C.G, C.B), Min = FMath::Min3(C.R, C.G, C.B);
    return Max <= 1.e-4f ? 0.f : (Max - Min) / Max;
}

enum { KWall = 0, KTrim, KFabric, KNeon, KString, KLens, KindCount, KKept = -2 };
enum { RWall = 0, RWall2, RTrim, RAwning, RNeon, RLamp, RoleCount };
const TCHAR* const GKindNames[KindCount] = {TEXT("wall"), TEXT("trim"), TEXT("fabric"), TEXT("neon"), TEXT("string"), TEXT("lens")};
const TCHAR* const GRoleNames[RoleCount] = {TEXT("Wall"), TEXT("Wall2"), TEXT("Trim"), TEXT("Awning"), TEXT("Neon"), TEXT("Lamp")};

const FName GAlbedo(TEXT("Albedo Color"));
const FName GLayer2(TEXT("Layer 2 Color"));
const FName GColour(TEXT("Color"));
const FName GBright(TEXT("Brightness"));

struct FPaintWords
{
    TArray<FString> Wall, Trim, Fabric, Neon, String, Lens, LampSkip, Keep, NeonLamp, KeepMaterials;
    FString Folder;
    float LampMinSaturation = .3f, WallTwoSaturation = .12f, WallShare = .25f;
};
FPaintWords GWords;

TAutoConsoleVariable<int32> CVarPaintFar(TEXT("palm.Map.Ours.Far"), 0, TEXT("palm.Map.Ours.Far 0|1: 1 = the paint also takes the far wave of Config/DefaultPalmBeachOursPaint.ini (FarHouses, FarFolders, FarWallWords). Read at the start of a game only; the start switch is -PalmOursFar=1."));
bool GPaintFar = false;
TArray<FString> GFarFolders;

void ReadWords()
{
    GWords.Wall = HeadList(TEXT("WallWords"), TEXT("Stucco,CladdedWall,BlockBrick,Plaster_Out"));
    GWords.Trim = HeadList(TEXT("TrimWords"), TEXT("BuildingTrim,WindowTrim,BalconyTrim,BuildingDeco,BuildingArch,HotelSign02_Trim,Details01"));
    GWords.Fabric = HeadList(TEXT("FabricWords"), TEXT("AwingFabric,AwningFabric,UmbrellaFabric"));
    GWords.Neon = HeadList(TEXT("NeonWords"), TEXT("Neon,Sign_Light"));
    GWords.String = HeadList(TEXT("StringWords"), TEXT("FairyLights"));
    GWords.Lens = HeadList(TEXT("LensWords"), TEXT("BuildingLights_On,HotelBuildingLight_On,SecurityLight_On"));
    GWords.LampSkip = HeadList(TEXT("LampSkipLevels"), TEXT("LI_AlleyLamp,StreetLight,LI_LampPost,CeilingLight,OutsideWallLight,SecurityLight,LI_PoolLight,TrafficLight,LI_UtilityPole"));
    GWords.Keep = HeadList(TEXT("KeepFabricLevels"), TEXT("LI_MetalTableSet_Umbrella"));
    GWords.NeonLamp = HeadList(TEXT("NeonLampLevels"), TEXT("LI_PalmTree"));
    GWords.KeepMaterials = HeadList(TEXT("KeepMaterials"), TEXT("MI_UmbrellaFabric"));
    GWords.Folder = HeadText(TEXT("Folder"), TEXT("Buildings/"));
    GWords.LampMinSaturation = FCString::Atof(*HeadText(TEXT("LampMinSaturation"), TEXT("0.3")));
    GWords.WallTwoSaturation = FCString::Atof(*HeadText(TEXT("WallTwoSaturation"), TEXT("0.12")));
    GWords.WallShare = FCString::Atof(*HeadText(TEXT("WallShare"), TEXT("0.25")));

    GFarFolders = GPaintFar ? HeadList(TEXT("FarFolders"), TEXT("")) : TArray<FString>();
    if (GPaintFar) GWords.Wall.Append(HeadList(TEXT("FarWallWords"), TEXT("")));

}

int32 KindOf(const FString& Name)
{
    for (const FString& Keep : GWords.KeepMaterials)
        if (Name.Equals(Keep, ESearchCase::IgnoreCase)) return KKept;
    if (AnyWord(Name, GWords.Lens)) return KLens;
    if (AnyWord(Name, GWords.String)) return KString;
    if (AnyWord(Name, GWords.Neon)) return KNeon;
    if (AnyWord(Name, GWords.Wall)) return KWall;
    if (AnyWord(Name, GWords.Trim)) return KTrim;
    if (AnyWord(Name, GWords.Fabric)) return KFabric;
    return -1;
}

bool FolderHouse(const AActor* Actor, FString& OutId)
{
    if (!Actor) return false;
    FString Path = PalmActorMap::Folder(Actor);
    Path.RemoveFromStart(TEXT("/"));

    for (const FString& Far : GFarFolders)
        if (Path.Equals(Far, ESearchCase::IgnoreCase)) { OutId = PalmActorMap::Label(Actor); return !OutId.IsEmpty(); }

    if (!Path.StartsWith(GWords.Folder, ESearchCase::IgnoreCase)) return false;
    Path.RightChopInline(GWords.Folder.Len());
    int32 Slash = INDEX_NONE;
    if (Path.FindChar(TEXT('/'), Slash)) Path.LeftInline(Slash);
    OutId = Path;
    return !OutId.IsEmpty();
}

FString LevelName(const ULevel* Level)
{
    return Level && Level->GetOuter() ? Level->GetOuter()->GetName() : FString();
}

const int32 CalmTicksForSummary = 90;

UPalmMapBeachOursPaint* PaintOf(UWorld* World, const TCHAR* What)
{
    UPalmMapBeachOursPaint* Paint = World ? World->GetSubsystem<UPalmMapBeachOursPaint>() : nullptr;
    if (Paint && Paint->Begun()) return Paint;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT %s: this map has no paint of ours (or -PalmOursPaint=off): nothing done"), What);
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdPaint(TEXT("palm.Map.Ours.Paint"),
    TEXT("palm.Map.Ours.Paint <0|A|B|C|A+>: the houses' paint with their neon and lamp colours on the Beach City map: 0 = as the pack painted it, else a set of Config/DefaultPalmBeachOursPaint.ini by its section's name or by the letter it shows on the HUD, at once. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("console"));
        if (!Paint) return;
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT status %s"), *Paint->StatusLine()); return; }
        Paint->Ask(Args[0], TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintNext(TEXT("palm.Map.Ours.Paint.Next"),
    TEXT("palm.Map.Ours.Paint.Next: the next set, as the key does (0 > the ini's Sets in their order > 0), with its line on the HUD."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("next"))) Paint->Next(TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintReload(TEXT("palm.Map.Ours.Paint.Reload"),
    TEXT("palm.Map.Ours.Paint.Reload: reads Config/DefaultPalmBeachOursPaint.ini again and lays the set in use on again (a colour or a word changed there needs no build; the word lists and the list of houses are read at the start only)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("reload"))) Paint->Reload();
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintCheck(TEXT("palm.Map.Ours.Paint.Check"),
    TEXT("palm.Map.Ours.Paint.Check: read-back: every instance's values and every lamp's colour and mobility against what the set in use asks (set 0: against what was read before anything was set)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("check"))) Paint->Check(TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintHouses(TEXT("palm.Map.Ours.Paint.Houses"),
    TEXT("palm.Map.Ours.Paint.Houses: one line a house: its pieces, its material places taken of all, by kind, its instances and lamps, and the materials that are not taken."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("houses"))) Paint->Houses();
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintInstances(TEXT("palm.Map.Ours.Paint.Instances"),
    TEXT("palm.Map.Ours.Paint.Instances 0|1: 0 = every material place gets the pack's own material back (our instances are taken off, spread over frames), 1 = our instances are laid on again."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("instances"));
        if (Paint && Args.Num() > 0) Paint->InstancesOn(FCString::Atoi(*Args[0]) != 0, TEXT("console"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdPaintStatus(TEXT("palm.Map.Ours.Paint.Status"), TEXT("palm.Map.Ours.Paint.Status: one line of the paint's state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursPaint* Paint = PaintOf(World, TEXT("status"))) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT status %s"), *Paint->StatusLine());
    }));
}

bool UPalmMapBeachOursPaint::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachOursPaint::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachOursPaint, STATGROUP_Tickables);
}

void UPalmMapBeachOursPaint::ReadIni()
{
    ReadPaintFile();
    bIniFromFile = GPaintFromFile;
    SetNames.Reset();
    for (const FString& Name : HeadList(TEXT("Sets"), TEXT("")))
        if (GPaintSections.Contains(Name) && !Name.Equals(GPaintHead, ESearchCase::IgnoreCase)) SetNames.AddUnique(GPaintSections[Name].Name);
}

void UPalmMapBeachOursPaint::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bOursPaint) return;
    FString Asked;
    const bool bAsked = FParse::Value(FCommandLine::Get(), TEXT("-PalmOursPaint="), Asked);
    if (bAsked && Asked.Equals(TEXT("off"), ESearchCase::IgnoreCase))
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT off for this session (-PalmOursPaint=off): nothing of the paint runs, the pack's own materials and lamps stay untouched"));
        return;
    }
    bBegun = true;
    Began = FPlatformTime::Seconds();
    ReadIni();

    int32 Far = CVarPaintFar.GetValueOnGameThread();
    FParse::Value(FCommandLine::Get(), TEXT("-PalmOursFar="), Far);
    GPaintFar = Far != 0;
    ReadWords();
    TArray<FString> HouseIds = HeadList(TEXT("Houses"), TEXT(""));
    if (GPaintFar) HouseIds.Append(HeadList(TEXT("FarHouses"), TEXT("")));
    if (GPaintFar) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT far wave on (-PalmOursFar=1, or palm.Map.Ours.Far 1 before the start; a change in a running game needs a new start): houses=%d with the far ones, piece folders=%s"), HouseIds.Num(), *FString::Join(GFarFolders, TEXT(",")));

    for (const FString& Id : HouseIds)
    {
        if (HouseIndex.Contains(Id)) continue;
        HouseIndex.Add(Id, HouseRows.Num());
        HouseRows.AddDefaulted_GetRef().Id = Id;
    }
    SetNow = bAsked ? Asked : HeadText(TEXT("Default"), TEXT("0"));
    if (SetNow != TEXT("0") && !GPaintSections.Contains(SetNow))
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_PAINT the set %s is no section of %s: the pack's own paint stays (set 0)"), *SetNow, GPaintFile);
        SetNow = TEXT("0");
    }
    else if (SetNow != TEXT("0")) SetNow = GPaintSections[SetNow].Name;
    if (!bIniFromFile) UE_LOG(LogTemp, Warning, TEXT("PALM_OURS_PAINT Config/%s is missing or has no head [%s]: no house and no set is known, the pack's own paint stays"), GPaintFile, GPaintHead);
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT start map=%s set=%s sets=%s houses=%d ini=%s key=%s folder=%s (a piece's house is its actor's folder or its level instance's; one instance of ours a house and source material, the pack's as parent, in memory; a Static lamp is made Movable before it takes a colour; no light is made, nothing is saved)"),
        *InWorld.GetMapName(), *SetNow, *FString::Join(SetNames, TEXT(",")), HouseRows.Num(), bIniFromFile ? TEXT("file") : TEXT("missing"),
        *HeadText(TEXT("Key"), TEXT("Seven")), *GWords.Folder);
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachOursPaint::LevelAdded);
    RemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddUObject(this, &UPalmMapBeachOursPaint::LevelRemoved);
    for (ULevel* Level : InWorld.GetLevels()) Look(Level);
}

void UPalmMapBeachOursPaint::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    if (RemovedHandle.IsValid()) FWorldDelegates::LevelRemovedFromWorld.Remove(RemovedHandle);
    AddedHandle.Reset();
    RemovedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachOursPaint::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !Level || World != GetWorld()) return;
    Look(Level);
}

void UPalmMapBeachOursPaint::LevelRemoved(ULevel* Level, UWorld* World)
{
    if (bBegun && World == GetWorld()) bPruneDue = true;
}

int32 UPalmMapBeachOursPaint::SourceFor(int32 House, UMaterialInterface* Material, int32 Kind)
{
    FHouse& Row = HouseRows[House];
    if (const int32* Known = Row.ByMaterial.Find(FObjectKey(Material))) return *Known;
    FSource S;
    S.House = House;
    S.Material = Material;
    S.Name = Material->GetFName();
    S.Kind = uint8(Kind);
    S.Param = Kind == KWall || Kind == KTrim || Kind == KFabric ? GAlbedo : GColour;
    int32 Index = INDEX_NONE;
    if (Material->GetVectorParameterValue(FMaterialParameterInfo(S.Param), S.Own))
    {
        if (Kind == KWall) S.bHas2 = Material->GetVectorParameterValue(FMaterialParameterInfo(GLayer2), S.Own2);
        if (Kind == KNeon || Kind == KString) S.bHasBright = Material->GetScalarParameterValue(FMaterialParameterInfo(GBright), S.OwnBright);
        S.Now = S.Own;
        S.Instance = Instances.Add(UMaterialInstanceDynamic::Create(Material, this));
        Index = Sources.Add(S);
    }
    else ++NoParam;
    Row.ByMaterial.Add(FObjectKey(Material), Index);
    return Index;
}

void UPalmMapBeachOursPaint::Look(ULevel* Level)
{
    UWorld* World = GetWorld();
    if (!Level || !World || HouseRows.IsEmpty()) return;
    const double From = FPlatformTime::Seconds();

    TArray<FString> Chain;
    int32 OwnerHouse = INDEX_NONE;
    bool bOwnerOther = false;
    if (Level != World->PersistentLevel)
    {
        Chain.Add(LevelName(Level));
        if (ULevelInstanceSubsystem* Instances_ = World->GetSubsystem<ULevelInstanceSubsystem>())
        {
            const ULevel* At = Level;
            for (int32 Depth = 0; Depth < 8 && At; ++Depth)
            {
                const AActor* Owner = Cast<AActor>(Instances_->GetOwningLevelInstance(At));
                if (!Owner) break;
                FString Id;
                if (OwnerHouse == INDEX_NONE && !bOwnerOther && FolderHouse(Owner, Id))
                {
                    if (const int32* Known = HouseIndex.Find(Id)) OwnerHouse = *Known; else bOwnerOther = true;
                }
                At = Owner->GetLevel();
                if (At && At != World->PersistentLevel) Chain.Add(LevelName(At));
            }
        }
    }
    const bool bLampSkip = AnyHead(Chain, GWords.LampSkip), bKeep = AnyHead(Chain, GWords.Keep), bNeonLamp = AnyHead(Chain, GWords.NeonLamp);
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    TInlineComponentArray<ULightComponent*> Lights;
    TArray<int32, TInlineAllocator<8>> Touched;
    const int32 FirstPlace = Places.Num(), FirstLamp = Lamps.Num();
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        int32 House = INDEX_NONE;
        bool bByOwner = false;
        FString Id;
        if (FolderHouse(Actor, Id))
        {
            const int32* Known = HouseIndex.Find(Id);
            if (!Known) { ++OtherHouse; continue; }
            House = *Known;
        }
        else if (OwnerHouse != INDEX_NONE) { House = OwnerHouse; bByOwner = true; }
        if (House == INDEX_NONE) continue;
        FHouse& Row = HouseRows[House];
        Parts.Reset();
        Actor->GetComponents(Parts);
        bool bPiece = false;
        for (UStaticMeshComponent* Part : Parts)
        {
            if (!Part || Seen.Contains(FObjectKey(Part))) continue;
            Seen.Add(FObjectKey(Part));
            bPiece = true;
            const int32 Count = Part->GetNumMaterials();
            for (int32 Slot = 0; Slot < Count; ++Slot)
            {
                UMaterialInterface* Material = Part->GetMaterial(Slot);
                if (!Material) continue;
                ++Row.AllPlaces;
                const FName Name = Material->GetFName();
                int8* Kind = KindByName.Find(Name);
                if (!Kind) Kind = &KindByName.Add(Name, int8(Material->IsA<UMaterialInstanceDynamic>() ? -1 : KindOf(Name.ToString())));
                int32 Source = INDEX_NONE;
                if (*Kind >= 0)
                {
                    if (*Kind == KLens && bLampSkip) ++SkippedLens;
                    else if (*Kind == KFabric && bKeep) ++KeptFabric;
                    else Source = SourceFor(House, Material, *Kind);
                }
                else if (*Kind == KKept) ++KeptFabric;
                if (Source == INDEX_NONE)
                {
                    ++Row.Left.FindOrAdd(Name);
                    if (*Kind != -1) ++Row.Named.FindOrAdd(Name);
                    continue;
                }
                FPlace& Place = Places.AddDefaulted_GetRef();
                Place.Part = Part;
                Place.Slot = Slot;
                Place.Source = Source;
                Place.bHadOverride = Part->OverrideMaterials.IsValidIndex(Slot) && Part->OverrideMaterials[Slot] != nullptr;
                ++Sources[Source].Places;
                ++Row.Places;
                ++Row.PlacesByKind[*Kind];
            }
        }
        if (bPiece)
        {
            ++Row.Pieces;
            if (bByOwner) ++Row.ByOwner;
        }
        Lights.Reset();
        Actor->GetComponents(Lights);
        for (ULightComponent* Light : Lights)
        {
            if (!Light || Seen.Contains(FObjectKey(Light))) continue;
            Seen.Add(FObjectKey(Light));
            if (bLampSkip) { ++SkippedLamps; continue; }
            if (Saturation(FLinearColor(Light->LightColor.R / 255.f, Light->LightColor.G / 255.f, Light->LightColor.B / 255.f)) < GWords.LampMinSaturation) { ++PlainLamps; continue; }
            FLamp& Lamp = Lamps.AddDefaulted_GetRef();
            Lamp.Light = Light;
            Lamp.House = House;
            Lamp.Own = Light->LightColor;
            Lamp.OwnMobility = uint8(Light->Mobility.GetValue());
            Lamp.bNeon = bNeonLamp || Light->IsA<URectLightComponent>();
            ++Row.Lamps;
        }
        if (Places.Num() > FirstPlace || Lamps.Num() > FirstLamp) Touched.AddUnique(House);
    }
    ++Levels;
    LookSeconds += FPlatformTime::Seconds() - From;
    if (Touched.Num() > 0)
    {

        const double PaintFrom = FPlatformTime::Seconds();
        for (const int32 House : Touched) PaintHouse(House);
        if (bInstancesOn) for (int32 I = FirstPlace; I < Places.Num(); ++I) Lay(Places[I], true);
        PaintSeconds += FPlatformTime::Seconds() - PaintFrom;
        LastPieceAt = FPlatformTime::Seconds() - Began;

        if (UPalmMapStage::Cover(World) < 1.f) { LaidInSight += Places.Num() - FirstPlace; LampsInSight += Lamps.Num() - FirstLamp; }
        bSummaryDue = true;
        Calm = 0;
    }
}

void UPalmMapBeachOursPaint::Plan(int32 House)
{
    int32 Total = 0, Most = 0, Main = INDEX_NONE;
    for (int32 I = 0; I < Sources.Num(); ++I)
    {
        const FSource& S = Sources[I];
        if (S.House != House || S.Kind != KWall) continue;
        Total += S.Places;
        if (S.Places > Most) { Most = S.Places; Main = I; }
    }
    for (int32 I = 0; I < Sources.Num(); ++I)
    {
        FSource& S = Sources[I];
        if (S.House != House) continue;
        const bool bNeutral = Saturation(S.Own) < GWords.WallTwoSaturation;
        switch (S.Kind)
        {
        case KWall: S.Role = uint8(bNeutral || I == Main || float(S.Places) >= GWords.WallShare * float(FMath::Max(Total, 1)) ? RWall : RWall2); break;
        case KTrim: S.Role = uint8(bNeutral ? RTrim : RWall2); break;
        case KFabric: S.Role = RAwning; break;
        case KLens: S.Role = RLamp; break;
        default: S.Role = RNeon; break;
        }
    }
}

bool UPalmMapBeachOursPaint::Colour(int32 House, int32 Role, FLinearColor& Out) const
{
    if (SetNow == TEXT("0")) return false;
    const FPaintSection* Set = GPaintSections.Find(SetNow);
    if (!Set) return false;
    const FString* Text = Set->Lines.Find(FString::Printf(TEXT("H%s.%s"), *HouseRows[House].Id, GRoleNames[Role]));
    if (!Text) Text = Set->Lines.Find(FString::Printf(TEXT("All.%s"), GRoleNames[Role]));
    FColor Hex;
    if (!Text || !HexColour(*Text, Hex)) return false;
    Out = FLinearColor(Hex);
    return true;
}

void UPalmMapBeachOursPaint::PaintLamp(FLamp& Lamp)
{
    ULightComponent* Light = Lamp.Light.Get();
    if (!Light) return;
    FLinearColor Want;
    if (Colour(Lamp.House, Lamp.bNeon ? RNeon : RLamp, Want))
    {
        if (Light->Mobility == EComponentMobility::Static)
        {
            Light->SetMobility(EComponentMobility::Movable);
            Lamp.bMadeMovable = true;
            ++MadeMovable;
        }
        Light->SetLightColor(Want, true);
    }
    else
    {

        if (Light->LightColor != Lamp.Own) Light->SetLightColor(FLinearColor(Lamp.Own.R / 255.f, Lamp.Own.G / 255.f, Lamp.Own.B / 255.f, Lamp.Own.A / 255.f), false);
        if (Lamp.bMadeMovable)
        {
            Light->SetMobility(EComponentMobility::Type(Lamp.OwnMobility));
            Lamp.bMadeMovable = false;
            --MadeMovable;
        }
    }
}

void UPalmMapBeachOursPaint::PaintHouse(int32 House)
{
    Plan(House);
    const FPaintSection* Set = SetNow == TEXT("0") ? nullptr : GPaintSections.Find(SetNow);
    const FString* GainText = Set ? Set->Lines.Find(TEXT("NeonGain")) : nullptr;
    const float NeonGain = GainText && !GainText->IsEmpty() ? FCString::Atof(**GainText) : 1.f;
    const float Layer2Gain = FCString::Atof(*HeadText(TEXT("Layer2Gain"), TEXT("1.08")));
    for (FSource& S : Sources)
    {
        if (S.House != House) continue;
        UMaterialInstanceDynamic* Instance = Instances.IsValidIndex(S.Instance) ? Instances[S.Instance].Get() : nullptr;
        if (!Instance) continue;
        FLinearColor Want;
        S.bPainted = Colour(House, S.Role, Want);
        if (S.bPainted) Want.A = S.Own.A; else Want = S.Own;
        Instance->SetVectorParameterValue(S.Param, Want);
        S.Now = Want;
        if (S.bHas2)
            Instance->SetVectorParameterValue(GLayer2, S.bPainted ? FLinearColor(FMath::Min(1.f, Want.R * Layer2Gain), FMath::Min(1.f, Want.G * Layer2Gain), FMath::Min(1.f, Want.B * Layer2Gain), S.Own2.A) : S.Own2);
        if (S.bHasBright) Instance->SetScalarParameterValue(GBright, S.bPainted ? S.OwnBright * NeonGain : S.OwnBright);
    }
    for (FLamp& Lamp : Lamps)
        if (Lamp.House == House) PaintLamp(Lamp);
}

void UPalmMapBeachOursPaint::PaintAll(const TCHAR* Why, bool bSay)
{
    const double From = FPlatformTime::Seconds();
    for (int32 House = 0; House < HouseRows.Num(); ++House) PaintHouse(House);
    LastStepMs = (FPlatformTime::Seconds() - From) * 1000.;
    PaintSeconds += LastStepMs / 1000.;
    int32 Painted = 0, LampsNow = 0, Static = 0;
    for (const FSource& S : Sources) Painted += S.bPainted ? 1 : 0;
    for (const FLamp& Lamp : Lamps)
        if (const ULightComponent* Light = Lamp.Light.Get())
        {
            ++LampsNow;
            if (Light->Mobility == EComponentMobility::Static) ++Static;
        }
    if (bSay)
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT set=%s why=%s instances=%d painted=%d lamps=%d lamps_movable_by_us=%d lamps_static=%d places=%d ms=%.2f (the values of our instances and the lamps' colours; no material was laid)"),
            *SetNow, Why, Sources.Num(), Painted, LampsNow, MadeMovable, Static, Places.Num(), LastStepMs);
}

void UPalmMapBeachOursPaint::Lay(FPlace& Place, bool bOurs)
{
    UStaticMeshComponent* Part = Place.Part.Get();
    if (!Part || !Sources.IsValidIndex(Place.Source)) return;
    const FSource& S = Sources[Place.Source];
    if (bOurs)
    {
        if (UMaterialInstanceDynamic* Instance = Instances.IsValidIndex(S.Instance) ? Instances[S.Instance].Get() : nullptr)
        {
            Part->SetMaterial(Place.Slot, Instance);
            Place.bOurs = true;
        }
    }
    else
    {
        Part->SetMaterial(Place.Slot, Place.bHadOverride ? S.Material.Get() : nullptr);
        Place.bOurs = false;
    }
}

void UPalmMapBeachOursPaint::Prune()
{
    bPruneDue = false;
    const int32 PlacesWas = Places.Num(), LampsWas = Lamps.Num();
    Places.RemoveAll([](const FPlace& Place) { return !Place.Part.IsValid(); });
    Lamps.RemoveAll([](const FLamp& Lamp) { return !Lamp.Light.IsValid(); });
    if (Places.Num() == PlacesWas && Lamps.Num() == LampsWas) return;
    for (FSource& S : Sources) S.Places = 0;
    for (FHouse& Row : HouseRows) { Row.Places = 0; Row.Lamps = 0; for (int32& Count : Row.PlacesByKind) Count = 0; }
    for (const FPlace& Place : Places)
    {
        FSource& S = Sources[Place.Source];
        ++S.Places;
        ++HouseRows[S.House].Places;
        ++HouseRows[S.House].PlacesByKind[S.Kind];
    }
    for (const FLamp& Lamp : Lamps) ++HouseRows[Lamp.House].Lamps;
    PendingAt = INDEX_NONE;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT a level left: places %d > %d, lamps %d > %d"), PlacesWas, Places.Num(), LampsWas, Lamps.Num());
}

void UPalmMapBeachOursPaint::Flash() const
{

    const FPaintSection* Set = SetNow == TEXT("0") ? nullptr : GPaintSections.Find(SetNow);
    const FString* Letter = Set ? Set->Lines.Find(TEXT("Letter")) : nullptr;
    const FString* Name = Set ? Set->Lines.Find(TEXT("Name")) : nullptr;
    const FString Text = FString::Printf(TEXT("%s: %s · %s"), *HeadText(TEXT("Word"), TEXT("Paint")),
        Set ? (Letter && !Letter->IsEmpty() ? **Letter : *SetNow) : *HeadText(TEXT("OwnLetter"), TEXT("0")),
        Set ? (Name && !Name->IsEmpty() ? **Name : *SetNow) : *HeadText(TEXT("OwnName"), TEXT("0")));
    FPalmPortHud::Flash(Text, FMath::Clamp(FCString::Atof(*HeadText(TEXT("FlashSeconds"), TEXT("2"))), .5f, 10.f));
}

void UPalmMapBeachOursPaint::Ask(const FString& SetName, const TCHAR* Why)
{
    FString Want = SetName.TrimStartAndEnd();
    if (Want != TEXT("0"))
    {
        const FPaintSection* Set = Want.Equals(GPaintHead, ESearchCase::IgnoreCase) ? nullptr : GPaintSections.Find(Want);
        if (!Set)
            for (const TPair<FString, FPaintSection>& Pair : GPaintSections)
            {
                const FString* Letter = Pair.Value.Lines.Find(TEXT("Letter"));
                if (Letter && Letter->Equals(Want, ESearchCase::IgnoreCase) && !Pair.Key.Equals(GPaintHead, ESearchCase::IgnoreCase)) { Set = &Pair.Value; break; }
            }
        if (!Set)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT %s: %s is no set of the ini: palm.Map.Ours.Paint <0|%s> (now: %s)"), Why, *Want, *FString::Join(SetNames, TEXT("|")), *StatusLine());
            return;
        }
        Want = Set->Name;
    }
    SetNow = Want;
    ++Steps;
    PaintAll(Why, true);

#if PALM_OURS_PAINT_TELLS_SIGNS
    FPalmBeachOursSigns::SetPalette(GetWorld(), SetNow == TEXT("0") ? FString() : SetNow);
#endif

    Flash();
}

void UPalmMapBeachOursPaint::Next(const TCHAR* Why)
{

    const int32 At = SetNames.IndexOfByKey(SetNow);
    Ask(SetNow == TEXT("0") ? (SetNames.Num() > 0 ? SetNames[0] : FString(TEXT("0"))) : SetNames.IsValidIndex(At + 1) && At != INDEX_NONE ? SetNames[At + 1] : FString(TEXT("0")), Why);
}

void UPalmMapBeachOursPaint::Reload()
{
    ReadIni();
    if (SetNow != TEXT("0") && !GPaintSections.Contains(SetNow)) SetNow = TEXT("0");
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT reload ini=%s sets=%s set=%s"), bIniFromFile ? TEXT("file") : TEXT("missing"), *FString::Join(SetNames, TEXT(",")), *SetNow);
    PaintAll(TEXT("reload"), true);
}

void UPalmMapBeachOursPaint::InstancesOn(bool bOn, const TCHAR* Why)
{
    bInstancesOn = bOn;
    bPendingOurs = bOn;
    PendingAt = 0;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT instances=%d why=%s places=%d (%s; spread over frames)"), bOn ? 1 : 0, Why, Places.Num(),
        bOn ? TEXT("our instances are laid on every place again") : TEXT("every place gets the pack's own material back"));
}

void UPalmMapBeachOursPaint::Check(const TCHAR* Why)
{
    int32 Values = 0, ValuesBad = 0, Ours = 0, Pack = 0, Other = 0, Gone = 0, LampsNow = 0, LampsBad = 0, MobilityOwn = 0, Static = 0;
    FString First;
    const auto Near = [](const FLinearColor& A, const FLinearColor& B) { return FMath::Abs(A.R - B.R) < 1.e-4f && FMath::Abs(A.G - B.G) < 1.e-4f && FMath::Abs(A.B - B.B) < 1.e-4f && FMath::Abs(A.A - B.A) < 1.e-4f; };
    const float Layer2Gain = FCString::Atof(*HeadText(TEXT("Layer2Gain"), TEXT("1.08")));
    for (const FSource& S : Sources)
    {
        const UMaterialInstanceDynamic* Instance = Instances.IsValidIndex(S.Instance) ? Instances[S.Instance].Get() : nullptr;
        if (!Instance) continue;
        FLinearColor Want, Has = FLinearColor::Black, Has2 = FLinearColor::Black;
        const bool bPainted = Colour(S.House, S.Role, Want);
        if (bPainted) Want.A = S.Own.A; else Want = S.Own;
        bool bGood = Instance->GetVectorParameterValue(FMaterialParameterInfo(S.Param), Has) && Near(Has, Want);
        ++Values;
        if (S.bHas2)
        {
            const FLinearColor Want2 = bPainted ? FLinearColor(FMath::Min(1.f, Want.R * Layer2Gain), FMath::Min(1.f, Want.G * Layer2Gain), FMath::Min(1.f, Want.B * Layer2Gain), S.Own2.A) : S.Own2;
            bGood = Instance->GetVectorParameterValue(FMaterialParameterInfo(GLayer2), Has2) && Near(Has2, Want2) && bGood;
            ++Values;
        }
        if (!bGood)
        {
            ++ValuesBad;
            if (First.Len() < 200) First += FString::Printf(TEXT("%s%s/%s"), First.IsEmpty() ? TEXT("") : TEXT(","), *HouseRows[S.House].Id, *S.Name.ToString());
        }
    }
    for (const FPlace& Place : Places)
    {
        const UStaticMeshComponent* Part = Place.Part.Get();
        if (!Part) { ++Gone; continue; }
        const FSource& S = Sources[Place.Source];
        const UMaterialInterface* Has = Part->GetMaterial(Place.Slot);
        if (Instances.IsValidIndex(S.Instance) && Has == Instances[S.Instance].Get()) ++Ours;
        else if (Has == S.Material.Get()) ++Pack;
        else ++Other;
    }
    for (const FLamp& Lamp : Lamps)
    {
        const ULightComponent* Light = Lamp.Light.Get();
        if (!Light) continue;
        ++LampsNow;
        FLinearColor Want;
        const FColor WantColour = Colour(Lamp.House, Lamp.bNeon ? RNeon : RLamp, Want) ? Want.ToFColor(true) : Lamp.Own;
        if (Light->LightColor != WantColour)
        {
            ++LampsBad;
            if (First.Len() < 200) First += FString::Printf(TEXT("%slamp %s %s"), First.IsEmpty() ? TEXT("") : TEXT(","), *HouseRows[Lamp.House].Id, *Light->LightColor.ToHex());
        }
        if (uint8(Light->Mobility.GetValue()) == Lamp.OwnMobility) ++MobilityOwn;
        if (Light->Mobility == EComponentMobility::Static) ++Static;
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT check why=%s set=%s instances=%d values=%d values_not_as_asked=%d places=%d ours=%d pack=%d other=%d gone=%d lamps=%d lamps_not_as_asked=%d lamps_own_mobility=%d lamps_static=%d%s%s"),
        Why, *SetNow, Sources.Num(), Values, ValuesBad, Places.Num(), Ours, Pack, Other, Gone, LampsNow, LampsBad, MobilityOwn, Static,
        First.IsEmpty() ? TEXT("") : TEXT(" first="), *First);
}

void UPalmMapBeachOursPaint::Houses()
{
    for (int32 House = 0; House < HouseRows.Num(); ++House)
    {
        const FHouse& Row = HouseRows[House];
        int32 Count = 0, Movable = 0, Neon = 0;
        for (const FSource& S : Sources) Count += S.House == House ? 1 : 0;
        for (const FLamp& Lamp : Lamps)
            if (Lamp.House == House) { Movable += Lamp.bMadeMovable ? 1 : 0; Neon += Lamp.bNeon ? 1 : 0; }
        TArray<TPair<FName, int32>> Left = Row.Left.Array();
        Left.Sort([](const TPair<FName, int32>& A, const TPair<FName, int32>& B) { return A.Value > B.Value; });
        FString Rest;
        for (int32 I = 0; I < Left.Num() && I < 10; ++I) Rest += FString::Printf(TEXT("%s%s:%d"), I ? TEXT(",") : TEXT(""), *Left[I].Key.ToString(), Left[I].Value);
        FString Named;
        int32 NamedPlaces = 0;
        for (const TPair<FName, int32>& Pair : Row.Named) { Named += FString::Printf(TEXT("%s%s:%d"), Named.IsEmpty() ? TEXT("") : TEXT(","), *Pair.Key.ToString(), Pair.Value); NamedPlaces += Pair.Value; }
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT house=%s pieces=%d by_level_instance=%d places_taken=%d of=%d (wall=%d trim=%d fabric=%d neon=%d string=%d lens=%d) instances=%d lamps=%d (neon=%d made_movable=%d) named_a_role_and_left=%d [%s] other_materials=%d, the ten largest: %s"),
            *Row.Id, Row.Pieces, Row.ByOwner, Row.Places, Row.AllPlaces, Row.PlacesByKind[KWall], Row.PlacesByKind[KTrim], Row.PlacesByKind[KFabric],
            Row.PlacesByKind[KNeon], Row.PlacesByKind[KString], Row.PlacesByKind[KLens], Count, Row.Lamps, Neon, Movable, NamedPlaces, *Named, Left.Num(), *Rest);
        for (const FLamp& Lamp : Lamps)
            if (const ULightComponent* Light = Lamp.House == House ? Lamp.Light.Get() : nullptr)
                UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT   lamp house=%s %s level=%s own=%s own_mobility=%d takes=%s now=%s mobility_now=%d"), *Row.Id, *Light->GetClass()->GetName(),
                    *LevelName(Light->GetComponentLevel()), *Lamp.Own.ToHex(), int32(Lamp.OwnMobility), Lamp.bNeon ? TEXT("Neon") : TEXT("Lamp"), *Light->LightColor.ToHex(), int32(Light->Mobility.GetValue()));
        for (const FSource& S : Sources)
            if (S.House == House)
                UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT   source house=%s %s kind=%s role=%s places=%d own=(%.4f,%.4f,%.4f) now=(%.4f,%.4f,%.4f)"), *Row.Id, *S.Name.ToString(),
                    GKindNames[S.Kind], GRoleNames[S.Role], S.Places, S.Own.R, S.Own.G, S.Own.B, S.Now.R, S.Now.G, S.Now.B);
    }
}

void UPalmMapBeachOursPaint::Summary(const TCHAR* Why)
{
    int32 Pieces = 0, ByOwner = 0, All = 0, HousesSeen = 0, Kinds[KindCount] = {0, 0, 0, 0, 0, 0}, Static = 0;
    for (const FHouse& Row : HouseRows)
    {
        Pieces += Row.Pieces;
        ByOwner += Row.ByOwner;
        All += Row.AllPlaces;
        HousesSeen += Row.Pieces > 0 ? 1 : 0;
        for (int32 K = 0; K < KindCount; ++K) Kinds[K] += Row.PlacesByKind[K];
    }
    for (const FLamp& Lamp : Lamps) Static += Lamp.OwnMobility == uint8(EComponentMobility::Static) ? 1 : 0;
    ++Summaries;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT summary why=%s set=%s houses=%d of %d pieces=%d by_level_instance=%d places=%d of %d (wall=%d trim=%d fabric=%d neon=%d string=%d lens=%d) instances=%d lamps=%d lamps_static_by_the_pack=%d made_movable=%d no_such_parameter=%d fabric_kept=%d lens_skipped=%d lamps_skipped=%d lamps_plain=%d other_houses_pieces=%d levels=%d look_ms=%.1f paint_ms=%.1f last_piece_at_s=%.1f places_laid_after_the_black=%d lamps_after_the_black=%d seconds=%.1f"),
        Why, *SetNow, HousesSeen, HouseRows.Num(), Pieces, ByOwner, Places.Num(), All, Kinds[KWall], Kinds[KTrim], Kinds[KFabric], Kinds[KNeon], Kinds[KString], Kinds[KLens],
        Sources.Num(), Lamps.Num(), Static, MadeMovable, NoParam, KeptFabric, SkippedLens, SkippedLamps, PlainLamps, OtherHouse, Levels,
        LookSeconds * 1000., PaintSeconds * 1000., LastPieceAt, LaidInSight, LampsInSight, FPlatformTime::Seconds() - Began);
}

void UPalmMapBeachOursPaint::Tick(float DeltaTime)
{
    ++Ticks;
    UWorld* World = GetWorld();
    if (!World) return;
    if (bPruneDue) Prune();

    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        static FKey Key;
        static FString KeyText;
        const FString Named = HeadText(TEXT("Key"), TEXT("Seven"));
        if (Named != KeyText)
        {
            KeyText = Named;
            Key = FKey(FName(*Named));
            if (!Key.IsValid()) Key = EKeys::Seven;
        }
        const APalmController* Palm = Cast<APalmController>(PC);
        const double Now = FPlatformTime::Seconds();
        if (PC->WasInputKeyJustPressed(Key) && (!Palm || Palm->GetScreen() == EPalmScreen::Playing) && Now - LastStep > .15)
        {
            LastStep = Now;
            Next(TEXT("key"));
        }
    }

    if (PendingAt != INDEX_NONE)
    {
        const int32 PerFrame = FMath::Clamp(FCString::Atoi(*HeadText(TEXT("PlacesPerFrame"), TEXT("1500"))), 50, 100000);
        const int32 End = FMath::Min(Places.Num(), PendingAt + PerFrame);
        for (int32 I = PendingAt; I < End; ++I) Lay(Places[I], bPendingOurs);
        PendingAt = End >= Places.Num() ? INDEX_NONE : End;
        if (PendingAt == INDEX_NONE) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PAINT instances=%d done places=%d"), bPendingOurs ? 1 : 0, Places.Num());
    }
    if (bSummaryDue && ++Calm >= CalmTicksForSummary)
    {
        bSummaryDue = false;
        Summary(TEXT("arrived"));
    }
}

FString UPalmMapBeachOursPaint::StatusLine() const
{
    if (!bBegun) return TEXT("paint off for this map");
    int32 All = 0, HousesSeen = 0;
    for (const FHouse& Row : HouseRows) { All += Row.AllPlaces; HousesSeen += Row.Pieces > 0 ? 1 : 0; }
    return FString::Printf(TEXT("set=%s sets=%s houses=%d of %d places=%d of %d instances=%d instances_on=%d lamps=%d made_movable=%d steps=%d last_step_ms=%.2f ini=%s levels=%d ticks=%d"),
        *SetNow, *FString::Join(SetNames, TEXT(",")), HousesSeen, HouseRows.Num(), Places.Num(), All, Sources.Num(), bInstancesOn ? 1 : 0, Lamps.Num(), MadeMovable,
        Steps, LastStepMs, bIniFromFile ? TEXT("file") : TEXT("missing"), Levels, Ticks);
}

FString UPalmMapBeachOursPaint::Status(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMapBeachOursPaint* Paint = World ? World->GetSubsystem<UPalmMapBeachOursPaint>() : nullptr;
    return Paint ? Paint->StatusLine() : FString(TEXT("no paint"));
}
