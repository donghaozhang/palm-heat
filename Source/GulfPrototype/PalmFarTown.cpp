#include "PalmFarTown.h"

#include "PalmCityState.h"
#include "PalmMap.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
TAutoConsoleVariable<int32> CVarTown(TEXT("palm.FarTown"), 1,
    TEXT("1 = more houses stand behind the walls where the map ends, and after dark some windows are lit in the houses behind the streets. 0 = neither, as the map has it."));
TAutoConsoleVariable<int32> CVarTownWindows(TEXT("palm.FarTown.Windows"), 1, TEXT("1 = those windows are lit after dark. 0 = the added houses only."));
TAutoConsoleVariable<float> CVarTownBright(TEXT("palm.FarTown.Bright"), 1.f, TEXT("How bright the lit windows are, times this."));

struct FAddedRow { const TCHAR* Mesh; double X, Y, Z; float Yaw, Size; };
struct FPaneRow { const TCHAR* Mesh; float X, Y, Z, Yaw, Wide, High; int32 Kind; };
const TCHAR* const RoomPaths[] = {
#define PALM_FAR_ROOM(Path) TEXT(Path),
#include "PalmMapBeach_Far.inl"
    nullptr};
const FAddedRow Added[] = {
#define PALM_FAR_HOUSE(Mesh, X, Y, Z, Yaw, Size) {TEXT(Mesh), X, Y, Z, Yaw, Size},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0., 0., 0., 0.f, 1.f}};
const FPaneRow Panes[] = {
#define PALM_FAR_WINDOW(Mesh, X, Y, Z, Yaw, Wide, High, Kind) {TEXT(Mesh), X, Y, Z, Yaw, Wide, High, Kind},
#include "PalmMapBeach_Far.inl"
    {nullptr, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0}};
constexpr int32 AddedCount = UE_ARRAY_COUNT(Added) - 1, PaneCount = UE_ARRAY_COUNT(Panes) - 1;

// What is behind a lit window. Room: which of the paint's four, or -1 for a drawn curtain with a lamp behind it, in that colour. Turn: how the room is turned.
// Bright: of the window as a whole, about what a lit one near by has. Dusk: how dark it is when these are switched on. Till: the hour they go out, counted on after
// midnight. Share: how often one is taken.
struct FLitRow { int32 Room, Turn; FLinearColor Colour; float Bright, Dusk, Till; int32 Share; };
const FLitRow LitRows[] = {
    {0, 0, {0.f, 0.f, 0.f}, .65f, .08f, 25.6f, 5},
    {1, 1, {0.f, 0.f, 0.f}, .55f, .17f, 24.6f, 5},
    {2, 2, {0.f, 0.f, 0.f}, .50f, .11f, 48.f, 4},
    {3, 3, {0.f, 0.f, 0.f}, .50f, .30f, 48.f, 4},
    {1, 2, {0.f, 0.f, 0.f}, .32f, .45f, 26.5f, 3},
    {-1, 0, {1.f, .58f, .24f}, .9f, .21f, 48.f, 4},
    {-1, 0, {1.f, .34f, .40f}, .7f, .40f, 25.2f, 1},
    {-1, 0, {.40f, .62f, 1.f}, .75f, .35f, 27.f, 2}};
constexpr int32 LitCount = UE_ARRAY_COUNT(LitRows), RoofLamps = LitCount;
const FLinearColor Plain(1.f, .70f, .42f);      // for a room without the paint that has rooms
const FName RoomNames[] = {TEXT("Interior TexCube"), TEXT("Param"), TEXT("Param_1"), TEXT("Param_2")};
constexpr float RoomGain[] = {.9f, 5.1f, 17.f, 2.6f};       // the pictures of the rooms were taken in very different light: the first is twenty times as bright as the third

// A window near by has bars; then it is plain; then it also stands further off the wall, which is drawn coarser out there and would swallow it. Each is taken over
// by the next where the bars, and then the step away from the wall, are about a dot of the picture. Off, Till: centimetres off the wall, and up to where.
struct FTier { double Off; float Till; };
constexpr FTier Tiers[] = {{2.5, 7000.f}, {6., 26000.f}, {30., 300000.f}};
constexpr int32 TierCount = UE_ARRAY_COUNT(Tiers);
constexpr double GroundFloor = 330., HighHouse = 4000.;
constexpr float RoofDusk = .3f;
constexpr float ComesOn = 20.f, Least = .3f;    // hundreds of windows of a kind come on together: in so many seconds, and from about as bright as the painted ones are at dusk
const FName Brightness(TEXT("Brightness")), GlowName(TEXT("Glow"));

/** From 0 to 1, the same in every game. */
float Roll(uint32 Seed, uint32 Salt)
{
    return ((HashCombine(Seed, Salt * 7919u + 13u) * 2654435761u) >> 8) / float(1 << 24);
}

// A piece of a lit window, one centimetre square as a whole, that looks along +X. Whoever stands before it has -Y on his right. The paint of the rooms needs to know
// which way its picture runs, and a shape made by hand is told that by its first edge: so both halves begin with an edge to the right. The upper half then looks
// backwards, and is right from behind: that is why these are made for both sides.
void Pane(FPalmTiny& Shape, double Left, double Right, double Low, double High, double Out, const FVector2f& Cell)
{
    const auto At = [&](double U, double V) { return FVector(Out, .5 - U, V - .5); };
    const auto Uv = [&](double U, double V) { return Cell + FVector2f(float(FMath::Clamp(U, .003, .997)), float(FMath::Clamp(1. - V, .003, .997))); };
    Shape.Tri(At(Left, Low), At(Right, Low), At(Right, High), 0);
    FPalmTiny::FTri& Lower = Shape.Tris.Last();
    Lower.Uv[0] = Uv(Left, Low); Lower.Uv[1] = Uv(Right, Low); Lower.Uv[2] = Uv(Right, High);
    Shape.Tri(At(Left, High), At(Right, High), At(Left, Low), 0);
    FPalmTiny::FTri& Upper = Shape.Tris.Last();
    Upper.Uv[0] = Uv(Left, High); Upper.Uv[1] = Uv(Right, High); Upper.Uv[2] = Uv(Left, Low);
}
}

void UPalmFarTown::Deinitialize()
{
    Holder = nullptr;
    Clear();
    Super::Deinitialize();
}

void UPalmFarTown::Clear()
{
    if (IsValid(Holder)) Holder->Destroy();
    Holder = nullptr;
    Room = nullptr;
    Meshes.Reset();
    Glows.Reset();
    Kinds.Reset();
    Houses.Reset();
    Lit.Reset();
    Blocks.Reset();
    Lamps.Reset();
    Levels.Reset();
    Stage = EStage::Waits;
    Middle = FVector::ZeroVector;
    Began = Dark = Hour = -1.;
    Seconds = FollowAt = 0.;
    LevelNow = Next = Found = Windows = 0;
    bTold = false;
}

void UPalmFarTown::Plan()
{
    for (int32 I = 0; I < PaneCount; ++I)
    {
        const FName Name(Panes[I].Mesh);
        if (Kinds.Num() == 0 || Kinds.Last().Mesh != Name) Kinds.Add({Name, I, 0});
        ++Kinds.Last().Count;
    }
    for (const TCHAR* const Path : RoomPaths)
        if (Path && !Room) Room = LoadObject<UMaterialInterface>(nullptr, Path);
    Bright = FMath::Clamp(CVarTownBright.GetValueOnGameThread(), 0.f, 20.f);
    bWindows = CVarTownWindows.GetValueOnGameThread() != 0;
}

bool UPalmFarTown::Look()
{
    const TArray<ULevel*>& All = GetWorld()->GetLevels();
    TInlineComponentArray<UStaticMeshComponent*> Parts;
    for (int32 Left = 2500; Left > 0 && LevelNow < All.Num(); --Left)
    {
        const ULevel* const Level = All[LevelNow];
        if (!Level || Next >= Level->Actors.Num()) { ++LevelNow; Next = 0; continue; }
        const AActor* const Actor = Level->Actors[Next++];
        if (!IsValid(Actor) || Actor->IsHidden()) continue;
        Parts.Reset();
        Actor->GetComponents(Parts);
        for (UStaticMeshComponent* const Part : Parts)
        {
            const UStaticMesh* const Mesh = Part ? Part->GetStaticMesh() : nullptr;
            const int32 Kind = Mesh ? Kinds.IndexOfByPredicate([Name = Mesh->GetFName()](const FKind& K) { return K.Mesh == Name; }) : INDEX_NONE;
            if (Kind == INDEX_NONE || !Part->IsVisible() || Part->IsA<UInstancedStaticMeshComponent>()) continue;
            Kinds[Kind].There.Add(Part);
            Houses.Add({Part->GetComponentTransform(), Kind, false});
            Middle += Part->GetComponentLocation();
        }
    }
    if (LevelNow < All.Num()) return false;
    Next = 0;
    Found = Houses.Num();
    Middle /= FMath::Max(1, Found);
    for (int32 I = 0; I < AddedCount; ++I)
    {
        const FAddedRow& Row = Added[I];
        const int32 Kind = Kinds.IndexOfByPredicate([Name = FName(Row.Mesh)](const FKind& K) { return K.Mesh == Name; });
        if (Kind != INDEX_NONE && Kinds[Kind].There.Num()) Houses.Add({FTransform(FRotator(0., Row.Yaw, 0.), FVector(Row.X, Row.Y, Row.Z), FVector(Row.Size)), Kind, true});
    }
    return true;
}

bool UPalmFarTown::Raise()
{
    if (Next >= Kinds.Num()) { Next = 0; return true; }
    const int32 Now = Next++;
    const TArray<TWeakObjectPtr<UStaticMeshComponent>>& There = Kinds[Now].There;
    // They wear the paints of three of those that are there. These get theirs a moment later, or another by night: ours follow.
    constexpr int32 Most = 3;
    const int32 Paints = FMath::Min(Most, There.Num());
    TArray<FTransform> At[Most];
    int32 Count = 0;
    for (const FHouse& House : Houses)
        if (House.bAdded && House.Kind == Now) At[Count++ % Paints].Add(House.At);
    for (int32 I = 0; I < Paints; ++I)
    {
        UStaticMeshComponent* const Like = There[I * There.Num() / Paints].Get();
        UInstancedStaticMeshComponent* const Many = Like && At[I].Num() ? PalmTinyMany(Holder, Like->GetStaticMesh(), false, false) : nullptr;
        if (!Many) continue;
        for (int32 Slot = 0; Slot < Like->GetNumMaterials(); ++Slot) Many->SetMaterial(Slot, Like->GetMaterial(Slot));
        Many->AddInstances(At[I], false, true);
        Many->RegisterComponent();
        Blocks.Add({Many, Like});
    }
    return false;
}

bool UPalmFarTown::Choose()
{
    if (Lit.Num() == 0) Lit.SetNum(LitCount + 1);
    int32 Sum = 0;
    for (const FLitRow& Row : LitRows) Sum += Row.Share;
    for (int32 Left = 12; Left > 0; --Left)
    {
        if (Next >= Houses.Num()) { Next = 0; return true; }
        const FHouse& House = Houses[Next++];
        const FKind& Kind = Kinds[House.Kind];
        const FVector Where = House.At.GetLocation(), Inwards = (Middle - Where).GetSafeNormal2D(), Size = House.At.GetScale3D().GetAbs();
        const uint32 Seed = HashCombine(GetTypeHash(FMath::RoundToInt32(Where.X / 100.)), GetTypeHash(FMath::RoundToInt32(Where.Y / 100.)));
        // In some houses nearly all are asleep, in others somebody is up on every floor.
        const float Share = FMath::Lerp(.16f, .44f, Roll(Seed, 1));
        for (int32 I = Kind.First; I < Kind.First + Kind.Count; ++I)
        {
            const FPaneRow& Row = Panes[I];
            const bool bGround = Row.Z < GroundFloor;
            if (bGround && !House.bAdded) continue;         // there the streets have shops of their own before the walls
            const float Odds = Share * (Row.Kind == 1 ? .4f : Row.Kind == 3 ? .6f : bGround ? 1.5f : 1.f);
            if (Roll(Seed, I * 2 + 2) >= Odds) continue;
            const FVector Looks = FRotator(0., Row.Yaw, 0.).Vector(), Out = House.At.TransformVector(Looks).GetSafeNormal2D();
            if (House.bAdded && (Out | Inwards) < -.2) continue;        // that side nobody ever sees
            int32 Draw = FMath::Min(int32(Roll(Seed, I * 2 + 3) * Sum), Sum - 1), Which = 0;
            while (Draw >= LitRows[Which].Share) Draw -= LitRows[Which++].Share;
            const double Wide = Row.Wide * (FMath::Abs(Looks.X) > .7 ? Size.Y : Size.X);
            Lit[Which].Emplace(FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).ToQuat(), House.At.TransformPosition(FVector(Row.X, Row.Y, Row.Z)), FVector(1., Wide, Row.High * Size.Z));
            ++Windows;
        }
        const UStaticMeshComponent* const Like = Kind.There[0].Get();
        const FBox Box = Like && Like->GetStaticMesh() ? Like->GetStaticMesh()->GetBoundingBox() : FBox(FVector::ZeroVector, FVector::ZeroVector);
        if (Box.Max.Z * Size.Z > HighHouse) Lit[RoofLamps].Emplace(FQuat::Identity, House.At.TransformPosition(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z + 90.)));
    }
    return false;
}

UMaterialInstanceDynamic* UPalmFarTown::Glow(int32 Which)
{
    if (Glows.Num() == 0) Glows.SetNum(LitCount + 1);
    TObjectPtr<UMaterialInstanceDynamic>& Made = Glows[Which];
    if (Made) return Made;
    if (Which == RoofLamps) return Made = PalmTinyLight(this, FLinearColor(1.f, .05f, .03f) * 12.f);
    const FLitRow& Row = LitRows[Which];
    if (Row.Room < 0 || !Room) return Made = PalmTinyLight(this, (Row.Room < 0 ? Row.Colour : Plain) * (Row.Bright * Bright));
    Made = UMaterialInstanceDynamic::Create(Room, this);
    if (!Made) return nullptr;
    // The paint takes one of its four rooms by where the part stands. All windows of a kind are one part, so each kind is given its own room.
    UTexture* Picture = nullptr;
    if (Room->GetTextureParameterValue(RoomNames[Row.Room], Picture) && Picture)
        for (const FName& Name : RoomNames) Made->SetTextureParameterValue(Name, Picture);
    Made->SetScalarParameterValue(Brightness, Row.Bright * RoomGain[Row.Room] * Bright);
    return Made;
}

void UPalmFarTown::Shine(int32 Which)
{
    UMaterialInstanceDynamic* const Paint = Glows.IsValidIndex(Which) ? Glows[Which].Get() : nullptr;
    if (!Paint || Which == RoofLamps) return;
    const FLitRow& Row = LitRows[Which];
    const float Value = Row.Bright * Bright * FMath::Lerp(Least, 1.f, Levels[Which]);
    if (Row.Room >= 0 && Room) Paint->SetScalarParameterValue(Brightness, Value * RoomGain[Row.Room]);
    else Paint->SetVectorParameterValue(GlowName, (Row.Room < 0 ? Row.Colour : Plain) * Value);
}

bool UPalmFarTown::Light()
{
    // Every kind of light in each of the tiers, and the lamps on the high roofs.
    if (Next > LitCount * TierCount) { Next = 0; return true; }
    const int32 Which = Next / TierCount, Tier = Next % TierCount;
    const bool bRoof = Which == RoofLamps;
    ++Next;
    if (Lit[Which].Num() == 0) return false;
    FPalmTiny Shape;
    const int32 Turn = bRoof ? 0 : LitRows[Which].Turn;
    const FVector2f Cell(float(Turn & 1), float(Turn >> 1));
    if (bRoof) Shape.Box(FVector::ZeroVector, FVector(45.), 0);
    else if (Tier > 0) Pane(Shape, .04, .96, .04, .96, Tiers[Tier].Off, Cell);
    else
        for (int32 X = 0; X < 3; ++X)
            for (int32 Y = 0; Y < 3; ++Y) Pane(Shape, X / 3. + .018, (X + 1) / 3. - .018, Y / 3. + .022, (Y + 1) / 3. - .022, Tiers[0].Off, Cell);
    UStaticMesh* const Mesh = Shape.Make(this, {Glow(Which)}, !bRoof);
    Meshes.Add(Mesh);
    UInstancedStaticMeshComponent* const Many = PalmTinyMany(Holder, Mesh, false, false);
    if (!Many) return false;
    const int32 Till = FMath::RoundToInt32(Tiers[bRoof ? TierCount - 1 : Tier].Till);
    Many->SetCullDistances(Till - 100, Till);
    // A metre of both: they are not measured from quite the same place, and without it a window would blink there.
    if (Tier > 0) Many->InstanceMinDrawDistance = FMath::RoundToInt32(Tiers[Tier - 1].Till) - 100;
    Many->SetVisibility(false);
    Many->AddInstances(Lit[Which], false, true);
    Many->RegisterComponent();
    Lamps.Add({Many, Which});
    return false;
}

bool UPalmFarTown::Step()
{
    switch (Stage)
    {
    case EStage::Looks:
        if (!Look()) return false;
        Stage = Found ? EStage::Houses : EStage::Nothing;
        break;
    case EStage::Houses:
        if (Raise()) Stage = EStage::Lights;
        break;
    case EStage::Lights:
        if (Choose()) Stage = EStage::Parts;
        break;
    case EStage::Parts:
        if (!Light()) return false;
        Levels.Init(0.f, LitCount + 1);
        Stage = EStage::Stands;
        break;
    default:
        break;
    }
    return Stage == EStage::Stands || Stage == EStage::Nothing;
}

void UPalmFarTown::Show(float DeltaSeconds)
{
    const float DarkNow = UPalmMapStage::DayRaised(GetWorld()) ? 0.f : PalmCity::Dark(GetWorld());
    const bool bWant = CVarTownWindows.GetValueOnGameThread() != 0;
    // At once behind the black picture, and when the clock or a switch has been turned by hand.
    const bool bAtOnce = Black.bNow || FMath::Abs(DarkNow - Dark) > .04f || bWant != bWindows;
    Dark = DarkNow;
    Hour = PalmCity::Now(GetWorld()).Hour;
    bWindows = bWant;
    if (const float Want = FMath::Clamp(CVarTownBright.GetValueOnGameThread(), 0.f, 20.f); Want != Bright)
    {
        Bright = Want;
        for (int32 I = 0; I < LitCount; ++I) Shine(I);
    }
    const float Late = Hour < 12.f ? Hour + 24.f : Hour;
    for (int32 I = 0; I <= LitCount; ++I)
    {
        const bool bOn = bWindows && (I == RoofLamps ? Dark >= RoofDusk : Dark >= LitRows[I].Dusk && Late < LitRows[I].Till);
        const float Was = Levels[I];
        if (Was == (bOn ? 1.f : 0.f)) continue;
        Levels[I] = bAtOnce ? (bOn ? 1.f : 0.f) : FMath::Clamp(Was + (bOn ? DeltaSeconds : -DeltaSeconds) / ComesOn, 0.f, 1.f);
        const bool bSeen = Levels[I] > 0.f, bTurned = bSeen != (Was > 0.f);
        // Fifty small steps are enough for the eye.
        if (bTurned || FMath::FloorToInt32(Levels[I] * 50.f) != FMath::FloorToInt32(Was * 50.f)) Shine(I);
        if (!bTurned) continue;
        for (const FLights& Each : Lamps)
            if (UInstancedStaticMeshComponent* const Many = Each.Lit == I ? Each.Part.Get() : nullptr) Many->SetVisibility(bSeen);
        if (!bSeen || bTold) continue;
        bTold = true;
        UE_LOG(LogTemp, Display, TEXT("PALM_FARTOWN lit dark=%.2f hour=%.1f at_once=%d bright=%.2f"), Dark, Hour, bAtOnce ? 1 : 0, Bright);
    }
}

void UPalmFarTown::Follow()
{
    for (const FBlock& Each : Blocks)
    {
        UInstancedStaticMeshComponent* const Many = Each.Part.Get();
        const UStaticMeshComponent* const Like = Each.Like.Get();
        if (!Many || !Like) continue;
        for (int32 Slot = 0; Slot < Like->GetNumMaterials(); ++Slot)
            if (UMaterialInterface* const Paint = Like->GetMaterial(Slot); Paint && Paint != Many->GetMaterial(Slot)) Many->SetMaterial(Slot, Paint);
    }
}

void UPalmFarTown::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    UWorld* const World = GetWorld();
    if (!CVarTown.GetValueOnGameThread())
    {
        if (Stage != EStage::Waits) Clear();
        return;
    }
    if (Stage == EStage::Nothing || !PalmMap::Of(World).bLanes || !Black.Look(World)) return;
    if (Stage != EStage::Waits && !IsValid(Holder)) { Clear(); return; }
    if (Stage == EStage::Stands)
    {
        Show(DeltaSeconds);
        if (const double Now = FPlatformTime::Seconds(); Now >= FollowAt) { FollowAt = Now + (Black.bNow ? .2 : 2.); Follow(); }
        return;
    }
    if (!Black.bGround) return;
    if (Stage == EStage::Waits)
    {
        if (!Black.bNow)
        {
            if (Began < 0.) Began = World->GetTimeSeconds();
            if (World->GetTimeSeconds() < Began + 3.) return;
        }
        Plan();
        Holder = Kinds.Num() ? PalmTinyHolder(*World) : nullptr;
        Stage = Holder ? EStage::Looks : EStage::Nothing;
        if (!Holder) UE_LOG(LogTemp, Display, TEXT("PALM_FARTOWN no table"));
        return;
    }
    const double From = FPlatformTime::Seconds();
    const bool bDone = Black.Build([this]() { return Step(); });
    Seconds += FPlatformTime::Seconds() - From;
    if (!bDone) return;
    UE_LOG(LogTemp, Display, TEXT("PALM_FARTOWN done found=%d added=%d kinds=%d blocks=%d windows=%d lamps=%d parts=%d room=%d ms=%.0f"),
        Found, Houses.Num() - Found, Kinds.Num(), Blocks.Num(), Windows, Lit.IsValidIndex(RoofLamps) ? Lit[RoofLamps].Num() : 0, Lamps.Num(), Room ? 1 : 0, Seconds * 1000.);
    // Nothing asks for the places any more.
    for (TArray<FTransform>& Each : Lit) Each.Empty();
}
