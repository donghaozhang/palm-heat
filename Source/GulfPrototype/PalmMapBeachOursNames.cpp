#include "PalmMapBeachOursNames.h"

#include "PalmActorMap.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmPortHud.h"

#include "Components/LocalLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

#if defined(__has_include)
#if __has_include("PalmMapBeachOursSigns.h")
#include "PalmMapBeachOursSigns.h"
#define PALM_OURS_SIGNS 1
#endif
#endif
#ifndef PALM_OURS_SIGNS
#define PALM_OURS_SIGNS 0
#endif

namespace
{

struct FNamesPiece
{
    const TCHAR* House;
    const TCHAR* Folder;
    const TCHAR* Level;
    const TCHAR* Actor;
    const TCHAR* Mesh;
    const TCHAR* Words;
    int32 Kind;
};

struct FNamesLamp
{
    const TCHAR* House;
    const TCHAR* Folder;
    const TCHAR* Level;
    const TCHAR* Actor;
    const TCHAR* Words;
};

struct FNamesLampLevel
{
    const TCHAR* House;
    const TCHAR* Word;
    int32 Count;
};

struct FNamesRelief
{
    const TCHAR* House;
    const TCHAR* Folder;
    const TCHAR* Actor;
    const TCHAR* Mesh;
    const TCHAR* Words;
    const TCHAR* Panel;
    int32 PanelSlot;
    double X0, Y0, Z0, X1, Y1, Z1;
};

const FNamesPiece GPieces[] = {
#define PALM_NAMES_PIECE(House, Folder, Level, Actor, Mesh, Words, Kind) {TEXT(House), TEXT(Folder), TEXT(Level), TEXT(Actor), TEXT(Mesh), TEXT(Words), Kind},
#define PALM_NAMES_LAMP(House, Folder, Level, Actor, Words)
#define PALM_NAMES_LAMPLEVEL(House, Word, Count)
#define PALM_NAMES_RELIEF(House, Folder, Actor, Mesh, Words, Panel, PanelSlot, X0, Y0, Z0, X1, Y1, Z1)
#include "PalmMapBeach_Names.inl"
#undef PALM_NAMES_PIECE
#undef PALM_NAMES_LAMP
#undef PALM_NAMES_LAMPLEVEL
#undef PALM_NAMES_RELIEF
    {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0}};

const FNamesLamp GLamps[] = {
#define PALM_NAMES_PIECE(House, Folder, Level, Actor, Mesh, Words, Kind)
#define PALM_NAMES_LAMP(House, Folder, Level, Actor, Words) {TEXT(House), TEXT(Folder), TEXT(Level), TEXT(Actor), TEXT(Words)},
#define PALM_NAMES_LAMPLEVEL(House, Word, Count)
#define PALM_NAMES_RELIEF(House, Folder, Actor, Mesh, Words, Panel, PanelSlot, X0, Y0, Z0, X1, Y1, Z1)
#include "PalmMapBeach_Names.inl"
#undef PALM_NAMES_PIECE
#undef PALM_NAMES_LAMP
#undef PALM_NAMES_LAMPLEVEL
#undef PALM_NAMES_RELIEF
    {nullptr, nullptr, nullptr, nullptr, nullptr}};

const FNamesLampLevel GLampLevels[] = {
#define PALM_NAMES_PIECE(House, Folder, Level, Actor, Mesh, Words, Kind)
#define PALM_NAMES_LAMP(House, Folder, Level, Actor, Words)
#define PALM_NAMES_LAMPLEVEL(House, Word, Count) {TEXT(House), TEXT(Word), Count},
#define PALM_NAMES_RELIEF(House, Folder, Actor, Mesh, Words, Panel, PanelSlot, X0, Y0, Z0, X1, Y1, Z1)
#include "PalmMapBeach_Names.inl"
#undef PALM_NAMES_PIECE
#undef PALM_NAMES_LAMP
#undef PALM_NAMES_LAMPLEVEL
#undef PALM_NAMES_RELIEF
    {nullptr, nullptr, 0}};

const FNamesRelief GReliefs[] = {
#define PALM_NAMES_PIECE(House, Folder, Level, Actor, Mesh, Words, Kind)
#define PALM_NAMES_LAMP(House, Folder, Level, Actor, Words)
#define PALM_NAMES_LAMPLEVEL(House, Word, Count)
#define PALM_NAMES_RELIEF(House, Folder, Actor, Mesh, Words, Panel, PanelSlot, X0, Y0, Z0, X1, Y1, Z1) {TEXT(House), TEXT(Folder), TEXT(Actor), TEXT(Mesh), TEXT(Words), TEXT(Panel), PanelSlot, X0, Y0, Z0, X1, Y1, Z1},
#include "PalmMapBeach_Names.inl"
#undef PALM_NAMES_PIECE
#undef PALM_NAMES_LAMP
#undef PALM_NAMES_LAMPLEVEL
#undef PALM_NAMES_RELIEF
    {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, 0, 0., 0., 0., 0., 0., 0.}};

const int32 PieceCount = UE_ARRAY_COUNT(GPieces) - 1;
const int32 LampCount = UE_ARRAY_COUNT(GLamps) - 1;
const int32 LampLevelCount = UE_ARRAY_COUNT(GLampLevels) - 1;
const int32 ReliefCount = UE_ARRAY_COUNT(GReliefs) - 1;

enum : uint8 { KindPiece = 0, KindLamp = 1, KindLevelLamp = 2, KindRelief = 3 };

struct FNamesIndex
{
    TMap<FName, int32> PieceByActor, PieceByMesh, LampByActor, ReliefByActor, ReliefByMesh;
    int32 LevelLampsWanted = 0;
    FNamesIndex()
    {
        for (int32 I = 0; I < PieceCount; ++I)
        {
            if (GPieces[I].Actor[0]) PieceByActor.Add(FName(GPieces[I].Actor), I);
            if (!PieceByMesh.Contains(FName(GPieces[I].Mesh))) PieceByMesh.Add(FName(GPieces[I].Mesh), I);
        }
        for (int32 I = 0; I < LampCount; ++I) LampByActor.Add(FName(GLamps[I].Actor), I);
        for (int32 I = 0; I < LampLevelCount; ++I) LevelLampsWanted += GLampLevels[I].Count;
        for (int32 I = 0; I < ReliefCount; ++I)
        {
            if (GReliefs[I].Actor[0]) ReliefByActor.Add(FName(GReliefs[I].Actor), I);
            if (!ReliefByMesh.Contains(FName(GReliefs[I].Mesh))) ReliefByMesh.Add(FName(GReliefs[I].Mesh), I);
        }
    }
};

const FNamesIndex& Index()
{
    static const FNamesIndex TheIndex;
    return TheIndex;
}

const TCHAR* const GNamesBuiltIn =
    TEXT("[PalmBeachOursNames]\nDefault=1\nKey=Eight\nSeconds=2.0\nLamps=1\nRelief=1\nCollision=1\n")
    TEXT("[Set0]\nLabel=Pack names: as shipped\n")
    TEXT("[Set1]\nLabel=Pack names: hidden\n");

const TCHAR* const GNamesHead = TEXT("PalmBeachOursNames");

TMap<FString, TMap<FString, FString>> GNamesIni;
TMap<FString, FString> GNamesSetByConsole;
bool GNamesRead = false, GNamesFromFile = false;

FString Unescape(const FString& In)
{
    FString Out;
    Out.Reserve(In.Len());
    for (int32 I = 0; I < In.Len(); ++I)
    {
        if (In[I] == TEXT('\\') && I + 5 < In.Len() && (In[I + 1] == TEXT('u') || In[I + 1] == TEXT('U')) &&
            FChar::IsHexDigit(In[I + 2]) && FChar::IsHexDigit(In[I + 3]) && FChar::IsHexDigit(In[I + 4]) && FChar::IsHexDigit(In[I + 5]))
        {
            const uint32 Code = (FParse::HexDigit(In[I + 2]) << 12) | (FParse::HexDigit(In[I + 3]) << 8) | (FParse::HexDigit(In[I + 4]) << 4) | FParse::HexDigit(In[I + 5]);
            Out.AppendChar(TCHAR(Code));
            I += 5;
            continue;
        }
        Out.AppendChar(In[I]);
    }
    return Out;
}

void ParseNames(const FString& Text, TMap<FString, TMap<FString, FString>>& Out)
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
            if (!Section.IsEmpty()) Out.FindOrAdd(Section);
            continue;
        }
        FString Key, Value;
        if (Section.IsEmpty() || !Line.Split(TEXT("="), &Key, &Value)) continue;
        int32 Note = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Note)) Value.LeftInline(Note);
        Key.TrimStartAndEndInline();
        Value.TrimStartAndEndInline();
        if (!Key.IsEmpty()) Out.FindOrAdd(Section).Add(Key, Unescape(Value));
    }
}

void ReadNames()
{
    GNamesIni.Reset();
    GNamesFromFile = false;
    const FString Path = FPaths::Combine(FPaths::ProjectConfigDir(), TEXT("DefaultPalmBeachOursNames.ini"));
    FString Text;
    if (FFileHelper::LoadFileToString(Text, *Path))
    {
        ParseNames(Text, GNamesIni);
        GNamesFromFile = GNamesIni.Contains(GNamesHead);
    }
    if (!GNamesFromFile)
    {
        GNamesIni.Reset();
        ParseNames(FString(GNamesBuiltIn), GNamesIni);
    }
    GNamesRead = true;
}

FString IniText(const TCHAR* Section, const TCHAR* Key, const TCHAR* Default)
{
    if (!GNamesRead) ReadNames();
    if (FCString::Stricmp(Section, GNamesHead) == 0)
        if (const FString* Set = GNamesSetByConsole.Find(Key)) return *Set;
    const TMap<FString, FString>* Lines = GNamesIni.Find(Section);
    const FString* Text = Lines ? Lines->Find(Key) : nullptr;
    return Text && !Text->IsEmpty() ? *Text : FString(Default);
}

int32 SwitchSet()
{
    int32 Value = -1;
    if (!FParse::Value(FCommandLine::Get(), TEXT("-PalmOursNames="), Value)) return -1;
    return Value != 0 ? 1 : 0;
}

FString NoSpace(FString Text)
{
    Text.ReplaceInline(TEXT(" "), TEXT("_"));
    return Text.IsEmpty() ? FString(TEXT("-")) : Text;
}

// Play In Editor puts UEDPIE_0_ before the name.
FString LevelNameOf(const ULevel* Level)
{
    return Level && Level->GetOutermost() ? UWorld::RemovePIEPrefix(FPackageName::GetShortName(Level->GetOutermost()->GetName())) : FString();
}

bool LevelFits(const FString& LevelName, const TCHAR* Word)
{
    if (!Word || !Word[0]) return true;
    return LevelName.Equals(Word, ESearchCase::IgnoreCase) || LevelName.StartsWith(FString(Word) + TEXT("_LevelInstance_"), ESearchCase::IgnoreCase);
}

bool FolderFits(const AActor* Actor, const TCHAR* Folder)
{
    if (!Folder || !Folder[0]) return true;
    const FString Has = PalmActorMap::Folder(Actor);
    return Has.IsEmpty() || Has.Contains(Folder);
}

#if PALM_OURS_SIGNS
template <typename TWorld> auto OursShow(TWorld* World, bool bOn, int) -> decltype(FPalmBeachOursSigns::Show(World, bOn), void()) { FPalmBeachOursSigns::Show(World, bOn); }
template <typename TWorld> auto OursShow(TWorld* World, bool bOn, long) -> decltype(FPalmBeachOursSigns::Show(*World, bOn), void()) { FPalmBeachOursSigns::Show(*World, bOn); }
#endif

void ShowOurs(UWorld* World, bool bOn)
{
#if PALM_OURS_SIGNS
    if (World) OursShow(World, bOn, 0);
#endif
}

UPalmMapBeachOursNames* NamesOf(UWorld* World, const TCHAR* What)
{
    UPalmMapBeachOursNames* Names = World ? World->GetSubsystem<UPalmMapBeachOursNames>() : nullptr;
    if (Names && Names->Begun()) return Names;
    UE_LOG(LogTemp, Display, TEXT("PALM_NAMES %s: this map has no names of the pack to switch: nothing done"), What);
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdNames(TEXT("palm.Map.Ours.Names"),
    TEXT("palm.Map.Ours.Names 0|1: the pack's own hotel names as the pack made them (0) or off, with their neon, their lamps and their collision (1), at once in the running game. No argument: one status line."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmMapBeachOursNames* Names = NamesOf(World, TEXT("console"));
        if (!Names) return;
        if (Args.Num() < 1) { UE_LOG(LogTemp, Display, TEXT("%s"), *Names->Line(TEXT("status"))); return; }
        Names->Switch(FCString::Atoi(*Args[0]), TEXT("console"), true);
    }));

FAutoConsoleCommandWithWorldAndArgs CmdNamesReload(TEXT("palm.Map.Ours.Names.Reload"),
    TEXT("palm.Map.Ours.Names.Reload: reads Config/DefaultPalmBeachOursNames.ini again (the key, the words of the line on the screen, the lamps, the relief) and lays the set in use on anew."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursNames* Names = NamesOf(World, TEXT("reload"))) Names->Reload(TEXT("reload"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdNamesSet(TEXT("palm.Map.Ours.Names.Set"),
    TEXT("palm.Map.Ours.Names.Set <Key> <value>: one line of the ini's head (Key, Seconds, Lamps, Relief, Collision), at once in the running game (kept until palm.Map.Ours.Names.Reload or the game's end; no file is written)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmMapBeachOursNames* Names = NamesOf(World, TEXT("set"));
        if (!Names) return;
        if (Args.Num() < 2) { UE_LOG(LogTemp, Display, TEXT("PALM_NAMES set: palm.Map.Ours.Names.Set <Key|Seconds|Lamps|Relief|Collision> <value>")); return; }
        GNamesSetByConsole.Add(Args[0], Args[1]);
        Names->Reload(TEXT("set"));
    }));

FAutoConsoleCommandWithWorldAndArgs CmdNamesStatus(TEXT("palm.Map.Ours.Names.Status"), TEXT("palm.Map.Ours.Names.Status: one line: the set, what is taken and hidden against the table."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursNames* Names = NamesOf(World, TEXT("status"))) { UE_LOG(LogTemp, Display, TEXT("%s"), *Names->Line(TEXT("status"))); }
    }));

FAutoConsoleCommandWithWorldAndArgs CmdNamesCensus(TEXT("palm.Map.Ours.Names.Census"),
    TEXT("palm.Map.Ours.Names.Census: one line for every thing this file has taken (its house's folder, its actor's name, its level, its mesh, its place) and for every other lamp that stands at a name: what the table's generator reads."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursNames* Names = NamesOf(World, TEXT("census"))) Names->Census();
    }));

const int32 CalmTicksForSummary = 90;
}

bool UPalmMapBeachOursNames::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachOursNames::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachOursNames, STATGROUP_Tickables);
}

void UPalmMapBeachOursNames::Head()
{
    KeyName = IniText(GNamesHead, TEXT("Key"), TEXT("Eight"));
    Key = FKey(FName(*KeyName));
    if (!Key.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("PALM_NAMES the ini's Key=%s is no key of the engine: the key 8 is used"), *KeyName);
        KeyName = TEXT("Eight");
        Key = EKeys::Eight;
    }
    Seconds = FMath::Clamp(FCString::Atof(*IniText(GNamesHead, TEXT("Seconds"), TEXT("2.0"))), .5f, 10.f);
    bLampsOff = FCString::Atoi(*IniText(GNamesHead, TEXT("Lamps"), TEXT("1"))) != 0;
    bReliefOn = FCString::Atoi(*IniText(GNamesHead, TEXT("Relief"), TEXT("1"))) != 0;
    bCollisionOff = FCString::Atoi(*IniText(GNamesHead, TEXT("Collision"), TEXT("1"))) != 0;
}

FString UPalmMapBeachOursNames::Label(int32 Set) const
{
    return IniText(Set ? TEXT("Set1") : TEXT("Set0"), TEXT("Label"), Set ? TEXT("Names of the pack: off") : TEXT("Names of the pack: as made"));
}

void UPalmMapBeachOursNames::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bOursNames) return;
    bBegun = true;
    Began = FPlatformTime::Seconds();
    ReadNames();
    GNamesSetByConsole.Reset();
    Head();
    const int32 BySwitch = SwitchSet();
    SetIs = BySwitch >= 0 ? BySwitch : (FCString::Atoi(*IniText(GNamesHead, TEXT("Default"), TEXT("1"))) != 0 ? 1 : 0);
    UE_LOG(LogTemp, Display, TEXT("PALM_NAMES start map=%s set=%d (%s) key=%s table: pieces=%d lamps=%d sign_light_levels=%d (lamps=%d) reliefs=%d ini=%s lamps_off=%d relief=%d collision_off=%d ours_signs=%d (the pack's names are made invisible and lose their collision while playing; no file is changed, no light is made)"),
        *InWorld.GetMapName(), SetIs, BySwitch >= 0 ? TEXT("start switch -PalmOursNames=") : TEXT("the ini's Default"), *KeyName, PieceCount, LampCount, LampLevelCount, Index().LevelLampsWanted, ReliefCount,
        GNamesFromFile ? TEXT("file") : TEXT("built-in"), bLampsOff ? 1 : 0, bReliefOn ? 1 : 0, bCollisionOff ? 1 : 0, PALM_OURS_SIGNS);
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachOursNames::LevelAdded);
    for (ULevel* Level : InWorld.GetLevels()) Look(Level);
    ShowOurs(&InWorld, SetIs == 1);
}

void UPalmMapBeachOursNames::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    AddedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachOursNames::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !Level || World != GetWorld()) return;
    Look(Level);
}

void UPalmMapBeachOursNames::Look(ULevel* Level)
{
    if (!Level) return;
    const double From = FPlatformTime::Seconds();
    const FNamesIndex& Ix = Index();
    const bool bFreed = Ticks > 0 && UPalmMapStage::Cover(this) < 1.f;
    const FString LevelName = LevelNameOf(Level);
    int32 LevelRow = INDEX_NONE;
    for (int32 I = 0; I < LampLevelCount && LevelRow == INDEX_NONE; ++I)
        if (LevelFits(LevelName, GLampLevels[I].Word)) LevelRow = I;
    TInlineComponentArray<ULocalLightComponent*> Lights;
    auto TakeLamps = [&](AActor* Actor, uint8 Kind, int32 Row)
    {
        Lights.Reset();
        Actor->GetComponents(Lights);
        for (ULocalLightComponent* Light : Lights)
        {
            if (!Light || Seen.Contains(FObjectKey(Light))) continue;
            Seen.Add(FObjectKey(Light));
            FTaken& Thing = Taken.AddDefaulted_GetRef();
            Thing.Component = Light;
            Thing.Kind = Kind;
            Thing.Row = Row;
            if (bFreed) ++AfterBlack;
            if (SetIs == 1) Put(Thing, true);
        }
    };
    for (AActor* Actor : Level->Actors)
    {
        if (!Actor) continue;
        const FName ActorName = Actor->GetFName();
        if (LevelRow != INDEX_NONE) TakeLamps(Actor, KindLevelLamp, LevelRow);
        else if (const int32* LampRow = Ix.LampByActor.Find(ActorName))
        {
            if (!LevelFits(LevelName, GLamps[*LampRow].Level)) continue;
            if (!FolderFits(Actor, GLamps[*LampRow].Folder)) ++FolderDiffers;
            TakeLamps(Actor, KindLamp, *LampRow);
            continue;
        }
        const AStaticMeshActor* MeshActor = Cast<AStaticMeshActor>(Actor);
        UStaticMeshComponent* Part = MeshActor ? MeshActor->GetStaticMeshComponent() : nullptr;
        const UStaticMesh* Mesh = Part ? Part->GetStaticMesh() : nullptr;
        if (!Mesh || Seen.Contains(FObjectKey(Part))) continue;
        const FName MeshName = Mesh->GetFName();

        const int32* Row = Ix.PieceByActor.Find(ActorName);
        bool bByMesh = false;
        if (Row && !LevelFits(LevelName, GPieces[*Row].Level)) Row = nullptr;
        if (Row && MeshName != FName(GPieces[*Row].Mesh)) { ++MeshDiffers; Row = nullptr; }
        if (!Row) { Row = Ix.PieceByMesh.Find(MeshName); bByMesh = Row != nullptr; }
        if (Row)
        {
            if (!Part->IsVisible()) continue;
            Seen.Add(FObjectKey(Part));
            FTaken& Thing = Taken.AddDefaulted_GetRef();
            Thing.Component = Part;
            Thing.Kind = KindPiece;
            Thing.Row = *Row;
            Thing.CollisionWas = uint8(Part->GetCollisionEnabled());
            Thing.bByMesh = bByMesh;
            if (bByMesh) ++ByMesh;
            else if (!FolderFits(Actor, GPieces[*Row].Folder)) ++FolderDiffers;
            if (bFreed) ++AfterBlack;
            if (SetIs == 1) Put(Thing, true);
            continue;
        }

        const int32* Relief = Ix.ReliefByActor.Find(ActorName);
        bByMesh = false;
        if (Relief && LevelRow != INDEX_NONE) Relief = nullptr;
        if (Relief && MeshName != FName(GReliefs[*Relief].Mesh)) Relief = nullptr;
        if (!Relief) { Relief = Ix.ReliefByMesh.Find(MeshName); bByMesh = Relief != nullptr; }
        if (!Relief || !Part->IsVisible()) continue;
        Seen.Add(FObjectKey(Part));
        FTaken& Thing = Taken.AddDefaulted_GetRef();
        Thing.Component = Part;
        Thing.Kind = KindRelief;
        Thing.Row = *Relief;
        Thing.bByMesh = bByMesh;
        if (bByMesh) ++ByMesh;
        else if (!FolderFits(Actor, GReliefs[*Relief].Folder)) ++FolderDiffers;
        if (bFreed) ++AfterBlack;

        const FNamesRelief& Rule = GReliefs[*Relief];
        Thing.Slot = FMath::Clamp(Rule.PanelSlot, 0, FMath::Max(0, Part->GetNumMaterials() - 1));
        const FName PanelName(Rule.Panel);
        for (int32 Slot = 0; Slot < Part->GetNumMaterials(); ++Slot)
        {
            bool bFound = false;
            for (const UMaterialInterface* Material = Part->GetMaterial(Slot); Material && !bFound;)
            {
                bFound = Material->GetFName() == PanelName;
                const UMaterialInstance* Instance = Cast<UMaterialInstance>(Material);
                Material = Instance ? Instance->Parent.Get() : nullptr;
            }
            if (bFound) { Thing.Slot = Slot; break; }
        }

        if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
        {
            UStaticMeshComponent* Plate = NewObject<UStaticMeshComponent>(Actor, NAME_None, RF_Transient);
            Plate->SetStaticMesh(Cube);
            Plate->SetMobility(Part->Mobility);
            Plate->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Plate->SetGenerateOverlapEvents(false);
            Plate->SetCastShadow(false);
            Plate->SetupAttachment(Part);
            Plate->SetRelativeLocation(FVector((Rule.X0 + Rule.X1) * .5, (Rule.Y0 + Rule.Y1) * .5, (Rule.Z0 + Rule.Z1) * .5));
            Plate->SetRelativeScale3D(FVector(FMath::Abs(Rule.X1 - Rule.X0) / 100., FMath::Abs(Rule.Y1 - Rule.Y0) / 100., FMath::Abs(Rule.Z1 - Rule.Z0) / 100.));
            Plate->SetMaterial(0, Part->GetMaterial(Thing.Slot));
            Plate->SetVisibility(false, false);
            Plate->RegisterComponent();
            Thing.Plate = Plate;
        }
        else ++PlatesFailed;
        if (SetIs == 1) Put(Thing, true);
    }
    ++Levels;
    LookSeconds += FPlatformTime::Seconds() - From;
    bSummaryDue = true;
    Calm = 0;
}

void UPalmMapBeachOursNames::Put(FTaken& Thing, bool bOff)
{
    USceneComponent* Part = Thing.Component.Get();
    if (!Part) return;
    switch (Thing.Kind)
    {
    case KindPiece:
        Part->SetVisibility(!bOff, false);
        if (UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(Part))
            Body->SetCollisionEnabled(bOff && bCollisionOff ? ECollisionEnabled::NoCollision : ECollisionEnabled::Type(Thing.CollisionWas));
        Thing.bHidden = bOff;
        break;
    case KindLamp:
    case KindLevelLamp:
    {
        const bool bOut = bOff && bLampsOff;
        if (bOut)
        {
            if (Part->GetVisibleFlag())
            {
                Part->SetVisibility(false, false);
                Thing.bMineOff = true;
            }
        }
        else if (Thing.bMineOff)
        {
            Part->SetVisibility(true, false);
            Thing.bMineOff = false;
        }
        Thing.bHidden = bOut;
        break;
    }
    case KindRelief:
    {
        const bool bCover = bOff && bReliefOn;
        if (UStaticMeshComponent* Plate = Thing.Plate.Get())
        {
            if (bCover)
                if (const UStaticMeshComponent* Wall = Cast<UStaticMeshComponent>(Part)) Plate->SetMaterial(0, Wall->GetMaterial(Thing.Slot));
            Plate->SetVisibility(bCover, false);
            Thing.bHidden = bCover;
        }
        break;
    }
    default:
        break;
    }
}

void UPalmMapBeachOursNames::Switch(int32 Set, const TCHAR* Why, bool bSay)
{
    SetIs = Set != 0 ? 1 : 0;
    for (FTaken& Thing : Taken) Put(Thing, SetIs == 1);
    ++Switches;
    ShowOurs(GetWorld(), SetIs == 1);
    if (bSay) FPalmPortHud::Flash(Label(SetIs), Seconds);
    UE_LOG(LogTemp, Display, TEXT("%s"), *Line(Why));
}

void UPalmMapBeachOursNames::Reload(const TCHAR* Why)
{
    if (FCString::Strcmp(Why, TEXT("set")) != 0)
    {
        GNamesSetByConsole.Reset();
        ReadNames();
    }
    Head();
    for (FTaken& Thing : Taken) Put(Thing, SetIs == 1);
    UE_LOG(LogTemp, Display, TEXT("%s"), *Line(Why));
}

FString UPalmMapBeachOursNames::Line(const TCHAR* Why) const
{
    int32 Count[4] = {}, Hidden[4] = {}, Gone = 0, WithCollision = 0, Names = 0;
    for (const FTaken& Thing : Taken)
    {
        if (!Thing.Component.IsValid()) { ++Gone; continue; }
        ++Count[Thing.Kind];
        if (Thing.bHidden) ++Hidden[Thing.Kind];
        if (Thing.Kind == KindPiece)
        {
            if (Thing.CollisionWas != uint8(ECollisionEnabled::NoCollision)) ++WithCollision;
            if (GPieces[Thing.Row].Kind == 0) ++Names;
        }
    }
    const bool bOff = Count[KindPiece] != PieceCount || Count[KindLamp] != LampCount || Count[KindLevelLamp] != Index().LevelLampsWanted || Count[KindRelief] != ReliefCount ||
        ByMesh > 0 || MeshDiffers > 0 || FolderDiffers > 0 || PlatesFailed > 0;
    return FString::Printf(TEXT("PALM_NAMES %s set=%d pieces=%d/%d (names=%d, with_collision=%d) hidden=%d lamps=%d/%d out=%d sign_level_lamps=%d/%d out=%d reliefs=%d/%d covered=%d table_%s by_mesh=%d mesh_differs=%d folder_differs=%d plates_failed=%d taken_after_the_black=%d relit=%d gone=%d switches=%d key=%s ini=%s lamps_off=%d relief=%d collision_off=%d ours_signs=%d levels=%d look_ms=%.1f seconds=%.1f"),
        Why, SetIs, Count[KindPiece], PieceCount, Names, WithCollision, Hidden[KindPiece], Count[KindLamp], LampCount, Hidden[KindLamp], Count[KindLevelLamp], Index().LevelLampsWanted, Hidden[KindLevelLamp],
        Count[KindRelief], ReliefCount, Hidden[KindRelief], bOff ? TEXT("OFF") : TEXT("met"), ByMesh, MeshDiffers, FolderDiffers, PlatesFailed, AfterBlack, Relit, Gone, Switches, *KeyName,
        GNamesFromFile ? TEXT("file") : TEXT("built-in"), bLampsOff ? 1 : 0, bReliefOn ? 1 : 0, bCollisionOff ? 1 : 0, PALM_OURS_SIGNS, Levels, LookSeconds * 1000., FPlatformTime::Seconds() - Began);
}

void UPalmMapBeachOursNames::Census()
{
    UWorld* World = GetWorld();
    if (!World) return;
    static const TCHAR* const KindNames[] = {TEXT("piece"), TEXT("lamp"), TEXT("levellamp"), TEXT("relief")};
    TArray<FBox> NameBoxes;
    int32 Lines = 0;
    for (const FTaken& Thing : Taken)
    {
        const USceneComponent* Part = Thing.Component.Get();
        const AActor* Actor = Part ? Part->GetOwner() : nullptr;
        if (!Actor) continue;
        const FVector At = Part->GetComponentLocation();
        const FRotator Turn = Part->GetComponentRotation();
        FString More;
        if (const UStaticMeshComponent* MeshPart = Cast<UStaticMeshComponent>(Part))
        {
            const FBox Box = MeshPart->Bounds.GetBox();
            if (Thing.Kind == KindPiece) NameBoxes.Add(Box);
            More = FString::Printf(TEXT(" mesh=%s box=%.0f,%.0f,%.0f,%.0f,%.0f,%.0f scale=%.2f,%.2f,%.2f collision_was=%d materials=%d"),
                MeshPart->GetStaticMesh() ? *MeshPart->GetStaticMesh()->GetName() : TEXT("-"), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z,
                MeshPart->GetComponentScale().X, MeshPart->GetComponentScale().Y, MeshPart->GetComponentScale().Z, int32(Thing.CollisionWas), MeshPart->GetNumMaterials());
            if (Thing.Kind == KindRelief) More += FString::Printf(TEXT(" panel_slot=%d panel=%s plate=%d"), Thing.Slot,
                MeshPart->GetMaterial(Thing.Slot) ? *MeshPart->GetMaterial(Thing.Slot)->GetName() : TEXT("-"), Thing.Plate.IsValid() ? 1 : 0);
        }
        else if (const ULocalLightComponent* Light = Cast<ULocalLightComponent>(Part))
        {
            const FColor Colour = Light->LightColor;
            More = FString::Printf(TEXT(" light=%s rgb=%d,%d,%d intensity=%.2f radius=%.0f visible=%d mine_off=%d"), *Light->GetClass()->GetName(), Colour.R, Colour.G, Colour.B,
                Light->Intensity, Light->AttenuationRadius, Light->GetVisibleFlag() ? 1 : 0, Thing.bMineOff ? 1 : 0);
        }
        const TCHAR* House = Thing.Kind == KindPiece ? GPieces[Thing.Row].House : Thing.Kind == KindLamp ? GLamps[Thing.Row].House : Thing.Kind == KindLevelLamp ? GLampLevels[Thing.Row].House : GReliefs[Thing.Row].House;
        UE_LOG(LogTemp, Display, TEXT("PALM_NAMES census kind=%s row=%d house=%s by_mesh=%d hidden=%d actor=%s folder=%s level=%s class=%s at=%.0f,%.0f,%.0f yaw=%.1f mobility=%d%s"),
            KindNames[Thing.Kind], Thing.Row, House, Thing.bByMesh ? 1 : 0, Thing.bHidden ? 1 : 0, *Actor->GetName(), *NoSpace(PalmActorMap::Folder(Actor)), *NoSpace(LevelNameOf(Actor->GetLevel())),
            *Actor->GetClass()->GetName(), At.X, At.Y, At.Z, Turn.Yaw, int32(Part->Mobility.GetValue()), *More);
        ++Lines;
    }
    int32 Near = 0;
    TInlineComponentArray<ULocalLightComponent*> Lights;
    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor) continue;
            Lights.Reset();
            Actor->GetComponents(Lights);
            for (const ULocalLightComponent* Light : Lights)
            {
                if (!Light || Seen.Contains(FObjectKey(Light))) continue;
                const FVector At = Light->GetComponentLocation();
                double Least = 1.e9;
                for (const FBox& Box : NameBoxes) Least = FMath::Min(Least, FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(At)));
                if (Least > 150.) continue;
                const FColor Colour = Light->LightColor;
                UE_LOG(LogTemp, Display, TEXT("PALM_NAMES census kind=near cm=%.0f actor=%s folder=%s level=%s class=%s at=%.0f,%.0f,%.0f light=%s rgb=%d,%d,%d intensity=%.2f radius=%.0f visible=%d mobility=%d"),
                    Least, *Actor->GetName(), *NoSpace(PalmActorMap::Folder(Actor)), *NoSpace(LevelNameOf(Level)), *Actor->GetClass()->GetName(), At.X, At.Y, At.Z, *Light->GetClass()->GetName(),
                    Colour.R, Colour.G, Colour.B, Light->Intensity, Light->AttenuationRadius, Light->GetVisibleFlag() ? 1 : 0, int32(Light->Mobility.GetValue()));
                ++Near;
            }
        }
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_NAMES census done lines=%d near=%d (%s)"), Lines, Near, *Line(TEXT("census")));
}

void UPalmMapBeachOursNames::Tick(float DeltaTime)
{
    ++Ticks;
    UWorld* World = GetWorld();

    if (const APalmController* PC = World ? Cast<APalmController>(World->GetFirstPlayerController()) : nullptr)
    {
        const bool bDown = Key.IsValid() && PC->IsInputKeyDown(Key);
        if (bDown && !bKeyWasDown && PC->GetScreen() == EPalmScreen::Playing && UPalmMapStage::Cover(World) <= 0.f) Switch(SetIs ? 0 : 1, TEXT("key"), true);
        bKeyWasDown = bDown;
    }

    if (SetIs == 1 && bLampsOff)
        for (FTaken& Thing : Taken)
        {
            if (Thing.Kind != KindLamp && Thing.Kind != KindLevelLamp) continue;
            USceneComponent* Light = Thing.Component.Get();
            if (!Light || !Light->GetVisibleFlag()) continue;
            Light->SetVisibility(false, false);
            Thing.bMineOff = true;
            Thing.bHidden = true;
            ++Relit;
        }
    if (bSummaryDue && ++Calm >= CalmTicksForSummary)
    {
        bSummaryDue = false;
        const FString Text = Line(TEXT("arrived"));
        if (Text.Contains(TEXT(" table_OFF "))) { UE_LOG(LogTemp, Warning, TEXT("%s (the map does not hold what the table was generated from: generate the table again)"), *Text); }
        else { UE_LOG(LogTemp, Display, TEXT("%s"), *Text); }
    }
}

FString UPalmMapBeachOursNames::Status(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMapBeachOursNames* Names = World ? World->GetSubsystem<UPalmMapBeachOursNames>() : nullptr;
    if (!Names) return TEXT("no names switch");
    if (!Names->bBegun) return TEXT("no names switch on this map");
    return Names->Line(TEXT("status"));
}

int32 UPalmMapBeachOursNames::SetNow(const UObject* WorldContext)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    const UPalmMapBeachOursNames* Names = World ? World->GetSubsystem<UPalmMapBeachOursNames>() : nullptr;
    return Names && Names->bBegun ? Names->SetIs : -1;
}

bool UPalmMapBeachOursNames::Choose(const UObject* WorldContext, int32 Set)
{
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull) : nullptr;
    UPalmMapBeachOursNames* Names = World ? World->GetSubsystem<UPalmMapBeachOursNames>() : nullptr;
    if (!Names || !Names->bBegun) return false;
    Names->Switch(Set, TEXT("call"), true);
    return true;
}
