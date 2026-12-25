#include "PalmMapBeachOursShapes.h"

#include "PalmActorMap.h"
#include "PalmController.h"
#include "PalmMap.h"
#include "PalmPortHud.h"
#if __has_include("PalmMapBeachOursPaint.h")
#include "PalmMapBeachOursPaint.h"
#define PALM_OURS_SHAPES_WITH_PAINT 1
#else
#define PALM_OURS_SHAPES_WITH_PAINT 0
#endif

#if __has_include("PalmMapBeachOursSigns.h")
#include "PalmMapBeachOursSigns.h"
#define PALM_OURS_SHAPES_WITH_SIGNS 1
#else
#define PALM_OURS_SHAPES_WITH_SIGNS 0
#endif

#include "Components/DecalComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "MeshVertexPainter/MeshVertexPainter.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UObject/UObjectIterator.h"

namespace
{

TAutoConsoleVariable<int32> CVarOursShapes(TEXT("palm.Map.Ours.Shapes"), 0,
    TEXT("palm.Map.Ours.Shapes 0|1: on the Beach City map, 1 = the houses named in Config/DefaultPalmBeachOursShapes.ini get their listed pieces of the pack hidden and our own parts (the engine's basic shapes, in the house's paint) added, in memory; 0 = as shipped (the default): every hidden piece is back, every part of ours is gone. The key Equals does the same."));

TAutoConsoleVariable<int32> CVarOursPlants(TEXT("palm.Map.Ours.Plants"), 1,
    TEXT("1 = a ball marked hedge=1 in DefaultPalmBeachOursShapes.ini is the map's own clipped hedge, and lines marked with=plants count: pots under the shrubs whose boxes are hidden; 0 = smooth green balls, and those shrubs hang in the air."),
    ECVF_Default);

const TCHAR* const GShHead = TEXT("PalmBeachOursShapes");
const TCHAR* const GShFile = TEXT("DefaultPalmBeachOursShapes.ini");

struct FShLine
{
    FString Key, Value;
};
struct FShSection
{
    FString Name;
    TArray<FShLine> Lines;
    const FString* Last(const TCHAR* Key) const
    {
        for (int32 I = Lines.Num() - 1; I >= 0; --I)
            if (Lines[I].Key.Equals(Key, ESearchCase::IgnoreCase)) return &Lines[I].Value;
        return nullptr;
    }
};

TMap<FString, FShSection> GShSections;
TMap<FString, FShSection> GShPaint;
bool GShFromFile = false;

bool ShReadFile(const TCHAR* File, TMap<FString, FShSection>& Into)
{
    Into.Reset();
    FString Text;
    if (!FFileHelper::LoadFileToString(Text, *FPaths::Combine(FPaths::ProjectConfigDir(), File))) return false;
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
            if (!Section.IsEmpty()) Into.FindOrAdd(Section).Name = Section;
            continue;
        }
        FString Key, Value;
        if (Section.IsEmpty() || !Line.Split(TEXT("="), &Key, &Value)) continue;
        int32 Note = INDEX_NONE;
        if (Value.FindChar(TEXT(';'), Note)) Value.LeftInline(Note);
        Key.TrimStartAndEndInline();
        Value.TrimStartAndEndInline();
        if (!Key.IsEmpty()) Into.FindOrAdd(Section).Lines.Add({Key, Value});
    }
    return true;
}

void ReadShapesFile()
{
    GShFromFile = ShReadFile(GShFile, GShSections) && GShSections.Contains(GShHead);
    ShReadFile(TEXT("DefaultPalmBeachOursPaint.ini"), GShPaint);
}

bool ShHex(const FString& Text, FLinearColor& Out);

bool ShRoleColour(const FString& Set, const FString& House, const FString& Role, FLinearColor& Out)
{
    const FShSection* Section = GShPaint.Find(Set);
    if (!Section) return false;
    const FString* Text = Section->Last(*FString::Printf(TEXT("H%s.%s"), *House, *Role));
    if (!Text) Text = Section->Last(*FString::Printf(TEXT("All.%s"), *Role));
    return Text && ShHex(*Text, Out);
}

FString ShHeadText(const TCHAR* Key, const TCHAR* Default)
{
    const FShSection* Head = GShSections.Find(GShHead);
    const FString* Text = Head ? Head->Last(Key) : nullptr;
    return Text && !Text->IsEmpty() ? *Text : FString(Default);
}

TArray<FString> ShList(const FString& Text)
{
    TArray<FString> Parts;
    Text.ParseIntoArray(Parts, TEXT(","), true);
    for (FString& Part : Parts) Part.TrimStartAndEndInline();
    Parts.RemoveAll([](const FString& Part) { return Part.IsEmpty(); });
    return Parts;
}

bool ShNumbers(const FString& Text, TArray<double>& Out)
{
    Out.Reset();
    for (const FString& Part : ShList(Text))
    {
        if (!Part.IsNumeric()) return false;
        Out.Add(FCString::Atod(*Part));
    }
    return Out.Num() > 0;
}

struct FShFields
{
    FString First;
    TMap<FString, FString> Map;
    FString Text(const TCHAR* Key, const TCHAR* Default = TEXT("")) const
    {
        const FString* V = Map.Find(Key);
        return V ? *V : FString(Default);
    }
    bool Has(const TCHAR* Key) const { return Map.Contains(Key); }
    double Num(const TCHAR* Key, double Default) const
    {
        const FString* V = Map.Find(Key);
        return V && V->IsNumeric() ? FCString::Atod(**V) : Default;
    }

    void Vec(const TCHAR* Key, double* Out, int32 Count) const
    {
        TArray<double> N;
        const FString* V = Map.Find(Key);
        if (!V || !ShNumbers(*V, N)) return;
        for (int32 I = 0; I < Count && I < N.Num(); ++I) Out[I] = N[I];
    }
};

FShFields ShFields(const FString& Value)
{
    FShFields F;
    TArray<FString> Parts;
    Value.ParseIntoArray(Parts, TEXT("|"), true);
    for (int32 I = 0; I < Parts.Num(); ++I)
    {
        FString Part = Parts[I].TrimStartAndEnd();
        FString Key, Val;
        if (Part.Split(TEXT("="), &Key, &Val)) F.Map.Add(Key.TrimStartAndEnd().ToLower(), Val.TrimStartAndEnd());
        else if (I == 0) F.First = Part;
    }
    return F;
}

bool ShAnyWord(const FString& Name, const TArray<FString>& Words)
{
    for (const FString& Word : Words)
        if (Name.Contains(Word, ESearchCase::IgnoreCase)) return true;
    return false;
}

bool ShFolderHouse(const AActor* Actor, const FString& Folder, FString& OutId)
{
    if (!Actor) return false;
    FString Path = PalmActorMap::Folder(Actor);
    Path.RemoveFromStart(TEXT("/"));
    if (!Path.StartsWith(Folder, ESearchCase::IgnoreCase)) return false;
    Path.RightChopInline(Folder.Len());
    int32 Slash = INDEX_NONE;
    if (Path.FindChar(TEXT('/'), Slash)) Path.LeftInline(Slash);
    OutId = Path;
    return !OutId.IsEmpty();
}

FString ShSourceName(const UMaterialInterface* Material)
{
    if (const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Material))
        return Dynamic->Parent ? Dynamic->Parent->GetName() : Dynamic->GetName();
    return Material ? Material->GetName() : FString();
}

struct FShScan
{
    FString Id;
    FTransform Frame = FTransform::Identity;
    bool bFrame = false;
    TArray<UStaticMeshComponent*> Pieces;
    TArray<AActor*> Actors;
    TMap<UMaterialInterface*, int32> Uses;
};

void ShScan(UWorld* World, const FString& Folder, TArray<FShScan>& Houses, const AActor* Skip)
{
    TMap<FString, int32> Index;
    for (int32 I = 0; I < Houses.Num(); ++I) Index.Add(Houses[I].Id, I);
    ULevelInstanceSubsystem* LevelInstances = World->GetSubsystem<ULevelInstanceSubsystem>();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;
        int32 OwnerHouse = INDEX_NONE;
        if (Level != World->PersistentLevel && LevelInstances)
        {
            const ULevel* At = Level;
            for (int32 Depth = 0; Depth < 8 && At; ++Depth)
            {
                const AActor* Owner = Cast<AActor>(LevelInstances->GetOwningLevelInstance(At));
                if (!Owner) break;
                FString Id;
                if (ShFolderHouse(Owner, Folder, Id))
                {
                    if (const int32* Known = Index.Find(Id)) OwnerHouse = *Known;
                    break;
                }
                At = Owner->GetLevel();
            }
        }
        for (AActor* Actor : Level->Actors)
        {
            if (!Actor || Actor == Skip) continue;
            int32 House = INDEX_NONE;
            FString Id;
            if (ShFolderHouse(Actor, Folder, Id))
            {
                const int32* Known = Index.Find(Id);
                if (!Known) continue;
                House = *Known;
            }
            else if (OwnerHouse != INDEX_NONE) House = OwnerHouse;
            if (House == INDEX_NONE) continue;
            FShScan& Row = Houses[House];
            Row.Actors.Add(Actor);
            Parts.Reset();
            Actor->GetComponents(Parts);
            for (UStaticMeshComponent* Part : Parts)
            {
                if (!Part || !Part->GetStaticMesh()) continue;
                Row.Pieces.Add(Part);
                const int32 Count = Part->GetNumMaterials();
                for (int32 Slot = 0; Slot < Count; ++Slot)
                    if (UMaterialInterface* Material = Part->GetMaterial(Slot)) ++Row.Uses.FindOrAdd(Material);
            }
        }
    }
}

bool ShInFolder(const AActor* Actor, const FString& Folder)
{
    if (!Actor) return false;
    FString Path = PalmActorMap::Folder(Actor);
    Path.RemoveFromStart(TEXT("/"));
    return Path.Equals(Folder, ESearchCase::IgnoreCase) || Path.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase);
}

void ShFolderScan(UWorld* World, const FString& Folder, TArray<AActor*>& Out, const AActor* Skip)
{
    ULevelInstanceSubsystem* LevelInstances = World->GetSubsystem<ULevelInstanceSubsystem>();
    for (ULevel* Level : World->GetLevels())
    {
        if (!Level) continue;
        bool bOwned = false;
        if (Level != World->PersistentLevel && LevelInstances)
        {
            const ULevel* At = Level;
            for (int32 Depth = 0; Depth < 8 && At && !bOwned; ++Depth)
            {
                const AActor* Owner = Cast<AActor>(LevelInstances->GetOwningLevelInstance(At));
                if (!Owner) break;
                bOwned = ShInFolder(Owner, Folder);
                At = Owner->GetLevel();
            }
        }
        for (AActor* Actor : Level->Actors)
            if (Actor && Actor != Skip && (bOwned || ShInFolder(Actor, Folder))) Out.Add(Actor);
    }
}

bool ShFrame(const FShSection& Section, FTransform& Out)
{
    const FString* Text = Section.Last(TEXT("Frame"));
    TArray<double> N;
    if (!Text || !ShNumbers(*Text, N) || N.Num() < 3) return false;
    Out = FTransform(FRotator(0., N.Num() > 3 ? N[3] : 0., 0.), FVector(N[0], N[1], N[2]) * 100.);
    return true;
}

void ShRank(const FShScan& House, const TArray<FString>& Words, const TArray<FString>& Not, TArray<UMaterialInterface*>& Out)
{
    Out.Reset();
    for (const TPair<UMaterialInterface*, int32>& Pair : House.Uses)
    {
        const FString Name = ShSourceName(Pair.Key);
        if (ShAnyWord(Name, Words) && !ShAnyWord(Name, Not)) Out.Add(Pair.Key);
    }
    Out.Sort([&House](const UMaterialInterface& A, const UMaterialInterface& B)
    {
        const int32 UsesA = House.Uses.FindRef(const_cast<UMaterialInterface*>(&A)), UsesB = House.Uses.FindRef(const_cast<UMaterialInterface*>(&B));
        return UsesA != UsesB ? UsesA > UsesB : A.GetName() < B.GetName();
    });
}

struct FShWords
{
    TArray<FString> Wall, Trim, Fabric, Neon, NotNeon;
};

UMaterialInterface* ShPick(const FShScan& House, const FShWords& Words, const FString& Spec)
{
    FString Name = Spec.ToLower();
    TArray<UMaterialInterface*> Ranked;
    int32 Nth = 0;
    if (Name.StartsWith(TEXT("mat:")))
    {
        FString Word = Spec.Mid(4), Number;
        if (Word.Split(TEXT(":"), &Word, &Number)) Nth = FMath::Max(0, FCString::Atoi(*Number) - 1);
        ShRank(House, {Word}, {}, Ranked);
    }
    else
    {
        while (Name.Len() > 0 && FChar::IsDigit(Name[Name.Len() - 1]))
        {
            Nth = FMath::Max(0, FCString::Atoi(*Name.Right(1)) - 1);
            Name.LeftChopInline(1);
        }
        if (Name == TEXT("wall")) ShRank(House, Words.Wall, Words.Neon, Ranked);
        else if (Name == TEXT("trim")) ShRank(House, Words.Trim, Words.Neon, Ranked);
        else if (Name == TEXT("awning")) ShRank(House, Words.Fabric, Words.Neon, Ranked);
        else if (Name == TEXT("neon")) ShRank(House, Words.Neon, Words.NotNeon, Ranked);
        else return nullptr;
    }
    return Ranked.IsEmpty() ? nullptr : Ranked[FMath::Min(Nth, Ranked.Num() - 1)];
}

bool ShHex(const FString& Text, FLinearColor& Out)
{
    FString Hex = Text;
    Hex.RemoveFromStart(TEXT("#"));
    if (Hex.Len() != 6) return false;
    for (const TCHAR C : Hex)
        if (!FChar::IsHexDigit(C)) return false;
    FColor Byte = FColor::FromHex(Hex);
    Byte.A = 255;
    Out = FLinearColor(Byte);
    return true;
}

const FName GShAlbedo(TEXT("Albedo Color"));
const FName GShColour(TEXT("Color"));
const FName GShLayer2(TEXT("Layer 2 Color"));
const FName GShTint(TEXT("TintColorAndOpacity"));
const FName GShSlate(TEXT("SlateUI"));
const FName GShOpacityFromTexture(TEXT("OpacityFromTexture"));
const FName GShBack(TEXT("BackColor"));
const FName GShBright(TEXT("Brightness"));

bool ShShipped(const FShScan& House, const FString& Role, FLinearColor& Out)
{
    const FShSection* Head = GShPaint.Find(TEXT("PalmBeachOursPaint"));
    auto Text = [Head](const TCHAR* Key, const TCHAR* Default) -> FString
    {
        const FString* T = Head ? Head->Last(Key) : nullptr;
        return T && !T->IsEmpty() ? *T : FString(Default);
    };
    const TArray<FString> Keep = ShList(Text(TEXT("KeepMaterials"), TEXT("MI_UmbrellaFabric"))),
        Lens = ShList(Text(TEXT("LensWords"), TEXT("BuildingLights_On,HotelBuildingLight_On,SecurityLight_On"))),
        Glows = ShList(Text(TEXT("StringWords"), TEXT("FairyLights")) + TEXT(",") + Text(TEXT("NeonWords"), TEXT("Neon,Sign_Light"))),
        Wall = ShList(Text(TEXT("WallWords"), TEXT("Stucco,CladdedWall,BlockBrick,Plaster_Out"))),
        Trim = ShList(Text(TEXT("TrimWords"), TEXT("BuildingTrim,WindowTrim,BalconyTrim,BuildingDeco,BuildingArch,HotelSign02_Trim,Details01"))),
        Fabric = ShList(Text(TEXT("FabricWords"), TEXT("AwingFabric,AwningFabric,UmbrellaFabric")));
    const float TwoSaturation = FCString::Atof(*Text(TEXT("WallTwoSaturation"), TEXT("0.12"))), WallShare = FCString::Atof(*Text(TEXT("WallShare"), TEXT("0.25")));
    enum { OneLens = 0, OneGlow, OneWall, OneTrim, OneFabric };
    struct FOne
    {
        const UMaterialInterface* Source;
        int32 Kind, Places;
        FLinearColor Own;
    };
    TArray<FOne> Ones;
    for (const TPair<UMaterialInterface*, int32>& Pair : House.Uses)
    {
        const UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Pair.Key);
        const UMaterialInterface* Source = Dynamic && Dynamic->Parent ? Dynamic->Parent.Get() : Pair.Key;
        if (!Source) continue;
        const FString Name = Source->GetName();
        if (Keep.ContainsByPredicate([&Name](const FString& Kept) { return Name.Equals(Kept, ESearchCase::IgnoreCase); })) continue;
        const int32 Kind = ShAnyWord(Name, Lens) ? OneLens : ShAnyWord(Name, Glows) ? OneGlow : ShAnyWord(Name, Wall) ? OneWall : ShAnyWord(Name, Trim) ? OneTrim : ShAnyWord(Name, Fabric) ? OneFabric : INDEX_NONE;
        FLinearColor Own;
        if (Kind == INDEX_NONE || !Source->GetVectorParameterValue(FMaterialParameterInfo(Kind == OneLens || Kind == OneGlow ? GShColour : GShAlbedo), Own)) continue;
        if (FOne* Known = Ones.FindByPredicate([Source](const FOne& One) { return One.Source == Source; })) Known->Places += Pair.Value;
        else Ones.Add(FOne{Source, Kind, Pair.Value, Own});
    }
    int32 Total = 0, Most = 0;
    const UMaterialInterface* Main = nullptr;
    for (const FOne& One : Ones)
    {
        if (One.Kind != OneWall) continue;
        Total += One.Places;
        if (One.Places > Most) { Most = One.Places; Main = One.Source; }
    }
    auto RoleOf = [&](const FOne& One) -> const TCHAR*
    {
        const float Max = FMath::Max3(One.Own.R, One.Own.G, One.Own.B), Min = FMath::Min3(One.Own.R, One.Own.G, One.Own.B);
        const bool bNeutral = (Max <= 1.e-4f ? 0.f : (Max - Min) / Max) < TwoSaturation;
        switch (One.Kind)
        {
        case OneWall: return bNeutral || One.Source == Main || float(One.Places) >= WallShare * float(FMath::Max(Total, 1)) ? TEXT("Wall") : TEXT("Wall2");
        case OneTrim: return bNeutral ? TEXT("Trim") : TEXT("Wall2");
        case OneFabric: return TEXT("Awning");
        case OneLens: return TEXT("Lamp");
        default: return TEXT("Neon");
        }
    };
    TArray<FString> Tries;
    Tries.Add(Role);
    const bool bBand = Role.Equals(TEXT("Wall2"), ESearchCase::IgnoreCase), bTrim = Role.Equals(TEXT("Trim"), ESearchCase::IgnoreCase), bWall = Role.Equals(TEXT("Wall"), ESearchCase::IgnoreCase);
    if (bBand || bWall) Tries.Add(FString(bBand ? TEXT("Trim") : TEXT("Wall2")));
    if (bTrim) Tries.Add(FString(TEXT("Wall2")));
    if (bBand || bTrim) Tries.Add(FString(TEXT("Wall")));
    if (bWall) Tries.Add(FString(TEXT("Trim")));
    for (const FString& Try : Tries)
    {
        const FOne* Best = nullptr;
        for (const FOne& One : Ones)
            if (Try.Equals(RoleOf(One), ESearchCase::IgnoreCase) && (!Best || One.Places > Best->Places || (One.Places == Best->Places && One.Source->GetName() < Best->Source->GetName()))) Best = &One;
        if (!Best) continue;
        Out = Best->Own;
        const float Top = FMath::Max3(Out.R, Out.G, Out.B);
        if ((Best->Kind == OneLens || Best->Kind == OneGlow) && Top > 1.f) Out = Out * (1.f / Top);
        Out.A = 1.f;
        return true;
    }
    return false;
}

enum { ShCube = 0, ShCylinder, ShCone, ShSphere, ShMeshCount };
const TCHAR* const GShMeshPaths[ShMeshCount] = {TEXT("/Engine/BasicShapes/Cube.Cube"), TEXT("/Engine/BasicShapes/Cylinder.Cylinder"),
    TEXT("/Engine/BasicShapes/Cone.Cone"), TEXT("/Engine/BasicShapes/Sphere.Sphere")};
struct FShPrim
{
    int32 Mesh = ShCube;
    FVector Centre = FVector::ZeroVector;
    FQuat Turn = FQuat::Identity;
    FVector Size = FVector::OneVector;
};

int32 ShMeshOf(const FString& Kind)
{
    if (Kind == TEXT("cyl") || Kind == TEXT("cylinder")) return ShCylinder;
    if (Kind == TEXT("cone")) return ShCone;
    if (Kind == TEXT("ball") || Kind == TEXT("sphere")) return ShSphere;
    return ShCube;
}

bool ShMake(const FShFields& F, const FString& KindIn, const FVector& At, TArray<FShPrim>& Out, double DefaultTile)
{
    const FString Kind = KindIn.ToLower();
    double S[3] = {1., 1., 1.}, T[3] = {0., 0., 0.};
    F.Vec(TEXT("size"), S, 3);
    F.Vec(TEXT("turn"), T, 3);
    const FQuat Turn = FRotator(T[1], T[0], T[2]).Quaternion();
    const FVector Size(FMath::Max(S[0], .005), FMath::Max(S[1], .005), FMath::Max(S[2], .005));
    const FVector Middle = At + FVector(0., 0., Size.Z * .5);
    auto Put = [&Out, &Turn, &Middle](int32 Mesh, const FVector& Local, const FQuat& Own, const FVector& Sz)
    {
        FShPrim P;
        P.Mesh = Mesh;
        P.Centre = Middle + Turn.RotateVector(Local);
        P.Turn = Turn * Own;
        P.Size = Sz;
        Out.Add(P);
    };
    if (Kind == TEXT("box") || Kind == TEXT("plate"))
    {

        const double Tile = F.Num(TEXT("tile"), DefaultTile);
        int32 N[3] = {1, 1, 1};
        if (Tile > .05)
            for (int32 A = 0; A < 3; ++A) N[A] = FMath::Clamp(FMath::CeilToInt32(Size[A] / Tile - .01), 1, 24);
        const FVector Cell(Size.X / N[0], Size.Y / N[1], Size.Z / N[2]);
        for (int32 I = 0; I < N[0]; ++I)
            for (int32 J = 0; J < N[1]; ++J)
                for (int32 K = 0; K < N[2]; ++K)
                    Put(ShCube, FVector((I + .5) * Cell.X - Size.X * .5, (J + .5) * Cell.Y - Size.Y * .5, (K + .5) * Cell.Z - Size.Z * .5), FQuat::Identity, Cell);
        return true;
    }
    if (Kind == TEXT("cyl") || Kind == TEXT("cylinder") || Kind == TEXT("cone") || Kind == TEXT("ball") || Kind == TEXT("sphere"))
    {
        Put(ShMeshOf(Kind), FVector::ZeroVector, FQuat::Identity, Size);
        return true;
    }
    if (Kind == TEXT("fin"))
    {

        const double Round = FMath::Min(Size.X * .5, Size.Z * .5) * FMath::Clamp(F.Num(TEXT("round"), 1.), 0., 1.);
        const double Body = Size.Z - Round;
        Put(ShCube, FVector(0., 0., -Round * .5), FQuat::Identity, FVector(Size.X, Size.Y, Body));
        if (Round > .01) Put(ShCylinder, FVector(0., 0., Size.Z * .5 - Round), FRotator(0., 0., 90.).Quaternion(), FVector(Size.X, Round * 2., Size.Y));
        return true;
    }
    if (Kind == TEXT("arc") || Kind == TEXT("ring"))
    {

        const double Radius = FMath::Max(F.Num(TEXT("radius"), 2.), .05);
        const double From = Kind == TEXT("ring") ? 0. : F.Num(TEXT("from"), 0.), To = Kind == TEXT("ring") ? 360. : F.Num(TEXT("to"), 180.);
        double Bar[2] = {.3, .3};
        F.Vec(TEXT("bar"), Bar, 2);
        const bool bUpright = F.Text(TEXT("plane"), TEXT("xy")).Equals(TEXT("yz"), ESearchCase::IgnoreCase);
        const int32 Steps = FMath::Clamp(int32(F.Num(TEXT("steps"), FMath::CeilToDouble(FMath::Abs(To - From) / 7.5))), 1, 96);
        const double Step = (To - From) / Steps;
        const double Long = 2. * (Radius + Bar[0] * .5) * FMath::Tan(FMath::DegreesToRadians(FMath::Abs(Step) * .5));
        const FVector Base = bUpright ? At : At + FVector(0., 0., Bar[1] * .5);
        for (int32 I = 0; I < Steps; ++I)
        {
            const double A = FMath::DegreesToRadians(From + (I + .5) * Step);
            FShPrim P;
            P.Mesh = ShCube;
            if (bUpright)
            {
                const FVector X(1., 0., 0.), Y(0., -FMath::Sin(A), FMath::Cos(A));
                P.Centre = Base + Turn.RotateVector(FVector(0., Radius * FMath::Cos(A), Radius * FMath::Sin(A)));
                P.Turn = Turn * FQuat(FMatrix(X, Y, FVector::CrossProduct(X, Y), FVector::ZeroVector));
                P.Size = FVector(Bar[1], Long, Bar[0]);
            }
            else
            {
                P.Centre = Base + Turn.RotateVector(FVector(Radius * FMath::Cos(A), Radius * FMath::Sin(A), 0.));
                P.Turn = Turn * FRotator(0., FMath::RadiansToDegrees(A) + 90., 0.).Quaternion();
                P.Size = FVector(Long, Bar[0], Bar[1]);
            }
            Out.Add(P);
        }
        return true;
    }
    if (Kind == TEXT("stack"))
    {

        const int32 Steps = FMath::Clamp(int32(F.Num(TEXT("steps"), 3.)), 1, 24);
        const double Rise = F.Has(TEXT("rise")) ? FMath::Max(F.Num(TEXT("rise"), .5), .01) : Size.Z / Steps;
        double Shrink[2] = {.4, .4};
        F.Vec(TEXT("shrink"), Shrink, 2);
        const int32 Mesh = ShMeshOf(F.Text(TEXT("of"), TEXT("box")).ToLower());
        for (int32 I = 0; I < Steps; ++I)
        {
            FShPrim P;
            P.Mesh = Mesh;
            P.Centre = At + Turn.RotateVector(FVector(0., 0., (I + .5) * Rise));
            P.Turn = Turn;
            P.Size = FVector(FMath::Max(Size.X - I * Shrink[0], .02), FMath::Max(Size.Y - I * Shrink[1], .02), Rise);
            Out.Add(P);
        }
        return true;
    }
    return false;
}

// The map's hedge that is clipped to a ball: of all its hedges the one that is as deep as it is wide, and not much lower. It is in memory as long as the map shows one.
UStaticMesh* ShHedgeBall()
{
    for (TObjectIterator<UStaticMesh> It; It; ++It)
    {
        if (It->HasAnyFlags(RF_NeedLoad | RF_NeedPostLoad) || !It->GetName().Contains(TEXT("Hedge"))) continue;
        const FVector Half = It->GetBounds().BoxExtent;
        if (Half.X > 30. && Half.X < 80. && FMath::Abs(Half.X - Half.Y) < Half.X * .2 && FMath::Abs(Half.X - Half.Z) < Half.X * .3) return *It;
    }
    return nullptr;
}
}

bool UPalmMapBeachOursShapes::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPalmMapBeachOursShapes::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UPalmMapBeachOursShapes, STATGROUP_Tickables);
}

void UPalmMapBeachOursShapes::OnWorldBeginPlay(UWorld& InWorld)
{
    Super::OnWorldBeginPlay(InWorld);
    if (!PalmMap::Of(&InWorld).bOursShapes) return;
    bBegun = true;
    int32 Asked = 0;
    if (FParse::Value(FCommandLine::Get(), TEXT("-PalmOursShapes="), Asked)) CVarOursShapes->Set(Asked != 0 ? 1 : 0, ECVF_SetByConsole);
    ReadShapesFile();
    AddedHandle = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &UPalmMapBeachOursShapes::LevelAdded);
}

void UPalmMapBeachOursShapes::Deinitialize()
{
    if (AddedHandle.IsValid()) FWorldDelegates::LevelAddedToWorld.Remove(AddedHandle);
    AddedHandle.Reset();
    Super::Deinitialize();
}

void UPalmMapBeachOursShapes::LevelAdded(ULevel* Level, UWorld* World)
{
    if (!bBegun || !bOn || World != GetWorld()) return;
    bLookAgain = true;
    Calm = 0;
}

void UPalmMapBeachOursShapes::Flash(bool bNowOn) const
{
    FPalmPortHud::Flash(bNowOn ? ShHeadText(TEXT("ToastOn"), TEXT("Shapes: ours")) : ShHeadText(TEXT("ToastOff"), TEXT("Shapes: as shipped")),
        FMath::Clamp(FCString::Atof(*ShHeadText(TEXT("FlashSeconds"), TEXT("2"))), .5f, 10.f));
}

void UPalmMapBeachOursShapes::Tick(float DeltaTime)
{
    ++Ticks;
    UWorld* World = GetWorld();
    if (!World) return;

    if (APlayerController* PC = World->GetFirstPlayerController())
    {
        static FKey Key;
        static FString KeyText;
        const FString Named = ShHeadText(TEXT("Key"), TEXT("Equals"));
        if (Named != KeyText)
        {
            KeyText = Named;
            Key = FKey(FName(*Named));
            if (!Key.IsValid()) Key = EKeys::Equals;
        }
        const APalmController* Palm = Cast<APalmController>(PC);
        const double Now = FPlatformTime::Seconds();
        if (PC->WasInputKeyJustPressed(Key) && (!Palm || Palm->GetScreen() == EPalmScreen::Playing) && Now - LastKey > .15)
        {
            LastKey = Now;
            const bool bNext = CVarOursShapes.GetValueOnGameThread() == 0;
            CVarOursShapes->Set(bNext ? 1 : 0, ECVF_SetByConsole);
            Flash(bNext);
        }
    }
    const bool bWant = CVarOursShapes.GetValueOnGameThread() != 0;
    if (bWant && !bOn && Ticks >= 3)
    {
        bOn = true;
        ReadShapesFile();
        Build(TEXT("switch"));
    }
    else if (!bWant && bOn)
    {
        bOn = false;
        Clear(TEXT("switch"), true);
    }
    if (bOn && bLookAgain && ++Calm >= 45)
    {
        bLookAgain = false;
        Clear(TEXT("again"), false);
        Build(TEXT("more of the map has arrived"));
    }
    else if (bOn && bPlantsWere != (CVarOursPlants.GetValueOnGameThread() != 0))
    {
        Clear(TEXT("plants"), false);
        Build(TEXT("plants"));
    }
    if (bOn && Ticks % 10 == 0)
    {
        FollowPaint();
        PaintRoles(false);
        DayLook(false);

        if (!bLookAgain)
            for (const TWeakObjectPtr<UPrimitiveComponent>& One : Waiting)
                if (One.IsValid() && One->IsVisible())
                {
                    bLookAgain = true;
                    Calm = 0;
                    break;
                }

    }
}

void UPalmMapBeachOursShapes::Reload()
{
    ReadShapesFile();
    if (!bOn)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES reload: the ini is read (%s); the shapes are off (palm.Map.Ours.Shapes 1 builds them)"), GShFromFile ? TEXT("file") : TEXT("missing"));
        return;
    }
    Clear(TEXT("reload"), false);
    Build(TEXT("reload"));
}

void UPalmMapBeachOursShapes::Clear(const TCHAR* Why, bool bSay)
{
    int32 Back = 0, MovedBack = 0;
    for (const FHid& H : Hid)
    {
        USceneComponent* Part = H.Part.Get();
        if (!Part) continue;
        if (H.bPrimitive)
        {
            UPrimitiveComponent* Prim = CastChecked<UPrimitiveComponent>(Part);
            Prim->SetHiddenInGame(H.bWasHidden);
            Prim->SetCollisionEnabled(ECollisionEnabled::Type(H.CollisionWas));
        }
        else Part->SetVisibility(H.bWasVisible);
        ++Back;
    }
    Hid.Reset();
    Waiting.Reset();
    for (int32 I = Moved.Num() - 1; I >= 0; --I)
    {
        USceneComponent* Root = Moved[I].Root.Get();
        if (!Root) continue;
        Root->SetWorldTransform(Moved[I].Was);
        Root->SetMobility(EComponentMobility::Type(Moved[I].MobilityWas));
        ++MovedBack;
    }
    Moved.Reset();
    const int32 GroupsWas = Groups.Num();
    for (UStaticMeshComponent* Group : Groups)
        if (Group) Group->DestroyComponent();
    Groups.Reset();
    GroupNight.Reset();
    GroupDay.Reset();
    DayTwin.Reset();
    OwnMaterials.Reset();
    Borrowed.Reset();
    Follows.Reset();
    Roles.Reset();
    if (Holder)
    {
        Holder->Destroy();
        Holder = nullptr;
    }

    bAnchorsWere = bAnchorsWere || Anchors.Num() > 0;
    for (AActor* Anchor : Anchors)
        if (Anchor) Anchor->Destroy();
    Anchors.Reset();
    if (bSay && bAnchorsWere)
    {
        AskSigns(TEXT("the shapes took their anchor away"));
        bAnchorsWere = false;
    }
    if (bSay) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES off why=%s pieces_back=%d moved_back=%d groups_gone=%d instances_gone=%d (as shipped: every hidden piece is seen and solid again, no part of ours is left)"), Why, Back, MovedBack, GroupsWas, Instances);
    Instances = 0;
    PartLines = 0;
    PartsTouch = 0;
}

void UPalmMapBeachOursShapes::Build(const TCHAR* Why)
{
    UWorld* World = GetWorld();
    if (!World) return;
    const double Started = FPlatformTime::Seconds();
    ++Builds;
    bPlantsWere = CVarOursPlants.GetValueOnGameThread() != 0;
    LinesBad = 0;
    HousesBuilt = 0;
    if (!GShFromFile)
    {
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES Config/%s is missing or has no head [%s]: no house is known, nothing is hidden or added"), GShFile, GShHead);
        return;
    }
    const FString Folder = ShHeadText(TEXT("Folder"), TEXT("Buildings/"));
    const double TouchBelow = FCString::Atod(*ShHeadText(TEXT("TouchBelow"), TEXT("4")));
    const double DefaultTile = FCString::Atod(*ShHeadText(TEXT("Tile"), TEXT("0")));
    const double DefaultGlow = FCString::Atod(*ShHeadText(TEXT("Glow"), TEXT("1")));
    FShWords Words;
    Words.Wall = ShList(ShHeadText(TEXT("WallWords"), TEXT("Stucco,CladdedWall,BlockBrick,Plaster_Out")));
    Words.Trim = ShList(ShHeadText(TEXT("TrimWords"), TEXT("BuildingTrim,WindowTrim,BalconyTrim,BuildingDeco,BuildingArch,HotelSign02_Trim,Details01")));
    Words.Fabric = ShList(ShHeadText(TEXT("FabricWords"), TEXT("AwingFabric,AwningFabric,UmbrellaFabric")));
    Words.Neon = ShList(ShHeadText(TEXT("NeonWords"), TEXT("Neon")));
    Words.NotNeon = ShList(ShHeadText(TEXT("NotNeonWords"), TEXT("FairyLights,BuildingLights_On,SecurityLight")));

    TArray<FShScan> Houses;
    TArray<const FShSection*> Sections;
    for (const FString& Id : ShList(ShHeadText(TEXT("Houses"), TEXT(""))))
    {
        const FShSection* Section = GShSections.Find(FString::Printf(TEXT("House.%s"), *Id));
        if (!Section) continue;
        FShScan& Row = Houses.AddDefaulted_GetRef();
        Row.Id = Id;
        Row.bFrame = ShFrame(*Section, Row.Frame);
        Sections.Add(Section);
    }
    ShScan(World, Folder, Houses, Holder);

    FActorSpawnParameters Params;
    Params.ObjectFlags |= RF_Transient;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Holder = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
    if (!Holder) return;
    USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("OursShapesRoot"));
    Root->SetMobility(EComponentMobility::Static);
    Holder->SetRootComponent(Root);
    Root->RegisterComponent();

    UStaticMesh* Meshes[ShMeshCount] = {nullptr, nullptr, nullptr, nullptr};
    for (int32 I = 0; I < ShMeshCount; ++I) Meshes[I] = LoadObject<UStaticMesh>(nullptr, GShMeshPaths[I]);
    UMaterialInterface* Plain = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

    UMaterialInterface* Lit = LoadObject<UMaterialInterface>(nullptr, *ShHeadText(TEXT("LitMaterial"), TEXT("/Engine/EngineMaterials/Widget3DPassThrough_Masked.Widget3DPassThrough_Masked")));
    if (!White && FApp::CanEverRender())
    {
        White = UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8);
        if (White && White->GetPlatformData() && White->GetPlatformData()->Mips.Num() > 0)
        {
            White->SRGB = true;
            White->NeverStream = true;
            void* Data = White->GetPlatformData()->Mips[0].BulkData.Lock(LOCK_READ_WRITE);
            FMemory::Memset(Data, 255, 4 * 4 * 4);
            White->GetPlatformData()->Mips[0].BulkData.Unlock();
            White->UpdateResource();
        }
    }
    const FString WallSkin = ShHeadText(TEXT("WallSkin"), TEXT("mat:BuildingTrim"));

    struct FGroupKey
    {
        int32 Mesh;
        UMaterialInterface* Material;
        bool bTouch;
        bool operator==(const FGroupKey& O) const { return Mesh == O.Mesh && Material == O.Material && bTouch == O.bTouch; }
    };
    TArray<FGroupKey> Keys;
    TArray<TArray<FTransform>> Lists;
    TMap<FString, int32> OwnByKey;
    TSet<UMaterialInterface*> NoInstancing;
    TMap<UMaterialInterface*, FLinearColor> Painted;
    int32 HiddenAll = 0, MovedAll = 0;
    UStaticMesh* const Hedge = bPlantsWere ? ShHedgeBall() : nullptr;
    TArray<FTransform> Hedges;

    TMap<FString, TArray<AActor*>> OtherFolders;
    auto ActorsOfFolder = [&OtherFolders, World, this](const FString& Name) -> const TArray<AActor*>&
    {
        if (const TArray<AActor*>* Known = OtherFolders.Find(Name)) return *Known;
        TArray<AActor*>& List = OtherFolders.Add(Name);
        ShFolderScan(World, Name, List, Holder);
        return List;
    };

    for (int32 H = 0; H < Houses.Num(); ++H)
    {
        FShScan& House = Houses[H];
        const FShSection& Section = *Sections[H];
        if (House.Pieces.IsEmpty())
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house id=%s: no piece of the folder %s%s is in the world (yet): its lines wait"), *House.Id, *Folder, *House.Id);
            continue;
        }
        if (!House.bFrame)
        {
            UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house id=%s has no line Frame=x,y,z,yaw: nothing is done for it"), *House.Id);
            ++LinesBad;
            continue;
        }
        ++HousesBuilt;
        const FTransform ToHouse = House.Frame.Inverse();
        int32 Hidden = 0, MovedHere = 0, Parts = 0, InstancesHere = 0;

        for (const FShLine& Line : Section.Lines)
        {
            const FShFields F = ShFields(Line.Value);
            if (!bPlantsWere && F.Text(TEXT("with")).Equals(TEXT("plants"), ESearchCase::IgnoreCase)) continue;

            if (Line.Key.Equals(TEXT("Hide"), ESearchCase::IgnoreCase))
            {
                const TArray<FString> Names = ShList(F.Text(TEXT("names"))), MeshWords = ShList(F.Text(TEXT("mesh"))), NotWords = ShList(F.Text(TEXT("not")));
                TArray<double> B;
                const bool bBox = F.Has(TEXT("box")) && ShNumbers(F.Text(TEXT("box")), B) && B.Num() == 6;

                const FString OtherFolder = F.Text(TEXT("folder"));
                const bool bOther = !OtherFolder.IsEmpty();
                const TArray<FString> MatWords = ShList(F.Text(TEXT("mat")));
                TArray<double> WB;
                const bool bWorldBox = F.Has(TEXT("wbox")) && ShNumbers(F.Text(TEXT("wbox")), WB) && WB.Num() == 6;
                if (bOther && ((!bBox && !bWorldBox) || (Names.IsEmpty() && MeshWords.IsEmpty() && MatWords.IsEmpty())))
                {
                    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES bad line house=%s Hide=%s (a line with folder= wants a box: box=x0,y0,z0,x1,y1,z1 in the house's frame or wbox= in the world's metres, AND a word: mesh=, mat= or names=)"), *House.Id, *Line.Value);
                    ++LinesBad;
                    continue;
                }

                if (Names.IsEmpty() && MeshWords.IsEmpty() && !bBox && MatWords.IsEmpty() && !bWorldBox)
                {
                    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES bad line house=%s Hide=%s (wants names=, mesh= or box=x0,y0,z0,x1,y1,z1)"), *House.Id, *Line.Value);
                    ++LinesBad;
                    continue;
                }
                const FBox Box = bBox ? FBox(FVector(FMath::Min(B[0], B[3]), FMath::Min(B[1], B[4]), FMath::Min(B[2], B[5])) * 100., FVector(FMath::Max(B[0], B[3]), FMath::Max(B[1], B[4]), FMath::Max(B[2], B[5])) * 100.) : FBox(ForceInit);
                const FBox WorldBox = bWorldBox ? FBox(FVector(FMath::Min(WB[0], WB[3]), FMath::Min(WB[1], WB[4]), FMath::Min(WB[2], WB[5])) * 100., FVector(FMath::Max(WB[0], WB[3]), FMath::Max(WB[1], WB[4]), FMath::Max(WB[2], WB[5])) * 100.) : FBox(ForceInit);
                auto Inside = [&](const FVector& WorldPoint) { return (!bBox || Box.IsInsideOrOn(ToHouse.TransformPosition(WorldPoint))) && (!bWorldBox || WorldBox.IsInsideOrOn(WorldPoint)); };
                const int32 Before = Hid.Num();
                TInlineComponentArray<UPrimitiveComponent*> Prims;
                const bool bPieces = F.Num(TEXT("pieces"), 1.) > .5;
                const TArray<AActor*>& From = bOther ? ActorsOfFolder(OtherFolder) : House.Actors;
                int32 Waits = 0;
                for (AActor* Actor : From)
                {
                    if (!bPieces) break;
                    if (!Names.IsEmpty() && !Names.Contains(Actor->GetName()) && !Names.Contains(PalmActorMap::Label(Actor))) continue;
                    Prims.Reset();
                    Actor->GetComponents(Prims);
                    for (UPrimitiveComponent* Part : Prims)
                    {
                        const UStaticMeshComponent* Shape = Cast<UStaticMeshComponent>(Part);
                        const FString MeshName = Shape && Shape->GetStaticMesh() ? Shape->GetStaticMesh()->GetName() : FString();
                        if (!MeshWords.IsEmpty() && !ShAnyWord(MeshName, MeshWords)) continue;
                        if (!NotWords.IsEmpty() && ShAnyWord(MeshName, NotWords)) continue;

                        if (!MatWords.IsEmpty())
                        {
                            bool bAny = false;
                            for (int32 Slot = 0; Shape && Slot < Shape->GetNumMaterials() && !bAny; ++Slot) bAny = ShAnyWord(ShSourceName(Shape->GetMaterial(Slot)), MatWords);
                            if (!bAny) continue;
                        }

                        if (!Inside(Part->Bounds.Origin)) continue;
                        if (Hid.ContainsByPredicate([Part](const FHid& Known) { return Known.Part.Get() == Part; })) continue;

                        if (bOther && !Part->IsVisible())
                        {
                            Waiting.AddUnique(Part);
                            ++Waits;
                            continue;
                        }

                        FHid Row;
                        Row.Part = Part;
                        Row.bPrimitive = true;
                        Row.bWasHidden = Part->bHiddenInGame;
                        Row.CollisionWas = uint8(Part->GetCollisionEnabled());
                        Part->SetHiddenInGame(true);
                        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                        Hid.Add(Row);
                    }
                }

                const bool bLights = F.Num(TEXT("lights"), 0.) > .5, bDecals = F.Num(TEXT("decals"), 0.) > .5;
                if ((bBox || bWorldBox) && (bLights || bDecals))
                    for (AActor* Actor : From)
                    {
                        TInlineComponentArray<USceneComponent*> Scene;
                        Actor->GetComponents(Scene);
                        for (USceneComponent* Part : Scene)
                        {
                            const bool bLamp = bLights && Part->IsA<ULightComponent>(), bDecal = bDecals && Part->IsA<UDecalComponent>();
                            if ((!bLamp && !bDecal) || !Inside(Part->GetComponentLocation())) continue;
                            if (Hid.ContainsByPredicate([Part](const FHid& Known) { return Known.Part.Get() == Part; })) continue;
                            FHid Row;
                            Row.Part = Part;
                            Row.bWasVisible = Part->GetVisibleFlag();
                            Part->SetVisibility(false);
                            Hid.Add(Row);
                        }
                    }
                Hidden += Hid.Num() - Before;

                if (bOther) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house=%s folder=%s actors_there=%d taken=%d waiting=%d (hidden and without collision while the shapes are on; a piece somebody else holds out of sight waits) Hide=%s"), *House.Id, *OtherFolder, From.Num(), Hid.Num() - Before, Waits, *Line.Value);
                if (Hid.Num() == Before) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house=%s Hide=%s met no piece"), *House.Id, *Line.Value);
                continue;
            }

            if (Line.Key.Equals(TEXT("Move"), ESearchCase::IgnoreCase))
            {
                AActor* Found = nullptr;

                if (F.Has(TEXT("pick")))
                {
                    TArray<AActor*> Same;
                    for (ULevel* Level : World->GetLevels())
                    {
                        if (!Level) continue;
                        for (AActor* Actor : Level->Actors)
                            if (Actor && Actor != Holder && Actor->GetName() == F.First) Same.Add(Actor);
                    }
                    Same.Sort([](const AActor& A, const AActor& B) { return A.GetOutermost()->GetName() < B.GetOutermost()->GetName(); });
                    const int32 Pick = FMath::RoundToInt32(F.Num(TEXT("pick"), -1.));
                    if (Same.IsValidIndex(Pick) && House.Actors.Contains(Same[Pick])) Found = Same[Pick];
                }
                else

                for (AActor* Actor : House.Actors)
                {
                    if (Actor->GetName() == F.First || PalmActorMap::Label(Actor) == F.First) { Found = Actor; break; }
                }
                USceneComponent* MoveRoot = Found ? Found->GetRootComponent() : nullptr;
                if (!MoveRoot || !F.Has(TEXT("at")))
                {
                    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES bad line house=%s Move=%s (%s)"), *House.Id, *Line.Value, MoveRoot ? TEXT("wants at=x,y,z") : F.Has(TEXT("pick")) ? TEXT("no such actor: pick= counts the world's actors of that NAME from 0 in the signs' order, and the one it names must be of this house's folder") : TEXT("no such actor in the house's folder"));
                    ++LinesBad;
                    continue;
                }
                double P[3] = {0., 0., 0.};
                F.Vec(TEXT("at"), P, 3);
                const double Yaw = F.Num(TEXT("turn"), 0.), Scale = FMath::Clamp(F.Num(TEXT("scale"), 1.), .05, 20.);
                FMovedPiece Row;
                Row.Root = MoveRoot;
                Row.Was = MoveRoot->GetComponentTransform();
                Row.MobilityWas = uint8(MoveRoot->Mobility.GetValue());
                const FVector CentreWas = Found->GetComponentsBoundingBox(true).GetCenter();
                const FQuat More = House.Frame.GetRotation() * FRotator(0., Yaw, 0.).Quaternion() * House.Frame.GetRotation().Inverse();
                const FVector CentreNew = House.Frame.TransformPosition(FVector(P[0], P[1], P[2]) * 100.);
                FTransform New = Row.Was;
                New.SetRotation(More * Row.Was.GetRotation());
                New.SetScale3D(Row.Was.GetScale3D() * Scale);
                New.SetLocation(CentreNew + More.RotateVector(Row.Was.GetLocation() - CentreWas) * Scale);
                if (MoveRoot->Mobility != EComponentMobility::Movable) MoveRoot->SetMobility(EComponentMobility::Movable);
                MoveRoot->SetWorldTransform(New);
                Moved.Add(Row);
                ++MovedHere;

                if (F.Has(TEXT("pick"))) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house=%s Move=%s pick=%d level=%s from=(%.0f,%.0f,%.0f) to=(%.0f,%.0f,%.0f)"), *House.Id, *F.First, FMath::RoundToInt32(F.Num(TEXT("pick"), -1.)), *Found->GetOutermost()->GetName(), CentreWas.X, CentreWas.Y, CentreWas.Z, CentreNew.X, CentreNew.Y, CentreNew.Z);
                continue;
            }

            if (Line.Key.Equals(TEXT("Anchor"), ESearchCase::IgnoreCase))
            {
                double P[3] = {0., 0., 0.}, S[3] = {.1, 6., 1.5};
                F.Vec(TEXT("at"), P, 3);
                F.Vec(TEXT("size"), S, 3);
                const double Yaw = F.Num(TEXT("turn"), 0.);
                const FName AnchorName(*F.First);
                ULevel* Level = World->PersistentLevel;
                bool bStands = false;
                if (!F.First.IsEmpty() && Meshes[ShCube] && Level && F.Has(TEXT("at")))
                {

                    UObject* Old = StaticFindObjectFast(nullptr, Level, AnchorName);
                    if (Old && !IsValid(Old))
                    {
                        Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional | REN_DoNotDirty);
                        Old = nullptr;
                    }
                    if (!Old)
                    {
                        FActorSpawnParameters AnchorParams;
                        AnchorParams.Name = AnchorName;
                        AnchorParams.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
                        AnchorParams.ObjectFlags |= RF_Transient;
                        AnchorParams.OverrideLevel = Level;
                        AnchorParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                        if (AActor* Anchor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, AnchorParams))
                        {
                            UStaticMeshComponent* Box = NewObject<UStaticMeshComponent>(Anchor, TEXT("OursShapesAnchor"));
                            Box->SetMobility(EComponentMobility::Movable);
                            Box->SetStaticMesh(Meshes[ShCube]);
                            Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                            Box->SetGenerateOverlapEvents(false);
                            Box->SetCanEverAffectNavigation(false);
                            Box->SetCastShadow(false);
                            Box->SetHiddenInGame(true);
                            Box->bRenderInMainPass = false;
                            Box->bRenderInDepthPass = false;
                            Box->bVisibleInRayTracing = false;
                            Box->bAffectDistanceFieldLighting = false;
                            Box->bAffectDynamicIndirectLighting = false;
                            Anchor->SetRootComponent(Box);

                            Box->SetWorldTransform(FTransform(FRotator(0., Yaw - 90., 0.).Quaternion(), FVector(P[0], P[1], P[2] + S[2] * .5) * 100., FVector(S[1], S[0], S[2])) * House.Frame);
                            Box->RegisterComponent();
                            Anchors.Add(Anchor);
                            bStands = Anchor->GetName() == F.First;
                        }
                    }
                }
                if (!bStands)
                {
                    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES bad line house=%s Anchor=%s (wants a name no actor of the map has, at=x,y,z, size=out,along,up)"), *House.Id, *Line.Value);
                    ++LinesBad;
                }
                continue;
            }
            if (!Line.Key.Equals(TEXT("Part"), ESearchCase::IgnoreCase)) continue;

            double P[3] = {0., 0., 0.};
            F.Vec(TEXT("at"), P, 3);
            const FString Kind = F.First.ToLower();
            TArray<FShPrim> Prims;
            bool bMade = false;
            if (Kind == TEXT("row"))
            {

                const int32 Count = FMath::Clamp(int32(F.Num(TEXT("count"), 2.)), 1, 200);
                double Step[3] = {0., 0., 0.};
                F.Vec(TEXT("step"), Step, 3);
                const FString Of = F.Text(TEXT("of"), TEXT("box"));
                bMade = !Of.Equals(TEXT("row"), ESearchCase::IgnoreCase);
                for (int32 I = 0; I < Count && bMade; ++I)
                    bMade = ShMake(F, Of, FVector(P[0] + I * Step[0], P[1] + I * Step[1], P[2] + I * Step[2]), Prims, DefaultTile);
            }
            else bMade = ShMake(F, Kind, FVector(P[0], P[1], P[2]), Prims, DefaultTile);
            if (!bMade || Prims.IsEmpty())
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES bad line house=%s Part=%s (kinds: box, plate, cyl, cone, ball, fin, arc, ring, stack, row)"), *House.Id, *Line.Value);
                ++LinesBad;
                continue;
            }
            if (Hedge && F.Num(TEXT("hedge"), 0.) > .5)
            {
                // As wide as the ball and a tenth more, for its leaves do not close the outline; it stands where the ball touched the pot. No two show the same side.
                const FBoxSphereBounds Is = Hedge->GetBounds();
                for (const FShPrim& Prim : Prims)
                {
                    const double Fit = Prim.Size.X * 110. / FMath::Max(2. * FMath::Max(Is.BoxExtent.X, Is.BoxExtent.Y), 1.);
                    const FQuat Way = FRotator(0., 137.5 * Hedges.Num(), 0.).Quaternion();
                    const FVector Foot = Way.RotateVector(FVector(Is.Origin.X, Is.Origin.Y, Is.Origin.Z - Is.BoxExtent.Z)) * Fit;
                    Hedges.Add(FTransform(Way, Prim.Centre * 100. - FVector(0., 0., Prim.Size.Z * 50.) - Foot, FVector(Fit)) * House.Frame);
                    ++InstancesHere;
                }
                ++Parts;
                continue;
            }
            auto OwnInstance = [&](const FString& InstanceKey, UMaterialInterface* Under) -> int32
            {
                if (const int32* Known = OwnByKey.Find(InstanceKey)) return *Known;
                UMaterialInstanceDynamic* Made = Under ? UMaterialInstanceDynamic::Create(Under, this) : nullptr;
                const int32 MadeAt = Made ? OwnMaterials.Add(Made) : INDEX_NONE;
                OwnByKey.Add(InstanceKey, MadeAt);
                return MadeAt;
            };

            FString Colour = F.Text(TEXT("colour"), *F.Text(TEXT("color"), TEXT("wall")));
            const bool bGlowGiven = F.Has(TEXT("glow"));
            const double Glow = F.Num(TEXT("glow"), DefaultGlow), Shade = F.Num(TEXT("shade"), 1.);
            const bool bFlat = Colour.StartsWith(TEXT("flat:"), ESearchCase::IgnoreCase);
            if (bFlat) Colour.RightChopInline(5);
            FLinearColor Own;
            const bool bHex = ShHex(Colour, Own);
            bool bRole = Colour.StartsWith(TEXT("role:"), ESearchCase::IgnoreCase);
            FString Role = bRole ? Colour.Mid(5) : FString();
            UMaterialInterface* From = bHex || bRole ? nullptr : ShPick(House, Words, Colour);
            const bool bNeonName = Colour.StartsWith(TEXT("neon"), ESearchCase::IgnoreCase);
            bool bLit = bGlowGiven && Glow > 0.;
            if (!From && bNeonName)
            {

                bRole = true;
                Role = TEXT("Neon");
                bLit = true;
            }
            const bool bFromWall = From && ShAnyWord(ShSourceName(From), Words.Wall);
            FString Skin = F.Text(TEXT("skin"));

            const bool bGrain = Skin.StartsWith(TEXT("grain"), ESearchCase::IgnoreCase);
            if (bGrain) Skin = TEXT("wall") + Skin.Mid(5);
            double GrainV[4] = {0., 0., 0., 1.};
            F.Vec(TEXT("vc"), GrainV, 4);
            const FLinearColor GrainColour(float(FMath::Clamp(GrainV[0], 0., 1.)), float(FMath::Clamp(GrainV[1], 0., 1.)), float(FMath::Clamp(GrainV[2], 0., 1.)), float(FMath::Clamp(GrainV[3], 0., 1.)));

            if (Skin.IsEmpty())
            {
                if (bHex) Skin = bLit ? TEXT("lit") : TEXT("plain");
                else if (bRole && bLit) Skin = bNeonName || Role.Equals(TEXT("Neon"), ESearchCase::IgnoreCase) ? TEXT("neon") : TEXT("lit");
                else if (bRole && (Role.StartsWith(TEXT("Wall"), ESearchCase::IgnoreCase) || Role.Equals(TEXT("Awning"), ESearchCase::IgnoreCase))) Skin = WallSkin;
                else if (bRole) Skin = Role.Equals(TEXT("Trim"), ESearchCase::IgnoreCase) ? TEXT("trim") : TEXT("plain");
                else if (bFlat) Skin = TEXT("plain");
                else if (bFromWall) Skin = WallSkin;

                else if (bNeonName) Skin = TEXT("neon");
                else Skin = TEXT("same");
            }
            const FString SkinLow = Skin.ToLower();
            UMaterialInterface* Material = nullptr;
            if (SkinLow == TEXT("same") && From)
            {
                Material = From;
                Borrowed.AddUnique(From);
            }
            else if (bHex || bRole || From)
            {
                UMaterialInterface* Parent = nullptr;
                if (SkinLow == TEXT("plain")) Parent = Plain;
                else if (SkinLow == TEXT("lit")) Parent = Lit ? Lit : Plain;
                else
                {
                    UMaterialInterface* Under = SkinLow == TEXT("neon") && From ? From : ShPick(House, Words, Skin);
                    for (int32 Other = 0; !Under && SkinLow.StartsWith(TEXT("neon")) && Other < Houses.Num(); ++Other) Under = ShPick(Houses[Other], Words, TEXT("neon"));
                    if (!Under && !SkinLow.StartsWith(TEXT("neon"))) Under = ShPick(House, Words, TEXT("trim"));
                    Parent = !Under ? Plain : Under->IsA<UMaterialInstanceDynamic>() ? Cast<UMaterialInstance>(Under)->Parent.Get() : Under;
                }
                if (!Parent) Parent = Plain;
                const bool bPlain = Parent == Plain, bLitSkin = !bPlain && Parent == Lit, bNeonSkin = !bPlain && !bLitSkin && ShAnyWord(Parent->GetName(), Words.Neon);
                const FName Param = bLitSkin ? GShTint : bPlain || bNeonSkin ? GShColour : GShAlbedo;
                const float Level = float(Shade * (bLitSkin && bGlowGiven ? Glow : 1.));
                const double NeonLevel = bNeonSkin && bGlowGiven ? Glow : 1.;

                const bool bGrainHere = bGrain && !bPlain && !bLitSkin && !bNeonSkin && ShAnyWord(Parent->GetName(), Words.Wall);
                const FString Key = FString::Printf(TEXT("%s|%s|%s|%s|%.3f|%.3f"), *House.Id, bRole ? *(TEXT("role:") + Role) : bHex ? *Colour : *From->GetPathName(), *GetNameSafe(Parent),
                    bNeonSkin ? TEXT("neon") : TEXT("-"), Level, NeonLevel) + (bGrainHere ? FString::Printf(TEXT("|vc=%08X"), GrainColour.ToFColor(false).DWColor()) : FString());
                const bool bNew = !OwnByKey.Contains(Key);
                const int32 Index = OwnInstance(Key, Parent);
                if (Index != INDEX_NONE)
                {
                    UMaterialInstanceDynamic* Mine = OwnMaterials[Index];
                    if (bNew)
                    {
                        if (bLitSkin && White)
                        {
                            Mine->SetTextureParameterValue(GShSlate, White);
                            Mine->SetScalarParameterValue(GShOpacityFromTexture, 1.f);
                            Mine->SetVectorParameterValue(GShBack, FLinearColor(0.f, 0.f, 0.f, 0.f));
                        }
                        float Bright = 1.f;
                        if (bNeonSkin && Parent->GetScalarParameterValue(FMaterialParameterInfo(GShBright), Bright)) Mine->SetScalarParameterValue(GShBright, Bright * float(NeonLevel));

                        if ((bLitSkin || bNeonSkin) && Plain)
                        {
                            const int32 Twin = OwnInstance(Key + TEXT("|day"), Plain);
                            if (Twin != INDEX_NONE) DayTwin.Add(Index, Twin);
                        }

                        if (bHex) PutColour(Index, Param, FLinearColor(Own.R * Level, Own.G * Level, Own.B * Level, 1.f));
                        else if (bRole)
                        {
                            FRoleRow Row;
                            Row.Mine = Index;
                            Row.House = House.Id;
                            Row.Role = Role;
                            Row.Param = Param;
                            Row.bLayer2 = !bPlain && !bLitSkin && !bNeonSkin;
                            Row.Shade = Level;
                            Row.bShipped = ShShipped(House, Role, Row.Shipped);
                            Roles.Add(Row);
                        }
                        else
                        {
                            FFollow Row;
                            Row.Mine = Index;
                            Row.From = From;
                            Row.FromParam = ShAnyWord(ShSourceName(From), Words.Neon) ? GShColour : GShAlbedo;
                            Row.ToParam = Param;
                            Row.BrightParam = GShBright;
                            Row.bBright = bNeonSkin;
                            Row.Glow = float(NeonLevel);
                            Row.Shade = Level;
                            Follows.Add(Row);
                        }
                    }
                    Material = Mine;
                    if (bLitSkin) NoInstancing.Add(Mine);

                    if (bGrainHere)
                    {
                        Painted.Add(Mine, GrainColour);
                        NoInstancing.Add(Mine);
                    }
                }
            }
            if (!Material)
            {
                UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house=%s Part=%s: the house has no material for colour=%s: the part is left out"), *House.Id, *Line.Value, *Colour);
                ++LinesBad;
                continue;
            }

            double Lowest = TNumericLimits<double>::Max();
            for (const FShPrim& Prim : Prims)
                Lowest = FMath::Min(Lowest, Prim.Centre.Z - .5 * (FMath::Abs(Prim.Turn.GetAxisX().Z) * Prim.Size.X + FMath::Abs(Prim.Turn.GetAxisY().Z) * Prim.Size.Y + FMath::Abs(Prim.Turn.GetAxisZ().Z) * Prim.Size.Z));
            const FString Touch = F.Text(TEXT("touch"), TEXT("auto")).ToLower();
            const bool bTouch = Touch == TEXT("1") || (Touch != TEXT("0") && Lowest < TouchBelow);
            for (const FShPrim& Prim : Prims)
            {
                if (!Meshes[Prim.Mesh]) continue;
                const FGroupKey Key{Prim.Mesh, Material, bTouch};
                int32 Group = Keys.IndexOfByKey(Key);
                if (Group == INDEX_NONE)
                {
                    Group = Keys.Add(Key);
                    Lists.AddDefaulted();
                }
                Lists[Group].Add(FTransform(Prim.Turn, Prim.Centre * 100., Prim.Size) * House.Frame);
                ++InstancesHere;
            }
            ++Parts;
            PartsTouch += bTouch ? 1 : 0;
        }
        PartLines += Parts;
        Instances += InstancesHere;
        HiddenAll += Hidden;
        MovedAll += MovedHere;
        UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES house id=%s pieces=%d actors=%d hidden=%d moved=%d parts=%d instances=%d wall=%s trim=%s awning=%s neon=%s"),
            *House.Id, House.Pieces.Num(), House.Actors.Num(), Hidden, MovedHere, Parts, InstancesHere,
            *ShSourceName(ShPick(House, Words, TEXT("wall"))), *ShSourceName(ShPick(House, Words, TEXT("trim"))),
            *ShSourceName(ShPick(House, Words, TEXT("awning"))), *ShSourceName(ShPick(House, Words, TEXT("neon"))));
    }

    for (int32 G = 0; G < Keys.Num(); ++G)
    {

        const FLinearColor* Paint = Painted.Find(Keys[G].Material);
        const bool bSingle = NoInstancing.Contains(Keys[G].Material);
        const int32 Count = bSingle ? Lists[G].Num() : 1;
        for (int32 N = 0; N < Count; ++N)
        {
            UInstancedStaticMeshComponent* Many = bSingle ? nullptr : NewObject<UInstancedStaticMeshComponent>(Holder);
            UStaticMeshComponent* Group = bSingle ? NewObject<UStaticMeshComponent>(Holder) : Many;
            Group->SetMobility(EComponentMobility::Static);
            Group->SetStaticMesh(Meshes[Keys[G].Mesh]);

            if (Paint) FMeshVertexPainter::PaintVerticesSingleColor(Group, *Paint, false);

            Group->SetMaterial(0, Keys[G].Material);
            Group->SetCanEverAffectNavigation(false);
            Group->SetCastShadow(true);
            if (Keys[G].bTouch)
            {
                Group->SetCollisionProfileName(TEXT("BlockAll"));
                Group->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
            }
            else Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Group->SetGenerateOverlapEvents(false);
            if (bSingle) Group->SetRelativeTransform(Lists[G][N]);
            Group->AttachToComponent(Holder->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
            if (Many)
                for (const FTransform& At : Lists[G]) Many->AddInstance(At, true);
            Group->RegisterComponent();
            Groups.Add(Group);

            UMaterialInterface* Night = Keys[G].Material;
            GroupNight.Add(Night);
            const int32 Own = OwnMaterials.IndexOfByPredicate([Night](const TObjectPtr<UMaterialInstanceDynamic>& One) { return One.Get() == Night; });
            const int32* Twin = Own != INDEX_NONE ? DayTwin.Find(Own) : nullptr;
            GroupDay.Add(Twin ? *Twin : INDEX_NONE);

        }
    }

    // One by one: the map never draws this hedge many at a time, and its material need not know how.
    for (const FTransform& At : Hedges)
    {
        UStaticMeshComponent* One = NewObject<UStaticMeshComponent>(Holder);
        One->SetMobility(EComponentMobility::Static);
        One->SetStaticMesh(Hedge);
        One->SetCanEverAffectNavigation(false);
        One->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        One->SetGenerateOverlapEvents(false);
        One->SetRelativeTransform(At);
        One->AttachToComponent(Holder->GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
        One->RegisterComponent();
        Groups.Add(One);
        GroupNight.Add(nullptr);
        GroupDay.Add(INDEX_NONE);
    }
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_PLANTS on=%d hedge=%d balls=%d"), bPlantsWere ? 1 : 0, Hedge ? 1 : 0, Hedges.Num());
    FollowPaint();
    PaintRoles(true);
    DayLook(true);

    if (Anchors.Num() > 0 || bAnchorsWere) AskSigns(TEXT("the shapes put an anchor of ours"));
    bAnchorsWere = false;
    LastBuildMs = (FPlatformTime::Seconds() - Started) * 1000.;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES built build=%d why=%s houses=%d of %d part_lines=%d instances=%d groups=%d parts_with_collision=%d pieces_hidden=%d pieces_moved=%d own_materials=%d borrowed_materials=%d following=%d anchors=%d bad_lines=%d ms=%.1f (the engine's basic shapes as instances, in memory; no light is made, nothing is saved)"),
        Builds, Why, HousesBuilt, Houses.Num(), PartLines, Instances, Groups.Num(), PartsTouch, HiddenAll, MovedAll, OwnMaterials.Num(), Borrowed.Num(), Follows.Num(), Anchors.Num(), LinesBad, LastBuildMs);
}

void UPalmMapBeachOursShapes::AskSigns(const TCHAR* Why)
{
#if PALM_OURS_SHAPES_WITH_SIGNS
    if (UWorld* World = GetWorld())
        if (UPalmMapBeachOursSigns* Signs = World->GetSubsystem<UPalmMapBeachOursSigns>())
            if (Signs->Begun()) Signs->AskRebuild(false, Why);
#endif
}

void UPalmMapBeachOursShapes::FollowPaint()
{
    for (const FFollow& Row : Follows)
    {
        UMaterialInterface* From = Row.From.Get();
        UMaterialInstanceDynamic* Mine = OwnMaterials.IsValidIndex(Row.Mine) ? OwnMaterials[Row.Mine].Get() : nullptr;
        if (!From || !Mine) continue;
        FLinearColor Value;
        if (From->GetVectorParameterValue(FMaterialParameterInfo(Row.FromParam), Value)) PutColour(Row.Mine, Row.ToParam, Value * Row.Shade);
        float Bright = 1.f;
        if (Row.bBright && From->GetScalarParameterValue(FMaterialParameterInfo(Row.BrightParam), Bright)) Mine->SetScalarParameterValue(Row.BrightParam, Bright * Row.Glow);
    }
}

void UPalmMapBeachOursShapes::PutColour(int32 Index, FName Param, const FLinearColor& Value)
{
    UMaterialInstanceDynamic* Mine = OwnMaterials.IsValidIndex(Index) ? OwnMaterials[Index].Get() : nullptr;
    if (!Mine) return;
    Mine->SetVectorParameterValue(Param, Value);
    const int32* Twin = DayTwin.Find(Index);
    UMaterialInstanceDynamic* Day = Twin && OwnMaterials.IsValidIndex(*Twin) ? OwnMaterials[*Twin].Get() : nullptr;
    if (!Day) return;
    const float Top = FMath::Max3(Value.R, Value.G, Value.B);
    const float Pale = FMath::Clamp(FCString::Atof(*ShHeadText(TEXT("DayPale"), TEXT("0.5"))), 0.f, 1.f), Level = FMath::Clamp(FCString::Atof(*ShHeadText(TEXT("DayLevel"), TEXT("0.85"))), 0.f, 1.f);
    FLinearColor Glass(FMath::Clamp(Value.R, 0.f, 1.f), FMath::Clamp(Value.G, 0.f, 1.f), FMath::Clamp(Value.B, 0.f, 1.f), 1.f);
    if (Top >= .02f) Glass = FLinearColor(FMath::Lerp(Value.R / Top, 1.f, Pale) * Level, FMath::Lerp(Value.G / Top, 1.f, Pale) * Level, FMath::Lerp(Value.B / Top, 1.f, Pale) * Level, 1.f);
    Day->SetVectorParameterValue(GShColour, Glass);
}

void UPalmMapBeachOursShapes::DayLook(bool bForce)
{
    const bool bNow = UPalmMapStage::DayRaised(this) && FCString::Atof(*ShHeadText(TEXT("DayTwin"), TEXT("1"))) > .5f;
    if (!bForce && bNow == bDay) return;
    bDay = bNow;
    for (int32 G = 0; G < Groups.Num() && G < GroupDay.Num() && G < GroupNight.Num(); ++G)
    {
        UStaticMeshComponent* Group = Groups[G].Get();
        if (!Group || GroupDay[G] == INDEX_NONE) continue;
        UMaterialInterface* Want = bDay && OwnMaterials.IsValidIndex(GroupDay[G]) ? static_cast<UMaterialInterface*>(OwnMaterials[GroupDay[G]].Get()) : GroupNight[G].Get();
        if (Want && Group->GetMaterial(0) != Want) Group->SetMaterial(0, Want);
    }
}

void UPalmMapBeachOursShapes::PaintRoles(bool bForce)
{
    if (Roles.IsEmpty()) return;
    FString Set;
#if PALM_OURS_SHAPES_WITH_PAINT
    const FString Line = UPalmMapBeachOursPaint::Status(this);
    if (Line.StartsWith(TEXT("set=")))
    {
        Set = Line.Mid(4);
        int32 Space = INDEX_NONE;
        if (Set.FindChar(TEXT(' '), Space)) Set.LeftInline(Space);
    }
#endif

    const bool bAsShipped = Set == TEXT("0");
    if (Set.IsEmpty() || Set == TEXT("0") || !GShPaint.Contains(Set))
    {
        const FShSection* Head = GShPaint.Find(TEXT("PalmBeachOursPaint"));
        const FString* Default = Head ? Head->Last(TEXT("Default")) : nullptr;
        Set = Default ? *Default : FString(TEXT("A"));
    }
    const FString SetKey = bAsShipped ? FString(TEXT("0")) : Set;
    if (!bForce && SetKey == PaintSet) return;
    PaintSet = SetKey;
    const FShSection* Head = GShPaint.Find(TEXT("PalmBeachOursPaint"));
    const FString* GainText = Head ? Head->Last(TEXT("Layer2Gain")) : nullptr;
    const float Gain = GainText ? FCString::Atof(**GainText) : 1.08f;
    for (const FRoleRow& Row : Roles)
    {
        UMaterialInstanceDynamic* Mine = OwnMaterials.IsValidIndex(Row.Mine) ? OwnMaterials[Row.Mine].Get() : nullptr;
        FLinearColor Value;
        if (!Mine) continue;
        if (bAsShipped && Row.bShipped) Value = Row.Shipped;
        else if (!ShRoleColour(Set, Row.House, Row.Role, Value)) continue;
        Value = Value * Row.Shade;
        Value.A = 1.f;
        PutColour(Row.Mine, Row.Param, Value);
        if (Row.bLayer2) Mine->SetVectorParameterValue(GShLayer2, FLinearColor(FMath::Min(1.f, Value.R * Gain), FMath::Min(1.f, Value.G * Gain), FMath::Min(1.f, Value.B * Gain), 1.f));
    }
}

void UPalmMapBeachOursShapes::Census(const FString& HouseId, const FString& Word)
{
    UWorld* World = GetWorld();
    if (!World) return;
    ReadShapesFile();
    TArray<FShScan> Houses;
    FShScan& House = Houses.AddDefaulted_GetRef();
    House.Id = HouseId;
    if (const FShSection* Section = GShSections.Find(FString::Printf(TEXT("House.%s"), *HouseId))) House.bFrame = ShFrame(*Section, House.Frame);
    ShScan(World, ShHeadText(TEXT("Folder"), TEXT("Buildings/")), Houses, Holder);
    const FTransform ToHouse = House.Frame.Inverse();
    FString Out = TEXT("actor\tlabel\tmesh\tcx\tcy\tcz\thx\thy\thz\tyaw\thidden\tcollision\tlevel\tmaterials\n");
    int32 Lines = 0;
    FBox All(ForceInit);
    for (const UStaticMeshComponent* Part : House.Pieces)
    {
        const FString MeshName = Part->GetStaticMesh()->GetName();
        FString Materials;
        const int32 Count = Part->GetNumMaterials();
        for (int32 Slot = 0; Slot < Count && Slot < 6; ++Slot)
            Materials += (Slot ? TEXT(",") : TEXT("")) + ShSourceName(Part->GetMaterial(Slot));
        if (!Word.IsEmpty() && !MeshName.Contains(Word) && !Materials.Contains(Word) && !Part->GetOwner()->GetName().Contains(Word)) continue;
        const FBoxSphereBounds B = static_cast<const USceneComponent*>(Part)->CalcBounds(Part->GetComponentTransform() * ToHouse);
        All += B.GetBox();
        FString Label;
#if WITH_EDITOR
        Label = Part->GetOwner()->GetActorLabel(false);
#endif
        Out += FString::Printf(TEXT("%s\t%s\t%s\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\t%.0f\t%d\t%d\t%s\t%s\n"), *Part->GetOwner()->GetName(), *Label, *MeshName,
            B.Origin.X / 100., B.Origin.Y / 100., B.Origin.Z / 100., B.BoxExtent.X / 100., B.BoxExtent.Y / 100., B.BoxExtent.Z / 100.,
            (ToHouse.GetRotation() * Part->GetComponentQuat()).Rotator().Yaw, Part->bHiddenInGame || Part->GetOwner()->IsHidden() ? 1 : 0, int32(Part->GetCollisionEnabled()),
            Part->GetComponentLevel() && Part->GetComponentLevel()->GetOuter() ? *Part->GetComponentLevel()->GetOuter()->GetName() : TEXT("-"), *Materials);
        ++Lines;
    }

    for (AActor* Actor : House.Actors)
    {
        TInlineComponentArray<ULightComponent*> Lights;
        Actor->GetComponents(Lights);
        for (const ULightComponent* Light : Lights)
        {
            const FVector At = ToHouse.TransformPosition(Light->GetComponentLocation());
            Out += FString::Printf(TEXT("%s\t-\tLIGHT:%s\t%.2f\t%.2f\t%.2f\t0\t0\t0\t0\t%d\t0\t-\t%s\n"), *Actor->GetName(), *Light->GetClass()->GetName(), At.X / 100., At.Y / 100., At.Z / 100.,
                Light->GetVisibleFlag() ? 0 : 1, *Light->GetLightColor().ToFColor(true).ToHex());
        }
    }
    TArray<TPair<FString, int32>> Uses;
    for (const TPair<UMaterialInterface*, int32>& Pair : House.Uses) Uses.Add({ShSourceName(Pair.Key), Pair.Value});
    Uses.Sort([](const TPair<FString, int32>& A, const TPair<FString, int32>& B) { return A.Value > B.Value; });
    Out += TEXT("\n# materials in effect (places)\n");
    for (const TPair<FString, int32>& Pair : Uses) Out += FString::Printf(TEXT("# %d\t%s\n"), Pair.Value, *Pair.Key);
    const FString Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PalmOursShapes"), FString::Printf(TEXT("census-%s%s%s.tsv"), *HouseId, Word.IsEmpty() ? TEXT("") : TEXT("-"), *Word));
    const bool bSaved = FFileHelper::SaveStringToFile(Out, *Path);
    const FVector Lo = All.IsValid ? All.Min / 100. : FVector::ZeroVector, Hi = All.IsValid ? All.Max / 100. : FVector::ZeroVector;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES census house=%s frame=%s pieces=%d of %d actors=%d materials=%d box_m=%.1f,%.1f,%.1f..%.1f,%.1f,%.1f file=%s saved=%d"),
        *HouseId, House.bFrame ? TEXT("ini") : TEXT("none(world metres)"), Lines, House.Pieces.Num(), House.Actors.Num(), House.Uses.Num(), Lo.X, Lo.Y, Lo.Z, Hi.X, Hi.Y, Hi.Z, *Path, bSaved ? 1 : 0);
}

FString UPalmMapBeachOursShapes::StatusLine() const
{
    if (!bBegun) return TEXT("shapes off for this map");
    return FString::Printf(TEXT("on=%d cvar=%d builds=%d houses=%d part_lines=%d instances=%d groups=%d parts_with_collision=%d pieces_hidden=%d pieces_moved=%d own_materials=%d following=%d bad_lines=%d last_build_ms=%.1f ini=%s ticks=%d"),
        bOn ? 1 : 0, CVarOursShapes.GetValueOnGameThread(), Builds, HousesBuilt, PartLines, Instances, Groups.Num(), PartsTouch, Hid.Num(), Moved.Num(), OwnMaterials.Num(), Follows.Num(), LinesBad, LastBuildMs,
        GShFromFile ? TEXT("file") : TEXT("missing"), Ticks);
}

namespace
{
UPalmMapBeachOursShapes* ShapesOf(UWorld* World, const TCHAR* What)
{
    UPalmMapBeachOursShapes* Shapes = World ? World->GetSubsystem<UPalmMapBeachOursShapes>() : nullptr;
    if (Shapes && Shapes->Begun()) return Shapes;
    UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES %s: this map has no shapes of ours: nothing done"), What);
    return nullptr;
}

FAutoConsoleCommandWithWorldAndArgs CmdShapesReload(TEXT("palm.Map.Ours.Shapes.Reload"),
    TEXT("palm.Map.Ours.Shapes.Reload: reads Config/DefaultPalmBeachOursShapes.ini again and builds the houses' shapes anew (a part is moved, a piece hidden without a build)."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursShapes* Shapes = ShapesOf(World, TEXT("reload"))) Shapes->Reload();
    }));

FAutoConsoleCommandWithWorldAndArgs CmdShapesCensus(TEXT("palm.Map.Ours.Shapes.Census"),
    TEXT("palm.Map.Ours.Shapes.Census <house> [word]: one line a piece of that house (the map's folder Buildings/<house>) into Saved/PalmOursShapes/census-<house>.tsv: the actor's name, its mesh, the middle and half size of its box in the house's own frame (metres), its materials; with a word: only pieces whose mesh, material or actor name holds it."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        UPalmMapBeachOursShapes* Shapes = ShapesOf(World, TEXT("census"));
        if (Shapes && Args.Num() > 0) Shapes->Census(Args[0], Args.Num() > 1 ? Args[1] : FString());
    }));

FAutoConsoleCommandWithWorldAndArgs CmdShapesStatus(TEXT("palm.Map.Ours.Shapes.Status"), TEXT("palm.Map.Ours.Shapes.Status: one line of the shapes' state."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (UPalmMapBeachOursShapes* Shapes = ShapesOf(World, TEXT("status"))) UE_LOG(LogTemp, Display, TEXT("PALM_OURS_SHAPES status %s"), *Shapes->StatusLine());
    }));
}
